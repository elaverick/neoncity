#pragma once
#include "common.h"
#include "city.h"

/* The office floor being explored (explorable interiors EI4a; docs/explorable-interiors-target.md, "The floor in the game"):
 * one floor of one tower at a time, built from its tiles (src/office/floor_build.h) where it stands in the tower, drawn
 * through the instanced kit and lit by its own fittings (chunks_set_office, shaders/office_light.glsl), and walked on. The
 * layout is the impostor's, so it is the floor the street sees.
 *
 * Everything comes from the tower's plan: opening the same floor again gives the same floor, to the part (OfficePart.id), so
 * nothing is kept once it is closed. Until the lifts run (EI5) only --interior opens one; the tower's own glass and
 * the city outside are EI4b's. */

struct ChunkSystem;

/* Opens floor k of a tower, closing any other. False, with the reason in why, if its plate has no tiles or a file is missing. */
bool office_floor_open(const CityTower *t, int k, char *why, size_t whySize);
void office_floor_close(void);

/* Whether feet at world height `feet` over (x, z) stand on the open floor: between its slabs, inside its glass (or r past it).
 * *y: its height. What the walker meets there is the floor's alone: none of the street's ground, walls or lamps. */
bool office_floor_at(double x, double z, double feet, double r, float *y);
/* Pushes a circle r across out of what stands on the floor, and back inside its glass. */
void office_floor_collide(double *x, double *z, float r);
/* A place to stand: where the lifts let you out, looking out over the floor (corner < 0), or 3 m in from both faces of a corner
 * (city_tower_view's), looking out of it. False if there is no such corner. */
bool office_floor_stand(int corner, double feet[3], float *yaw, float *pitch);

/* This frame's, for the chunk streamer: the floor while the eye is on it, else none. Its lights are those its impostor
 * shows at this hour (the city's clock) when it is first drawn, and stay so while it is open. */
void office_floor_frame(struct ChunkSystem *cs, const double eye[3], float hour, int weekday);
/* Which floor's band of its tower's facade the shaders leave out (FrameUBO.office): none, unless NEONCITY_OFFICE_OPEN is set, to
 * compare the floor with its impostor from outside. */
void office_floor_band(uint32_t out[4]);
/* One line on the floor open: what it holds. False for none. */
bool office_floor_stats(char *buf, size_t n);
