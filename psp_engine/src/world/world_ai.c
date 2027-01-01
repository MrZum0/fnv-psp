#include "engine_v2.h"

#include <math.h>

void world_advance_time(EngineV2 *e, float hours) {
    if (!e || hours <= 0.0f) return;
    e->time_of_day += hours;
    while (e->time_of_day >= 24.0f) {
        e->time_of_day -= 24.0f;
        e->day_count++;
        /* Dynamic Mojave weather rotation each day */
        e->weather_kind = (uint8_t)((e->day_count % 5u == 0u) ? WEATHER_DUST : WEATHER_CLEAR);
    }
    /* Hardcore survival meters drift gradually with elapsed hours */
    if (e->stats.hardcore_mode) {
        e->stats.h2o += hours * 14.0f;
        e->stats.fod += hours * 9.0f;
        e->stats.slp += hours * 7.5f;
        if (e->stats.h2o > 1000.0f) e->stats.h2o = 1000.0f;
        if (e->stats.fod > 1000.0f) e->stats.fod = 1000.0f;
        if (e->stats.slp > 1000.0f) e->stats.slp = 1000.0f;
    }
}

/* 24-Hour Radiant AI NPC Schedules + Hostile Combat Pursuit */
void world_ai_step(EngineV2 *e, float dt) {
    if (!e) return;
    int is_night = (e->time_of_day >= 22.0f || e->time_of_day < 6.0f) ? 1 : 0;
    int is_work  = (e->time_of_day >= 8.0f  && e->time_of_day < 18.0f) ? 1 : 0;

    for (uint32_t i = 0; i < e->actor_count; i++) {
        WorldActor *a = &e->actors[i];
        if (!a->active || a->dead) continue;
        a->anim_time += dt;
        if (a->attack_cd > 0.0f) a->attack_cd -= dt;

        if (a->hostile) {
            float dx = e->player_pos[0] - a->pos[0];
            float dz = e->player_pos[2] - a->pos[2];
            float d = sqrtf(dx * dx + dz * dz);
            if (d > 2.2f && d < 28.0f) {
                a->pos[0] += (dx / d) * 2.8f * dt;
                a->pos[2] += (dz / d) * 2.8f * dt;
                a->yaw = atan2f(dx, dz);
            } else if (d <= 2.4f && a->attack_cd <= 0.0f) {
                /* Compute player's real DT including Sub-Dermal Implant (+4 DT) & Toughness (+3 DT)! (#8) */
                float p_dt = 4.0f;
                if (e->stats.implant_mask & (1u << FNV2_IMPLANT_SUBDERM)) p_dt += 4.0f;
                if (fnv2_has_perk(&e->stats, FNV2_PERK_TOUGHNESS))        p_dt += 3.0f;
                float dmg = fnv2_calc_damage(12.0f, 1.0f, p_dt, 0.0f, FNV2_AMMO_STD, 0, 0);
                e->stats.hp -= dmg;
                if (e->stats.hp < 0.0f) e->stats.hp = 0.0f;
                a->attack_cd = 1.4f;
            }
            continue;
        }

        /* Friendly/Neutral 24-hour Radiant AI routine */
        if (is_night) {
            a->schedule_state = 2u; /* Evening rest at home anchor */
            a->pos[0] += (a->home_pos[0] - a->pos[0]) * (dt * 2.0f < 1.0f ? dt * 2.0f : 1.0f);
            a->pos[2] += (a->home_pos[2] - a->pos[2]) * (dt * 2.0f < 1.0f ? dt * 2.0f : 1.0f);
        } else {
            a->schedule_state = is_work ? 1u : 0u;
            float patrol_x = a->home_pos[0] + sinf(a->anim_time * 0.45f + (float)i) * 1.4f;
            float patrol_z = a->home_pos[2] + cosf(a->anim_time * 0.35f + (float)i) * 1.4f;
            float dx = patrol_x - a->pos[0], dz = patrol_z - a->pos[2];
            a->pos[0] += dx * dt;
            a->pos[2] += dz * dt;
            if (dx * dx + dz * dz > 0.001f) a->yaw = atan2f(dx, dz);
        }
    }
}
