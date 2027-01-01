#include "engine_v2.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    /* Standalone self-test pack */
    const char *st_dir = "/tmp/fnv2_wa_standalone_st";
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "rm -rf %s && ./pipeline_core/fnv-pipeline --self-test --output %s >/dev/null", st_dir, st_dir);
    assert(system(cmd) == 0);

    EngineV2 e; memset(&e, 0, sizeof(e));
    config_defaults(&e.cfg);
    e.player_o2 = 100.0f; e.time_of_day = 10.0f; e.cam_dist = 3.2f; e.rng_state = 12345u;

    /* 0. Built-in diagnostic room (Review Focus #5 / #19): real floor+walls+Doc Mitchell! */
    assert(world_load_diagnostic_room(&e) == 0);
    assert(e.diagnostic_room_active == 1);
    assert(e.col_tri_count >= 10u && e.actor_count >= 1u);
    e.diagnostic_room_active = 0;

    char eb[256]; snprintf(eb, sizeof(eb), "%s/EBOOT.PBP", st_dir);
    assert(pak_vfs_mount(&e.vfs, eb, NULL) == 0);

    void *buf = NULL; uint32_t sz = 0;
    assert(pak_vfs_read_file(&e.vfs, "data/world_index.pidx", &buf, &sz) == 0);
    memcpy(&e.world_idx, buf, sizeof(e.world_idx)); free(buf);
    assert(pak_vfs_read_file(&e.vfs, "data/voice_index.pvox", &buf, &sz) == 0);
    memcpy(&e.voice_hdr, buf, sizeof(e.voice_hdr)); free(buf);
    e.voice_index_loaded = 1;

    assert(world_init(&e) == 0);
    assert(e.current_cell_id == FNV2_FORM_CELL_DOC_MITCHELL);
    assert(e.col_tri_count >= 10u);

    /* 1. Review Focus #4: Concave interior wall stop + open doorway pass-through */
    e.mode = MODE_PLAY;
    e.player_pos[0] = 0.0f; e.player_pos[1] = 0.0f; e.player_pos[2] = 0.0f;
    e.player_yaw = 0.0f; e.actions.move_x = 1.0f; e.actions.move_z = 0.0f;
    for (int f = 0; f < 90; f++) world_step_frame(&e, 1.0f / 30.0f);
    assert(e.player_pos[0] > 3.5f && e.player_pos[0] <= 4.75f && e.player_grounded == 1);

    e.player_pos[0] = 0.0f; e.player_pos[1] = 0.0f; e.player_pos[2] = -2.0f;
    e.actions.move_x = 0.0f; e.actions.move_z = -1.0f;
    for (int f = 0; f < 60; f++) world_step_frame(&e, 1.0f / 30.0f);
    assert(e.player_pos[2] < -5.2f);

    /* Camera spring-arm wall pull-in (#14): standing near North wall (z=+4.6) facing South (-Z)
     * must pull camera inside room (z <= 4.95), never clipping through the North wall! */
    e.player_pos[0] = 0.0f; e.player_pos[1] = 0.0f; e.player_pos[2] = 4.6f;
    e.player_yaw = 3.14159265f; /* facing -Z -> camera wants +Z behind player! */
    e.actions.move_x = 0.0f; e.actions.move_z = 0.0f;
    world_camera_update(&e, 0.033f);
    assert(e.cam_pos[2] <= 4.95f);

    /* 3D dy interactable check (#14): actor 6m directly above player must NOT be interactable */
    e.player_pos[0] = e.actors[0].pos[0]; e.player_pos[2] = e.actors[0].pos[2];
    e.player_pos[1] = e.actors[0].pos[1] - 6.0f;
    world_step_frame(&e, 0.033f);
    assert(e.nearby_actor_idx == -1);
    e.player_pos[1] = 0.0f;

    /* 2. XTEL Teleport -> Goodsprings exterior + 3x3 Rust cell ring streaming (#14)! */
    const Fnv2CellRef *door = NULL;
    for (uint32_t i = 0; i < e.cell_ref_count; i++) {
        if (e.cell_refs[i].flags & FNV2_REFF_HAS_XTEL) { door = &e.cell_refs[i]; break; }
    }
    assert(door != NULL && world_trigger_xtel_door(&e, door) == 0);
    assert(e.current_cell_id == FNV2_FORM_CELL_GOODSPRINGS && e.has_land == 1);
    assert(e.stream_ring_count == 9u); /* fnv_rs_stream_plan wired! */

    /* 3. Swimming + O2 drain + underwater lakebed floor clamp (#14)! */
    e.cell_hdr.water_height = 5.0f; /* Deep lake above ground ~0m */
    e.player_pos[0] = 0.0f; e.player_pos[1] = 2.0f; e.player_pos[2] = 0.0f;
    for (int f = 0; f < 45; f++) world_physics_step(&e, 1.0f / 30.0f);
    assert(e.player_swimming == 1 && e.player_o2 < 95.0f);
    /* Try sinking deep below ground (-10m) while swimming -> MUST clamp at terrain floor! */
    e.player_pos[1] = -10.0f;
    world_physics_step(&e, 1.0f / 30.0f);
    assert(e.player_pos[1] >= -1.0f);

    /* 4. Incoming hostile damage honors player's Sub-Dermal Implant +4 DT (#8)! */
    e.actor_count = 1u;
    e.actors[0].active = 1; e.actors[0].dead = 0; e.actors[0].hostile = 1;
    e.actors[0].pos[0] = e.player_pos[0]; e.actors[0].pos[2] = e.player_pos[2] + 1.0f;
    e.actors[0].attack_cd = 0.0f;
    e.stats.hp = 200.0f; e.stats.max_hp = 200.0f; e.stats.implant_mask = 0u;
    world_ai_step(&e, 0.033f);
    float dmg_base = 200.0f - e.stats.hp;

    e.actors[0].attack_cd = 0.0f;
    e.stats.hp = 200.0f; e.stats.implant_mask = (1u << FNV2_IMPLANT_SUBDERM);
    world_ai_step(&e, 0.033f);
    float dmg_subderm = 200.0f - e.stats.hp;
    assert(dmg_base > 0.0f && dmg_subderm < dmg_base - 2.0f);

    /* 5. Audio: Radio track titles + SFX counter + PVOX exact-offset playback (#5) */
    assert(audio_init(&e) == 0);
    audio_set_radio_station(&e, RADIO_NEW_VEGAS);
    audio_step(&e, 1.0f);
    assert(e.cur_radio_track[0] != '\0');
    assert(audio_play_voice_formid(&e, 0x00104C30u, 1u) == 0);
    assert(e.last_voice_form_id == 0x00104C30u && e.voice_ducking == 1 && e.audio_voice_played >= 1u);

    audio_shutdown();
    pak_vfs_unmount(&e.vfs);
    printf("ALL WORLD & AUDIO TESTS PASSED (DIAG-ROOM/RING-9/CAM-PULL/3D-DY/LAKEBED/DT/AUDIO)\n");
    return 0;
}
