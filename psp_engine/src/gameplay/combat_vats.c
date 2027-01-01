#include "engine_v2.h"

#include <math.h>
#include <stdio.h>

static uint32_t next_rng(EngineV2 *e) {
    uint32_t x = e->rng_state ? e->rng_state : 0x20771023u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    e->rng_state = x;
    return x;
}

static int find_nearest_hostile(const EngineV2 *e, float max_dist, int require_aim_cone) {
    int best = -1;
    float best_d2 = max_dist * max_dist;
    float fx = sinf(e->player_yaw), fz = cosf(e->player_yaw);
    for (uint32_t i = 0; i < e->actor_count; i++) {
        const WorldActor *a = &e->actors[i];
        if (!a->active || a->dead || !a->hostile) continue;
        float dx = a->pos[0] - e->player_pos[0];
        float dz = a->pos[2] - e->player_pos[2];
        float d2 = dx * dx + dz * dz;
        if (d2 >= best_d2 || d2 < 0.0001f) continue;
        if (require_aim_cone) {
            float inv_d = 1.0f / sqrtf(d2);
            float dot = (dx * inv_d) * fx + (dz * inv_d) * fz;
            /* Must be inside forward ~44-degree aiming cone (never hits enemies behind player!) */
            if (dot < 0.72f) continue;
        }
        best_d2 = d2;
        best = (int)i;
    }
    return best;
}

static void apply_shot_to_actor(EngineV2 *e, int actor_idx, uint8_t limb, int is_crit) {
    if (!e || actor_idx < 0 || (uint32_t)actor_idx >= e->actor_count) return;
    WorldActor *a = &e->actors[actor_idx];
    if (!a->active || a->dead) return;

    FnvRsHitIn in;
    in.base_damage = e->weapon.damage > 1.0f ? e->weapon.damage : 16.0f;
    in.condition_01 = e->weapon.condition_pct * 0.01f;
    in.target_dt = a->dt;
    in.target_dr = 0.0f;
    in.ammo_subtype = e->weapon.ammo_subtype;
    in.is_crit = (uint8_t)(is_crit ? 1 : 0);
    in.has_better_crits = (uint8_t)fnv2_has_perk(&e->stats, FNV2_PERK_BETTER_CRITICALS);
    in.limb = limb;

    FnvRsHitOut out = { 0.0f, 0.0f, 0u };
    fnv_rs_combat_damage(&in, &out);
    float dmg = (limb == FNV2_LIMB_HEAD) ? out.limb_damage : out.final_damage;
    if (fnv2_has_perk(&e->stats, FNV2_PERK_BLOODY_MESS)) dmg *= 1.05f;
    a->hp -= dmg;
    if (a->hp <= 0.0f) {
        a->hp = 0.0f;
        a->dead = 1u;
        e->stats.xp += 35u;
        world_mem_set_flag(&e->world_mem, a->form_id, 0x01u);
        if (fnv2_has_perk(&e->stats, FNV2_PERK_GRIM_REAPER)) {
            e->stats.ap += 20.0f;
            if (e->stats.ap > e->stats.max_ap) e->stats.ap = e->stats.max_ap;
        }
        engine_toast(e, "TARGET ELIMINATED (+35 XP)");
    }
}

void gameplay_fire_weapon(EngineV2 *e) {
    if (!e || e->weapon.fire_cooldown > 0.0f || e->weapon.reload_timer > 0.0f) return;
    if (e->weapon.mag_cur == 0u) {
        engine_toast(e, "OUT OF AMMO - PRESS [SQUARE] TO RELOAD");
        return;
    }
    e->weapon.mag_cur--;
    e->weapon.fire_cooldown = 0.24f;
    if (e->weapon.condition_pct > 5.0f) e->weapon.condition_pct -= 0.15f;
    audio_play_sfx(1);

    /* Forward aim-cone target check (never shoots enemies standing behind player! #8) */
    int target = find_nearest_hostile(e, 36.0f, 1);
    if (target >= 0) {
        apply_shot_to_actor(e, target, FNV2_LIMB_TORSO, 0);
    }
}

void gameplay_vats_toggle(EngineV2 *e) {
    if (!e) return;
    if (e->mode == MODE_VATS) {
        /* Refund queued AP if user cancels V.A.T.S. */
        e->stats.ap += (float)e->vats.queued_count * 18.0f;
        if (e->stats.ap > e->stats.max_ap) e->stats.ap = e->stats.max_ap;
        e->vats.queued_count = 0;
        e->vats.active = 0;
        e->mode = MODE_PLAY;
        return;
    }
    int target = find_nearest_hostile(e, 45.0f, 0);
    if (target < 0) {
        engine_toast(e, "V.A.T.S.: NO HOSTILES IN RANGE");
        return;
    }
    const WorldActor *a = &e->actors[target];
    float dx = a->pos[0] - e->player_pos[0], dz = a->pos[2] - e->player_pos[2];
    float dist = sqrtf(dx * dx + dz * dz);

    e->vats.active = 1;
    e->vats.target_actor = target;
    e->vats.selected_limb = FNV2_LIMB_TORSO;
    e->vats.queued_count = 0;
    int snp = fnv2_has_perk(&e->stats, FNV2_PERK_SNIPER);
    for (uint8_t l = 0; l < FNV2_LIMB_COUNT; l++) {
        FnvRsVatsIn vi = { (int32_t)e->stats.skills[FNV2_SKILL_GUNS], dist, l, (uint8_t)snp, {0, 0} };
        e->vats.hit_chance[l] = fnv_rs_vats_hit(&vi);
    }
    e->mode = MODE_VATS;
    audio_play_sfx(2);
}

void gameplay_vats_queue_limb(EngineV2 *e, uint8_t limb) {
    if (!e || !e->vats.active || limb >= FNV2_LIMB_COUNT) return;
    if (e->vats.queued_count >= 6 || e->stats.ap < 18.0f) return;
    e->vats.queued_limbs[e->vats.queued_count++] = limb;
    e->stats.ap -= 18.0f;
}

void gameplay_vats_execute(EngineV2 *e) {
    if (!e || !e->vats.active) return;
    if (e->vats.queued_count == 0) gameplay_vats_queue_limb(e, e->vats.selected_limb);

    int fired = 0;
    int hits = 0;
    for (int i = 0; i < e->vats.queued_count; i++) {
        if (e->weapon.mag_cur == 0u) break;
        e->weapon.mag_cur--;
        fired++;
        uint8_t limb = e->vats.queued_limbs[i];
        int chance = (limb < FNV2_LIMB_COUNT) ? e->vats.hit_chance[limb] : 50;
        int roll = (int)(next_rng(e) % 100u);
        if (roll < chance) {
            hits++;
            apply_shot_to_actor(e, e->vats.target_actor, limb, (limb == FNV2_LIMB_HEAD) ? 1 : 0);
        }
    }
    /* Refund AP for any queued shots that could not fire due to empty magazine! (#8) */
    int unfired = e->vats.queued_count - fired;
    if (unfired > 0) {
        e->stats.ap += (float)unfired * 18.0f;
        if (e->stats.ap > e->stats.max_ap) e->stats.ap = e->stats.max_ap;
    }
    if (fired > 0 && hits == 0) engine_toast(e, "V.A.T.S.: MISSED");
    e->vats.queued_count = 0;
    e->vats.active = 0;
    e->mode = MODE_PLAY;
}
