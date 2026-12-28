#pragma once
#include "vkcore.h"
#include "mathlib.h"
#include "chunks.h"
#include "clouds.h"
#include "doors.h"
#include "grass_species.h"
#include "terrain_clip.h"

/* A clipmap level as the terrain draws it this frame, for the shaders that
 * read its heights (shaders/terrain/dir_shadow.glsl): terrain.vert's push
 * constant (TerrainPush) in vec4s. */
typedef struct TerrainLevelGPU {
    float   a[4];   /* anchor x, z (the coarsest window's corner, camera-relative); morph x, z */
    float   b[4];   /* offset x, z (this window's corner less the anchor); spacing (m); fade */
    int32_t c[4];   /* the window's corner's storage slot x, z; the parent's slot x, z */
    int32_t d[4];   /* level, top, 0, 0 */
} TerrainLevelGPU;

/* Per-frame globals; layout must match `Frame` in shaders/common.glsl (std140). */
typedef struct FrameUBO {
    mat4    viewProj;      /* camera-relative */
    mat4    rayBasis;      /* col0 = right*tan(fovx/2), col1 = up*tan(fovy/2), col2 = forward */
    float   camPos[4];     /* xyz world (approximate), w = time in seconds */
    float   camFwd[4];     /* xyz forward, w = view distance */
    float   screen[4];     /* width, height, 1/width, 1/height */
    float   weather[4];    /* rain intensity (0 dry, RAIN_DRIZZLE drizzle .. 1 downpour), street wetness, haze datum (world Y the haze thins above), the chunks' edge (m: edgeFog) */
    float   shelter[4];    /* shelter map: camera-relative centre x, z; half-width; unused (renderer.c) */
    float   shadow[4];     /* ray-traced shadows: frame number, on (1) / off (0), where sample 0 lies in a pixel (renderer.c) */
    mat4    prevViewProj;  /* the previous frame's viewProj for this frame's camera-relative positions (renderer.c) */
    float   sky[4];        /* the city's light in the air round the camera (0 countryside .. 1 city), how many cities[], cloud cover over the camera, how wet the ground is under the cloud (src/app/weather.c) */
    float   cities[CLOUD_CITIES][4];   /* the settlements whose clouds are drawn: camera-relative centre x, z; footprint radius; the ground its deck hangs over (world Y: city_settlement_ground) */
    float   moon[4];       /* towards the moon, in the camera's local frame (src/app/main.c: sky_ubo); its light against a full moon's (0 once it has set) */
    float   sun[4];        /* towards the sun, in the camera's local frame; its altitude's sine */
    float   starsTurn[16]; /* mat4: the stars' frame (equatorial, of date) from the camera's local one */
    uint32_t doorInfo[4];  /* how many doors (src/app/lobby_doors.c: lobby_doors_frame), unused */
    uint32_t doorKey[DOOR_SLOTS / 4][4];   /* their keys, four to a vector */
    float   doorState[DOOR_SLOTS][4];      /* how far each is open (0..1, eased), a revolving one's angle (rad), unused */
    float   ground[4];     /* the camera's x, z wrapped to 64 chunks (renderer.c: the land's textures), unused, unused */
    float   grass[4];      /* the camera's x, z in its grass patch (m), the --grass-debug view (GRASS_DEBUG_*), unused (renderer.c) */
    int32_t grassPatch[4]; /* the camera's grass patch: world x, z over GRASS_PATCH_M, rounded down; unused, unused (renderer.c) */
    GrassSpeciesGPU grassSpecies[GRASS_SPECIES];   /* the species' profiles (src/grass/grass_species.h; renderer.c) */
    float   wake[GRASS_WAKE_POINTS][4];       /* the player's wake through the grass, newest first: camera-relative x, y, z, age (s) (src/grass/grass_wake.h: src/app/main.c) */
    float   wakeW[GRASS_WAKE_POINTS / 4][4];  /* each point's weight, four to a vector */
    float   wakeBox[4];    /* camera-relative min x, min z, max x, max z the wake reaches */
    float   wakeInfo[4];   /* how many points, unused, unused, unused */
    float   landGrid[4];   /* the land's lamps (src/render/chunks.c: build_land_records): camera-relative x, z of the grid's corner; unused, unused */
    int32_t landCells[LAND_GRID * LAND_GRID];   /* each cell's chunk record (-1: none), rows of z, four to a vector */
    float   landRects[LAND_GRID * LAND_GRID][4];   /* camera-relative x0, z0, x1, z1 its lights reach (x0 > x1: none) */
    /* The directional light (the sun by day, the moon by night: dirMix): towards it, in the camera's
     * local frame; DIR_SHADOW_* (shaders/terrain/dir_shadow.glsl): its shadows
     * marched through the clipmap, traced in the TLAS near the camera (renderer.c) */
    float   dirLight[4];
    /* The clipmap drawn (terrain_gpu.c: terrain_gpu_frame_levels): the finest
     * level drawn (TERRAIN_CLIP_LEVELS: none), the highest ground in it (world
     * Y), the coarsest level in the shadows' TLAS (-1: none), unused */
    float   terrainInfo[4];
    TerrainLevelGPU terrainLevel[TERRAIN_CLIP_LEVELS];   /* from the finest drawn on */
    /* each drawn level's storage blocks' highest ground (world Y), over the
     * block and the eight round it (so over every triangle touching it), rows
     * of z, four to a vector: the march skips a block the ray passes over */
    float   terrainBlocks[TERRAIN_CLIP_LEVELS * TERRAIN_CLIP_NB * TERRAIN_CLIP_NB / 4][4];
    /* The exposure (src/core/light_units.h; src/app/main.c: exposure_ubo): the
     * pre-exposure every pass that writes colour multiplies it by (EXPOSE in
     * shaders/common.glsl), its inverse, the exposure (the eye's, as last read
     * back: EXPOSURE), its EV100. The pre-exposure is the exposure, but in a
     * --preexpose check */
    float   exposure[4];
    /* The air's light at the eye (shaders/atmo_eye.comp; src/render/
     * atmosphere_gpu.c reads it back, a couple of frames late): the sun's
     * through the air and how much of its disc is up; the moon's (MOON_AIR of
     * it) and the same; the mean radiance all round; the sky's above; then
     * the sky's irradiance (pi a and (2 pi / 3) b's x, y, z: atmo_eye.comp)
     * (renderer.c) */
    float   air[8][4];
    /* Which light dirLight is, and how much of each lights the land (DN4;
     * renderer.c): the sun's share (1 while it is the directional light, 0
     * once it is the moon), the moon's (fading in as the sun sinks through
     * twilight), the directional light's disc's angular radius (rad: the
     * shadows' penumbra), unused */
    float   dirMix[4];
    /* The city's own clock (DN7; src/app/main.c: frame_ubo): the local mean
     * solar time at the camera's longitude (hours, 0..24), the day of the
     * week there (0 Monday .. 6 Sunday), unused, unused. The windows and the
     * impostors' light states follow it (shaders/common.glsl: cityHours) */
    float   clock[4];
    uint32_t vendorOpen[4]; /* SF4: the street vendors' hours codes shown open (bit c: code c; src/gen/noodle_bar.c nb_hours_shown) */
    float   smog[4];       /* the smog's top over the cities' cloud (hazeAmount), in the haze's heights (over weather[2]): over the eye, cloud cover over the eye (the deck's, whatever the eye's height), the lowest over any drawn city (1e9: none), unused (src/app/weather.c) */
    uint32_t office[4];    /* EI4a: the band of a facade left out, the office floor inside it being drawn: its building's seed, section and floor; 1 (0: none) (office_floor_band) */
    float   officeCube[6][4]; /* EI4b: the room cube's faces, each from where the eye was as it was drawn (camera-relative; w one over its pre-exposure, 0: none) (office_gpu.c) */
    uint32_t changes[CHANGE_VIEWS / 2][4]; /* EI9d: the towers whose change of lifts is drawn itself behind its windows, two an entry: building's seed, section */
    float   changeInfo[4]; /* how many; how far off they are drawn (m); unused, unused (src/app/office_floor.c) */
    float   outside[4];    /* EI6: the outside cube: the explored floor's middle, camera-relative, where it is seen from; 1 once it is filled (2: shown in the windows), 0: none (outside_gpu.c) */
} FrameUBO;

typedef struct Renderer Renderer;

Renderer *renderer_create(VkCore *vk, ChunkSystem *chunks);
void      renderer_destroy(Renderer *r);
/* Renders and presents one frame. cam is the precise world-space camera position. */
void      renderer_frame(Renderer *r, const FrameUBO *ubo, const double cam[3], bool resized);
/* The active frame (TerrainFrame) has changed to f, the camera now at cam in
 * it. In a frame of another lineage what was built in the old one is dropped
 * (the chunks, the proxies), the clipmap is taken from what was made ready
 * in f (renderer_frame_ahead) or else refilled at once, and nothing is
 * reprojected from the last frame; in any, the roads are taken again. Call it
 * before the frame's renderer_frame. */
struct TerrainFrame;
void      renderer_set_frame(Renderer *r, const struct TerrainFrame *f, const double cam[3]);
/* The frame the camera may change into next (Frames.ahead), or NULL; cam in
 * the active frame. In it the clipmap is filled beforehand, round the camera,
 * on a thread of its own. Call it every frame. */
void      renderer_frame_ahead(Renderer *r, const struct TerrainFrame *f, const double cam[3]);
uint64_t  renderer_frame_index(Renderer *r);
/* Ray-traced shadows on or off (they stay off without ray queries). */
void      renderer_set_shadows(Renderer *r, bool on);
bool      renderer_shadows(Renderer *r);
/* Debug views (F10 steps through them): DEBUG_VIEW_LIGHTS only the city's lights on each surface, so their
 * shadows stand out; DEBUG_VIEW_DAYLIGHT only the city's daylight terms (common.glsl cityDaylightParts);
 * DEBUG_VIEW_PROBES what the explored office floor's light probes give each of its surfaces, on white, and
 * DEBUG_VIEW_BALLS that and the probes themselves, a ball each (EI7a: shaders/probe/debug.frag). */
enum { DEBUG_VIEW_OFF, DEBUG_VIEW_LIGHTS, DEBUG_VIEW_DAYLIGHT, DEBUG_VIEW_PROBES, DEBUG_VIEW_BALLS, DEBUG_VIEW_COUNT };
void      renderer_set_shadow_debug(Renderer *r, int view);
int       renderer_shadow_debug(Renderer *r);
/* --vendor-debug / F7: noodle bars' far shells drawn magenta (their near bodies not resident: still baking, or far). */
void      renderer_set_vendor_debug(Renderer *r, bool on);
void      renderer_set_relief(Renderer *r, int mode);   /* PD0: 0 on, 1 off, 2 the layers' debug view */
bool      renderer_vendor_debug(Renderer *r);
/* The --grass-debug view painted on the land (GRASS_DEBUG_*: src/grass/grass_rules.h; 0 off). */
void      renderer_set_grass_debug(Renderer *r, int view);
/* The caves' debug view (shaders/terrain/cave.frag): 0 off, 1 their normals,
 * 2 lit from the eye, 3 lit from the eye and tinted by level. In any of them
 * the terrain and the grass aren't drawn and the caves' both faces are (their
 * outsides darker), so a system can be seen whole from above. */
void      renderer_set_cave_debug(Renderer *r, int view);
/* The grass's blades on or off (src/render/grass_gpu.c; off where the GPU can't), and each
 * level of detail's room, at most this many blades (0: their own, GRASS_CAP_*). */
void      renderer_set_grass(Renderer *r, bool on);
void      renderer_set_grass_cap(Renderer *r, uint32_t cap);
/* The grass's patches, roots and blades a frame slot ago (a few lines of text). */
void      renderer_grass_stats(Renderer *r, char *buf, size_t n);
/* Baked interior impostors (src/render/interiors.c): the share of eligible office floors
 * (curtain-wall and ribbon-window offices) drawn with them, 0 for none; and how many modules loaded. */
void      renderer_set_impostors(Renderer *r, float share);
float     renderer_impostors(Renderer *r);
int       renderer_impostor_modules(Renderer *r);
/* How long the GPU spends on each pass, smoothed over recent frames (one line of text). */
void      renderer_gpu_times(Renderer *r, char *buf, size_t n);
/* The same for the latest frame the GPU has finished alone (two frames behind). */
void      renderer_gpu_last(Renderer *r, char *buf, size_t n);
/* Whether the terrain draws the levels its screen-space error asks for, filled
 * and done blending. */
bool      renderer_terrain_settled(Renderer *r);
/* The terrain clipmap's state and update cost (one line of text). */
void      renderer_terrain_stats(Renderer *r, char *buf, size_t n);
/* Whether every distant proxy tile in range is ready to draw, bar those a
 * full pool turned away (the far edge, as the tiles are asked for nearest first). */
bool      renderer_proxies_settled(Renderer *r);
/* The distant proxies' tiles and draws (one line of text). */
void      renderer_proxy_stats(Renderer *r, char *buf, size_t n);
bool      renderer_outside_stats(Renderer *r, char *buf, size_t n);   /* the outside cube's; false if it has never been drawn */
bool      renderer_floor_lit(Renderer *r);    /* the light its probes gather for the office floor set (chunks_set_office) has settled, or it has none to gather; false without a floor */
bool      renderer_probe_stats(Renderer *r, char *buf, size_t n);     /* the office floor's light probes'; false if they have never run */
/* Auto exposure (src/render/exposure_gpu.c): manualEv shows the frames at
 * that EV100 (NAN: the eye adapts to the scene, dt seconds since the last
 * frame); snap takes the eye straight to the scene's exposure. Call it before
 * each renderer_frame. renderer_exposure: the EV100 the latest finished frame
 * was shown at, where the eye was heading and what the scene metered. */
void      renderer_set_exposure(Renderer *r, float manualEv, float dt, bool snap);
/* EI5a: the camera was carried d this frame, and all it sees with it (a lift's car): its histories look back that much less far. */
void      renderer_carry(Renderer *r, const double d[3]);
float     renderer_exposure(Renderer *r, float *target, float *metered);
/* The air's light at the eye as the latest finished frame left it (frame.air):
 * the sun's and the moon's through the air (rgb; w how much of the disc is
 * up), the mean radiance all round, the clear sky's light on level ground
 * (rgb: common.glsl skyIrradiance). Any may be NULL. */
void      renderer_air(Renderer *r, float sun[4], float moon[4], float sky[4], float level[3]);
/* Saves the next presented frame as a 24-bit BMP. */
void      renderer_request_screenshot(Renderer *r, const char *path);
