#pragma once
#include "common.h"

/* The office floors' furniture set out in a test room (explorable interiors EI3; docs/explorable-interiors-target.md,
 * "The furniture in the game"): every module of src/gen/pmodel_office.c, as the plans set them down, instanced through the
 * kit as loose kit. NeonCity --furniture [ROOMS]; more rooms of it side by side, for what a floor's worth costs. EI4a builds
 * the real floors from their plans; this stays as the models' own check. */

struct ChunkSystem;

/* rooms (0: none) from (x, y, z), the middle of the first one's near side on its floor, looking along yaw into it. */
void office_set_init(int rooms, double x, double y, double z, float yaw);
/* The set's kit this frame, for the chunk streamer (after vehicles_kit, which clears the loose kit). */
void office_set_kit(struct ChunkSystem *cs);
