#include "walk_route.h"
#include "layouts.h"
#include "interior.h"
#include "player.h"

#define CELL   0.1            /* the wide gate leaves a walker 36 cm, a lane 6 */
#define SIDE   900             /* cells across: 45 m each way */
#define SPARE  0.05            /* kept clear past the walker's own reach (m) */

typedef struct Node { float cost, past; int from; uint8_t state, in; } Node;   /* past: m since it came out; state: 0 not met, 1 met, 2 done */
typedef struct Heap { float cost; int at; } Heap;

static void heap_push(Heap *h, int *n, float cost, int at) {
    int i = (*n)++;
    while (i > 0 && h[(i - 1) / 2].cost > cost) { h[i] = h[(i - 1) / 2]; i = (i - 1) / 2; }
    h[i].cost = cost; h[i].at = at;
}
static int heap_pop(Heap *h, int *n) {
    const int top = h[0].at;
    const Heap last = h[--*n];
    int i = 0;
    for (;;) {
        int k = 2 * i + 1;
        if (k >= *n) break;
        if (k + 1 < *n && h[k + 1].cost < h[k].cost) ++k;
        if (h[k].cost >= last.cost) break;
        h[i] = h[k]; i = k;
    }
    h[i] = last;
    return top;
}

/* Revolving doors' drums: kept out of, or gone through by the half where the wings go the walker's way (out, or in from the street). */
typedef enum Drums { DRUMS_NONE, DRUMS_OUT, DRUMS_IN } Drums;

/* Whether a walker may stand there with a little to spare. */
static bool clear_at(double x, double z, double y, Drums drums, bool *in) {
    static const double D[5][2] = { { 0, 0 }, { SPARE, 0 }, { -SPARE, 0 }, { 0, SPARE }, { 0, -SPARE } };
    for (int k = 0; k < 5; ++k) if (!player_stands(x + D[k][0], z + D[k][1], y, k ? NULL : in)) return false;
    const int cx = (int)floor(x / CHUNK_SIZE), cz = (int)floor(z / CHUNK_SIZE);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const BlockLayout *L = layouts_get(cx + dx, cz + dz);
            for (int i = 0; i < L->ndoor; ++i)
                if (L->door[i].type == IE_REVOLVE) {
                    const LobbyDoor *d = &L->door[i];
                    const double ox = x - d->c[0], oz = z - d->c[1], inward = ox * d->n[1] - oz * d->n[0];   /* the wings turn from x to z; n points in */
                    if (hypot(ox, oz) < (double)d->radius && (drums == DRUMS_NONE || (drums == DRUMS_IN ? inward < 0.0 : inward > 0.0))) return false;
                }
        }
    return true;
}

static bool clear_line(const double a[2], const double b[2], double y, Drums drums) {
    const double d = hypot(b[0] - a[0], b[1] - a[1]);
    const int n = (int)ceil(d / 0.1);
    for (int i = 1; i < n; ++i) if (!clear_at(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n, y, drums, NULL)) return false;
    return true;
}

/* to: the point it is bound for, else (NULL) out through the doors. */
static bool search(double x, double z, double y, float out, const double *to_, Drums drums, WalkRoute *r) {
    Node *N = (Node *)calloc((size_t)SIDE * SIDE, sizeof(Node));
    Heap *H = (Heap *)malloc(sizeof(Heap) * (size_t)SIDE * SIDE * 8);
    int *back = (int *)malloc(sizeof(int) * (size_t)SIDE * SIDE);
    int nh = 0, best = -1;
    bool found = false;
    if (N && H && back) {
        const int start = (SIDE / 2) * SIDE + SIDE / 2;
        const int tu = to_ ? (int)lround((to_[0] - x) / CELL) + SIDE / 2 : 0, tv = to_ ? (int)lround((to_[1] - z) / CELL) + SIDE / 2 : 0;
#define LEFT(U, V) (to_ ? (float)CELL * hypotf((float)((U) - tu), (float)((V) - tv)) : 0.0f)   /* straight there, at least */
        N[start].state = 1; N[start].in = 1; N[start].from = -1;
        heap_push(H, &nh, LEFT(SIDE / 2, SIDE / 2), start);
        while (nh > 0) {
            const int at = heap_pop(H, &nh), i = at % SIDE, j = at / SIDE;
            if (N[at].state == 2) continue;
            N[at].state = 2;
            if (to_ && i == tu && j == tv) { best = at; break; }
            if (!to_ && !N[at].in && (best < 0 || N[at].past > N[best].past)) best = at;
            if (best >= 0 && N[best].past >= out) break;
            for (int dj = -1; dj <= 1; ++dj)
                for (int di = -1; di <= 1; ++di) {
                    const int u = i + di, v = j + dj, to = v * SIDE + u;
                    if ((!di && !dj) || u < 0 || v < 0 || u >= SIDE || v >= SIDE || N[to].state == 2) continue;
                    const float step = (float)CELL * (di && dj ? 1.41421356f : 1.0f), cost = N[at].cost + step;
                    if (N[to].state == 1 && cost >= N[to].cost) continue;
                    if (!N[to].state) {
                        bool in = false;
                        if (!clear_at(x + (u - SIDE / 2) * CELL, z + (v - SIDE / 2) * CELL, y, drums, &in)) { N[to].state = 2; continue; }
                        N[to].in = in || to_;
                    }
                    N[to].state = 1; N[to].cost = cost; N[to].from = at;
                    N[to].past = N[to].in ? 0.0f : N[at].past + step;
                    heap_push(H, &nh, cost + LEFT(u, v), to);
                }
        }
#undef LEFT
        if (best >= 0 && (to_ || N[best].past >= 2.0f)) {
            int n = 0;
            for (int at = best; at >= 0; at = N[at].from) back[n++] = at;
            /* pulled tight: from each point on to the farthest it can go straight to on the same side of the doors */
            r->n = 0; r->inside = 0; r->length = 0.0f; r->revolving = drums != DRUMS_NONE;
            int k = n - 1;
            found = true;
            for (;;) {
                double *p = r->at[r->n++];
                p[0] = x + (back[k] % SIDE - SIDE / 2) * CELL; p[1] = z + (back[k] / SIDE - SIDE / 2) * CELL;
                if (N[back[k]].in) r->inside = r->n - 1;
                if (r->n > 1) r->length += (float)hypot(p[0] - p[-2], p[1] - p[-1]);
                if (k == 0) break;
                if (r->n == WALK_ROUTE_MAX) { found = false; break; }
                int far_ = k - 1;
                for (int q = k - 2; q >= 0 && k - q < 400 && N[back[q]].in == N[back[k]].in; --q) {
                    const double b[2] = { x + (back[q] % SIDE - SIDE / 2) * CELL, z + (back[q] / SIDE - SIDE / 2) * CELL };
                    if (clear_line(p, b, y, drums)) far_ = q;
                }
                k = far_;
            }
        }
    }
    free(N); free(H); free(back);
    return found;
}

bool walk_route_out(double x, double z, double y, float out, bool in, bool drum, WalkRoute *r) {
    memset(r, 0, sizeof(*r));
    return (!drum && search(x, z, y, out, NULL, DRUMS_NONE, r)) || search(x, z, y, out, NULL, in ? DRUMS_IN : DRUMS_OUT, r);
}

bool walk_route_to(double x, double z, double y, double tx, double tz, WalkRoute *r) {
    const double to[2] = { tx, tz };
    memset(r, 0, sizeof(*r));
    return search(x, z, y, 0.0f, to, DRUMS_NONE, r);
}
