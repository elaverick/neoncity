#pragma once
#include "common.h"
#include "player.h"

/* HM7b1c: the houses' gates and doors, and Britain's lanes' gated entries, round the walker (HouseGate, in the chunks'
 * collision layouts: src/city/homes.c city_home_gates, yards.c city_lane_gate_recs). The walker opens or shuts the one
 * they face within reach with the action key (E, KEY_USE in main.c); both leaves of a pair move together, and a leaf stops
 * where it would strike the walker. Gates stay as they are left; one the walker goes far from (out of the 3 x 3 chunks
 * round them) forgets it, and is shut when they come back. The leaves stop the walker where they stand
 * (house_gates_collide), and the kit turns their instances to match (house_gates_frame, src/render/kit_gpu.c). */

/* Once a frame, after the player moves: use, whether the action key went down since the last. Returns the key of the gate
 * the key opened or shut (0: none in reach). */
uint32_t house_gates_update(const Player *p, bool use, float dt);
/* Pushes a circle r across at (x, z), feet at world height `feet`, out of the gates' leaves near the walker. */
void  house_gates_collide(double *x, double *z, double feet, float r);
/* The gates whose state is not the rest (house_gates_rest): their keys and how far open (0..1, eased), at most max.
 * Returns how many. */
int   house_gates_frame(uint32_t *keys, float *open, int max);
/* How far open every gate stands until the walker moves it: 0 shut (the default), 1 open (--gates open, for captures). */
void  house_gates_set_rest(float open);
float house_gates_rest(void);
