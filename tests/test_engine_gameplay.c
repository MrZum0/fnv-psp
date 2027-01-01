#include "engine_v2.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    /* Standalone self-test pack */
    const char *st_dir = "/tmp/fnv2_gp_standalone_st";
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "rm -rf %s && ./pipeline_core/fnv-pipeline --self-test --output %s >/dev/null", st_dir, st_dir);
    assert(system(cmd) == 0);

    EngineV2 e; memset(&e, 0, sizeof(e));
    config_defaults(&e.cfg); e.rng_state = 0xCAFEBABEu;
    char eb[256]; snprintf(eb, sizeof(eb), "%s/EBOOT.PBP", st_dir);
    assert(pak_vfs_mount(&e.vfs, eb, NULL) == 0);
    world_init(&e);
    gameplay_init(&e);

    /* 1. CharGen + 16 Perks */
    e.stats.special[FNV2_STAT_END] = 9;
    e.stats.special[FNV2_STAT_INT] = 8;
    e.stats.tag_mask_lo = (uint8_t)((1u << FNV2_SKILL_GUNS) | (1u << FNV2_SKILL_SPEECH));
    gameplay_chargen_apply(&e);
    assert(e.stats.base_endurance == 9u && e.stats.skills[FNV2_SKILL_GUNS] >= 25u);
    for (uint32_t pk = 0; pk < FNV2_PERK_COUNT; pk++) assert(gameplay_grant_perk(&e, pk) == 1);

    /* 2. Dr. Usanagi Dialogue exposes ALL 9 Implants via Clinic menu + distinct per-NPC DACT_NEXT_NODE + DACT_ENDING (#8)! */
    e.stats.caps = 60000;
    gameplay_open_dialogue(&e, FNV2_FORM_NPC_USANAGI, "Dr. Usanagi");
    assert(e.dialogue.open == 1 && strstr(e.dialogue.npc_line, "Doc Mitchell") == NULL);
    /* Page 1 -> Next Page option exposes remaining implants including Monocyte Breeder! */
    int installed_via_dial = 0;
    for (int page = 0; page < 3; page++) {
        int next_idx = -1;
        for (int i = 0; i < e.dialogue.opt_count; i++) {
            if (strstr(e.dialogue.opts[i].text, "More Implants") != NULL) next_idx = i;
            else if (strstr(e.dialogue.opts[i].text, "Implant") != NULL || strstr(e.dialogue.opts[i].text, "Sub-Dermal") != NULL || strstr(e.dialogue.opts[i].text, "Monocyte") != NULL) {
                gameplay_dialogue_choose(&e, i);
                installed_via_dial++;
                gameplay_open_dialogue(&e, FNV2_FORM_NPC_USANAGI, "Dr. Usanagi");
                for (int p = 0; p < page; p++) {
                    for (int k = 0; k < e.dialogue.opt_count; k++) {
                        if (strstr(e.dialogue.opts[k].text, "More Implants")) { gameplay_dialogue_choose(&e, k); break; }
                    }
                }
            }
        }
        if (next_idx >= 0) gameplay_dialogue_choose(&e, next_idx);
    }
    assert(installed_via_dial >= 9 && e.stats.implants_installed == 9u);

    /* Benny DACT_NEXT_NODE must NOT print Doc Mitchell's Victor line! */
    gameplay_open_dialogue(&e, FNV2_FORM_NPC_BENNY, "Benny");
    gameplay_dialogue_choose(&e, 1); /* "You shot me in the head..." */
    assert(strstr(e.dialogue.npc_line, "Victor") == NULL);

    /* Hoover Dam Yes Man / Act III climax reaches MODE_ENDING via DACT_ENDING! */
    gameplay_open_dialogue(&e, 0x00116AD6u, "Yes Man"); /* Yes Man FormID */
    int end_opt = -1;
    for (int i = 0; i < e.dialogue.opt_count; i++) {
        if (strstr(e.dialogue.opts[i].text, "Hoover Dam") != NULL || strstr(e.dialogue.opts[i].text, "Ending") != NULL) end_opt = i;
    }
    assert(end_opt >= 0);
    gameplay_dialogue_choose(&e, end_opt);
    assert(e.mode == MODE_ENDING);

    /* 3. Aimed Gunfire (#8): enemy BEHIND player is NOT hit; enemy IN FRONT is hit! */
    e.mode = MODE_PLAY;
    e.actor_count = 1u;
    memset(&e.actors[0], 0, sizeof(e.actors[0]));
    e.actors[0].active = 1; e.actors[0].hostile = 1; e.actors[0].form_id = 0x0010BEEFu;
    e.actors[0].hp = 50.0f; e.actors[0].max_hp = 50.0f; e.actors[0].dt = 0.0f;
    e.player_pos[0] = 0.0f; e.player_pos[1] = 0.0f; e.player_pos[2] = 0.0f;
    e.player_yaw = 0.0f; /* facing +Z */
    e.actors[0].pos[0] = 0.0f; e.actors[0].pos[2] = -8.0f; /* BEHIND player! */
    e.weapon.mag_cur = 10; e.weapon.fire_cooldown = 0.0f; e.weapon.damage = 25.0f;
    gameplay_fire_weapon(&e);
    assert(e.actors[0].hp == 50.0f); /* Missed because target is behind player! */

    e.actors[0].pos[2] = 8.0f; /* IN FRONT of player (+Z)! */
    e.weapon.fire_cooldown = 0.0f;
    gameplay_fire_weapon(&e);
    assert(e.actors[0].hp < 50.0f); /* Hit! */

    /* 4. V.A.T.S. AP refund when mag_cur runs empty (#8)! */
    e.stats.ap = 80.0f; e.stats.max_ap = 80.0f;
    e.weapon.mag_cur = 1u;
    gameplay_vats_toggle(&e);
    gameplay_vats_queue_limb(&e, FNV2_LIMB_TORSO);
    gameplay_vats_queue_limb(&e, FNV2_LIMB_TORSO);
    gameplay_vats_queue_limb(&e, FNV2_LIMB_TORSO); /* 3 queued (54 AP spent), only 1 bullet in mag! */
    gameplay_vats_execute(&e);
    assert(e.stats.ap > 55.0f); /* Refunded 36 AP for 2 unfired shots (80 - 18 = 62 AP)! */

    /* 5. Container loot flag prevents infinite caps exploit (#8)! */
    e.mode = MODE_PLAY;
    e.nearby_actor_idx = -1; e.nearby_ref_idx = 0;
    e.cell_ref_count = 1u;
    memset(&e.cell_refs[0], 0, sizeof(e.cell_refs[0]));
    e.cell_refs[0].form_id = 0x00109901u; e.cell_refs[0].kind = FNV2_REF_CONTAINER;
    int caps0 = e.stats.caps;
    gameplay_interact(&e);
    int caps1 = e.stats.caps;
    gameplay_interact(&e); /* Second loot attempt on same container! */
    int caps2 = e.stats.caps;
    assert(caps1 > caps0 && caps2 == caps1);

    /* 6. Real interactive Minigames (#8): Lockpick misalignment does NOT auto-win; Hack likeness works; Blackjack hit/stand! */
    gameplay_start_minigame(&e, MG_LOCKPICK, 2, 0x00109902u);
    e.minigame.pin_angle = 0.0f; e.minigame.sweet_spot = 0.8f; /* Far off sweet spot! */
    gameplay_minigame_input(&e, 1);
    assert(e.minigame.active == 1 && e.minigame.result == 0); /* Did NOT auto-win! */
    e.minigame.pin_angle = 0.8f; /* Align pin -> now succeeds! */
    gameplay_minigame_input(&e, 1);
    assert(e.minigame.result == 1);

    gameplay_start_minigame(&e, MG_HACK, 2, 0x00109903u);
    int wrong = (e.minigame.secret_idx + 1) % 4;
    e.minigame.cursor = wrong;
    gameplay_minigame_input(&e, 1);
    assert(e.minigame.active == 1 && e.minigame.attempts_left == 3 && strstr(e.minigame.status_msg, "LIKENESS") != NULL);
    e.minigame.cursor = e.minigame.secret_idx;
    gameplay_minigame_input(&e, 1);
    assert(e.minigame.result == 1);

    gameplay_start_minigame(&e, MG_BLACKJACK, 1, 0x00109904u);
    gameplay_minigame_input(&e, 1); /* Deal/Hit -> stays active unless bust/21 */
    assert(e.minigame.player_score > 0);
    if (e.minigame.active) gameplay_minigame_input(&e, 2); /* Stand -> resolves! */
    assert(e.minigame.active == 0 && e.minigame.result != 0);

    /* 7. Edge-triggered menu cursor (holding pitch across 5 frames moves cursor ONCE!) + Pause toggle (#8) */
    e.mode = MODE_PAUSE; e.menu_cursor = 0;
    e.actions.cam_pitch = -1.0f; e.actions.interact = 0; e.actions.pause = 0;
    for (int f = 0; f < 5; f++) gameplay_step(&e, 1.0f / 30.0f);
    assert(e.menu_cursor == 1); /* Moved ONCE, not 5 times! */

    /* 8. Player death (hp <= 0) cleanly recovers instead of zombie 0-HP play (#8) */
    e.mode = MODE_PLAY; e.stats.hp = 0.0f;
    gameplay_step(&e, 1.0f / 30.0f);
    assert(e.mode == MODE_TITLE || e.stats.hp > 0.0f);

    /* 9. Companion recruitment + wheel */
    assert(gameplay_recruit_companion(&e, FNV2_COMP_EDE) == 1);
    assert(gameplay_recruit_companion(&e, FNV2_COMP_VERONICA) == 1);
    gameplay_companion_wheel(&e, 0);
    assert(e.companions[FNV2_COMP_VERONICA].aggressive == 1u);

    pak_vfs_unmount(&e.vfs);
    printf("ALL ENGINE GAMEPLAY TESTS PASSED (REAL-MG/9-IMPLANTS/AIM/VATS-AP/LOOT-GUARD/EDGE-MENU/DEATH)\n");
    return 0;
}
