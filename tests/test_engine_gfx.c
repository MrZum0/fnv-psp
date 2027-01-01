#include "engine_v2.h"
#include "gfx/gfx_internal.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const Fnv2ItemRec *gameplay_find_item(const EngineV2 *e, uint32_t form_id) {
    if (!e) return NULL;
    for (uint32_t i = 0; i < e->item_count; i++) {
        if (e->items[i].form_id == form_id) return &e->items[i];
    }
    return NULL;
}

static char *read_text_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    assert(fp != NULL);
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1u);
    assert(buf != NULL);
    assert(fread(buf, 1, (size_t)sz, fp) == (size_t)sz);
    buf[sz] = '\0';
    fclose(fp);
    return buf;
}

int main(void) {
    /* Ensure standalone self-test pack exists */
    const char *st_dir = "/tmp/fnv2_gfx_standalone_st";
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "rm -rf %s && ./pipeline_core/fnv-pipeline --self-test --output %s >/dev/null", st_dir, st_dir);
    assert(system(cmd) == 0);

    /* 1. Static safety audit of psp_vfpu.h & gfx_texpool.c */
    char *vfpu_src = read_text_file("psp_engine/src/gfx/psp_vfpu.h");
    assert(strstr(vfpu_src, "C000") == NULL && strstr(vfpu_src, "S000") == NULL);
    assert(strstr(vfpu_src, "M000") == NULL && strstr(vfpu_src, "M100") == NULL);
    assert(strstr(vfpu_src, "M200") == NULL && strstr(vfpu_src, "M300") == NULL);
    assert(strstr(vfpu_src, "S400") != NULL);
    free(vfpu_src);

    char *tex_src = read_text_file("psp_engine/src/gfx/gfx_texpool.c");
    assert(strstr(tex_src, "lv.q") == NULL && strstr(tex_src, "sv.q") == NULL);
    assert(strstr(tex_src, "memcpy(") != NULL);
    free(tex_src);

    /* 2. Texture pool 2 MiB & 4 MiB budgets + LRU eviction */
    gfx_init(2u * 1024u * 1024u);
    assert(gfx_texpool_total_bytes() == 2u * 1024u * 1024u && gfx_texpool_slot_count() == 256u);
    gfx_set_vram_limit(4u * 1024u * 1024u);
    assert(gfx_texpool_total_bytes() == 4u * 1024u * 1024u && gfx_texpool_slot_count() == 384u);

    /* 3. Batched gfx_text draw calls & missing ASCII glyphs (#11)! */
    gfx_hud_audit_mut()->text_draw_calls = 0;
    gfx_hud_audit_mut()->text_glyph_pixels = 0;
    gfx_text(10, 10, 1, 0xFFFFFFFFu, "> HEAD (95%) * RADIO?=\"OK\"");
    assert(gfx_get_last_hud_audit()->text_draw_calls == 1); /* 1 batched draw call per string! */
    assert(gfx_get_last_hud_audit()->text_glyph_pixels > 140);
    assert(gfx_glyph_has_pixels('(') && gfx_glyph_has_pixels(')') && gfx_glyph_has_pixels('>'));
    assert(gfx_glyph_has_pixels('*') && gfx_glyph_has_pixels('?') && gfx_glyph_has_pixels('='));
    assert(gfx_glyph_has_pixels('"'));

    /* 4. Real self-test .ppak -> TXST override, alpha-test, stencil, & PANM anim loading (#15b) */
    EngineV2 e; memset(&e, 0, sizeof(e));
    e.is_self_test_fixture = 1;
    e.cfg.fog_near = 30.0f; e.cfg.fog_far = 86.0f; e.cfg.fov = 65.0f;
    char eb[256]; snprintf(eb, sizeof(eb), "%s/EBOOT.PBP", st_dir);
    assert(pak_vfs_mount(&e.vfs, eb, NULL) == 0);
    gfx_texpool_reset(2u * 1024u * 1024u);

    uint32_t mdl_human = fnv2_hash_str_ci("meshes/armor/vaultsuit/outfitm.nif");
    uint32_t mdl_shrub = fnv2_hash_str_ci("meshes/landscape/desert_shrub.nif");
    uint32_t tx_wall   = fnv2_hash_str_ci("textures/selftest/cabin_wall.dds");

    int h_slot = gfx_mesh_acquire(&e, mdl_human);
    int s_slot = gfx_mesh_acquire(&e, mdl_shrub);
    assert(h_slot >= 0 && s_slot >= 0);

    float pos[3] = {0, 0, 0}, rot[3] = {0, 0, 0};
    gfx_mesh_draw(&e, h_slot, tx_wall, pos, rot, 1.0f, 0.5f, 1);
    const GfxDrawAudit *aud = gfx_get_last_draw_audit();
    assert(aud->bound_tex_id == tx_wall);
    assert(aud->panm_used == 1u); /* #15b: .panm skeletal clip loaded and sampled! */

    gfx_mesh_draw(&e, s_slot, 0u, pos, rot, 1.0f, 0.0f, 0);
    aud = gfx_get_last_draw_audit();
    assert(aud->alpha_mode == FNV2_ALPHA_TEST && aud->alpha_threshold == 128u && aud->double_sided == 1u);

    /* 5. Pip-Boy DATA->QUESTS & DATA->NOTES use live runtime progress (#23)! */
    Fnv2QuestRec qdb[2]; memset(qdb, 0, sizeof(qdb));
    qdb[0].form_id = 0x104C1Cu; snprintf(qdb[0].title, sizeof(qdb[0].title), "Active Quest");
    qdb[1].form_id = 0x104C99u; snprintf(qdb[1].title, sizeof(qdb[1].title), "Unstarted Quest");
    e.quests_db = qdb; e.quests_db_count = 2u;
    e.quest_count = 1u; e.quests[0].quest_form_id = 0x104C1Cu; e.quests[0].stage = 20u;

    Fnv2NoteRec ndb[2]; memset(ndb, 0, sizeof(ndb));
    ndb[0].form_id = 0x104C40u; snprintf(ndb[0].title, sizeof(ndb[0].title), "Unlocked Note");
    ndb[1].form_id = 0x104C41u; snprintf(ndb[1].title, sizeof(ndb[1].title), "Locked Note");
    e.notes_db = ndb; e.notes_db_count = 2u;
    e.notes_count = 1u; e.notes_unlocked[0] = 0x104C40u;

    e.mode = MODE_PIPBOY; e.pipboy_tab = 2;
    e.pipboy_sub = 0; gfx_pipboy_draw(&e);
    assert(gfx_get_last_hud_audit()->pipboy_active_quests_shown == 1);
    e.pipboy_sub = 2; gfx_pipboy_draw(&e);
    assert(gfx_get_last_hud_audit()->pipboy_unlocked_notes_shown == 1);

    /* 6. HUD renders explicit UI for MODE_CHARGEN, MODE_PAUSE, MODE_COMP_WHEEL, MODE_WAIT_MENU, MODE_CUTSCENE */
    int modes[5] = { MODE_CHARGEN, MODE_PAUSE, MODE_COMP_WHEEL, MODE_WAIT_MENU, MODE_CUTSCENE };
    for (int i = 0; i < 5; i++) {
        gfx_hud_audit_mut()->text_draw_calls = 0;
        e.mode = modes[i];
        gfx_hud_draw(&e);
        assert(gfx_get_last_hud_audit()->text_draw_calls >= 2);
    }

    pak_vfs_unmount(&e.vfs);
    gfx_shutdown();
    printf("ALL ENGINE GFX TESTS PASSED (BATCHED-TEXT/GLYPHS/PANM/TXST/PIPBOY-LIVE/ALL-MODES)\n");
    return 0;
}
