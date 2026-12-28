#pragma once
#include "common.h"
#include "city.h"

/* The office floor being explored (explorable interiors EI4a; docs/explorable-interiors-target.md, "The floor in the game"):
 * one floor of one tower at a time, built from its tiles (src/office/floor_build.h) where it stands in the tower, drawn
 * through the instanced kit and lit by its own fittings (chunks_set_office, shaders/office_light.glsl), and walked on. The
 * layout is the impostor's, so it is the floor the street sees.
 *
 * Everything comes from the tower's plan: opening the same floor again gives the same floor, to the part (OfficePart.id), so
 * nothing is kept once it is closed. The lifts ask for them as they set off (src/app/lifts.c), and a worker lays them out by the
 * way (EI5b); --interior opens one to start on. */

struct ChunkSystem;

/* Opens floor k of a tower, closing any other. False, with the reason in why, if its plate has no tiles or a file is missing. */
bool office_floor_open(const CityTower *t, int k, char *why, size_t whySize);
void office_floor_close(void);

/* EI5b: the same, off the main thread. It closes the open floor and has floor k laid out by a worker; office_floor_asked, once a
 * frame, says whether it is coming, open (and hidden: office_floor_hide), or can't be, and why. Closing or asking again drops
 * what was asked for. Its lights are those of the hour it was asked for at. NEONCITY_OFFICE_SLOW=S holds each one up S seconds. */
enum { OF_COMING = 0, OF_READY, OF_NONE };
void office_floor_ask(const CityTower *t, int k);
int  office_floor_asked(const char **why);
/* Everything the open floor is made of, as one number: the same whenever it is laid out in the same lights. */
uint32_t office_floor_hash(void);

/* EI5a: the floor's lifts, where src/app/lifts.c brings its cars: the middle of each one's doors on the core's wall (world), the
 * way into its shaft and the way along the wall its call plate is; open: a car can stand behind it (OfficeLift). */
typedef struct FloorLift { double x, z; float in[2], along[2]; bool open; } FloorLift;
#define FLOOR_LIFTS 16
int  office_floor_lifts(FloorLift out[FLOOR_LIFTS]);
/* How far lift i's landing leaves stand open (0..1), from the next frame. */
void office_floor_leaves(int i, float open);
/* Whether the floor is out of sight, whatever the eye is over, while a car is on its way to it: only its lights go to the GPU. */
void office_floor_hide(bool hide);
/* The tower's floor open now, or -1. */
int  office_floor_open_now(void);

/* Whether feet at world height `feet` over (x, z) stand on the open floor: between its slabs, inside its glass (or r past it).
 * *y: its height. What the walker meets there is the floor's alone: none of the street's ground, walls or lamps. */
bool office_floor_at(double x, double z, double feet, double r, float *y);
/* Pushes a circle r across out of what stands on the floor, and back inside its glass. */
void office_floor_collide(double *x, double *z, float r);
/* A place to stand: where the lifts let you out, looking out over the floor (corner < 0), or 3 m in from both faces of a corner
 * (city_tower_view's), looking out of it. False if there is no such corner. */
bool office_floor_stand(int corner, double feet[3], float *yaw, float *pitch);

/* EI9c: the doors on the floor that open (the lavatory's, where lifts are changed). use: E was pressed: the one the walker is at and faces goes the other
 * way, and it returns true. A door on its way stops against the walker. Once a frame. */
bool office_floor_doors(const double feet[3], float fx, float fz, bool use, float dt);
/* Whether the open floor is where its tower's lifts are changed. */
bool office_floor_change(void);

/* This frame's, for the chunk streamer: the floor while the eye is on it, else none. Its lights are those its impostor
 * shows at this hour (the city's clock) when it is first drawn, and stay so while it is open. */
void office_floor_frame(struct ChunkSystem *cs, const double eye[3], float hour, int weekday);
/* Which floor's band of its tower's facade the shaders leave out (FrameUBO.office; two floors where its lifts are changed): none, unless NEONCITY_OFFICE_OPEN is set, to
 * compare the floor with its impostor from outside. */
void office_floor_band(uint32_t out[4]);
/* EI9d: the floors where tall towers' lifts are changed, as they are seen from outside by their windows: the very floors that are walked on, with
 * all their furniture, for the CHANGE_VIEWS nearest within CHANGE_VIEW_M (more than there are anywhere downtown). A worker finds and lays them out by the way. Once a frame, after
 * office_floor_frame (the floor that is open is not among them); out, info: FrameUBO.changes, changeInfo. NEONCITY_CHANGE_VIEWS=N: N at most, 0 none. */
#define CHANGE_VIEW_M 600.0f
void change_views_frame(struct ChunkSystem *cs, const double eye[3], uint32_t out[][4], float info[4]);
/* One line on the floor open: what it holds. False for none. */
bool office_floor_stats(char *buf, size_t n);
