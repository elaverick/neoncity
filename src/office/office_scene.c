#include "kit.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* A scene's common values and its hash (office_scene.h): shared by the baker's test modules
 * (tools/interior_bake/scene.c) and the generated floors (floor_scene.c). */

const char *const LIGHT_STATE_SUFFIX[LIGHTS_COUNT] = { "", "_late", "_cleaners", "_dark" };

void scene_defaults(Scene *s, const char *name, int type, float W, float D) {
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->type = type;
    s->W = W; s->H = 4.0f; s->D = D;
    s->ceilY = 3.4f;
    s->sill = 0.05f; s->head = 3.35f;
    s->period = W;
    s->xmin = -1e9f; s->xmax = 1e9f;
    s->outside[0] = 0.06f; s->outside[1] = 0.05f; s->outside[2] = 0.09f;
    s->ambient = 0.02f;
    s->bays = (int)lroundf(W / 3.0f);
    s->bayW = 3.0f;
}

/* FNV-1a over what a bake sees of the scene. */
static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}

uint64_t scene_hash(const Scene *s) {
    uint64_t h = 14695981039346656037ull;
    h = fnv(h, s->verts, sizeof(float) * 3 * s->nverts);
    h = fnv(h, s->idx, sizeof(uint32_t) * s->nidx);
    h = fnv(h, s->meshes, sizeof(BakeMesh) * (size_t)s->nmeshes);
    h = fnv(h, s->mats, sizeof(BakeMat) * (size_t)s->nmats);
    h = fnv(h, s->insts, sizeof(BakeInst) * (size_t)s->ninsts);
    h = fnv(h, s->attrs, sizeof(float) * 5 * s->nverts);
    for (int i = 0; i < s->nimages; ++i) h = fnv(h, s->images[i].bytes, s->images[i].size);
    return h;
}

bool scene_side(Scene *s, int side) {
    const bool corner = s->tile == FT_CORNER;
    if (s->tile == FT_NONE || side < 0 || side >= SIDE_COUNT || (corner && side == SIDE_RIGHT)) return false;
    s->side = side;
    s->sideW = corner ? s->box : side == SIDE_FRONT ? s->W : s->D;
    s->sideD = corner ? s->box : side == SIDE_FRONT ? s->D : s->W;
    return true;
}

void scene_free(Scene *s) {
    for (int i = 0; i < s->nimages; ++i) free(s->images[i].bytes);
    free(s->images); free(s->attrs);
    free(s->verts); free(s->idx); free(s->meshes); free(s->mats); free(s->insts); free(s->lights);
    memset(s, 0, sizeof(*s));
}
