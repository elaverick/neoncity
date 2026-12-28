#ifndef FACADE_BAND_H
#define FACADE_BAND_H

/* The stretches of a tower's height its facades are cut into (src/city/mesh_building.c: floor_bands), shared by C and GLSL: #defines only.
 *
 * The top four bits of a facade's aux, and of its relief's: its section's plant code, by which every 6 + 3 * code floors one is louvred, or
 * else what every floor of the stretch is, whatever its number: BAND_PLANT a floor of plant given to the tower under the change of its lifts
 * (src/gen/building_lifts.c), BAND_CHANGE the change itself, CHANGE_STOREYS high, where there are no offices. */
#define BAND_CHANGE    14u
#define BAND_PLANT     15u
#define CHANGE_STOREYS 2
/* EI9d: how many of the floors lifts are changed on are drawn at once behind the windows they are seen by from outside (src/app/office_floor.c). */
#define CHANGE_VIEWS   64

#endif
