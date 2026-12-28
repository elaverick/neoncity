#pragma once
#include "common.h"

/* A way on foot from a lobby to the pavement before its building (explorable interiors EI8), for the script that goes the whole way by itself
 * (--lift, src/app/lifts.c): found on a grid by what stops a walker there (player_stands), so it takes the doors, the speed gates' lanes and the
 * steps as anyone would. Revolving doors are gone round if there is another; else through the half of the drum that turns the walker's way. */
#define WALK_ROUTE_MAX 64
typedef struct WalkRoute {
    int    n;                       /* points, from the lobby out */
    int    inside;                  /* the last of them still inside */
    double at[WALK_ROUTE_MAX][2];
    float  length;                  /* m */
    bool   revolving;               /* it goes through a revolving door */
} WalkRoute;
/* From (x, z) on a lobby's floor at height y to `out` metres past its floor and steps, or as far as the pavement goes; `in`: to be walked the
 * other way, from the pavement in. `drum`: it is known to need a
 * revolving door (the search for a way without one covers everything within reach: seconds). False if there is no way out. */
bool walk_route_out(double x, double z, double y, float out, bool in, bool drum, WalkRoute *r);
/* From (x, z) to (tx, tz) on one floor at height y (the open office floor's too: EI9c2). False if there is no way within 45 m. */
bool walk_route_to(double x, double z, double y, double tx, double tz, WalkRoute *r);
