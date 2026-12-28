#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "floor_build.h"
#include "facade_band.h"

/* Whole office floors assembled from tiles, checked and drawn (tests/floor_lab.c): over made-up plates by
 * interior_lab floors, over the city's own towers by city_test --floors. */

typedef struct LabPlate {
    uint32_t seed;
    int      section, n;
    float    x[16], z[16];   /* the outline, the building generator's winding */
    int      floor0, floor1; /* its floors, and how high each is */
    float    floorH;
    int      plant;          /* every so many floors is a plant's (the shader's plantCode), 0 none */
    char     name[48];
    int      core;           /* where its core stands (BSection.core), */
    int      nbank;          /* and its lifts: from floor bankLo[k] on at hall[k] (CityTower's) */
    int      bankLo[8], hall[8];
    int      change, upper;  /* where they are changed on the way up (0: they aren't), and where the core stands from there on */
    double   ox, oz;         /* where the building is, if it is the city's */
} LabPlate;

/* Plans and validates the first `each` floors of every plate that show impostors (0: all), by the share the shader draws,
 * and prints the plates left without tiles and the floors rejected, each by its tag, the mix, the density, how far
 * a tile is from the next like it on a tower's face, and the time. Given outDir, draws a floor of each plate, 100
 * to a sheet; svg > 0: also that many plates' floors as SVGs with their tiles named. Returns the failures. */
/* Buildings that are no rectangle, and thin ones (EI1c3): n of each shape the generator makes, of made-up sizes, their floors laid out on
 * the plates of their parts (office_parts) and validated, `each` a plate. Given outDir, draws one of each shape's to a sheet. Returns the failures. */
int floor_lab_shapes(int n, int each, const char *outDir);
/* The same for one section's outline: its parts that have tiles, of how many (0: a shape with none); how many of the `each` floors looked at from
 * floor0 on are unsound, and why the first was. */
int floor_lab_section(uint32_t seed, int section, const float *x, const float *z, int n, const float *hx, const float *hz, int nh, int core, int floor0, int each, int *parts, int *floors, int *bad, char *why, int whySize);
int floor_lab_run(const LabPlate *plate, int n, int each, const char *outDir, int svg);

/* One floor of a plate: its tiles listed, face by face as the street sees them, and drawn to path as an SVG with each
 * named. Returns 0 if the plate has no tiles. */
int floor_lab_plan(const LabPlate *plate, int floorIdx, const char *path);
/* A floor of a planned plate drawn as an SVG (its lifts may have been put elsewhere on it: tests/bank_lab.c). */
struct OtPlate;
void floor_lab_draw(const struct OtPlate *p, int floorIdx, const char *path, const char *title);
/* The tiles of a floor of a plate that is no rectangle (EI1c3), part by part. */
void floor_lab_parts(const LabPlate *plate, const float *hx, const float *hz, int nh, int floorIdx);

/* What the floors are made of for the game (src/office/floor_build.c), summed over those looked at. */
typedef struct PartSum { int lifts, openLifts, shut; long floors, parts, use, mirrored, print, lights, solids, walked, plants, probes, probesOff; int most, mostLights, mostProbes; char probesAt[96]; float probeStep, probeUp; uint32_t mostRecs, digest; double ms; } PartSum;
/* Is a floor sound, once it is built: every part a module of the kit's inside the glass, with an id of its own; its lights in their table, nothing in
 * its lifts' way, its probes where they light it; and with `walk` whether a walker gets everywhere its tiles' plans say. Sorts its parts by id.
 * recs: 4 * 32768 words. */
bool floor_built_ok(const OfficeFloor *f, const OfficeBounds *g, OfficeBuild *o, uint32_t *recs, bool walk, PartSum *sum, char *why, int whySize);
