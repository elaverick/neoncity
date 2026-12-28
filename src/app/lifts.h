#pragma once
#include "city.h"
#include "common.h"
#include "player.h"

/* The towers' lifts (explorable interiors EI5a; docs/explorable-interiors-target.md, "The lifts"). In a lobby whose core is its
 * tower's (BlockLayout.lift) the action key (E) at a lift's doors calls its car; the walker steps in, points at a floor's button and
 * presses it with the same key; the doors shut, the car goes up its shaft with the walker in it, and its doors open on that
 * floor's lift hall (src/app/office_floor.c), and the same way back. What it stops at is a leg (src/city/lift_legs.h).
 *
 * The ride is the loading (EI5b): by the way the floor is laid out on a worker and the city streamed in for where the doors will open, and
 * they stay shut until both are there, and the floor's bounced light has settled (EI7c). A ride has its own length by its height; what isn't ready by then is waited for at the landing.
 *
 * A tall tower's lifts are changed part way up (EI9c2): those from the lobby go no higher than a floor of their own for it, across which the walker goes on
 * foot to the hall of those that start there, and calls and rides them the same way. Nothing takes them across.
 *
 * One bank of lifts is worked at a time: the one near the walker, or that whose floor they are on. The cars are kit
 * instances of their own (chunks_set_lift), drawn where the walker is: at the landing they stand at, or the one they ride. Both the
 * landings' leaves and the car's are moved here. */

struct ChunkSystem;

/* Share of eligible floors the lifts stop at (--impostors), before anything else. */
void lifts_init(float share);
/* The walker starts on the open office floor (--interior): works its tower's lifts from there. */
void lifts_on_floor(const CityTower *t, int floor);
/* Before it, once a frame: whether the light of the floor being got ready has settled (renderer_floor_lit). */
void lifts_light(bool settled);
/* Once a frame, after the walker moves. use: whether the action key went down; returns whether a lift took it. It moves the walker with
 * the car they ride; carry: how far they were carried this frame, for the renderer's history (renderer_carry). */
bool lifts_update(Player *p, bool use, float dt, double carry[3]);

/* Is (x, z), feet at world height `feet`, in a lift's car or its doorway? *y: the floor there. What the walker meets there is
 * the lift's alone (lifts_collide, false if it isn't): neither the core round it nor the street. */
bool lifts_at(double x, double z, double feet, float *y);
bool lifts_collide(double *x, double *z, double feet, float r);

/* This frame's: the cars for the chunk streamer, the floor's landing leaves; and the lobby's, after the n doors already in the
 * frame's list (lobby_doors_frame): how many it holds then. */
void lifts_frame(struct ChunkSystem *cs, const Player *p);
int  lifts_doors_frame(uint32_t *keys, float (*state)[4], int n);

/* --lift X Z FLOOR [STAGE]: the walker, by script, from the pavement before the tower at (x, z) in by its doors (EI8), to a floor of it (changing lifts on the way if it is above where they are changed), on to another, to the
 * first again (which must be the same to the bit), back and out again, by the same keys and steps as anyone. It stops at a stage for a capture (LSTAGE_*; 0: none, and the game ends once it is back). */
enum { LSTAGE_NONE = 0, LSTAGE_LOBBY, LSTAGE_OPEN, LSTAGE_IN, LSTAGE_PANEL, LSTAGE_RIDE, LSTAGE_ARRIVE, LSTAGE_OUT, LSTAGE_LANDING, LSTAGE_BACK, LSTAGE_STREET, LSTAGE_DOORS,
       LSTAGE_CHANGE, LSTAGE_NEXT, LSTAGE_GOES_ON };   /* out on the floor where lifts are changed, for a floor above it (EI9c2); before those that go on; their panel */
bool lifts_script_start(double x, double z, int floor, int stage, Player *p, char *why, size_t whySize);
/* Before player_update: the script's keys and where it looks. ready: the city has streamed in. */
void lifts_script(Player *p, PlayerInput *in, bool *use, bool ready, float dt);
/* Whether it has come to its stage (to be captured), or to its end; *ok: and got everywhere it should. */
bool lifts_script_done(bool *ok);
