#include "engine_types.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

static uint32_t g_rng_state = 0x9E3779B9u;
static uint32_t vats_rand_u32(void) {
    uint32_t x = g_rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_rng_state = x;
    return x;
}

static int find_next_alive_hostile(const EngineState *s, int start_idx, int dir) {
    if (s->enemy_count <= 0) return -1;
    int idx = start_idx;
    for (int step = 0; step < s->enemy_count; step++) {
        idx = (idx + dir + s->enemy_count) % s->enemy_count;
        const ActorEntity *e = &s->enemies[idx];
        if (e->active && !e->dying && e->is_hostile && e->stats.hp > 0) return idx;
    }
    return -1;
}

static int ap_remaining_after_queue(const EngineState *s) {
    int used = 0;
    for (int i = 0; i < s->vats.queue_count; i++) used += s->vats.queue[i].ap_cost;
    int rem = s->player_stats.ap - used;
    return (rem < 0) ? 0 : rem;
}

static void spawn_tracer(EngineState *s, Vec3 from, Vec3 to, int is_crit) {
    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!s->tracers[i].active) {
            s->tracers[i].active = 1;
            s->tracers[i].a = from;
            s->tracers[i].b = to;
            s->tracers[i].ttl = 0.14f;
            s->tracers[i].is_crit = is_crit;
            s->tracers[i].from_enemy = 0;
            return;
        }
    }
}

void engine_vats_toggle(EngineState *s) {
    if (s->vats.executing) return;
    if (s->vats.active) {
        s->vats.active = 0;
        s->vats.queue_count = 0;
        audio_play_sfx(SFX_VATS_OUT);
        return;
    }
    int best = find_next_alive_hostile(s, -1, 1);
    if (best < 0) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "NO V.A.T.S. TARGETS");
        s->vats.banner_timer = 1.2f;
        return;
    }
    Vec3 eye = { s->player_pos.x, s->player_pos.y + 1.45f, s->player_pos.z };
    float best_d = 1e9f;
    for (int i = 0; i < s->enemy_count; i++) {
        const ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying || !e->is_hostile || e->stats.hp <= 0) continue;
        float d = engine_dist3(s->player_pos, e->pos);
        Vec3 chest = { e->pos.x, e->pos.y + 1.15f, e->pos.z };
        float score = physics_has_los(eye, chest, s->props, s->prop_count) ? d : (d + 100.0f);
        if (score < best_d) { best_d = score; best = i; }
    }
    s->vats.active = 1;
    s->vats.target_idx = best;
    s->vats.selected_part = FNV_PART_TORSO;
    s->vats.queue_count = 0;
    s->vats.exec_cursor = 0;
    s->vats.exec_timer = 0.0f;
    audio_play_sfx(SFX_VATS_IN);
}

void engine_vats_cycle_target(EngineState *s, int dir) {
    if (!s->vats.active || s->vats.executing) return;
    int next = find_next_alive_hostile(s, s->vats.target_idx, dir >= 0 ? 1 : -1);
    if (next >= 0) { s->vats.target_idx = next; audio_play_sfx(SFX_UI_TICK); }
}

void engine_vats_cycle_part(EngineState *s, int dir) {
    if (!s->vats.active || s->vats.executing) return;
    int p = (int)s->vats.selected_part + (dir >= 0 ? 1 : -1);
    if (p < 0) p = FNV_PART_COUNT - 1;
    if (p >= FNV_PART_COUNT) p = 0;
    s->vats.selected_part = (FnvBodyPart)p;
    audio_play_sfx(SFX_UI_TICK);
}

void engine_vats_queue_or_execute(EngineState *s) {
    if (!s->vats.active || s->vats.executing) return;
    if (s->vats.target_idx < 0 || s->vats.target_idx >= s->enemy_count) return;
    ActorEntity *t = &s->enemies[s->vats.target_idx];
    if (!t->active || t->dying || t->stats.hp <= 0) return;

    Vec3 eye = { s->player_pos.x, s->player_pos.y + 1.35f, s->player_pos.z };
    Vec3 aim = { t->pos.x, t->pos.y + (s->vats.selected_part == FNV_PART_HEAD ? 1.60f : 1.10f), t->pos.z };
    int has_los = physics_has_los(eye, aim, s->props, s->prop_count);

    int cost = fnv_calc_vats_ap_cost(&s->weapon, &s->player_stats);
    int rem = ap_remaining_after_queue(s);

    if (s->vats.queue_count < MAX_VATS_QUEUE && rem >= cost) {
        float dist = engine_dist3(s->player_pos, t->pos);
        int hit = has_los ? fnv_calc_vats_hit_chance(&s->player_stats, &s->weapon, dist, s->vats.selected_part) : 0;
        if (has_los && companion_has_perk(s, COMP_BOONE)) {
            hit += 10;
            if (hit > 95) hit = 95;
        }
        VatsQueuedShot *q = &s->vats.queue[s->vats.queue_count++];
        q->enemy_idx = s->vats.target_idx;
        q->part = s->vats.selected_part;
        q->hit_chance = hit;
        q->ap_cost = cost;
        audio_play_sfx(SFX_UI_TICK);
        if (ap_remaining_after_queue(s) < cost || s->vats.queue_count == MAX_VATS_QUEUE) {
            s->vats.active = 0;
            s->vats.executing = 1;
            s->vats.exec_cursor = 0;
            s->vats.exec_timer = 0.05f;
        }
    } else if (s->vats.queue_count > 0) {
        s->vats.active = 0;
        s->vats.executing = 1;
        s->vats.exec_cursor = 0;
        s->vats.exec_timer = 0.05f;
    } else {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "INSUFFICIENT AP");
        s->vats.banner_timer = 1.0f;
    }
}

void engine_vats_update(EngineState *s, float dt) {
    if (s->vats.banner_timer > 0.0f) s->vats.banner_timer -= dt;
    if (!s->vats.executing) return;

    s->vats.exec_timer -= dt;
    if (s->vats.exec_timer > 0.0f) return;

    if (s->vats.exec_cursor >= s->vats.queue_count) {
        s->vats.executing = 0;
        s->vats.queue_count = 0;
        return;
    }

    VatsQueuedShot q = s->vats.queue[s->vats.exec_cursor++];
    s->vats.exec_timer = 0.24f;
    if (s->player_stats.ap >= q.ap_cost) s->player_stats.ap -= q.ap_cost;
    else s->player_stats.ap = 0;

    if (s->weapon.weapon_class == FNV_WCLASS_EXPLOSIVE) {
        if (fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name) > 0) {
            fnv_inv_take_ammo(&s->inventory, s->weapon.ammo_name, 1);
            s->player_ammo = fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name);
        }
    } else if (s->weapon.weapon_class != FNV_WCLASS_MELEE && s->weapon.weapon_class != FNV_WCLASS_UNARMED) {
        if (s->player_ammo > 0) s->player_ammo--;
        if (s->weapon.condition > 2.0f) {
            float wear = fnv_has_trait(&s->player_stats, FNV_TRAIT_BUILT_TO_DESTROY) ? 0.52f : 0.45f;
            if (companion_has_perk(s, COMP_RAUL)) wear *= 0.50f;
            s->weapon.condition -= wear;
            s->weapons[s->active_weapon_idx].condition = s->weapon.condition;
        }
    }

    if (q.enemy_idx >= 0 && q.enemy_idx < s->enemy_count) {
        ActorEntity *e = &s->enemies[q.enemy_idx];
        if (e->active && !e->dying && e->stats.hp > 0) {
            Vec3 muzzle = { s->player_pos.x, s->player_pos.y + 1.25f, s->player_pos.z };
            Vec3 aim = { e->pos.x, e->pos.y + (q.part == FNV_PART_HEAD ? 1.65f : 1.05f), e->pos.z };
            if (!physics_has_los(muzzle, aim, s->props, s->prop_count)) {
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "BLOCKED BY COVER");
                s->vats.banner_timer = 0.9f;
                return;
            }
            /* Authentic FNV Melee / Unarmed V.A.T.S. Special Move! */
            if (s->weapon.weapon_class == FNV_WCLASS_MELEE || s->weapon.weapon_class == FNV_WCLASS_UNARMED) {
                int raw = (int)((float)fnv_calc_weapon_eff_damage(&s->weapon, &s->player_stats) *
                                1.65f * chem_damage_multiplier(s));
                if (world_actor_is_robot(e) && fnv_has_perk(&s->player_stats, FNV_PERK_ROBOTICS_EXPERT)) {
                    raw = (raw * 125 + 50) / 100;
                }
                if (e->stats.limb_cnd[FNV_PART_HEAD] == 0) raw = (int)((float)raw * 1.35f + 0.5f);
                int dmg = fnv_calc_damage_after_dt_dr(raw, &e->stats, q.part, 1);
                e->stats.hp -= dmg;
                e->hit_flash_timer = 0.25f;
                e->stagger_timer = fnv_has_perk(&s->player_stats, FNV_PERK_SUPER_SLAM) ? 1.65f : 0.70f;
                s->hit_marker_timer = 0.24f;
                s->player_recoil = 1.0f;
                int ld = dmg + (dmg / 2);
                int crip = fnv_apply_limb_damage(&e->stats, q.part, ld);
                audio_play_sfx(SFX_HIT);
                if (e->stats.hp <= 0) {
                    e->stats.hp = 0; e->dying = 1; e->death_timer = 0.0f;
                    s->score_kills++;
                    if (fnv_has_perk(&s->player_stats, FNV_PERK_GRIM_REAPERS_SPRINT)) {
                        s->player_stats.ap += 20;
                        if (s->player_stats.ap > s->player_stats.ap_max) s->player_stats.ap = s->player_stats.ap_max;
                    }
                    world_mem_mark_dead(s, e->persist_key, e->name);
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                             "%s -> %s KO (+75XP)", vats_melee_special_name(&s->weapon, (int)q.part), e->name);
                    s->vats.banner_timer = 1.4f;
                    quest_on_named_kill(s, e->name);
                } else if (crip) {
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                             "ENEMY %s CRIPPLED!", fnv_body_part_name(q.part));
                    s->vats.banner_timer = 1.4f;
                } else {
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                             "%s -%d HP!", vats_melee_special_name(&s->weapon, (int)q.part), dmg);
                    s->vats.banner_timer = 1.1f;
                }
                return;
            }
            audio_play_sfx(SFX_GUNSHOT);
            s->muzzle_flash_timer = 0.08f;
            int roll = (int)(vats_rand_u32() % 100u);
            int hit_eff = q.hit_chance + chem_per_bonus(s) * 4;
            if (hit_eff < 5) hit_eff = 5;
            if (hit_eff > 95) hit_eff = 95;
            if (roll < hit_eff) {
                uint8_t sk = s->player_stats.guns_skill;
                int is_energy = (s->weapon.weapon_class == FNV_WCLASS_ENERGY ||
                                 fnv_str_contains_ci(s->weapon.name, "LASER") ||
                                 fnv_str_contains_ci(s->weapon.name, "PLASMA")) ? 1 : 0;
                if (is_energy) sk = s->player_stats.energy_skill;
                else if (s->weapon.weapon_class == FNV_WCLASS_EXPLOSIVE) sk = s->player_stats.explosives_skill;
                RsCombatInput ci;
                memset(&ci, 0, sizeof(ci));
                ci.weapon_base_dmg = (float)s->weapon.base_damage *
                                     ((s->weapon.mod_mask & FNV_WMOD_BARREL) ? 1.20f : 1.0f) *
                                     chem_damage_multiplier(s);
                ci.weapon_cnd = s->weapon.condition;
                ci.attacker_skill = sk;
                int crit_luck = fnv_calc_crit_chance(&s->player_stats, &s->weapon) +
                                (companion_has_perk(s, COMP_BOONE) ? 5 : 0) +
                                (companion_has_perk(s, COMP_LILY) ? 4 : 0);
                ci.attacker_luck = (uint8_t)(crit_luck > 95 ? 95 : crit_luck);
                ci.ammo_subtype = s->ammo_subtype;
                ci.body_part = (uint8_t)q.part;
                ci.is_sneak_crit = (s->player_crouching && s->stealth_state == 0) ? 1 : 0;
                ci.is_vats = 1;
                ci.has_better_crits = (fnv_has_perk(&s->player_stats, FNV_PERK_BETTER_CRITICALS) ||
                                       fnv_has_perk(&s->player_stats, FNV_PERK_CONFIRMED)) ? 1 : 0;
                ci.has_bloody_mess = fnv_has_perk(&s->player_stats, FNV_PERK_BLOODY_MESS) ? 1 : 0;
                ci.target_dt = (float)fnv_calc_effective_dt(&e->stats);
                if (fnv_has_perk(&s->player_stats, FNV_PERK_SHOTGUN_SURGEON) &&
                    fnv_str_contains_ci(s->weapon.name, "SHOTGUN")) {
                    ci.target_dt = (ci.target_dt > 10.0f) ? (ci.target_dt - 10.0f) : 0.0f;
                }
                ci.target_dr = e->stats.dr;
                ci.crit_roll_0_99 = (uint8_t)(vats_rand_u32() % 100u);
                RsCombatResult cr;
                fnv_rs_calc_combat_damage(&ci, &cr);
                int is_crit = cr.was_crit;
                int dmg = cr.final_damage;
                if (world_actor_is_robot(e) && fnv_has_perk(&s->player_stats, FNV_PERK_ROBOTICS_EXPERT)) {
                    dmg = (dmg * 125 + 50) / 100;
                }
                if (q.part == FNV_PART_TORSO && fnv_has_perk(&s->player_stats, FNV_PERK_CENTER_OF_MASS)) {
                    dmg = (dmg * 115 + 50) / 100;
                }
                /* Crippled enemy head incurs 1.35x incoming damage vulnerability! */
                if (e->stats.limb_cnd[FNV_PART_HEAD] == 0) {
                    dmg = (dmg * 135 + 50) / 100;
                }
                if (cr.armor_blocked) s->armor_blocked_timer = 0.85f;
                e->stats.hp -= dmg;
                e->hit_flash_timer = 0.18f;
                e->stagger_timer = 0.35f;
                int limb_dmg = dmg + (dmg / 2);
                if (fnv_has_perk(&s->player_stats, FNV_PERK_CENTER_OF_MASS) ||
                    fnv_has_perk(&s->player_stats, FNV_PERK_SHOTGUN_SURGEON)) {
                    limb_dmg = (limb_dmg * 120 + 50) / 100;
                }
                int newly_crippled = fnv_apply_limb_damage(&e->stats, q.part, limb_dmg);
                if (newly_crippled && (q.part == FNV_PART_HEAD || q.part == FNV_PART_L_ARM || q.part == FNV_PART_R_ARM)) {
                    e->stagger_timer = 0.85f;
                }
                s->hit_marker_timer = 0.20f;
                s->player_recoil = 1.0f;
                audio_play_sfx(SFX_HIT);
                spawn_tracer(s, muzzle, aim, is_crit);
                if (e->stats.hp <= 0) {
                    e->stats.hp = 0;
                    e->dying = 1;
                    e->death_timer = 0.0f;
                    s->score_kills++;
                    /* Meltdown perk: energy kills trigger a 3.5m corona plasma blast! */
                    if (is_energy && fnv_has_perk(&s->player_stats, FNV_PERK_MELTDOWN)) {
                        s->blast_flash_timer = 0.22f;
                        s->blast_flash_pos = e->pos;
                        for (int oi = 0; oi < s->enemy_count; oi++) {
                            ActorEntity *oe = &s->enemies[oi];
                            if (oi == q.enemy_idx || !oe->active || oe->dying || oe->stats.hp <= 0) continue;
                            if (engine_dist3(e->pos, oe->pos) <= 3.5f) {
                                oe->stats.hp -= 35;
                                oe->hit_flash_timer = 0.20f;
                                if (oe->stats.hp <= 0) { oe->stats.hp = 0; oe->dying = 1; oe->death_timer = 0.0f; }
                            }
                        }
                    }
                    if (fnv_has_perk(&s->player_stats, FNV_PERK_GRIM_REAPERS_SPRINT)) {
                        s->player_stats.ap += 20;
                        if (s->player_stats.ap > s->player_stats.ap_max) s->player_stats.ap = s->player_stats.ap_max;
                    }
                    world_mem_mark_dead(s, e->persist_key, e->name);
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                             "%s DOWN (%s +75XP)", e->name, is_crit ? "CRIT" : "HIT");
                    s->vats.banner_timer = 1.3f;
                    quest_on_named_kill(s, e->name);
                } else if (newly_crippled) {
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                             "ENEMY %s CRIPPLED!", fnv_body_part_name(q.part));
                    s->vats.banner_timer = 1.5f;
                } else {
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                             "%s %s -%d%s%s", e->name, fnv_body_part_name(q.part), dmg,
                             is_crit ? "!" : "", cr.armor_blocked ? " [DT]" : "");
                    s->vats.banner_timer = 1.0f;
                }
            } else {
                aim.x += 0.65f;
                spawn_tracer(s, muzzle, aim, 0);
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                         "V.A.T.S. MISSED %s", fnv_body_part_name(q.part));
                s->vats.banner_timer = 0.85f;
            }
        }
    }
}
