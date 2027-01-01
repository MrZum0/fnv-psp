#include "engine_v2.h"

#include <math.h>

/* Möller–Trumbore ray-segment vs triangle intersection for camera wall spring-arm pull-in (#14) */
static int ray_hit_tri(const float orig[3], const float dir[3], float max_t,
                       const Fnv2ColTri *tr, float *out_t) {
    float e1[3] = { tr->v1[0] - tr->v0[0], tr->v1[1] - tr->v0[1], tr->v1[2] - tr->v0[2] };
    float e2[3] = { tr->v2[0] - tr->v0[0], tr->v2[1] - tr->v0[1], tr->v2[2] - tr->v0[2] };
    float h[3]  = { dir[1] * e2[2] - dir[2] * e2[1],
                    dir[2] * e2[0] - dir[0] * e2[2],
                    dir[0] * e2[1] - dir[1] * e2[0] };
    float a = e1[0] * h[0] + e1[1] * h[1] + e1[2] * h[2];
    if (a > -1e-5f && a < 1e-5f) return 0;
    float f = 1.0f / a;
    float s[3] = { orig[0] - tr->v0[0], orig[1] - tr->v0[1], orig[2] - tr->v0[2] };
    float u = f * (s[0] * h[0] + s[1] * h[1] + s[2] * h[2]);
    if (u < 0.0f || u > 1.0f) return 0;
    float q[3] = { s[1] * e1[2] - s[2] * e1[1],
                   s[2] * e1[0] - s[0] * e1[2],
                   s[0] * e1[1] - s[1] * e1[0] };
    float v = f * (dir[0] * q[0] + dir[1] * q[1] + dir[2] * q[2]);
    if (v < 0.0f || u + v > 1.0f) return 0;
    float t = f * (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]);
    if (t > 0.05f && t < max_t) { *out_t = t; return 1; }
    return 0;
}

/*
 * Strictly Third-Person Only Over-the-Right-Shoulder Camera (v2):
 *   - Never enters first-person view or iron-sight ADS zoom.
 *   - Spring-arm wall ray pull-in prevents interior wall clipping!
 */
void world_camera_update(EngineV2 *e, float dt) {
    if (!e) return;

    if (e->mode == MODE_DIALOGUE && e->dialogue.open && e->nearby_actor_idx >= 0 &&
        (uint32_t)e->nearby_actor_idx < e->actor_count) {
        const WorldActor *npc = &e->actors[e->nearby_actor_idx];
        float fx = sinf(npc->yaw), fz = cosf(npc->yaw);
        e->cam_pos[0] = npc->pos[0] + fx * 1.15f;
        e->cam_pos[1] = npc->pos[1] + 1.56f;
        e->cam_pos[2] = npc->pos[2] + fz * 1.15f;
        e->cam_look[0] = npc->pos[0];
        e->cam_look[1] = npc->pos[1] + 1.54f;
        e->cam_look[2] = npc->pos[2];
        return;
    }

    if (e->mode == MODE_VATS && e->vats.active && e->vats.target_actor >= 0 &&
        (uint32_t)e->vats.target_actor < e->actor_count) {
        const WorldActor *t = &e->actors[e->vats.target_actor];
        float ang = e->player_yaw + 0.55f + (float)e->frame_count * 0.01f;
        e->cam_pos[0] = t->pos[0] - sinf(ang) * 2.4f;
        e->cam_pos[1] = t->pos[1] + 1.55f;
        e->cam_pos[2] = t->pos[2] - cosf(ang) * 2.4f;
        e->cam_look[0] = t->pos[0];
        e->cam_look[1] = t->pos[1] + 1.25f;
        e->cam_look[2] = t->pos[2];
        return;
    }

    e->player_yaw   += e->actions.cam_yaw   * 2.15f * dt;
    e->player_pitch += e->actions.cam_pitch * 1.35f * dt;
    if (e->player_pitch < -0.55f) e->player_pitch = -0.55f;
    if (e->player_pitch >  0.55f) e->player_pitch =  0.55f;

    float target_dist = e->actions.fire ? 2.45f : ((e->cell_hdr.flags & FNV2_CELL_INTERIOR) ? 2.75f : 3.45f);
    e->cam_dist += (target_dist - e->cam_dist) * (dt * 8.0f < 1.0f ? dt * 8.0f : 1.0f);
    if (e->cam_dist < 1.5f) e->cam_dist = 1.5f;

    float sy = sinf(e->player_yaw), cy = cosf(e->player_yaw);
    float rx = cy, rz = -sy;
    float shoulder_r = 0.42f;
    float cam_h = (e->player_crouching ? 1.25f : 1.62f) - sinf(e->player_pitch) * e->cam_dist * 0.6f;
    if (cam_h < 0.6f) cam_h = 0.6f;

    float pivot[3] = { e->player_pos[0], e->player_pos[1] + 1.45f, e->player_pos[2] };
    float desired[3] = {
        e->player_pos[0] - sy * e->cam_dist + rx * shoulder_r,
        e->player_pos[1] + cam_h,
        e->player_pos[2] - cy * e->cam_dist + rz * shoulder_r
    };

    /* Spring-arm wall pull-in against room collision triangles (#14) */
    if (e->col_tri_count > 0u) {
        float dir[3] = { desired[0] - pivot[0], desired[1] - pivot[1], desired[2] - pivot[2] };
        float rlen = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        float best_t = 1.0f;
        for (uint32_t i = 0; i < e->col_tri_count; i++) {
            float hit_t = 1.0f;
            if (ray_hit_tri(pivot, dir, best_t, &e->col_tris[i], &hit_t)) {
                best_t = hit_t;
            }
        }
        if (best_t < 1.0f && rlen > 0.05f) {
            float margin_t = 0.16f / rlen;
            float pull = best_t - margin_t;
            if (pull < 0.02f) pull = 0.02f;
            if (pull > best_t) pull = best_t * 0.8f;
            desired[0] = pivot[0] + dir[0] * pull;
            desired[1] = pivot[1] + dir[1] * pull;
            desired[2] = pivot[2] + dir[2] * pull;
        }
    }

    e->cam_pos[0] = desired[0]; e->cam_pos[1] = desired[1]; e->cam_pos[2] = desired[2];
    e->cam_look[0] = e->player_pos[0] + sy * 6.0f + rx * 0.25f;
    e->cam_look[1] = e->player_pos[1] + 1.42f + sinf(e->player_pitch) * 3.5f;
    e->cam_look[2] = e->player_pos[2] + cy * 6.0f + rz * 0.25f;
}
