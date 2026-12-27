#pragma once
#include "common.h"
#include "mathlib.h"

typedef struct PlayerInput {
    float moveX, moveZ;      /* strafe (-1..1), forward (-1..1) */
    float lookDX, lookDY;    /* mouse delta in pixels */
    float turn;              /* radians added to the yaw (a scripted turn: --turn) */
    bool  sprint, jump, down;
    bool  toggleFly;
} PlayerInput;

typedef struct Player {
    double feet[3];          /* world position of the feet */
    float  vel[3];
    float  yaw, pitch;
    bool   onGround, fly;
    bool   noclip;           /* fly mode goes under the ground too (the --cave-debug views) */

    /* camera feel state */
    float  eyeOffset, eyeOffsetVel;  /* spring that absorbs curb steps and landings */
    float  bobPhase, bobWeight, sprintBlend;
    float  strafeRoll, fovKick, time;
    uint32_t footsteps;              /* increments on every footfall (hook for audio later) */

    /* outputs */
    double eye[3];
    vec3   fwd, right, up;
    float  fovY;
} Player;

void player_init(Player *p);
void player_set_fov(float deg);   /* HM10b0: the vertical field of view (degrees; 72 by default), before player_init */
void player_update(Player *p, const PlayerInput *in, float dt);
/* Whether a walker can stand at (x, z), feet at that height, down at the street or in a lobby, with every lobby's door open (EI8); *in: on a building's floor or
 * its steps, not the pavement. */
bool player_stands(double x, double z, double feet, bool *in);
