#pragma once
#include "common.h"
#include "player.h"

/* The cars: for now the one test car, the urban pod (assets/models/urban_pod.glb, tools/car_pack.py), parked at the kerb
 * beside the spawn (city_spawn_kerb) in the start frame's own settlement. Its body, glass and doors are kit modules
 * (src/gen/pmodel.h PMK_V_POD_*) handed to the chunk streamer each frame as loose kit (chunks_add_loose_kit) with the car's
 * transform; each door turned about its hinge (the model's extras: models.h Model.hinge) by how far it stands open. The
 * walker opens or shuts the door they face within reach with the action key (E); its body and open doors stop the
 * walker (vehicles_collide). No car where the model isn't loaded. */

struct ChunkSystem;

/* Parks the car (after models_load and the frame's settlement are known, as player_init). */
void vehicles_init(void);
/* Once a frame, after the player moves: use, whether the action key went down since the last. Returns whether it
 * opened or shut a door (the gates then don't get it). */
bool vehicles_update(const Player *p, bool use, float dt);
/* The cars' kit this frame, for the chunk streamer (before renderer_frame). */
void vehicles_kit(struct ChunkSystem *cs);
/* Pushes a circle r across at (x, z), feet at world height `feet`, out of the cars and their open doors. */
void vehicles_collide(double *x, double *z, double feet, float r);
/* How far open every door stands until the walker moves it: 0 shut (the default), 1 open (--car-doors open). */
void vehicles_set_rest(float open);
/* Where the test car is (its centre, on the ground) and its heading: false if there is none. */
bool vehicles_where(double *x, double *y, double *z, float *heading);
