#pragma once
#include <stdint.h>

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
    int      core;           /* where its core stands (BSection.core) */
} LabPlate;

/* Plans and validates the first `each` floors of every plate that show impostors (0: all), by the share the shader draws,
 * and prints the plates left without tiles and the floors rejected, each by its tag, the mix, the density, how far
 * a tile is from the next like it on a tower's face, and the time. Given outDir, draws a floor of each plate, 100
 * to a sheet; svg > 0: also that many plates' floors as SVGs with their tiles named. Returns the failures. */
int floor_lab_run(const LabPlate *plate, int n, int each, const char *outDir, int svg);

/* One floor of a plate: its tiles listed, face by face as the street sees them, and drawn to path as an SVG with each
 * named. Returns 0 if the plate has no tiles. */
int floor_lab_plan(const LabPlate *plate, int floorIdx, const char *path);
