#include "engine_types.h"
#include <math.h>

/*
 * Lightweight Havok replacement for PSP-2000/3000 (333 MHz MIPS Allegrex).
 * Handles capsule-vs-AABB horizontal sliding, vertical jump gravity, and
 * slab-method ray-vs-AABB line-of-sight blocking for gunfire & V.A.T.S.
 */

Aabb3 physics_prop_aabb(const WorldProp *p) {
    float hx = p->scale.x * 0.5f;
    float hz = p->scale.z * 0.5f;
    float cy = cosf(p->yaw), sy = sinf(p->yaw);
    float cx = p->pos.x + p->col_offset.x * cy + p->col_offset.z * sy;
    float cz = p->pos.z - p->col_offset.x * sy + p->col_offset.z * cy;
    float rhx = fabsf(hx * cy) + fabsf(hz * sy);
    float rhz = fabsf(hx * sy) + fabsf(hz * cy);
    Aabb3 b;
    b.min.x = cx - rhx;
    b.max.x = cx + rhx;
    b.min.y = p->pos.y + p->col_offset.y;
    b.max.y = b.min.y + p->scale.y;
    b.min.z = cz - rhz;
    b.max.z = cz + rhz;
    return b;
}

void physics_resolve_actor_props_obb(Vec3 *pos, float radius, const WorldProp *props, int prop_count) {
    for (int i = 0; i < prop_count; i++) {
        const WorldProp *p = &props[i];
        /* Ignore non-solid decorative props (rugs, lamps) & walkable concave interior room shells! */
        if (p->kind == 8 || p->is_interior_shell) continue;
        float min_y = p->pos.y + p->col_offset.y;
        float max_y = min_y + p->scale.y;
        if (pos->y >= max_y || pos->y + 1.75f <= min_y) continue;

        float hx = p->scale.x * 0.5f;
        float hz = p->scale.z * 0.5f;
        if (hx < 0.05f || hz < 0.05f) continue;

        float dx = pos->x - p->pos.x;
        float dz = pos->z - p->pos.z;
        /* Fast bounding-circle rejection before trig (accounts for un-centered col_offset!) */
        float reach_x = fabsf(p->col_offset.x) + hx;
        float reach_z = fabsf(p->col_offset.z) + hz;
        float rad_sum = sqrtf(reach_x * reach_x + reach_z * reach_z) + radius;
        if (dx * dx + dz * dz >= rad_sum * rad_sum) continue;

        /* Project actor center into prop's local XZ frame (-yaw rotation), shifted by local col_offset */
        float cy = cosf(p->yaw);
        float sy = sinf(p->yaw);
        float lx = ( dx * cy - dz * sy) - p->col_offset.x;
        float lz = ( dx * sy + dz * cy) - p->col_offset.z;

        float cx = lx;
        float cz = lz;
        if (cx < -hx) cx = -hx;
        if (cx >  hx) cx =  hx;
        if (cz < -hz) cz = -hz;
        if (cz >  hz) cz =  hz;

        float ex = lx - cx;
        float ez = lz - cz;
        float d2 = ex * ex + ez * ez;
        if (d2 < radius * radius) {
            float plx = 0.0f, plz = 0.0f;
            if (d2 > 1e-6f) {
                float d = sqrtf(d2);
                float push = radius - d;
                plx = (ex / d) * push;
                plz = (ez / d) * push;
            } else {
                float dl = lx + hx;
                float dr = hx - lx;
                float db = lz + hz;
                float df = hz - lz;
                float m = dl;
                int side = 0;
                if (dr < m) { m = dr; side = 1; }
                if (db < m) { m = db; side = 2; }
                if (df < m) { side = 3; }
                if (side == 0)      plx = (-hx - radius) - lx;
                else if (side == 1) plx = ( hx + radius) - lx;
                else if (side == 2) plz = (-hz - radius) - lz;
                else                plz = ( hz + radius) - lz;
            }
            /* Transform local push vector back to world XZ (+yaw rotation) */
            pos->x +=  plx * cy + plz * sy;
            pos->z += -plx * sy + plz * cy;
        }
    }
}

void physics_resolve_actor_props(Vec3 *pos, float radius, const WorldProp *props, int prop_count) {
    physics_resolve_actor_props_obb(pos, radius, props, prop_count);
}

void physics_step_vertical_on_terrain(float *y, float *vy, int *grounded, int jump_req, float ground_y, float dt) {
    const float gravity = 19.6f;
    const float jump_v  = 7.2f;
    if (jump_req && *grounded) {
        *vy = jump_v;
        *grounded = 0;
    }
    if (!*grounded || *vy > 0.0f) {
        *vy -= gravity * dt;
        *y += *vy * dt;
        if (*y <= ground_y) {
            *y = ground_y;
            *vy = 0.0f;
            *grounded = 1;
        }
    } else {
        /* Smoothly follow gentle slopes & dunes when grounded */
        *y = ground_y;
    }
}

void physics_step_vertical(float *y, float *vy, int *grounded, int jump_req, float dt) {
    physics_step_vertical_on_terrain(y, vy, grounded, jump_req, 0.0f, dt);
}

int physics_ray_hits_aabb(Vec3 origin, Vec3 dir, float max_t, const Aabb3 *box, float *out_t) {
    float tmin = 0.0f;
    float tmax = max_t;

    const float o[3] = { origin.x, origin.y, origin.z };
    const float d[3] = { dir.x, dir.y, dir.z };
    const float mn[3] = { box->min.x, box->min.y, box->min.z };
    const float mx[3] = { box->max.x, box->max.y, box->max.z };

    for (int a = 0; a < 3; a++) {
        if (fabsf(d[a]) < 1e-6f) {
            if (o[a] < mn[a] || o[a] > mx[a]) return 0;
        } else {
            float inv = 1.0f / d[a];
            float t1 = (mn[a] - o[a]) * inv;
            float t2 = (mx[a] - o[a]) * inv;
            if (t1 > t2) { float tmp = t1; t1 = t2; t2 = tmp; }
            if (t1 > tmin) tmin = t1;
            if (t2 < tmax) tmax = t2;
            if (tmin > tmax) return 0;
        }
    }
    if (out_t) *out_t = tmin;
    return 1;
}

int physics_has_los(Vec3 a, Vec3 b, const WorldProp *props, int prop_count) {
    Vec3 diff = { b.x - a.x, b.y - a.y, b.z - a.z };
    float dist = sqrtf(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
    if (dist < 0.1f) return 1;
    Vec3 dir = { diff.x / dist, diff.y / dist, diff.z / dist };
    for (int i = 0; i < prop_count; i++) {
        /* Only solid tall structures/boulders block line of sight (not cacti/crates/decor/enclosing room shells) */
        if (props[i].kind == 3 || props[i].kind == 5 || props[i].kind == 8 || props[i].is_interior_shell) continue;
        Aabb3 box = physics_prop_aabb(&props[i]);
        float ht = 0.0f;
        if (physics_ray_hits_aabb(a, dir, dist, &box, &ht) && ht > 0.05f && ht < dist - 0.15f) {
            return 0;
        }
    }
    return 1;
}
