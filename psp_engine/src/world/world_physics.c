#include "engine_v2.h"

#include <math.h>
#include <string.h>

static float sample_ground_height(const EngineV2 *e, float x, float z) {
    if (!e || !e->has_land || (e->cell_hdr.flags & FNV2_CELL_INTERIOR)) return 0.0f;
    float sz = (e->land_hdr.cell_size_m > 1.0f) ? e->land_hdr.cell_size_m : 64.0f;
    float u = (x - e->land_hdr.cell_origin_x) / sz + 0.5f;
    float v = (z - e->land_hdr.cell_origin_z) / sz + 0.5f;
    FnvRsTerrainReq req = { e->land_heights, FNV2_LAND_GRID_DIM, u, v };
    FnvRsTerrainOut out = { 0.0f, 0.0f, 1.0f, 0.0f };
    if (fnv_rs_terrain_sample(&req, &out)) return out.height;
    return 0.0f;
}

static int tri_overlaps_xz_box(const Fnv2ColTri *t, float minx, float maxx, float minz, float maxz) {
    float tx0 = t->v0[0], tx1 = t->v0[0];
    if (t->v1[0] < tx0) tx0 = t->v1[0];
    if (t->v1[0] > tx1) tx1 = t->v1[0];
    if (t->v2[0] < tx0) tx0 = t->v2[0];
    if (t->v2[0] > tx1) tx1 = t->v2[0];
    if (tx1 < minx || tx0 > maxx) return 0;
    float tz0 = t->v0[2], tz1 = t->v0[2];
    if (t->v1[2] < tz0) tz0 = t->v1[2];
    if (t->v1[2] > tz1) tz1 = t->v1[2];
    if (t->v2[2] < tz0) tz0 = t->v2[2];
    if (t->v2[2] > tz1) tz1 = t->v2[2];
    return !(tz1 < minz || tz0 > maxz);
}

void world_physics_step(EngineV2 *e, float dt) {
    if (!e) return;
    if (e->actions.crouch) e->player_crouching ^= 1;

    float speed = e->player_crouching ? 2.8f : 5.4f;
    if (e->player_swimming) speed = 3.2f;

    float sy = sinf(e->player_yaw), cy = cosf(e->player_yaw);
    float vx = (e->actions.move_z * sy + e->actions.move_x * cy) * speed;
    float vz = (e->actions.move_z * cy - e->actions.move_x * sy) * speed;

    e->player_pos[0] += vx * dt;
    e->player_pos[2] += vz * dt;

    int has_water = ((e->cell_hdr.flags & FNV2_CELL_HAS_WATER) && e->cell_hdr.water_height > -500.0f) ? 1 : 0;
    if (has_water && e->player_pos[1] < e->cell_hdr.water_height - 0.65f) {
        e->player_swimming = 1;
        e->player_vel[1] *= 0.85f;
        if (e->actions.jump) e->player_pos[1] += 2.6f * dt;
        e->player_o2 -= 5.0f * dt;
        if (e->player_o2 <= 0.0f) {
            e->player_o2 = 0.0f;
            e->stats.hp -= 8.0f * dt;
            if (e->stats.hp < 0.0f) e->stats.hp = 0.0f;
        }
    } else {
        e->player_swimming = 0;
        if (e->player_o2 < 100.0f) {
            e->player_o2 += 18.0f * dt;
            if (e->player_o2 > 100.0f) e->player_o2 = 100.0f;
        }
        if (e->actions.jump && e->player_grounded) {
            e->player_vel[1] = 5.4f;
            e->player_grounded = 0;
        }
        e->player_vel[1] -= 15.0f * dt;
        e->player_pos[1] += e->player_vel[1] * dt;
    }

    /* Broad-phase 2D spatial filter + Rust 4-iteration concave capsule-triangle solver (#14) */
    e->player_grounded = 0;
    if (e->col_tri_count > 0u) {
        static FnvRsColTri local_tris[256];
        uint32_t local_cnt = 0u;
        float rpad = 1.25f;
        float bx0 = e->player_pos[0] - rpad, bx1 = e->player_pos[0] + rpad;
        float bz0 = e->player_pos[2] - rpad, bz1 = e->player_pos[2] + rpad;
        for (uint32_t i = 0; i < e->col_tri_count && local_cnt < 256u; i++) {
            if (tri_overlaps_xz_box(&e->col_tris[i], bx0, bx1, bz0, bz1)) {
                memcpy(&local_tris[local_cnt++], &e->col_tris[i], sizeof(FnvRsColTri));
            }
        }
        if (local_cnt > 0u) {
            FnvRsCapsule cap;
            cap.x = e->player_pos[0]; cap.y = e->player_pos[1]; cap.z = e->player_pos[2];
            cap.radius = 0.38f; cap.height = e->player_crouching ? 1.15f : 1.72f;
            cap.grounded = 0u;
            fnv_rs_collide_capsule_mesh(&cap, local_tris, local_cnt, 4u);
            e->player_pos[0] = cap.x; e->player_pos[1] = cap.y; e->player_pos[2] = cap.z;
            if (cap.grounded) {
                e->player_grounded = 1;
                if (e->player_vel[1] < 0.0f) e->player_vel[1] = 0.0f;
            }
        }
    }

    /* Exterior LAND terrain floor clamping — ALWAYS enforced (prevents sinking beneath lakebed while swimming! #14) */
    if (!(e->cell_hdr.flags & FNV2_CELL_INTERIOR)) {
        float gh = sample_ground_height(e, e->player_pos[0], e->player_pos[2]);
        if (e->player_pos[1] <= gh) {
            e->player_pos[1] = gh;
            if (e->player_vel[1] < 0.0f) e->player_vel[1] = 0.0f;
            if (!e->player_swimming) e->player_grounded = 1;
        }
    }
}
