/* EI5a: the lifts' legs (src/city/lift_legs.h), on towers with one leg, as every tower has now, and with banks and sky lobbies. */
#include "lift_legs.h"

static int legs_test(void) {
    int bad = 0;
#define LEG(c) do { if (!(c)) { printf("FAIL: legs: %s (line %d)\n", #c, __LINE__); bad++; } } while (0)
    LiftRide r[LIFT_MAX_LEGS];
    int blind;
    {   /* one leg, its floors given out of order and one twice */
        static LiftLegs l;
        const int16_t f[] = { 49, 5, 98, 10, 49 };
        LEG(lift_leg_add(&l, true, f, 5) == 0);
        LEG(l.leg[0].nstop == 5 && l.leg[0].stop[0] == LIFT_LOBBY);
        for (int i = 1; i < l.leg[0].nstop; ++i) LEG(l.leg[0].stop[i] > l.leg[0].stop[i - 1]);
        LEG(lift_route(&l, LIFT_LOBBY, 49, r, 8) == 1 && r[0].leg == 0 && r[0].from == LIFT_LOBBY && r[0].to == 49);
        LEG(lift_route(&l, 49, 49, r, 8) == 0);
        LEG(lift_route(&l, 49, 50, r, 8) == -1);
        LEG(lift_leg_passes(&l.leg[0], LIFT_LOBBY, 49, &blind) == 49 && blind == 47);
        LEG(lift_leg_passes(&l.leg[0], 49, LIFT_LOBBY, &blind) == 49 && blind == 47);
        LEG(lift_leg_passes(&l.leg[0], 49, 49, &blind) == 0 && blind == 0);
        LEG(lift_leg_add(&l, true, f, 0) == -1 && l.n == 1);   /* a lift to nowhere */
    }
    {   /* a low bank, a shuttle to a sky lobby at 40, a high bank from there, and a bank nothing joins */
        static LiftLegs l;
        const int16_t low[] = { 5, 10, 20 }, sky[] = { 40 }, high[] = { 40, 60, 80 }, lone[] = { 90, 95 };
        LEG(lift_leg_add(&l, true, low, 3) == 0 && lift_leg_add(&l, true, sky, 1) == 1 && lift_leg_add(&l, false, high, 3) == 2 && lift_leg_add(&l, false, lone, 2) == 3);
        LEG(lift_route(&l, LIFT_LOBBY, 80, r, 8) == 2 && r[0].leg == 1 && r[0].to == 40 && r[1].leg == 2 && r[1].from == 40 && r[1].to == 80);
        LEG(lift_route(&l, 80, 10, r, 8) == 3 && r[0].from == 80 && r[2].to == 10);
        LEG(lift_route(&l, 80, 10, r, 2) == -1);
        LEG(lift_route(&l, LIFT_LOBBY, 95, r, 8) == -1);
        /* every trip holds together, whichever floors it joins */
        const int16_t all[] = { LIFT_LOBBY, 5, 10, 20, 40, 60, 80 };
        for (int a = 0; a < 7; ++a)
            for (int b = 0; b < 7; ++b) {
                const int n = lift_route(&l, all[a], all[b], r, 8);
                LEG(a == b ? n == 0 : n > 0);
                for (int i = 0; i < n; ++i) {
                    LEG(r[i].from == (i ? r[i - 1].to : all[a]) && r[i].from != r[i].to);
                    LEG(lift_leg_stops(&l.leg[r[i].leg], r[i].from) && lift_leg_stops(&l.leg[r[i].leg], r[i].to));
                }
                if (n > 0) LEG(r[n - 1].to == all[b]);
            }
    }
#undef LEG
    printf("lift legs: %s\n", bad ? "FAILED" : "all right");
    return bad != 0;
}
