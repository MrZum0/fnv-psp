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

static void walk_player_toward(EngineState *s, float target_x, float target_z, int max_steps) {
    InputState in;
    memset(&in, 0, sizeof(in));
    in.move_y = 1.0f;
    for (int k = 0; k < max_steps; k++) {
        float dx = target_x - s->player_pos.x;
        float dz = target_z - s->player_pos.z;
        if (dx * dx + dz * dz < 16.0f) break;
        s->cam_yaw = atan2f(dx, -dz);
        engine_step_simulation(s, &in, 0.1f);
    }
}

static void test_v7_seamless_open_world_mojave(void) {
    EngineState s;
    engine_init_defaults(&s);

    /* Leave Title Screen & exit Doc Mitchell's House into Goodsprings open world */
    InputState in;
    memset(&in, 0, sizeof(in));
    in.pause_pressed = 1;
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.mode == MODE_PLAY);

    engine_exit_to_exterior(&s);
    assert(s.in_interior == 0);
    assert(s.open_world_active == 1);
    assert(s.current_zone == ZONE_GOODSPRINGS);
    /* Goodsprings sits at continuous Mojave anchor (-75, 45) — well outside old +-22m cage! */
    assert(s.player_pos.x < -60.0f && s.player_pos.z > 35.0f);

    /* Walk continuously South down I-15 past Jean Sky Diving into Primm (NO Fast Travel!) */
    walk_player_toward(&s, -65.0f, 84.0f, 200);
    assert(strstr(s.manifest.active_cell, "Jean") != NULL);

    walk_player_toward(&s, -55.0f, 118.0f, 200);
    assert(s.current_zone == ZONE_PRIMM);
    assert(strstr(s.manifest.active_cell, "Primm") != NULL);
    assert((s.discovered_mask & (1u << ZONE_PRIMM)) != 0);
    assert(find_actor_by_substr(&s, "NASH") >= 0);

    /* Walk continuously East along US-95 via Nipton Pass to Novac (Dinky the T-Rex!) */
    walk_player_toward(&s, 18.0f, 102.0f, 300);
    assert(strstr(s.manifest.active_cell, "Nipton") != NULL);
    walk_player_toward(&s, 92.0f, 62.0f, 300);
    assert(s.current_zone == ZONE_NOVAC);
    assert(find_actor_by_substr(&s, "BOONE") >= 0);

    /* Walk continuously North via Helios One -> Boulder City -> Gun Runners -> New Vegas Strip! */
    walk_player_toward(&s, 96.0f, 8.0f, 250);
    assert(strstr(s.manifest.active_cell, "Helios") != NULL);
    walk_player_toward(&s, 95.0f, -48.0f, 250);
    assert(s.current_zone == ZONE_BOULDER_CITY);
    walk_player_toward(&s, 48.0f, -84.0f, 250);
    assert(s.current_zone == ZONE_GUN_RUNNERS);
    walk_player_toward(&s, 10.0f, -115.0f, 250);
    assert(s.current_zone == ZONE_STRIP);
    assert(find_actor_by_substr(&s, "SWANK") >= 0);

    /* Verify rolling desert terrain varies off-road & flattens smoothly on roads/towns */
    float town_h = world_terrain_height(&s, -75.0f, 45.0f);
    assert(fabsf(town_h) < 0.001f);
    float desert_max = 0.0f;
    for (int gx = -120; gx <= 120; gx += 15) {
        float h = fabsf(world_terrain_height(&s, (float)gx, 10.0f));
        if (h > desert_max) desert_max = h;
    }
    assert(desert_max > 0.4f);
    assert(world_road_proximity(-70.0f, 64.5f) > 0); /* On I-15 between Goodsprings & Jean */

    /* Verify continuous player map UV moves accurately between Goodsprings and Strip */
    int gx_u = 0, gx_v = 0, sx_u = 0, sx_v = 0;
    world_pos_to_map_uv(-75.0f, 45.0f, &gx_u, &gx_v);
    world_pos_to_map_uv(10.0f, -115.0f, &sx_u, &sx_v);
    assert(sx_u > gx_u && sx_v < gx_v);

    printf("[PASS] Seamless Walkable Open-World Mojave (Goodsprings->Jean->Primm->Nipton->Novac->Helios->Boulder->GunRunners->Strip) + Rolling Terrain + I-15/US-95\n");
}

static void test_act1_story_mojave_map_and_rpg(void) {
    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.save_path, sizeof(s.save_path), "/tmp/fnv_v7_test_saves/slot0.fnvsav");
    remove(s.save_path);

    assert(s.in_interior == 1);
    assert(s.current_interior == INT_DOC_MITCHELL);
    assert(strcmp(s.manifest.active_cell, "Doc Mitchell's House") == 0);
    assert(s.quest_count == 8);
    assert(strcmp(s.quests[0].title, "Ain't That a Kick in the Head") == 0);
    assert(strcmp(s.quests[7].title, "The House Always Wins") == 0);

    InputState in;
    memset(&in, 0, sizeof(in));
    in.pause_pressed = 1;
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.mode == MODE_PLAY);

    /* Talk to Doc Mitchell -> Vigor Tester check (+6 Guns, +6 Speech) + Medical heal */
    int doc_idx = find_actor_by_substr(&s, "DOC MITCHELL");
    assert(doc_idx >= 0);
    int guns_before = s.player_stats.guns_skill;
    s.player_stats.hp = 40; s.player_stats.rads = 120;
    dialogue_open_for_actor(&s, doc_idx);
    dialogue_select_option(&s, 2); /* Vigor Tester specialty */
    assert(s.player_stats.guns_skill == guns_before + 6);
    assert((s.story_mask & STORY_DOC_SPECIALTY) != 0);
    dialogue_select_option(&s, 1); /* Heal HP/limbs/rads */
    assert(s.player_stats.hp == s.player_stats.hp_max && s.player_stats.rads == 0);
    assert((s.story_mask & STORY_TALKED_DOC) != 0);
    s.dialogue.active = 0;

    engine_exit_to_exterior(&s);
    assert(s.in_interior == 0 && s.current_zone == ZONE_GOODSPRINGS);
    assert(s.quests[0].completed == 1);
    assert(s.active_quest_idx == 1);
    assert(strcmp(s.quest.title, "They Went That-a-Way") == 0);

    int vic_idx = find_actor_by_substr(&s, "VICTOR");
    assert(vic_idx >= 0);
    dialogue_open_for_actor(&s, vic_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_LEAD_PRIMM) != 0);
    assert(quest_target_zone(&s) == (int)ZONE_PRIMM);
    s.dialogue.active = 0;

    assert(engine_travel_to_cell(&s, 1) == 0);
    assert(s.current_zone == ZONE_PRIMM);
    int nash_idx = find_actor_by_substr(&s, "NASH");
    assert(nash_idx >= 0);
    dialogue_open_for_actor(&s, nash_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_LEAD_NOVAC) != 0);
    assert(quest_target_zone(&s) == (int)ZONE_NOVAC);
    s.dialogue.active = 0;

    engine_enter_interior_id(&s, INT_VIKKI_VANCE, "Vikki & Vance Casino");
    assert(s.current_interior == INT_VIKKI_VANCE);
    int slimm_idx = find_actor_by_substr(&s, "SLIMM");
    assert(slimm_idx >= 0);
    dialogue_open_for_actor(&s, slimm_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_PRIMM_SHERIFF) != 0);
    assert(s.quests[3].completed == 1);
    s.dialogue.active = 0;

    assert(engine_travel_to_cell(&s, 2) == 0);
    assert(s.current_zone == ZONE_NOVAC);
    int manny_idx = find_actor_by_substr(&s, "MANNY");
    assert(manny_idx >= 0);
    dialogue_open_for_actor(&s, manny_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_LEAD_BOULDER) != 0);
    s.dialogue.active = 0;

    s.player_stats.caps += 400;
    rpg_open_barter(&s, "CLIFF BRISCOE");
    assert(strstr(s.barter.stock[0].name, "THAT GUN") != NULL);
    int w_before = s.weapon_count;
    assert(rpg_barter_buy_selected(&s) == 1);
    assert(s.weapon_count == w_before + 1);
    s.barter.active = 0;

    assert(engine_travel_to_cell(&s, 3) == 0);
    assert(s.current_zone == ZONE_BOULDER_CITY);
    int jess_idx = find_actor_by_substr(&s, "JESSUP");
    assert(jess_idx >= 0);
    dialogue_open_for_actor(&s, jess_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_BOULDER_TRUCE) != 0);
    assert((s.story_mask & STORY_LEAD_STRIP) != 0);
    assert(s.quests[4].completed == 1);
    assert(quest_target_zone(&s) == (int)ZONE_STRIP);
    s.dialogue.active = 0;

    assert(engine_travel_to_cell(&s, 4) == 0);
    assert(s.current_zone == ZONE_STRIP);
    engine_enter_interior_id(&s, INT_THE_TOPS, "The Tops Casino");
    assert(s.current_interior == INT_THE_TOPS);
    int benny_idx = find_actor_by_substr(&s, "BENNY");
    assert(benny_idx >= 0);
    dialogue_open_for_actor(&s, benny_idx);
    dialogue_select_option(&s, 0);
    assert(s.has_platinum_chip == 1);
    assert(s.quests[1].completed == 1);
    assert(s.active_quest_idx == 7); /* Auto-transitions into Act II: The House Always Wins! */
    int has_maria = 0;
    for (int wi = 0; wi < s.weapon_count; wi++) {
        if (strstr(s.weapons[wi].name, "MARIA") != NULL) has_maria = 1;
    }
    assert(has_maria == 1);

    /* Act II: Enter Lucky 38 Penthouse (5th interior!) -> Deliver Platinum Chip to Mr. House! */
    engine_enter_interior_id(&s, INT_LUCKY_38, "Lucky 38 Penthouse");
    assert(s.current_interior == INT_LUCKY_38);
    int house_idx = find_actor_by_substr(&s, "MR. HOUSE");
    assert(house_idx >= 0);
    dialogue_open_for_actor(&s, house_idx);
    dialogue_select_option(&s, 0); /* Deliver Chip to Mr. House -> Mk II + Lucky 38 Laser + 600 Caps! */
    assert((s.story_mask & STORY_HOUSE_CHIP) != 0);
    assert(s.quests[7].completed == 1);
    int has_laser = 0;
    for (int wi = 0; wi < s.weapon_count; wi++) {
        if (strstr(s.weapons[wi].name, "LUCKY 38 LASER") != NULL) has_laser = 1;
    }
    assert(has_laser == 1);
    s.dialogue.active = 0;

    /* Also verify Boone's One for My Baby in Novac! */
    assert(engine_travel_to_cell(&s, 2) == 0);
    int boone_idx = find_actor_by_substr(&s, "BOONE");
    assert(boone_idx >= 0);
    dialogue_open_for_actor(&s, boone_idx);
    dialogue_select_option(&s, 0); /* Guns 45 -> 1st Recon Beret */
    assert((s.story_mask & STORY_BOONE_BERET) != 0);
    assert(s.quests[5].completed == 1);
    s.dialogue.active = 0;

    /* Return to Lucky 38 to test Save/Load v2 with 5th interior! */
    engine_travel_to_cell(&s, 4);
    engine_enter_interior_id(&s, INT_LUCKY_38, "Lucky 38 Penthouse");

    assert(s.player_stats.level >= 2);
    assert(s.player_stats.pending_skill_pts > 0);
    rpg_open_levelup(&s);
    assert(rpg_levelup_spend_skill(&s, 0) == 1);
    if (s.player_stats.pending_perk_picks > 0) {
        assert(rpg_levelup_pick_perk(&s, FNV_PERK_TOUGHNESS) == 1);
    }
    s.levelup.active = 0;

    s.player_stats.rads = 200;
    assert(engine_use_radaway(&s) == 1 && s.player_stats.rads < 200);
    fnv_apply_limb_damage(&s.player_stats, FNV_PART_L_LEG, 100);
    assert(fnv_has_crippled_leg(&s.player_stats) == 1);
    assert(engine_use_doctors_bag(&s) == 1 && fnv_has_crippled_leg(&s.player_stats) == 0);
    s.weapon.condition = 50.0f;
    assert(engine_repair_active_weapon(&s) == 1 && s.weapon.condition > 70.0f);

    /* Save / Load v2 round-trip (interior + continuous exterior coordinates) */
    s.player_pos.x = 2.5f; s.player_pos.z = -1.5f;
    s.radio_station = 1;
    assert(save_write_slot(&s, s.save_path) == 0);
    assert(save_slot_exists(s.save_path) == 1);

    EngineState loaded;
    engine_init_defaults(&loaded);
    assert(save_read_slot(&loaded, s.save_path) == 0);
    assert(loaded.in_interior == 1 && loaded.current_interior == INT_LUCKY_38);
    assert(loaded.current_zone == ZONE_STRIP);
    assert(loaded.has_platinum_chip == 1);
    assert(loaded.quests[7].completed == 1);
    assert(loaded.radio_station == 1);
    assert(loaded.player_pos.x > 2.0f && loaded.player_pos.z < -1.0f);
    remove(s.save_path);

    engine_audio_init();
    audio_play_sfx(SFX_GUNSHOT);
    int16_t pcm[256];
    memset(pcm, 0, sizeof(pcm));
    audio_render_block(pcm, 128);
    int nonzero = 0;
    for (int i = 0; i < 256; i++) if (pcm[i] != 0) nonzero++;
    assert(nonzero > 64);
    engine_audio_shutdown();

    printf("[PASS] Full Act I Story (Doc Mitchell->Goodsprings->Primm->Novac->Boulder->The Tops/Benny), RPG, Save/Load v2 & Audio\n");
}

static void test_v7_retail_models_catalog_and_streaming(const char *data_dir) {
    EngineState s;
    engine_init_defaults(&s);
    assert(engine_load_data_assets(&s, data_dir) == 0);
    assert(s.manifest.plugin_count == 6);
    assert(s.manifest.pref_door_count == 6);
    assert(s.manifest.pref_ref_count == 18);
    assert(s.manifest.has_custom_pmdl == 1);
    assert(s.manifest.has_baked_panm == 1);
    assert(s.manifest.panm_decoded_real_kf == 1);
    assert(s.travel_cell_count >= 10);

    /* Verify retail v0.7.0 model_catalog.txt & tex_catalog.txt loaded! */
    assert(s.catalog.char_count >= 3);
    assert(s.catalog.arch_count >= 1);
    assert(s.catalog.tex_ground_count >= 1);
    assert(s.catalog.tex_arch_count >= 1);

    /* Verify ESM MODL without "meshes\\" was automatically prefixed to "meshes/..." in world_assets.pmap */
    int found_prefixed_modl = 0;
    for (int i = 0; i < s.asset_map_count; i++) {
        if (strncmp(s.asset_map[i].model_path, "meshes/", 7) == 0) {
            found_prefixed_modl = 1;
            break;
        }
    }
    assert(found_prefixed_modl == 1);

    /* Verify CLUT8 + 3-level hardware mipmaps + non-diffuse _n.dds skipped */
    assert(s.ground_tex_hdr.format == FNVPSP_PSM_T8);
    assert((s.ground_tex_hdr.flags & FNVPSP_PTEX_FLAG_HAS_CLUT) != 0);
    assert(s.ground_tex_hdr.mip_levels == 3);
    assert(s.manifest.tex_clut8_count >= 4);
    assert(s.manifest.tex_mipmapped_count >= 4);
    char skipped_norm[512];
    snprintf(skipped_norm, sizeof(skipped_norm), "%s/textures/architecture/saloon_wood_n.ptex", data_dir);
    FILE *nfp = fopen(skipped_norm, "rb");
    assert(nfp == NULL);

    /* Verify original character .pmdl models + retail headhuman.pmdl loaded, preloaded & symmetric non-sliver! */
    assert(s.core_models_preloaded == 1);
    assert(s.manifest.char_models_loaded >= 4);
    assert(s.player_model_idx >= 0);
    assert(s.models[s.player_model_idx].is_sliver == 0);
    assert(s.head_model_idx >= 0);
    assert(s.world_tex_slot >= 0);
    assert(s.models[s.player_model_idx].hdr.bounds_center[1] >= -0.25f &&
           s.models[s.player_model_idx].hdr.bounds_center[1] <= 0.25f);

    ActorPose pose;
    anim_sample_clip(&pose, &s.walk_clip, 1.57f, 0.0f);
    assert(pose.l_leg_pitch > 0.2f && pose.r_leg_pitch < -0.2f);

    /* Exit Doc Mitchell's House into Goodsprings -> verify character .pmdl + XTEL door bound */
    engine_exit_to_exterior(&s);
    int found_xtel = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].kind == 6 && s.props[i].dest_cell_id != 0) found_xtel = 1;
    }
    assert(found_xtel == 1);

    int vic_idx = find_actor_by_substr(&s, "VICTOR");
    assert(vic_idx >= 0 && s.enemies[vic_idx].model_idx >= 0);
    assert(strstr(s.models[s.enemies[vic_idx].model_idx].rel_path, "securitron") != NULL);
    int cobb_idx = find_actor_by_substr(&s, "JOE COBB");
    assert(cobb_idx >= 0 && s.enemies[cobb_idx].model_idx >= 0);
    assert(strstr(s.models[s.enemies[cobb_idx].model_idx].rel_path, "raider") != NULL);

    /* Enter The Tops -> verify Benny bound to checkered-suit character .pmdl */
    engine_enter_interior_id(&s, INT_THE_TOPS, "The Tops Casino");
    int benny_idx = find_actor_by_substr(&s, "BENNY");
    assert(benny_idx >= 0 && s.enemies[benny_idx].model_idx >= 0);
    assert(strstr(s.models[s.enemies[benny_idx].model_idx].rel_path, "benny") != NULL);

    engine_free_assets(&s);
    printf("[PASS] Retail FNV user_ver==11 NIF parsing, ESM 'meshes/' prefix, on-disk streaming, catalog binding, CLUT8 + 3-level mips & .kf decoding\n");
}

int main(int argc, char **argv) {
    test_v7_seamless_open_world_mojave();
    test_act1_story_mojave_map_and_rpg();
    if (argc >= 2) test_v7_retail_models_catalog_and_streaming(argv[1]);
    return 0;
}
