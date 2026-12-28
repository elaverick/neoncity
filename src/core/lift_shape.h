#ifndef LIFT_SHAPE_H
#define LIFT_SHAPE_H

/* A tower's lift where it opens (explorable interiors EI5a; docs/explorable-interiors-target.md, "The lifts"): one shape for the
 * lobby's wall (src/city/mesh_lobby.c), an office floor's (src/office/floor_build.c) and the car behind either
 * (src/app/lifts.c), so that a car fits every opening it stops at. Metres: u along the wall from the doors' middle, v into
 * the shaft from the wall's face (below 0: out into the hall), y over the floor. */
#define LIFT_DOOR_HALF   0.55f   /* the opening, to either side of its middle, */
#define LIFT_DOOR_H      2.15f   /* and up */
#define LIFT_CASE        0.14f   /* the casing round it, this wide, standing out of the wall this far */
#define LIFT_CASE_OUT    0.07f
#define LIFT_CASE_H      2.42f
#define LIFT_CLEAR       0.003f  /* the wall is cut this much wider and higher than the opening: its cheeks are the casing's */
#define LIFT_SKIN        0.14f   /* the wall's thickness there */
#define LIFT_LEAF_V0     0.045f  /* the landing's two leaves, in the wall: they part into it, */
#define LIFT_LEAF_V1     0.075f
#define LIFT_TRAVEL      0.53f   /* this far each */
#define LIFT_SHAFT_HALF  1.02f   /* clear behind the wall: to either side, */
#define LIFT_SHAFT_DEEP  2.06f   /* and to this far in */
#define LIFT_CAR_HALF    0.90f   /* the car, inside: to either side, */
#define LIFT_CAR_V0      0.17f   /* from here */
#define LIFT_CAR_V1      1.85f   /* to here, */
#define LIFT_CAR_H       2.34f   /* and up */
#define LIFT_BUTTON_U    0.86f   /* the landing's call plate, its middle */
#define LIFT_BUTTON_Y    1.11f

#endif
