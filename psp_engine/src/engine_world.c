#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

float engine_dist3(Vec3 a, Vec3 b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

float engine_wrap_angle(float a) {
    const float pi = 3.14159265f;
    while (a > pi) a -= 2.0f * pi;
    while (a < -pi) a += 2.0f * pi;
    return a;
}

static void add_prop(EngineState *s, float x, float y, float z,
                     float sx, float sy, float sz, float yaw,
                     uint32_t abgr, int kind, const char *label) {
    if (s->prop_count >= MAX_PROPS) return;
    WorldProp *p = &s->props[s->prop_count++];
    memset(p, 0, sizeof(*p));
    p->pos.x = x; p->pos.y = y; p->pos.z = z;
    p->scale.x = sx; p->scale.y = sy; p->scale.z = sz;
    p->yaw = yaw;
    p->color = abgr;
    p->kind = kind;
    p->model_idx = -1;
    if (label) snprintf(p->label, sizeof(p->label), "%s", label);
}

static void add_actor(EngineState *s, const char *name, int hostile, int vendor, int doctor,
                      float x, float z, int hp, int dt, float dr, int level) {
    if (s->enemy_count >= MAX_ENEMIES) return;
    ActorEntity *e = &s->enemies[s->enemy_count++];
    memset(e, 0, sizeof(*e));
    e->active = 1;
    e->is_hostile = hostile;
    e->is_vendor = vendor;
    e->is_doctor = doctor;
    snprintf(e->name, sizeof(e->name), "%s", name);
    e->pos.x = x; e->pos.y = 0.0f; e->pos.z = z;
    e->home_x = x; e->home_z = z;
    e->patrol_angle = (float)s->enemy_count * 1.1f;
    e->attack_cooldown = 1.6f + (float)s->enemy_count * 0.4f;
    e->stats.hp = hp;
    e->stats.hp_max = hp;
    e->stats.dt = dt;
    e->stats.dr = dr;
    e->stats.level = level;
    fnv_limbs_init(&e->stats);
}

static void add_weapon(EngineState *s, uint32_t form_id, const char *name, const char *ammo_name,
                       int dmg, int ap, int clip, float range, float interval, int crit) {
    if (s->weapon_count >= MAX_WEAPONS) return;
    FnvWeaponDef *w = &s->weapons[s->weapon_count++];
    memset(w, 0, sizeof(*w));
    w->form_id = form_id;
    snprintf(w->name, sizeof(w->name), "%s", name);
    snprintf(w->ammo_name, sizeof(w->ammo_name), "%s", ammo_name);
    w->base_damage = dmg;
    w->ap_cost = ap;
    w->clip_size = clip;
    w->range_units = range;
    w->fire_interval_sec = interval;
    w->spread_deg = 2.0f;
    w->crit_bonus_pct = crit;
    w->condition = 88.0f;
}

static void build_goodsprings_exterior(EngineState *s) {
    s->prop_count = 0;
    s->enemy_count = 0;
    s->in_interior = 0;

    /* Prospector Saloon + interactive front door (kind == 6) */
    add_prop(s, -9.5f, 0.0f, -9.0f,  7.0f, 3.8f, 5.2f, 0.08f, 0xFF426A99u, 0, "PROSPECTOR SALOON");
    add_prop(s, -6.0f, 0.0f, -6.2f,  1.2f, 2.2f, 0.35f, 0.08f, 0xFF284870u, 6, "PROSPECTOR SALOON");

    /* General Store + Chet */
    add_prop(s,  9.5f, 0.0f, -10.5f, 6.2f, 3.2f, 4.8f, -0.06f, 0xFF4D6B8Au, 0, "GENERAL STORE");
    add_prop(s,  0.0f, 0.0f, -18.0f, 2.2f, 6.8f, 2.2f, 0.0f,   0xFF5C6C7Eu, 1, "WATER TOWER");
    add_prop(s, -13.0f, 0.0f, 3.5f,  2.8f, 1.4f, 2.4f, 0.4f,   0xFF516375u, 2, NULL);
    add_prop(s,  14.0f, 0.0f, 4.0f,  3.0f, 1.6f, 2.2f, -0.3f,  0xFF54687Du, 2, NULL);
    add_prop(s, -5.0f, 0.0f, 1.5f,   0.45f, 2.2f, 0.45f, 0.0f, 0xFF3E6F45u, 3, NULL);
    add_prop(s,  6.2f, 0.0f, -2.5f,  0.45f, 2.0f, 0.45f, 0.3f, 0xFF3B6B42u, 3, NULL);
    add_prop(s, -15.5f, 0.0f, -4.0f, 0.45f, 2.4f, 0.45f, 0.0f, 0xFF3E6F45u, 3, NULL);
    add_prop(s,  4.5f, 0.0f, -15.0f, 3.6f, 2.2f, 0.28f, -0.25f, 0xFF425468u, 4, NULL);
    add_prop(s, -2.5f, 0.0f, -4.5f,  1.1f, 0.9f, 1.1f, 0.1f,   0xFF3C5C7Du, 5, "SUPPLY CRATE");
    add_prop(s,  2.8f, 0.0f, -6.2f,  1.1f, 0.9f, 1.1f, -0.2f,  0xFF3C5C7Du, 5, "AMMO BOX");

    /* Hostiles + Iconic Goodsprings Friendly Cast */
    add_actor(s, "POWDER GANGER", 1, 0, 0, -4.0f, -6.5f,  65, 2, 0.05f, 2);
    add_actor(s, "RAID SCOUT",    1, 0, 0,  3.8f, -7.8f,  55, 1, 0.05f, 2);
    add_actor(s, "FIEND LOOKOUT", 1, 0, 0,  0.5f, -12.2f, 75, 4, 0.08f, 3);
    add_actor(s, "VICTOR",        0, 0, 0, -2.2f,  4.5f, 220, 12, 0.20f, 5);
    add_actor(s, "SUNNY SMILES",  0, 0, 0, -4.5f, -3.5f, 140, 4, 0.10f, 4);
    add_actor(s, "CHET (STORE)",  0, 1, 0,  5.5f, -5.0f, 110, 2, 0.05f, 3);

    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
}

static void build_saloon_interior(EngineState *s, const char *interior_name) {
    s->prop_count = 0;
    s->enemy_count = 0;
    s->in_interior = 1;
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%s",
             interior_name && interior_name[0] ? interior_name : "Prospector Saloon");

    /* Interior walls, wooden bar counter, tables, supply box & exit door */
    add_prop(s,  0.0f, 0.0f, -9.5f, 16.0f, 4.0f, 0.8f, 0.0f, 0xFF283E5Au, 0, "BACK WALL");
    add_prop(s, -8.0f, 0.0f, -2.0f,  0.8f, 4.0f, 15.0f, 0.0f, 0xFF283E5Au, 0, "WEST WALL");
    add_prop(s,  8.0f, 0.0f, -2.0f,  0.8f, 4.0f, 15.0f, 0.0f, 0xFF283E5Au, 0, "EAST WALL");
    add_prop(s,  0.0f, 0.0f, -5.5f,  7.0f, 1.1f, 1.0f, 0.0f, 0xFF2B4B72u, 0, "SALOON BAR");
    add_prop(s, -4.2f, 0.0f, -1.5f,  1.6f, 0.9f, 1.6f, 0.0f, 0xFF345276u, 0, "TABLE");
    add_prop(s,  4.2f, 0.0f, -1.5f,  1.6f, 0.9f, 1.6f, 0.0f, 0xFF345276u, 0, "TABLE");
    add_prop(s,  5.5f, 0.0f, -7.0f,  1.0f, 0.9f, 1.0f, 0.1f, 0xFF3C5C7Du, 5, "SALOON FOOTLOCKER");
    add_prop(s,  0.0f, 0.0f,  5.2f,  1.4f, 2.3f, 0.35f, 0.0f, 0xFF284870u, 6, "MOJAVE WASTELAND");

    /* Inside Saloon: Trudy (Barter) and Doc Mitchell (Doctor / Medical Care) */
    add_actor(s, "TRUDY (BAR)",  0, 1, 0,  0.0f, -6.8f, 130, 3, 0.05f, 4);
    add_actor(s, "DOC MITCHELL", 0, 0, 1, -4.5f, -5.5f, 160, 4, 0.05f, 6);

    s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 3.2f;
    s->cam_yaw = 0.0f;
    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
}

void engine_enter_interior(EngineState *s, const char *interior_name) {
    audio_play_sfx(SFX_DOOR);
    build_saloon_interior(s, interior_name);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ENTERED: %.24s", s->manifest.active_cell);
    s->vats.banner_timer = 1.4f;
}

void engine_exit_to_exterior(EngineState *s) {
    audio_play_sfx(SFX_DOOR);
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "Goodsprings");
    build_goodsprings_exterior(s);
    if (s->cell_ref_count > 0) assets_populate_cell_from_pref(s, s->active_cell_id);
    s->player_pos.x = -5.0f; s->player_pos.y = 0.0f; s->player_pos.z = -3.8f;
    s->cam_yaw = 3.14f;
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "EXITED TO GOODSPRINGS");
    s->vats.banner_timer = 1.4f;
}

void engine_init_defaults(EngineState *s) {
    memset(s, 0, sizeof(*s));
    s->running = 1;
    s->mode = MODE_TITLE;
    s->player_grounded = 1;
    s->enemy_prompt_idx = -1;
    snprintf(s->save_path, sizeof(s->save_path), "ms0:/PSP/GAME/FNVPSP/saves/slot0.fnvsav");
    engine_input_poll_defaults(&s->cfg);

    /* Player stats (Courier 6 starter profile) */
    s->player_stats.special[0] = 6; /* S */
    s->player_stats.special[1] = 7; /* P */
    s->player_stats.special[2] = 6; /* E */
    s->player_stats.special[3] = 5; /* C */
    s->player_stats.special[4] = 6; /* I */
    s->player_stats.special[5] = 7; /* A */
    s->player_stats.special[6] = 6; /* L */
    s->player_stats.guns_skill = 48;
    s->player_stats.medicine_skill = 35;
    s->player_stats.speech_skill = 30;
    s->player_stats.barter_skill = 25;
    s->player_stats.science_skill = 20;
    s->player_stats.repair_skill = 30;
    s->player_stats.level = 1;
    s->player_stats.xp = 0;
    s->player_stats.caps = 120;
    s->player_stats.rads = 0;
    s->player_stats.dt = 4;
    s->player_stats.dr = 0.10f;
    fnv_limbs_init(&s->player_stats);
    s->player_stats.hp_max = fnv_calc_max_hp(&s->player_stats);
    s->player_stats.hp = s->player_stats.hp_max;
    s->player_stats.ap_max = fnv_calc_max_ap(&s->player_stats);
    s->player_stats.ap = s->player_stats.ap_max;

    fnv_inv_init(&s->inventory, &s->player_stats);
    FnvInventoryItem item;
    memset(&item, 0, sizeof(item));
    item.form_id = 0x00015169u; snprintf(item.name, sizeof(item.name), "STIMPAK");
    item.kind = FNV_ITEM_AID; item.quantity = 3; item.weight = 0.0f; item.value = 50;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "RADAWAY");
    item.kind = FNV_ITEM_AID; item.quantity = 2; item.weight = 0.5f; item.value = 40;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "DOCTOR'S BAG");
    item.kind = FNV_ITEM_AID; item.quantity = 1; item.weight = 1.0f; item.value = 65;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "9MM ROUNDS");
    item.kind = FNV_ITEM_AMMO; item.quantity = 52; item.weight = 0.02f; item.value = 2;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "5.56MM ROUNDS");
    item.kind = FNV_ITEM_AMMO; item.quantity = 20; item.weight = 0.03f; item.value = 3;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "20 GAUGE SHELL");
    item.kind = FNV_ITEM_AMMO; item.quantity = 12; item.weight = 0.05f; item.value = 3;
    fnv_inv_add(&s->inventory, &item);

    add_weapon(s, 0x000E3778u, "9MM PISTOL",      "9MM ROUNDS",     18, 17, 13, 34.0f, 0.22f,  8);
    add_weapon(s, 0x0000434Du, "VARMINT RIFLE",   "5.56MM ROUNDS",  24, 22,  5, 48.0f, 0.48f, 12);
    add_weapon(s, 0x00004322u, "CARAVAN SHOTGUN", "20 GAUGE SHELL", 38, 28,  2, 18.0f, 0.36f,  6);
    s->active_weapon_idx = 0;
    s->weapon = s->weapons[0];
    s->player_ammo = s->weapon.clip_size;

    s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 8.0f;
    s->player_yaw = 0.0f;
    s->cam_yaw = 0.0f;
    s->cam_pitch = 0.16f;
    s->cam_dist = 4.6f;

    snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "Mojave Wasteland");
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "Goodsprings");
    quest_init_defaults(s);
    dialogue_init(s);
    assets_populate_travel_defaults(s);
    build_goodsprings_exterior(s);
    s->has_save_slot = save_slot_exists(s->save_path);
}

void engine_swap_weapon(EngineState *s) {
    if (s->weapon_count <= 1) return;
    s->weapons[s->active_weapon_idx] = s->weapon;
    s->active_weapon_idx = (s->active_weapon_idx + 1) % s->weapon_count;
    s->weapon = s->weapons[s->active_weapon_idx];
    int avail = fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name);
    s->player_ammo = (avail >= s->weapon.clip_size) ? s->weapon.clip_size : avail;
    if (s->player_ammo == 0) s->player_ammo = s->weapon.clip_size; /* chambered starter rounds */
    s->reload_timer = 0.0f;
    audio_play_sfx(SFX_UI_TICK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "EQUIPPED: %s", s->weapon.name);
    s->vats.banner_timer = 0.9f;
}

int engine_use_stimpak(EngineState *s) {
    if (s->player_stats.hp >= s->player_stats.hp_max) return 0;
    int idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "STIMPAK");
    if (idx < 0) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "NO STIMPAKS LEFT");
        s->vats.banner_timer = 0.9f;
        return 0;
    }
    fnv_inv_consume(&s->inventory, idx, 1);
    int heal = fnv_calc_stimpak_heal(&s->player_stats);
    s->player_stats.hp += heal;
    if (s->player_stats.hp > s->player_stats.hp_max) s->player_stats.hp = s->player_stats.hp_max;
    s->stimpaks_used++;
    audio_play_sfx(SFX_STIMPAK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "STIMPAK +%d HP", heal);
    s->vats.banner_timer = 1.0f;
    return 1;
}

int engine_use_radaway(EngineState *s) {
    if (s->player_stats.rads <= 0) return 0;
    int idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "RADAWAY");
    if (idx < 0) return 0;
    fnv_inv_consume(&s->inventory, idx, 1);
    int clean = fnv_calc_radaway_cleanse(&s->player_stats);
    s->player_stats.rads -= clean;
    if (s->player_stats.rads < 0) s->player_stats.rads = 0;
    audio_play_sfx(SFX_STIMPAK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "RADAWAY -%d RAD", clean);
    s->vats.banner_timer = 1.1f;
    return 1;
}

int engine_use_doctors_bag(EngineState *s) {
    int idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "DOCTOR'S BAG");
    if (idx < 0) return 0;
    fnv_inv_consume(&s->inventory, idx, 1);
    fnv_heal_all_limbs(&s->player_stats);
    audio_play_sfx(SFX_STIMPAK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ALL LIMBS RESTORED (100%%)");
    s->vats.banner_timer = 1.2f;
    return 1;
}

int engine_repair_active_weapon(EngineState *s) {
    if (s->weapon.condition >= 99.5f) return 0;
    int cost = 15;
    if (s->player_stats.caps < cost) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "REPAIR NEEDS %d CAPS", cost);
        s->vats.banner_timer = 1.0f;
        return 0;
    }
    s->player_stats.caps -= cost;
    float gain = 18.0f + (float)s->player_stats.repair_skill * 0.45f;
    s->weapon.condition += gain;
    if (s->weapon.condition > 100.0f) s->weapon.condition = 100.0f;
    s->weapons[s->active_weapon_idx].condition = s->weapon.condition;
    audio_play_sfx(SFX_RELOAD);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "REPAIRED %s (%.0f%%)", s->weapon.name, s->weapon.condition);
    s->vats.banner_timer = 1.1f;
    return 1;
}

int engine_try_interact(EngineState *s) {
    /* 1. Interactive Doors (Exterior <-> Interior cell transition) */
    for (int i = 0; i < s->prop_count; i++) {
        WorldProp *p = &s->props[i];
        if (p->kind != 6) continue;
        if (engine_dist3(s->player_pos, p->pos) <= 2.6f) {
            if (s->in_interior) engine_exit_to_exterior(s);
            else engine_enter_interior(s, p->label);
            return 1;
        }
    }
    /* 2. Friendly NPCs (Victor, Doc Mitchell, Chet, Trudy, Sunny Smiles) */
    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active || e->is_hostile || e->dying) continue;
        if (engine_dist3(s->player_pos, e->pos) <= 3.2f) {
            dialogue_open_for_actor(s, i);
            return 1;
        }
    }
    /* 3. Lootable Supply Crates */
    for (int i = 0; i < s->prop_count; i++) {
        WorldProp *p = &s->props[i];
        if (p->kind != 5 || p->looted) continue;
        if (engine_dist3(s->player_pos, p->pos) <= 2.5f) {
            p->looted = 1;
            quest_on_looted_crate(s);
            return 1;
        }
    }
    /* 4. Fallen Enemy Corpses */
    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->dying || e->looted) continue;
        if (engine_dist3(s->player_pos, e->pos) <= 2.5f) {
            e->looted = 1;
            s->player_stats.caps += 22;
            FnvInventoryItem ammo;
            memset(&ammo, 0, sizeof(ammo));
            snprintf(ammo.name, sizeof(ammo.name), "9MM ROUNDS");
            ammo.kind = FNV_ITEM_AMMO; ammo.quantity = 12; ammo.weight = 0.02f; ammo.value = 2;
            fnv_inv_add(&s->inventory, &ammo);
            audio_play_sfx(SFX_UI_TICK);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LOOTED +12 9MM +22 CAPS");
            s->vats.banner_timer = 1.2f;
            return 1;
        }
    }
    return 0;
}

int engine_travel_to_cell(EngineState *s, int travel_idx) {
    if (travel_idx < 0 || travel_idx >= s->travel_cell_count) return -1;
    s->active_travel_idx = travel_idx;
    FastTravelCell *tc = &s->travel_cells[travel_idx];
    s->active_cell_id = tc->form_id;
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%s", tc->name);
    snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "%s", tc->world_name);
    build_goodsprings_exterior(s);
    assets_populate_cell_from_pref(s, tc->form_id);
    assets_apply_cell_atmosphere(s, tc->world_name, tc->name);

    s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 8.0f;
    s->cam_yaw = 0.0f;
    s->pipboy_open = 0;
    audio_play_sfx(SFX_DOOR);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "FAST TRAVELED: %.22s", tc->name);
    s->vats.banner_timer = 1.6f;
    return 0;
}

static const char *read_ptxt_string(const uint8_t *blob, const uint32_t *offsets,
                                    uint32_t count, uint32_t blob_size, uint32_t id) {
    if (!blob || !offsets || id >= count) return NULL;
    uint32_t off = offsets[id];
    if (off >= blob_size) return NULL;
    return (const char *)(blob + off);
}

int engine_load_data_assets(EngineState *s, const char *data_dir) {
    snprintf(s->data_dir, sizeof(s->data_dir), "%s", data_dir);

    char path[512];
    snprintf(path, sizeof(path), "%s/psp_controls.cfg", data_dir);
    engine_input_load_config(&s->cfg, path);

    uint32_t str_count = 0, str_blob_sz = 0;
    uint32_t *str_offsets = NULL;
    uint8_t *str_blob = NULL;

    snprintf(path, sizeof(path), "%s/strings.ptxt", data_dir);
    FILE *ft = fopen(path, "rb");
    if (ft) {
        FnvPspPtxtHeader th;
        if (fread(&th, 1, sizeof(th), ft) == sizeof(th) &&
            th.magic == FNVPSP_MAGIC_PTXT && th.version == FNVPSP_FMT_VERSION &&
            th.string_count <= 400000u && th.blob_size <= 16u * 1024u * 1024u) {
            str_count = th.string_count;
            str_blob_sz = th.blob_size;
            if (str_count > 0) {
                str_offsets = (uint32_t *)malloc(str_count * sizeof(uint32_t));
                if (str_offsets) fread(str_offsets, sizeof(uint32_t), str_count, ft);
            }
            if (str_blob_sz > 0) {
                str_blob = (uint8_t *)malloc(str_blob_sz + 1);
                if (str_blob) {
                    fread(str_blob, 1, str_blob_sz, ft);
                    str_blob[str_blob_sz] = '\0';
                }
            }
            s->manifest.string_count = str_count;
        }
        fclose(ft);
    }

    snprintf(path, sizeof(path), "%s/world_index.pidx", data_dir);
    FILE *fi = fopen(path, "rb");
    if (fi) {
        FnvPspPidxHeader h;
        if (fread(&h, 1, sizeof(h), fi) == sizeof(h) &&
            h.magic == FNVPSP_MAGIC_PIDX && h.version == FNVPSP_FMT_VERSION) {
            s->manifest.loaded_from_disk = 1;
            s->manifest.dlc_mask = h.dlc_mask;
            s->manifest.plugin_count = h.plugin_count;
            s->manifest.cell_count = h.cell_count;
            s->manifest.npc_count = h.npc_count;
            s->manifest.weap_count = h.weap_count;
            s->manifest.quest_count = h.quest_count;

            if (h.plugin_count > 0) fseek(fi, (long)(h.plugin_count * sizeof(FnvPspPidxPlugin)), SEEK_CUR);

            if (h.cell_count > 0) {
                s->travel_cell_count = 0;
                for (uint32_t ci = 0; ci < h.cell_count; ci++) {
                    FnvPspPidxCell c;
                    if (fread(&c, 1, sizeof(c), fi) != sizeof(c)) break;
                    const char *cn = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, c.name_str_id);
                    if (ci == 0 && cn && cn[0]) {
                        s->active_cell_id = c.form_id;
                        snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%s", cn);
                    }
                    if (s->travel_cell_count < MAX_FAST_CELLS && cn && cn[0]) {
                        FastTravelCell *tc = &s->travel_cells[s->travel_cell_count++];
                        memset(tc, 0, sizeof(*tc));
                        tc->form_id = c.form_id;
                        tc->world_form_id = c.world_form_id;
                        snprintf(tc->name, sizeof(tc->name), "%s", cn);
                        snprintf(tc->world_name, sizeof(tc->world_name), "Mojave / DLC");
                        tc->grid_x = c.grid_x;
                        tc->grid_y = c.grid_y;
                        tc->refr_count = c.refr_count;
                        tc->is_interior = (c.flags & FNVPSP_CELL_FLAG_INTERIOR) ? 1 : 0;
                    }
                }
            }

            uint32_t to_read = (h.entity_count > 256u) ? 256u : h.entity_count;
            for (uint32_t i = 0; i < to_read; i++) {
                FnvPspPidxEntity e;
                if (fread(&e, 1, sizeof(e), fi) != sizeof(e)) break;
                const char *en = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, e.name_str_id);
                if (memcmp(e.rec_type, "WRLD", 4) == 0 && en && en[0]) {
                    if (i < 4) snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "%s", en);
                    for (int ti = 0; ti < s->travel_cell_count; ti++) {
                        if (s->travel_cells[ti].world_form_id == e.form_id) {
                            snprintf(s->travel_cells[ti].world_name, 28, "%s", en);
                        }
                    }
                } else if (memcmp(e.rec_type, "QUST", 4) == 0 && en && en[0]) {
                    if (s->manifest.quest_title_count < MAX_LOADED_QUESTS) {
                        uint32_t qi = s->manifest.quest_title_count;
                        snprintf(s->manifest.quest_titles[qi], 40, "%s", en);
                        FnvQuestState *q = &s->quests[qi];
                        q->form_id = e.form_id;
                        snprintf(q->title, sizeof(q->title), "%s", en);
                        snprintf(q->objective, sizeof(q->objective), "Clear Powder Gangers (0/3)");
                        q->stage = 10;
                        q->total_stages = (uint16_t)(e.metric_a > 0 ? e.metric_a : 2);
                        q->active = (qi == 0) ? 1 : 0;
                        q->completed = 0;
                        s->manifest.quest_title_count++;
                        s->quest_count = (int)s->manifest.quest_title_count;
                    }
                } else if (memcmp(e.rec_type, "WEAP", 4) == 0 && en && en[0] && e.metric_a > 0) {
                    int dup = 0;
                    for (int wi = 0; wi < s->weapon_count; wi++) {
                        if (strcasecmp(s->weapons[wi].name, en) == 0) { dup = 1; break; }
                    }
                    if (!dup) add_weapon(s, e.form_id, en, "9MM ROUNDS", e.metric_a, 18, 12, 34.0f, 0.28f, 8);
                }
            }
            if (s->quest_count > 0) quest_sync_active(s);
        }
        fclose(fi);
    }

    snprintf(path, sizeof(path), "%s/world_assets.pmap", data_dir);
    FILE *fm = fopen(path, "rb");
    if (fm) {
        FnvPspPmapHeader mh;
        if (fread(&mh, 1, sizeof(mh), fm) == sizeof(mh) &&
            mh.magic == FNVPSP_MAGIC_PMAP && mh.version == FNVPSP_FMT_VERSION) {
            s->manifest.pmap_count = mh.entry_count;
            uint32_t load_m = mh.entry_count > MAX_ASSET_MAP ? MAX_ASSET_MAP : mh.entry_count;
            s->asset_map_count = 0;
            for (uint32_t i = 0; i < load_m; i++) {
                FnvPspAssetMapEntry ent;
                if (fread(&ent, 1, sizeof(ent), fm) != sizeof(ent)) break;
                AssetMapEntryRam *dst = &s->asset_map[s->asset_map_count++];
                memset(dst, 0, sizeof(*dst));
                dst->form_id = ent.form_id;
                memcpy(dst->rec_type, ent.rec_type, 4);
                dst->stat_a = ent.stat_a;
                const char *nm = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, ent.name_str_id);
                const char *mp = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, ent.model_str_id);
                if (nm) snprintf(dst->name, sizeof(dst->name), "%s", nm);
                if (mp) snprintf(dst->model_path, sizeof(dst->model_path), "%s", mp);
            }
        }
        fclose(fm);
    }

    snprintf(path, sizeof(path), "%s/cell_refs.pref", data_dir);
    FILE *fr = fopen(path, "rb");
    if (fr) {
        FnvPspPrefHeader rh;
        if (fread(&rh, 1, sizeof(rh), fr) == sizeof(rh) &&
            rh.magic == FNVPSP_MAGIC_PREF && rh.version == FNVPSP_FMT_VERSION) {
            s->manifest.pref_ref_count = rh.ref_count;
            s->manifest.pref_door_count = rh.door_count;
            uint32_t load_n = rh.ref_count > MAX_CELL_REFS ? MAX_CELL_REFS : rh.ref_count;
            if (load_n > 0) s->cell_ref_count = (int)fread(s->cell_refs, sizeof(FnvPspCellRef), load_n, fr);
        }
        fclose(fr);
    }

    snprintf(path, sizeof(path), "%s/dialogue.pdlg", data_dir);
    dialogue_load_pdlg(s, path, str_blob, str_offsets, str_count, str_blob_sz);

    /* Populate active cell props, XTEL doors, and NPCs directly from cell_refs.pref */
    if (assets_populate_cell_from_pref(s, s->active_cell_id) == 0) {
        int fallback_m = assets_load_pmdl_cached(s, "meshes/architecture/goodsprings_saloon.pmdl");
        if (fallback_m >= 0 && s->prop_count > 0) s->props[0].model_idx = fallback_m;
    }

    snprintf(path, sizeof(path), "%s/textures/landscape/mojave_sand.ptex", data_dir);
    if (assets_load_ptex_file(path, &s->ground_tex_hdr, &s->ground_tex_data) == 0) {
        s->manifest.has_ground_ptex = 1;
#ifdef TARGET_PSP
        int tslot = engine_gfx_upload_ptex_lru("mojave_sand", &s->ground_tex_hdr, s->ground_tex_data);
        if (tslot >= 0) s->manifest.vram_tex_used_bytes += s->ground_tex_hdr.data_size;
#endif
    }

    snprintf(path, sizeof(path), "%s/meshes/characters/forward_walk.panm", data_dir);
    if (anim_load_panm(&s->walk_clip, path) == 0) {
        s->manifest.has_baked_panm = 1;
        s->manifest.panm_decoded_real_kf = (s->walk_clip.hdr.flags & 2u) ? 1 : 0;
    }

    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
    s->has_save_slot = save_slot_exists(s->save_path);
    free(str_offsets);
    free(str_blob);
    return s->manifest.loaded_from_disk ? 0 : 1;
}

void engine_free_assets(EngineState *s) {
    for (int i = 0; i < MAX_LOADED_MODELS; i++) {
        free(s->models[i].verts);
        free(s->models[i].indices);
        s->models[i].verts = NULL;
        s->models[i].indices = NULL;
        s->models[i].loaded = 0;
    }
    free(s->ground_tex_data);
    s->ground_tex_data = NULL;
    anim_free_clip(&s->walk_clip);
}

static void start_reload(EngineState *s) {
    if (s->reload_timer > 0.0f || s->player_ammo >= s->weapon.clip_size) return;
    if (fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name) <= 0) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "OUT OF %s!", s->weapon.ammo_name);
        s->vats.banner_timer = 1.0f;
        return;
    }
    float dur = fnv_has_perk(&s->player_stats, FNV_PERK_RAPID_RELOAD) ? 0.62f : 0.85f;
    s->reload_timer = dur;
    audio_play_sfx(SFX_RELOAD);
}

static void fire_hipfire_shot(EngineState *s) {
    if (s->reload_timer > 0.0f) return;
    if (s->player_ammo <= 0) { start_reload(s); return; }
    s->player_ammo--;
    s->fire_cooldown = s->weapon.fire_interval_sec;
    s->player_recoil = 1.0f;
    if (s->weapon.condition > 2.0f) {
        s->weapon.condition -= 0.45f;
        s->weapons[s->active_weapon_idx].condition = s->weapon.condition;
    }
    audio_play_sfx(SFX_GUNSHOT);

    Vec3 muzzle = { s->player_pos.x, s->player_pos.y + 1.25f, s->player_pos.z };
    Vec3 dir = { sinf(s->cam_yaw), -sinf(s->cam_pitch) * 0.5f, -cosf(s->cam_yaw) };

    int hit_idx = -1;
    float best_t = s->weapon.range_units;
    float assist_cos = 0.992f - ((float)s->cfg.aim_assist * 0.00045f);
    if (fnv_has_crippled_arm(&s->player_stats)) assist_cos += 0.008f;

    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying || !e->is_hostile || e->stats.hp <= 0) continue;
        float vx = e->pos.x - muzzle.x, vz = e->pos.z - muzzle.z;
        float dist = sqrtf(vx * vx + vz * vz);
        if (dist < 0.5f || dist > best_t) continue;
        if ((vx * dir.x + vz * dir.z) / dist >= assist_cos) {
            Vec3 chest = { e->pos.x, e->pos.y + 1.15f, e->pos.z };
            if (physics_has_los(muzzle, chest, s->props, s->prop_count)) {
                best_t = dist;
                hit_idx = i;
            }
        }
    }

    Vec3 end = { muzzle.x + dir.x * best_t, muzzle.y + dir.y * best_t, muzzle.z + dir.z * best_t };
    if (hit_idx >= 0) {
        ActorEntity *e = &s->enemies[hit_idx];
        int eff = fnv_calc_weapon_eff_damage(&s->weapon, &s->player_stats);
        int dmg = fnv_calc_damage_after_dt_dr(eff, &e->stats, FNV_PART_TORSO, 0);
        e->stats.hp -= dmg;
        e->hit_flash_timer = 0.14f;
        e->stagger_timer = 0.25f;
        s->hit_marker_timer = 0.16f;
        audio_play_sfx(SFX_HIT);
        end.x = e->pos.x; end.y = e->pos.y + 1.15f; end.z = e->pos.z;
        if (e->stats.hp <= 0) {
            e->stats.hp = 0;
            e->dying = 1;
            e->death_timer = 0.0f;
            s->score_kills++;
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "%s ELIMINATED +75XP", e->name);
            s->vats.banner_timer = 1.2f;
            quest_on_enemy_killed(s);
        }
    }

    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!s->tracers[i].active) {
            s->tracers[i].active = 1;
            s->tracers[i].a = muzzle;
            s->tracers[i].b = end;
            s->tracers[i].ttl = 0.11f;
            s->tracers[i].is_crit = 0;
            s->tracers[i].from_enemy = 0;
            break;
        }
    }
}

static void enemy_fire_at_player(EngineState *s, ActorEntity *e) {
    Vec3 from = { e->pos.x, e->pos.y + 1.25f, e->pos.z };
    Vec3 to = { s->player_pos.x, s->player_pos.y + 1.15f, s->player_pos.z };
    if (!physics_has_los(from, to, s->props, s->prop_count)) return;

    audio_play_sfx(SFX_GUNSHOT);
    /* Every ~3rd enemy shot lands on target; alternates limbs so crippled-limb care matters */
    int hit = ((s->frame_count + e->stats.level) % 3 == 0);
    if (!hit) { to.x += 0.85f; to.y += 0.25f; }
    else {
        FnvBodyPart part = (FnvBodyPart)((s->frame_count / 3) % FNV_PART_COUNT);
        rpg_damage_player(s, 8 + e->stats.level * 2, part);
    }

    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!s->tracers[i].active) {
            s->tracers[i].active = 1;
            s->tracers[i].a = from;
            s->tracers[i].b = to;
            s->tracers[i].ttl = 0.14f;
            s->tracers[i].is_crit = 0;
            s->tracers[i].from_enemy = 1;
            break;
        }
    }
}

void engine_step_simulation(EngineState *s, const InputState *in, float dt) {
    if (dt > 0.1f) dt = 0.1f;

    if (s->rep_toast_timer > 0.0f) s->rep_toast_timer -= dt;
    if (s->player_hurt_flash > 0.0f) s->player_hurt_flash -= dt;

    /* Title screen (Continue if save exists / New Game) */
    if (s->mode == MODE_TITLE) {
        s->time_sec += dt;
        s->cam_yaw = sinf(s->time_sec * 0.22f) * 0.35f;
        if (s->has_save_slot) {
            if (in->part_next || in->part_prev) {
                s->title_cursor = 1 - s->title_cursor;
                audio_play_sfx(SFX_UI_TICK);
            }
        }
        if (in->pause_pressed || in->fire_pressed || in->interact_pressed) {
            audio_play_sfx(SFX_UI_TICK);
            if (s->has_save_slot && s->title_cursor == 0) {
                if (save_read_slot(s, s->save_path) != 0) s->mode = MODE_PLAY;
            } else {
                s->mode = MODE_PLAY;
            }
        }
        goto update_camera;
    }

    if (s->levelup.active) { rpg_levelup_update(s, in); goto update_camera; }
    if (s->barter.active)  { rpg_barter_update(s, in);  goto update_camera; }
    if (s->dialogue.active) { dialogue_update(s, in, dt); goto update_camera; }

    /* Pause Menu (Resume / Save / Load / Title) */
    if (in->pause_pressed) {
        s->paused = !s->paused;
        s->pause_cursor = 0;
        audio_play_sfx(SFX_UI_TICK);
        return;
    }
    if (s->paused) {
        if (in->part_next) { s->pause_cursor = (s->pause_cursor + 1) % 4; audio_play_sfx(SFX_UI_TICK); }
        if (in->part_prev) { s->pause_cursor = (s->pause_cursor + 3) % 4; audio_play_sfx(SFX_UI_TICK); }
        if (in->fire_pressed || in->interact_pressed) {
            if (s->pause_cursor == 0) {
                s->paused = 0;
            } else if (s->pause_cursor == 1) {
                if (save_write_slot(s, s->save_path) == 0) {
                    s->has_save_slot = 1;
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "GAME SAVED TO SLOT 0");
                } else {
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "SAVE FAILED");
                }
                s->vats.banner_timer = 1.4f;
                s->paused = 0;
            } else if (s->pause_cursor == 2) {
                if (save_read_slot(s, s->save_path) != 0) {
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "NO SAVE FOUND");
                    s->vats.banner_timer = 1.2f;
                }
            } else {
                s->paused = 0;
                s->mode = MODE_TITLE;
            }
        }
        return;
    }

    if (in->pipboy_pressed && !s->vats.active) {
        if (!s->pipboy_open && (s->player_stats.pending_skill_pts > 0 || s->player_stats.pending_perk_picks > 0)) {
            rpg_open_levelup(s);
            return;
        }
        s->pipboy_open = !s->pipboy_open;
        s->pipboy_cursor = 0;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (s->pipboy_open) {
        if (in->target_next) { s->pipboy_tab = (s->pipboy_tab + 1) % 5; s->pipboy_cursor = 0; audio_play_sfx(SFX_UI_TICK); }
        if (in->target_prev) { s->pipboy_tab = (s->pipboy_tab + 4) % 5; s->pipboy_cursor = 0; audio_play_sfx(SFX_UI_TICK); }
        if (s->pipboy_tab == 0) {
            if (in->part_next) { s->pipboy_subtab = (s->pipboy_subtab + 1) % 3; audio_play_sfx(SFX_UI_TICK); }
            if (in->part_prev) { s->pipboy_subtab = (s->pipboy_subtab + 2) % 3; audio_play_sfx(SFX_UI_TICK); }
            if (in->stimpak_pressed) engine_use_stimpak(s);
            if (in->reload_pressed) engine_use_doctors_bag(s);
        } else if (s->pipboy_tab == 1) {
            if (in->stimpak_pressed) engine_use_stimpak(s);
            if (in->swap_weapon_pressed) engine_swap_weapon(s);
            if (in->reload_pressed) engine_repair_active_weapon(s);
            if (in->interact_pressed) engine_use_radaway(s);
        } else if (s->pipboy_tab == 3) {
            if (in->part_next && s->travel_cell_count > 0) { s->pipboy_cursor = (s->pipboy_cursor + 1) % s->travel_cell_count; audio_play_sfx(SFX_UI_TICK); }
            if (in->part_prev && s->travel_cell_count > 0) { s->pipboy_cursor = (s->pipboy_cursor + s->travel_cell_count - 1) % s->travel_cell_count; audio_play_sfx(SFX_UI_TICK); }
            if (in->interact_pressed || in->fire_pressed) engine_travel_to_cell(s, s->pipboy_cursor);
        } else if (s->pipboy_tab == 4) {
            if (in->part_next || in->fire_pressed || in->interact_pressed) {
                s->radio_station = (s->radio_station + 1) % 3;
                audio_play_sfx(SFX_UI_TICK);
            }
        }
        return;
    }

    s->time_sec += dt;

    if (in->vats_pressed) engine_vats_toggle(s);

    if (s->vats.active) {
        if (in->target_next) engine_vats_cycle_target(s, 1);
        if (in->target_prev) engine_vats_cycle_target(s, -1);
        if (in->part_next) engine_vats_cycle_part(s, 1);
        if (in->part_prev) engine_vats_cycle_part(s, -1);
        if (in->fire_pressed) engine_vats_queue_or_execute(s);
        if (s->vats.target_idx >= 0 && s->vats.target_idx < s->enemy_count) {
            ActorEntity *t = &s->enemies[s->vats.target_idx];
            s->cam_yaw = atan2f(t->pos.x - s->player_pos.x, -(t->pos.z - s->player_pos.z));
            s->player_yaw = s->cam_yaw;
        }
        goto update_camera;
    }

    engine_vats_update(s, dt);

    if (in->swap_weapon_pressed) engine_swap_weapon(s);
    if (in->stimpak_pressed) engine_use_stimpak(s);
    if (in->interact_pressed) engine_try_interact(s);

    s->cam_yaw = engine_wrap_angle(s->cam_yaw + in->cam_yaw_delta);
    s->cam_pitch += in->cam_pitch_delta;
    if (s->cam_pitch < -0.18f) s->cam_pitch = -0.18f;
    if (s->cam_pitch > 0.55f) s->cam_pitch = 0.55f;

    float speed = s->player_crouching ? 3.2f : 5.6f;
    if (fnv_has_crippled_leg(&s->player_stats)) speed *= 0.62f;
    float fwd_x = sinf(s->cam_yaw), fwd_z = -cosf(s->cam_yaw);
    float rgt_x = cosf(s->cam_yaw), rgt_z = sinf(s->cam_yaw);
    float mx = rgt_x * in->move_x + fwd_x * in->move_y;
    float mz = rgt_z * in->move_x + fwd_z * in->move_y;
    float mag = sqrtf(mx * mx + mz * mz);
    if (mag > 0.05f) {
        if (mag > 1.0f) { mx /= mag; mz /= mag; }
        s->player_pos.x += mx * speed * dt;
        s->player_pos.z += mz * speed * dt;
        s->player_walk_phase += dt * (s->player_crouching ? 6.0f : 10.0f) * mag;
        s->player_yaw = s->cam_yaw;
    }

    physics_step_vertical(&s->player_pos.y, &s->player_vy, &s->player_grounded, in->jump_pressed, dt);
    physics_resolve_actor_props(&s->player_pos, 0.48f, s->props, s->prop_count);

    float xlim = s->in_interior ? 7.0f : 22.0f;
    float zmin = s->in_interior ? -8.5f : -24.0f;
    float zmax = s->in_interior ? 5.6f : 20.0f;
    if (s->player_pos.x < -xlim) s->player_pos.x = -xlim;
    if (s->player_pos.x >  xlim) s->player_pos.x =  xlim;
    if (s->player_pos.z <  zmin) s->player_pos.z =  zmin;
    if (s->player_pos.z >  zmax) s->player_pos.z =  zmax;

    if (in->crouch_toggled) s->player_crouching = !s->player_crouching;
    if (in->reload_pressed) start_reload(s);
    if (s->reload_timer > 0.0f) {
        s->reload_timer -= dt;
        if (s->reload_timer <= 0.0f) {
            int need = s->weapon.clip_size - s->player_ammo;
            int loaded = fnv_inv_take_ammo(&s->inventory, s->weapon.ammo_name, need);
            s->player_ammo += loaded;
        }
    }

    if (s->fire_cooldown > 0.0f) s->fire_cooldown -= dt;
    if (s->player_recoil > 0.0f) s->player_recoil -= dt * 5.0f;
    if (s->player_recoil < 0.0f) s->player_recoil = 0.0f;
    if (s->hit_marker_timer > 0.0f) s->hit_marker_timer -= dt;

    if (!s->vats.executing && in->fire_held && s->fire_cooldown <= 0.0f) {
        fire_hipfire_shot(s);
    }

    if (!s->player_crouching && mag > 0.08f && s->walk_clip.loaded) {
        anim_sample_clip(&s->player_pose, &s->walk_clip, s->player_walk_phase, s->player_recoil);
    } else {
        AnimState pst = s->player_crouching ? ANIM_CROUCH : (mag > 0.08f ? ANIM_WALK : ANIM_IDLE);
        anim_eval_pose(&s->player_pose, pst, s->player_walk_phase, s->player_recoil, 0.0f, 0.0f, s->time_sec);
    }

    if (!s->vats.executing && s->player_stats.ap < s->player_stats.ap_max) {
        s->ap_regen_acc += dt * 7.5f;
        if (s->ap_regen_acc >= 1.0f) {
            int add = (int)s->ap_regen_acc;
            s->ap_regen_acc -= (float)add;
            s->player_stats.ap += add;
            if (s->player_stats.ap > s->player_stats.ap_max) s->player_stats.ap = s->player_stats.ap_max;
        }
    }

    /* Context-sensitive Interact Prompt (Doors -> NPCs -> Crates -> Corpses) */
    s->interact_prompt[0] = '\0';
    for (int i = 0; i < s->prop_count; i++) {
        if (s->props[i].kind == 6 && engine_dist3(s->player_pos, s->props[i].pos) <= 2.6f) {
            snprintf(s->interact_prompt, sizeof(s->interact_prompt), "%s %.22s",
                     s->in_interior ? "EXIT:" : "ENTER:", s->props[i].label);
            break;
        }
    }
    if (!s->interact_prompt[0]) {
        for (int i = 0; i < s->enemy_count; i++) {
            ActorEntity *e = &s->enemies[i];
            if (e->active && !e->is_hostile && !e->dying && engine_dist3(s->player_pos, e->pos) <= 3.2f) {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt), "TALK: %s", e->name);
                break;
            }
        }
    }
    if (!s->interact_prompt[0]) {
        for (int i = 0; i < s->prop_count; i++) {
            if (s->props[i].kind == 5 && !s->props[i].looted &&
                engine_dist3(s->player_pos, s->props[i].pos) <= 2.5f) {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt), "SEARCH %.20s",
                         s->props[i].label[0] ? s->props[i].label : "CRATE");
                break;
            }
        }
    }

    /* Update NPCs & Active Enemy Combat AI */
    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active) continue;
        if (e->hit_flash_timer > 0.0f) e->hit_flash_timer -= dt;
        if (e->stagger_timer > 0.0f) e->stagger_timer -= dt;

        if (e->dying) {
            e->death_timer += dt * 2.2f;
            if (e->death_timer > 1.0f) e->death_timer = 1.0f;
            anim_eval_pose(&e->pose, ANIM_DEAD, 0.0f, 0.0f, 0.0f, e->death_timer, s->time_sec);
            if (!e->looted && engine_dist3(s->player_pos, e->pos) <= 2.5f && !s->interact_prompt[0]) {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt), "LOOT %s", e->name);
            }
            continue;
        }

        e->patrol_angle += dt * (e->is_hostile ? 0.9f : 0.35f);
        if (e->is_hostile) {
            float tx = e->home_x + sinf(e->patrol_angle) * 2.4f;
            float tz = e->home_z + cosf(e->patrol_angle * 0.7f) * 1.4f;
            e->pos.x += (tx - e->pos.x) * dt * 1.4f;
            e->pos.z += (tz - e->pos.z) * dt * 1.4f;
            physics_resolve_actor_props(&e->pos, 0.45f, s->props, s->prop_count);
            e->walk_phase += dt * 5.2f;
            e->yaw = atan2f(s->player_pos.x - e->pos.x, -(s->player_pos.z - e->pos.z));

            /* Active enemy return fire when within combat engagement range */
            float d_player = engine_dist3(e->pos, s->player_pos);
            if (d_player < 19.0f && !s->vats.executing) {
                e->attack_cooldown -= dt;
                if (e->attack_cooldown <= 0.0f) {
                    e->attack_cooldown = 2.1f + (float)(i % 3) * 0.45f;
                    enemy_fire_at_player(s, e);
                }
            }

            if (e->stagger_timer > 0.0f) {
                anim_eval_pose(&e->pose, ANIM_STAGGER, 0.0f, 0.0f, e->stagger_timer * 2.8f, 0.0f, s->time_sec);
            } else if (s->walk_clip.loaded) {
                anim_sample_clip(&e->pose, &s->walk_clip, e->walk_phase, 0.0f);
            } else {
                anim_eval_pose(&e->pose, ANIM_WALK, e->walk_phase, 0.0f, 0.0f, 0.0f, s->time_sec);
            }
        } else {
            e->yaw = atan2f(s->player_pos.x - e->pos.x, -(s->player_pos.z - e->pos.z));
            anim_eval_pose(&e->pose, ANIM_IDLE, 0.0f, 0.0f, 0.0f, 0.0f, s->time_sec);
        }
    }

    for (int i = 0; i < MAX_TRACERS; i++) {
        if (s->tracers[i].active) {
            s->tracers[i].ttl -= dt;
            if (s->tracers[i].ttl <= 0.0f) s->tracers[i].active = 0;
        }
    }

update_camera: {
        float cp = cosf(s->cam_pitch), sp = sinf(s->cam_pitch);
        float cy = sinf(s->cam_yaw), cz = -cosf(s->cam_yaw);
        float rgt_x = cosf(s->cam_yaw), rgt_z = sinf(s->cam_yaw);
        float shoulder = (s->mode == MODE_TITLE) ? 0.0f : 0.72f;
        float dist = (s->mode == MODE_TITLE) ? 8.5f : (s->in_interior ? 3.5f : (s->vats.active ? 3.2f : s->cam_dist));
        float eye_h = (s->mode == MODE_TITLE) ? 3.0f : (s->player_crouching ? 1.55f : 2.15f);
        s->cam_eye.x = s->player_pos.x - cy * cp * dist + rgt_x * shoulder;
        s->cam_eye.y = s->player_pos.y + eye_h + sp * dist * 0.65f;
        s->cam_eye.z = s->player_pos.z - cz * cp * dist + rgt_z * shoulder;

        s->cam_look.x = s->player_pos.x + cy * 8.0f + rgt_x * (shoulder * 0.5f);
        s->cam_look.y = s->player_pos.y + (s->player_crouching ? 1.0f : 1.35f) - sp * 1.4f;
        s->cam_look.z = s->player_pos.z + cz * 8.0f + rgt_z * (shoulder * 0.5f);
    }
}
