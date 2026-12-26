#include "lift_legs.h"
#include <stdlib.h>

/* See lift_legs.h. */

bool lift_leg_stops(const LiftLeg *l, int floor) {
    for (int i = 0; i < l->nstop; ++i) if (l->stop[i] == floor) return true;
    return false;
}

int lift_leg_add(LiftLegs *l, bool lobby, const int16_t *floors, int n) {
    if (l->n >= LIFT_MAX_LEGS || n + (lobby ? 1 : 0) < 2) return -1;
    LiftLeg *g = &l->leg[l->n];
    g->nstop = 0;
    if (lobby) g->stop[g->nstop++] = LIFT_LOBBY;
    for (int i = 0; i < n; ++i) {
        if (g->nstop >= LIFT_LEG_STOPS) return -1;
        if (lift_leg_stops(g, floors[i])) continue;
        int k = g->nstop++;
        for (; k > 0 && g->stop[k - 1] > floors[i]; --k) g->stop[k] = g->stop[k - 1];
        g->stop[k] = floors[i];
    }
    return l->n++;
}

int lift_leg_passes(const LiftLeg *l, int from, int to, int *blind) {
    const int lo = from < to ? from : to, hi = from < to ? to : from, all = hi > lo ? hi - lo - 1 : 0;
    int doors = 0;
    for (int i = 0; i < l->nstop; ++i) doors += l->stop[i] > lo && l->stop[i] < hi;
    if (blind) *blind = all - doors;
    return all;
}

int lift_route(const LiftLegs *l, int from, int to, LiftRide *out, int max) {
    if (from == to) return 0;
    /* breadth first over the legs: a leg is reached at the floor its ride there ends on */
    int prev[LIFT_MAX_LEGS], at[LIFT_MAX_LEGS], queue[LIFT_MAX_LEGS], head = 0, tail = 0, last = -1;
    for (int i = 0; i < l->n; ++i) {
        prev[i] = -2;
        if (lift_leg_stops(&l->leg[i], from)) { prev[i] = -1; at[i] = from; queue[tail++] = i; }
    }
    while (head < tail && last < 0) {
        const int i = queue[head++];
        if (lift_leg_stops(&l->leg[i], to)) { last = i; break; }
        for (int j = 0; j < l->n; ++j) {
            if (prev[j] != -2) continue;
            int best = 0, found = 0;   /* they change at the shared floor nearest where the trip ends */
            for (int s = 0; s < l->leg[i].nstop; ++s) {
                const int f = l->leg[i].stop[s];
                if (!lift_leg_stops(&l->leg[j], f) || (found && abs(f - to) >= abs(best - to))) continue;
                best = f; found = 1;
            }
            if (found) { prev[j] = i; at[j] = best; queue[tail++] = j; }
        }
    }
    if (last < 0) return -1;
    int n = 0;
    for (int i = last; i >= 0; i = prev[i]) n++;
    if (n > max) return -1;
    int end = to;
    for (int i = last, k = n - 1; i >= 0; i = prev[i], --k) { out[k] = (LiftRide){ i, at[i], end }; end = at[i]; }
    return n;
}
