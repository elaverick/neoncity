#pragma once
#include <stdbool.h>
#include <stdint.h>

/* A tower's lifts as legs (explorable interiors EI5a; docs/explorable-interiors-target.md, "The lifts"): each leg a shaft, the
 * floors it has doors on and, between them, those it passes blind. A trip is one ride or more, changing where two legs stop at
 * the same floor. Every tower has one leg for now, lobby to impostor floors; lifts banked by height that change at sky lobbies
 * (EI9) are more of them, and nothing that rides them knows the difference.
 *
 * Floors are CityTower's, the lobby LIFT_LOBBY under all of them. It knows nothing of the city: city_test --legs tests it. */
#define LIFT_LOBBY     (-1)
#define LIFT_LEG_STOPS 161
#define LIFT_MAX_LEGS  8

typedef struct LiftLeg  { int nstop; int16_t stop[LIFT_LEG_STOPS]; } LiftLeg;   /* lowest first */
typedef struct LiftLegs { int n; LiftLeg leg[LIFT_MAX_LEGS]; } LiftLegs;
typedef struct LiftRide { int leg, from, to; } LiftRide;                        /* floors, both among the leg's stops */

/* Adds a leg that stops at the lobby (if it does) and at floors, sorted. Its number, or -1 if there is no room or fewer than two. */
int  lift_leg_add(LiftLegs *l, bool lobby, const int16_t *floors, int n);
bool lift_leg_stops(const LiftLeg *l, int floor);
/* How many floors a ride goes by without stopping, those it has no doors on among them (*blind, may be NULL). */
int  lift_leg_passes(const LiftLeg *l, int from, int to, int *blind);
/* The fewest rides from one floor to another: how many, 0 if it is the same floor, -1 if there is no way or not within max. */
int  lift_route(const LiftLegs *l, int from, int to, LiftRide *out, int max);
