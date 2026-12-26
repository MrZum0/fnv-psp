#include "../psp_engine/src/engine_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int find_actor_by_substr(const EngineState *s, const char *needle) {
    for (int i = 0; i < s->enemy_count; i++) {
        if (s->enemies[i].active && strstr(s->enemies[i].name, needle) != NULL) return i;
    }
    return -1;
}

static void test_act1_story_mojave_map_and_rpg(void) {
    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.save_path, sizeof(s.save_path), "/tmp/fnv_v5_test_saves/slot0.fnvsav");
    remove(s.save_path);

    /* Authentic opening: wake up inside Doc Mitchell's House! */
    assert(s.in_interior == 1);
    assert(s.current_interior == INT_DOC_MITCHELL);
    assert(strcmp(s.manifest.active_cell, "Doc Mitchell's House") == 0);
    assert(s.quest_count == 5);
    assert(strcmp(s.quests[0].title, "Ain't That a Kick in the Head") == 0);

    /* Leave Title Screen */
    InputState in;
    memset(&in, 0, sizeof(in));
    in.pause_pressed = 1;
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.mode == MODE_PLAY);

    /* Talk to Doc Mitchell (medical heal + STORY_TALKED_DOC) */
    int doc_idx = find_actor_by_substr(&s, "DOC MITCHELL");
    assert(doc_idx >= 0);
    s.player_stats.hp = 40; s.player_stats.rads = 120;
    dialogue_open_for_actor(&s, doc_idx);
    dialogue_select_option(&s, 1); /* Patch HP/limbs/rads */
    assert(s.player_stats.hp == s.player_stats.hp_max && s.player_stats.rads == 0);
    assert((s.story_mask & STORY_TALKED_DOC) != 0);
    s.dialogue.active = 0;

    /* Exit Doc Mitchell's House -> Goodsprings! Completes Q0 & auto-tracks They Went That-a-Way */
    engine_exit_to_exterior(&s);
    assert(s.in_interior == 0 && s.current_zone == ZONE_GOODSPRINGS);
    assert(s.quests[0].completed == 1);
    assert(s.active_quest_idx == 1);
    assert(strcmp(s.quest.title, "They Went That-a-Way") == 0);

    /* Talk to Victor in Goodsprings -> Lead to Primm */
    int vic_idx = find_actor_by_substr(&s, "VICTOR");
    assert(vic_idx >= 0);
    dialogue_open_for_actor(&s, vic_idx);
    dialogue_select_option(&s, 0); /* Primm lead */
    assert((s.story_mask & STORY_LEAD_PRIMM) != 0);
    assert(quest_target_zone(&s) == (int)ZONE_PRIMM);
    s.dialogue.active = 0;

    /* Fast travel to Primm -> Talk to Johnson Nash (Lead to Novac) + Vikki & Vance Primm Slimm */
    assert(engine_travel_to_cell(&s, 1) == 0); /* Primm */
    assert(s.current_zone == ZONE_PRIMM);
    int nash_idx = find_actor_by_substr(&s, "NASH");
    assert(nash_idx >= 0);
    dialogue_open_for_actor(&s, nash_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_LEAD_NOVAC) != 0);
    assert(quest_target_zone(&s) == (int)ZONE_NOVAC);
    s.dialogue.active = 0;

    /* Enter Vikki & Vance Casino -> Reprogram Primm Slimm (Science 25 check -> My Kind of Town!) */
    engine_enter_interior_id(&s, INT_VIKKI_VANCE, "Vikki & Vance Casino");
    assert(s.current_interior == INT_VIKKI_VANCE);
    int slimm_idx = find_actor_by_substr(&s, "SLIMM");
    assert(slimm_idx >= 0);
    dialogue_open_for_actor(&s, slimm_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_PRIMM_SHERIFF) != 0);
    assert(s.quests[3].completed == 1);
    s.dialogue.active = 0;

    /* Fast travel to Novac (Dinky the T-Rex!) -> Manny Vargas (Lead to Boulder City) + Cliff Briscoe That Gun */
    assert(engine_travel_to_cell(&s, 2) == 0); /* Novac */
    assert(s.current_zone == ZONE_NOVAC);
    int manny_idx = find_actor_by_substr(&s, "MANNY");
    assert(manny_idx >= 0);
    dialogue_open_for_actor(&s, manny_idx);
    dialogue_select_option(&s, 0);
    assert((s.story_mask & STORY_LEAD_BOULDER) != 0);
    s.dialogue.active = 0;

    /* Buy unique "THAT GUN (5.56)" from Cliff Briscoe */
    s.player_stats.caps += 400;
    rpg_open_barter(&s, "CLIFF BRISCOE");
    assert(strstr(s.barter.stock[0].name, "THAT GUN") != NULL);
    int w_before = s.weapon_count;
    assert(rpg_barter_buy_selected(&s) == 1);
    assert(s.weapon_count == w_before + 1);
    s.barter.active = 0;

    /* Fast travel to Boulder City -> Jessup Speech 35 Truce -> Boulder City Showdown + Lead to Strip! */
    assert(engine_travel_to_cell(&s, 3) == 0); /* Boulder City */
    assert(s.current_zone == ZONE_BOULDER_CITY);
    int jess_idx = find_actor_by_substr(&s, "JESSUP");
    assert(jess_idx >= 0);
    dialogue_open_for_actor(&s, jess_idx);
    dialogue_select_option(&s, 0); /* Speech 35 peaceful truce */
    assert((s.story_mask & STORY_BOULDER_TRUCE) != 0);
    assert((s.story_mask & STORY_LEAD_STRIP) != 0);
    assert(s.quests[4].completed == 1);
    assert(quest_target_zone(&s) == (int)ZONE_STRIP);
    s.dialogue.active = 0;

    /* Fast travel to New Vegas Strip -> Enter The Tops Casino -> Confront Benny for Platinum Chip & Maria! */
    assert(engine_travel_to_cell(&s, 4) == 0); /* New Vegas Strip */
    assert(s.current_zone == ZONE_STRIP);
    engine_enter_interior_id(&s, INT_THE_TOPS, "The Tops Casino");
    assert(s.current_interior == INT_THE_TOPS);
    int benny_idx = find_actor_by_substr(&s, "BENNY");
    assert(benny_idx >= 0);
    dialogue_open_for_actor(&s, benny_idx);
    dialogue_select_option(&s, 0); /* Speech 35 -> Platinum Chip + Maria! */
    assert(s.has_platinum_chip == 1);
    assert(s.quests[1].completed == 1);
    int has_maria = 0;
    for (int wi = 0; wi < s.weapon_count; wi++) {
        if (strstr(s.weapons[wi].name, "MARIA") != NULL) has_maria = 1;
    }
    assert(has_maria == 1);

    /* Level-up, Perks, Limbs, RAD, Repair */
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

    /* Save / Load v2 round-trip (restores interior = The Tops + Platinum Chip + story flags!) */
    s.player_pos.x = 2.5f; s.player_pos.z = -1.5f;
    s.radio_station = 1;
    assert(save_write_slot(&s, s.save_path) == 0);
    assert(save_slot_exists(s.save_path) == 1);

    EngineState loaded;
    engine_init_defaults(&loaded);
    assert(save_read_slot(&loaded, s.save_path) == 0);
    assert(loaded.in_interior == 1 && loaded.current_interior == INT_THE_TOPS);
    assert(loaded.current_zone == ZONE_STRIP);
    assert(loaded.has_platinum_chip == 1);
    assert(loaded.quests[1].completed == 1);
    assert(loaded.radio_station == 1);
    assert(loaded.player_pos.x > 2.0f && loaded.player_pos.z < -1.0f);
    remove(s.save_path);

    /* Audio synthesizer produces non-zero stereo PCM */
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

static void test_v6_characters_clut8_mips_and_kf(const char *data_dir) {
    EngineState s;
    engine_init_defaults(&s);
    assert(engine_load_data_assets(&s, data_dir) == 0);
    assert(s.manifest.plugin_count == 6);
    assert(s.manifest.pref_door_count == 6);
    assert(s.manifest.pref_ref_count == 18);
    assert(s.manifest.has_custom_pmdl == 1);
    assert(strstr(s.models[0].hdr.texture_name, "saloon_wood.ptex") != NULL);
    assert(s.manifest.has_baked_panm == 1);
    assert(s.manifest.panm_decoded_real_kf == 1);
    assert(s.travel_cell_count >= 10);

    /* Verify v0.6.0 CLUT8 (GU_PSM_T8) + 3-level hardware mipmaps + non-diffuse _n.dds skipped */
    assert(s.ground_tex_hdr.format == FNVPSP_PSM_T8);
    assert((s.ground_tex_hdr.flags & FNVPSP_PTEX_FLAG_HAS_CLUT) != 0);
    assert(s.ground_tex_hdr.mip_levels == 3);
    assert(s.manifest.tex_clut8_count >= 4);
    assert(s.manifest.tex_mipmapped_count >= 4);
    char skipped_norm[512];
    snprintf(skipped_norm, sizeof(skipped_norm), "%s/textures/architecture/saloon_wood_n.ptex", data_dir);
    FILE *nfp = fopen(skipped_norm, "rb");
    assert(nfp == NULL); /* _n.dds normal map must be skipped! */

    /* Verify original character .pmdl models loaded & bound to Courier + NPCs! */
    assert(s.manifest.char_models_loaded >= 4);
    assert(s.player_model_idx >= 0);
    assert(s.world_tex_slot >= 0);

    ActorPose pose;
    anim_sample_clip(&pose, &s.walk_clip, 1.57f, 0.0f);
    assert(pose.l_leg_pitch > 0.2f && pose.r_leg_pitch < -0.2f);

    /* Exit Doc Mitchell's House into Goodsprings -> verify Victor (Securitron), Raiders & XTEL door bound */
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
    printf("[PASS] Original character .pmdl binding (Courier/Securitron/Raider/Benny), CLUT8 + 3-level mipmaps, _n.dds skip & .kf decoding\n");
}

int main(int argc, char **argv) {
    test_act1_story_mojave_map_and_rpg();
    if (argc >= 2) test_v6_characters_clut8_mips_and_kf(argv[1]);
    return 0;
}
