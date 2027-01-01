#include "engine_v2.h"

#include <stdio.h>
#include <string.h>

const Fnv2ItemRec *gameplay_find_item(const EngineV2 *e, uint32_t form_id) {
    if (!e || form_id == 0u) return NULL;
    for (uint32_t i = 0; i < e->item_count; i++) {
        if (e->items[i].form_id == form_id) return &e->items[i];
    }
    return NULL;
}

void gameplay_sync_weapon(EngineV2 *e) {
    if (!e) return;
    e->weapon.form_id = e->stats.equipped_weapon_form_id ? e->stats.equipped_weapon_form_id : FNV2_FORM_9MM_PISTOL;
    const Fnv2ItemRec *wp = gameplay_find_item(e, e->weapon.form_id);
    e->weapon.damage = (wp && wp->damage_or_dt > 0.0f) ? wp->damage_or_dt : 16.0f;
    if (e->weapon.mag_max == 0u) e->weapon.mag_max = 13u;
    if (e->weapon.condition_pct < 5.0f) e->weapon.condition_pct = 96.0f;
}

void gameplay_init(EngineV2 *e) {
    if (!e) return;
    memset(&e->stats, 0, sizeof(e->stats));
    for (int i = 0; i < FNV2_STAT_COUNT; i++) e->stats.special[i] = 5u;
    e->stats.base_endurance = 5u;
    e->stats.level = 1u; e->stats.caps = 120; e->stats.stimpaks = 3u;
    e->stats.equipped_armor_form_id = FNV2_FORM_VAULT21_SUIT;
    e->stats.equipped_weapon_form_id = FNV2_FORM_9MM_PISTOL;
    for (int l = 0; l < FNV2_LIMB_COUNT; l++) e->stats.limb_hp[l] = 100.0f;
    gameplay_chargen_apply(e);

    memset(&e->inv, 0, sizeof(e->inv));
    e->inv.max_carry_weight = 150.0f + (float)e->stats.special[FNV2_STAT_STR] * 10.0f;
    e->inv.items[0].form_id = FNV2_FORM_VAULT21_SUIT; e->inv.items[0].count = 1u; e->inv.items[0].condition_pct = 100u;
    e->inv.items[1].form_id = FNV2_FORM_9MM_PISTOL;   e->inv.items[1].count = 1u; e->inv.items[1].condition_pct = 96u;
    e->inv.count = 2u; e->inv.carry_weight = 6.5f;

    memset(&e->weapon, 0, sizeof(e->weapon));
    e->weapon.form_id = FNV2_FORM_9MM_PISTOL;
    e->weapon.mag_cur = 13u; e->weapon.mag_max = 13u;
    e->weapon.reserve_ammo = 60u; e->weapon.damage = 16.0f; e->weapon.condition_pct = 96.0f;

    e->active_hum_comp = 0xFFu; e->active_non_comp = 0xFFu;
    if (e->rng_state == 0u) e->rng_state = 0x20771023u;
    gameplay_set_quest_stage(e, 0x00104C1Cu, 10u, 0);
}

void gameplay_interact(EngineV2 *e) {
    if (!e) return;
    if (e->nearby_actor_idx >= 0 && (uint32_t)e->nearby_actor_idx < e->actor_count) {
        const WorldActor *a = &e->actors[e->nearby_actor_idx];
        gameplay_open_dialogue(e, a->base_form_id ? a->base_form_id : a->form_id, a->name);
        return;
    }
    if (e->nearby_ref_idx >= 0 && (uint32_t)e->nearby_ref_idx < e->cell_ref_count) {
        const Fnv2CellRef *rf = &e->cell_refs[e->nearby_ref_idx];
        if (rf->flags & FNV2_REFF_HAS_XTEL) {
            if (world_trigger_xtel_door(e, rf) == 0) engine_toast(e, e->cell_hdr.name);
            return;
        }
        if ((rf->flags & FNV2_REFF_LOCKED) && !(world_mem_get_flag(&e->world_mem, rf->form_id) & 0x04u)) {
            gameplay_start_minigame(e, MG_LOCKPICK, rf->lock_level ? (int)rf->lock_level : 1, rf->form_id);
            return;
        }
        /* Prevent infinite caps exploit: check looted flag 0x02 before awarding loot! (#8) */
        if (world_mem_get_flag(&e->world_mem, rf->form_id) & 0x02u) {
            engine_toast(e, "CONTAINER EMPTY");
            return;
        }
        if (rf->flags & FNV2_REFF_OWNED) {
            e->stats.karma -= 5;
            engine_toast(e, "KARMA LOST (STOLEN ITEM)");
        } else {
            engine_toast(e, "LOOTED +12 CAPS");
        }
        world_mem_set_flag(&e->world_mem, rf->form_id, 0x02u);
        e->stats.caps += 12;
        audio_play_sfx(3);
    }
}

/* Edge-triggered directional navigation across menus (prevents 30Hz runaway cursor!) */
static void poll_menu_edges(const EngineV2 *e, int *up, int *dn, int *lt, int *rt) {
    static int s_up = 0, s_dn = 0, s_lt = 0, s_rt = 0;
    int nu = (e->actions.cam_pitch > 0.5f || e->actions.move_z > 0.6f) ? 1 : 0;
    int nd = (e->actions.cam_pitch < -0.5f || e->actions.move_z < -0.6f) ? 1 : 0;
    int nl = (e->actions.cam_yaw < -0.5f || e->actions.move_x < -0.6f) ? 1 : 0;
    int nr = (e->actions.cam_yaw > 0.5f || e->actions.move_x > 0.6f) ? 1 : 0;
    *up = (nu && !s_up); *dn = (nd && !s_dn);
    *lt = (nl && !s_lt); *rt = (nr && !s_rt);
    s_up = nu; s_dn = nd; s_lt = nl; s_rt = nr;
}

void gameplay_step(EngineV2 *e, float dt) {
    if (!e) return;
    int m_up = 0, m_dn = 0, m_lt = 0, m_rt = 0;
    poll_menu_edges(e, &m_up, &m_dn, &m_lt, &m_rt);

    if (e->weapon.fire_cooldown > 0.0f) e->weapon.fire_cooldown -= dt;
    if (e->weapon.reload_timer > 0.0f) {
        e->weapon.reload_timer -= dt;
        if (e->weapon.reload_timer <= 0.0f) {
            uint16_t need = (uint16_t)(e->weapon.mag_max - e->weapon.mag_cur);
            uint16_t take = need < e->weapon.reserve_ammo ? need : e->weapon.reserve_ammo;
            e->weapon.mag_cur = (uint16_t)(e->weapon.mag_cur + take);
            e->weapon.reserve_ammo = (uint16_t)(e->weapon.reserve_ammo - take);
        }
    }

    if (e->mode == MODE_PLAY) {
        /* Death handling: never allow zombie 0-HP play (#8) */
        if (e->stats.hp <= 0.0f) {
            if (save_v2_read(e, 0) == 0 && e->stats.hp > 0.0f) {
                world_enter_cell(e, e->current_cell_id, e->player_pos, e->player_yaw);
                engine_toast(e, "YOU DIED - LOADED AUTOSAVE");
            } else {
                e->stats.hp = e->stats.max_hp > 0.0f ? e->stats.max_hp : 100.0f;
                e->mode = MODE_TITLE;
                engine_toast(e, "YOU DIED - RETURNED TO TITLE");
            }
            return;
        }
        if ((e->stats.implant_mask & (1u << FNV2_IMPLANT_MONOCYTE)) && e->stats.hp < e->stats.max_hp) {
            e->stats.hp += 0.5f * dt;
            if (e->stats.hp > e->stats.max_hp) e->stats.hp = e->stats.max_hp;
        }
        if (e->stats.ap < e->stats.max_ap) {
            e->stats.ap += 8.5f * dt;
            if (e->stats.ap > e->stats.max_ap) e->stats.ap = e->stats.max_ap;
        }
        if (e->actions.pause)    { e->menu_cursor = 0; e->mode = MODE_PAUSE; return; }
        if (e->actions.pipboy)   { e->mode = MODE_PIPBOY; return; }
        if (e->actions.wait_btn) { e->wait_hours = 6; e->mode = MODE_WAIT_MENU; return; }
        if (e->actions.vats_pressed) { gameplay_vats_toggle(e); return; }
        if (e->actions.fire)     gameplay_fire_weapon(e);
        if (e->actions.reload && e->weapon.reload_timer <= 0.0f && e->weapon.mag_cur < e->weapon.mag_max) {
            e->weapon.reload_timer = fnv2_has_perk(&e->stats, FNV2_PERK_RAPID_RELOAD) ? 0.9f : 1.3f;
        }
        if (e->actions.interact) gameplay_interact(e);
        return;
    }

    if (e->mode == MODE_TITLE) {
        if (m_up) e->menu_cursor = (e->menu_cursor + 3) % 4;
        if (m_dn) e->menu_cursor = (e->menu_cursor + 1) % 4;
        if (e->actions.interact || e->actions.pause) {
            int sel = e->actions.pause ? 0 : (e->menu_cursor % 4);
            if (sel == 0) {
                gameplay_init(e); world_init(e);
                media_play_cutscene(e, "FNV_Intro");
            } else if (sel == 1) {
                if (save_v2_read(e, 1) == 0 || save_v2_read(e, 0) == 0) {
                    world_enter_cell(e, e->current_cell_id, e->player_pos, e->player_yaw);
                    e->mode = MODE_PLAY;
                } else { engine_toast(e, "NO SAVED GAME FOUND"); e->mode = MODE_CHARGEN; }
            } else if (sel == 2) {
                e->menu_cursor = 3; e->mode = MODE_PAUSE; /* Open Controls & Config! */
            } else {
                e->exit_requested = 1;
            }
        }
        return;
    }

    if (e->mode == MODE_CHARGEN) {
        if (m_up) e->menu_cursor = (e->menu_cursor + 6) % 7;
        if (m_dn) e->menu_cursor = (e->menu_cursor + 1) % 7;
        int idx = e->menu_cursor % 7;
        int sum = 0; for (int i = 0; i < 7; i++) sum += e->stats.special[i];
        if (m_lt && e->stats.special[idx] > 1u) e->stats.special[idx]--;
        if (m_rt && e->stats.special[idx] < 10u && sum < 40) e->stats.special[idx]++;
        if (e->actions.interact || e->actions.pause) {
            gameplay_chargen_apply(e);
            e->mode = MODE_PLAY;
            engine_toast(e, "WELCOME TO GOODSPRINGS, COURIER");
        }
        return;
    }

    if (e->mode == MODE_VATS) {
        if (m_up) e->vats.selected_limb = (uint8_t)((e->vats.selected_limb + 4u) % 5u);
        if (m_dn) e->vats.selected_limb = (uint8_t)((e->vats.selected_limb + 1u) % 5u);
        if (e->actions.interact) gameplay_vats_queue_limb(e, e->vats.selected_limb);
        if (e->actions.fire_pressed || e->actions.pause) gameplay_vats_execute(e);
        if (e->actions.vats_pressed || e->actions.crouch) { e->vats.active = 0; e->mode = MODE_PLAY; }
        return;
    }

    if (e->mode == MODE_DIALOGUE) {
        if (m_up && e->dialogue.opt_count > 0) e->dialogue.selected = (e->dialogue.selected + e->dialogue.opt_count - 1) % e->dialogue.opt_count;
        if (m_dn && e->dialogue.opt_count > 0) e->dialogue.selected = (e->dialogue.selected + 1) % e->dialogue.opt_count;
        if (e->actions.interact) gameplay_dialogue_choose(e, e->dialogue.selected);
        if (e->actions.crouch)   { e->dialogue.open = 0; e->mode = MODE_PLAY; }
        return;
    }

    if (e->mode == MODE_PIPBOY) {
        if (e->actions.pipboy || e->actions.crouch) { e->mode = MODE_PLAY; return; }
        if (e->actions.vats_pressed) { e->pipboy_tab = (e->pipboy_tab + 2) % 3; e->pipboy_cursor = 0; }
        if (e->actions.fire_pressed) { e->pipboy_tab = (e->pipboy_tab + 1) % 3; e->pipboy_cursor = 0; }
        if (m_up && e->pipboy_cursor > 0) e->pipboy_cursor--;
        if (m_dn) e->pipboy_cursor++;
        if (e->pipboy_tab == 1 && e->actions.interact) {
            if (e->stats.stimpaks > 0u && e->stats.hp < e->stats.max_hp) {
                e->stats.stimpaks--; e->stats.hp += 45.0f;
                if (e->stats.hp > e->stats.max_hp) e->stats.hp = e->stats.max_hp;
                engine_toast(e, "STIMPAK APPLIED (+45 HP)");
            } else if (e->pipboy_cursor < (int)e->inv.count) {
                e->weapon.ammo_subtype = (uint8_t)((e->weapon.ammo_subtype + 1u) % FNV2_AMMO_COUNT);
                e->stats.ammo_subtype = e->weapon.ammo_subtype;
                engine_toast(e, "CYCLED AMMO SUBTYPE");
            }
        } else if (e->pipboy_tab == 2) {
            if (m_rt) { e->pipboy_sub = (e->pipboy_sub + 1) % 4; e->pipboy_cursor = 0; }
            if (m_lt) { e->pipboy_sub = (e->pipboy_sub + 3) % 4; e->pipboy_cursor = 0; }
            if (e->pipboy_sub == 3 && e->actions.interact) {
                audio_set_radio_station(e, (uint8_t)((e->radio_station + 1u) % RADIO_COUNT));
            } else if (e->pipboy_sub == 1 && e->actions.interact && e->marker_count > 0u) {
                uint32_t mi = (uint32_t)e->pipboy_cursor % e->marker_count;
                if (world_enter_cell(e, e->markers[mi].cell_form_id, e->markers[mi].pos, 0.0f) == 0) {
                    world_advance_time(e, 2.0f);
                    engine_toast(e, e->markers[mi].name);
                    e->mode = MODE_PLAY;
                }
            }
        }
        return;
    }

    if (e->mode == MODE_PAUSE) {
        if (m_up) e->menu_cursor = (e->menu_cursor + 6) % 7;
        if (m_dn) e->menu_cursor = (e->menu_cursor + 1) % 7;
        if (e->actions.crouch || e->actions.pause) { e->mode = MODE_PLAY; return; }
        if (e->actions.interact) {
            int row = e->menu_cursor % 7;
            if (row == 0) e->mode = MODE_PLAY;
            else if (row == 1) { if (save_v2_write(e, 1) == 0) engine_toast(e, "SAVED TO SLOT 1"); e->mode = MODE_PLAY; }
            else if (row == 2) { if (save_v2_read(e, 1) == 0) { world_enter_cell(e, e->current_cell_id, e->player_pos, e->player_yaw); engine_toast(e, "LOADED SLOT 1"); } e->mode = MODE_PLAY; }
            else if (row == 3) { e->cfg.control_preset = (uint8_t)((e->cfg.control_preset + 1u) % 3u); }
            else if (row == 4) { e->cfg.cpu_222 ^= 1u; edram_me_apply_clock(e->cfg.cpu_222); }
            else if (row == 5) {
                e->cfg.edram_4mb_prx ^= 1u;
                e->pending_restart_edram = 1;
                char cfgp[300]; snprintf(cfgp, sizeof(cfgp), "%.255s/fnv_psp.cfg", e->vfs.base_dir[0] ? e->vfs.base_dir : ".");
                config_save(&e->cfg, cfgp);
                engine_toast(e, "EDRAM SETTING SAVED (RESTART REQ)");
            } else { e->mode = MODE_TITLE; }
        }
        return;
    }

    if (e->mode == MODE_COMP_WHEEL) {
        if (m_up) e->menu_cursor = (e->menu_cursor + 7) % 8;
        if (m_dn) e->menu_cursor = (e->menu_cursor + 1) % 8;
        if (e->actions.interact) {
            int sl = e->menu_cursor % 8;
            if (sl < 5) gameplay_companion_wheel(e, sl);
            e->mode = MODE_PLAY;
        } else if (e->actions.crouch) e->mode = MODE_PLAY;
        return;
    }

    if (e->mode == MODE_WAIT_MENU) {
        if (m_lt && e->wait_hours > 1) e->wait_hours--;
        if (m_rt && e->wait_hours < 24) e->wait_hours++;
        if (e->actions.interact) { world_advance_time(e, (float)(e->wait_hours > 0 ? e->wait_hours : 1)); e->mode = MODE_PLAY; }
        if (e->actions.crouch)   { e->mode = MODE_PLAY; }
        return;
    }

    if (e->mode == MODE_MINIGAME) {
        if (m_lt) gameplay_minigame_input(e, -1);
        else if (m_rt) gameplay_minigame_input(e, -2);
        else if (e->actions.interact) gameplay_minigame_input(e, 1);
        else if (e->actions.reload)   gameplay_minigame_input(e, 2);
        else if (e->actions.crouch)   gameplay_minigame_input(e, 0);
        return;
    }

    if (e->mode == MODE_ENDING) {
        if (e->actions.interact || e->actions.pause) e->mode = MODE_TITLE;
    }
}
