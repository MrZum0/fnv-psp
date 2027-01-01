#ifndef FNV_PSP_RS_H
#define FNV_PSP_RS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FnvRsFrustum {
    float planes[6][4];
    float eye[3];
    float detail_dist[3];
} FnvRsFrustum;

typedef struct FnvRsAabb {
    float   min[3];
    float   max[3];
    uint8_t detail_group;
    uint8_t pad[3];
} FnvRsAabb;

typedef struct FnvRsCellCoord {
    int32_t  x;
    int32_t  y;
    uint32_t ring;
} FnvRsCellCoord;

typedef struct FnvRsTerrainReq {
    const float *grid;
    uint32_t     dim;
    float        u;
    float        v;
} FnvRsTerrainReq;

typedef struct FnvRsTerrainOut {
    float height;
    float nx;
    float ny;
    float nz;
} FnvRsTerrainOut;

typedef struct FnvRsCapsule {
    float    x, y, z;
    float    radius;
    float    height;
    uint32_t grounded;
} FnvRsCapsule;

typedef struct FnvRsColTri {
    float v0[3];
    float v1[3];
    float v2[3];
    float normal[3];
} FnvRsColTri;

typedef struct FnvRsHitIn {
    float   base_damage;
    float   condition_01;
    float   target_dt;
    float   target_dr;
    uint8_t ammo_subtype;
    uint8_t is_crit;
    uint8_t has_better_crits;
    uint8_t limb;
} FnvRsHitIn;

typedef struct FnvRsHitOut {
    float    final_damage;
    float    limb_damage;
    uint32_t dt_blocked;
} FnvRsHitOut;

typedef struct FnvRsVatsIn {
    int32_t skill;
    float   dist_m;
    uint8_t limb;
    uint8_t has_sniper;
    uint8_t pad[2];
} FnvRsVatsIn;

typedef struct FnvRsSkinVert {
    float    u, v;
    uint32_t color;
    int8_t   nx, ny, nz, pad;
    float    x, y, z;
} FnvRsSkinVert;

typedef struct FnvRsSkinWeight {
    uint8_t b0, b1, w0, w1;
} FnvRsSkinWeight;

typedef struct FnvRsSkinReq {
    const FnvRsSkinVert   *rest;
    const FnvRsSkinWeight *weights;
    const float          (*bone_mats)[12];
    uint32_t               bone_count;
    FnvRsSkinVert         *out;
    uint32_t               vert_count;
} FnvRsSkinReq;

/* All 8 FFI symbols strictly obey MIPS EABI32 <-> O32 (<=4 ptr/int args, int/ptr/void return) */
const char *fnv_rs_backend_name(void);
uint32_t    fnv_rs_cull_aabbs_frustum(const FnvRsFrustum *fr, const FnvRsAabb *boxes,
                                      uint8_t *vis_out, uint32_t count);
uint32_t    fnv_rs_stream_plan(int32_t cell_x, int32_t cell_y, FnvRsCellCoord out_cells[9]);
uint32_t    fnv_rs_terrain_sample(const FnvRsTerrainReq *req, FnvRsTerrainOut *out);
uint32_t    fnv_rs_collide_capsule_mesh(FnvRsCapsule *cap, const FnvRsColTri *tris,
                                        uint32_t tri_count, uint32_t max_iters);
void        fnv_rs_combat_damage(const FnvRsHitIn *inp, FnvRsHitOut *out);
int32_t     fnv_rs_vats_hit(const FnvRsVatsIn *inp);
uint32_t    fnv_rs_skin_verts_lbs(const FnvRsSkinReq *req);

#ifdef __cplusplus
}
#endif

#endif /* FNV_PSP_RS_H */
