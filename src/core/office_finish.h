#ifndef OFFICE_FINISH_H
#define OFFICE_FINISH_H
/* An office floor's finishes: one ceiling and one floor covering for the whole of it, never two kinds side by side (the user, 2026-12-24).
 * H is the floor's hash, hash3i(seed ^ 0xF100, floor, 64, section). One source for C (src/app/office_floor.c) and the shaders
 * (shaders/city/finish.glsl), so the floor walked on is finished as its impostor is.
 *
 * Half have a suspended ceiling of tiles with the lights set in it, half the bare slab with its services showing and the lights on
 * trunking. Carpet goes with the first and polished concrete with the second, but for one in seven of either. */
#define FINISH_TILES(H)  ((((H) >> 9) & 255u) < 128u)
#define FINISH_CARPET(H) ((((H) >> 17) & 255u) < (FINISH_TILES(H) ? 219u : 37u))
#define FINISH_WHICH(H)  (((H) >> 25) % 3u)   /* of the three carpets */
/* The ceiling's tiles hang this share of the way up to the slab. A bake's lights are at the same height with either ceiling, and all its
 * services above it (src/office/services.c), so one bake does for both. */
#define FINISH_HEIGHT 0.8636
#endif
