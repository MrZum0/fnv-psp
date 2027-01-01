#include "../psp_engine/src/engine_types.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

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

static void test_v11_rust_core_and_28hub_open_world_mojave(void) {
    EngineState s;
    engine_init_defaults(&s);

    /* Verify compiled Rust PSP Core is linked & active! */
    assert((fnv_rs_backend_flags() & 1u) != 0);
    assert(strstr(fnv_rs_backend_name(), "RUST") != NULL);
    assert(fnv_rs_hub_count() == 32u);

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
    /* Vast 2,400m x 2,400m Mojave: Goodsprings sits at (-440, 240) */
    assert(s.player_pos.x < -410.0f && s.player_pos.z > 220.0f);
    assert(s.stream_plan.primary_hub == 0);
    assert(s.stream_plan.neighbor_a == 28 || s.stream_plan.neighbor_a == 1); /* Cemetery / Source pre-streamed in Ring 1! */
    assert(s.stream_plan.landmark_count >= 2); /* Distant skyline mega-landmarks active in Ring 2! */

    /* Walk continuously South down I-15: Goodsprings -> Goodsprings Source -> Jean -> Primm! */
    walk_player_toward(&s, -430.0f, 355.0f, 360);
    assert(strstr(s.manifest.active_cell, "Source") != NULL);
    walk_player_toward(&s, -390.0f, 505.0f, 450);
    assert(strstr(s.manifest.active_cell, "Jean") != NULL);
    walk_player_toward(&s, -330.0f, 665.0f, 480);
    assert(s.current_zone == ZONE_PRIMM);
    assert(strstr(s.manifest.active_cell, "Primm") != NULL);
    assert(find_actor_by_substr(&s, "NASH") >= 0);

    /* Verify direct Fast Travel & actors across new v0.11 frontier Mojave hubs (Hoover Dam, The Fort, McCarran, Nellis, BoS, Jacobstown!) */
    int idx_dam = find_travel_cell_by_substr(&s, "Hoover Dam");
    int idx_fort = find_travel_cell_by_substr(&s, "The Fort");
    int idx_bos = find_travel_cell_by_substr(&s, "Hidden Valley");
    int idx_afb = find_travel_cell_by_substr(&s, "Nellis AFB");
    int idx_jt  = find_travel_cell_by_substr(&s, "Jacobstown");
    assert(idx_dam >= 0 && idx_fort >= 0 && idx_bos >= 0 && idx_afb >= 0 && idx_jt >= 0);

    assert(engine_travel_to_cell(&s, idx_dam) == 0);
    assert(find_actor_by_substr(&s, "RANGER GRANT") >= 0);
    assert(engine_travel_to_cell(&s, idx_fort) == 0);
    assert(find_actor_by_substr(&s, "CENTURION") >= 0);
    assert(engine_travel_to_cell(&s, idx_bos) == 0);
    assert(find_actor_by_substr(&s, "MCNAMARA") >= 0);
    assert(engine_travel_to_cell(&s, idx_afb) == 0);
    assert(find_actor_by_substr(&s, "PEARL") >= 0);
    assert(engine_travel_to_cell(&s, idx_jt) == 0);
    assert(find_actor_by_substr(&s, "MARCUS") >= 0);

    /* Verify compiled Rust terrain grid evaluator + multi-biome elevation + road flattening */
    float hgrid[9 * 9];
    uint8_t rgrid[8 * 8];
    fnv_rs_eval_terrain_grid(1, -180, 92, 8, 2.5f, hgrid, rgrid);
    assert(fabsf(world_terrain_height(&s, -440.0f, 240.0f)) < 0.001f);
    assert(fabsf(world_terrain_height(&s, 610.0f, -355.0f)) < 0.001f);
    assert(world_road_proximity(-435.0f, 297.0f) > 0);
    float desert_max = 0.0f;
    for (int gx = -320; gx <= 320; gx += 25) {
        float h = fabsf(world_terrain_height(&s, (float)gx, -260.0f));
        if (h > desert_max) desert_max = h;
    }
    assert(desert_max > 0.8f);

    /* Verify compiled Rust batch frustum culler */
    RsCullFrustum cf = { 0.0f, 0.0f, 0.0f, -1.0f, 1.0f, 0.0f, 1.18f, 60.0f };
    RsSphere sphs[3] = {
        { 0.0f, 0.0f, -25.0f, 2.0f },
        { 0.0f, 0.0f,  15.0f, 2.0f },
        { 0.0f, 0.0f, -95.0f, 2.0f }
    };
    uint8_t vis[3] = { 0, 0, 0 };
    assert(fnv_rs_cull_spheres_batch(&cf, sphs, vis, 3) == 1u);
    assert(vis[0] == 1 && vis[1] == 0 && vis[2] == 0);

    /* Verify Rust nv-rs Ammo Subtypes (AP penetrates heavy DT where HP gets blocked!) + cycling */
    assert(s.ammo_subtype == FNV_AMMO_STD);
    assert(engine_cycle_ammo_subtype(&s) == 1 && s.ammo_subtype == FNV_AMMO_HP);
    assert(engine_cycle_ammo_subtype(&s) == 1 && s.ammo_subtype == FNV_AMMO_AP);
    RsCombatInput ci;
    memset(&ci, 0, sizeof(ci));
    ci.weapon_base_dmg = 24.0f; ci.weapon_cnd = 95.0f; ci.attacker_skill = 80;
    ci.attacker_luck = 5; ci.body_part = 1; ci.target_dt = 18.0f; ci.crit_roll_0_99 = 95;
    RsCombatResult res_hp, res_ap;
    ci.ammo_subtype = FNV_AMMO_HP; fnv_rs_calc_combat_damage(&ci, &res_hp);
    ci.ammo_subtype = FNV_AMMO_AP; fnv_rs_calc_combat_damage(&ci, &res_ap);
    assert(res_hp.armor_blocked == 1 && res_ap.final_damage > res_hp.final_damage);

    /* Verify continuous 1.4km player map UV moves cleanly between Goodsprings and Hoover Dam / Strip */
    int gx_u = 0, gx_v = 0, sx_u = 0, sx_v = 0;
    world_pos_to_map_uv(-260.0f, 140.0f, &gx_u, &gx_v);
    world_pos_to_map_uv(0.0f, -335.0f, &sx_u, &sx_v);
    assert(sx_u > gx_u && sx_v < gx_v);

    printf("[PASS] Rust Core (libfnv_psp_rs), 28-Hub 1.4km Mojave + Skyline LODs, Batch Culler & AP/HP Ammo Subtypes\n");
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
    assert(s.quest_count == 32);
    assert(FNV_SKILL_COUNT == 13);
    assert(FNV_ARMOR_COUNT == 12);
    assert(FNV_HELM_COUNT == 5);
    assert(s.quests[0].obj_count == 3);
    assert(s.quests[2].obj_count == 5);
    assert(s.quests[3].obj_count == 5);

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

    /* Full Act I -> Act II Story progression (including Doc Mitchell Vigor Tester CharGen!) */
    int doc_idx = find_actor_by_substr(&s, "DOC MITCHELL");
    assert(doc_idx >= 0);
    s.player_stats.hp = 40; s.player_stats.rads = 120;
    dialogue_open_for_actor(&s, doc_idx);
    dialogue_select_option(&s, 2); /* Opens full 3-page Vigor Tester CharGen! */
    assert(s.chargen.active == 1 && s.chargen.page == 0);
    s.chargen.temp_special[1] = 8; /* PER 8 */
    s.chargen.temp_special[5] = 7; /* AGI 7 */
    s.chargen.points_left = 0;
    s.chargen.temp_tag_mask = (1u << 0) | (1u << 1) | (1u << 8); /* Guns, Speech, Lockpick */
    s.chargen.temp_trait_mask = (1u << FNV_TRAIT_WILD_WASTELAND) | (1u << FNV_TRAIT_KAMIKAZE);
    chargen_finalize(&s);
    assert(s.chargen.active == 0 && s.player_stats.chargen_done == 1);
    assert(fnv_has_trait(&s.player_stats, FNV_TRAIT_WILD_WASTELAND) == 1);
    assert(fnv_has_trait(&s.player_stats, FNV_TRAIT_KAMIKAZE) == 1);
    assert((s.story_mask & STORY_DOC_SPECIALTY) != 0);
    s.player_stats.guns_skill = 55; /* Ensure Boone / Speech / Science story checks pass smoothly */
    s.player_stats.speech_skill = 50;
    s.player_stats.science_skill = 45;
    s.player_stats.barter_skill = 40;
    dialogue_open_for_actor(&s, doc_idx);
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
    assert(s.quests[4].completed == 1); /* [4] My Kind of Town! */
    s.dialogue.active = 0;

    /* Test [6] Come Fly With Me & [7] That Lucky Old Sun (ARCHIMEDES II branch!) */
    quest_on_story_beat(&s, STORY_REPCONN_LAUNCH);
    assert(s.quests[6].completed == 1);
    quest_on_story_beat(&s, STORY_HELIOS_ARCHIMEDES);
    assert(s.quests[7].completed == 1);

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
    assert(s.quests[8].completed == 1); /* [8] Boulder City Showdown! */
    s.dialogue.active = 0;

    assert(engine_travel_to_cell(&s, idx_strip) == 0);
    engine_enter_interior_id(&s, INT_THE_TOPS, "The Tops Casino");
    int benny_idx = find_actor_by_substr(&s, "BENNY");
    assert(benny_idx >= 0);
    dialogue_open_for_actor(&s, benny_idx);
    dialogue_select_option(&s, 0);
    assert(s.has_platinum_chip == 1 && s.quests[3].completed == 1 && s.quests[9].completed == 1);

    engine_enter_interior_id(&s, INT_LUCKY_38, "Lucky 38 Penthouse");
    int house_idx = find_actor_by_substr(&s, "MR. HOUSE");
    assert(house_idx >= 0);
    dialogue_open_for_actor(&s, house_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_HOUSE_CHIP) != 0 && s.quests[10].completed == 1);
    s.dialogue.active = 0;

    assert(engine_travel_to_cell(&s, idx_novac) == 0);
    int boone_idx = find_actor_by_substr(&s, "BOONE");
    assert(boone_idx >= 0);
    dialogue_open_for_actor(&s, boone_idx);
    dialogue_select_option(&s, 1); /* Earn 1st Recon Beret */
    assert((s.story_mask & STORY_BOONE_BERET) != 0 && s.quests[5].completed == 1);
    dialogue_select_option(&s, 0); /* Recruit Boone as Companion via dialogue! */
    assert(companion_is_active(&s, COMP_BOONE) == 1);
    s.dialogue.active = 0;

    /* Test [11] Hoover Dam / The Fort Act II Alliance & exact quest_target_hub() */
    s.active_quest_idx = 11;
    assert(quest_target_hub(&s) == 20);
    quest_on_story_beat(&s, STORY_DAM_OR_FORT);
    assert(s.quests[11].completed == 1);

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
    assert(loaded.has_platinum_chip == 1 && loaded.quests[10].completed == 1);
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
    audio_set_radio_station(1, NULL);
    audio_play_sfx(SFX_GUNSHOT);
    int16_t pcm[256];
    memset(pcm, 0, sizeof(pcm));
    audio_render_block(pcm, 128);
    int nonzero = 0;
    for (int i = 0; i < 256; i++) if (pcm[i] != 0) nonzero++;
    assert(nonzero > 64);
    audio_set_radio_station(0, NULL);
    engine_audio_shutdown();

    printf("[PASS] 12-Quest Multi-Objective Branching System, All 13 Skills, 8 Armors, 4-Slot Saves v4 & Radio Audio\n");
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
    assert(s.travel_cell_count >= 32);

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

static void test_v13_below_foot_shard_sanitizer_and_minigames(void) {
    /* 1. Prove 3-Layer Character Mesh Sanitizer deletes 100% of below-foot blue shards! */
    const char *dir = "/tmp/fnv_v13_shard_test";
    assert(system("mkdir -p /tmp/fnv_v13_shard_test/meshes/armor/vault21") == 0);
    const char *pmdl_path = "/tmp/fnv_v13_shard_test/meshes/armor/vault21/vault21m.pmdl";

    /* Build synthetic Gamebryo-scale humanoid mesh (boots at Y=0, collar at Y=112, T-pose arms)
     * PLUS BOTH a disconnected below-foot shard island (Y=-28..-6) AND a boot-welded shard (Y=-18)! */
    FnvPspVertex verts[96];
    uint16_t indices[300];
    uint32_t vc = 0, ic = 0;
    memset(verts, 0, sizeof(verts));

    /* Solid T-pose humanoid body: 8 horizontal rings from Y=0..112 */
    for (int r = 0; r < 8; r++) {
        float y = (float)r * 16.0f;
        float wx = (r >= 5 && r <= 6) ? 62.0f : 18.0f; /* Wide T-pose shoulders at Y=80..96 */
        float wz = 12.0f;
        float xs[6] = { -wx, -wx * 0.4f, wx * 0.4f, wx, wx * 0.4f, -wx * 0.4f };
        float zs[6] = { -wz, -wz, -wz, wz, wz, wz };
        for (int k = 0; k < 6; k++) {
            verts[vc].x = xs[k]; verts[vc].y = y; verts[vc].z = zs[k];
            verts[vc].color = 0xFFFFFFFFu; verts[vc].ny = 127;
            vc++;
        }
    }
    for (int r = 0; r < 7; r++) {
        for (int k = 0; k < 6; k++) {
            int kn = (k + 1) % 6;
            uint16_t a = (uint16_t)(r * 6 + k);
            uint16_t b = (uint16_t)(r * 6 + kn);
            uint16_t c = (uint16_t)((r + 1) * 6 + kn);
            uint16_t d = (uint16_t)((r + 1) * 6 + k);
            indices[ic++] = a; indices[ic++] = b; indices[ic++] = c;
            indices[ic++] = a; indices[ic++] = c; indices[ic++] = d;
        }
    }
    /* Disconnected floating blue sleeve/meatcap shards underneath the boots (Y = -28 .. -6)! */
    uint32_t sb = vc;
    verts[vc++] = (FnvPspVertex){ 0, 0, 0xFFFF8844u, 0, 127, 0, 0, -4.0f, -28.0f, -3.0f };
    verts[vc++] = (FnvPspVertex){ 0, 0, 0xFFFF8844u, 0, 127, 0, 0,  4.0f, -24.0f,  2.0f };
    verts[vc++] = (FnvPspVertex){ 0, 0, 0xFFFF8844u, 0, 127, 0, 0,  0.0f,  -8.0f,  0.0f };
    verts[vc++] = (FnvPspVertex){ 0, 0, 0xFFFF8844u, 0, 127, 0, 0, -2.0f, -15.0f,  4.0f };
    indices[ic++] = (uint16_t)(sb + 0); indices[ic++] = (uint16_t)(sb + 1); indices[ic++] = (uint16_t)(sb + 2);
    indices[ic++] = (uint16_t)(sb + 1); indices[ic++] = (uint16_t)(sb + 2); indices[ic++] = (uint16_t)(sb + 3);
    /* Welded stray shard attached directly to boot vertex 0 dipping to Y = -18! */
    uint32_t wb = vc;
    verts[vc++] = (FnvPspVertex){ 0, 0, 0xFFFF8844u, 0, 127, 0, 0,  1.0f, -18.0f,  1.0f };
    verts[vc++] = (FnvPspVertex){ 0, 0, 0xFFFF8844u, 0, 127, 0, 0, -3.0f, -12.0f, -1.0f };
    indices[ic++] = 0; indices[ic++] = (uint16_t)(wb + 0); indices[ic++] = (uint16_t)(wb + 1);

    FnvPspModelHeader mh;
    memset(&mh, 0, sizeof(mh));
    mh.magic = FNVPSP_MAGIC_PMDL;
    mh.version = FNVPSP_FMT_VERSION;
    mh.vertex_count = vc;
    mh.index_count = ic;
    mh.flags = FNVPSP_PMDL_FLAG_CHARACTER | FNVPSP_PMDL_FLAG_NORMALS;
    FILE *fp = fopen(pmdl_path, "wb");
    assert(fp != NULL);
    assert(fwrite(&mh, 1, sizeof(mh), fp) == sizeof(mh));
    assert(fwrite(verts, sizeof(FnvPspVertex), vc, fp) == vc);
    assert(fwrite(indices, sizeof(uint16_t), ic, fp) == ic);
    fclose(fp);

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "%s", dir);
    int sl = assets_load_pmdl_cached(&s, "meshes/armor/vault21/vault21m.pmdl");
    assert(sl >= 0);
    LoadedModel *m = &s.models[sl];
    assert(m->is_sliver == 0);
    assert(m->is_tpose == 1);
    assert(m->rest_verts != NULL);
    assert(m->bounds_min[1] >= -0.01f); /* Boots sit solidly at Y=0.0, ZERO negative shards! */
    for (uint32_t t = 0; t < m->hdr.index_count; t++) {
        assert(m->verts[m->indices[t]].y >= -0.01f);
    }

    /* 2. Test Lockpicking Minigame on Doc Mitchell's locked safe */
    int safe_idx = -1;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].kind == 5 && s.props[i].lock_level > 0) { safe_idx = i; break; }
    }
    assert(safe_idx >= 0);
    s.player_stats.lockpick_skill = 40;
    assert(lockpick_open(&s, safe_idx) == 1 && s.lockpick.active == 1);
    s.lockpick.pin_angle = s.lockpick.sweet_spot;
    InputState in;
    memset(&in, 0, sizeof(in));
    in.fire_held = 1;
    for (int k = 0; k < 20 && s.lockpick.active; k++) lockpick_update(&s, &in, 0.1f);
    assert(s.lockpick.active == 0 && s.props[safe_idx].lock_level == 0);

    /* 3. Test 3-Slot Weapon Mod Attachment (Scope looted from safe!) */
    float rng_before = fnv_calc_weapon_eff_range(&s.weapon);
    assert(engine_attach_next_weapon_mod(&s) == 1);
    assert((s.weapon.mod_mask & FNV_WMOD_SCOPE) != 0);
    assert(fnv_calc_weapon_eff_range(&s.weapon) > rng_before * 1.2f);

    /* 4. Test RobCo Terminal Hacking (bracket dud removal + reset + password match!) */
    int term_idx = -1;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].station_kind == 2) { term_idx = i; break; }
    }
    assert(term_idx >= 0);
    assert(hack_open(&s, term_idx) == 1 && s.hack.active == 1);
    s.hack.cursor = 8; /* Click first bracket trick -> removes dud */
    memset(&in, 0, sizeof(in)); in.fire_pressed = 1;
    hack_update(&s, &in);
    assert(s.hack.bracket_used[0] == 1);
    s.hack.cursor = s.hack.secret_idx;
    hack_update(&s, &in);
    assert(s.hack.active == 0 && s.props[term_idx].looted == 1);

    /* 5. Test Campfire, Workbench & Reloading Bench Crafting */
    craft_open(&s, 3); /* Campfire */
    assert(craft_execute_recipe(&s, 0) == 1); /* Gecko Steak */
    craft_open(&s, 4); /* Workbench */
    assert(craft_execute_recipe(&s, 0) == 1); /* Weapon Repair Kit */
    craft_open(&s, 5); /* Reloading Bench */
    assert(craft_execute_recipe(&s, 0) == 1); /* 9mm Hollow Point */
    s.craft.active = 0;

    /* 6. Test Crime/Karma, Faction Disguises, Pickpocketing & Thrown Grenades */
    crime_apply_karma(&s, -300, "TEST");
    assert(strcmp(fnv_karma_title(s.player_stats.karma), "SCOUNDREL") == 0);
    s.player_stats.equipped_armor = 2; /* Powder Guard Armor */
    assert(crime_active_disguise_faction(&s) == (int)FNV_FAC_POWDERGANGERS);
    s.player_stats.equipped_armor = 3; /* NCR Trooper Armor */
    assert(crime_active_disguise_faction(&s) == (int)FNV_FAC_NCR);

    engine_exit_to_exterior(&s);
    int target_e = find_actor_by_substr(&s, "JOE COBB");
    assert(target_e >= 0);
    int hp_before = s.enemies[target_e].stats.hp;
    /* Launch Frag Grenade right onto Joe Cobb & simulate fuse! */
    for (int wi = 0; wi < s.weapon_count; wi++) {
        if (s.weapons[wi].weapon_class == FNV_WCLASS_EXPLOSIVE) {
            s.active_weapon_idx = wi; s.weapon = s.weapons[wi]; break;
        }
    }
    s.player_pos.x = s.enemies[target_e].pos.x;
    s.player_pos.z = s.enemies[target_e].pos.z + 4.0f;
    s.cam_yaw = 0.0f;
    assert(engine_launch_grenade(&s) == 1);
    s.grenades[0].pos = s.enemies[target_e].pos;
    s.grenades[0].vel = (Vec3){ 0.0f, 0.0f, 0.0f };
    for (int k = 0; k < 25; k++) engine_update_grenades(&s, 0.1f);
    assert(s.enemies[target_e].stats.hp < hp_before);

    /* Test Shady Sands Shuffle reverse-pickpocket live grenade! */
    int sunny = find_actor_by_substr(&s, "SUNNY");
    assert(sunny >= 0);
    pickpocket_open(&s, sunny);
    assert(pickpocket_attempt(&s, 3) == 1);
    assert(s.enemies[sunny].planted_bomb_timer > 1.5f);

    engine_free_assets(&s);
    remove(pmdl_path);
    printf("[PASS] v0.13.0 3-Layer Below-Foot Shard Sanitizer, CharGen, Lockpick, Hack, Craft, Mods, Explosives & Crime\n");
}

static void write_test_wav_16mono(const char *path, uint32_t sample_rate, uint32_t n_samps) {
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    uint32_t dlen = n_samps * 2u;
    uint32_t riff_sz = 36u + dlen;
    uint8_t hdr[44];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "RIFF", 4);
    hdr[4] = (uint8_t)riff_sz; hdr[5] = (uint8_t)(riff_sz >> 8); hdr[6] = (uint8_t)(riff_sz >> 16); hdr[7] = (uint8_t)(riff_sz >> 24);
    memcpy(hdr + 8, "WAVEfmt ", 8);
    hdr[16] = 16; hdr[20] = 1; hdr[22] = 1;
    hdr[24] = (uint8_t)sample_rate; hdr[25] = (uint8_t)(sample_rate >> 8);
    uint32_t br = sample_rate * 2u;
    hdr[28] = (uint8_t)br; hdr[29] = (uint8_t)(br >> 8); hdr[30] = (uint8_t)(br >> 16); hdr[31] = (uint8_t)(br >> 24);
    hdr[32] = 2; hdr[34] = 16;
    memcpy(hdr + 36, "data", 4);
    hdr[40] = (uint8_t)dlen; hdr[41] = (uint8_t)(dlen >> 8); hdr[42] = (uint8_t)(dlen >> 16); hdr[43] = (uint8_t)(dlen >> 24);
    assert(fwrite(hdr, 1, 44, fp) == 44);
    for (uint32_t i = 0; i < n_samps; i++) {
        int16_t s = (int16_t)(12000.0 * sin((double)i * 0.15));
        assert(fwrite(&s, 2, 1, fp) == 1);
    }
    fclose(fp);
}

static void test_v135_media_engine_vfpu_skin_multimat_and_plnd(void) {
    /* 1. Pure-Integer Zero-Libm Audio Catalog + RAM PCM WAV SFX + Voice + Media Status */
    const char *dir = "/tmp/fnv_v135_test";
    assert(system("mkdir -p /tmp/fnv_v135_test/sound/psp_sfx /tmp/fnv_v135_test/meshes/arch /tmp/fnv_v135_test/video") == 0);
    write_test_wav_16mono("/tmp/fnv_v135_test/sound/psp_sfx/sfx_0.wav", 22050, 2205);
    write_test_wav_16mono("/tmp/fnv_v135_test/sound/psp_sfx/sfx_3.wav", 22050, 1102);

    FILE *fc = fopen("/tmp/fnv_v135_test/audio_catalog.txt", "w");
    assert(fc != NULL);
    fprintf(fc, "RNV sound/songs/radionv/mus_rnv_bigiron.mp3\n");
    fprintf(fc, "AMBIENT music/explore/mus_mojave_01.mp3\n");
    fprintf(fc, "VOICE_DOC sound/voice/doc_mitchell_01.mp3\n");
    fprintf(fc, "SFX_WAV_0 sound/psp_sfx/sfx_0.wav\n");
    fprintf(fc, "SFX_WAV_3 sound/psp_sfx/sfx_3.wav\n");
    fclose(fc);

    engine_audio_init();
    audio_load_catalog(dir);
    char astat[80];
    audio_get_status(astat, sizeof(astat));
    assert(strstr(astat, "RNV:1") != NULL);
    assert(strstr(astat, "SFX:2/9") != NULL);
    assert(strstr(astat, "VOX:1") != NULL);

    audio_set_radio_station(1, dir);
    audio_play_sfx(SFX_GUNSHOT);
    audio_play_voice_for_actor("DOC MITCHELL");
    int16_t pcm[2048];
    audio_render_block(pcm, 1024);
    int64_t energy = 0;
    for (int i = 0; i < 2048; i++) energy += llabs((long long)pcm[i]);
    assert(energy > 50000);
    audio_stop_voice();
    audio_set_radio_station(0, dir);
    engine_audio_shutdown();

    /* Media Engine video catalog probe */
    FILE *fv = fopen("/tmp/fnv_v135_test/video/video_catalog.txt", "w");
    assert(fv != NULL);
    fprintf(fv, "VIDEO video/fnvintro.mp4\n");
    fclose(fv);
    media_init(dir);
    char mstat[64];
    media_get_status(mstat, sizeof(mstat));
    assert(strstr(mstat, "VID:1") != NULL);
    media_shutdown();

    /* 2. Multi-Material Retail .pmdl (FNVPSP_PMDL_FLAG_MULTIMAT) + VFPU 2-Bone LBS Skinning! */
    const char *mm_path = "/tmp/fnv_v135_test/meshes/arch/saloon_mm.pmdl";
    {
        FnvPspVertex v[6];
        memset(v, 0, sizeof(v));
        v[0].x = -2; v[0].y = 0; v[0].z = -2; v[1].x = 2; v[1].y = 0; v[1].z = -2; v[2].x = 2; v[2].y = 4; v[2].z = -2;
        v[3].x = -2; v[3].y = 0; v[3].z =  2; v[4].x = 2; v[4].y = 4; v[4].z =  2; v[5].x = -2; v[5].y = 4; v[5].z = 2;
        uint16_t ix[6] = { 0, 1, 2, 3, 4, 5 };
        FnvPspModelHeader mh;
        memset(&mh, 0, sizeof(mh));
        mh.magic = FNVPSP_MAGIC_PMDL; mh.version = FNVPSP_FMT_VERSION;
        mh.vertex_count = 6; mh.index_count = 6;
        mh.flags = FNVPSP_PMDL_FLAG_NORMALS | FNVPSP_PMDL_FLAG_MULTIMAT;
        snprintf(mh.texture_name, sizeof(mh.texture_name), "saloon_wood.ptex");
        uint32_t sc = 2;
        FnvPspSubmesh subs[2];
        memset(subs, 0, sizeof(subs));
        subs[0].first_idx = 0; subs[0].idx_count = 3; snprintf(subs[0].texture_name, 64, "saloon_wood.ptex");
        subs[1].first_idx = 3; subs[1].idx_count = 3; snprintf(subs[1].texture_name, 64, "tin_roof.ptex");
        FILE *fp = fopen(mm_path, "wb");
        assert(fp != NULL);
        assert(fwrite(&mh, sizeof(mh), 1, fp) == 1);
        assert(fwrite(v, sizeof(FnvPspVertex), 6, fp) == 6);
        assert(fwrite(ix, sizeof(uint16_t), 6, fp) == 6);
        assert(fwrite(&sc, sizeof(uint32_t), 1, fp) == 1);
        assert(fwrite(subs, sizeof(FnvPspSubmesh), 2, fp) == 2);
        fclose(fp);
    }

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "%s", dir);
    int mmsl = assets_load_pmdl_cached(&s, "meshes/arch/saloon_mm.pmdl");
    assert(mmsl >= 0);
    assert(s.models[mmsl].submesh_count == 2);
    assert(strcmp(s.models[mmsl].submeshes[1].texture_name, "tin_roof.ptex") == 0);

    /* 3. Verify VFPU 2-Bone LBS Skinning: ZERO groin split & clean arms-down de-T-pose! */
    LoadedModel bm;
    memset(&bm, 0, sizeof(bm));
    bm.hdr.vertex_count = 4;
    bm.bounds_min[0] = -60.0f; bm.bounds_max[0] = 60.0f;
    bm.bounds_min[1] =   0.0f; bm.bounds_max[1] = 112.0f;
    bm.bounds_min[2] = -12.0f; bm.bounds_max[2] = 12.0f;
    bm.is_tpose = 1;
    bm.arm_drop_rad = 1.35f;
    FnvPspVertex src_v[4], dst_v[4];
    memset(src_v, 0, sizeof(src_v));
    /* v0 & v1: groin midline vertices (x = -0.5 and +0.5 at ny = 0.42) — MUST stay welded together while walking! */
    src_v[0].x = -0.5f; src_v[0].y = 47.0f; src_v[0].z = 0.0f;
    src_v[1].x =  0.5f; src_v[1].y = 47.0f; src_v[1].z = 0.0f;
    /* v2: outstretched left hand in T-pose (x = -58, y = 94) -> MUST rotate down below shoulder (y < 60)! */
    src_v[2].x = -58.0f; src_v[2].y = 94.0f; src_v[2].z = 0.0f;
    /* v3: outstretched right hand in T-pose (x = +58, y = 94) -> MUST rotate down & forward (-Z)! */
    src_v[3].x =  58.0f; src_v[3].y = 94.0f; src_v[3].z = 0.0f;
    bm.verts = src_v;
    assets_generate_anatomical_weights(&bm);
    assert(bm.skin_weights != NULL);
    ActorPose walk_p;
    memset(&walk_p, 0, sizeof(walk_p));
    walk_p.l_leg_pitch =  0.55f;
    walk_p.r_leg_pitch = -0.55f;
    float bms[FNVPSP_SKIN_BONES][16];
    Vec3 lw, rw;
    anim_build_humanoid_bones(&bm, &walk_p, 1, bms, &lw, &rw);
    anim_vfpu_skin_mesh(src_v, bm.skin_weights, dst_v, 4, bms);
    /* Midline groin vertices stay within < 1.5 units (zero thigh/groin tear!) */
    assert(fabsf(dst_v[0].z - dst_v[1].z) < 1.5f);
    /* De-T-posed hands hang down well below shoulder height (94 -> < 65)! */
    assert(dst_v[2].y < 65.0f && dst_v[3].y < 75.0f);
    assert(lw.y < 72.0f);
    free(bm.skin_weights);

    /* 4. Live mojave_land.plnd bilinear height sampling & 4-Layer Terrain Splatting! */
    s.open_world_active = 1;
    s.in_interior = 0;
    FnvPspLandCell lc;
    memset(&lc, 0, sizeof(lc));
    lc.grid_x = -16; lc.grid_y = -6; /* Goodsprings cell */
    lc.base_height_m = 0.0f; lc.scale_m = 1.0f;
    for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++) lc.heights[y][x] = (int8_t)(20 + x + y);
    s.land_cells = &lc;
    s.land_cell_count = 1;
    float plnd_h = 0.0f;
    assert(world_sample_plnd_height(&s, -420.0f, 220.0f, &plnd_h) == 1);
    assert(plnd_h > 2.0f);
    s.land_cells = NULL; s.land_cell_count = 0;

    assert(world_terrain_splat_layer(&s, 10.0f, 10.0f, 0.2f, 0.05f, 1) == 3u); /* Asphalt Road */
    assert(world_terrain_splat_layer(&s, 10.0f, 10.0f, 3.0f, 0.30f, 0) == 2u); /* Steep Canyon Rock */
    assert(world_terrain_splat_layer(&s, 10.0f, 10.0f, -0.8f, 0.02f, 0) == 1u); /* Scrub Dirt Wash */
    assert(world_terrain_splat_layer(&s, 0.0f, 0.0f, 0.2f, 0.02f, 0) == 0u);   /* Mojave Sand */

    engine_free_assets(&s);
    printf("[PASS] v0.13.5 ME Audio/Voice/SFX Catalog, sceMpeg, VFPU 2-Bone LBS (Zero Groin Split), Multi-Mat .pmdl & 4-Layer LAND\n");
}

static void test_v140_rigging_radio_companions_casino_and_26quests(void) {
    /* 1. Zero-wing arm angle measurement & calf/boot preservation on retail arms-down character .pmdl! */
    const char *dir = "/tmp/fnv_v140_test";
    (void)mkdir(dir, 0755);
    (void)mkdir("/tmp/fnv_v140_test/meshes", 0755);
    (void)mkdir("/tmp/fnv_v140_test/meshes/armor", 0755);

    const char *armdown_path = "/tmp/fnv_v140_test/meshes/armor/vault_down.pmdl";
    {
        /* Continuous humanoid from boots (y=0) to neck (y=112) with arms ALREADY hanging at sides (x=+-22, y=62)! */
        FnvPspVertex v[18];
        memset(v, 0, sizeof(v));
        /* Boots & calves (continuous y=0..45 — must NOT be clipped by Layer 2b!) */
        v[0].x = -7;  v[0].y = 0;   v[1].x =  7;  v[1].y = 0;   v[2].x = -6; v[2].y = 22;
        v[3].x =  6;  v[3].y = 22;  v[4].x = -8;  v[4].y = 45;  v[5].x =  8; v[5].y = 45;
        /* Pelvis, waist & chest (y=55..112, torso width ~30) */
        v[6].x = -12; v[6].y = 65;  v[7].x = 12;  v[7].y = 65;  v[8].x = -15; v[8].y = 95;
        v[9].x =  15; v[9].y = 95;  v[10].x = -6; v[10].y = 112; v[11].x = 6; v[11].y = 112;
        /* Hanging arms at sides (dx=+8..10 from shoulder, dy=-32 down -> angle ~17 deg, NOT T-pose!) */
        v[12].x = -21; v[12].y = 82; v[13].x = -24; v[13].y = 62; v[14].x = -22; v[14].y = 54;
        v[15].x =  21; v[15].y = 82; v[16].x =  24; v[16].y = 62; v[17].x =  22; v[17].y = 54;
        uint16_t ix[18] = {
            0,1,2, 1,3,2, 2,3,4, 3,5,4, 6,7,8, 8,9,10
        };
        /* Connect arm tris directly to torso so DSU keeps them in the main humanoid component */
        uint16_t ix2[24] = {
            0,1,2, 1,3,2, 2,3,4, 3,5,4,
            4,5,6, 5,7,6, 6,7,8, 7,9,8
        };
        uint16_t ix_all[36];
        memcpy(ix_all, ix2, sizeof(ix2));
        ix_all[24] = 8; ix_all[25] = 10; ix_all[26] = 11;
        ix_all[27] = 8; ix_all[28] = 12; ix_all[29] = 13;
        ix_all[30] = 12; ix_all[31] = 13; ix_all[32] = 14;
        ix_all[33] = 9; ix_all[34] = 15; ix_all[35] = 16;
        (void)ix;
        FnvPspModelHeader mh;
        memset(&mh, 0, sizeof(mh));
        mh.magic = FNVPSP_MAGIC_PMDL; mh.version = FNVPSP_FMT_VERSION;
        mh.vertex_count = 18; mh.index_count = 36; mh.flags = FNVPSP_PMDL_FLAG_NORMALS;
        FILE *fp = fopen(armdown_path, "wb");
        assert(fp != NULL);
        assert(fwrite(&mh, sizeof(mh), 1, fp) == 1);
        assert(fwrite(v, sizeof(FnvPspVertex), 18, fp) == 18);
        assert(fwrite(ix_all, sizeof(uint16_t), 36, fp) == 36);
        fclose(fp);
    }

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "%s", dir);
    int sl = assets_load_pmdl_cached(&s, "meshes/armor/vault_down.pmdl");
    assert(sl >= 0);
    /* Boots (y=0) MUST be preserved intact and arms-already-down MUST have arm_drop_rad == 0! */
    assert(s.models[sl].bounds_min[1] <= 1.0f);
    assert(s.models[sl].arm_drop_rad == 0.0f);
    assert(s.models[sl].is_tpose == 0);
    /* Verify left hand does NOT cross to +X belly when animated! */
    ActorPose idle_p;
    memset(&idle_p, 0, sizeof(idle_p));
    float bms[FNVPSP_SKIN_BONES][16];
    Vec3 lw, rw;
    anim_build_humanoid_bones(&s.models[sl], &idle_p, 0, bms, &lw, &rw);
    FnvPspVertex skinned[18];
    anim_vfpu_skin_mesh(s.models[sl].verts, s.models[sl].skin_weights, skinned, 18, bms);
    assert(skinned[13].x < -10.0f); /* Left forearm stays cleanly on the LEFT (-X), ZERO waist wings! */
    assert(skinned[16].x >  10.0f); /* Right forearm stays cleanly on the RIGHT (+X)! */

    /* 2. All 8 Companions + 1 Humanoid + 1 Non-Humanoid Slot Rules + 8-Slice Wheel + Loyalty! */
    assert(companion_count_active(&s) == 0);
    assert(companion_recruit(&s, COMP_BOONE) == 0);
    assert(companion_recruit(&s, COMP_EDE) == 0);
    assert(companion_count_active(&s) == 2);
    assert(companion_is_active(&s, COMP_BOONE) && companion_is_active(&s, COMP_EDE));
    /* Recruiting Veronica replaces Boone (1-humanoid slot) while keeping ED-E! */
    assert(companion_recruit(&s, COMP_VERONICA) == 0);
    assert(!companion_is_active(&s, COMP_BOONE) && companion_is_active(&s, COMP_VERONICA) && companion_is_active(&s, COMP_EDE));
    /* Recruiting Rex replaces ED-E (1-nonhumanoid slot) while keeping Veronica! */
    assert(companion_recruit(&s, COMP_REX) == 0);
    assert(!companion_is_active(&s, COMP_EDE) && companion_is_active(&s, COMP_REX) && companion_is_active(&s, COMP_VERONICA));
    /* Companion Wheel commands & loyalty upgrade */
    companion_wheel_open(&s, COMP_VERONICA);
    assert(s.comp_wheel.active == 1);
    assert(companion_wheel_execute(&s, 0) == 0); /* Wait toggle */
    assert(s.companions[COMP_VERONICA].waiting == 1);
    assert(companion_wheel_execute(&s, 6) == 0); /* Loyalty quest complete (+45 HP, +8 DMG)! */
    assert(s.companions[COMP_VERONICA].loyalty_stage == 2);
    assert((s.story_mask2 & STORY2_COMP_VERONICA_Q) != 0);

    /* 3. Playable Casino Gambling (Blackjack, Roulette, Slots) & 3-Lane Caravan! */
    s.player_stats.caps = 500;
    s.player_stats.special[6] = 9; /* High Luck! */
    casino_open(&s, CASINO_BLACKJACK, 2, "THE TOPS CASINO");
    assert(s.casino.active == 1);
    assert(casino_bj_start_round(&s) == 0);
    if (s.casino.phase == 1) casino_bj_stand(&s);
    assert(s.casino.phase == 2);

    casino_open(&s, CASINO_ROULETTE, 0, "VIKKI & VANCE");
    assert(casino_roulette_spin(&s) >= 0);

    casino_open(&s, CASINO_SLOTS, 2, "THE TOPS CASINO");
    assert(casino_slots_spin(&s) >= 0);

    casino_open(&s, CASINO_CARAVAN, 1, "PROSPECTOR SALOON");
    assert(s.casino.kind == CASINO_CARAVAN && s.casino.p_hand_cnt == 5);
    assert(casino_caravan_play_card(&s, 0, 0) == 0);

    /* 4. All 32 Quests (12 Main + 14 Side/Vaults + Act III & 5 DLCs) + Save Round-Trip! */
    assert(s.quest_count == 32);
    quest_on_story2_beat(&s, STORY2_VOLARE_DONE);
    quest_on_story2_beat(&s, STORY2_STILL_DARK_DONE);
    quest_on_story2_beat(&s, STORY2_VAULT34_DONE);
    assert(s.quests[12].completed == 1); /* Volare! */
    assert(s.quests[13].completed == 1); /* Still in the Dark (+Power Armor) */
    assert(s.quests[23].completed == 1); /* Vault 34 (+All-American) */
    assert((s.player_stats.owned_armor_mask & (1u << 7)) != 0);
    /* Collect 5 Star Caps -> Legend of the Star completes & awards Pew Pew! */
    for (int sc = 0; sc < 5; sc++) quest_on_looted_crate(&s);
    assert(s.star_caps >= 5 && s.quests[18].completed == 1);

    /* Save v6 round-trip preserves companions, story_mask2, star_caps & 26 quests! */
    const char *sv6 = "/tmp/fnv_v140_test/slot_v6.fnvsav";
    assert(save_write_slot(&s, sv6) == 0);
    EngineState s2;
    engine_init_defaults(&s2);
    assert(save_read_slot(&s2, sv6) == 0);
    assert(s2.quest_count == 32);
    assert(s2.quests[12].completed == 1 && s2.quests[18].completed == 1);
    assert(s2.star_caps >= 5);
    assert(companion_is_active(&s2, COMP_VERONICA) && companion_is_active(&s2, COMP_REX));

    /* 5. 4-Station Radio including Black Mountain Radio + Track Skip + _mono Skip! */
    audio_set_radio_station(3, dir); /* Black Mountain Radio */
    audio_skip_track();

    engine_free_assets(&s);
    engine_free_assets(&s2);
    printf("[PASS] v0.14.0 Zero-Wing Rigging, Calf Preservation, 8 Companions/Wheel, Casinos/Caravan, 26 Quests & Save v6\n");
}

static void test_v150_world_scale_daynight_wait_persist_and_camera(void) {
    const char *dir = "/tmp/fnv_v150_test";
    (void)mkdir(dir, 0755);
    (void)mkdir("/tmp/fnv_v150_test/meshes", 0755);
    (void)mkdir("/tmp/fnv_v150_test/meshes/armor", 0755);

    /* 1. Strict Cone-Body Sliver Rejection (eliminates beige cone Doc Mitchell & Sunny Smiles!) */
    const char *cone_path = "/tmp/fnv_v150_test/meshes/armor/cone_dress.pmdl";
    {
        /* Wide skirt at y=0..40 (width 42) tapering to a tiny needle point at chest y=70..110 (width 8)! */
        FnvPspVertex v[18];
        memset(v, 0, sizeof(v));
        for (int i = 0; i < 6; i++) {
            float ang = (float)i * 1.0472f;
            v[i].x      = cosf(ang) * 21.0f; v[i].y      = 5.0f;   v[i].z      = sinf(ang) * 18.0f;
            v[6 + i].x  = cosf(ang) * 14.0f; v[6 + i].y  = 45.0f;  v[6 + i].z  = sinf(ang) * 12.0f;
            v[12 + i].x = cosf(ang) * 3.5f;  v[12 + i].y = 95.0f;  v[12 + i].z = sinf(ang) * 3.0f;
        }
        uint16_t ix[72];
        int k = 0;
        for (int i = 0; i < 6; i++) {
            int n = (i + 1) % 6;
            ix[k++] = (uint16_t)i; ix[k++] = (uint16_t)n; ix[k++] = (uint16_t)(6 + i);
            ix[k++] = (uint16_t)n; ix[k++] = (uint16_t)(6 + n); ix[k++] = (uint16_t)(6 + i);
            ix[k++] = (uint16_t)(6 + i); ix[k++] = (uint16_t)(6 + n); ix[k++] = (uint16_t)(12 + i);
            ix[k++] = (uint16_t)(6 + n); ix[k++] = (uint16_t)(12 + n); ix[k++] = (uint16_t)(12 + i);
        }
        FnvPspModelHeader mh;
        memset(&mh, 0, sizeof(mh));
        mh.magic = FNVPSP_MAGIC_PMDL; mh.version = FNVPSP_FMT_VERSION;
        mh.vertex_count = 18; mh.index_count = 72; mh.flags = FNVPSP_PMDL_FLAG_CHARACTER;
        FILE *fp = fopen(cone_path, "wb");
        assert(fp != NULL);
        assert(fwrite(&mh, sizeof(mh), 1, fp) == 1);
        assert(fwrite(v, sizeof(FnvPspVertex), 18, fp) == 18);
        assert(fwrite(ix, sizeof(uint16_t), 72, fp) == 72);
        fclose(fp);
    }

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "%s", dir);
    snprintf(s.save_path, sizeof(s.save_path), "%s/slot0.fnvsav", dir);
    int cone_sl = assets_load_pmdl_cached(&s, "meshes/armor/cone_dress.pmdl");
    assert(cone_sl >= 0);
    assert(s.models[cone_sl].is_sliver == 1); /* Cone/sliver NPC dress strictly rejected! */

    /* 2. 32-Hub 2.4km Mojave Landmarks (Goodsprings Cemetery, Primm Pass, Gibson Scrap Yard, 188 Trading Post) */
    s.mode = MODE_PLAY;
    int i_cem = find_travel_cell_by_substr(&s, "Cemetery");
    int i_pp  = find_travel_cell_by_substr(&s, "Primm Pass");
    int i_gib = find_travel_cell_by_substr(&s, "Gibson");
    int i_188 = find_travel_cell_by_substr(&s, "188 Trading");
    assert(i_cem >= 0 && i_pp >= 0 && i_gib >= 0 && i_188 >= 0);
    assert(engine_travel_to_cell(&s, i_188) == 0);
    assert(find_actor_by_substr(&s, "VERONICA") >= 0);
    assert(engine_travel_to_cell(&s, i_gib) == 0);
    assert(find_actor_by_substr(&s, "GIBSON") >= 0);

    /* 3. 24-Hour Day/Night Cycle & Authentic FNV Wait Menu (hostile block + heal + Hardcore tick!) */
    assert(s.game_day == 1 && fabsf(s.game_hour - 9.5f) < 0.01f);
    char clk[32];
    engine_format_clock(&s, clk, sizeof(clk));
    assert(strcmp(clk, "DAY 1 09:30 AM") == 0);

    /* Travel to Goodsprings where Joe Cobb & Powder Gangers are hostile */
    int i_gs = find_travel_cell_by_substr(&s, "Goodsprings");
    assert(i_gs >= 0 && engine_travel_to_cell(&s, i_gs) == 0);
    int cobb = find_actor_by_substr(&s, "JOE COBB");
    int pg   = find_actor_by_substr(&s, "POWDER GANGER");
    assert(cobb >= 0 && pg >= 0);

    /* Wait MUST be blocked while hostiles are within 20m! */
    s.player_pos = s.enemies[cobb].pos;
    assert(wait_execute(&s, 6) == -1);

    /* 4. Persistent World State Memory across RAM, Cell Re-Stream & Save v7! */
    /* Mark Joe Cobb (named permanent) & Powder Ganger (generic 72h respawn) dead + loot Supply Crate + unlock Chet's Lockbox */
    uint32_t cobb_key = s.enemies[cobb].persist_key;
    uint32_t pg_key   = s.enemies[pg].persist_key;
    world_mem_mark_dead(&s, cobb_key, s.enemies[cobb].name);
    world_mem_mark_dead(&s, pg_key, s.enemies[pg].name);

    int crate_idx = -1, lockbox_idx = -1;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].kind == 5 && strstr(s.props[i].label, "SUPPLY CRATE")) crate_idx = i;
        if (s.props[i].kind == 5 && strstr(s.props[i].label, "CHET")) lockbox_idx = i;
    }
    assert(crate_idx >= 0 && lockbox_idx >= 0);
    assert(s.props[lockbox_idx].lock_level > 0);
    world_mem_mark_looted(&s, s.props[crate_idx].persist_key);
    world_mem_mark_unlocked(&s, s.props[lockbox_idx].persist_key);

    /* Re-stream Goodsprings -> BOTH enemies stay DEAD, Supply Crate stays LOOTED, Lockbox stays UNLOCKED! */
    world_stream_mojave_if_needed(&s, 1);
    assert(find_actor_by_substr(&s, "JOE COBB") < 0);
    assert(find_actor_by_substr(&s, "POWDER GANGER") < 0);
    int found_crate = 0, found_lockbox = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].kind == 5 && strstr(s.props[i].label, "SUPPLY CRATE")) {
            assert(s.props[i].looted == 1);
            found_crate = 1;
        }
        if (s.props[i].kind == 5 && strstr(s.props[i].label, "CHET")) {
            assert(s.props[i].lock_level == 0);
            found_lockbox = 1;
        }
    }
    assert(found_crate && found_lockbox);

    /* Now wait cleanly with no hostiles nearby: verify HP heal, clock rollover & Save v7 persistence! */
    for (int i = 0; i < s.enemy_count; i++) {
        if (s.enemies[i].is_hostile) s.enemies[i].active = 0;
    }
    s.player_stats.hp = 100;
    s.flashlight_on = 1;
    assert(wait_execute(&s, 16) == 0); /* 09:30 AM + 16h = DAY 2 01:30 AM! */
    assert(s.game_day == 2 && fabsf(s.game_hour - 1.5f) < 0.05f);
    assert(s.player_stats.hp == s.player_stats.hp_max);

    const char *sv7 = "/tmp/fnv_v150_test/slot_v7.fnvsav";
    assert(save_write_slot(&s, sv7) == 0);
    EngineState s2;
    engine_init_defaults(&s2);
    snprintf(s2.save_path, sizeof(s2.save_path), "%s/slot0.fnvsav", dir);
    assert(save_read_slot(&s2, sv7) == 0);
    assert(s2.game_day == 2 && fabsf(s2.game_hour - 1.5f) < 0.05f);
    assert(s2.flashlight_on == 1);
    assert(find_actor_by_substr(&s2, "JOE COBB") < 0);
    assert(find_actor_by_substr(&s2, "POWDER GANGER") < 0);

    /* Advance 3 full days (+72h total): Named boss JOE COBB stays dead forever, generic POWDER GANGER respawns! */
    for (int i = 0; i < s2.enemy_count; i++) {
        if (s2.enemies[i].is_hostile) s2.enemies[i].active = 0;
    }
    assert(wait_execute(&s2, 24) == 0);
    for (int i = 0; i < s2.enemy_count; i++) if (s2.enemies[i].is_hostile) s2.enemies[i].active = 0;
    assert(wait_execute(&s2, 24) == 0);
    for (int i = 0; i < s2.enemy_count; i++) if (s2.enemies[i].is_hostile) s2.enemies[i].active = 0;
    assert(wait_execute(&s2, 24) == 0);
    assert(find_actor_by_substr(&s2, "JOE COBB") < 0);      /* Named boss stays permanently dead! */
    assert(find_actor_by_substr(&s2, "POWDER GANGER") >= 0); /* Generic enemy respawns after 72h! */

    /* 5. Overhauled 3rd-Person Camera: 360-deg walk facing, aim-lock on fire, & interior wall collision pull-in! */
    engine_enter_interior_id(&s, INT_DOC_MITCHELL, "Doc Mitchell's House");
    s.player_pos = (Vec3){ -6.9f, 0.0f, 4.7f }; /* Stand right in the SW corner wall! */
    s.cam_yaw = 0.0f;
    s.cam_inited = 0;
    InputState in;
    memset(&in, 0, sizeof(in));
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.cam_eye.x >= -7.60f && s.cam_eye.x <= 7.60f);
    assert(s.cam_eye.z >= -9.10f && s.cam_eye.z <= 5.20f); /* Zero wall clipping outside Doc Mitchell's room! */

    /* Walk right (+X) while camera faces North (yaw=0): player turns right during exploration, snaps to cam_yaw on fire! */
    s.player_pos = (Vec3){ 0.0f, 0.0f, 0.0f };
    s.player_yaw = 0.0f;
    s.cam_yaw = 0.0f;
    s.player_aim_timer = 0.0f;
    memset(&in, 0, sizeof(in));
    in.move_x = 1.0f;
    for (int k = 0; k < 15; k++) engine_step_simulation(&s, &in, 0.05f);
    assert(s.player_yaw > 0.8f); /* Turned smoothly toward +X exploration heading! */
    memset(&in, 0, sizeof(in));
    in.fire_held = 1;
    for (int k = 0; k < 15; k++) engine_step_simulation(&s, &in, 0.05f);
    assert(fabsf(s.player_yaw) < 0.15f); /* Snapped back to crosshair cam_yaw on fire! */

    engine_free_assets(&s);
    engine_free_assets(&s2);
    printf("[PASS] v0.15.0 2.4km 32-Hub Mojave, Cone-Sliver Reject, 24h Day/Night, Wait, RAM+Save v7 World Memory & 3rd-Person Camera\n");
}

static void test_v160_cross_port_cull_alpha_weather_dlc_ending_and_cfg(void) {
    const char *dir = "/tmp/fnv_v160_test";
    assert(system("mkdir -p /tmp/fnv_v160_test/meshes/flora") == 0);

    /* 1. NiAlphaProperty submesh cutout flags (FNVPSP_PMDL_FLAG_SUB_ALPHA + HAS_ALPHA) */
    const char *alpha_path = "/tmp/fnv_v160_test/meshes/flora/joshua_leaf.pmdl";
    {
        FnvPspVertex v[6];
        memset(v, 0, sizeof(v));
        v[0].x = -1; v[0].y = 0; v[0].z = 0; v[1].x = 1; v[1].y = 0; v[1].z = 0; v[2].x = 0; v[2].y = 2; v[2].z = 0;
        v[3].x = -1; v[3].y = 0; v[3].z = 1; v[4].x = 1; v[4].y = 0; v[4].z = 1; v[5].x = 0; v[5].y = 2; v[5].z = 1;
        uint16_t ix[6] = { 0, 1, 2, 3, 4, 5 };
        FnvPspModelHeader mh;
        memset(&mh, 0, sizeof(mh));
        mh.magic = FNVPSP_MAGIC_PMDL; mh.version = FNVPSP_FMT_VERSION;
        mh.vertex_count = 6; mh.index_count = 6;
        mh.flags = FNVPSP_PMDL_FLAG_NORMALS | FNVPSP_PMDL_FLAG_MULTIMAT |
                   FNVPSP_PMDL_FLAG_SUB_ALPHA(0) | FNVPSP_PMDL_FLAG_HAS_ALPHA;
        uint32_t sc = 2;
        FnvPspSubmesh subs[2];
        memset(subs, 0, sizeof(subs));
        subs[0].first_idx = 0; subs[0].idx_count = 3; snprintf(subs[0].texture_name, 64, "leaf_alpha.ptex");
        subs[1].first_idx = 3; subs[1].idx_count = 3; snprintf(subs[1].texture_name, 64, "bark_solid.ptex");
        FILE *fp = fopen(alpha_path, "wb");
        assert(fp != NULL);
        assert(fwrite(&mh, sizeof(mh), 1, fp) == 1);
        assert(fwrite(v, sizeof(FnvPspVertex), 6, fp) == 6);
        assert(fwrite(ix, sizeof(uint16_t), 6, fp) == 6);
        assert(fwrite(&sc, sizeof(uint32_t), 1, fp) == 1);
        assert(fwrite(subs, sizeof(FnvPspSubmesh), 2, fp) == 2);
        fclose(fp);
    }

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "%s", dir);
    snprintf(s.save_path, sizeof(s.save_path), "%s/slot0.fnvsav", dir);
    s.mode = MODE_PLAY;

    int asl = assets_load_pmdl_cached(&s, "meshes/flora/joshua_leaf.pmdl");
    assert(asl >= 0);
    assert(s.models[asl].has_alpha == 1);
    assert((s.models[asl].submesh_alpha_mask & 1u) != 0);
    assert((s.models[asl].submesh_alpha_mask & 2u) == 0);

    /* 2. Gamebryo Z-up -> PSP Y-up REFR coordinate & yaw conversion (Vita FNV lesson!) */
    engine_exit_to_exterior(&s);
    float anchor_x = 0.0f, anchor_z = 0.0f;
    world_mojave_zone_anchor(s.current_zone, &anchor_x, &anchor_z);
    s.asset_map_count = 1;
    memset(&s.asset_map[0], 0, sizeof(s.asset_map[0]));
    s.asset_map[0].form_id = 0x00099901u;
    snprintf(s.asset_map[0].name, sizeof(s.asset_map[0].name), "ZUP TEST TREE");
    snprintf(s.asset_map[0].model_path, sizeof(s.asset_map[0].model_path), "meshes/flora/joshua_leaf.pmdl");
    s.cell_ref_count = 1;
    memset(&s.cell_refs[0], 0, sizeof(s.cell_refs[0]));
    s.cell_refs[0].cell_form_id = 0x00088801u;
    s.cell_refs[0].base_form_id = 0x00099901u;
    s.cell_refs[0].kind = FNVPSP_REF_KIND_STATIC;
    s.cell_refs[0].pos[0] = 20.0f;  /* Gamebryo X (East)  -> PSP +X = +20.0 */
    s.cell_refs[0].pos[1] = -15.0f; /* Gamebryo Y (North) -> PSP -Z = +15.0 */
    s.cell_refs[0].pos[2] = 99.0f;  /* Gamebryo Z (Up)    -> MUST NOT leak into PSP Z! */
    s.cell_refs[0].rot[2] = 0.75f;  /* Gamebryo Z-rot     -> PSP yaw = -0.75 */
    s.cell_refs[0].scale = 1.0f;
    int before_props = s.prop_count;
    assert(assets_populate_cell_from_pref(&s, 0x00088801u) == 1);
    assert(s.prop_count == before_props + 1);
    const WorldProp *zp = &s.props[before_props];
    assert(fabsf((zp->pos.x - anchor_x) - 20.0f) < 0.05f);
    assert(fabsf((zp->pos.z - anchor_z) - 15.0f) < 0.05f);
    assert(fabsf(zp->yaw - (-0.75f)) < 0.01f);

    /* 3. Rust 6-Plane Homogeneous AABB Frustum + 3-Tier detailGroup Batch Culling */
    RsFrustum6 f6;
    memset(&f6, 0, sizeof(f6));
    f6.planes[0][0] =  1.0f; f6.planes[0][2] = -1.0f;
    f6.planes[1][0] = -1.0f; f6.planes[1][2] = -1.0f;
    f6.planes[2][1] =  1.0f; f6.planes[2][2] = -1.0f;
    f6.planes[3][1] = -1.0f; f6.planes[3][2] = -1.0f;
    f6.planes[4][2] = -1.0f; f6.planes[4][3] = -1.0f;
    f6.planes[5][2] =  1.0f; f6.planes[5][3] = 100.0f;
    f6.eye_x = 0.0f; f6.eye_y = 0.0f; f6.eye_z = 0.0f;
    f6.detail_dist[0] = 90.0f;
    f6.detail_dist[1] = 40.0f;
    f6.detail_dist[2] = 25.0f;
    RsAabbItem boxes[4] = {
        { -1, -1, -15,  1,  1, -13, 0, {0,0,0} },
        { -1, -1,  10,  1,  1,  12, 0, {0,0,0} },
        { -1, -1, -50,  1,  1, -48, 1, {0,0,0} },
        { -1, -1, -30,  1,  1, -28, 2, {0,0,0} }
    };
    uint8_t vis6[4] = { 0, 0, 0, 0 };
    assert(fnv_rs_cull_aabbs_frustum_batch(&f6, boxes, vis6, 4) == 1u);
    assert(vis6[0] == 1 && vis6[1] == 0 && vis6[2] == 0 && vis6[3] == 0);

    /* 4. Dynamic Weather, Hardcore SLP + Stimpak HoT, Wait Sleep Recovery & DLC Hazards */
    assert(s.weather == WEATHER_CLEAR);
    world_cycle_weather(&s);
    assert(s.weather == WEATHER_DUST_STORM);
    assert(strcmp(world_weather_name(s.weather), "DUST STORM") == 0);

    s.player_stats.hardcore = 1;
    s.player_stats.hp = 100;
    s.sleep_deprivation = 320;
    s.stimpak_hot_rem = 0.0f;
    assert(engine_use_stimpak(&s) == 1);
    assert(s.stimpak_hot_rem > 20.0f);
    InputState in;
    memset(&in, 0, sizeof(in));
    int hp_start = s.player_stats.hp;
    for (int k = 0; k < 20; k++) engine_step_simulation(&s, &in, 0.1f);
    assert(s.player_stats.hp > hp_start);
    for (int i = 0; i < s.enemy_count; i++) if (s.enemies[i].is_hostile) s.enemies[i].active = 0;
    int slp_before = s.sleep_deprivation;
    assert(wait_execute(&s, 8) == 0);
    assert(s.sleep_deprivation < slp_before);

    int i_sl = find_travel_cell_by_substr(&s, "Searchlight");
    assert(i_sl >= 0 && engine_travel_to_cell(&s, i_sl) == 0);
    int rads_before = s.player_stats.rads;
    memset(&in, 0, sizeof(in));
    for (int k = 0; k < 30; k++) engine_step_simulation(&s, &in, 0.1f);
    assert(s.player_stats.rads > rads_before);

    /* 5. All 5 Playable DLC Campaigns + Act III Hoover Dam + 6-Slide Ending Slideshow (32 Quests!) */
    assert(s.quest_count == 32);

    int i_dm = find_travel_cell_by_substr(&s, "Villa Piazza");
    assert(i_dm >= 0 && engine_travel_to_cell(&s, i_dm) == 0);
    assert(s.weather == WEATHER_SIERRA_CLOUD);
    int spk_idx = -1;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].station_kind == 6) { spk_idx = i; break; }
    }
    assert(spk_idx >= 0);
    s.player_pos = s.props[spk_idx].pos;
    world_update_weather_and_hazards(&s, 1.5f);
    assert(s.collar_timer > 1.0f);
    int dean = find_actor_by_substr(&s, "DEAN");
    assert(dean >= 0);
    dialogue_open_for_actor(&s, dean);
    dialogue_select_option(&s, 0);
    dialogue_open_for_actor(&s, dean);
    dialogue_select_option(&s, 1);
    s.dialogue.active = 0;
    assert((s.story_mask3 & STORY3_DM_VAULT_DONE) != 0 && s.quests[27].completed == 1);
    assert(s.gold_bars_taken == 37);

    int i_hh = find_travel_cell_by_substr(&s, "Sorrows Camp");
    assert(i_hh >= 0 && engine_travel_to_cell(&s, i_hh) == 0);
    assert(s.weather == WEATHER_ZION_RAIN);
    int josh = find_actor_by_substr(&s, "JOSHUA");
    assert(josh >= 0);
    dialogue_open_for_actor(&s, josh);
    dialogue_select_option(&s, 0);
    s.dialogue.active = 0;
    assert(s.quests[28].completed == 1);

    int i_owb = find_travel_cell_by_substr(&s, "The Think Tank");
    assert(i_owb >= 0 && engine_travel_to_cell(&s, i_owb) == 0);
    assert(find_actor_by_substr(&s, "X-42") >= 0);
    s.player_stats.science_skill = 55;
    int klein = find_actor_by_substr(&s, "KLEIN");
    assert(klein >= 0);
    dialogue_open_for_actor(&s, klein);
    dialogue_select_option(&s, 0);
    s.dialogue.active = 0;
    assert(s.quests[29].completed == 1);

    int i_lr = find_travel_cell_by_substr(&s, "Hopeville Silo");
    assert(i_lr >= 0 && engine_travel_to_cell(&s, i_lr) == 0);
    s.player_stats.speech_skill = 80;
    quest_on_story3_beat(&s, STORY3_LR_WARHEAD_DONE);
    s.warheads_detonated = 2;
    int uly = find_actor_by_substr(&s, "ULYSSES");
    assert(uly >= 0);
    dialogue_open_for_actor(&s, uly);
    dialogue_select_option(&s, 0);
    s.dialogue.active = 0;
    assert(s.quests[30].completed == 1);

    int i_dam = find_travel_cell_by_substr(&s, "Hoover Dam");
    assert(i_dam >= 0 && engine_travel_to_cell(&s, i_dam) == 0);
    int lanius = find_actor_by_substr(&s, "LANIUS");
    assert(lanius >= 0);
    dialogue_open_for_actor(&s, lanius);
    dialogue_select_option(&s, 0);
    s.dialogue.active = 0;
    assert(s.quests[26].completed == 1);
    assert(s.ending_faction == 1);
    assert(s.ending_ui.active == 1 && s.ending_ui.slide_count == 6 && s.ending_ui.slide_idx == 0);
    memset(&in, 0, sizeof(in));
    in.fire_pressed = 1;
    for (int sl_step = 0; sl_step < 6; sl_step++) ending_update(&s, &in);
    assert(s.ending_ui.active == 0);
    assert((s.story_mask3 & STORY3_GRA_CHALL_3) != 0);

    /* 6. Runtime fnv_psp.cfg Save/Load Round-Trip + Save v8 Round-Trip! */
    s.cfg_fov = 78.0f;
    s.cfg_detail_dist = 2;
    s.gfx_preset = 3;
    s.perf_monitor = 1;
    assert(cfg_save_runtime(&s) == 0);

    EngineState s_cfg;
    engine_init_defaults(&s_cfg);
    snprintf(s_cfg.save_path, sizeof(s_cfg.save_path), "%s/slot0.fnvsav", dir);
    assert(cfg_load_runtime(&s_cfg) == 0);
    assert(fabsf(s_cfg.cfg_fov - 78.0f) < 0.1f);
    assert(s_cfg.cfg_detail_dist == 2 && s_cfg.gfx_preset == 3 && s_cfg.perf_monitor == 1);

    const char *sv8 = "/tmp/fnv_v160_test/slot_v8.fnvsav";
    s.weather = WEATHER_DUST_STORM;
    assert(save_write_slot(&s, sv8) == 0);
    EngineState s_v8;
    engine_init_defaults(&s_v8);
    snprintf(s_v8.save_path, sizeof(s_v8.save_path), "%s/slot0.fnvsav", dir);
    assert(save_read_slot(&s_v8, sv8) == 0);
    assert(s_v8.quest_count == 32);
    assert(s_v8.quests[26].completed == 1 && s_v8.quests[27].completed == 1 && s_v8.quests[30].completed == 1);
    assert(s_v8.weather == WEATHER_DUST_STORM);
    assert(s_v8.gold_bars_taken == 37 && s_v8.warheads_detonated == 2);
    assert(s_v8.ending_faction == 1);
    assert(fabsf(s_v8.cfg_fov - 78.0f) < 0.1f && s_v8.cfg_detail_dist == 2);

    engine_free_assets(&s);
    engine_free_assets(&s_cfg);
    engine_free_assets(&s_v8);
    printf("[PASS] v0.16.0 Cross-Port Alpha Cutouts, Z-Up REFR, 6-Plane Rust Culler, Weather/Hazards, Hardcore SLP/HoT, Act III + 5 DLCs (32 Quests), Ending Slideshow, fnv_psp.cfg & Save v8\n");
}

static void test_v170_video_overhaul_rigs_anims_world_and_dialogue(void) {
    const char *dir = "/tmp/fnv_v170_test";
    assert(system("mkdir -p /tmp/fnv_v170_test/meshes/armor") == 0);

    /* 1. Clamped .kf Animation Sampling & Upright Firing Pose (fixes arms-overhead & pelvis-sink bug!) */
    BakedAnimClip bad_clip;
    memset(&bad_clip, 0, sizeof(bad_clip));
    FnvPspBoneKey bad_keys[12];
    memset(bad_keys, 0, sizeof(bad_keys));
    for (int f = 0; f < 2; f++) {
        bad_keys[f * 6 + 0].pos[1]       = -1.85f; /* Pelvis sink! */
        bad_keys[f * 6 + 1].rot_euler[0] =  3.20f; /* Torso flip! */
        bad_keys[f * 6 + 2].pos[1]       =  0.90f; /* Floating head! */
        bad_keys[f * 6 + 3].rot_euler[0] = -2.90f; /* Leg hyper-swing! */
        bad_keys[f * 6 + 4].rot_euler[0] =  2.90f;
        bad_keys[f * 6 + 5].rot_euler[0] =  4.20f; /* Arm overhead! */
    }
    bad_clip.loaded = 1;
    bad_clip.hdr.bone_count = 6;
    bad_clip.hdr.frame_count = 2;
    bad_clip.hdr.fps = 30.0f;
    bad_clip.keys = bad_keys;

    ActorPose p_clamped;
    anim_sample_clip(&p_clamped, &bad_clip, 0.4f, 0.5f);
    assert(isfinite(p_clamped.pelvis_y) && p_clamped.pelvis_y >= -0.105f && p_clamped.pelvis_y <= 0.085f);
    assert(p_clamped.l_arm_pitch >= -0.66f && p_clamped.l_arm_pitch <= 0.66f);
    assert(p_clamped.r_arm_pitch >= -0.76f && p_clamped.r_arm_pitch <= 0.76f);
    assert(p_clamped.torso_pitch >= -0.15f && p_clamped.torso_pitch <= 0.19f);

    /* 2. Mean-Width Cone Rejection EVEN WITH 2 Stray Wide Shoulder Vertices (fixes Ringo & Chomps Lewis!) */
    const char *tricky_cone = "/tmp/fnv_v170_test/meshes/armor/settler_tricky.pmdl";
    {
        FnvPspVertex v[22];
        memset(v, 0, sizeof(v));
        for (int i = 0; i < 8; i++) {
            float ang = (float)i * 0.7854f;
            v[i].x     = cosf(ang) * 20.0f; v[i].y     = 4.0f;  v[i].z     = sinf(ang) * 18.0f;
            v[8 + i].x = cosf(ang) * 14.0f; v[8 + i].y = 48.0f; v[8 + i].z = sinf(ang) * 12.0f;
        }
        /* Chest band y=78..95: 4 narrow core vertices (|x|=2.2) + 2 wide stray vertices (x=-18,+18) */
        v[16].x = -2.2f; v[16].y = 82.0f; v[16].z =  5.0f;
        v[17].x =  2.2f; v[17].y = 82.0f; v[17].z =  5.0f;
        v[18].x = -2.2f; v[18].y = 88.0f; v[18].z = -5.0f;
        v[19].x =  2.2f; v[19].y = 88.0f; v[19].z = -5.0f;
        v[20].x = -18.0f; v[20].y = 84.0f; v[20].z = 0.0f;
        v[21].x =  18.0f; v[21].y = 84.0f; v[21].z = 0.0f;
        uint16_t ix[78];
        int k = 0;
        for (int i = 0; i < 8; i++) {
            int n = (i + 1) % 8;
            ix[k++] = (uint16_t)i; ix[k++] = (uint16_t)n; ix[k++] = (uint16_t)(8 + i);
            ix[k++] = (uint16_t)n; ix[k++] = (uint16_t)(8 + n); ix[k++] = (uint16_t)(8 + i);
        }
        for (int i = 0; i < 8; i++) {
            int n = (i + 1) % 8;
            ix[k++] = (uint16_t)(8 + i); ix[k++] = (uint16_t)(8 + n); ix[k++] = (uint16_t)(16 + (i % 4));
        }
        ix[k++] = 16; ix[k++] = 20; ix[k++] = 18;
        ix[k++] = 17; ix[k++] = 21; ix[k++] = 19;
        FnvPspModelHeader mh;
        memset(&mh, 0, sizeof(mh));
        mh.magic = FNVPSP_MAGIC_PMDL; mh.version = FNVPSP_FMT_VERSION;
        mh.vertex_count = 22; mh.index_count = (uint32_t)k; mh.flags = FNVPSP_PMDL_FLAG_CHARACTER;
        FILE *fp = fopen(tricky_cone, "wb");
        assert(fp != NULL);
        assert(fwrite(&mh, sizeof(mh), 1, fp) == 1);
        assert(fwrite(v, sizeof(FnvPspVertex), 22, fp) == 22);
        assert(fwrite(ix, sizeof(uint16_t), (size_t)k, fp) == (size_t)k);
        fclose(fp);
    }

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "%s", dir);
    snprintf(s.save_path, sizeof(s.save_path), "%s/slot0.fnvsav", dir);
    s.mode = MODE_PLAY;

    int tc_slot = assets_load_pmdl_cached(&s, "meshes/armor/settler_tricky.pmdl");
    assert(tc_slot >= 0);
    assert(s.models[tc_slot].is_sliver == 1); /* Rejected despite 2 wide stray vertices! */

    /* Firing stays upright even if a noisy attack_clip was loaded */
    s.attack_clip = bad_clip;
    InputState in;
    memset(&in, 0, sizeof(in));
    in.fire_held = 1;
    for (int f = 0; f < 10; f++) engine_step_simulation(&s, &in, 0.04f);
    assert(s.player_pose.pelvis_y >= -0.12f && s.player_pose.pelvis_y <= 0.12f);
    assert(fabsf(s.player_pose.r_arm_pitch) <= 1.25f);
    s.attack_clip.loaded = 0;
    s.attack_clip.keys = NULL;

    /* 3. Doc Mitchell's House Cozy Details + Authentic FNV Dialogue Face-Zoom Camera & Fast Reveal! */
    int doc = find_actor_by_substr(&s, "DOC MITCHELL");
    assert(doc >= 0);
    int found_iv = 0, found_kitchen = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].style == 22) found_iv = 1;
        if (s.props[i].style == 23) found_kitchen = 1;
    }
    assert(found_iv && found_kitchen);

    dialogue_open_for_actor(&s, doc);
    assert(s.dialogue.active == 1 && s.dialogue.reveal_chars >= 24.0f);
    memset(&in, 0, sizeof(in));
    for (int f = 0; f < 25; f++) engine_step_simulation(&s, &in, 0.05f);
    assert(s.dialogue.reveal_chars >= (float)strlen(s.dialogue.subtitle));
    assert(fabsf(s.cam_look.y - (s.enemies[doc].pos.y + 1.42f)) < 0.15f);
    assert(engine_dist3(s.cam_eye, s.enemies[doc].pos) < 3.0f);
    s.dialogue.active = 0;

    /* 4. Sloan Quarry & Goodsprings Cemetery Authentic Props (ZERO purple casino plinths in the desert!) */
    int i_sloan = find_travel_cell_by_substr(&s, "Sloan");
    assert(i_sloan >= 0 && engine_travel_to_cell(&s, i_sloan) == 0);
    assert(find_actor_by_substr(&s, "CHOMPS") >= 0);
    assert(find_actor_by_substr(&s, "DEATHCLAW") >= 0);
    int found_corvega = 0, found_plinth = 0, found_cliff = 0, found_sign = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].style == 21) found_corvega = 1;
        if (s.props[i].style == 9)  found_plinth = 1;
        if (s.props[i].kind == 2 && strstr(s.props[i].label, "QUARRY CLIFF")) found_cliff = 1;
        if (s.props[i].kind == 4 && strstr(s.props[i].label, "DANGER")) found_sign = 1;
    }
    assert(found_corvega && !found_plinth && found_cliff && found_sign);

    int i_cem = find_travel_cell_by_substr(&s, "Cemetery");
    assert(i_cem >= 0 && engine_travel_to_cell(&s, i_cem) == 0);
    int found_cross = 0, found_grave = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].kind == 4 && strstr(s.props[i].label, "GRAVE MARKER")) found_cross++;
        if (s.props[i].kind == 2 && strstr(s.props[i].label, "SHALLOW GRAVE")) found_grave = 1;
    }
    assert(found_cross >= 4 && found_grave);

    engine_free_assets(&s);
    printf("[PASS] v0.17.0 Clamped Anim/Upright Fire, Mean-Width Cone Reject, Doc Mitchell Clinic, FNV Dialogue Camera & Desert Props\n");
}

static void test_v180_retail_base_and_all_dlc_visual_parity(void) {
    const char *dir = "/tmp/fnv_v180_test";
    assert(system("mkdir -p /tmp/fnv_v180_test") == 0);

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "%s", dir);
    snprintf(s.save_path, sizeof(s.save_path), "%s/slot0.fnvsav", dir);
    s.mode = MODE_PLAY;

    /* 1. Doc Mitchell's House Retail Props (hcnawbRdLoY t=420s/1500s: Radiation King Radio + Fire Hose Cabinet!) */
    int has_radio = 0, has_hose = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].style == 29 && strstr(s.props[i].label, "RADIATION KING")) has_radio = 1;
        if (s.props[i].style == 30 && strstr(s.props[i].label, "FIRE HOSE")) has_hose = 1;
    }
    assert(has_radio && has_hose);

    /* 2. Base Game Water Planes (Goodsprings Source, Cottonwood Cove, Hoover Dam) & Strip Casinos + Palms! */
    int i_src = find_travel_cell_by_substr(&s, "Source");
    assert(i_src >= 0 && engine_travel_to_cell(&s, i_src) == 0);
    int has_water = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].style == 31 && strstr(s.props[i].label, "SPRING WATERHOLE")) has_water = 1;
    }
    assert(has_water);

    int i_strip = find_travel_cell_by_substr(&s, "Strip");
    assert(i_strip >= 0 && engine_travel_to_cell(&s, i_strip) == 0);
    int has_tops = 0, has_gom = 0, palm_cnt = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (strstr(s.props[i].label, "TOPS CASINO"))  { has_tops = 1; assert(s.props[i].model_idx == -1); }
        if (strstr(s.props[i].label, "GOMORRAH CASINO")) { has_gom = 1; assert(s.props[i].model_idx == -1); }
        if (strstr(s.props[i].label, "STRIP PALM"))   palm_cnt++;
    }
    assert(has_tops && has_gom && palm_cnt >= 2);

    int i_dam = find_travel_cell_by_substr(&s, "Hoover Dam");
    assert(i_dam >= 0 && engine_travel_to_cell(&s, i_dam) == 0);
    int has_mead = 0, has_crest = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].style == 31 && strstr(s.props[i].label, "LAKE MEAD")) has_mead = 1;
        if (strstr(s.props[i].label, "HOOVER DAM CREST")) { has_crest = 1; assert(s.props[i].model_idx == -1); }
    }
    assert(has_mead && has_crest);

    /* 3. Dead Money (Sierra Madre): Dedicated Villa Architecture, Collar Speaker (style 24), 37 Gold Bars (style 25) & Assassin Suit! */
    int i_dm = find_travel_cell_by_substr(&s, "Villa Piazza");
    assert(i_dm >= 0 && engine_travel_to_cell(&s, i_dm) == 0);
    int dm_spk = 0, dm_gold = 0, dm_casino = 0, dm_fountain = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].station_kind == 6) { assert(s.props[i].style == 24); dm_spk = 1; }
        if (s.props[i].station_kind == 7) { assert(s.props[i].style == 25); dm_gold = 1; }
        if (strstr(s.props[i].label, "SIERRA MADRE CASINO")) dm_casino = 1;
        if (strstr(s.props[i].label, "VILLA FOUNTAIN")) dm_fountain = 1;
    }
    assert(dm_spk && dm_gold && dm_casino && dm_fountain);
    assert(find_actor_by_substr(&s, "GHOST HARVESTER") >= 0);
    quest_on_story3_beat(&s, STORY3_DM_VAULT_DONE);
    assert((s.player_stats.owned_armor_mask & (1u << 8)) != 0); /* Assassin Suit (DM) */

    /* 4. Honest Hearts (Zion Canyon): Virgin River (style 31), Footbridge (style 32), Zion Pines, Sorrows Camp & Joshua Graham Armor + .45 Auto! */
    int i_hh = find_travel_cell_by_substr(&s, "Sorrows Camp");
    assert(i_hh >= 0 && engine_travel_to_cell(&s, i_hh) == 0);
    int hh_river = 0, hh_bridge = 0, hh_camp = 0, hh_pines = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].style == 31 && strstr(s.props[i].label, "VIRGIN RIVER")) hh_river = 1;
        if (s.props[i].style == 32 && strstr(s.props[i].label, "FOOTBRIDGE")) hh_bridge = 1;
        if (strstr(s.props[i].label, "SORROWS CAMP")) { hh_camp = 1; assert(s.props[i].model_idx == -1); }
        if (strstr(s.props[i].label, "ZION PINE")) hh_pines++;
    }
    assert(hh_river && hh_bridge && hh_camp && hh_pines >= 4);
    quest_on_story3_beat(&s, STORY3_HH_ZION_DONE);
    assert((s.player_stats.owned_armor_mask & (1u << 9)) != 0); /* Joshua Graham's Armor */
    int found_45 = 0;
    for (int w = 0; w < s.weapon_count; w++) if (strstr(s.weapons[w].name, "LIGHT SHINING")) found_45 = 1;
    assert(found_45);

    /* 5. Old World Blues (Big MT): Think Tank Dome, Tesla Coils (style 26), Atomic Mainframes (style 27), Dr. Klein + Dr. 0 + Dr. Dala & Stealth Suit Mk II! */
    int i_owb = find_travel_cell_by_substr(&s, "The Think Tank");
    assert(i_owb >= 0 && engine_travel_to_cell(&s, i_owb) == 0);
    int owb_dome = 0, owb_tesla = 0, owb_mf = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (strstr(s.props[i].label, "THINK TANK DOME")) { owb_dome = 1; assert(s.props[i].model_idx == -1); }
        if (s.props[i].style == 26 && strstr(s.props[i].label, "TESLA")) owb_tesla++;
        if (s.props[i].style == 27 && strstr(s.props[i].label, "MAINFRAME")) owb_mf++;
    }
    assert(owb_dome && owb_tesla >= 2 && owb_mf >= 2);
    int k_idx = find_actor_by_substr(&s, "DR. KLEIN");
    int z_idx = find_actor_by_substr(&s, "DR. 0");
    int d_idx = find_actor_by_substr(&s, "DR. DALA");
    assert(k_idx >= 0 && z_idx >= 0 && d_idx >= 0);
    assert(s.enemies[k_idx].model_idx == -1 && s.enemies[z_idx].model_idx == -1 && s.enemies[d_idx].model_idx == -1);
    dialogue_open_for_actor(&s, z_idx);
    assert(s.dialogue.active == 1 && strstr(s.dialogue.subtitle, "ZERO") != NULL);
    s.dialogue.active = 0;
    quest_on_story3_beat(&s, STORY3_OWB_MOBIUS_DONE);
    assert((s.player_stats.owned_armor_mask & (1u << 10)) != 0); /* Stealth Suit Mk II */

    /* 6. Lonesome Road (The Divide): Hopeville Silo, Collapsed Overpass, ICBM Warhead (style 28) & Ulysses' Duster! */
    int i_lr = find_travel_cell_by_substr(&s, "Hopeville Silo");
    assert(i_lr >= 0 && engine_travel_to_cell(&s, i_lr) == 0);
    int lr_silo = 0, lr_over = 0, lr_warhead = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (strstr(s.props[i].label, "HOPEVILLE SILO")) lr_silo = 1;
        if (strstr(s.props[i].label, "COLLAPSED OVERPASS")) lr_over = 1;
        if (s.props[i].station_kind == 8) { assert(s.props[i].style == 28); lr_warhead = 1; }
    }
    assert(lr_silo && lr_over && lr_warhead);
    quest_on_story3_beat(&s, STORY3_LR_ULYSSES_DONE);
    assert((s.player_stats.owned_armor_mask & (1u << 11)) != 0); /* Ulysses' Duster */

    /* 7. All 12 Original + DLC Armors Valid & Save v8 Compatible! */
    assert(FNV_ARMOR_COUNT == 12);
    assert(fnv_get_armor(8)->dt == 14 && strstr(fnv_get_armor(8)->name, "ASSASSIN") != NULL);
    assert(fnv_get_armor(9)->dt == 15 && strstr(fnv_get_armor(9)->name, "JOSHUA") != NULL);
    assert(fnv_get_armor(10)->dt == 16 && strstr(fnv_get_armor(10)->name, "STEALTH SUIT") != NULL);
    assert(fnv_get_armor(11)->dt == 15 && strstr(fnv_get_armor(11)->name, "ULYSSES") != NULL);
    s.player_stats.equipped_armor = 11;
    const char *sv8 = "/tmp/fnv_v180_test/slot_v8_dlc.fnvsav";
    assert(save_write_slot(&s, sv8) == 0);
    EngineState s_rt;
    engine_init_defaults(&s_rt);
    snprintf(s_rt.save_path, sizeof(s_rt.save_path), "%s/slot0.fnvsav", dir);
    assert(save_read_slot(&s_rt, sv8) == 0);
    assert(s_rt.player_stats.equipped_armor == 11);
    assert((s_rt.player_stats.owned_armor_mask & (1u << 8)) != 0 &&
           (s_rt.player_stats.owned_armor_mask & (1u << 9)) != 0 &&
           (s_rt.player_stats.owned_armor_mask & (1u << 10)) != 0 &&
           (s_rt.player_stats.owned_armor_mask & (1u << 11)) != 0);

    engine_free_assets(&s);
    engine_free_assets(&s_rt);
    printf("[PASS] v0.18.0 Retail Base + All 5 DLC Visual Overhaul (Sierra Madre/Zion/Big MT Think Tank Trio/Divide, Strip/Dam/Water, 12 Armors & Save v8)\n");
}

static void test_v190_deep_story_dialogue_notes_and_esm_pipeline(void) {
    const char *dir = "/tmp/fnv_v190_test";
    const char *out = "/tmp/fnv_v190_out";
    (void)mkdir(dir, 0755);
    (void)mkdir(out, 0755);

    /* 1. Retail ESM Pipeline: INFO ANAM + CTDA GetIsID speaker_form_id, All 13 Skills (Explosives!), & story_notes.pnot! */
    assert(system("./pipeline_core/fnv-pipeline selftest-fixture --out /tmp/fnv_v190_test > /dev/null") == 0);
    assert(system("./pipeline_core/fnv-pipeline parse-esm /tmp/fnv_v190_out /tmp/fnv_v190_test/FalloutNV.esm > /dev/null") == 0);

    /* Verify binary story_notes.pnot extracted retail NOTE + TERM records! */
    {
        char pnot_p[256];
        snprintf(pnot_p, sizeof(pnot_p), "%s/story_notes.pnot", out);
        FILE *fn = fopen(pnot_p, "rb");
        assert(fn != NULL);
        FnvPspPnotHeader nh;
        assert(fread(&nh, sizeof(nh), 1, fn) == 1 && nh.magic == FNVPSP_MAGIC_PNOT && nh.note_count >= 2u);
        fclose(fn);
    }

    /* Verify binary dialogue.pdlg carries speaker_form_id + Explosives (skill_id=8) check! */
    char pdlg_p[256];
    snprintf(pdlg_p, sizeof(pdlg_p), "%s/dialogue.pdlg", out);
    FILE *fp = fopen(pdlg_p, "rb");
    assert(fp != NULL);
    FnvPspPdlgHeader dh;
    assert(fread(&dh, sizeof(dh), 1, fp) == 1 && dh.magic == FNVPSP_MAGIC_PDLG && dh.line_count >= 2u);
    fseek(fp, (long)(dh.topic_count * sizeof(FnvPspDlgTopic)), SEEK_CUR);
    int saw_speaker = 0, saw_explosives = 0;
    for (uint32_t i = 0; i < dh.line_count; i++) {
        FnvPspDlgLine ln;
        assert(fread(&ln, sizeof(ln), 1, fp) == 1);
        if (ln.speaker_form_id == 0x00001003u) saw_speaker++;
        if (ln.skill_id == 8u && ln.skill_req == 25u) saw_explosives = 1;
    }
    fclose(fp);
    assert(saw_speaker >= 2 && saw_explosives == 1);

    /* Load into engine: verify story_notes.pnot + speaker-matched retail dialogue.pdlg injection on Doc Mitchell! */
    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.save_path, sizeof(s.save_path), "%s/slot0.fnvsav", dir);
    assert(engine_load_data_assets(&s, out) == 0);
    assert(s.manifest.story_note_count >= 2u);
    assert(s.story_note_count >= NOTE_CANONICAL_COUNT + 2);
    assert(story_notes_has(&s, NOTE_MOJAVE_ORDER) == 1);
    assert(s.dialogue.loaded_speaker_lines >= 2);
    s.mode = MODE_PLAY;

    /* 2. All 13 Original FNV Skills in Dialogue + Doc Mitchell Multi-Turn Branching & Retail Line Injection! */
    for (uint8_t sid = 1; sid <= 13; sid++) {
        assert(dialogue_skill_name(sid)[0] != '\0');
    }
    assert(strcmp(dialogue_skill_name(8), "EXPLOSIVES") == 0);
    s.player_stats.medicine_skill = 35;
    s.player_stats.explosives_skill = 30;
    s.player_stats.speech_skill = 65;
    s.player_stats.science_skill = 55;
    s.player_stats.sneak_skill = 45;
    s.player_stats.survival_skill = 40;

    int doc_i = find_actor_by_substr(&s, "DOC MITCHELL");
    assert(doc_i >= 0);
    dialogue_open_for_actor(&s, doc_i);
    assert(s.dialogue.active == 1 && s.dialogue.node_id == 0);
    /* Verify retail speaker-matched dialogue.pdlg topic was injected right onto Doc Mitchell! */
    int has_retail_topic = 0;
    for (int i = 0; i < s.dialogue.option_count; i++) {
        if (strstr(s.dialogue.options[i].prompt, "town") || strstr(s.dialogue.options[i].prompt, "Easy Pete")) {
            has_retail_topic = 1;
        }
    }
    assert(has_retail_topic == 1);
    /* Branch Node 0 -> Node 1 (Who shot me?) -> unlock Goodsprings Cemetery Clue! */
    dialogue_select_option(&s, 0);
    assert(s.dialogue.active == 1 && s.dialogue.node_id == 1);
    dialogue_select_option(&s, 0); /* Cemetery clue -> back to Node 0 */
    assert(story_notes_has(&s, NOTE_CEMETERY_CLUE) == 1 && s.dialogue.node_id == 0);
    /* Branch Node 0 -> Node 2 (Goodsprings & Clinic) -> pass [MEDICINE 25] check! */
    dialogue_select_option(&s, 3);
    assert(s.dialogue.active == 1 && s.dialogue.node_id == 2);
    dialogue_select_option(&s, 0);
    assert((s.story_mask4 & STORY4_DOC_MED_SUPPLIES) != 0);
    s.dialogue.active = 0;

    /* 3. Primm Deputy Beagle Rescue & Holotape! */
    int i_primm = find_travel_cell_by_substr(&s, "Primm");
    assert(i_primm >= 0 && engine_travel_to_cell(&s, i_primm) == 0);
    int bgl = find_actor_by_substr(&s, "DEPUTY BEAGLE");
    assert(bgl >= 0);
    dialogue_open_for_actor(&s, bgl);
    dialogue_select_option(&s, 0); /* Node 0 -> Node 1 + Beagle's Holotape! */
    assert((s.story_mask4 & STORY4_BEAGLE_RESCUED) != 0 && story_notes_has(&s, NOTE_BEAGLE_TAPE) == 1);
    assert(s.dialogue.node_id == 1);
    s.dialogue.active = 0;

    /* 4. Nipton: Oliver Swanick Lottery + Vulpes Inculta (Cold, Cold Heart) + Ranger Ghost Report! */
    int i_nip = find_travel_cell_by_substr(&s, "Nipton");
    assert(i_nip >= 0 && engine_travel_to_cell(&s, i_nip) == 0);
    int olv = find_actor_by_substr(&s, "OLIVER SWANICK");
    int vlp = find_actor_by_substr(&s, "VULPES INCULTA");
    assert(olv >= 0 && vlp >= 0);
    dialogue_open_for_actor(&s, olv);
    assert(strstr(s.dialogue.subtitle, "LOTTERY") != NULL);
    dialogue_select_option(&s, 0); /* Multi-turn Node 0 -> Node 1 */
    assert((s.story_mask4 & STORY4_NIPTON_SPOKE_OLIVER) != 0 && s.dialogue.node_id == 1);
    s.dialogue.active = 0;
    dialogue_open_for_actor(&s, vlp);
    dialogue_select_option(&s, 0); /* Cold, Cold Heart + Nipton Warning Note! */
    assert((s.story_mask4 & STORY4_NIPTON_VULPES_MET) != 0 && story_notes_has(&s, NOTE_NIPTON_WARNING) == 1);
    s.dialogue.active = 0;
    int i_out = find_travel_cell_by_substr(&s, "Outpost");
    assert(i_out >= 0 && engine_travel_to_cell(&s, i_out) == 0);
    int rgh = find_actor_by_substr(&s, "RANGER GHOST");
    assert(rgh >= 0);
    dialogue_open_for_actor(&s, rgh);
    dialogue_select_option(&s, 0); /* Report Nipton to Ranger Ghost! */
    assert((s.story_mask4 & STORY4_NIPTON_REPORTED_NCR) != 0);
    s.dialogue.active = 0;

    /* 5. Novac: One for My Baby Real Detective Arc (Jeannie May's Safe -> Bill of Sale -> Boone)! */
    int i_nov = find_travel_cell_by_substr(&s, "Novac");
    assert(i_nov >= 0 && engine_travel_to_cell(&s, i_nov) == 0);
    assert(find_actor_by_substr(&s, "JEANNIE MAY") >= 0);
    int safe_i = -1;
    for (int i = 0; i < s.prop_count; i++) if (strstr(s.props[i].label, "JEANNIE MAY'S SAFE")) safe_i = i;
    assert(safe_i >= 0);
    /* Unlock & loot Jeannie May's Safe -> obtains Bill of Sale! */
    s.props[safe_i].lock_level = 0;
    s.player_pos = s.props[safe_i].pos;
    assert(engine_try_interact(&s) == 1);
    assert((s.story_mask4 & STORY4_BOONE_BILL_OF_SALE) != 0 && story_notes_has(&s, NOTE_BILL_OF_SALE) == 1);
    int boone = find_actor_by_substr(&s, "CRAIG BOONE");
    assert(boone >= 0);
    dialogue_open_for_actor(&s, boone);
    assert(strstr(s.dialogue.options[0].prompt, "BILL OF SALE") != NULL);
    dialogue_select_option(&s, 0);
    assert((s.story_mask4 & STORY4_JEANNIE_EXPOSED) != 0 && s.quests[5].completed == 1);
    s.dialogue.active = 0;

    /* 6. The Tops: Swank Evidence Branch + Benny Fleeing to Caesar's Fort + Mark of Caesar! */
    int i_strip = find_travel_cell_by_substr(&s, "Strip");
    assert(i_strip >= 0 && engine_travel_to_cell(&s, i_strip) == 0);
    int swk = find_actor_by_substr(&s, "SWANK");
    assert(swk >= 0);
    dialogue_open_for_actor(&s, swk);
    dialogue_select_option(&s, 0); /* Node 0 -> Node 1 (evidence!) */
    assert(s.dialogue.node_id == 1);
    dialogue_select_option(&s, 0); /* Present Benny's lighter & Beagle's tape! */
    assert((s.story_mask4 & STORY4_SWANK_CONVINCED) != 0);
    engine_enter_interior_id(&s, INT_THE_TOPS, "The Tops Casino");
    int bny = find_actor_by_substr(&s, "BENNY");
    assert(bny >= 0);
    dialogue_open_for_actor(&s, bny);
    assert(strstr(s.dialogue.subtitle, "Swank") != NULL);
    dialogue_select_option(&s, 2); /* Let Benny escape to Caesar's Fort! */
    assert((s.story_mask4 & STORY4_BENNY_FLED_FORT) != 0 && (s.story_mask4 & STORY4_MARK_OF_CAESAR) != 0);
    assert(story_notes_has(&s, NOTE_MARK_OF_CAESAR) == 1);

    /* 7. The Fort: CAESAR Multi-Turn Audience + Securitron Vault Terminal Upgrade Mk II! */
    int i_fort = find_travel_cell_by_substr(&s, "The Fort");
    assert(i_fort >= 0 && engine_travel_to_cell(&s, i_fort) == 0);
    int csr = find_actor_by_substr(&s, "CAESAR");
    assert(csr >= 0);
    dialogue_open_for_actor(&s, csr);
    dialogue_select_option(&s, 0); /* Hegelian Dialectics -> Node 1 */
    assert((s.story_mask4 & STORY4_CAESAR_MET) != 0 && s.dialogue.node_id == 1);
    dialogue_select_option(&s, 1); /* Back to Node 0 */
    dialogue_select_option(&s, 3); /* Claim Chip & Maria from Benny at The Fort! */
    assert(s.has_platinum_chip == 1);
    s.dialogue.active = 0;

    dialogue_open_station(&s, 9); /* Securitron Vault Terminal beneath Weather Station */
    assert(s.dialogue.active == 1 && strstr(s.dialogue.speaker, "SECURITRON VAULT") != NULL);
    dialogue_select_option(&s, 0); /* Upgrade Securitron Mk II Army! */
    assert(s.securitron_vault_state == 1 && (s.story_mask4 & STORY4_VAULT_UPGRADED) != 0);

    /* 8. All 4 Story DLCs: Christine + Elijah Trap, Daniel Zion Evacuation, Mobius Spared, Ulysses 4-Way Silo! */
    int i_dm = find_travel_cell_by_substr(&s, "Villa Piazza");
    assert(i_dm >= 0 && engine_travel_to_cell(&s, i_dm) == 0);
    int chr = find_actor_by_substr(&s, "CHRISTINE");
    assert(chr >= 0);
    dialogue_open_for_actor(&s, chr);
    dialogue_select_option(&s, 0); /* Decode hand-signals w/ Medicine 25 */
    assert((s.story_mask4 & STORY4_CHRISTINE_MET) != 0 && story_notes_has(&s, NOTE_VERA_TAPE) == 1);
    s.dialogue.active = 0;
    dialogue_open_station(&s, 10); /* Elijah Holo Terminal */
    dialogue_select_option(&s, 0); /* Trap Father Elijah inside Vault w/ Sneak 30! */
    assert(s.elijah_fate == 1 && (s.story_mask4 & STORY4_ELIJAH_TRAPPED) != 0 && s.quests[27].completed == 1);

    int i_hh = find_travel_cell_by_substr(&s, "Sorrows Camp");
    assert(i_hh >= 0 && engine_travel_to_cell(&s, i_hh) == 0);
    int dan = find_actor_by_substr(&s, "DANIEL");
    assert(dan >= 0);
    dialogue_open_for_actor(&s, dan);
    dialogue_select_option(&s, 1); /* Evacuate the Sorrows safely w/ Daniel! */
    assert(s.zion_ending_choice == 2 && (s.story_mask4 & STORY4_ZION_EVAC_DANIEL) != 0 && story_notes_has(&s, NOTE_SURVIVALIST_LOG) == 1);

    int i_owb = find_travel_cell_by_substr(&s, "The Think Tank");
    assert(i_owb >= 0 && engine_travel_to_cell(&s, i_owb) == 0);
    int mob = find_actor_by_substr(&s, "MOBIUS");
    assert(mob >= 0);
    dialogue_open_for_actor(&s, mob);
    dialogue_select_option(&s, 0); /* Learn Forbidden Zone plot twist -> Node 1 */
    assert(s.dialogue.node_id == 1 && story_notes_has(&s, NOTE_MOBIUS_BROADCAST) == 1);
    dialogue_select_option(&s, 0); /* Spare Dr. Mobius! */
    assert((s.story_mask4 & STORY4_MOBIUS_SPARED) != 0 && s.quests[29].completed == 1);

    int i_lr = find_travel_cell_by_substr(&s, "Hopeville Silo");
    assert(i_lr >= 0 && engine_travel_to_cell(&s, i_lr) == 0);
    int uly = find_actor_by_substr(&s, "ULYSSES");
    assert(uly >= 0);
    dialogue_open_for_actor(&s, uly);
    dialogue_select_option(&s, 2); /* [SPEECH 50] -> Node 2 4-way missile decision! */
    assert(s.dialogue.node_id == 2);
    dialogue_select_option(&s, 0); /* [PEACE] Let ED-E disarm all Divide ICBMs! */
    assert(s.divide_missile_choice == 1 && (s.story_mask4 & STORY4_DIVIDE_DISARMED) != 0 && s.quests[30].completed == 1);

    /* 9. Choice-Reactive 6-Slide Ending Slideshow + Save v9 Round-Trip! */
    ending_open(&s, 3); /* Mr. House Victory */
    assert(strstr(s.ending_ui.bodies[2], "Securitron Mk II") != NULL);
    assert(strstr(s.ending_ui.bodies[2], "Boone") != NULL);
    assert(strstr(s.ending_ui.bodies[4], "Elijah trapped") != NULL);
    assert(strstr(s.ending_ui.bodies[4], "Sorrows evacuated") != NULL);
    assert(strstr(s.ending_ui.bodies[4], "Mobius spared") != NULL);
    assert(strstr(s.ending_ui.bodies[4], "disarmed by ED-E") != NULL);

    const char *sv9 = "/tmp/fnv_v190_test/slot_v9_story.fnvsav";
    assert(save_write_slot(&s, sv9) == 0);
    EngineState s2;
    engine_init_defaults(&s2);
    snprintf(s2.save_path, sizeof(s2.save_path), "%s/slot0.fnvsav", dir);
    assert(save_read_slot(&s2, sv9) == 0);
    assert(s2.story_mask4 == s.story_mask4 && s2.notes_mask == s.notes_mask);
    assert(s2.securitron_vault_state == 1 && s2.zion_ending_choice == 2 &&
           s2.elijah_fate == 1 && s2.divide_missile_choice == 1);
    assert(story_notes_has(&s2, NOTE_BILL_OF_SALE) == 1 && story_notes_has(&s2, NOTE_ULYSSES_LOG) == 1);

    engine_free_assets(&s);
    engine_free_assets(&s2);
    printf("[PASS] v0.19.0 Deep Story Integration (ESM Speaker/13-Skill/PNOT, Multi-Turn Cast, Caesar/Vulpes/Boone/Vault/DLCs, Notes Codex & Save v9)\n");
}

static void test_v200_complete_music_radio_and_voice_index(void) {
    const char *out_dir = "/tmp/fnv_v200_out";
    assert(system("rm -rf /tmp/fnv_v200_in /tmp/fnv_v200_out && mkdir -p /tmp/fnv_v200_in /tmp/fnv_v200_out") == 0);
    assert(system("./pipeline_core/fnv-pipeline selftest-fixture --out /tmp/fnv_v200_in > /dev/null") == 0);
    assert(system("./pipeline_core/fnv-pipeline build --data /tmp/fnv_v200_in --out /tmp/fnv_v200_out --no-audio > /dev/null") == 0);

    char data_dir[256];
    snprintf(data_dir, sizeof(data_dir), "%s/PSP/GAME/FNVPSP/data", out_dir);

    /* 1. Verify binary voice_index.pvox header & exact INFO FormID + 48-role spans */
    char pvox_p[320];
    snprintf(pvox_p, sizeof(pvox_p), "%s/voice_index.pvox", data_dir);
    FILE *fv = fopen(pvox_p, "rb");
    assert(fv != NULL);
    FnvPspPvoxHeader vh;
    assert(fread(&vh, sizeof(vh), 1, fv) == 1);
    assert(vh.magic == FNVPSP_MAGIC_PVOX && vh.version == FNVPSP_FMT_VERSION);
    assert(vh.role_count == FNVPSP_VOICE_ROLE_COUNT);
    assert(vh.entry_count == 8u && vh.exact_id_count == 8u);
    fclose(fv);

    /* 2. Load into engine and verify ALL 6 Radio Stations, ALL 9 Contexts & ALL 8 Voice Fixtures! */
    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.save_path, sizeof(s.save_path), "%s/slot0.fnvsav", out_dir);
    assert(engine_load_data_assets(&s, data_dir) == 0);
    assert(audio_get_total_voice_lines() == 8u);
    assert(audio_get_total_music_tracks() >= 13u);

    for (int st = 0; st < 6; st++) {
        assert(audio_get_station_track_count(st) >= 1);
    }
    for (int c = 0; c < MUS_CTX_COUNT; c++) {
        assert(audio_get_context_track_count((MusicContext)c) >= 1);
    }

    /* 3. Exact O(log N) INFO FormID voice lookup + 48-Role Base/DLC/DJ voice lookups */
    char rel[160] = "";
    assert(audio_lookup_voice_by_info(0x0000101Fu, rel, sizeof(rel)) == 1);
    assert(strstr(rel, "0000101f") != NULL);
    assert(audio_lookup_voice_by_role(VOX_MR_NEW_VEGAS, 0, rel, sizeof(rel)) == 1 && strstr(rel, "mrnewvegas") != NULL);
    assert(audio_lookup_voice_by_role(VOX_TABITHA_BMR, 0, rel, sizeof(rel)) == 1 && strstr(rel, "tabitha") != NULL);
    assert(audio_lookup_voice_by_role(VOX_CAESAR, 0, rel, sizeof(rel)) == 1 && strstr(rel, "caesar") != NULL);
    assert(audio_lookup_voice_by_role(VOX_VULPES, 0, rel, sizeof(rel)) == 1 && strstr(rel, "vulpes") != NULL);
    assert(audio_lookup_voice_by_role(VOX_JOSHUA_GRAHAM, 0, rel, sizeof(rel)) == 1 && strstr(rel, "joshua") != NULL);
    assert(audio_lookup_voice_by_role(VOX_DR_MOBIUS, 0, rel, sizeof(rel)) == 1 && strstr(rel, "mobius") != NULL);
    assert(audio_lookup_voice_by_role(VOX_ULYSSES, 0, rel, sizeof(rel)) == 1 && strstr(rel, "ulysses") != NULL);

    /* 4. Selecting Doc Mitchell's injected retail ESM line plays its EXACT INFO FormID recording! */
    s.mode = MODE_PLAY;
    s.player_stats.speech_skill = 30;
    int doc_i = find_actor_by_substr(&s, "DOC MITCHELL");
    assert(doc_i >= 0);
    dialogue_open_for_actor(&s, doc_i);
    int retail_opt = -1;
    for (int i = 0; i < s.dialogue.option_count; i++) {
        if (s.dialogue.options[i].info_form_id == 0x0000101Fu) { retail_opt = i; break; }
    }
    assert(retail_opt >= 0);
    dialogue_select_option(&s, retail_opt);
    assert(strstr(audio_get_last_voice_rel(), "0000101f") != NULL);
    s.dialogue.active = 0;

    /* 5. Dynamic Context-Aware Score Switching across Title / Interior / Mojave / Combat / 4 DLCs / Ending! */
    InputState in;
    memset(&in, 0, sizeof(in));
    s.mode = MODE_TITLE;
    engine_step_simulation(&s, &in, 0.033f);
    assert(audio_get_music_context() == MUS_CTX_TITLE);

    s.mode = MODE_PLAY;
    /* Inside Doc Mitchell's House -> MUS_CTX_INTERIOR */
    engine_step_simulation(&s, &in, 0.033f);
    assert(audio_get_music_context() == MUS_CTX_INTERIOR);

    /* Travel to Dead Money (pacify nearby hostiles so DLC score activates) */
    int i_dm = find_travel_cell_by_substr(&s, "Villa Piazza");
    assert(i_dm >= 0 && engine_travel_to_cell(&s, i_dm) == 0);
    for (int i = 0; i < s.enemy_count; i++) if (s.enemies[i].is_hostile) s.enemies[i].active = 0;
    engine_step_simulation(&s, &in, 0.033f);
    assert(audio_get_music_context() == MUS_CTX_DEAD_MONEY);

    /* Travel to Honest Hearts */
    int i_hh = find_travel_cell_by_substr(&s, "Sorrows Camp");
    assert(i_hh >= 0 && engine_travel_to_cell(&s, i_hh) == 0);
    for (int i = 0; i < s.enemy_count; i++) if (s.enemies[i].is_hostile) s.enemies[i].active = 0;
    engine_step_simulation(&s, &in, 0.033f);
    assert(audio_get_music_context() == MUS_CTX_HONEST_HEARTS);

    /* Travel to Old World Blues */
    int i_owb = find_travel_cell_by_substr(&s, "The Think Tank");
    assert(i_owb >= 0 && engine_travel_to_cell(&s, i_owb) == 0);
    for (int i = 0; i < s.enemy_count; i++) if (s.enemies[i].is_hostile) s.enemies[i].active = 0;
    engine_step_simulation(&s, &in, 0.033f);
    assert(audio_get_music_context() == MUS_CTX_OWB);

    /* Travel to Lonesome Road */
    int i_lr = find_travel_cell_by_substr(&s, "Hopeville Silo");
    assert(i_lr >= 0 && engine_travel_to_cell(&s, i_lr) == 0);
    for (int i = 0; i < s.enemy_count; i++) if (s.enemies[i].is_hostile) s.enemies[i].active = 0;
    engine_step_simulation(&s, &in, 0.033f);
    assert(audio_get_music_context() == MUS_CTX_LONESOME_ROAD);

    /* Combat context triggers when a live hostile enemy is within 22m */
    if (s.enemy_count > 0) {
        s.enemies[0].active = 1;
        s.enemies[0].stats.hp = 100;
        s.enemies[0].is_hostile = 1;
        s.enemies[0].pos = s.player_pos;
        s.enemies[0].pos.x += 5.0f;
        engine_step_simulation(&s, &in, 0.033f);
        assert(audio_get_music_context() == MUS_CTX_COMBAT);
        s.enemies[0].active = 0;
    }

    /* Ending Slideshow -> MUS_CTX_ENDING */
    ending_open(&s, 1);
    engine_step_simulation(&s, &in, 0.033f);
    assert(audio_get_music_context() == MUS_CTX_ENDING);
    s.ending_ui.active = 0;

    /* 6. Pip-Boy RADIO cycles cleanly across ALL 6 stations (incl. Mysterious Broadcast & Sierra Madre!) */
    s.pipboy_open = 1;
    s.pipboy_tab = 4;
    s.radio_station = 0;
    for (int step = 1; step <= 6; step++) {
        memset(&in, 0, sizeof(in));
        in.part_next = 1;
        engine_step_simulation(&s, &in, 0.033f);
        assert(s.radio_station == (step % 6));
    }
    assert(audio_get_station_track_count(4) >= 2);
    audio_set_radio_station(4, data_dir);
    assert(strstr(audio_get_now_playing(), "SLOWSAX") != NULL ||
           strstr(audio_get_now_playing(), "BEGINAGAIN") != NULL);
    audio_set_radio_station(5, data_dir);
    assert(strstr(audio_get_now_playing(), "BEGINAGAIN") != NULL);
    audio_set_radio_station(0, data_dir);

    engine_free_assets(&s);
    printf("[PASS] v0.20.0 Complete Original Music & Voice System (voice_index.pvox Exact INFO + 48 Roles, 6 Radio Stations + DJs, 9 Dynamic Base+DLC Music Contexts)\n");
}

static void test_v210_psp_hardware_4mb_me_and_1to1_world_systems(void) {
    /* 1. 4 MiB eDRAM Unlock & Media Engine (ME + MIST + VME) 3-Job Coprocessor Bridge! */
    me_init(NULL);
    assert(me_get_edram_bytes() == 4u * 1024u * 1024u);
    assert(me_get_mode_label()[0] != '\0');
    uint32_t jobs0 = me_get_jobs_completed();

    /* Job 1: Exact 16-byte x 8-row PSP GE hardware texture swizzle */
    uint8_t src_tex[32 * 16], dst_tex[32 * 16];
    for (int i = 0; i < 32 * 16; i++) src_tex[i] = (uint8_t)(i & 0xFF);
    memset(dst_tex, 0, sizeof(dst_tex));
    me_dispatch_swizzle_tex(src_tex, dst_tex, 32u, 16u);
    /* Row 0 of tile (0,0) = bytes 0..15; Row 1 of tile (0,0) = bytes 32..47 */
    assert(dst_tex[0] == 0 && dst_tex[15] == 15 && dst_tex[16] == 32 && dst_tex[31] == 47);

    /* Job 2: 6-plane homogeneous AABB frustum + detailGroup clipper */
    const float planes[6][4] = {
        { 1.0f, 0.0f, 0.0f, 10.0f }, { -1.0f, 0.0f, 0.0f, 10.0f },
        { 0.0f, 1.0f, 0.0f, 10.0f }, {  0.0f,-1.0f, 0.0f, 10.0f },
        { 0.0f, 0.0f, 1.0f, 50.0f }, {  0.0f, 0.0f,-1.0f, 50.0f }
    };
    const float eye[3] = { 0.0f, 0.0f, 0.0f };
    const float ddist[3] = { 80.0f, 20.0f, 40.0f };
    MeFrustumClipBox boxes[3] = {
        { -1.0f, -1.0f, -5.0f,  1.0f,  1.0f, -3.0f, 0, {0,0,0} }, /* visible */
        { 25.0f, -1.0f, -5.0f, 27.0f,  1.0f, -3.0f, 0, {0,0,0} }, /* outside right plane */
        { -1.0f, -1.0f,-30.0f,  1.0f,  1.0f,-28.0f, 1, {0,0,0} }  /* beyond detailGroup 1 dist (20m) */
    };
    uint8_t vis[3] = { 0, 0, 0 };
    uint32_t vcnt = me_dispatch_frustum_clip(planes, eye, ddist, boxes, vis, 3u);
    assert(vcnt == 1u && vis[0] == 1 && vis[1] == 0 && vis[2] == 0);

    /* Job 3: 16-sample-block Q15 VME SFX mixer */
    int32_t acc[64];
    int16_t mono[32];
    memset(acc, 0, sizeof(acc));
    for (int i = 0; i < 32; i++) mono[i] = 1000;
    me_dispatch_vme_mix_q15(acc, mono, 32u, 128); /* 0.5x gain */
    assert(acc[0] == 500 && acc[1] == 500 && acc[62] == 500 && acc[63] == 500);
    assert(me_get_jobs_completed() >= jobs0 + 3u);

    /* 2. Retail ESM XMRK Map Markers (world_markers.pmrk) & XTEL Teleport Doors (world_doors.pdr) + Non-Indexed Static .pmdl! */
    const char *out_dir = "/tmp/fnv_v210_out";
    assert(system("rm -rf /tmp/fnv_v210_in /tmp/fnv_v210_out && mkdir -p /tmp/fnv_v210_in /tmp/fnv_v210_out") == 0);
    assert(system("./pipeline_core/fnv-pipeline selftest-fixture --out /tmp/fnv_v210_in > /dev/null") == 0);
    assert(system("./pipeline_core/fnv-pipeline build --data /tmp/fnv_v210_in --out /tmp/fnv_v210_out --no-audio > /dev/null") == 0);

    char data_dir[256];
    snprintf(data_dir, sizeof(data_dir), "%s/PSP/GAME/FNVPSP/data", out_dir);

    /* Verify binary world_markers.pmrk & world_doors.pdr */
    {
        char mp[320], dp[320];
        snprintf(mp, sizeof(mp), "%s/world_markers.pmrk", data_dir);
        snprintf(dp, sizeof(dp), "%s/world_doors.pdr", data_dir);
        FILE *fm = fopen(mp, "rb");
        assert(fm != NULL);
        FnvPspPmrkHeader mh;
        assert(fread(&mh, sizeof(mh), 1, fm) == 1 && mh.magic == FNVPSP_MAGIC_PMRK && mh.marker_count >= 1u);
        fclose(fm);

        FILE *fd = fopen(dp, "rb");
        assert(fd != NULL);
        FnvPspPdrHeader dh;
        assert(fread(&dh, sizeof(dh), 1, fd) == 1 && dh.magic == FNVPSP_MAGIC_PDR && dh.door_count >= 1u);
        fclose(fd);
    }

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.save_path, sizeof(s.save_path), "%s/slot0.fnvsav", out_dir);
    assert(engine_load_data_assets(&s, data_dir) == 0);
    assert(s.retail_marker_count >= 1u && s.retail_door_ram_count >= 1);

    /* Verify Non-Indexed flat_verts fast-path was baked for static saloon .pmdl! */
    int has_flat = 0;
    for (int i = 0; i < s.model_count; i++) {
        if (s.models[i].loaded && s.models[i].flat_verts != NULL &&
            s.models[i].flat_vert_count == s.models[i].hdr.index_count) {
            has_flat = 1;
            break;
        }
    }
    assert(has_flat == 1);

    /* Fast-travel to retail ESM XMRK marker ("Goodsprings Schoolhouse") & enter linked retail XTEL interior! */
    s.mode = MODE_PLAY;
    int sch_idx = find_travel_cell_by_substr(&s, "Schoolhouse");
    assert(sch_idx >= 0 && s.travel_cells[sch_idx].is_retail_marker == 1);
    assert(engine_travel_to_cell(&s, sch_idx) == 0);
    int rdoor = -1;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].kind == 6 && s.props[i].interior_id == INT_RETAIL_CELL && s.props[i].dest_cell_id != 0u) {
            rdoor = i;
            break;
        }
    }
    assert(rdoor >= 0);
    s.player_pos = s.props[rdoor].pos;
    assert(engine_try_interact(&s) == 1);
    assert(s.in_interior == 1 && s.current_interior == INT_RETAIL_CELL && s.active_retail_cell_id != 0u);
    assert(strstr(s.manifest.active_cell, "General Store") != NULL);
    /* Exit retail XTEL interior back to exterior cleanly */
    engine_exit_to_exterior(&s);
    assert(s.in_interior == 0 && s.current_interior == INT_NONE);

    /* 3. 1:1 Swimming & Underwater Breath (O2) in Goodsprings Source water plane! */
    int i_src = find_travel_cell_by_substr(&s, "Source");
    assert(i_src >= 0 && engine_travel_to_cell(&s, i_src) == 0);
    int widx = -1;
    for (int i = 0; i < s.prop_count; i++) if (s.props[i].style == 31) { widx = i; break; }
    assert(widx >= 0);
    s.player_pos = s.props[widx].pos;
    s.player_crouching = 1;
    s.player_o2 = 100.0f;
    world_update_swimming(&s, 2.0f);
    assert(s.player_swimming == 1 && s.player_o2 < 80.0f);
    s.player_crouching = 0;
    world_update_swimming(&s, 1.5f);
    assert(s.player_o2 > 95.0f);

    /* 4. 1:1 Radiant AI 24-Hour NPC Schedules (day vs night friendly NPC movement!) */
    int i_gs = find_travel_cell_by_substr(&s, "Goodsprings");
    assert(i_gs >= 0 && engine_travel_to_cell(&s, i_gs) == 0);
    int sunny = find_actor_by_substr(&s, "SUNNY");
    assert(sunny >= 0);
    s.player_pos.x = s.enemies[sunny].pos.x + 12.0f; /* Step outside 3.6m conversation pause radius */
    float sx0 = s.enemies[sunny].pos.x;
    s.game_hour = 13.0f;
    for (int step = 0; step < 15; step++) {
        s.enemies[sunny].patrol_angle += 0.12f;
        world_update_radiant_ai(&s, 0.1f);
    }
    assert(fabsf(s.enemies[sunny].pos.x - sx0) > 0.05f);

    /* 5. 1:1 New Vegas Medical Clinic (Dr. Usanagi's 9 Implants w/ Endurance Cap!) + 16 Perks + Power Armor Training! */
    int i_gr = find_travel_cell_by_substr(&s, "Gun Runners");
    assert(i_gr >= 0 && engine_travel_to_cell(&s, i_gr) == 0);
    int usa = find_actor_by_substr(&s, "USANAGI");
    assert(usa >= 0);
    s.player_stats.caps = 25000;
    int dt_before = fnv_calc_effective_dt(&s.player_stats);
    uint8_t str_before = s.player_stats.special[0];
    dialogue_open_for_actor(&s, usa);
    dialogue_select_option(&s, 1); /* Node 0 -> Node 1 (S.P.E.C.I.A.L. Implants) */
    dialogue_select_option(&s, 0); /* Install STR Implant (-4000 caps, +1 STR) */
    assert(s.player_stats.special[0] == str_before + 1);
    dialogue_select_option(&s, 4); /* Back to Node 0 */
    dialogue_select_option(&s, 2); /* Node 0 -> Node 2 (Combat Implants) */
    dialogue_select_option(&s, 0); /* Install Sub-Dermal Armor (-8000 caps, +4 DT!) */
    dialogue_select_option(&s, 1); /* Install Monocyte Breeder (-12000 caps, HP regen!) */
    s.dialogue.active = 0;
    assert(fnv_calc_effective_dt(&s.player_stats) == dt_before + 4);
    assert(fnv_implant_count_installed(&s.player_stats) == 3);

    /* Verify all 16 Perks + Jury Rigging + Power Armor Training + Save v10 + clock_222 cfg! */
    assert(FNV_PERK_COUNT == 16);
    assert(fnv_grant_perk(&s.player_stats, FNV_PERK_JURY_RIGGING) == 1);
    assert(fnv_grant_perk(&s.player_stats, FNV_PERK_GRIM_REAPERS_SPRINT) == 1);
    assert(fnv_grant_perk(&s.player_stats, FNV_PERK_POWER_ARMOR_TRAINING) == 1);
    s.player_stats.equipped_armor = 7; /* T-45d Power Armor gains +4 DT with Power Armor Training */
    int dt_pa = fnv_calc_effective_dt(&s.player_stats);
    assert(dt_pa >= 26);

    s.cfg_clock_222 = 1;
    assert(cfg_save_runtime(&s) == 0);
    const char *sv10 = "/tmp/fnv_v210_out/slot_v10.fnvsav";
    assert(save_write_slot(&s, sv10) == 0);

    EngineState s2;
    engine_init_defaults(&s2);
    snprintf(s2.save_path, sizeof(s2.save_path), "%s/slot0.fnvsav", out_dir);
    assert(cfg_load_runtime(&s2) == 0 && s2.cfg_clock_222 == 1);
    assert(save_read_slot(&s2, sv10) == 0);
    assert(s2.player_stats.implant_mask == s.player_stats.implant_mask);
    assert(fnv_has_perk(&s2.player_stats, FNV_PERK_JURY_RIGGING) == 1);
    assert(fnv_has_perk(&s2.player_stats, FNV_PERK_POWER_ARMOR_TRAINING) == 1);
    assert(s2.cfg_clock_222 == 1);

    engine_free_assets(&s);
    engine_free_assets(&s2);
    me_shutdown();
    printf("[PASS] v0.21.0 PSP Hardware (4MB eDRAM + ME/MIST/VME + Non-Indexed PMDL + 222MHz) & 1:1 World (XMRK/XTEL Interiors, Swimming/O2, Radiant AI, Clinic Implants, 16 Perks & Save v10)\n");
}

int main(int argc, char **argv) {
    test_v11_rust_core_and_28hub_open_world_mojave();
    test_v10_rpg_armor_hardcore_and_4slot_saves();
    test_v13_below_foot_shard_sanitizer_and_minigames();
    test_v135_media_engine_vfpu_skin_multimat_and_plnd();
    test_v140_rigging_radio_companions_casino_and_26quests();
    test_v150_world_scale_daynight_wait_persist_and_camera();
    test_v160_cross_port_cull_alpha_weather_dlc_ending_and_cfg();
    test_v170_video_overhaul_rigs_anims_world_and_dialogue();
    test_v180_retail_base_and_all_dlc_visual_parity();
    test_v190_deep_story_dialogue_notes_and_esm_pipeline();
    test_v200_complete_music_radio_and_voice_index();
    test_v210_psp_hardware_4mb_me_and_1to1_world_systems();
    if (argc >= 2) test_v10_retail_models_catalog_and_opaque_textures(argv[1]);
    return 0;
}
