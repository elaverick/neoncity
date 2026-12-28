#pragma once
#include "vkcore.h"
#include "mathlib.h"

/* The vendors' kit drawn instanced (roadmap NB2 in ~/.claude/plans/street-vendors.md).
 *
 * The module library: every module of the modelling kit (src/gen/pmodel.h) at
 * its three levels of detail, built once at start-up (on the worker threads),
 * baked (occlusion, wear), as the city's vertices (Vertex, MAT_KIT) with
 * 16-bit indices in two device-local buffers. A module's level is one indexed
 * draw of it.
 *
 * Each frame the chunk streamer hands over the near vendor layer's instances
 * (KitInst, src/city/city.h) of the chunks it draws: each is culled against
 * the view, given its level (the finest its distance allows, L0 to 8 m, L1 to
 * 30 m, L2 beyond, made coarser while that level would put more than
 * KIT_TRI_PX triangles on each pixel the module covers), shrunk away before its own fade
 * distance (a few metres for a rivet, KIT_DISTANCE for a stool), and written to
 * this frame's instance buffer grouped by module and level, one indirect
 * indexed draw a group. The draws go through the city's shading (city.frag,
 * the depth prepass and so the ray-traced shadows it receives): kit.vert reads
 * the instance as a second, per-instance vertex binding. An office piece's instance may be mirrored (EI4a: its
 * determinant negative): those are drawn apart, their triangles' winding taken the other way.
 *
 * Shadows they cast: a BLAS over each module's middle level (L1), and a TLAS
 * instance for each kit instance within KIT_RT_RANGE whose module is big enough
 * to matter (KIT_RT_RADIUS), whatever the view (as the chunks'). */

#define KIT_RT_RANGE   35.0f    /* m: kit instances this near cast ray-traced shadows */
#define KIT_RT_RADIUS  0.10f    /* m: ...if their module reaches this far (stools, pots, pans, gas, the fan: not jars, knobs, hooks) */

typedef struct KitGpu KitGpu;
struct Rt;
struct KitInst;
struct KitLeaf;

/* One frame's instance on the GPU (kit.vert, binding 1): the module's frame to camera-relative, rows. */
typedef struct KitInstGPU {
    float    row[3][4];
    uint32_t seed, chunk, part, base;   /* base: the float's bits (Vertex.base); chunk: its record | KIT_INST_SHUT */
} KitInstGPU;
#define KIT_INST_SHUT 0x80000000u   /* SF4: its vendor is shut (kit.vert: its lit glass dark) */

typedef struct KitStats {
    int      modules, levels;
    int      libTris;             /* over every level */
    double   libMB;               /* vertices and indices */
    double   buildMs;             /* building and baking the library */
    int      offered, drawn[3];   /* this frame: instances handed over; drawn at each level */
    long     tris;                /* triangles drawn */
    int      draws;               /* indirect draws */
    int      rtInstances, blas;   /* TLAS instances added, module BLASes built, */
    int      blasWaiting;         /* and still to be, the frame's build budget being spent */
    int      leaves;              /* HM7b1c: instances turned with an open gate's leaf */
} KitStats;

KitGpu  *kit_create(VkCore *vk, struct Rt *rt);
void     kit_destroy(KitGpu *k);
/* Once per frame before kit_add: uploads the library (the first frame) and builds the modules' BLASes
 * (as the frame's budget allows); starts this frame's list. */
void     kit_begin(KitGpu *k, VkCommandBuffer cmd, int slot, uint64_t frame, const mat4 *viewProj, uint32_t screenH);
/* A chunk's instances: origin its camera-relative origin; rec its chunk record in this frame's draws
 * (-1: not drawn, its instances only cast shadows). leaf: the gates' leaves among them (HM7b1c), turned as
 * kit_set_gates has their gates open. mask: RT_MASK_*, which rays they stand in the way of; 0:
 * none, and they are drawn however far off, while they cover a pixel (EI9d). */
void     kit_add(KitGpu *k, int slot, const struct KitInst *inst, uint32_t n, const struct KitLeaf *leaf, uint32_t nleaf,
                 const float origin[3], int rec, uint32_t mask);
/* HM7b1c: the gates not at rest this frame (their keys, how far open, eased: 0 shut .. 1), and how far every other stands
 * open (0; 1 with --gates open), before the kit_adds */
#define KIT_MAX_GATES 256
void     kit_set_gates(KitGpu *k, const uint32_t *key, const float *open, int n, float rest);
/* Writes the frame's instances and draws (after the last kit_add). */
void     kit_end(KitGpu *k, int slot);
/* The frame's draws, with the kit pipeline (or its prepass one) bound: all but the glass. */
void     kit_draw(KitGpu *k, VkCommandBuffer cmd, int slot);
/* The frame's glass (pmodel.h pm_module_glass: the car's), with the kit's glass pipeline bound, after the sky. */
void     kit_draw_glass(KitGpu *k, VkCommandBuffer cmd, int slot);
/* EI4b: the explored office floor for its room cube (office_gpu.c): a face's instances of inst, all but the glass, culled to its view
 * (camera-relative) and written to buffers of their own, before kit_draw_cube draws them with the cube's pipeline bound. */
void     kit_cube_face(KitGpu *k, int slot, int face, const struct KitInst *inst, uint32_t n, const float origin[3], int rec, const mat4 *viewProj);
void     kit_draw_cube(KitGpu *k, VkCommandBuffer cmd, int slot, int face);
KitStats kit_stats(const KitGpu *k);
/* EI7a: the library for rays that shade what they hit (probe_gpu.c). A module's level that rays trace: where its triangles' indices
 * start, what to add to each, its BLAS (rt.h; -1: none, or not built yet) and its bounds. Its vertices are Vertex, its indices 16 bits. */
typedef struct KitRays { uint32_t firstIndex; int32_t vertexOffset; int blas; float centre[3], radius; } KitRays;
KitRays  kit_rays(const KitGpu *k, int module);
const Buffer *kit_vertices(const KitGpu *k);
const Buffer *kit_indices(const KitGpu *k);
/* EI7b: what of an office's pane (PMK_O_PANE) the rays that go through it must know besides its part, in 8 bits: how far a window's film
 * reaches up it, or how a blind's slats are tilted (shaders/office_light.glsl: panePasses). */
uint32_t kit_pane_look(const struct KitInst *inst);
/* Another number once any of the modules from `first` on has a BLAS it hadn't, or another (rt_blas_address). */
uint64_t kit_rays_stamp(const KitGpu *k, int first);
