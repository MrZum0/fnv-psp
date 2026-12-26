#include "../psp_engine/src/engine_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_rpg_perks_factions_barter_save(void) {
    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.save_path, sizeof(s.save_path), "/tmp/fnv_v4_test_slot0.fnvsav");
    remove(s.save_path);

    /* Leave Title Screen */
    InputState in;
    memset(&in, 0, sizeof(in));
    in.pause_pressed = 1;
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.mode == MODE_PLAY);

    /* Faction Reputation titles */
    rpg_add_faction_rep(&s, FNV_FAC_GOODSPRINGS, 50, 0);
    assert(strcmp(fnv_faction_rep_title(&s.player_stats.factions[FNV_FAC_GOODSPRINGS]), "LIKED") == 0);
    fnv_faction_add_rep(&s.player_stats, FNV_FAC_POWDERGANGERS, 0, 80);
    assert(strcmp(fnv_faction_rep_title(&s.player_stats.factions[FNV_FAC_POWDERGANGERS]), "VILIFIED") == 0);

    /* Level-up -> Skill Points + Perk selection (Toughness +3 DT, Action Boy +15 AP) */
    int dt_before = fnv_calc_effective_dt(&s.player_stats);
    int ap_before = fnv_calc_max_ap(&s.player_stats);
    assert(fnv_award_xp(&s.player_stats, 250) == 1);
    assert(s.player_stats.level == 2);
    assert(s.player_stats.pending_skill_pts >= 13);
    assert(s.player_stats.pending_perk_picks == 1);
    rpg_open_levelup(&s);
    assert(s.levelup.active == 1);
    uint8_t guns_before = s.player_stats.guns_skill;
    assert(rpg_levelup_spend_skill(&s, 0) == 1);
    assert(s.player_stats.guns_skill == guns_before + 3);
    assert(rpg_levelup_pick_perk(&s, FNV_PERK_TOUGHNESS) == 1);
    assert(fnv_calc_effective_dt(&s.player_stats) == dt_before + 3);
    assert(fnv_grant_perk(&s.player_stats, FNV_PERK_ACTION_BOY) == 1);
    assert(fnv_calc_max_ap(&s.player_stats) == ap_before + 15);
    s.levelup.active = 0;

    /* Limb crippling + Doctor's Bag + RadAway + Weapon CND Repair */
    s.player_stats.rads = 200;
    assert(engine_use_radaway(&s) == 1 && s.player_stats.rads < 200);
    rpg_damage_player(&s, 60, FNV_PART_L_LEG);
    assert(s.player_stats.limb_cnd[FNV_PART_L_LEG] < 100);
    fnv_apply_limb_damage(&s.player_stats, FNV_PART_L_LEG, 100);
    assert(fnv_has_crippled_leg(&s.player_stats) == 1);
    assert(engine_use_doctors_bag(&s) == 1 && fnv_has_crippled_leg(&s.player_stats) == 0);

    s.weapon.condition = 50.0f;
    assert(engine_repair_active_weapon(&s) == 1 && s.weapon.condition > 70.0f);

    /* Barter with Chet */
    int caps_pre = s.player_stats.caps;
    int stim_pre = s.inventory.items[fnv_inv_find_kind(&s.inventory, FNV_ITEM_AID, "STIMPAK")].quantity;
    rpg_open_barter(&s, "CHET");
    assert(s.barter.active == 1);
    assert(rpg_barter_buy_selected(&s) == 1);
    assert(s.player_stats.caps < caps_pre);
    assert(s.inventory.items[fnv_inv_find_kind(&s.inventory, FNV_ITEM_AID, "STIMPAK")].quantity == stim_pre + 1);
    s.barter.active = 0;

    /* Interactive Door -> Enter Prospector Saloon interior -> Doc Mitchell heal -> Exit */
    engine_enter_interior(&s, "Prospector Saloon");
    assert(s.in_interior == 1);
    assert(strcmp(s.manifest.active_cell, "Prospector Saloon") == 0);
    /* Find Doc Mitchell inside Saloon and heal via dialogue action 2 */
    int doc_idx = -1;
    for (int i = 0; i < s.enemy_count; i++) if (s.enemies[i].is_doctor) doc_idx = i;
    assert(doc_idx >= 0);
    s.player_stats.hp = 40; s.player_stats.rads = 120;
    dialogue_open_for_actor(&s, doc_idx);
    dialogue_select_option(&s, 0);
    assert(s.player_stats.hp == s.player_stats.hp_max && s.player_stats.rads == 0);
    s.dialogue.active = 0;
    engine_exit_to_exterior(&s);
    assert(s.in_interior == 0);

    /* Save / Load round-trip */
    s.player_pos.x = 7.5f; s.player_pos.z = -3.25f;
    s.radio_station = 1;
    assert(save_write_slot(&s, s.save_path) == 0);
    assert(save_slot_exists(s.save_path) == 1);

    EngineState loaded;
    engine_init_defaults(&loaded);
    assert(save_read_slot(&loaded, s.save_path) == 0);
    assert(loaded.player_stats.level == 2);
    assert(fnv_has_perk(&loaded.player_stats, FNV_PERK_TOUGHNESS) == 1);
    assert(loaded.radio_station == 1);
    assert(loaded.player_pos.x > 7.0f && loaded.player_pos.z < -3.0f);
    assert(strcmp(fnv_faction_rep_title(&loaded.player_stats.factions[FNV_FAC_GOODSPRINGS]), "LIKED") == 0);
    remove(s.save_path);

    /* Audio synthesizer produces real non-zero stereo PCM */
    engine_audio_init();
    audio_play_sfx(SFX_GUNSHOT);
    int16_t pcm[256];
    memset(pcm, 0, sizeof(pcm));
    audio_render_block(pcm, 128);
    int nonzero = 0;
    for (int i = 0; i < 256; i++) if (pcm[i] != 0) nonzero++;
    assert(nonzero > 64);
    engine_audio_shutdown();

    printf("[PASS] Factions, Perks, Level-Up, Limbs/RAD, Repair, Barter, Interiors, Save/Load & Audio\n");
}

static void test_v4_assets_and_real_kf(const char *data_dir) {
    EngineState s;
    engine_init_defaults(&s);
    assert(engine_load_data_assets(&s, data_dir) == 0);
    assert(s.manifest.plugin_count == 6);
    assert(s.manifest.pref_door_count == 6); /* 1 XTEL door per ESM x 6 ESMs */
    assert(s.manifest.pref_ref_count == 18); /* REFR + ACHR + XTEL DOOR x 6 ESMs */
    assert(s.manifest.has_custom_pmdl == 1);
    assert(strstr(s.models[0].hdr.texture_name, "mojave_sand.ptex") != NULL);
    /* Must confirm REAL binary NiTransformData quaternion curves were decoded (flags bit 1)! */
    assert(s.manifest.has_baked_panm == 1);
    assert(s.manifest.panm_decoded_real_kf == 1);

    ActorPose pose;
    anim_sample_clip(&pose, &s.walk_clip, 1.57f, 0.0f);
    assert(pose.l_leg_pitch > 0.2f && pose.r_leg_pitch < -0.2f);

    /* Verify cell_refs.pref bound an XTEL door destination */
    int found_xtel = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].kind == 6 && s.props[i].dest_cell_id != 0) found_xtel = 1;
    }
    assert(found_xtel == 1);

    engine_free_assets(&s);
    printf("[PASS] Real .kf NiTransformData decoding, 6 XTEL doors & multi-ref cell population\n");
}

int main(int argc, char **argv) {
    test_rpg_perks_factions_barter_save();
    if (argc >= 2) test_v4_assets_and_real_kf(argv[1]);
    return 0;
}
