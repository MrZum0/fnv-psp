#include "engine_types.h"
#include "psp_vfpu_math.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/*
 * Fallout: New Vegas Chems, Addiction, Stealth Boy & Proximity Landmines (v0.23.0)
 *
 *  - 8 Iconic Chems (Jet, Turbo, Psycho, Buffout, Med-X, Mentats, Stealth Boy, Hydra) + Fixer
 *  - Chemist perk doubles chem duration (2.0x)
 *  - Jet (0.55x) & Turbo (0.35x) slow combat simulation via s->sim_time_scale while
 *    chem_step() ALWAYS ticks in real unscaled seconds so timers always expire cleanly!
 *  - Deployable Frag / Pulse (2x vs robots) / Bottlecap proximity landmines with 1.2s arming,
 *    2.2m hostile proximity detonation, heavy leg crippling, GU_LIGHT3 blast flash & crouch disarm!
 */

const char *chem_name(FnvChemId chem) {
    switch (chem) {
        case CHEM_JET:         return "JET";
        case CHEM_TURBO:       return "TURBO";
        case CHEM_PSYCHO:      return "PSYCHO";
        case CHEM_BUFFOUT:     return "BUFFOUT";
        case CHEM_MEDX:        return "MED-X";
        case CHEM_MENTATS:     return "MENTATS";
        case CHEM_STEALTH_BOY: return "STEALTH BOY";
        case CHEM_HYDRA:       return "HYDRA";
        case CHEM_FIXER:       return "FIXER";
        default:               return "CHEM";
    }
}

const char *mine_name(FnvMineKind kind) {
    switch (kind) {
        case MINE_FRAG:      return "FRAG MINE";
        case MINE_PULSE:     return "PULSE MINE";
        case MINE_BOTTLECAP: return "BOTTLECAP MINE";
        default:             return "FRAG MINE";
    }
}

static float chem_base_duration(FnvChemId chem) {
    switch (chem) {
        case CHEM_JET:         return 20.0f;
        case CHEM_TURBO:       return 8.0f;
        case CHEM_PSYCHO:      return 45.0f;
        case CHEM_BUFFOUT:     return 60.0f;
        case CHEM_MEDX:        return 45.0f;
        case CHEM_MENTATS:     return 60.0f;
        case CHEM_STEALTH_BOY: return 45.0f;
        case CHEM_HYDRA:       return 30.0f;
        case CHEM_FIXER:       return 120.0f;
        default:               return 30.0f;
    }
}

static int chem_addiction_pct(FnvChemId chem) {
    switch (chem) {
        case CHEM_JET:         return 15;
        case CHEM_TURBO:       return 20;
        case CHEM_PSYCHO:      return 15;
        case CHEM_BUFFOUT:     return 15;
        case CHEM_MEDX:        return 15;
        case CHEM_MENTATS:     return 10;
        case CHEM_HYDRA:       return 15;
        case CHEM_STEALTH_BOY: return 0;
        case CHEM_FIXER:       return 0;
        default:               return 0;
    }
}

static void chem_refresh_time_scale(EngineState *s) {
    if (!s) return;
    if (s->active_chems[CHEM_TURBO].active && s->active_chems[CHEM_TURBO].remaining_sec > 0.0f) {
        s->sim_time_scale = 0.35f;
    } else if (s->active_chems[CHEM_JET].active && s->active_chems[CHEM_JET].remaining_sec > 0.0f) {
        s->sim_time_scale = 0.55f;
    } else {
        s->sim_time_scale = 1.0f;
    }
}

int chem_is_active(const EngineState *s, FnvChemId chem) {
    if (!s || (int)chem < 0 || (int)chem >= CHEM_COUNT) return 0;
    return (s->active_chems[chem].active && s->active_chems[chem].remaining_sec > 0.0f) ? 1 : 0;
}

static int chem_in_withdrawal(const EngineState *s, FnvChemId chem) {
    if (!s || (int)chem < 0 || (int)chem >= CHEM_COUNT) return 0;
    if (s->fixer_timer > 0.0f) return 0;
    if (chem_is_active(s, chem)) return 0;
    return (s->chem_addiction_mask & (1u << (unsigned)chem)) ? 1 : 0;
}

float chem_damage_multiplier(const EngineState *s) {
    if (!s) return 1.0f;
    float mult = 1.0f;
    if (chem_is_active(s, CHEM_PSYCHO)) mult *= 1.25f;
    if (chem_in_withdrawal(s, CHEM_PSYCHO)) mult *= 0.90f;
    return mult;
}

float chem_dr_bonus(const EngineState *s) {
    if (!s) return 0.0f;
    float dr = chem_is_active(s, CHEM_MEDX) ? 0.25f : 0.0f;
    if (chem_in_withdrawal(s, CHEM_MEDX)) dr -= 0.05f;
    return dr;
}

int chem_str_bonus(const EngineState *s) {
    if (!s) return 0;
    int b = chem_is_active(s, CHEM_BUFFOUT) ? 2 : 0;
    if (chem_in_withdrawal(s, CHEM_BUFFOUT)) b -= 1;
    return b;
}

int chem_end_bonus(const EngineState *s) {
    if (!s) return 0;
    int b = chem_is_active(s, CHEM_BUFFOUT) ? 3 : 0;
    if (chem_in_withdrawal(s, CHEM_HYDRA)) b -= 1;
    if (chem_in_withdrawal(s, CHEM_BUFFOUT)) b -= 1;
    return b;
}

int chem_per_bonus(const EngineState *s) {
    if (!s) return 0;
    int b = chem_is_active(s, CHEM_MENTATS) ? 2 : 0;
    if (chem_in_withdrawal(s, CHEM_MENTATS)) b -= 1;
    return b;
}

int chem_ap_bonus(const EngineState *s) {
    if (!s) return 0;
    int b = 0;
    if (chem_in_withdrawal(s, CHEM_JET))   b -= 15;
    if (chem_in_withdrawal(s, CHEM_TURBO)) b -= 10;
    return b;
}

int chem_dt_bonus(const EngineState *s) {
    if (!s) return 0;
    return chem_in_withdrawal(s, CHEM_MEDX) ? -2 : 0;
}

float chem_carry_bonus(const EngineState *s) {
    if (!s) return 0.0f;
    return (float)chem_str_bonus(s) * 10.0f;
}

int chem_use(EngineState *s, FnvChemId chem) {
    if (!s || (int)chem < 0 || (int)chem >= CHEM_COUNT) return 0;
    static uint32_t g_chem_use_seq = 1u;
    g_chem_use_seq++;

    float dur = chem_base_duration(chem);
    if (fnv_has_perk(&s->player_stats, FNV_PERK_CHEMIST)) {
        dur *= 2.0f;
    }

    if (chem == CHEM_FIXER) {
        s->fixer_timer = dur;
        s->active_chems[CHEM_FIXER].chem_id = (uint8_t)CHEM_FIXER;
        s->active_chems[CHEM_FIXER].active = 1u;
        s->active_chems[CHEM_FIXER].duration_sec = dur;
        s->active_chems[CHEM_FIXER].remaining_sec = dur;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                 "USED FIXER: WITHDRAWAL SUPPRESSED (%ds)", (int)dur);
        s->vats.banner_timer = 1.6f;
        audio_play_sfx(SFX_STIMPAK);
        return 1;
    }

    ActiveChemEffect *ef = &s->active_chems[chem];
    ef->chem_id = (uint8_t)chem;
    ef->active = 1u;
    ef->duration_sec = dur;
    ef->remaining_sec = dur;

    if (chem == CHEM_JET) {
        s->player_stats.ap += 30;
        if (s->player_stats.ap > s->player_stats.ap_max) s->player_stats.ap = s->player_stats.ap_max;
    } else if (chem == CHEM_BUFFOUT) {
        s->player_stats.hp += 60;
        if (s->player_stats.hp > s->player_stats.hp_max + 60) s->player_stats.hp = s->player_stats.hp_max + 60;
    } else if (chem == CHEM_HYDRA) {
        for (int p = 0; p < FNV_PART_COUNT; p++) {
            if (s->player_stats.limb_cnd[p] < 100) {
                int v = (int)s->player_stats.limb_cnd[p] + 20;
                s->player_stats.limb_cnd[p] = (uint8_t)(v > 100 ? 100 : v);
            }
        }
    }

    /* Honest probabilistic addiction roll (0% for Stealth Boy / Fixer) */
    int pct = chem_addiction_pct(chem);
    if (pct > 0 && (s->chem_addiction_mask & (1u << (unsigned)chem)) == 0u) {
        uint32_t h = (g_chem_use_seq * 2654435761u) ^ ((uint32_t)s->frame_count * 16777619u) ^ ((uint32_t)chem * 97u);
        if ((int)(h % 100u) < pct) {
            s->chem_addiction_mask |= (1u << (unsigned)chem);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                     "YOU HAVE BECOME ADDICTED TO %s!", chem_name(chem));
            s->vats.banner_timer = 2.0f;
            chem_refresh_time_scale(s);
            audio_play_sfx(SFX_STIMPAK);
            return 1;
        }
    }

    chem_refresh_time_scale(s);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "USED %s (%ds)", chem_name(chem), (int)dur);
    s->vats.banner_timer = 1.4f;
    audio_play_sfx(SFX_STIMPAK);
    return 1;
}

void chem_step(EngineState *s, float real_dt) {
    if (!s || real_dt <= 0.0f) return;

    if (s->fixer_timer > 0.0f) {
        s->fixer_timer -= real_dt;
        if (s->fixer_timer < 0.0f) s->fixer_timer = 0.0f;
    }

    for (int i = 0; i < CHEM_COUNT; i++) {
        ActiveChemEffect *ef = &s->active_chems[i];
        if (!ef->active) continue;
        if (i == CHEM_HYDRA) {
            int heal = (int)(real_dt * 35.0f + 0.5f);
            if (heal < 1) heal = 1;
            for (int p = 0; p < FNV_PART_COUNT; p++) {
                if (s->player_stats.limb_cnd[p] < 100) {
                    int nv = (int)s->player_stats.limb_cnd[p] + heal;
                    s->player_stats.limb_cnd[p] = (uint8_t)(nv > 100 ? 100 : nv);
                }
            }
        }
        ef->remaining_sec -= real_dt;
        if (ef->remaining_sec <= 0.0f) {
            ef->remaining_sec = 0.0f;
            ef->active = 0u;
            if (i == CHEM_BUFFOUT && s->player_stats.hp > s->player_stats.hp_max) {
                s->player_stats.hp = s->player_stats.hp_max;
            }
        }
    }
    chem_refresh_time_scale(s);
}

void chem_clear_addictions(EngineState *s) {
    if (!s) return;
    s->chem_addiction_mask = 0u;
    s->fixer_timer = 0.0f;
}

/* ============================================================================
 * Deployable Proximity Landmines (Frag / Pulse / Bottlecap + Crouch Disarm)
 * ============================================================================ */

int mine_place(EngineState *s, FnvMineKind kind) {
    if (!s || (int)kind < 0 || (int)kind >= MINE_KIND_COUNT) return 0;
    const char *mname = mine_name(kind);
    int inv_idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AMMO, mname);
    if (inv_idx < 0) inv_idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_WEAPON, mname);
    if (inv_idx < 0) return 0;

    int slot = -1;
    for (int i = 0; i < MAX_MINES; i++) {
        if (!s->mines[i].active) { slot = i; break; }
    }
    if (slot < 0) return 0;

    fnv_inv_consume(&s->inventory, inv_idx, 1);

    float sy = 0.0f, cy = 1.0f;
    fnv_vfpu_sincosf(s->player_yaw, &sy, &cy);
    PlacedMine *m = &s->mines[slot];
    memset(m, 0, sizeof(*m));
    m->active = 1;
    m->kind = (uint8_t)kind;
    m->armed = 0u;
    m->hostile_own = 0u;
    m->arm_timer = 1.2f;
    m->pos.x = s->player_pos.x + sy * 0.9f;
    m->pos.z = s->player_pos.z - cy * 0.9f;
    m->pos.y = world_terrain_height(s, m->pos.x, m->pos.z);
    m->base_dmg = (kind == MINE_PULSE) ? 140 : ((kind == MINE_BOTTLECAP) ? 160 : 90);

    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "PLACED %s (ARMING...)", mname);
    s->vats.banner_timer = 1.2f;
    audio_play_sfx(SFX_UI_TICK);
    return 1;
}

static int mine_target_is_robot(const char *name) {
    if (!name) return 0;
    return (fnv_str_contains_ci(name, "SECURITRON") || fnv_str_contains_ci(name, "VICTOR") ||
            fnv_str_contains_ci(name, "ROBOT") || fnv_str_contains_ci(name, "SENTRY") ||
            fnv_str_contains_ci(name, "PROTECTRON") || fnv_str_contains_ci(name, "GUTSY") ||
            fnv_str_contains_ci(name, "TURRET") || fnv_str_contains_ci(name, "EYEBOT")) ? 1 : 0;
}

static void mine_detonate(EngineState *s, PlacedMine *m) {
    if (!s || !m) return;
    float radius = (m->kind == MINE_BOTTLECAP) ? 5.5f : ((m->kind == MINE_PULSE) ? 5.0f : 4.5f);
    int base = m->base_dmg;
    if (fnv_has_perk(&s->player_stats, FNV_PERK_DEMOLITION_EXPERT)) {
        base = (base * 120 + 50) / 100;
    }

    s->blast_flash_timer = 0.24f;
    s->blast_flash_pos = m->pos;
    audio_play_sfx(SFX_GUNSHOT);
    m->active = 0;
    m->armed = 0u;

    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying || e->stats.hp <= 0) continue;
        float d = engine_dist3(m->pos, e->pos);
        if (d > radius) continue;
        float falloff = 1.0f - (d / (radius + 0.5f)) * 0.55f;
        int raw = (int)((float)base * falloff + 0.5f);
        if (m->kind == MINE_PULSE && mine_target_is_robot(e->name)) raw *= 2;
        int dmg = fnv_calc_damage_after_dt_dr(raw, &e->stats, FNV_PART_L_LEG, 0);
        e->stats.hp -= dmg;
        e->hit_flash_timer = 0.25f;
        e->stagger_timer = 0.55f;
        e->is_hostile = 1;
        fnv_apply_limb_damage(&e->stats, FNV_PART_L_LEG, 65);
        fnv_apply_limb_damage(&e->stats, FNV_PART_R_LEG, 55);
        if (e->stats.hp <= 0) {
            e->stats.hp = 0;
            e->dying = 1;
            e->death_timer = 0.0f;
            s->score_kills++;
            if (s->current_zone < MAX_ZONES) s->zone_kills[s->current_zone]++;
            world_mem_mark_dead(s, e->persist_key, e->name);
            quest_on_enemy_killed(s);
            quest_on_named_kill(s, e->name);
            fnv_award_xp(&s->player_stats, 30 + e->stats.level * 12);
        }
    }
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "%s DETONATED!", mine_name((FnvMineKind)m->kind));
    s->vats.banner_timer = 1.4f;
}

void mine_update(EngineState *s, float dt) {
    if (!s || dt <= 0.0f) return;
    for (int i = 0; i < MAX_MINES; i++) {
        PlacedMine *m = &s->mines[i];
        if (!m->active) continue;
        if (!m->armed) {
            m->arm_timer -= dt;
            if (m->arm_timer <= 0.0f) {
                m->arm_timer = 0.0f;
                m->armed = 1u;
            }
            continue;
        }
        /* Check proximity detonation against hostile actors (< 2.2m) */
        int triggered = 0;
        for (int ei = 0; ei < s->enemy_count; ei++) {
            const ActorEntity *e = &s->enemies[ei];
            if (!e->active || e->dying || !e->is_hostile || e->stats.hp <= 0) continue;
            if (engine_dist3(m->pos, e->pos) < 2.2f) {
                triggered = 1;
                break;
            }
        }
        if (triggered) {
            mine_detonate(s, m);
        }
    }
}

int mine_try_disarm(EngineState *s) {
    if (!s || !s->player_crouching) return 0;
    int best = -1;
    float best_d = 2.6f;
    for (int i = 0; i < MAX_MINES; i++) {
        if (!s->mines[i].active) continue;
        float d = engine_dist3(s->player_pos, s->mines[i].pos);
        if (d <= best_d) {
            best_d = d;
            best = i;
        }
    }
    if (best < 0) return 0;
    FnvMineKind k = (FnvMineKind)s->mines[best].kind;
    s->mines[best].active = 0;
    s->mines[best].armed = 0u;

    FnvInventoryItem it;
    memset(&it, 0, sizeof(it));
    snprintf(it.name, sizeof(it.name), "%s", mine_name(k));
    it.kind = FNV_ITEM_AMMO;
    it.quantity = 1;
    it.weight = 0.5f;
    it.value = (k == MINE_BOTTLECAP) ? 75 : ((k == MINE_PULSE) ? 55 : 25);
    fnv_inv_add(&s->inventory, &it);

    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "DISARMED %s!", mine_name(k));
    s->vats.banner_timer = 1.3f;
    audio_play_sfx(SFX_UI_TICK);
    return 1;
}
