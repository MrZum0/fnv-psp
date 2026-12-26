#include "../psp_engine/src/engine_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_gameplay_and_dialogue(void) {
    EngineState s;
    engine_init_defaults(&s);
    assert(s.mode == MODE_TITLE);
    assert(s.cfg.third_person_only == 1 && s.cfg.ads_enabled == 0);

    /* Leave Title Screen */
    InputState in;
    memset(&in, 0, sizeof(in));
    in.pause_pressed = 1;
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.mode == MODE_PLAY);

    /* Stats, Inventory, Stimpak, Weapon Swap & Level-Up */
    assert(fnv_calc_max_ap(&s.player_stats) == 86);
    assert(fnv_calc_carry_weight(&s.player_stats) == 210.0f);
    s.player_stats.hp = 100;
    assert(engine_use_stimpak(&s) == 1 && s.player_stats.hp > 100);
    int prev_w = s.active_weapon_idx;
    engine_swap_weapon(&s);
    assert(s.active_weapon_idx != prev_w);
    assert(fnv_award_xp(&s.player_stats, 250) == 1 && s.player_stats.level == 2);

    /* Interactive NPC dialogue + Speech skill check */
    s.player_pos = s.enemies[3].pos; /* Walk up to Victor */
    assert(engine_try_interact(&s) == 1);
    assert(s.dialogue.active == 1 && s.dialogue.option_count >= 2);
    int caps_before = s.player_stats.caps;
    dialogue_select_option(&s, 0); /* Speech 25 check passes with 30 */
    assert(s.player_stats.caps > caps_before);
    assert(strstr(s.dialogue.subtitle, "[PASSED]") != NULL);
    s.dialogue.active = 0;

    /* V.A.T.S. (L), part select, queue & execute (R) */
    memset(&in, 0, sizeof(in));
    in.vats_pressed = 1;
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.vats.active == 1);
    memset(&in, 0, sizeof(in));
    in.part_next = 1;
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.vats.selected_part == FNV_PART_HEAD);
    memset(&in, 0, sizeof(in));
    in.fire_pressed = 1;
    for (int i = 0; i < 6; i++) {
        engine_step_simulation(&s, &in, 1.0f / 30.0f);
        if (s.vats.executing) break;
    }
    assert(s.vats.executing == 1);
    memset(&in, 0, sizeof(in));
    for (int i = 0; i < 80; i++) engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.vats.executing == 0);
    printf("[PASS] Title -> Play, Dialogue skill check, V.A.T.S., Inventory & Level-Up\n");
}

static void test_physics_and_anim(void) {
    EngineState s;
    engine_init_defaults(&s);

    Vec3 p = { -9.5f, 0.0f, -9.0f };
    physics_resolve_actor_props(&p, 0.48f, s.props, s.prop_count);
    Aabb3 saloon = physics_prop_aabb(&s.props[0]);
    assert(p.x <= saloon.min.x - 0.47f || p.x >= saloon.max.x + 0.47f ||
           p.z <= saloon.min.z - 0.47f || p.z >= saloon.max.z + 0.47f);

    Vec3 a = { -9.5f, 1.2f, -2.0f }, b = { -9.5f, 1.2f, -16.0f };
    assert(physics_has_los(a, b, s.props, s.prop_count) == 0);
    Vec3 c = { 0.0f, 1.2f, 8.0f }, d = { 0.0f, 1.2f, -2.0f };
    assert(physics_has_los(c, d, s.props, s.prop_count) == 1);

    float y = 0.0f, vy = 0.0f; int grounded = 1;
    physics_step_vertical(&y, &vy, &grounded, 1, 1.0f / 30.0f);
    assert(y > 0.0f && grounded == 0);
    for (int i = 0; i < 60; i++) physics_step_vertical(&y, &vy, &grounded, 0, 1.0f / 30.0f);
    assert(y == 0.0f && grounded == 1);
    printf("[PASS] Physics collision, jump gravity & ray-AABB LOS\n");
}

static void test_full_v3_assets(const char *data_dir) {
    EngineState s;
    engine_init_defaults(&s);
    assert(engine_load_data_assets(&s, data_dir) == 0);
    assert(s.manifest.plugin_count == 6);
    assert(s.manifest.pmap_count >= 6);
    assert(s.manifest.pref_ref_count == 12);
    assert(s.manifest.dlg_topic_count == 6);
    assert(s.manifest.dlg_line_count == 6);
    assert(s.manifest.quest_log_count == 12); /* CNAM + NNAM per quest x 6 */
    assert(s.manifest.has_custom_pmdl == 1);
    /* Embedded DDS texture path from NIF must replace guessed model basename! */
    assert(strstr(s.models[0].hdr.texture_name, "mojave_sand.ptex") != NULL);
    assert(s.manifest.has_ground_ptex == 1);
    assert(s.manifest.has_baked_panm == 1 && s.walk_clip.loaded == 1);

    ActorPose pose;
    anim_sample_clip(&pose, &s.walk_clip, 1.57f, 0.25f);
    assert(pose.l_leg_pitch > 0.1f && pose.r_leg_pitch < -0.1f);

    /* Fast travel to Dead Money (Villa Piazza) switches atmosphere palette */
    uint32_t mojave_sky = s.sky_abgr;
    assert(s.travel_cell_count == 6);
    assert(engine_travel_to_cell(&s, 1) == 0);
    assert(strcmp(s.manifest.active_cell, "Villa Piazza") == 0);
    assert(s.sky_abgr != mojave_sky);

    /* Dialogue uses real extracted PDLG line */
    s.player_pos = s.enemies[3].pos;
    dialogue_open_for_actor(&s, 3);
    assert(strcmp(s.dialogue.options[0].prompt, "Tell me about the town.") == 0);
    assert(s.dialogue.options[0].skill_id == 1 && s.dialogue.options[0].skill_req == 25);

    engine_free_assets(&s);
    printf("[PASS] Loaded PMAP/PDLG/PREF/PMDL(embedded .ptex)/PANM + DLC Fast Travel\n");
}

int main(int argc, char **argv) {
    test_gameplay_and_dialogue();
    test_physics_and_anim();
    if (argc >= 2) test_full_v3_assets(argv[1]);
    return 0;
}
