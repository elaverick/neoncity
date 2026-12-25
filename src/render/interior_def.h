#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Baked interior impostors (docs/interior-impostors.md), read without the GPU
 * (src/render/interiors.c uploads them; tests/material_test.c checks every
 * file). assets/interiors/catalogue.json names the modules, with what the baker
 * makes each from (src/office/floor_gen.c reads those):
 *
 *   { "modules": [{ "name": "through8_lounge", ..., "drawn": true }, ...] }
 *
 * and each module is assets/interiors/<name>.json, the sidecar
 * tools/interior_bake writes (format version 3), beside its five KTX2
 * files: one 2D array texture each, one level, rows bottom up.
 *
 *   lint    BC6H   view * K + layer: radiance from the module's own lights
 *   albedo  BC7    view * K + layer: base colour; a, the specular share of the light in ext
 *   depth   BC5    view * K + layer: entry and exit as fractions of D (entry 1: no layer)
 *   flags   R8     view: 1 where the texel is full
 *   ext     BC7    view * K + layer: sqrt(E / ext_max) under each unit basis: street, neon, sky, screens
 *   lint_after, lint_late, lint_cleaners   as lint, in the light states that aren't the module's own (tiles only)
 *
 * The tiles whole floors are assembled from (docs/explorable-interiors-target.md, "The tiled floor") are baked
 * one side at a time, each side a set of files of its own, of type "tile": <name> through its glass; <name>.left and
 * <name>.right through its ends at x = 0 and x = W, as a ray from the tile beside it comes in, z in the tile running
 * along the side and x behind it; and <name>.back, a through module's far glass, x along it and z back from it. A
 * corner's left is its other glass, and its right and back are its two inner ends. */
#define INTERIOR_MAX_NAMES   64   /* the catalogue's modules (FLOOR_CATALOGUE_MAX) */
#define INTERIOR_MAX_MODULES 200  /* those the engine holds: a tile counts once a side */
#define INTERIOR_MAX_WHOLE   32   /* the ones that aren't tiles come first, and are picked by a bit each */
#define INTERIOR_NEAR_SLOTS  10   /* modules' near tiers (<name>.near.*, 32 texels a metre) resident at once */
#define INTERIOR_TILE_SLOTS  12   /* the tile rules' slots, two to a place */
#define INTERIOR_MAX_PIECES  96   /* what they choose from (src/office/floor_tiles.c) */
#define INTERIOR_TABLE_SIZE  (INTERIOR_MAX_MODULES + INTERIOR_NEAR_SLOTS)
#define INTERIOR_MAX_BAYS    8
#define INTERIOR_BAY_POOL    256  /* the bays' means of every module seen through its own glass */
#define INTERIOR_FORMAT_VERSION 3
#define INTERIOR_PLATE_METRES 64   /* the plate depths a module is chosen for: 0 to 63 m */
enum { INTERIOR_LINT, INTERIOR_ALBEDO, INTERIOR_DEPTH, INTERIOR_FLAGS, INTERIOR_EXT, INTERIOR_LINT_AFTER, INTERIOR_LINT_LATE, INTERIOR_LINT_CLEANERS, INTERIOR_CHANNELS };
enum { INTERIOR_THROUGH, INTERIOR_CORE, INTERIOR_CORNER, INTERIOR_TILE };   /* InteriorModule.type */
enum { INTERIOR_FRONT, INTERIOR_LEFT, INTERIOR_RIGHT, INTERIOR_BACK, INTERIOR_SIDES };   /* InteriorModule.side: a tile's (office_scene.h: SIDE_*) */
/* What a catalogued module is (interior_catalogue_load): drawn whole, one a face; that, and a through or an edge tile of
 * whole floors too ("in_rings"); or a tile only. */
enum { INTERIOR_WHOLE, INTERIOR_WHOLE_THROUGH, INTERIOR_WHOLE_EDGE, INTERIOR_EDGE_TILE, INTERIOR_CORNER_TILE };
extern const char *const INTERIOR_SIDE_SUFFIX[INTERIOR_SIDES];
enum { INTERIOR_STATE_AFTER_HOURS, INTERIOR_STATE_LATE_SHIFT, INTERIOR_STATE_CLEANERS, INTERIOR_STATE_SCREENS, INTERIOR_STATES };   /* InteriorModule.state */
extern const char *const INTERIOR_CHANNEL_NAMES[INTERIOR_CHANNELS];
extern const uint32_t INTERIOR_CHANNEL_FORMATS[INTERIOR_CHANNELS];   /* VkFormat */

typedef struct InteriorModule {
    char  name[64];
    int   type;                      /* INTERIOR_THROUGH .. INTERIOR_TILE */
    int   side;                      /* a tile's: INTERIOR_FRONT .. INTERIOR_BACK; its size is across that side and behind it */
    float sideAt;                    /* where that side's plane is in the tile, along x (left, right) or z (back) */
    int   state;                     /* INTERIOR_STATE_* */
    float size[3];                   /* W, H, D in metres */
    float ceiling;                   /* the slab's underside above the floor */
    float opening[2];                /* the glass: sill, head */
    bool  plain;                     /* baked over a plain grey floor, its services over the ceiling line, for the engine to finish (its "floor"'s "overhead") */
    int   bays;                      /* the bays bay_means describes, bayWidth apart */
    float bayWidth;
    int   viewKind, viewN[2];        /* the view grid (ImpViews in shaders/city/impostor.glsl) */
    float viewRange[4];
    int   layers;                    /* K */
    bool  lastSlot;
    int   maxSteps, bisections;      /* the march (impMarch) */
    float texStep, guessWeight, offGridWeight;
    float origin[2], tpm;            /* the texel grid on the glass plane (ImpGrid) */
    int   dim[2];
    bool  wrapX;
    float bakeScale;                 /* its radiance into the engine's units */
    float extMax;                    /* what the ext channel's 1 means */
    float bayMean[INTERIOR_MAX_BAYS][3];
    float bayState[INTERIOR_STATE_SCREENS][INTERIOR_MAX_BAYS][3];   /* the same in the channels from INTERIOR_LINT_AFTER on */
    float bayExt[INTERIOR_MAX_BAYS][4];   /* each bay's mean under each exterior basis */
    char  files[INTERIOR_CHANNELS][1024];   /* resolved beside the sidecar; empty: it hasn't that channel */
} InteriorModule;

/* An image file of a channel, the whole file read. */
typedef struct InteriorImage {
    uint32_t format, width, height, layers;
    uint64_t offset, length;         /* the one level's every layer, in data */
    uint8_t *data;
    size_t   size;
} InteriorImage;

/* Reads the catalogue: up to max names of modules drawn, and what each is (INTERIOR_WHOLE ..; kinds may be
 * NULL). On error returns false with the reason in err. */
bool interior_catalogue_load(const char *path, char names[][64], int *kinds, int max, int *count, char *err, size_t errSize);
/* The sides a module of a kind is baked by: name's sidecar is name, INTERIOR_SIDE_SUFFIX[side], ".json". */
bool interior_has_side(int kind, int side);
bool interior_is_whole(int kind);
bool interior_has_channel(const InteriorModule *m, int c);
/* The channel with its radiance in a light state, or -1: not baked in it, or all its lights are off then (the screens' state). */
int  interior_state_channel(const InteriorModule *m, int state);
/* Reads a module's sidecar and checks it (version, sizes, ranges), resolving its files' paths. */
bool interior_module_load(const char *path, InteriorModule *m, char *err, size_t errSize);
/* Reads channel c's file of module m and checks it holds what the sidecar says. */
bool interior_image_load(const InteriorModule *m, int c, InteriorImage *img, char *err, size_t errSize);
void interior_image_free(InteriorImage *img);
/* Mends a depth image's solids that never end (interior_def.c), a view's layers to a call: view 0 .. viewN[0] * viewN[1] - 1.
 * Returns how many texels it changed. */
int  interior_depth_mend(const InteriorModule *m, InteriorImage *img, int view);
/* Layers in channel c's image. */
int  interior_channel_layers(const InteriorModule *m, int c);
/* Which of the n modules suit a floor plate d whole metres deep (0 .. INTERIOR_PLATE_METRES - 1), a bit each
 * (docs/interior-impostors.md, section 20): the renderer's pick table (interiors.c) and city_test --tower. */
uint32_t interior_plate_mask(const InteriorModule *mods, int n, int d);
