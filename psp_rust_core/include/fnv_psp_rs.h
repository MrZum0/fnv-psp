#ifndef FNV_PSP_RS_H
#define FNV_PSP_RS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * C11 FFI Header for `psp_rust_core` (no_std Rust MIPS2 / Host Core)
 * Inspired by slaterain/nv-rs, AndrewAltimit/rust-psp & hobbo91/ReSA-PSP-DX
 *
 * ABI Guarantee:
 * Every exported Rust entry point accepts ONLY 0..4 pointer/uint32 arguments
 * (`$a0..$a3`) and returns ONLY `void`, `uint32_t`, `int32_t`, or `const char*`
 * (`$v0`). On Sony PSP (`TARGET_PSP`), `rust_o32_trampoline.S` bridges the
 * PSPSDK MIPS EABI32 caller to the `rustc --target mipsel-sony-psp` MIPS O32
 * callee (allocating O32's 16-byte caller home area, setting `$t9`, and
 * preserving EABI32 callee-saved odd FPRs `$f21/$f23/$f25/$f27/$f29/$f31`).
 * ============================================================================ */

#define FNV_RS_MOJAVE_HUB_COUNT 32
#define FNV_RS_WORLD_HALF       3600.0f
#define FNV_RS_GB_CELL_M        58.514286f

typedef enum FnvRsAmmoSubtype {
    FNV_AMMO_STD = 0,
    FNV_AMMO_HP  = 1,
    FNV_AMMO_AP  = 2,
    FNV_AMMO_OC  = 3,
    FNV_AMMO_MC  = 4,
    FNV_AMMO_SUBTYPE_COUNT = 5
} FnvRsAmmoSubtype;

typedef struct RsHubMeta {
    uint8_t id;
    uint8_t zone_id;
    uint8_t is_settlement;
    uint8_t landmark_kind; /* 1=Lucky38, 2=Helios, 3=Dinky, 4=HooverDam, 5=RangerStatues, 6=BlackMtn, 7=Repconn */
    float   ax;
    float   az;
    uint8_t map_x;
    uint8_t map_y;
} RsHubMeta;

typedef struct RsStreamReq {
    float px;
    float pz;
    float neighbor_dist;
    float horizon_dist;
} RsStreamReq;

typedef struct RsStreamPlan {
    int32_t primary_hub;
    int32_t neighbor_a;
    int32_t neighbor_b;
    int16_t sector_gx;
    int16_t sector_gz;
    float   primary_dist;
    uint8_t landmark_count;
    uint8_t landmark_hubs[8];
} RsStreamPlan;

typedef struct RsSphere {
    float x, y, z, r;
} RsSphere;

typedef struct RsCullFrustum {
    float eye_x, eye_z;
    float fwd_x, fwd_z;
    float right_x, right_z;
    float fov_tan_pad;
    float max_dist;
} RsCullFrustum;

/* v0.16.0: Exact 6-plane homogeneous AABB frustum + 3-tier detailGroup distance culler
 * (inspired by fnv_decomp_psvita_port frustum_clip.h & world_streaming.h). */
typedef struct RsAabbItem {
    float   min_x, min_y, min_z;
    float   max_x, max_y, max_z;
    uint8_t detail_group; /* 0=Architecture/Terrain, 1=Clutter/Furniture/Crates, 2=Flora/Cacti */
    uint8_t pad[3];
} RsAabbItem;

typedef struct RsFrustum6 {
    float planes[6][4];   /* L, R, B, T, Near, Far inward-facing clip planes (a,b,c,d) */
    float eye_x, eye_y, eye_z;
    float detail_dist[3]; /* Max draw distance for detail_group 0, 1, 2 */
} RsFrustum6;

typedef struct RsSkinParams {
    float   min_y, span_y, cx, cz, half_x;
    uint8_t is_tpose;
    float   c_ll, s_ll, c_rl, s_rl;
    float   c_la, s_la, c_ra, s_ra;
} RsSkinParams;

typedef struct RsCombatInput {
    float   weapon_base_dmg;
    float   weapon_cnd;
    uint8_t attacker_skill;
    uint8_t attacker_luck;
    uint8_t ammo_subtype;
    uint8_t body_part;
    uint8_t is_sneak_crit;
    uint8_t is_vats;
    uint8_t has_better_crits;
    uint8_t has_bloody_mess;
    float   target_dt;
    float   target_dr;
    uint8_t crit_roll_0_99;
} RsCombatInput;

typedef struct RsCombatResult {
    int32_t  final_damage;
    int32_t  limb_damage;
    uint8_t  was_crit;
    uint8_t  armor_blocked;
    uint16_t cnd_wear_x100;
} RsCombatResult;

typedef struct RsVatsInput {
    uint8_t skill;
    uint8_t perception;
    uint8_t body_part;
    uint8_t has_commando;
    float   weapon_spread;
    float   weapon_range;
    float   distance;
} RsVatsInput;

#define FNV_RS_POINT_HEIGHT      1u
#define FNV_RS_POINT_ROAD        2u
#define FNV_RS_POINT_MAPUV       4u
#define FNV_RS_POINT_RETAIL_LAND 8u

typedef struct RsPointQuery {
    int32_t  open_world;
    uint32_t flags;
    float    x;
    float    z;
} RsPointQuery;

typedef struct RsPointResult {
    float   height;
    int32_t road;
    int32_t map_x;
    int32_t map_y;
} RsPointResult;

typedef struct RsTerrainGridReq {
    int32_t  open_world;
    int32_t  ox_cell;
    int32_t  oz_cell;
    uint32_t tiles;
    float    step;
    float   *out_heights;
    uint8_t *out_roads;
} RsTerrainGridReq;

/* ---- Core 13 Rust FFI Entry Points (strictly 0..4 int/ptr args, int/ptr/void return) ---- */
uint32_t    fnv_rs_backend_flags(void);
const char *fnv_rs_backend_name(void);
const char *fnv_rs_ammo_name(uint32_t subtype);
void        fnv_rs_calc_combat_damage(const RsCombatInput *inp, RsCombatResult *out);
int32_t     fnv_rs_calc_vats_hit_req(const RsVatsInput *inp);
uint32_t    fnv_rs_cull_spheres_batch(const RsCullFrustum *frustum, const RsSphere *spheres,
                                      uint8_t *out_vis, uint32_t count);
uint32_t    fnv_rs_cull_aabbs_frustum_batch(const RsFrustum6 *frustum, const RsAabbItem *items,
                                            uint8_t *out_vis, uint32_t count);
void        fnv_rs_skin_pmdl_verts(const void *src, void *dst, uint32_t count, const RsSkinParams *params);
void        fnv_rs_eval_point_req(const RsPointQuery *q, RsPointResult *out);
void        fnv_rs_eval_terrain_grid_req(const RsTerrainGridReq *req);
uint32_t    fnv_rs_hub_count(void);
int32_t     fnv_rs_get_hub_meta(uint32_t hub_idx, RsHubMeta *out);
void        fnv_rs_plan_stream_req(const RsStreamReq *req, RsStreamPlan *out);

/* ---- Zero-Overhead Ergonomic C11 Inline Wrappers ---- */
static inline int32_t fnv_rs_calc_vats_hit(uint8_t skill, uint8_t perception, float weapon_spread,
                                           float weapon_range, float distance, uint8_t body_part,
                                           uint8_t has_commando) {
    RsVatsInput v;
    v.skill = skill;
    v.perception = perception;
    v.body_part = body_part;
    v.has_commando = has_commando;
    v.weapon_spread = weapon_spread;
    v.weapon_range = weapon_range;
    v.distance = distance;
    return fnv_rs_calc_vats_hit_req(&v);
}

static inline int32_t fnv_rs_road_proximity(float x, float z) {
    RsPointQuery q = { 1, FNV_RS_POINT_ROAD, x, z };
    RsPointResult r = { 0.0f, 0, 0, 0 };
    fnv_rs_eval_point_req(&q, &r);
    return r.road;
}

static inline float fnv_rs_terrain_height(int32_t open_world, float x, float z) {
    RsPointQuery q = { open_world, FNV_RS_POINT_HEIGHT, x, z };
    RsPointResult r = { 0.0f, 0, 0, 0 };
    fnv_rs_eval_point_req(&q, &r);
    return r.height;
}

static inline void fnv_rs_world_to_map_uv(float x, float z, int32_t *out_mx, int32_t *out_my) {
    RsPointQuery q = { 1, FNV_RS_POINT_MAPUV, x, z };
    RsPointResult r = { 0.0f, 0, 0, 0 };
    fnv_rs_eval_point_req(&q, &r);
    if (out_mx) *out_mx = r.map_x;
    if (out_my) *out_my = r.map_y;
}

static inline void fnv_rs_eval_terrain_grid(int32_t open_world, int32_t ox_cell, int32_t oz_cell,
                                            uint32_t tiles, float step, float *out_heights,
                                            uint8_t *out_roads) {
    RsTerrainGridReq req;
    req.open_world = open_world;
    req.ox_cell = ox_cell;
    req.oz_cell = oz_cell;
    req.tiles = tiles;
    req.step = step;
    req.out_heights = out_heights;
    req.out_roads = out_roads;
    fnv_rs_eval_terrain_grid_req(&req);
}

static inline void fnv_rs_plan_stream(float px, float pz, float neighbor_dist, float horizon_dist,
                                      RsStreamPlan *out) {
    RsStreamReq req;
    req.px = px;
    req.pz = pz;
    req.neighbor_dist = neighbor_dist;
    req.horizon_dist = horizon_dist;
    fnv_rs_plan_stream_req(&req, out);
}

#ifdef __cplusplus
}
#endif

#endif /* FNV_PSP_RS_H */
