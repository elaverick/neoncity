#include "lifts.h"
#include "chunks.h"
#include "doors.h"
#include "floor_build.h"
#include "hash.h"
#include "layouts.h"
#include "lift_legs.h"
#include "lift_shape.h"
#include "noodle_bar.h"
#include "office_floor.h"
#include "pmodel.h"
#include "terrain.h"
#include "side_work.h"
#include "walk_route.h"

/* The towers' lifts: see lifts.h.
 *
 * A car's frame: x along the wall, y up from its floor, z into the shaft, its origin the middle of its doors on the hall's
 * wall (src/core/lift_shape.h: u and v), right-handed in the world, so that what is written reads the right way round.
 *
 * A landing is a stop of the bank's leg, lowest first: 0 the floor it starts from, the rest those it goes to. Floors are counted as CityTower's
 * are, from 0, the first over the ground floor, the lobby LIFT_LOBBY; what they are called on plates and buttons is floor_number's.
 *
 * Two landings are shared by several banks, every one of which can be called there: the lobby, and in a tall tower the floor its lifts are
 * changed on (EI9c2; src/office/change_floor.h), which the walker crosses on foot from one bank's hall to the next's. */

#define SPEED_OPEN    (1.0f / 1.3f)   /* the doors, a second */
#define SPEED_SHUT    (1.0f / 1.7f)
#define HOLD_OPEN     5.0f            /* s they stay open for nobody, */
#define HOLD_CHOSEN   0.7f            /* and once a floor is chosen */
#define CALL_REACH    1.8f            /* m from a lift's doors, or its call plate, that E calls it */
#define BANK_NEAR     30.0            /* m from the walker a lobby's lifts are worked */
#define JOLT          0.035f          /* m the walker's eye sinks as their car sets off, whichever way it goes (the user, 2026-12-26) */
#define JOLT_STOP     0.018f          /* and as it stops: */
#define STOP_BEFORE   0.25f           /* this long (s) before it is there */
#define WAIT_MOST     6.0f            /* s a car stands at its landing, its doors shut, for the city to stream in; for its floor, as long as it takes */
#define CAR_FLOOR     0.012f          /* the car's floor over its landing's height (landing_y), and */
#define LOBBY_LIFTED  0.014f          /* a lobby's stone over its floor's (mesh_lobby.c) */
#define MAX_KIT       640
#define CAR_PLATE     0.145f          /* m, the height of the indicator over a car's doors, */
#define PANEL_PLATE   0.064f          /* and of the one over its buttons */
#define MAX_VISITS    12              /* the sections of a building that lifts go to, */
#define MAX_BANKS     32              /* and its banks */
#define ON_THE_WAY    (-3)            /* no floor: between two; and where a car nobody has moved stands, which bank_leg_floor says */
#define CAR_LUMENS    2600.0f
#define CAR_BOUNCE    0.16f           /* what comes back off a car's walls: a small bright room of steel, where the floors' own estimate (floor_light.c) is for wide dark ones */

enum { LS_SHUT = 0, LS_OPENING, LS_OPEN, LS_SHUTTING, LS_MOVING };

typedef struct Lift {
    int    st;
    float  open, hold;        /* 0 shut .. 1 open, before easing; s until the doors shut */
    int    at, to;            /* the landing it stands at (or left), and the one it is bound for (-1: none) */
    float  t, T;              /* s into its way there, of */
    double y;                 /* its floor, world */
    double c[2];              /* the middle of its doors, where the walker's landing has them */
    float  side;              /* which way along x its landing's call plate is */
    int    fl;                /* the floor's own number for it (office_floor_lifts), -1 in the lobby */
    uint32_t seed;            /* its steel's */
    double y0;                /* on its way: the height it set off from */
} Lift;

static float g_share = 0.4f;

/* A bank of a building's lifts. l: its section and its floors, and its doors in the lobby; one that starts from the change has them as they are on its floors,
 * and only the lobby's height of the rest. */
typedef struct Bank {
    LobbyLift l;
    int       from, over;     /* the floor it starts from; the section of the tower whose change it starts from or goes on to (-1: neither) */
    int       at[2];          /* the floors its cars were left at (ON_THE_WAY: they haven't been called) */
    double    c[2][2];        /* its doors where lifts are changed, while the walker is there: LobbyLift's */
    float     in[2], along[2];
    int       fl[2];          /* and their numbers on that floor (office_floor_lifts) */
} Bank;

static struct {
    bool      on;             /* there is a bank by the walker, */
    bool      ready;          /* and what its tower is is known; */
    bool      dead;           /* it can't be visited: nothing answers its buttons */
    Bank      all[MAX_BANKS]; /* the building's: the tower's, and its podium's and setbacks' (EI9b2) */
    int       nall, cur;      /* the one that is worked, by the walker */
    bool      uppers;         /* those that start from the change are among them */
    CityVisit v;              /* its section's */
    LiftLegs  legs;           /* its leg: where it starts and the floors it opens on */
    int       want, wantLift; /* the bank at the same landing the walker has called instead, and its lift; want -1: none */
    int       n, here;        /* its lifts; the walker's landing (-1: on the way), */
    int       floor, change;  /* which floor that is (ON_THE_WAY), and if lifts are changed there the section of the tower it is of, else -1 */
    float     Z[2], X[2];     /* the cars' axes, world */
    Lift      lift[2];
    int       rider;          /* the lift the walker is in, or -1 */
    int       aim;            /* the landing whose button they point at, or -1 */
    float     joltT, joltBy;  /* s since the last jerk the walker felt, and how far it sinks their eye */
    int       calling;        /* a lift called and not yet sent for, or -1 */
    double    base;           /* the world height its kit is given at: the lobby's floor */
    int       cx, cz;
    KitInst   inst[MAX_KIT];
    uint32_t  ninst;
    uint32_t  recs[LIFT_LIGHT_RECS * 4], nrecs, version;
    double    lit[4];         /* where the light table has the cars */
    int       car[2], ncar;   /* this frame's cars among inst: which lifts' */
} g;

/* The ride under way (EI5b): what is made ready by the way, so that the doors open on a floor that is there, over a city that is.
 * Each is a matter of now, not of once: the city may want something again. */
enum { RIDE_FLOOR = 0,        /* laid out by its worker (office_floor_ask); the lobby is always there */
       RIDE_CITY,             /* what will be in view as the doors open streamed in (ChunksLift.ahead) */
       RIDE_SHADOWS,          /* the structures of what casts round it, and of the furniture's models, built */
       RIDE_LIGHT,            /* the floor's bounced light settled (EI7c) */
       RIDE_THINGS };
static const char *const RIDE_NAMES[RIDE_THINGS] = { "the floor", "the city", "its shadows", "the floor's light" };
static struct {
    bool  on, open;           /* a ride is under way; its doors are open, and it is still watched */
    int   to;                 /* the floor it is to */
    bool  have[RIDE_THINGS];
    bool  lit;                /* lifts_light's */
    float at[RIDE_THINGS];    /* s after it set off that each came, */
    float t, late;            /* since then, and past its time at its landing */
    float worst, own, mine;   /* the longest frame, the most of one spent here (ms), and this one's in lifts_update */
    float after, afterT;      /* the longest in the two seconds after its doors began to open; s since */
    int   missing;            /* the most of the city in the view out that wasn't there in them */
    ChunkStats city;          /* as the last frame left it */
} g_ride;

/* What a building's lifts go to (city_visits), planned with its lobby, too long for a frame: by the way (side_work.h). */
typedef struct Visits { double ox, oz; int n; CityVisit v[MAX_VISITS]; } Visits;
static struct {
    SideJob job;
    const TerrainFrame *frame;
    Visits  of;
} g_job;
static Visits g_known;        /* the last building's */

static float eased(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
static float smoother(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f); }

/* The jerk of a car setting off or stopping, t s ago: how far the eye has sunk, of its most. Knees that give in a fifth of a second and
 * ease back up over the next, never past where they were: an eye thrown up, a metre from a wall, reads as a head tipped back. */
static float jolt(float t) {
    if (t <= 0.0f || t > 2.0f) return 0.0f;
    const float x = t / 0.22f, e = x * expf(1.0f - x);
    return e * e;
}

void lifts_init(float share) {
    g_share = share > 0.0f ? share : 0.4f;
    g.rider = g.aim = g.calling = -1;
}

/* ------------------------------------------------------------ the tower --- */

static const LiftLeg *leg(void) { return &g.legs.leg[0]; }
static Bank *cur(void) { return &g.all[g.cur]; }
static bool in_lobby(void) { return g.floor == LIFT_LOBBY; }
/* Does bank b have doors at the shared landing the walker is at? Is it one? */
static bool shared(void) { return in_lobby() || g.change >= 0; }
static bool opens_here(const Bank *b) { return in_lobby() ? b->from == LIFT_LOBBY : g.change >= 0 && b->over == g.change; }
static int landing_floor(int l) { return leg()->stop[l]; }
static int landing_of(int floor) { for (int i = 0; i < leg()->nstop; ++i) if (leg()->stop[i] == floor) return i; return -1; }
static double floor_y(int floor_) { return floor_ == LIFT_LOBBY ? (double)cur()->l.y + LOBBY_LIFTED : (double)city_tower_floor_y(&g.v.t, floor_); }
static double landing_y(int l) { return floor_y(landing_floor(l)); }

/* What floor a car at height y is passing: the lobby below the first. */
static int floor_at(double y) {
    const CityTower *t = &g.v.t;
    const double y0 = (double)city_tower_floor_y(t, 0);
    if (y < 0.5 * ((double)cur()->l.y + y0)) return LIFT_LOBBY;
    const int k = (int)floor((y - y0) / (double)t->floorH + 0.5);
    return k < 0 ? 0 : k;
}

static void visit_worker(void *arg) {
    (void)arg;
    terrain_frame_bind(g_job.frame);
    g_job.of.n = city_visits(g_job.of.ox, g_job.of.oz, g_share, g_job.of.v, MAX_VISITS);
}
static bool visits_of(const Visits *k, const LobbyLift *b) { return k->n > 0 && k->ox == b->ox && k->oz == b->oz; }
/* What is known of the section a bank goes to, NULL for nothing (yet). */
static const CityVisit *visit_of(const LobbyLift *b) {
    for (int i = 0; visits_of(&g_known, b) && i < g_known.n; ++i) if (g_known.v[i].t.section == b->section) return &g_known.v[i];
    return NULL;
}

static bool same_building(const LobbyLift *a, const LobbyLift *b) { return a->ox == b->ox && a->oz == b->oz; }
static bool same_bank(const LobbyLift *a, const LobbyLift *b) { return same_building(a, b) && a->section == b->section && a->bank == b->bank; }

static void axes(const float in[2]) { g.Z[0] = in[0]; g.Z[1] = in[1]; g.X[0] = in[1]; g.X[1] = -in[0]; }

/* A bank's lifts among the open floor's by where they are, each lift the nearest that isn't another's. False if one isn't there, or a car can't
 * stand behind its doors. */
static bool floor_match(const Bank *b, const FloorLift *f, int n, int fl[2]) {
    unsigned taken = 0;
    if (n < b->l.n) return false;
    for (int i = 0; i < b->l.n; ++i) {
        int best = -1;
        double d = 1.5;   /* (a shaft may stand a little out of line from the lobby's) */
        for (int k = 0; k < n; ++k) {
            const double dk = hypot(f[k].x - b->l.c[i][0], f[k].z - b->l.c[i][1]);
            if (!(taken >> k & 1u) && dk < d) { d = dk; best = k; }
        }
        if (best < 0 || !f[best].open) return false;
        taken |= 1u << best;
        fl[i] = best;
    }
    return true;
}

static float plate_side(const float along[2]) { return along[0] * g.X[0] + along[1] * g.X[1] > 0.0f ? 1.0f : -1.0f; }

/* The bank's doors' places where the walker is: in the lobby, or on the open floor. False if a car can't stand behind them. */
static bool stand(void) {
    const Bank *b = cur();
    FloorLift f[FLOOR_LIFTS];
    int fl[2] = { -1, -1 };
    if (!in_lobby() && !floor_match(b, f, office_floor_lifts(f), fl)) return false;
    axes(in_lobby() ? b->l.in : f[fl[0]].in);
    for (int i = 0; i < g.n; ++i) {
        Lift *l = &g.lift[i];
        const FloorLift *q = in_lobby() ? NULL : &f[fl[i]];
        l->c[0] = q ? q->x : b->l.c[i][0]; l->c[1] = q ? q->z : b->l.c[i][1];
        l->side = plate_side(q ? q->along : b->l.along);
        l->fl = fl[i];
    }
    return true;
}

/* The floors of visit v that bank b's lifts stop at: where it starts, its own, and the change if it goes on there; and `more`, whatever that is, unless it is
 * LIFT_LOBBY. False if there are none but the first. */
static bool bank_leg(const CityVisit *v, const Bank *b, int more, LiftLegs *out) {
    int16_t stop[CITY_VISIT_FLOORS + 3];
    int n = 0;
    out->n = 0;
    for (int i = 0; i < v->nfloor; ++i) if (v->floor[i] >= b->l.lo && v->floor[i] < b->l.hi) stop[n++] = v->floor[i];
    if (b->l.to >= 0) stop[n++] = (int16_t)b->l.to;
    if (b->from != LIFT_LOBBY) stop[n++] = (int16_t)b->from;
    if (more != LIFT_LOBBY) stop[n++] = (int16_t)more;
    return lift_leg_add(out, b->from == LIFT_LOBBY, stop, n) >= 0 && out->leg[0].nstop > 1;
}
/* Where car i of bank b stands: where it was left, or if nobody has called it yet the first where its leg starts, the other somewhere up it. */
static int waits_at(const Bank *b, int i, const LiftLeg *l) {
    if (lift_leg_stops(l, b->at[i])) return b->at[i];
    return l->stop[i == 0 ? 0 : (int)(hash_combine(b->l.key[0], 0x11F7u + (uint32_t)i) % (uint32_t)l->nstop)];
}

/* The bank's visit is known (g.v), the walker on floor `floor_`: its leg, and where its cars wait; `came`: the first has brought them there. */
static void bank_ready(int floor_, bool came) {
    const Bank *b = cur();
    g.ready = true;
    g.dead = (g.v.why != CV_OK && g.v.why != CV_NO_FLOOR) || !bank_leg(&g.v, b, came ? floor_ : LIFT_LOBBY, &g.legs);
    if (g.dead) { printf("lifts: bank %d of section %d out of service: %s\n", b->l.bank, b->l.section, g.v.why != CV_OK ? CITY_VISIT_NAMES[g.v.why] : "no floor of its to visit"); return; }
    g.here = landing_of(floor_);
    for (int i = 0; i < g.n; ++i) {
        Lift *l = &g.lift[i];
        l->st = LS_SHUT; l->open = 0.0f; l->to = -1;
        l->at = i == 0 && came ? g.here : landing_of(waits_at(b, i, leg()));
        l->y = landing_y(l->at);
    }
    int here = 0;
    for (int k = 0; k < g.nall; ++k) here += opens_here(&g.all[k]);
    char from[40] = "the lobby";
    if (b->from != LIFT_LOBBY) snprintf(from, sizeof(from), "floor %d", b->from);
    printf("lifts: tower %08x/%d, bank %d, %d where they are: %d lift%s from %s to %d floors, %d to %d%s\n", g.v.t.seed, g.v.t.section, b->l.bank, here, g.n, g.n == 1 ? "" : "s", from, leg()->nstop - 1, leg()->stop[1],
           leg()->stop[leg()->nstop - 1], b->l.to >= 0 ? ", where lifts are changed" : "");
}

/* Bank k is the one worked, at the landing the walker is at: what it is, before what it goes to is known. */
static void bank_begin(int k) {
    memset(&g.v, 0, sizeof(g.v));
    memset(g.lift, 0, sizeof(g.lift));
    g.on = true; g.ready = g.dead = false;
    g.cur = k;
    g.n = cur()->l.n; g.here = 0;
    g.rider = g.aim = g.calling = g.want = -1;
    g.nrecs = 0;
    for (int i = 0; i < g.n; ++i) g.lift[i].seed = hash_combine(cur()->l.key[0], (uint32_t)i);
    stand();
}

/* The building bank b is of: all its lobby has, with b the one worked. */
static void building_begin(const LobbyLift *b) {
    const BlockLayout *L = layouts_get((int)floor(b->ox / CHUNK_SIZE), (int)floor(b->oz / CHUNK_SIZE));
    int k = 0;
    const LobbyLift was = *b;
    g.nall = 0; g.uppers = false;
    for (int i = 0; i < L->nlift && g.nall < MAX_BANKS; ++i) {
        if (!same_building(&L->lift[i], &was)) continue;
        Bank *q = &g.all[g.nall];
        memset(q, 0, sizeof(*q));
        q->l = L->lift[i];
        q->from = LIFT_LOBBY; q->over = q->l.to >= 0 ? q->l.section : -1;
        q->at[0] = q->at[1] = ON_THE_WAY;
        if (same_bank(&q->l, &was)) k = g.nall;
        g.nall++;
    }
    g.base = was.y;
    g.cx = (int)floor(was.ox / CHUNK_SIZE); g.cz = (int)floor(was.oz / CHUNK_SIZE);
    g.floor = LIFT_LOBBY; g.change = -1;
    bank_begin(k);
}

/* The banks that start from where lifts are changed, once the building's visits are known: they have no doors in the lobby. */
static void uppers_known(void) {
    if (g.uppers) return;
    g.uppers = true;
    const LobbyLift lobby = g.all[0].l;
    for (int i = 0; i < g_known.n; ++i)
        for (int j = 0; j < g_known.v[i].nbank && g.nall < MAX_BANKS; ++j) {
            const CityVisit *v = &g_known.v[i];
            const CityTower *t = &v->t;
            const struct CityBank *k = &v->bank[j];
            if (k->from == LIFT_LOBBY) continue;
            Bank *q = &g.all[g.nall++];
            memset(q, 0, sizeof(*q));
            q->l = lobby;
            q->l.section = t->section; q->l.bank = k->bank; q->l.lo = k->lo; q->l.hi = k->hi; q->l.to = k->to; q->l.n = k->lifts;
            for (int e = 0; e < k->lifts; ++e) {
                q->l.c[e][0] = t->ox + (double)(t->c * k->lx[e] - t->s * k->lz[e]); q->l.c[e][1] = t->oz + (double)(t->s * k->lx[e] + t->c * k->lz[e]);
                q->l.key[e] = hash3i(t->seed ^ 0x11F70001u, t->section, k->bank, e);
            }
            q->from = k->from; q->over = v->via.section;
            q->at[0] = q->at[1] = ON_THE_WAY;
        }
}

/* The bank's visit, if its building's are known. */
static bool bank_known(int floor_, bool came) {
    if (!visits_of(&g_known, &cur()->l)) return false;
    uppers_known();
    const CityVisit *v = visit_of(&cur()->l);
    if (v) g.v = *v; else g.v.why = CV_NO_LIFT;
    bank_ready(floor_, came);
    return true;
}
/* Another of those at the walker's landing, the last one's cars left where they are. */
static void bank_go(int k) {
    for (int i = 0; i < g.n && g.ready && !g.dead; ++i) cur()->at[i] = landing_floor(g.lift[i].st == LS_MOVING ? g.lift[i].to : g.lift[i].at);
    bank_begin(k);
    bank_known(g.floor, false);
}
/* Whether the bank may be left: its doors shut, nobody waiting for it. */
static bool bank_idle(void) {
    for (int i = 0; i < g.n; ++i) if (g.lift[i].open > 0.0f || g.lift[i].st == LS_OPENING || (g.lift[i].st == LS_MOVING && g.lift[i].to == g.here)) return false;
    return g.calling < 0;
}

/* The walker has come to floor `floor_`, which is open (or to the lobby): if lifts are changed there, where each bank's doors are on it. */
static void floor_come(int floor_) {
    g.floor = floor_;
    g.change = floor_ != LIFT_LOBBY && g.v.change && floor_ == g.v.change ? g.v.via.section : -1;
    if (g.change < 0) return;
    FloorLift f[FLOOR_LIFTS];
    const int n = office_floor_lifts(f);
    for (int k = 0; k < g.nall; ++k) {
        Bank *b = &g.all[k];
        if (!opens_here(b)) continue;
        if (!floor_match(b, f, n, b->fl)) { printf("lifts: bank %d of section %d has no doors on floor %d\n", b->l.bank, b->l.section, floor_); b->over = -1; continue; }
        for (int i = 0; i < b->l.n; ++i) { b->c[i][0] = f[b->fl[i]].x; b->c[i][1] = f[b->fl[i]].z; }
        memcpy(b->in, f[b->fl[0]].in, sizeof(b->in)); memcpy(b->along, f[b->fl[0]].along, sizeof(b->along));
    }
}
/* A bank's doors where the walker is, one of the shared landings. */
static const double *door_at(const Bank *b, int i) { return in_lobby() ? b->l.c[i] : b->c[i]; }
static const float *door_in(const Bank *b) { return in_lobby() ? b->l.in : b->in; }
static const float *door_along(const Bank *b) { return in_lobby() ? b->l.along : b->along; }

void lifts_on_floor(const CityTower *t, int floor_) {
    g_known.ox = t->ox; g_known.oz = t->oz;
    g_known.n = city_visits(t->ox, t->oz, g_share, g_known.v, MAX_VISITS);
    const BlockLayout *L = layouts_get((int)floor(t->ox / CHUNK_SIZE), (int)floor(t->oz / CHUNK_SIZE));
    const LobbyLift *b = NULL;
    for (int i = 0; i < L->nlift && !b; ++i) if (L->lift[i].ox == t->ox && L->lift[i].oz == t->oz) b = &L->lift[i];
    const CityVisit *v = NULL;
    for (int i = 0; i < g_known.n; ++i) if (g_known.v[i].t.section == t->section) v = &g_known.v[i];
    int k = -1;
    if (b && v) {
        building_begin(b);
        uppers_known();
        for (int i = 0; i < g.nall; ++i) if (g.all[i].l.section == t->section && ((floor_ >= g.all[i].l.lo && floor_ < g.all[i].l.hi) || g.all[i].l.to == floor_)) k = i;
        g.on = false;
    }
    if (!v || (v->why != CV_OK && v->why != CV_NO_FLOOR) || k < 0) { printf("lifts: none to this floor: %s\n", CITY_VISIT_NAMES[v && v->why != CV_OK ? v->why : CV_NO_LIFT]); return; }
    g.v = *v;
    floor_come(floor_);
    bank_begin(k);
    bank_known(floor_, true);
    if (!g.dead && !stand()) { printf("lifts: this floor's core is too shallow for a car\n"); g.on = false; }
}

/* The bank by the walker, while they are at a landing several share, or at none. */
static void find_bank(const Player *p) {
    LobbyLift best;
    double bd = BANK_NEAR;
    int k = -1;
    if (g.on && g.change >= 0) {
        for (int i = 0; i < g.nall; ++i) {
            const Bank *b = &g.all[i];
            double d = 1e30;
            for (int e = 0; e < b->l.n && opens_here(b); ++e) d = fmin(d, hypot(b->c[e][0] - p->feet[0], b->c[e][1] - p->feet[2]) - (i == g.cur ? 0.5 : 0.0));
            if (d < bd || k < 0) { bd = d; k = i; }
        }
    } else {
        bool have = false;
        const int ccx = (int)floor(p->feet[0] / CHUNK_SIZE), ccz = (int)floor(p->feet[2] / CHUNK_SIZE);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const BlockLayout *L = layouts_get(ccx + dx, ccz + dz);
                for (int i = 0; i < L->nlift; ++i) {
                    const LobbyLift *b = &L->lift[i];
                    double d = 1e30;
                    for (int e = 0; e < b->n; ++e) d = fmin(d, hypot(b->c[e][0] - p->feet[0], b->c[e][1] - p->feet[2]));
                    if (g.on && same_building(b, &cur()->l)) d -= same_bank(b, &cur()->l) ? 2.5 : 2.0;
                    if (d < bd && fabs(p->feet[1] - (double)b->y) < 4.0) { bd = d; best = *b; have = true; }
                }
            }
        if (!have) g.on = false;
        else if (!g.on || !same_building(&best, &cur()->l)) { building_begin(&best); bank_known(LIFT_LOBBY, false); }
        else for (int i = 0; i < g.nall; ++i) if (g.all[i].from == LIFT_LOBBY && same_bank(&best, &g.all[i].l)) k = i;
    }
    if (g.on && g.want >= 0) {   /* called: once this one's doors have shut */
        bool shut = true;
        for (int i = 0; i < g.n; ++i) {
            Lift *l = &g.lift[i];
            if (l->st == LS_OPENING || l->st == LS_OPEN) l->st = LS_SHUTTING;
            shut = shut && (l->st == LS_MOVING || l->open <= 0.0f);
        }
        if (shut) {
            const int lift = g.wantLift;
            bank_go(g.want);
            g.calling = g.dead ? -1 : lift;
        }
    } else if (g.on && k >= 0 && k != g.cur && bank_idle()) bank_go(k);
    if (g_job.job.busy) {
        if (!side_finished(&g_job.job)) return;
        g_known = g_job.of;
        if (g.on && !g.ready) bank_known(LIFT_LOBBY, false);
    }
    if (g.on && !g.ready) {
        g_job.of.ox = cur()->l.ox; g_job.of.oz = cur()->l.oz;
        g_job.frame = terrain_frame();
        side_start(&g_job.job, visit_worker, NULL);
    }
}

/* ----------------------------------------------------------- the buttons --- */

/* The car's panel: on the right as you face the doors, as many columns as its buttons need, the lobby's first at its foot. */
typedef struct Panel { int cols, rows; float pitch, z0, y0; } Panel;
static Panel panel(void) {
    const int n = leg()->nstop;
    Panel q;
    q.cols = n <= 8 ? 1 : n <= 24 ? 2 : n <= 45 ? 3 : (n + 21) / 22;
    q.rows = (n + q.cols - 1) / q.cols;
    q.pitch = q.rows <= 15 ? 0.068f : 0.052f;
    q.z0 = 0.36f;
    q.y0 = 1.30f - 0.5f * (float)q.rows * q.pitch;
    return q;
}
static void button(const Panel *q, int j, float *z, float *y) {
    *z = q->z0 + ((float)(j % q->cols) + 0.5f) * q->pitch;
    *y = q->y0 + ((float)(j / q->cols) + 0.5f) * q->pitch;
}

static void to_car(const Lift *l, double x, double z, float *u, float *v) {
    const float dx = (float)(x - l->c[0]), dz = (float)(z - l->c[1]);
    *u = dx * g.X[0] + dz * g.X[1];
    *v = dx * g.Z[0] + dz * g.Z[1];
}

/* The button the walker in car l points at. */
static int aimed(const Lift *l, const Player *p) {
    float eu, ev;
    to_car(l, p->eye[0], p->eye[2], &eu, &ev);
    const float du = p->fwd.x * g.X[0] + p->fwd.z * g.X[1], dv = p->fwd.x * g.Z[0] + p->fwd.z * g.Z[1];
    if (du < 1e-3f) return -1;
    const Panel q = panel();
    const float t = (LIFT_CAR_HALF - 0.02f - eu) / du, z = ev + dv * t, y = (float)(p->eye[1] - l->y) + p->fwd.y * t;
    const int i = (int)floorf((z - q.z0) / q.pitch), k = (int)floorf((y - q.y0) / q.pitch), j = k * q.cols + i;
    return t > 0.0f && i >= 0 && i < q.cols && k >= 0 && j < leg()->nstop ? j : -1;
}

/* ------------------------------------------------------------- the rides --- */

static float ride_time(double from, double to, bool ridden) {
    const float d = (float)fabs(to - from);
    return ridden ? clampf(3.0f + 0.6f * sqrtf(d), 5.0f, 14.0f) : clampf(1.5f + 0.25f * sqrtf(d), 2.0f, 6.0f);
}

static void open_doors(Lift *l) {
    if (l->st == LS_MOVING) return;
    if (l->st != LS_OPEN) l->st = LS_OPENING;
    l->hold = HOLD_OPEN;
}

/* From where it is, for landing `to`. */
static void set_off(Lift *l, int to, bool ridden) {
    l->to = to;
    l->t = 0.0f;
    l->y0 = l->y;
    l->T = ride_time(l->y0, landing_y(to), ridden);
    l->st = LS_MOVING;
}

/* The floor left behind goes, and the one ahead is asked for: laid out by a worker while the car is on its way. */
static void ride_begin(int floor_) {
    const ChunkStats city = g_ride.city;
    memset(&g_ride, 0, sizeof(g_ride));
    g_ride.on = true;
    g_ride.to = floor_;
    g_ride.city = city;
    if (floor_ == LIFT_LOBBY) office_floor_close(); else office_floor_ask(g.v.change && floor_ == g.v.change ? &g.v.via : &g.v.t, floor_);   /* (what stands on a tower has its lifts changed there) */
}

/* What of it is ready now. False if its floor can't be, and why. */
static bool ride_step(float dt, const char **why) {
    bool now[RIDE_THINGS];
    now[RIDE_FLOOR] = g_ride.to == LIFT_LOBBY;
    if (!now[RIDE_FLOOR]) {
        const int is = office_floor_asked(why);
        FloorLift f[FLOOR_LIFTS];
        int fl[2];
        if (is == OF_NONE) return false;
        if (is == OF_READY && !g_ride.have[RIDE_FLOOR] && !floor_match(cur(), f, office_floor_lifts(f), fl)) { *why = "its core is too shallow for a car"; return false; }
        now[RIDE_FLOOR] = is == OF_READY;
    }
    now[RIDE_CITY] = g_ride.city.viewAhead && g_ride.city.viewWaiting == 0;
    now[RIDE_SHADOWS] = now[RIDE_CITY] && g_ride.city.castersWaiting == 0;
    now[RIDE_LIGHT] = g_ride.to == LIFT_LOBBY || (now[RIDE_FLOOR] && g_ride.lit);
    g_ride.t += dt;
    for (int i = 0; i < RIDE_THINGS; ++i) {
        if (now[i] && !g_ride.have[i]) g_ride.at[i] = g_ride.t;
        g_ride.have[i] = now[i];
    }
    return true;
}
/* Whether its doors may open, the car having been at its landing `late` s. */
static bool ride_ready(void) {
    bool all = true;
    for (int i = 0; i < RIDE_THINGS; ++i) all = all && g_ride.have[i];
    return all || (g_ride.have[RIDE_FLOOR] && g_ride.late >= WAIT_MOST);
}

static void ride_tell(void) {
    char what[200] = "";
    for (int i = 0, n = 0; i < RIDE_THINGS; ++i) {
        if (g_ride.have[i]) n += snprintf(what + n, sizeof(what) - (size_t)n, "%s%s after %.2f s", i ? ", " : "", RIDE_NAMES[i], g_ride.at[i]);
        else n += snprintf(what + n, sizeof(what) - (size_t)n, "%s%s NOT yet", i ? ", " : "", RIDE_NAMES[i]);
    }
    printf("lifts: at floor %d in %.1f s: ready, %s; the longest frame %.1f ms, at most %.2f ms of one spent on the lifts\n", g_ride.to, g_ride.t, what, g_ride.worst, g_ride.own);
    if (g_ride.late > 0.0f) printf("lifts: it STALLED %.2f s at its landing, its doors shut\n", g_ride.late);
}

/* Car i, its doors shut, sets off for landing `to`. */
static void depart(int i, int to) {
    Lift *l = &g.lift[i];
    const bool ridden = g.rider == i;
    if (ridden) {
        const int f = landing_floor(to), was = landing_floor(l->at);
        ride_begin(f);
        for (int k = 0; k < g.n; ++k)   /* the landing's other, left behind */
            if (k != i && g.lift[k].st != LS_MOVING) { g.lift[k].open = 0.0f; g.lift[k].st = LS_SHUT; }
        g.here = g.change = -1;
        g.floor = ON_THE_WAY;
        int blind;
        const int all = lift_leg_passes(leg(), was, f, &blind);
        printf("lifts: %d to %d, past %d floors, %d of them blind\n", was, f, all, blind);
    }
    set_off(l, to, ridden);
}

/* There is no floor where the walker's car is bound: back to the one it left, or if that is the one, down to where it starts. */
static void turn_back(Lift *l, const char *why) {
    const int to = l->to != l->at ? l->at : 0;
    printf("lifts: no way to floor %d: %s\n", landing_floor(l->to), why);
    ride_begin(landing_floor(to));
    set_off(l, to, true);
}

static void arrive(int i, Player *p, double carry[3]) {
    Lift *l = &g.lift[i];
    l->at = l->to; l->to = -1;
    l->y = landing_y(l->at);
    l->st = LS_SHUT;
    if (g.rider == i) {
        g.here = l->at;
        ride_tell();
        g_ride.on = false; g_ride.open = true;
        const double was[2] = { l->c[0], l->c[1] };
        floor_come(landing_floor(l->at));
        stand();
        if (!in_lobby()) office_floor_hide(false);
        const double dx = l->c[0] - was[0], dz = l->c[1] - was[1];   /* a shaft may stand a little out of line from the lobby's */
        p->feet[0] += dx; p->feet[2] += dz; p->eye[0] += dx; p->eye[2] += dz;
        carry[0] += dx; carry[2] += dz;
    }
    if (l->at == g.here) open_doors(l);
}

static bool in_car(const Lift *l, const double feet[3]) {
    float u, v;
    to_car(l, feet[0], feet[2], &u, &v);
    return fabsf(u) < LIFT_CAR_HALF + 0.05f && v > 0.10f && v < LIFT_CAR_V1 + 0.1f && fabs(feet[1] - l->y) < 1.0;
}
static bool in_doorway(const Lift *l, const double feet[3]) {
    float u, v;
    to_car(l, feet[0], feet[2], &u, &v);
    return fabsf(u) < LIFT_DOOR_HALF + 0.05f && v > -0.28f && v < 0.44f && fabs(feet[1] - l->y) < 1.0;
}

/* How well a call by the walker would mean a lift whose doors' middle is at c: by how near they and its button are, and more by whether they are looked at, for two
 * banks' halls may meet at a corner. in: into its shaft; along: towards its button, `side` 1 or -1. Less is better, below 0 it can't be. */
static float call_meant(const Player *p, const double c[2], const float in[2], const float along[2], float side) {
    const double x = c[0] - p->feet[0], z = c[1] - p->feet[2];
    const float len = maxf(hypotf(p->fwd.x, p->fwd.z), 1e-4f);
    float best = -1.0f;
    if (x * (double)in[0] + z * (double)in[1] < 0.0 || p->fwd.x * in[0] + p->fwd.z * in[1] < 0.25f) return best;   /* from in front, facing it */
    for (int k = 0; k < 2; ++k) {
        const float u = k ? side * LIFT_BUTTON_U : 0.0f, dx = (float)x + along[0] * u, dz = (float)z + along[1] * u, d = hypotf(dx, dz);
        if (d > CALL_REACH) continue;
        const float by = d * (3.0f - 2.0f * (p->fwd.x * dx + p->fwd.z * dz) / (len * maxf(d, 1e-4f)));
        if (best < 0.0f || by < best) best = by;
    }
    return best;
}

/* The action key: a button in the car, or a call at a landing. */
static bool press(const Player *p) {
    if (g.rider >= 0) {
        Lift *l = &g.lift[g.rider];
        if (g.aim < 0 || l->st == LS_MOVING) return g.aim >= 0;
        if (g.aim == l->at) { l->to = -1; open_doors(l); }
        else { l->to = g.aim; l->hold = minf(l->hold, HOLD_CHOSEN); }
        return true;
    }
    int best = -1, other = -1;
    float least = 1e9f;
    for (int k = 0; k < g.nall && shared(); ++k)   /* another bank's at the same landing */
        for (int i = 0; i < g.all[k].l.n && k != g.cur && opens_here(&g.all[k]); ++i) {
            const float by = call_meant(p, door_at(&g.all[k], i), door_in(&g.all[k]), door_along(&g.all[k]), 1.0f);
            if (by >= 0.0f && by < least) { least = by; other = k; best = i; }
        }
    for (int i = 0; i < g.n && g.here >= 0; ++i) {
        const float by = call_meant(p, g.lift[i].c, g.Z, g.X, g.lift[i].side);
        if (by >= 0.0f && by < least) { least = by; best = i; other = -1; }
    }
    if (best < 0) return false;
    if (other >= 0) {
        g.want = other; g.wantLift = best;
        return true;
    }
    g.want = -1;
    if (g.dead) printf("lifts: out of service\n");
    else g.calling = best;
    return true;
}

static bool update(Player *p, bool use, float dt, double carry[3]) {
    carry[0] = carry[1] = carry[2] = 0.0;
    if (g_ride.on && g_ride.t > 0.0f) g_ride.worst = maxf(g_ride.worst, dt * 1000.0f);   /* (the frame it set off in was before it) */
    else if (g_ride.open && (g_ride.afterT += dt) < 2.0f) {
        g_ride.after = maxf(g_ride.after, dt * 1000.0f);
        const bool out = p->fwd.x * g.Z[0] + p->fwd.z * g.Z[1] < -0.9f;   /* (looking out of them, not at a wall of the car) */
        if (out && !g_ride.city.viewAhead && g_ride.city.viewWaiting > g_ride.missing) g_ride.missing = g_ride.city.viewWaiting;
    }
    dt = minf(dt, 0.1f);
    if (g.rider < 0 && (!g.on || shared())) find_bank(p);
    if (!g.on) return false;
    /* off its floor by some other way than its lifts */
    if (g.floor >= 0 && !office_floor_at(p->feet[0], p->feet[2], p->feet[1], 1.0, NULL)) {
        uint32_t band[4];
        office_floor_band(band);
        if (!band[3]) office_floor_close();   /* (but one opened to be looked at from outside: NEONCITY_OFFICE_OPEN) */
        g.on = false; g.rider = -1;
        return false;
    }
    if (!g.ready || g.dead) return use && press(p);

    if (g.rider < 0 || g.lift[g.rider].st != LS_MOVING) {
        g.rider = -1;
        for (int i = 0; i < g.n && !p->fly; ++i) if (g.lift[i].at == g.here && g.lift[i].st != LS_MOVING && in_car(&g.lift[i], p->feet)) g.rider = i;
    }
    g.aim = g.rider >= 0 ? aimed(&g.lift[g.rider], p) : -1;
    const bool used = use && press(p);
    if (g.calling >= 0) {
        Lift *l = &g.lift[g.calling];
        if (l->st == LS_MOVING) { if (l->to == g.here) g.calling = -1; }   /* (else once it has got where it is going) */
        else {
            if (l->at == g.here) open_doors(l); else depart(g.calling, g.here);
            g.calling = -1;
        }
    }
    for (int i = 0; i < g.n; ++i) {
        Lift *l = &g.lift[i];
        const bool blocked = l->at == g.here && !p->fly && in_doorway(l, p->feet);
        switch (l->st) {
        case LS_OPENING:
            l->open += dt * SPEED_OPEN;
            if (l->open >= 1.0f) { l->open = 1.0f; l->st = LS_OPEN; l->hold = l->to >= 0 ? HOLD_CHOSEN : HOLD_OPEN; }
            break;
        case LS_OPEN:
            l->hold = blocked ? maxf(l->hold, HOLD_CHOSEN) : l->hold - dt;
            if (l->hold <= 0.0f) l->st = LS_SHUTTING;
            break;
        case LS_SHUTTING:
            if (blocked) { l->st = LS_OPENING; break; }
            l->open -= dt * SPEED_SHUT;
            if (l->open <= 0.0f) { l->open = 0.0f; l->st = LS_SHUT; }
            break;
        case LS_SHUT:
            if (l->to >= 0 && l->to != l->at) { if (g.rider == i) depart(i, l->to); else l->to = -1; }   /* (chosen, then left) */
            break;
        case LS_MOVING: {
            const char *why = "";
            if (g.rider == i && !ride_step(dt, &why)) turn_back(l, why);
            l->t += dt;
            const double from = l->y0, to = landing_y(l->to), y = l->t >= l->T ? to : from + (to - from) * (double)smoother(l->t / l->T);
            if (g.rider == i) {
                const double dy = y - l->y;
                p->feet[1] += dy; p->eye[1] += dy; carry[1] += dy;
            }
            if (g.rider == i) {
                const float stop = l->T - STOP_BEFORE;
                if (l->t - dt <= 0.0f) { g.joltT = 0.0f; g.joltBy = JOLT; }
                else if (l->t >= stop && l->t - dt < stop) { g.joltT = 0.0f; g.joltBy = JOLT_STOP; }
            }
            l->y = y;
            if (l->t < l->T) break;
            if (g.rider == i && !ride_ready()) g_ride.late += dt; else arrive(i, p, carry);
            break;
        }
        default: break;
        }
    }
    g.joltT += dt;
    p->eye[1] -= (double)(g.joltBy * jolt(g.joltT));   /* (player_update sets the eye afresh each frame) */
    return used;
}

bool lifts_update(Player *p, bool use, float dt, double carry[3]) {
    const double t0 = glfwGetTime();
    const bool used = update(p, use, dt, carry);
    g_ride.mine = (float)((glfwGetTime() - t0) * 1000.0);
    return used;
}

/* --------------------------------------------------------------- walking --- */

static Lift *lift_at(double x, double z, double feet, float *u, float *v) {
    if (!g.on || !g.ready || g.dead) return NULL;
    for (int i = 0; i < g.n; ++i) {
        Lift *l = &g.lift[i];
        if ((g.rider != i && (l->at != g.here || l->st == LS_MOVING || l->open <= 0.0f)) || fabs(feet - l->y) > 1.5) continue;
        to_car(l, x, z, u, v);
        const float a = fabsf(*u);
        if ((*v > 0.0f && *v < LIFT_SHAFT_DEEP + 0.1f && a < 1.25f) || (*v > -0.32f && *v <= 0.0f && a < LIFT_DOOR_HALF)) return l;
    }
    return NULL;
}

bool lifts_at(double x, double z, double feet, float *y) {
    float u, v;
    const Lift *l = lift_at(x, z, feet, &u, &v);
    if (!l || v <= 0.0f) return false;
    if (y) *y = (float)l->y + CAR_FLOOR;
    return true;
}

static void push_box(float *u, float *v, float u0, float u1, float v0, float v1, float r) {
    const float qu = clampf(*u, u0, u1), qv = clampf(*v, v0, v1), du = *u - qu, dv = *v - qv, d2 = du * du + dv * dv;
    if (d2 >= r * r) return;
    if (d2 > 1e-8f) { const float k = r / sqrtf(d2); *u = qu + du * k; *v = qv + dv * k; }
    else *u = u0 + u1 > 0.0f ? u0 - r : u1 + r;   /* inside it: back to the middle of the way */
}

bool lifts_collide(double *x, double *z, double feet, float r) {
    float u, v;
    const Lift *l = lift_at(*x, *z, feet, &u, &v);
    if (!l) return false;
    const float u0 = u, v0 = v, leaf = eased(l->open) * LIFT_TRAVEL, back = 0.125f;   /* the car's leaves' inner face */
    if (l->open <= 0.0f) { u = clampf(u, -LIFT_CAR_HALF + r, LIFT_CAR_HALF - r); v = clampf(v, LIFT_CAR_V0 + r, LIFT_CAR_V1 - r); }
    else
        for (int pass = 0; pass < 3; ++pass) {
            if (v > LIFT_CAR_V0) { u = clampf(u, -LIFT_CAR_HALF + r, LIFT_CAR_HALF - r); v = minf(v, LIFT_CAR_V1 - r); }
            push_box(&u, &v, LIFT_DOOR_HALF, 1.4f, 0.0f, LIFT_CAR_V0, r);
            push_box(&u, &v, -1.4f, -LIFT_DOOR_HALF, 0.0f, LIFT_CAR_V0, r);
            if (fabsf(u) + r > leaf && leaf < LIFT_DOOR_HALF - 0.03f)   /* the leaves: out by the side they are nearer */
                v = v < 0.5f * (LIFT_LEAF_V0 + back) ? minf(v, LIFT_LEAF_V0 - r) : maxf(v, back + r);
        }
    if (u != u0 || v != v0) {
        *x = l->c[0] + (double)(g.X[0] * u + g.Z[0] * v);
        *z = l->c[1] + (double)(g.X[1] * u + g.Z[1] * v);
    }
    return true;
}

/* -------------------------------------------------------------- the cars --- */

/* A module at o of car l's frame, its own axes the frame's ax, ay, az, scaled. */
static void put(const Lift *l, int module, int part, int lit, int film, const float o[3], const float ax[3], const float ay[3], const float az[3]) {
    if (g.ninst >= MAX_KIT) return;
    KitInst *k = &g.inst[g.ninst++];
    memset(k, 0, sizeof(*k));
    const float *A[4] = { ax, ay, az, o };
    for (int c = 0; c < 4; ++c) {
        k->xf[c] = g.X[0] * A[c][0] + g.Z[0] * A[c][2];
        k->xf[4 + c] = A[c][1];
        k->xf[8 + c] = g.X[1] * A[c][0] + g.Z[1] * A[c][2];
    }
    k->xf[3] += (float)(l->c[0] - g.cx * (double)CHUNK_SIZE); k->xf[7] += (float)g.base; k->xf[11] += (float)(l->c[1] - g.cz * (double)CHUNK_SIZE);
    k->module = (uint16_t)module; k->part = (uint8_t)part;
    k->flags = (uint16_t)((lit ? 1 : 0) | film << 8);
    k->show = NB_SHOW_ALWAYS;
    k->base = (float)g.base;
    k->seed = l->seed;
}
static void slab(const Lift *l, int module, int part, int lit, float x0, float x1, float y0, float y1, float z0, float z1) {
    const float o[3] = { 0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1) }, ax[3] = { fabsf(x1 - x0), 0, 0 }, ay[3] = { 0, y1 - y0, 0 }, az[3] = { 0, 0, z1 - z0 };
    put(l, module, part, lit, 0, o, ax, ay, az);
}
static void box(const Lift *l, int finish, float x0, float x1, float y0, float y1, float z0, float z1) { slab(l, PMK_O_BOX, finish, 0, x0, x1, y0, y1, z0, z1); }
/* A button, w x h and d thick, on a wall whose way out is (nx, nz). */
static void says(const Lift *l, int what, int part, bool lit, float x, float y, float z, float w, float h, float d, float nx, float nz) {
    const float o[3] = { x, y, z }, ax[3] = { nz * w, 0, -nx * w }, ay[3] = { 0, h, 0 }, az[3] = { nx * d, 0, nz * d };
    put(l, PMK_O_LIFT, part, lit, what, o, ax, ay, az);
}
/* How many figures bank b's indicators have: as many as the floors its own lifts go to need. */
static int figures_of(const Bank *b) {
    const int highest = b->l.to > b->l.hi - 1 ? b->l.to : b->l.hi - 1;
    return nixie_figures(floor_number(b->from), floor_number(highest));
}
/* A floor indicator of so many figures, its plate `high` and its middle at (x, y) on a wall at z whose way out is (0, nz) or (nx, 0): what is said, an arrow. */
static void indicator(const Lift *l, int figures, int what, int part, float x, float y, float z, float high, float nx, float nz) {
    const float o[3] = { x, y, z }, ax[3] = { nz * high, 0, -nx * high }, ay[3] = { 0, high, 0 }, az[3] = { nx * high, 0, nz * high };
    put(l, PMK_O_NIXIE + figures - 1, part, true, what | NIXIE_FIGURES(figures), o, ax, ay, az);
}
static int said(int floor_) { return floor_ == LIFT_LOBBY ? LIFT_SAYS_LOBBY : floor_ < LIFT_LOBBY ? LIFT_SAYS_BASEMENT : floor_number(floor_) < LIFT_SAYS_BASEMENT ? floor_number(floor_) : LIFT_SAYS_NONE; }
static int shown_now(const Lift *l) { return said(l->st == LS_MOVING ? floor_at(l->y) : landing_floor(l->at)); }
static int heading(const Lift *l) {
    if (l->st == LS_MOVING) return landing_y(l->to) > l->y0 ? LIFT_UP : LIFT_DOWN;
    return l->to < 0 || l->to == l->at ? 0 : l->to > l->at ? LIFT_UP : LIFT_DOWN;
}

/* A car: dark stone underfoot, brushed steel in three panels a side with shadow gaps between, a dark wood back with a rail, a lit
 * ceiling, its doors, what floor it is at over them, and its buttons. Kept, but worn, as the finishes are (office.glsl officeBox). */
static void build_car(const Lift *l) {
    const float H = LIFT_CAR_HALF, z0 = LIFT_CAR_V0, z1 = LIFT_CAR_V1, w = LIFT_DOOR_HALF, h = LIFT_DOOR_H, f = CAR_FLOOR, top = LIFT_CAR_H;
    const int steel = OFFICE_PLAIN_STEEL, dark = OFFICE_PLAIN_DARK, frame = OFFICE_PLAIN_MULLION;
    box(l, OFFICE_PLAIN_MARBLE, -H - 0.02f, H + 0.02f, -0.06f, f, z0 - 0.02f, z1 + 0.02f);
    box(l, steel, -w - 0.01f, w + 0.01f, -0.06f, f, 0.088f, z0 - 0.02f);   /* its sill */
    /* the walls: a dark shell, its panels standing 3 cm off it, a kick plate under them */
    for (int k = 0; k < 2; ++k) {
        const float s = k ? 1.0f : -1.0f, a = s * H, b = s * (H + 0.03f), c = s * (H + 0.05f), len = (z1 - z0) / 3.0f;
        box(l, dark, b, c, 0.0f, top + 0.04f, z0 - 0.02f, z1 + 0.05f);
        box(l, dark, a, b, f, 0.11f, z0, z1);
        for (int i = 0; i < 3; ++i) box(l, steel, a, b, 0.118f, top - 0.05f, z0 + (float)i * len + 0.004f, z0 + (float)(i + 1) * len - 0.004f);
    }
    box(l, dark, -H - 0.05f, H + 0.05f, 0.0f, top + 0.04f, z1 + 0.03f, z1 + 0.05f);
    box(l, dark, -H, H, f, 0.11f, z1, z1 + 0.03f);
    for (int i = 0; i < 3; ++i) box(l, OFFICE_PLAIN_WOOD, -H + (float)i * 0.6f + 0.004f, -H + (float)(i + 1) * 0.6f - 0.004f, 0.118f, top - 0.05f, z1, z1 + 0.03f);
    box(l, steel, -H + 0.10f, H - 0.10f, 0.90f, 0.935f, z1 - 0.065f, z1 - 0.045f);   /* the rail, on its brackets */
    for (int i = -1; i <= 1; ++i) box(l, frame, (float)i * 0.62f - 0.012f, (float)i * 0.62f + 0.012f, 0.905f, 0.93f, z1 - 0.046f, z1 + 0.004f);
    /* the front: a post either side of the doors and the header over them, sealed behind the leaves' edges */
    for (int k = 0; k < 2; ++k) {
        const float s = k ? 1.0f : -1.0f;
        box(l, steel, s * w, s * (H + 0.05f), f - 0.01f, top + 0.04f, 0.132f, z0);
        box(l, dark, s * (w + 0.012f), s * (w + 0.12f), 0.0f, h + 0.1f, 0.080f, 0.133f);
    }
    box(l, steel, -w, w, h, top + 0.04f, 0.132f, z0);
    box(l, dark, -w - 0.012f, w + 0.012f, h + 0.012f, h + 0.14f, 0.080f, 0.133f);
    /* the ceiling: a steel frame round a lit sheet */
    const float p = 0.65f, q0 = z0 + 0.22f, q1 = z1 - 0.18f;
    box(l, dark, -H - 0.05f, H + 0.05f, top + 0.02f, top + 0.05f, 0.08f, z1 + 0.05f);
    box(l, steel, -H, -p, top - 0.02f, top + 0.02f, z0, z1);
    box(l, steel, p, H, top - 0.02f, top + 0.02f, z0, z1);
    box(l, steel, -p, p, top - 0.02f, top + 0.02f, z0, q0);
    box(l, steel, -p, p, top - 0.02f, top + 0.02f, q1, z1);
    slab(l, PMK_O_GLOW, 1, 1, -p, p, top + 0.008f, top + 0.02f, q0, q1);
    /* its leaves, with the landing's; and the rubber where they meet */
    const float e = eased(l->open) * LIFT_TRAVEL;
    const uint32_t leaf0 = g.ninst;
    box(l, steel, 0.0015f + e, w + 0.01f + e, f + 0.004f, h + 0.01f, 0.100f, 0.125f);
    box(l, steel, -w - 0.01f - e, -0.0015f - e, f + 0.004f, h + 0.01f, 0.100f, 0.125f);
    for (uint32_t i = leaf0; i < g.ninst; ++i) { g.inst[i].flags |= OFFICE_LIT_MOVES; g.inst[i].seed += i - leaf0; }
    if (e <= 0.0f) box(l, dark, -0.0015f, 0.0015f, f + 0.004f, h + 0.01f, 0.104f, 0.120f);
    /* the floor it is at: over the doors, and over its buttons */
    const int now = shown_now(l), way = heading(l), figures = figures_of(cur());
    indicator(l, figures, way, now, 0.0f, 0.5f * (h + top - 0.02f), z0, CAR_PLATE, 0.0f, 1.0f);
    const Panel q = panel();
    const float pw = (float)q.cols * q.pitch, ph = (float)q.rows * q.pitch, zm = q.z0 + 0.5f * pw, hw = 0.5f * maxf(pw + 0.07f, NIXIE_WIDTH(figures) * PANEL_PLATE + 0.024f);
    box(l, steel, H - 0.012f, H + 0.004f, q.y0 - 0.04f, q.y0 + ph + 0.15f, zm - hw, zm + hw);
    indicator(l, figures, way, now, H - 0.012f, q.y0 + ph + 0.075f, zm, PANEL_PLATE, -1.0f, 0.0f);
    for (int j = 0; j < leg()->nstop; ++j) {
        float z, y;
        button(&q, j, &z, &y);
        const bool aim = g.rider == (int)(l - g.lift) && g.aim == j;
        says(l, LIFT_BUTTON | (aim ? LIFT_AIMED : 0), said(landing_floor(j)), l->to == j, H - 0.0155f, y, z, q.pitch * 0.86f, q.pitch * 0.86f, 0.009f, -1.0f, 0.0f);
    }
}

static void landing_kit(const Lift *l, int figures, int way, int part, int call, bool lit) {
    indicator(l, figures, way, part, 0.0f, 0.5f * (LIFT_DOOR_H + LIFT_CASE_H), -LIFT_CASE_OUT, NIXIE_LANDING_H, 0.0f, -1.0f);
    says(l, call, LIFT_SAYS_NONE, lit, l->side * LIFT_BUTTON_U, LIFT_BUTTON_Y, -0.018f, 0.062f, 0.062f, 0.014f, 0.0f, -1.0f);
}
/* A landing's own: what its lamp says over the doors, and its call button. */
static void build_landing(const Lift *l, int i) {
    const bool works = g.ready && !g.dead;
    const int last = works ? leg()->nstop - 1 : 1;
    const bool lit = g.calling == i || (works && l->st == LS_MOVING && l->to == g.here);
    landing_kit(l, figures_of(cur()), works ? heading(l) : 0, works ? shown_now(l) : LIFT_SAYS_NONE, LIFT_CALL | (g.here < last ? LIFT_UP : 0) | (g.here > 0 ? LIFT_DOWN : 0), lit);
}

/* What the lamps of the other banks at the walker's landing say, and their call buttons. */
static void build_others(void) {
    if (!g.ready) return;
    const float in[2] = { g.Z[0], g.Z[1] };
    for (int k = 0; k < g.nall; ++k) {
        const Bank *b = &g.all[k];
        if (k == g.cur || !opens_here(b)) continue;
        const CityVisit *v = visit_of(&b->l);
        static LiftLegs legs;
        const bool works = v && bank_leg(v, b, LIFT_LOBBY, &legs);
        axes(door_in(b));
        for (int i = 0; i < b->l.n; ++i) {
            Lift l;
            memset(&l, 0, sizeof(l));
            l.c[0] = door_at(b, i)[0]; l.c[1] = door_at(b, i)[1];
            l.side = plate_side(door_along(b));
            l.seed = hash_combine(b->l.key[0], (uint32_t)i);
            landing_kit(&l, figures_of(b), 0, works ? said(waits_at(b, i, &legs.leg[0])) : LIFT_SAYS_NONE, LIFT_CALL | (b->from == g.floor ? LIFT_UP : LIFT_DOWN), g.want == k && g.wantLift == i);
        }
    }
    axes(in);
}

/* The cars' light table: a room over both of their places, black all round, the core solid between them, a panel in each one's
 * ceiling. Laid out again only when they stand elsewhere. */
static void light_cars(void) {
    const double at[4] = { g.lift[0].c[0], g.lift[0].c[1], g.n > 1 ? g.lift[1].c[0] : 0.0, g.n > 1 ? g.lift[1].c[1] : 0.0 };
    if (g.nrecs && memcmp(at, g.lit, sizeof(at)) == 0) return;
    memcpy(g.lit, at, sizeof(at));
    static OfficeFloor f;
    static OfficeBuild o;
    static OfficeLight light[2];
    memset(&f, 0, sizeof(f)); memset(&o, 0, sizeof(o)); memset(light, 0, sizeof(light));
    float u1 = 0.0f, v1 = 0.0f;
    if (g.n > 1) to_car(&g.lift[0], g.lift[1].c[0], g.lift[1].c[1], &u1, &v1);
    const float lo = minf(u1, 0.0f), hi = maxf(u1, 0.0f), W = LIFT_CAR_HALF + 0.05f;
    f.a = hi - lo + 2.0f * W; f.b = LIFT_CAR_V1 + 0.05f;
    if (hi - lo > 2.0f * W + 0.12f) { f.nblock = 1; f.block[0] = (OfficeBlock){ 2.0f * W, -1.0f, f.a - 2.0f * W, f.b + 1.0f, true }; }
    o.light = light; o.nlight = g.n;
    o.ceil = o.top = LIFT_CAR_H;
    for (int i = 0; i < g.n; ++i) {
        OfficeLight *q = &light[i];
        q->kind = OL_PANEL; q->kelvin = 1;
        q->p[0] = (i ? u1 : 0.0f) - lo + W; q->p[1] = LIFT_CAR_H - 0.03f; q->p[2] = 0.5f * (LIFT_CAR_V0 + LIFT_CAR_V1) + 0.02f;
        q->along[0] = 1.0f; q->out[1] = 1.0f;
        q->len = 1.1f; q->lumens = CAR_LUMENS;
        q->id = (uint32_t)i;
    }
    OfficeStand s;
    s.x = (float)(g.lift[0].c[0] + (double)(g.X[0] * (lo - W)) - g.cx * (double)CHUNK_SIZE); s.y = (float)g.base;
    s.z = (float)(g.lift[0].c[1] + (double)(g.X[1] * (lo - W)) - g.cz * (double)CHUNK_SIZE);
    s.xx = g.X[0]; s.xz = g.X[1]; s.zx = g.Z[0]; s.zz = g.Z[1];
    g.nrecs = office_light_table(&f, &o, &s, 1.0f, cur()->l.key[0], 0, g.recs, LIFT_LIGHT_RECS);
    if (!g.nrecs) { fprintf(stderr, "lifts: a car's lights overrun their table\n"); return; }
    g.recs[17] |= 15u;   /* no glass: black all round */
    for (uint32_t c = 0; c < g.recs[12] * g.recs[13]; ++c) {
        const float back[4] = { CAR_BOUNCE * 1.20f, CAR_BOUNCE * 0.97f, CAR_BOUNCE * 0.70f, 0.0f };
        memcpy(&g.recs[(size_t)(g.recs[15] + c) * 4], back, sizeof(back));
    }
    g.version++;
}

void lifts_light(bool settled) { g_ride.lit = settled; }

void lifts_frame(ChunkSystem *cs, const Player *p) {
    for (int i = 0; i < FLOOR_LIFTS; ++i) office_floor_leaves(i, 0.0f);
    g_ride.city = chunks_stats(cs);
    if (!g.on) { chunks_set_lift(cs, NULL); return; }
    const double t0 = glfwGetTime();
    g.ninst = 0;
    g.ncar = 0;
    const bool works = g.ready && !g.dead;
    const double y = g.rider >= 0 ? g.lift[g.rider].y : floor_y(g.floor);
    for (int i = 0; i < g.n; ++i) {
        const Lift *l = &g.lift[i];
        const bool here = works && l->st != LS_MOVING && l->at == g.here;
        if (here && l->fl >= 0) office_floor_leaves(l->fl, eased(l->open));
        if (g.rider == i || (here && l->open > 0.0f)) { build_car(l); if (g.ncar < 2) g.car[g.ncar++] = i; }
        if (g.here >= 0) build_landing(l, i);
    }
    if (shared()) build_others();
    light_cars();
    bool shut = false;
    if (g.rider >= 0) {
        float u, v;
        to_car(&g.lift[g.rider], p->eye[0], p->eye[2], &u, &v);
        shut = g.lift[g.rider].open <= 0.0f && v > 0.13f;
    }
    ChunksLift c = { g.cx, g.cz, g.inst, g.ninst, g.recs, g.nrecs, g.version, (float)(y - g.base), shut, false, false, { 0.0, 0.0, 0.0 }, { 0.0f, 0.0f }, p->fovY };
    if (g_ride.on && g.rider >= 0) {   /* the walker's eye once it is there, and out of its doors */
        const Lift *l = &g.lift[g.rider];
        c.ahead = true;
        c.high = landing_floor(l->to) != LIFT_LOBBY;
        c.eye[0] = p->eye[0]; c.eye[1] = p->eye[1] - l->y + landing_y(l->to); c.eye[2] = p->eye[2];
        c.dir[0] = -g.Z[0]; c.dir[1] = -g.Z[1];
        g_ride.own = maxf(g_ride.own, g_ride.mine + (float)((glfwGetTime() - t0) * 1000.0));
    }
    c.ncar = g.ncar;
    for (int i = 0; i < g.ncar; ++i) {   /* EI7a: the light probes of each car built */
        const Lift *l = &g.lift[g.car[i]];
        ProbeBox *b = &c.probes[i];
        c.car[i] = (uint32_t)g.car[i] + 1u;
        b->grid = probe_box(2.0f * LIFT_CAR_HALF, LIFT_CAR_H, LIFT_CAR_V1 - LIFT_CAR_V0, 0.7f, 3);
        b->at[0] = (float)(l->c[0] - (double)(g.X[0] * LIFT_CAR_HALF) + (double)(g.Z[0] * LIFT_CAR_V0) - g.cx * (double)CHUNK_SIZE); b->at[1] = (float)g.base;
        b->at[2] = (float)(l->c[1] - (double)(g.X[1] * LIFT_CAR_HALF) + (double)(g.Z[1] * LIFT_CAR_V0) - g.cz * (double)CHUNK_SIZE);
        b->ax[0] = g.X[0]; b->ax[1] = g.X[1]; b->ax[2] = g.Z[0]; b->ax[3] = g.Z[1];
        b->off = NULL;
    }
    chunks_set_lift(cs, &c);
}

int lifts_doors_frame(uint32_t *keys, float (*state)[4], int n) {
    if (!g.on || !in_lobby() || !g.ready || g.dead) return n;
    for (int i = 0; i < g.n; ++i) {
        const Lift *l = &g.lift[i];
        if (l->at != 0 || l->open <= 0.0f) continue;
        const int k = n < DOOR_SLOTS ? n++ : DOOR_SLOTS - 1 - i;   /* (the farthest doors give way) */
        keys[k] = cur()->l.key[i];
        state[k][0] = eased(l->open);
        state[k][1] = state[k][2] = state[k][3] = 0.0f;
    }
    return n;
}

/* ------------------------------------------------------------ the script --- */

#define LIFT_EYE   1.68f   /* player.c EYE_HEIGHT */
#define STREET_OUT 7.0f    /* the script starts this far before the doors' steps (m) */
#define ACROSS     100     /* the step between two rides of a trip */

static struct {
    bool  on, held, over, ok, back;   /* back: bound for the lobby */
    int   trip;               /* 0 to the floor asked for, then to another, to the first again, then back */
    int   floor, stop, step;
    int   section;            /* the section of the building it is of, */
    int   ride;               /* the floor this ride is to, */
    int   floor0;             /* the floor asked for, */
    uint32_t hash;            /* and what it was made of the first time */
    float gave;               /* how far the eye was thrown as this trip set off, */
    float stopped;            /* and as it stopped */
    float t;                  /* s in this step */
    WalkRoute way;            /* from before the lifts out to the pavement (EI8), */
    int   leg;                /* the point of it bound for: in at the start, out again at the end */
    bool  out;                /* on the way out */
    float walked;             /* s on the way */
    WalkRoute across;         /* EI9c2: where lifts are changed, from one bank's hall to that of the next, */
    int   next, acrossLeg;    /* bank `next` (-1: not crossing), and the point of it bound for */
} s;

static void next_step(void) { s.step++; s.t = 0.0f; fflush(stdout); }
static bool first(void) { return s.trip == 0; }
/* The floor to go on to: the end of the leg farther from this one. */
static int another(int floor_) {
    const int lo = leg()->stop[1], hi = leg()->stop[leg()->nstop - 1];
    return hi - floor_ > floor_ - lo ? hi : lo;
}
static void at_stage(int stage) { if (s.stop == stage) s.held = true; }
/* Where the trip is to, and the landing this ride goes to for it: that, or where the lifts are changed on the way. -1: the bank worked goes to neither. */
static int bound_for(void) { return s.back ? LIFT_LOBBY : s.floor; }
static int ride_to(void) {
    if (!g.ready || g.dead) return -1;
    const int k = s.back || cur()->l.section == s.section ? landing_of(bound_for()) : -1;
    return k >= 0 ? k : g.v.change && g.floor != g.v.change ? landing_of(g.v.change) : -1;
}

bool lifts_script_start(double x, double z, int floor_, int stage, Player *p, char *why, size_t whySize) {
    static CityVisit v;
    double cam[5];
    if (!city_visit_at(x, z, floor_, g_share, &v)) { snprintf(why, whySize, "no tower at (%.1f, %.1f)", x, z); return false; }
    if (v.why) { snprintf(why, whySize, "it can't be visited: %s", CITY_VISIT_NAMES[v.why]); return false; }
    bool stops = v.change && floor_ == v.change;
    for (int i = 0; i < v.nfloor; ++i) stops = stops || v.floor[i] == floor_;
    if (!stops) { snprintf(why, whySize, "its lifts don't stop at floor %d", floor_); return false; }
    city_visit_lifts_view(&v, city_visit_first(&v, floor_), 1.5f, cam);   /* (nearer than any gate) */
    p->feet[0] = cam[0]; p->feet[2] = cam[1]; p->feet[1] = (double)(v.t.base + v.lobbyY);
    p->yaw = (float)(cam[2] * PI_F / 180.0); p->pitch = 0.0f; p->fly = false;
    memset(&s, 0, sizeof(s));
    s.on = true; s.floor = s.floor0 = floor_; s.stop = stage; s.section = v.t.section; s.next = -1;
    /* From the pavement, in by the doors (EI8): the way there is found from the lifts out. */
    WalkRoute *w = &s.way;
    if (walk_route_out(p->feet[0], p->feet[2], p->feet[1], STREET_OUT, true, false, w)) {
        const double *a = w->at[w->n - 1], *b = w->at[w->inside];
        s.leg = w->n - 1;
        p->feet[0] = a[0]; p->feet[2] = a[1];
        p->feet[1] = (double)city_ground_y(a[0], a[1]) + 1.0;   /* (they drop onto it) */
        p->yaw = atan2f((float)(b[0] - a[0]), -(float)(b[1] - a[1])); p->pitch = 0.18f;
        printf("lift script: %.0f m from the pavement to the lifts%s, by %d points\n", w->length, w->revolving ? ", through a revolving door" : "", w->n);
    } else printf("lift script: NO WAY in from the street: it starts in the lobby\n");
    return true;
}

/* Turns towards a point in the world; true once it looks there. */
static bool look_at(Player *p, double x, double y, double z, float dt) {
    const float dx = (float)(x - p->eye[0]), dz = (float)(z - p->eye[2]), dy = (float)(y - p->eye[1]);
    float dyaw = atan2f(dx, -dz) - p->yaw;
    while (dyaw > PI_F) dyaw -= 2.0f * PI_F;
    while (dyaw < -PI_F) dyaw += 2.0f * PI_F;
    const float dp = atan2f(dy, sqrtf(dx * dx + dz * dz)) - p->pitch, m = 3.0f * dt;
    p->yaw += clampf(dyaw, -m, m); p->pitch += clampf(dp, -m, m);
    return fabsf(dyaw) < 0.004f && fabsf(dp) < 0.004f;
}
/* ...towards a point of lift l's frame. */
static bool look(Player *p, const Lift *l, float u, float v, float y, float dt) {
    return look_at(p, l->c[0] + (double)(g.X[0] * u + g.Z[0] * v), l->y + (double)y, l->c[1] + (double)(g.X[1] * u + g.Z[1] * v), dt);
}
static bool walk_to(const Player *p, PlayerInput *in, double x, double z) {
    const float dx = (float)(x - p->feet[0]), dz = (float)(z - p->feet[2]), d = sqrtf(dx * dx + dz * dz);
    if (d < 0.08f) return true;
    const float sy = sinf(p->yaw), cy = cosf(p->yaw), k = minf(d / 0.35f, 1.0f) / d;
    in->moveZ = (dx * sy - dz * cy) * k; in->moveX = (dx * cy + dz * sy) * k;
    return false;
}
static bool walk(const Player *p, PlayerInput *in, const Lift *l, float u, float v) {
    return walk_to(p, in, l->c[0] + (double)(g.X[0] * u + g.Z[0] * v), l->c[1] + (double)(g.X[1] * u + g.Z[1] * v));
}
/* Along a way, to its last point or to its first; true once there. */
static bool walk_way(Player *p, PlayerInput *in, const WalkRoute *w, int *leg_, bool on, float dt) {
    const int end = on ? w->n - 1 : 0, by = on ? 1 : -1;
    const double *at = w->at[*leg_];
    if (hypot(at[0] - p->feet[0], at[1] - p->feet[2]) > 0.6) look_at(p, at[0], p->feet[1] + (double)LIFT_EYE, at[1], dt);
    s.walked += dt;
    if (!walk_to(p, in, at[0], at[1])) return false;
    if (*leg_ == end) return true;
    *leg_ += by; s.t = 0.0f;
    return false;
}
/* Where lifts are changed: to the hall of the bank that goes on to where the trip is to, which is then the nearest and so the one that is worked; or where the
 * halls stand so close that the last one is nearer, its button pressed. */
static void walk_across(Player *p, PlayerInput *in, bool *use, float dt) {
    if (s.next < 0) {
        static LiftLegs legs;
        for (int k = 0; k < g.nall && s.next < 0; ++k) {
            const Bank *b = &g.all[k];
            const CityVisit *v = visit_of(&b->l);
            if (opens_here(b) && v && (s.back || b->l.section == s.section) && bank_leg(v, b, LIFT_LOBBY, &legs) && lift_leg_stops(&legs.leg[0], bound_for())) s.next = k;
        }
        if (s.next < 0) { printf("lift script: no bank goes on from floor %d to %d\n", g.floor, bound_for()); s.over = true; return; }
        const Bank *b = &g.all[s.next];
        const float *in_ = door_in(b);
        if (!walk_route_to(p->feet[0], p->feet[2], p->feet[1], b->c[0][0] - 1.5 * (double)in_[0], b->c[0][1] - 1.5 * (double)in_[1], &s.across)) {
            printf("lift script: NO WAY across floor %d to bank %d's lifts\n", g.floor, b->l.bank);
            s.over = true;
            return;
        }
        s.acrossLeg = 0; s.walked = 0.0f;
    }
    if (!walk_way(p, in, &s.across, &s.acrossLeg, true, dt)) return;
    if (g.cur != s.next) {
        const Bank *b = &g.all[s.next];
        const double u = (double)LIFT_BUTTON_U;
        if (g.want < 0 && look_at(p, b->c[0][0] + u * (double)b->along[0], p->feet[1] + (double)LIFT_BUTTON_Y, b->c[0][1] + u * (double)b->along[1], dt)) *use = true;
        return;
    }
    if (!g.ready) return;
    printf("lift script: across floor %d to bank %d of section %d, %.0f m in %.1f s\n", g.floor, cur()->l.bank, cur()->l.section, s.across.length, s.walked);
    s.next = -1; s.step = 1; s.t = 0.0f;
}
/* Whether the walker stands where they should at that end of the ride. */
static bool script_there(const Player *p, int floor_) {
    float y;
    if (floor_ == LIFT_LOBBY) return !office_floor_at(p->feet[0], p->feet[2], p->feet[1], 0.0, NULL) && fabs(p->feet[1] - (double)cur()->l.y) < 0.1;
    return office_floor_at(p->feet[0], p->feet[2], p->feet[1], 0.0, &y) && fabs(p->feet[1] - (double)y) < 0.1 && office_floor_open_now() == floor_;
}

void lifts_script(Player *p, PlayerInput *in, bool *use, bool ready, float dt) {
    if (!s.on || s.held || s.over) return;
    s.t += dt;
    if (s.t > 40.0f && s.step > 0) {
        printf("lift script: stuck at step %d%s, feet %.2f %.2f %.2f\n", s.step, s.back ? " on the way back" : "", p->feet[0], p->feet[1], p->feet[2]);
        if (s.step == ACROSS && s.next >= 0) {
            printf("lift script: bound for bank %d of section %d, its doors at %.2f %.2f, by", g.all[s.next].l.bank, g.all[s.next].l.section, g.all[s.next].c[0][0], g.all[s.next].c[0][1]);
            for (int i = 0; i < s.across.n; ++i) printf("%s %.2f %.2f", i == s.acrossLeg ? " ->" : i ? "," : "", s.across.at[i][0], s.across.at[i][1]);
            printf("; at bank %d\n", cur()->l.bank);
        }
        s.over = true;
        return;
    }
    if (s.out) {
        if (!walk_way(p, in, &s.way, &s.leg, true, dt)) return;
        bool inside;
        player_stands(p->feet[0], p->feet[2], p->feet[1], &inside);
        printf("lift script: %s in %.1f s\n", inside ? "NOT out on the pavement" : "out on the pavement again", s.walked);
        s.over = true; s.ok = !inside;
        return;
    }
    if (s.step == 0) {
        if (s.leg > 0) {   /* still on the way in */
            if (!ready && s.walked == 0.0f) { s.t = 0.0f; return; }
            if (s.t > 40.0f) { printf("lift script: stuck on the way in, at %.2f %.2f %.2f\n", p->feet[0], p->feet[1], p->feet[2]); s.over = true; return; }
            if (s.stop == LSTAGE_STREET) { s.held = true; return; }
            if (s.stop == LSTAGE_DOORS && s.leg < s.way.inside) { s.held = true; return; }
            walk_way(p, in, &s.way, &s.leg, false, dt);
            return;
        }
        if (s.way.n && !walk_way(p, in, &s.way, &s.leg, false, dt)) return;
        if (ready && g.on && g.ready && (g.dead || ride_to() > 0)) {   /* (the bank to take for the floor, which they stand before) */
            if (s.way.n) printf("lift script: in from the street in %.1f s: feet %.2f %.2f %.2f\n", s.walked, p->feet[0], p->feet[1], p->feet[2]);
            s.over = g.dead; next_step();
        }
        return;
    }
    if (s.step == ACROSS) { walk_across(p, in, use, dt); return; }
    const Lift *l = &g.lift[0];
    const int to = s.step > 9 ? l->st == LS_MOVING ? l->to : l->at : ride_to();
    if (to < 0) { printf("lift script: these lifts don't go to floor %d\n", bound_for()); s.over = true; return; }
    const float side = 0.35f * l->side;
    float z, y;
    switch (s.step) {
    case 1: { const bool there = walk(p, in, l, side, first() ? -1.5f : -1.35f); if (look(p, l, 0.0f, 0.0f, 1.45f, dt) && there) { at_stage(!in_lobby() && g.change >= 0 ? LSTAGE_NEXT : first() ? LSTAGE_LOBBY : LSTAGE_LANDING); next_step(); } break; }
    case 2: { const bool there = walk(p, in, l, side, -1.35f); if (look(p, l, 0.0f, 0.3f, 1.35f, dt) && there) { *use = true; next_step(); } break; }
    case 3: if (l->st == LS_OPEN) { if (first()) at_stage(LSTAGE_OPEN); next_step(); } break;
    case 4: look(p, l, 0.0f, 1.9f, 1.4f, dt); if (walk(p, in, l, 0.0f, -0.6f)) next_step(); break;
    case 5: look(p, l, 0.0f, 4.0f, 1.4f, dt); if (walk(p, in, l, -0.15f, 1.15f)) next_step(); break;
    case 6: if (look(p, l, 0.0f, -4.0f, 1.45f, dt)) { if (first()) at_stage(LSTAGE_IN); next_step(); } break;
    case 7: {
        const Panel q = panel();
        button(&q, to, &z, &y);
        if (look(p, l, LIFT_CAR_HALF - 0.02f, z, y, dt) && s.t > 0.5f) { if (first()) at_stage(g.change < 0 ? LSTAGE_PANEL : LSTAGE_GOES_ON); next_step(); }
        break;
    }
    case 8:
        if (g.aim != to) { printf("lift script: points at landing %d's button, not %d's\n", g.aim, to); s.over = true; return; }
        s.ride = landing_floor(to);
        *use = true; next_step(); break;
    case 9: look(p, l, 0.12f, 0.0f, 1.75f, dt);
        if (l->st == LS_MOVING) { const float e = (float)(p->eye[1] - p->feet[1]) - LIFT_EYE; if (fabsf(e) > fabsf(s.gave)) s.gave = e; }
        if (l->st == LS_MOVING && l->t > 0.55f * l->T) { if (first()) at_stage(LSTAGE_RIDE); next_step(); } break;
    case 10:
        { const float e = (float)(p->eye[1] - p->feet[1]) - LIFT_EYE; if (fabsf(e) > fabsf(s.stopped)) s.stopped = e; }
        if (l->st == LS_MOVING) {   /* watching the panel till the doors open: the city must be there unlooked for */
            const Panel q = panel();
            button(&q, to, &z, &y);
            look(p, l, LIFT_CAR_HALF - 0.02f, z, y, dt);
            break;
        }
        look(p, l, 0.0f, -4.0f, 1.45f, dt); if (l->st == LS_OPEN) { if (first() && g.floor == bound_for()) at_stage(LSTAGE_ARRIVE); next_step(); } break;
    case 11: look(p, l, 0.0f, -6.0f, 1.45f, dt); if (walk(p, in, l, 0.0f, -0.6f)) next_step(); break;
    case 12: if (walk(p, in, l, 0.0f, -1.35f)) next_step(); break;
    case 13:
        if (look(p, l, 0.0f, -6.0f, 1.45f, dt) && l->st == LS_SHUT) {
            const bool there = script_there(p, s.ride), half = s.ride != bound_for();
            printf("lift script: %s %d, %s: feet %.2f %.2f %.2f; the eye gave %+.3f m as it set off, %+.3f as it stopped\n", half ? "out where lifts are changed, floor" : s.back ? "back in the lobby, floor" : "out on floor", s.ride,
                   there ? "all right" : "NOT where it should be", p->feet[0], p->feet[1], p->feet[2], s.gave, s.stopped);
            printf("lift script: in the 2 s after the doors began to open: the longest frame %.1f ms, at most %d parts of the city in the view out still to come\n", g_ride.after, g_ride.missing);
            if (!there) { s.over = true; return; }
            if (half) { at_stage(LSTAGE_CHANGE); s.step = ACROSS; s.t = s.gave = s.stopped = 0.0f; return; }
            if (!s.back && s.floor == s.floor0) {
                if (!first()) {
                    printf("lift script: floor %d again: %08x, %s\n", s.floor, office_floor_hash(), office_floor_hash() == s.hash ? "the same" : "NOT the floor it was");
                    if (office_floor_hash() != s.hash) { s.over = true; return; }
                }
                s.hash = office_floor_hash();
            }
            if (s.back) at_stage(LSTAGE_BACK); else if (first()) at_stage(LSTAGE_OUT);
            if (s.back) {
                if (!s.way.n) { s.over = s.ok = true; return; }
                if (s.way.revolving && !walk_route_out(p->feet[0], p->feet[2], p->feet[1], STREET_OUT, false, true, &s.way)) {   /* by the drum's other half */
                    printf("lift script: NO WAY out to the street\n");
                    s.over = true; return;
                }
                s.out = true; s.leg = 0; s.t = s.walked = 0.0f;
                return;
            }
            if (first() && another(s.floor) != s.floor) s.floor = another(s.floor);
            else if (s.floor != s.floor0) s.floor = s.floor0;
            else s.back = true;
            s.trip++; s.step = 1; s.t = s.gave = s.stopped = 0.0f;
        }
        break;
    default: s.over = true; break;
    }
}

bool lifts_script_done(bool *ok) { *ok = s.held || s.ok; return s.on && (s.held || s.over); }
