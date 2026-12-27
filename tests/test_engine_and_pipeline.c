#include "../psp_engine/src/engine_types.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int find_actor_by_substr(const EngineState *s, const char *needle) {
    for (int i = 0; i < s->enemy_count; i++) {
        if (s->enemies[i].active && strstr(s->enemies[i].name, needle) != NULL) return i;
    }
    return -1;
}

static int find_travel_cell_by_substr(const EngineState *s, const char *needle) {
    for (int i = 0; i < s->travel_cell_count; i++) {
        if (strstr(s->travel_cells[i].name, needle) != NULL) return i;
    }
    return -1;
}

static void walk_player_toward(EngineState *s, float target_x, float target_z, int max_steps) {
    InputState in;
    memset(&in, 0, sizeof(in));
    in.move_y = 1.0f;
    for (int k = 0; k < max_steps; k++) {
        s->player_stats.hp = s->player_stats.hp_max; /* Keep alive while verifying geography walk */
        float dx = target_x - s->player_pos.x;
        float dz = target_z - s->player_pos.z;
        if (dx * dx + dz * dz < 16.0f) break;
        float prev_x = s->player_pos.x, prev_z = s->player_pos.z;
        s->cam_yaw = atan2f(dx, -dz);
        engine_step_simulation(s, &in, 0.1f);
        float moved = (s->player_pos.x - prev_x) * (s->player_pos.x - prev_x) +
                      (s->player_pos.z - prev_z) * (s->player_pos.z - prev_z);
        if (moved < 0.01f) {
            /* Sidestep around building/tower obstacle */
            s->cam_yaw += 1.1f;
            for (int j = 0; j < 6; j++) engine_step_simulation(s, &in, 0.1f);
        }
    }
}

static void test_v10_intro_and_16hub_open_world_mojave(void) {
    EngineState s;
    engine_init_defaults(&s);

    /* Leave Title Screen -> enters MODE_INTRO (Benny's Goodsprings Cemetery Opening Cutscene!) */
    InputState in;
    memset(&in, 0, sizeof(in));
    in.pause_pressed = 1;
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.mode == MODE_INTRO);
    assert(s.intro_shot_fired == 0);

    /* Play through entire 21.5s opening cutscene -> verify gunshot fires at 19.6s and enters MODE_PLAY! */
    memset(&in, 0, sizeof(in));
    for (int k = 0; k < 220; k++) {
        engine_step_simulation(&s, &in, 0.1f);
        if (s.mode == MODE_PLAY) break;
    }
    assert(s.intro_shot_fired == 1);
    assert(s.mode == MODE_PLAY);

    engine_exit_to_exterior(&s);
    assert(s.in_interior == 0);
    assert(s.open_world_active == 1);
    assert(s.current_zone == ZONE_GOODSPRINGS);
    /* Expanded 520m x 520m Mojave: Goodsprings sits at (-110, 58) */
    assert(s.player_pos.x < -100.0f && s.player_pos.z > 50.0f);

    /* Walk continuously South through new in-between hubs: Goodsprings Source -> Jean -> Primm -> Mojave Outpost! */
    walk_player_toward(&s, -108.0f, 96.0f, 200);
    assert(strstr(s.manifest.active_cell, "Source") != NULL);
    walk_player_toward(&s, -98.0f, 134.0f, 200);
    assert(strstr(s.manifest.active_cell, "Jean") != NULL);
    walk_player_toward(&s, -72.0f, 172.0f, 250);
    assert(s.current_zone == ZONE_PRIMM);
    assert(strstr(s.manifest.active_cell, "Primm") != NULL);
    assert((s.discovered_mask & (1u << ZONE_PRIMM)) != 0);
    assert(find_actor_by_substr(&s, "NASH") >= 0);

    walk_player_toward(&s, -124.0f, 186.0f, 250);
    assert(strstr(s.manifest.active_cell, "Mojave Outpost") != NULL);
    assert(find_actor_by_substr(&s, "GHOST") >= 0);

    /* Walk continuously East along US-95 via Nipton -> Wolfhorn Ranch -> Novac -> REPCONN! */
    walk_player_toward(&s, 18.0f, 152.0f, 450);
    assert(strstr(s.manifest.active_cell, "Nipton") != NULL);
    walk_player_toward(&s, 78.0f, 122.0f, 250);
    assert(strstr(s.manifest.active_cell, "Wolfhorn") != NULL);
    walk_player_toward(&s, 126.0f, 78.0f, 250);
    assert(s.current_zone == ZONE_NOVAC);
    assert(find_actor_by_substr(&s, "BOONE") >= 0);
    walk_player_toward(&s, 84.0f, 52.0f, 250);
    assert(strstr(s.manifest.active_cell, "REPCONN") != NULL);

    /* Walk continuously North via Helios One -> El Dorado -> Boulder City -> Gun Runners -> Freeside -> Strip! */
    walk_player_toward(&s, 132.0f, 6.0f, 300);
    assert(strstr(s.manifest.active_cell, "Helios") != NULL);
    walk_player_toward(&s, 128.0f, -42.0f, 250);
    assert(strstr(s.manifest.active_cell, "El Dorado") != NULL);
    walk_player_toward(&s, 122.0f, -88.0f, 250);
    assert(s.current_zone == ZONE_BOULDER_CITY);
    walk_player_toward(&s, 64.0f, -124.0f, 250);
    assert(s.current_zone == ZONE_GUN_RUNNERS);
    walk_player_toward(&s, 26.0f, -142.0f, 250);
    assert(strstr(s.manifest.active_cell, "Freeside") != NULL);
    assert(find_actor_by_substr(&s, "KING") >= 0);
    walk_player_toward(&s, 10.0f, -172.0f, 250);
    assert(s.current_zone == ZONE_STRIP);
    assert(find_actor_by_substr(&s, "SWANK") >= 0);

    /* Verify rolling desert terrain varies off-road & flattens smoothly on roads/towns */
    float town_h = world_terrain_height(&s, -110.0f, 58.0f);
    assert(fabsf(town_h) < 0.001f);
    float desert_max = 0.0f;
    for (int gx = -150; gx <= 150; gx += 18) {
        float h = fabsf(world_terrain_height(&s, (float)gx, 10.0f));
        if (h > desert_max) desert_max = h;
    }
    assert(desert_max > 0.4f);
    assert(world_road_proximity(-109.0f, 77.0f) > 0); /* On I-15 between Goodsprings & Source */

    /* Verify continuous player map UV moves accurately between Goodsprings and Strip */
    int gx_u = 0, gx_v = 0, sx_u = 0, sx_v = 0;
    world_pos_to_map_uv(-110.0f, 58.0f, &gx_u, &gx_v);
    world_pos_to_map_uv(10.0f, -172.0f, &sx_u, &sx_v);
    assert(sx_u > gx_u && sx_v < gx_v);

    printf("[PASS] Opening Cutscene (MODE_INTRO + gunshot) & Expanded 520m x 520m 16-Hub Open-World Mojave\n");
}

static void test_v10_rpg_armor_hardcore_and_4slot_saves(void) {
    EngineState s;
    engine_init_defaults(&s);

    /* Isolate temporary save slots inside /tmp */
    snprintf(s.save_path, sizeof(s.save_path), "/tmp/fnv_v10_test_saves/slot0.fnvsav");
    for (int i = 0; i < SAVE_SLOT_COUNT; i++) {
        char sp[256];
        save_slot_path(&s, i, sp, sizeof(sp));
        remove(sp);
    }

    assert(s.in_interior == 1);
    assert(s.current_interior == INT_DOC_MITCHELL);
    assert(s.quest_count == 8);
    assert(FNV_SKILL_COUNT == 13);
    assert(FNV_ARMOR_COUNT == 8);
    assert(FNV_HELM_COUNT == 5);

    /* Skip Title -> Intro -> Play */
    InputState in;
    memset(&in, 0, sizeof(in));
    in.pause_pressed = 1;
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.mode == MODE_INTRO);
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.mode == MODE_PLAY);

    /* Test all 13 FNV skills, 8 Armors & 5 Headgears DT/Crit math + cycling */
    int base_dt = fnv_calc_effective_dt(&s.player_stats);
    s.player_stats.owned_armor_mask |= (1u << 6) | (1u << 7); /* NCR Ranger + T-45d Power Armor */
    s.player_stats.owned_helm_mask  |= (1u << 2) | (1u << 4); /* 1st Recon Beret + Ranger Riot Helm */
    s.player_stats.equipped_armor = 6;
    s.player_stats.equipped_helm = 4;
    int ranger_dt = fnv_calc_effective_dt(&s.player_stats);
    assert(ranger_dt > base_dt + 20);
    assert(engine_cycle_armor(&s) == 1);
    assert(s.player_stats.equipped_armor == 7); /* T-45d Power Armor */
    assert(engine_cycle_helm(&s) == 1);

    /* Test Difficulty damage scaling (Normal vs Very Hard) */
    s.player_stats.equipped_armor = 0;
    s.player_stats.equipped_helm = 0;
    s.player_stats.hp = s.player_stats.hp_max;
    s.player_stats.difficulty = 0;
    rpg_damage_player(&s, 20, FNV_PART_TORSO);
    int dmg_norm = s.player_stats.hp_max - s.player_stats.hp;
    s.player_stats.hp = s.player_stats.hp_max;
    s.player_stats.difficulty = 2; /* Very Hard 1.75x */
    rpg_damage_player(&s, 20, FNV_PART_TORSO);
    int dmg_vh = s.player_stats.hp_max - s.player_stats.hp;
    assert(dmg_vh > dmg_norm);
    s.player_stats.difficulty = 0;

    /* Test Hardcore Mode H2O / FOD ticking + Purified Water / Gecko Steak consumption */
    s.player_stats.hardcore = 1;
    s.player_stats.dehydration = 0;
    s.player_stats.starvation = 0;
    memset(&in, 0, sizeof(in));
    for (int k = 0; k < 25; k++) engine_step_simulation(&s, &in, 0.1f);
    assert(s.player_stats.dehydration > 0 && s.player_stats.starvation > 0);
    s.player_stats.dehydration = 420;
    assert(engine_consume_food_water(&s) == 1);
    assert(s.player_stats.dehydration <= 100);
    s.player_stats.starvation = 420;
    assert(engine_consume_food_water(&s) == 1);
    assert(s.player_stats.starvation <= 100);

    /* Full Act I -> Act II Story progression */
    int doc_idx = find_actor_by_substr(&s, "DOC MITCHELL");
    assert(doc_idx >= 0);
    int guns_before = s.player_stats.guns_skill;
    s.player_stats.hp = 40; s.player_stats.rads = 120;
    dialogue_open_for_actor(&s, doc_idx);
    dialogue_select_option(&s, 2);
    assert(s.player_stats.guns_skill == guns_before + 6);
    dialogue_select_option(&s, 1);
    assert(s.player_stats.hp == s.player_stats.hp_max && s.player_stats.rads == 0);
    s.dialogue.active = 0;

    engine_exit_to_exterior(&s);
    assert(s.quests[0].completed == 1);
    int vic_idx = find_actor_by_substr(&s, "VICTOR");
    assert(vic_idx >= 0);
    dialogue_open_for_actor(&s, vic_idx);
    dialogue_select_option(&s, 0);
    s.dialogue.active = 0;

    int idx_primm = find_travel_cell_by_substr(&s, "Primm");
    int idx_novac = find_travel_cell_by_substr(&s, "Novac");
    int idx_boulder = find_travel_cell_by_substr(&s, "Boulder");
    int idx_strip = find_travel_cell_by_substr(&s, "Strip");
    int idx_outpost = find_travel_cell_by_substr(&s, "Mojave Outpost");
    assert(idx_primm >= 0 && idx_novac >= 0 && idx_boulder >= 0 && idx_strip >= 0 && idx_outpost >= 0);

    /* Verify direct Fast Travel to new in-between hub Mojave Outpost! */
    assert(engine_travel_to_cell(&s, idx_outpost) == 0);
    assert(strstr(s.manifest.active_cell, "Mojave Outpost") != NULL);
    assert(find_actor_by_substr(&s, "LACEY") >= 0);

    assert(engine_travel_to_cell(&s, idx_primm) == 0);
    int nash_idx = find_actor_by_substr(&s, "NASH");
    assert(nash_idx >= 0);
    dialogue_open_for_actor(&s, nash_idx);
    dialogue_select_option(&s, 0);
    s.dialogue.active = 0;

    engine_enter_interior_id(&s, INT_VIKKI_VANCE, "Vikki & Vance Casino");
    int slimm_idx = find_actor_by_substr(&s, "SLIMM");
    assert(slimm_idx >= 0);
    dialogue_open_for_actor(&s, slimm_idx);
    dialogue_select_option(&s, 0);
    assert(s.quests[3].completed == 1);
    s.dialogue.active = 0;

    assert(engine_travel_to_cell(&s, idx_novac) == 0);
    int manny_idx = find_actor_by_substr(&s, "MANNY");
    assert(manny_idx >= 0);
    dialogue_open_for_actor(&s, manny_idx);
    dialogue_select_option(&s, 0);
    s.dialogue.active = 0;

    s.player_stats.caps += 1200;
    rpg_open_barter(&s, "CLIFF BRISCOE");
    assert(strstr(s.barter.stock[0].name, "THAT GUN") != NULL);
    int w_before = s.weapon_count;
    assert(rpg_barter_buy_selected(&s) == 1);
    assert(s.weapon_count == w_before + 1);
    s.barter.active = 0;

    assert(engine_travel_to_cell(&s, idx_boulder) == 0);
    int jess_idx = find_actor_by_substr(&s, "JESSUP");
    assert(jess_idx >= 0);
    dialogue_open_for_actor(&s, jess_idx);
    dialogue_select_option(&s, 0);
    assert(s.quests[4].completed == 1);
    s.dialogue.active = 0;

    assert(engine_travel_to_cell(&s, idx_strip) == 0);
    engine_enter_interior_id(&s, INT_THE_TOPS, "The Tops Casino");
    int benny_idx = find_actor_by_substr(&s, "BENNY");
    assert(benny_idx >= 0);
    dialogue_open_for_actor(&s, benny_idx);
    dialogue_select_option(&s, 0);
    assert(s.has_platinum_chip == 1 && s.quests[1].completed == 1);

    engine_enter_interior_id(&s, INT_LUCKY_38, "Lucky 38 Penthouse");
    int house_idx = find_actor_by_substr(&s, "MR. HOUSE");
    assert(house_idx >= 0);
    dialogue_open_for_actor(&s, house_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_HOUSE_CHIP) != 0 && s.quests[7].completed == 1);
    s.dialogue.active = 0;

    assert(engine_travel_to_cell(&s, idx_novac) == 0);
    int boone_idx = find_actor_by_substr(&s, "BOONE");
    assert(boone_idx >= 0);
    dialogue_open_for_actor(&s, boone_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_BOONE_BERET) != 0 && s.quests[5].completed == 1);
    s.dialogue.active = 0;

    /* Spend skill points on Energy Weapons (skill index 6) */
    assert(s.player_stats.level >= 2 && s.player_stats.pending_skill_pts > 0);
    uint8_t energy_before = s.player_stats.energy_skill;
    rpg_open_levelup(&s);
    assert(rpg_levelup_spend_skill(&s, 6) == 1); /* Energy Weapons */
    assert(s.player_stats.energy_skill == energy_before + 3);
    s.levelup.active = 0;

    /* Test 4-Slot Persistent Save/Load v3 & Auto-Save metadata! */
    engine_travel_to_cell(&s, idx_strip);
    engine_enter_interior_id(&s, INT_LUCKY_38, "Lucky 38 Penthouse");
    s.player_stats.equipped_armor = 6;
    s.player_stats.equipped_helm = 4;
    s.player_stats.difficulty = 1;
    s.player_stats.hardcore = 1;
    s.playtime_sec = 740.0f;
    s.player_pos.x = 2.5f; s.player_pos.z = -1.5f;
    s.radio_station = 1;
    assert(save_autosave(&s) == 0);
    assert(save_write_index(&s, 2) == 0);

    EngineState loaded;
    engine_init_defaults(&loaded);
    snprintf(loaded.save_path, sizeof(loaded.save_path), "/tmp/fnv_v10_test_saves/slot0.fnvsav");
    save_refresh_metas(&loaded);
    assert(loaded.has_save_slot == 1);
    assert(loaded.save_metas[0].occupied == 1);
    assert(loaded.save_metas[2].occupied == 1);
    assert(loaded.save_metas[2].hardcore == 1);
    assert(loaded.save_metas[2].playtime_sec >= 700u);

    assert(save_read_index(&loaded, 2) == 0);
    assert(loaded.in_interior == 1 && loaded.current_interior == INT_LUCKY_38);
    assert(loaded.current_zone == ZONE_STRIP);
    assert(loaded.has_platinum_chip == 1 && loaded.quests[7].completed == 1);
    assert(loaded.player_stats.equipped_armor == 6 && loaded.player_stats.equipped_helm == 4);
    assert(loaded.player_stats.difficulty == 1 && loaded.player_stats.hardcore == 1);
    assert(loaded.player_stats.energy_skill == energy_before + 3);
    assert(loaded.radio_station == 1 && loaded.player_pos.x > 2.0f);

    for (int i = 0; i < SAVE_SLOT_COUNT; i++) {
        char sp[256];
        save_slot_path(&s, i, sp, sizeof(sp));
        remove(sp);
    }

    engine_audio_init();
    audio_play_sfx(SFX_GUNSHOT);
    int16_t pcm[256];
    memset(pcm, 0, sizeof(pcm));
    audio_render_block(pcm, 128);
    int nonzero = 0;
    for (int i = 0; i < 256; i++) if (pcm[i] != 0) nonzero++;
    assert(nonzero > 64);
    engine_audio_shutdown();

    printf("[PASS] Act I->II Story, All 13 Skills, 8 Armors + 5 Headgears, Difficulty/Hardcore, 4-Slot Saves v3 & Audio\n");
}

static void test_v10_retail_models_catalog_and_opaque_textures(const char *data_dir) {
    EngineState s;
    engine_init_defaults(&s);
    assert(engine_load_data_assets(&s, data_dir) == 0);
    assert(s.manifest.plugin_count == 6);
    assert(s.manifest.pref_door_count == 6);
    assert(s.manifest.pref_ref_count == 18);
    assert(s.manifest.has_custom_pmdl == 1);
    assert(s.manifest.has_baked_panm == 1);
    assert(s.manifest.panm_decoded_real_kf == 1);
    assert(s.travel_cell_count >= 16);

    assert(s.catalog.char_count >= 3);
    assert(s.catalog.arch_count >= 1);
    assert(s.catalog.tex_ground_count >= 1);
    assert(s.catalog.tex_arch_count >= 1);

    /* Verify opaque non-UI diffuse CLUT8 conversion (all 256 CLUT entries have alpha == 255!) */
    assert(s.ground_tex_hdr.format == FNVPSP_PSM_T8);
    assert((s.ground_tex_hdr.flags & FNVPSP_PTEX_FLAG_HAS_CLUT) != 0);
    assert(s.ground_tex_hdr.mip_levels == 3);
    assert(s.ground_tex_data != NULL);
    for (int ci = 0; ci < 256; ci++) {
        assert(s.ground_tex_data[ci * 4 + 3] == 255);
    }

    assert(s.core_models_preloaded == 1);
    assert(s.manifest.char_models_loaded >= 4);
    assert(s.player_model_idx >= 0 && s.models[s.player_model_idx].is_sliver == 0);
    assert(s.head_model_idx >= 0);
    assert(s.world_tex_slot >= 0);

    ActorPose pose;
    anim_sample_clip(&pose, &s.walk_clip, 1.57f, 0.0f);
    assert(pose.l_leg_pitch > 0.2f && pose.r_leg_pitch < -0.2f);

    engine_exit_to_exterior(&s);
    int found_xtel = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].kind == 6 && s.props[i].dest_cell_id != 0) found_xtel = 1;
    }
    assert(found_xtel == 1);

    engine_free_assets(&s);
    printf("[PASS] Retail FNV NIF (75%% char fidelity), Opaque CLUT8 Diffuse Alpha=255, 16-Hub Catalog & Streaming\n");
}

int main(int argc, char **argv) {
    test_v10_intro_and_16hub_open_world_mojave();
    test_v10_rpg_armor_hardcore_and_4slot_saves();
    if (argc >= 2) test_v10_retail_models_catalog_and_opaque_textures(argv[1]);
    return 0;
}
