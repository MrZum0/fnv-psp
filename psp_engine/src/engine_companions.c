#include "engine_types.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/*
 * ============================================================================
 * Fallout: New Vegas PSP — 8 Iconic Companions & 8-Slice Companion Wheel (v0.14.0)
 * ============================================================================
 * Authentic 1:1 FNV Companion Rules:
 *   - All 8 original Mojave Companions (Boone, ED-E, Veronica, Cass, Arcade,
 *     Raul, Lily, Rex) with signature weapons, real-time Companion Perks,
 *     personal loyalty quests, and retail .pmdl mesh binding!
 *   - Max 1 Humanoid + 1 Non-Humanoid (ED-E or Rex) active simultaneously.
 *   - 8-Slice PSP Companion Wheel (D-Pad UP or interact while recruited):
 *       0: Follow / Stay       1: Aggressive / Passive
 *       2: Ranged / Melee      3: Stay Close / Keep Distance
 *       4: Heal (Stimpak)      5: Companion Specialty (Workbench/Repair/Med)
 *       6: Loyalty Quest       7: Dismiss to Lucky 38 / Home
 * ============================================================================
 */

typedef struct CompDef {
    const char *name;
    const char *perk;
    const char *weapon;
    const char *home;
    uint8_t     is_nonhuman;
    int32_t     hp_max;
    int32_t     dt;
    int32_t     base_dmg;
    uint32_t    story2_bit;
    const char *loyalty_quest;
} CompDef;

static const CompDef kCompDefs[MAX_COMPANIONS] = {
    { "CRAIG BOONE",  "SPOTTER (+10% VATS/CRIT)", "SNIPER RIFLE",    "NOVAC (DINKY)",        0, 210, 10, 38, STORY2_COMP_BOONE_Q,    "I FORGOT TO REMEMBER TO FORGET" },
    { "ED-E",         "ENHANCED SENSORS (RADAR)", "ZAP LASER",       "PRIMM (NASH HOUSE)",   1, 185, 16, 26, STORY2_COMP_EDE_Q,      "ED-E MY LOVE" },
    { "VERONICA",     "SCRIBE ASST (WORKBENCH)",  "POWER FIST",      "188 / BOULDER RD",     0, 225, 14, 34, STORY2_COMP_VERONICA_Q, "I COULD MAKE YOU CARE" },
    { "CASS",         "WHISKEY ROSE (+2 DT)",     "CARAVAN SHOTGUN", "MOJAVE OUTPOST",       0, 200,  8, 30, STORY2_COMP_CASS_Q,     "HEARTACHE BY THE NUMBER" },
    { "ARCADE GANNON","BETTER HEALING (+20% HP)", "PLASMA DEFENDER", "FREESIDE (OLD FORT)",  0, 195, 10, 32, STORY2_COMP_ARCADE_Q,   "FOR AULD LANG SYNE" },
    { "RAUL TEJADA",  "REG. MAINT (-50% DECAY)",  ".44 REVOLVER",    "BLACK MOUNTAIN",       0, 205, 10, 30, STORY2_COMP_RAUL_Q,     "OLD SCHOOL GHOUL" },
    { "LILY BOWEN",   "STEALTH GIRL (+10% CRIT)", "VERTIBIRD BLADE", "JACOBSTOWN / RED ROCK",0, 320, 15, 42, STORY2_COMP_LILY_Q,     "GUESS WHO I SAW TODAY" },
    { "REX",          "SEARCH & MARK (LOOT)",     "CYBERDOG BITE",   "FREESIDE (KING'S)",    1, 230, 12, 28, STORY2_COMP_REX_Q,      "NOTHIN' BUT A HOUND DOG" }
};

void companions_init(EngineState *s) {
    if (!s) return;
    memset(s->companions, 0, sizeof(s->companions));
    memset(&s->comp_wheel, 0, sizeof(s->comp_wheel));
    for (int i = 0; i < MAX_COMPANIONS; i++) {
        CompanionMember *c = &s->companions[i];
        c->id          = (uint8_t)i;
        c->is_nonhuman = kCompDefs[i].is_nonhuman;
        c->aggressive  = 1;
        c->use_melee   = (i == COMP_VERONICA || i == COMP_LILY || i == COMP_REX) ? 1 : 0;
        c->hp_max      = kCompDefs[i].hp_max;
        c->hp          = kCompDefs[i].hp_max;
        c->dt          = kCompDefs[i].dt;
        c->base_dmg    = kCompDefs[i].base_dmg;
        c->model_idx   = -1;
    }
}

const char *companion_name(int id) {
    return (id >= 0 && id < MAX_COMPANIONS) ? kCompDefs[id].name : "COMPANION";
}
const char *companion_perk_name(int id) {
    return (id >= 0 && id < MAX_COMPANIONS) ? kCompDefs[id].perk : "";
}
const char *companion_weapon_name(int id) {
    return (id >= 0 && id < MAX_COMPANIONS) ? kCompDefs[id].weapon : "9MM PISTOL";
}
const char *companion_home_label(int id) {
    return (id >= 0 && id < MAX_COMPANIONS) ? kCompDefs[id].home : "LUCKY 38";
}

int companion_count_active(const EngineState *s) {
    if (!s) return 0;
    int n = 0;
    for (int i = 0; i < MAX_COMPANIONS; i++) {
        if (s->companions[i].recruited) n++;
    }
    return n;
}

int companion_is_active(const EngineState *s, int id) {
    if (!s || id < 0 || id >= MAX_COMPANIONS) return 0;
    return s->companions[id].recruited ? 1 : 0;
}

int companion_has_perk(const EngineState *s, int comp_id) {
    return companion_is_active(s, comp_id);
}

int companion_recruit(EngineState *s, int id) {
    if (!s || id < 0 || id >= MAX_COMPANIONS) return -1;
    CompanionMember *target = &s->companions[id];
    /* Enforce authentic 1:1 FNV party slots: 1 Humanoid + 1 Non-Humanoid (ED-E / Rex) */
    for (int i = 0; i < MAX_COMPANIONS; i++) {
        if (i != id && s->companions[i].recruited && s->companions[i].is_nonhuman == target->is_nonhuman) {
            s->companions[i].recruited = 0;
        }
    }
    target->recruited = 1;
    target->unlocked = 1;
    target->waiting = 0;
    if (target->hp < target->hp_max / 2) target->hp = target->hp_max;
    if (target->loyalty_stage == 0) target->loyalty_stage = 1;

    float side = target->is_nonhuman ? -1.8f : 1.8f;
    float rx = cosf(s->player_yaw), rz = sinf(s->player_yaw);
    float fx = sinf(s->player_yaw), fz = -cosf(s->player_yaw);
    target->pos.x = s->player_pos.x + rx * side - fx * 1.6f;
    target->pos.z = s->player_pos.z + rz * side - fz * 1.6f;
    target->pos.y = s->in_interior ? 0.0f : world_terrain_height(s, target->pos.x, target->pos.z);
    target->yaw   = s->player_yaw;

    assets_bind_character_models(s);
    audio_play_sfx(SFX_LEVELUP);
    snprintf(s->rep_toast, sizeof(s->rep_toast), "%s JOINED! PERK: %.24s", kCompDefs[id].name, kCompDefs[id].perk);
    s->rep_toast_timer = 4.2f;
    return 0;
}

void companion_dismiss(EngineState *s, int id) {
    if (!s || id < 0 || id >= MAX_COMPANIONS) return;
    s->companions[id].recruited = 0;
    s->companions[id].waiting = 0;
    snprintf(s->rep_toast, sizeof(s->rep_toast), "%s DISMISSED TO LUCKY 38", kCompDefs[id].name);
    s->rep_toast_timer = 3.2f;
}

void companion_advance_loyalty(EngineState *s, int id) {
    if (!s || id < 0 || id >= MAX_COMPANIONS) return;
    CompanionMember *c = &s->companions[id];
    if (c->loyalty_stage >= 2) return;
    c->loyalty_stage = 2;
    c->hp_max += 45;
    c->hp = c->hp_max;
    c->dt += 4;
    c->base_dmg += 8;
    quest_on_story2_beat(s, kCompDefs[id].story2_bit);
    fnv_award_xp(&s->player_stats, 350);
    audio_play_sfx(SFX_LEVELUP);
    snprintf(s->quest_toast_kind, sizeof(s->quest_toast_kind), "LOYALTY COMPLETE");
    snprintf(s->quest_toast_title, sizeof(s->quest_toast_title), "%.47s", kCompDefs[id].loyalty_quest);
    s->quest_toast_timer = 4.5f;
}

void companion_teleport_near_player(EngineState *s) {
    if (!s) return;
    float rx = cosf(s->player_yaw), rz = sinf(s->player_yaw);
    float fx = sinf(s->player_yaw), fz = -cosf(s->player_yaw);
    for (int i = 0; i < MAX_COMPANIONS; i++) {
        CompanionMember *c = &s->companions[i];
        if (!c->recruited || c->waiting) continue;
        float side = c->is_nonhuman ? -1.6f : 1.6f;
        c->pos.x = s->player_pos.x + rx * side - fx * 1.5f;
        c->pos.z = s->player_pos.z + rz * side - fz * 1.5f;
        if (s->in_interior) {
            if (c->pos.x < -6.8f) c->pos.x = -6.8f;
            if (c->pos.x >  6.8f) c->pos.x =  6.8f;
            if (c->pos.z < -8.2f) c->pos.z = -8.2f;
            if (c->pos.z >  4.4f) c->pos.z =  4.4f;
            c->pos.y = 0.0f;
        } else {
            c->pos.y = world_terrain_height(s, c->pos.x, c->pos.z);
        }
        c->yaw = s->player_yaw;
    }
}

void companion_wheel_open(EngineState *s, int id) {
    if (!s || id < 0 || id >= MAX_COMPANIONS || !s->companions[id].recruited) return;
    memset(&s->comp_wheel, 0, sizeof(s->comp_wheel));
    s->comp_wheel.active = 1;
    s->comp_wheel.comp_id = id;
    s->comp_wheel.slice = 0;
    snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
             "%s [%d/%d HP]", kCompDefs[id].name, (int)s->companions[id].hp, (int)s->companions[id].hp_max);
    audio_play_sfx(SFX_UI_TICK);
}

void companion_wheel_open_active(EngineState *s) {
    if (!s) return;
    for (int i = 0; i < MAX_COMPANIONS; i++) {
        if (s->companions[i].recruited) {
            companion_wheel_open(s, i);
            return;
        }
    }
    snprintf(s->rep_toast, sizeof(s->rep_toast), "NO ACTIVE COMPANION (RECRUIT IN MOJAVE)");
    s->rep_toast_timer = 2.4f;
}

int companion_wheel_execute(EngineState *s, int slice) {
    if (!s || !s->comp_wheel.active) return -1;
    int id = s->comp_wheel.comp_id;
    if (id < 0 || id >= MAX_COMPANIONS) return -1;
    CompanionMember *c = &s->companions[id];

    switch (slice & 7) {
        case 0:
            c->waiting ^= 1;
            snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
                     "%s: %s", kCompDefs[id].name, c->waiting ? "WAITING HERE" : "FOLLOWING YOU");
            break;
        case 1:
            c->aggressive ^= 1;
            snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
                     "TACTIC: %s", c->aggressive ? "AGGRESSIVE" : "PASSIVE");
            break;
        case 2:
            c->use_melee ^= 1;
            snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
                     "COMBAT: %s", c->use_melee ? "MELEE CHARGE" : "RANGED FIRE");
            break;
        case 3:
            c->keep_distance ^= 1;
            snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
                     "SPACING: %s", c->keep_distance ? "KEEP DISTANCE" : "STAY CLOSE");
            break;
        case 4: {
            int si = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "STIMPAK");
            if (si >= 0 && c->hp < c->hp_max) {
                fnv_inv_consume(&s->inventory, si, 1);
                c->hp += 80;
                if (c->hp > c->hp_max) c->hp = c->hp_max;
                audio_play_sfx(SFX_STIMPAK);
                snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
                         "HEALED %s (%d/%d HP)", kCompDefs[id].name, (int)c->hp, (int)c->hp_max);
            } else {
                snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
                         c->hp >= c->hp_max ? "COMPANION AT FULL HP" : "NO STIMPAKS LEFT!");
            }
            break;
        }
        case 5:
            /* Companion Specialty Action! */
            if (id == COMP_VERONICA) {
                s->comp_wheel.active = 0;
                craft_open(s, 4); /* Scribe Assistant mobile Workbench! */
                return 0;
            } else if (id == COMP_RAUL) {
                s->weapon.condition = 100.0f;
                if (s->active_weapon_idx >= 0 && s->active_weapon_idx < s->weapon_count) {
                    s->weapons[s->active_weapon_idx].condition = 100.0f;
                }
                snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg), "RAUL REPAIRED WEAPON TO 100%%!");
            } else if (id == COMP_ARCADE) {
                s->player_stats.hp += 40;
                if (s->player_stats.hp > s->player_stats.hp_max) s->player_stats.hp = s->player_stats.hp_max;
                snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg), "ARCADE PATCHED YOU UP (+40 HP)!");
            } else if (id == COMP_EDE) {
                s->comp_wheel.active = 0;
                craft_open(s, 5); /* ED-E mobile Reloading Bench! */
                return 0;
            } else {
                snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
                         "ACTIVE PERK: %.34s", kCompDefs[id].perk);
            }
            break;
        case 6:
            if (c->loyalty_stage < 2) {
                companion_advance_loyalty(s, id);
                snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
                         "LOYALTY COMPLETE! +45 HP +8 DMG");
            } else {
                snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
                         "LOYALTY QUEST ALREADY COMPLETE!");
            }
            break;
        case 7:
            companion_dismiss(s, id);
            s->comp_wheel.active = 0;
            return 0;
    }
    audio_play_sfx(SFX_UI_TICK);
    return 0;
}

void companion_recalc_gear(EngineState *s, int comp_id) {
    if (!s || comp_id < 0 || comp_id >= MAX_COMPANIONS) return;
    CompanionMember *c = &s->companions[comp_id];
    int best_dt = 0;
    int best_dmg = 0;
    const char *best_wname = kCompDefs[comp_id].weapon;

    for (int i = 0; i < c->gear_count && i < MAX_COMP_ITEMS; i++) {
        const FnvInventoryItem *it = &c->gear[i];
        if (it->quantity <= 0) continue;
        if (it->kind == FNV_ITEM_ARMOR) {
            uint8_t aid = (uint8_t)((it->effect_power >= 0 && it->effect_power < FNV_ARMOR_COUNT) ? it->effect_power : 1);
            int adt = (int)fnv_get_armor(aid)->dt;
            if (adt > best_dt) best_dt = adt;
        } else if (it->kind == FNV_ITEM_WEAPON) {
            int wd = (it->effect_power > 0) ? (int)it->effect_power : 25;
            if (wd > best_dmg) {
                best_dmg = wd;
                best_wname = it->name;
            }
        }
    }
    int base_dt = (int)kCompDefs[comp_id].dt + ((c->loyalty_stage >= 2) ? 4 : 0);
    int base_dmg = (int)kCompDefs[comp_id].base_dmg + ((c->loyalty_stage >= 2) ? 8 : 0);
    c->equipped_armor_dt = best_dt;
    c->equipped_weap_dmg = best_dmg;
    snprintf(c->equipped_weap_name, sizeof(c->equipped_weap_name), "%.27s", best_wname);
    c->dt = (best_dt > base_dt) ? best_dt : base_dt;
    c->base_dmg = (best_dmg > base_dmg) ? best_dmg : base_dmg;
}

int companion_trade_give(EngineState *s, int comp_id, int inv_idx) {
    if (!s || comp_id < 0 || comp_id >= MAX_COMPANIONS) return 0;
    if (inv_idx < 0 || inv_idx >= s->inventory.count) return 0;
    CompanionMember *c = &s->companions[comp_id];
    const FnvInventoryItem *src = &s->inventory.items[inv_idx];
    if (src->quantity <= 0) return 0;

    /* Enforce companion carry weight (~210 lb) */
    float cur_wt = 0.0f;
    for (int i = 0; i < c->gear_count && i < MAX_COMP_ITEMS; i++) {
        cur_wt += c->gear[i].weight * (float)c->gear[i].quantity;
    }
    if (cur_wt + src->weight > 210.0f) {
        snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg), "COMPANION PACK FULL (>210 LB)!");
        return 0;
    }

    int existing = -1;
    for (int i = 0; i < c->gear_count && i < MAX_COMP_ITEMS; i++) {
        if (c->gear[i].kind == src->kind && strncmp(c->gear[i].name, src->name, sizeof(c->gear[i].name)) == 0) {
            existing = i;
            break;
        }
    }
    if (existing < 0 && c->gear_count >= MAX_COMP_ITEMS) {
        snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg), "COMPANION SLOTS FULL (12/12)!");
        return 0;
    }

    FnvInventoryItem xfer = *src;
    xfer.quantity = 1;
    if (existing >= 0) {
        c->gear[existing].quantity += 1;
    } else {
        c->gear[c->gear_count++] = xfer;
    }
    fnv_inv_consume(&s->inventory, inv_idx, 1);
    companion_recalc_gear(s, comp_id);
    snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
             "GAVE %.20s -> DT:%d DMG:%d", xfer.name, (int)c->dt, (int)c->base_dmg);
    audio_play_sfx(SFX_UI_TICK);
    return 1;
}

int companion_trade_take(EngineState *s, int comp_id, int gear_idx) {
    if (!s || comp_id < 0 || comp_id >= MAX_COMPANIONS) return 0;
    CompanionMember *c = &s->companions[comp_id];
    if (gear_idx < 0 || gear_idx >= c->gear_count) return 0;

    FnvInventoryItem it = c->gear[gear_idx];
    it.quantity = 1;
    if (fnv_inv_add(&s->inventory, &it) < 0) {
        snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg), "COURIER INVENTORY FULL!");
        return 0;
    }
    c->gear[gear_idx].quantity--;
    if (c->gear[gear_idx].quantity <= 0) {
        for (int j = gear_idx; j + 1 < c->gear_count; j++) c->gear[j] = c->gear[j + 1];
        c->gear_count--;
    }
    companion_recalc_gear(s, comp_id);
    snprintf(s->comp_wheel.status_msg, sizeof(s->comp_wheel.status_msg),
             "TOOK %.20s <- DT:%d DMG:%d", it.name, (int)c->dt, (int)c->base_dmg);
    audio_play_sfx(SFX_UI_TICK);
    return 1;
}

void companion_wheel_update(EngineState *s, const InputState *in) {
    if (!s || !s->comp_wheel.active) return;
    CompanionWheelState *w = &s->comp_wheel;

    /* [L] trigger (vats_pressed) toggles directly into Trade Gear without altering slices 0..7! */
    if (in->vats_pressed) {
        w->trade_mode = 1 - w->trade_mode;
        w->trade_cursor = 0;
        snprintf(w->status_msg, sizeof(w->status_msg),
                 w->trade_mode ? "TRADE GEAR: [L/R] SIDE  [ACT] TRANSFER  [L] BACK" : "COMPANION WHEEL");
        audio_play_sfx(SFX_UI_TICK);
        return;
    }

    if (w->trade_mode) {
        CompanionMember *c = &s->companions[w->comp_id];
        int list_n = (w->trade_side == 0) ? s->inventory.count : c->gear_count;
        if (in->target_next || in->target_prev) {
            w->trade_side = 1 - w->trade_side;
            w->trade_cursor = 0;
            audio_play_sfx(SFX_UI_TICK);
        }
        if (in->part_next && list_n > 0) {
            w->trade_cursor = (w->trade_cursor + 1) % list_n;
            audio_play_sfx(SFX_UI_TICK);
        }
        if (in->part_prev && list_n > 0) {
            w->trade_cursor = (w->trade_cursor + list_n - 1) % list_n;
            audio_play_sfx(SFX_UI_TICK);
        }
        if (in->interact_pressed || in->fire_pressed) {
            if (w->trade_side == 0) companion_trade_give(s, w->comp_id, w->trade_cursor);
            else                    companion_trade_take(s, w->comp_id, w->trade_cursor);
            int new_n = (w->trade_side == 0) ? s->inventory.count : c->gear_count;
            if (w->trade_cursor >= new_n && new_n > 0) w->trade_cursor = new_n - 1;
        }
        if (in->reload_pressed || in->pause_pressed || in->pipboy_pressed) {
            w->trade_mode = 0;
            audio_play_sfx(SFX_UI_TICK);
        }
        return;
    }

    if (in->part_next || in->target_next) {
        w->slice = (w->slice + 1) & 7;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->part_prev || in->target_prev) {
        w->slice = (w->slice + 7) & 7;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->swap_weapon_pressed) {
        /* Switch wheel between active humanoid & non-humanoid companion! */
        for (int k = 1; k < MAX_COMPANIONS; k++) {
            int nid = (w->comp_id + k) % MAX_COMPANIONS;
            if (s->companions[nid].recruited) {
                companion_wheel_open(s, nid);
                break;
            }
        }
    }
    if (in->interact_pressed || in->fire_pressed) {
        companion_wheel_execute(s, w->slice);
    }
    if (in->reload_pressed || in->pause_pressed || in->pipboy_pressed) {
        w->active = 0;
        audio_play_sfx(SFX_UI_TICK);
    }
}

void companion_update_ai(EngineState *s, float dt) {
    if (!s || s->mode != MODE_PLAY) return;

    for (int ci = 0; ci < MAX_COMPANIONS; ci++) {
        CompanionMember *c = &s->companions[ci];
        if (!c->recruited) continue;
        if (c->attack_cd > 0.0f) c->attack_cd -= dt;

        /* Passive regen out of combat (authentic FNV companion unconscious/recovery behavior!) */
        if (c->hp < c->hp_max) {
            c->hp += (int)(dt * 6.0f + 0.5f);
            if (c->hp > c->hp_max) c->hp = c->hp_max;
        }

        /* Find nearest hostile enemy within combat range */
        int tgt = -1;
        float best_d = c->aggressive ? 26.0f : 14.0f;
        for (int ei = 0; ei < s->enemy_count; ei++) {
            const ActorEntity *e = &s->enemies[ei];
            if (!e->active || e->dying || !e->is_hostile) continue;
            float d = engine_dist3(c->pos, e->pos);
            if (d < best_d) { best_d = d; tgt = ei; }
        }

        float moved = 0.0f;
        if (tgt >= 0) {
            ActorEntity *e = &s->enemies[tgt];
            float dx = e->pos.x - c->pos.x;
            float dz = e->pos.z - c->pos.z;
            float d = sqrtf(dx * dx + dz * dz);
            c->yaw = atan2f(dx, -dz);

            float ideal_r = c->use_melee ? 2.2f : (c->keep_distance ? 12.0f : 7.5f);
            if (!c->waiting && d > ideal_r && d > 0.1f) {
                float spd = 5.4f;
                c->pos.x += (dx / d) * spd * dt;
                c->pos.z += (dz / d) * spd * dt;
                moved = spd * dt;
            }
            if (c->attack_cd <= 0.0f && d <= (c->use_melee ? 3.2f : 24.0f)) {
                c->attack_cd = (ci == COMP_BOONE) ? 1.55f : ((ci == COMP_EDE) ? 0.85f : 1.15f);
                int dmg = c->base_dmg - (e->stats.dt / 2);
                if (dmg < 6) dmg = 6;
                e->stats.hp -= dmg;
                e->hit_flash_timer = 0.20f;
                /* Spawn visible companion laser / bullet tracer */
                for (int ti = 0; ti < MAX_TRACERS; ti++) {
                    if (!s->tracers[ti].active) {
                        s->tracers[ti].active = 1;
                        s->tracers[ti].a = (Vec3){ c->pos.x, c->pos.y + 1.25f, c->pos.z };
                        s->tracers[ti].b = (Vec3){ e->pos.x, e->pos.y + 1.15f, e->pos.z };
                        s->tracers[ti].ttl = 0.11f;
                        s->tracers[ti].is_crit = (ci == COMP_BOONE) ? 1 : 0;
                        s->tracers[ti].from_enemy = 0;
                        break;
                    }
                }
                audio_play_sfx(SFX_HIT);
                if (e->stats.hp <= 0) {
                    e->stats.hp = 0;
                    e->dying = 1;
                    e->death_timer = 0.0f;
                    s->score_kills++;
                    world_mem_mark_dead(s, e->persist_key, e->name);
                    fnv_award_xp(&s->player_stats, 35);
                    quest_on_named_kill(s, e->name);
                }
            }
        } else if (!c->waiting) {
            /* Smoothly follow Courier 6 in formation */
            float desired = c->keep_distance ? 4.4f : 2.3f;
            float side = c->is_nonhuman ? -1.4f : 1.4f;
            float rx = cosf(s->player_yaw), rz = sinf(s->player_yaw);
            float fx = sinf(s->player_yaw), fz = -cosf(s->player_yaw);
            float gx = s->player_pos.x + rx * side - fx * desired;
            float gz = s->player_pos.z + rz * side - fz * desired;
            float dx = gx - c->pos.x;
            float dz = gz - c->pos.z;
            float d = sqrtf(dx * dx + dz * dz);
            if (d > 26.0f) {
                /* Rubberband smoothly if companion fell far behind */
                c->pos.x = gx;
                c->pos.z = gz;
            } else if (d > 0.65f) {
                float spd = (d > 5.0f) ? 6.6f : 4.8f;
                c->pos.x += (dx / d) * spd * dt;
                c->pos.z += (dz / d) * spd * dt;
                c->yaw = atan2f(dx, -dz);
                moved = spd * dt;
            }
        }

        c->pos.y = s->in_interior ? 0.0f : world_terrain_height(s, c->pos.x, c->pos.z);
        if (moved > 0.005f) {
            c->walk_phase += moved * 2.8f;
            anim_eval_pose(&c->pose, ANIM_WALK, c->walk_phase, 0.0f, 0.0f, 0.0f, s->time_sec);
        } else {
            anim_eval_pose(&c->pose, ANIM_IDLE, c->walk_phase, (c->attack_cd > 0.8f) ? 0.5f : 0.0f,
                           0.0f, 0.0f, s->time_sec);
        }
    }
}
