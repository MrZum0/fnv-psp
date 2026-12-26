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
    Aabb3 b;
    b.min.x = p->pos.x - hx;
    b.max.x = p->pos.x + hx;
    b.min.y = p->pos.y;
    b.max.y = p->pos.y + p->scale.y;
    b.min.z = p->pos.z - hz;
    b.max.z = p->pos.z + hz;
    return b;
}

void physics_resolve_actor_props(Vec3 *pos, float radius, const WorldProp *props, int prop_count) {
    for (int i = 0; i < prop_count; i++) {
        /* Ignore non-solid decorative props (rugs, hanging lamps, wall windows) */
        if (props[i].kind == 8) continue;
        Aabb3 b = physics_prop_aabb(&props[i]);
        /* Ignore props far above actor */
        if (pos->y >= b.max.y || pos->y + 1.75f <= b.min.y) continue;

        /* Closest point on prop XZ rectangle to actor center */
        float cx = pos->x;
        float cz = pos->z;
        if (cx < b.min.x) cx = b.min.x;
        if (cx > b.max.x) cx = b.max.x;
        if (cz < b.min.z) cz = b.min.z;
        if (cz > b.max.z) cz = b.max.z;

        float dx = pos->x - cx;
        float dz = pos->z - cz;
        float d2 = dx * dx + dz * dz;
        if (d2 < radius * radius) {
            if (d2 > 1e-6f) {
                float d = sqrtf(d2);
                float push = radius - d;
                pos->x += (dx / d) * push;
                pos->z += (dz / d) * push;
            } else {
                /* Center inside box: eject along shallowest axis */
                float dl = pos->x - b.min.x;
                float dr = b.max.x - pos->x;
                float db = pos->z - b.min.z;
                float df = b.max.z - pos->z;
                float m = dl;
                int side = 0;
                if (dr < m) { m = dr; side = 1; }
                if (db < m) { m = db; side = 2; }
                if (df < m) { side = 3; }
                if (side == 0) pos->x = b.min.x - radius;
                else if (side == 1) pos->x = b.max.x + radius;
                else if (side == 2) pos->z = b.min.z - radius;
                else pos->z = b.max.z + radius;
            }
        }
    }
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
        /* Only solid tall structures/boulders block line of sight (not cacti/crates/decor) */
        if (props[i].kind == 3 || props[i].kind == 5 || props[i].kind == 8) continue;
        Aabb3 box = physics_prop_aabb(&props[i]);
        float ht = 0.0f;
        if (physics_ray_hits_aabb(a, dir, dist, &box, &ht) && ht > 0.05f && ht < dist - 0.15f) {
            return 0;
        }
    }
    return 1;
}
