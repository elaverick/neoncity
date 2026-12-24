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
    s->mullion = -1;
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
    const bool corner = s->tile == FT_CORNER, across = side == SIDE_LEFT || side == SIDE_RIGHT;
    if (side < 0 || side >= SIDE_COUNT || (side != SIDE_FRONT && !s->rings) || (side == SIDE_BACK && !corner && s->type != MOD_THROUGH)) return false;
    const float w = corner ? s->box[0] : s->W, d = corner ? s->box[1] : s->D, x0 = s->tile ? 0.0f : s->lane;
    s->side = side;
    s->sideW = across ? d : w;
    s->sideD = across ? w : d;
    s->sideAt = side == SIDE_LEFT ? x0 : side == SIDE_RIGHT ? x0 + w : side == SIDE_BACK ? d : 0.0f;
    if (side != SIDE_FRONT && s->mullion >= 0) {   /* seen from its other sides, a module that is no tile needs its own glass's mullions */
        const float step = s->bayW * 0.5f;
        for (float x = 0.0f; x < s->W - 0.01f; x += step) scene_box(s, s->mullion, 0, x - 0.03f, 0.0f, 0.02f, x + 0.03f, s->ceilY, 0.12f);
        scene_box(s, s->mullion, 0, 0.0f, 0.0f, 0.02f, s->W, 0.08f, 0.12f);
        s->mullion = -1;
    }
    return true;
}

bool scene_glass(const Scene *s, int side) {
    return side == SIDE_FRONT || (s->tile == FT_CORNER && side == SIDE_LEFT) || (s->tile == FT_NONE && side == SIDE_BACK);
}

void scene_free(Scene *s) {
    for (int i = 0; i < s->nimages; ++i) free(s->images[i].bytes);
    free(s->images); free(s->attrs);
    free(s->verts); free(s->idx); free(s->meshes); free(s->mats); free(s->insts); free(s->lights);
    memset(s, 0, sizeof(*s));
}
