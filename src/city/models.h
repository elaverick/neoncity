#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Models: authored meshes the city sets down whole (src/city/props.c), each a
 * file of its own, assets/models/<name>.glb, read once at startup.
 *
 * The file is a glTF 2.0 binary holding the mesh alone: one triangle
 * primitive with POSITION, NORMAL and TEXCOORD_0 (floats) and 16- or 32-bit
 * indices, in metres, standing on y = 0, centred on x and z, its front
 * towards +z. Its materials are only names: the authored materials that
 * shade it, assets/materials/<material>.json (PBR_<MATERIAL>), whose maps are
 * baked to its texture coordinates. The primitive's own is the first; more
 * are its liveries, the file's variants (KHR_materials_variants), each piece
 * of it set down wearing one. tools/model_pack.c makes them (README, "Models").
 *
 * The generator reads them, so they are loaded before any chunk is (the game
 * in main, the tests before they generate), and are read-only afterwards. A
 * model whose file is missing or malformed is absent: what would use it isn't
 * placed (props.c), or keeps its procedural stand-in (the lobby sofa), the
 * same in every chunk, its mesh and its collision. */

/* PM_SIGNAL's value is shaders/city/props.glsl's too. A name "file:mesh" is one
 * named mesh of a file holding several (the urban pod's body, glass and doors,
 * tools/car_pack.py), the rest of the file's rules the same, except that the
 * pieces after a set's first need not stand on y = 0 or be centred: they are in
 * its frame. */
enum { PM_BOLLARD = 0, PM_BIN, PM_MAILBOX, PM_DUMPSTER, PM_AIRCON, PM_SIGNAL, PM_BUTTON, PM_SOFA,
       PM_POD_BODY, PM_POD_GLASS, PM_POD_DOOR_L, PM_POD_DOOR_L_GLASS, PM_POD_DOOR_R, PM_POD_DOOR_R_GLASS,
       /* the office floors' furniture (tools/office_pack.py): piece OP_*'s level l is PM_OFFICE + OP_* x PM_OFFICE_LODS + l,
        * in its high-poly model's frame; then the panels of theirs that light up */
       PM_OFFICE, PM_O_SCREEN = PM_OFFICE + 15 * 3, PM_O_DIFFUSER, PM_O_SHADE, PM_COUNT };
enum { OP_CHAIR = 0, OP_DESK, OP_COMPUTER, OP_LAMP, OP_PARTITION, OP_CABINET, OP_BLACKBOARD, OP_INTRAY, OP_PHONE, OP_PEN, OP_ARMCHAIR,
       OP_PRINTER, OP_SIDE_TABLE, OP_TABLE, OP_TABLE_LAMP, OP_COUNT };
#define PM_OFFICE_LODS 3
_Static_assert(OP_COUNT * PM_OFFICE_LODS == PM_O_SCREEN - PM_OFFICE, "PM_O_SCREEN follows the pieces' levels");
#define MODEL_LIVERIES 4   /* materials to a model, at most */

typedef struct ModelVertex { float p[3], n[3], uv[2]; } ModelVertex;
typedef struct Model {
    ModelVertex *v;
    uint32_t    *ix;
    uint32_t     nv, ni;
    float        mn[3], mx[3];   /* bounds */
    uint8_t      pbr[MODEL_LIVERIES];   /* the materials that shade it (PBR_*): its own, then its liveries' */
    uint8_t      liveries;              /* how many (at least 1) */
    /* a part that turns (a car's door): its mesh node's extras { "hinge": [x, y, z], "axis": [x, y, z], "open": degrees },
     * a point on its axis in the set's frame, the axis (opening turns about it by the right hand), how far it opens */
    bool         hinged;
    float        hinge[3], axis[3], open;
} Model;

/* Each model's file name (without .glb). */
extern const char *const MODEL_NAMES[PM_COUNT];

/* Loads every model from dir/models (dir NULL: the asset roots, src/core/assets.h),
 * replacing any loaded before. Returns how many loaded; reports the rest on stderr. */
int          models_load(const char *dir);
void         models_free(void);
/* Model pm, or NULL if it isn't loaded. */
const Model *model_get(int pm);
/* (snag 2026-12-15) How the kit (src/gen, which the labs link without this file) finds a model it takes whole, the
 * condenser's (pmodel_retrofit.c m_r_aircon): whoever builds the kit's library with the models loaded points it at
 * model_get (kit_create, city_test); NULL, the module's stand-in. */
extern const Model *(*pm_model_source)(int pm);
/* Reads one model file into m (allocating its arrays; model_free releases
 * them), finding its materials among the authored ones. On error returns false with the reason in err. */
bool         model_read(const char *path, Model *m, char *err, size_t errSize);
/* The same for the mesh named mesh of a file of several (NULL: the file's only mesh). */
bool         model_read_mesh(const char *path, const char *mesh, Model *m, char *err, size_t errSize);
/* A model's file name (without .glb) and its mesh's name (NULL: the file's only one): "file:mesh" split. */
void         model_name_split(const char *name, char *file, size_t fileSize, const char **mesh);
void         model_free(Model *m);
