#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Baked interior impostors (docs/interior-impostors.md), read without the GPU
 * (src/render/interiors.c uploads them; tests/material_test.c checks every
 * file). assets/interiors/catalogue.json names the modules, with what the baker
 * makes each from (tools/interior_bake/floor_gen.c reads those):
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
 *   ext     BC7    view * K + layer: sqrt(E / ext_max) under each unit basis: street, neon, sky, screens */
#define INTERIOR_MAX_MODULES 16
#define INTERIOR_NEAR_SLOTS  4    /* modules' near tiers (<name>.near.*, 32 texels a metre) resident at once */
#define INTERIOR_TABLE_SIZE  (INTERIOR_MAX_MODULES + INTERIOR_NEAR_SLOTS)
#define INTERIOR_MAX_BAYS    8
#define INTERIOR_FORMAT_VERSION 3
#define INTERIOR_PLATE_METRES 64   /* the plate depths a module is chosen for: 0 to 63 m */
enum { INTERIOR_LINT, INTERIOR_ALBEDO, INTERIOR_DEPTH, INTERIOR_FLAGS, INTERIOR_EXT, INTERIOR_CHANNELS };
enum { INTERIOR_THROUGH, INTERIOR_CORE, INTERIOR_CORNER };   /* InteriorModule.type */
enum { INTERIOR_STATE_AFTER_HOURS, INTERIOR_STATE_LATE_SHIFT, INTERIOR_STATE_CLEANERS, INTERIOR_STATE_SCREENS };   /* InteriorModule.state */
extern const char *const INTERIOR_CHANNEL_NAMES[INTERIOR_CHANNELS];
extern const uint32_t INTERIOR_CHANNEL_FORMATS[INTERIOR_CHANNELS];   /* VkFormat */

typedef struct InteriorModule {
    char  name[64];
    int   type;                      /* INTERIOR_* */
    int   state;                     /* INTERIOR_STATE_* */
    float size[3];                   /* W, H, D in metres */
    float ceiling;                   /* the slab's underside above the floor */
    float opening[2];                /* the glass: sill, head */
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
    float bayExt[INTERIOR_MAX_BAYS][4];   /* each bay's mean under each exterior basis */
    char  files[INTERIOR_CHANNELS][1024];   /* resolved beside the sidecar */
} InteriorModule;

/* An image file of a channel, the whole file read. */
typedef struct InteriorImage {
    uint32_t format, width, height, layers;
    uint64_t offset, length;         /* the one level's every layer, in data */
    uint8_t *data;
    size_t   size;
} InteriorImage;

/* Reads the catalogue: up to max module names. On error returns false with the reason in err. */
bool interior_catalogue_load(const char *path, char names[][64], int max, int *count, char *err, size_t errSize);
/* Reads a module's sidecar and checks it (version, sizes, ranges), resolving its files' paths. */
bool interior_module_load(const char *path, InteriorModule *m, char *err, size_t errSize);
/* Reads channel c's file of module m and checks it holds what the sidecar says. */
bool interior_image_load(const InteriorModule *m, int c, InteriorImage *img, char *err, size_t errSize);
void interior_image_free(InteriorImage *img);
/* Layers in channel c's image. */
int  interior_channel_layers(const InteriorModule *m, int c);
/* Which of the n modules suit a floor plate d whole metres deep (0 .. INTERIOR_PLATE_METRES - 1), a bit each
 * (docs/interior-impostors.md, section 20): the renderer's pick table (interiors.c) and city_test --tower. */
uint32_t interior_plate_mask(const InteriorModule *mods, int n, int d);
