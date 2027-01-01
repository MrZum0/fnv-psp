#define _POSIX_C_SOURCE 200809L
#include "../psp_engine/src/engine_types.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_test_pmdl(const char *path, float hx, float hy, float hz) {
    /* 4-ring symmetric 3D humanoid/creature tube (32 verts, 144 indices) so real anatomical verifier accepts it! */
    FnvPspVertex v[32];
    uint16_t idx[144];
    memset(v, 0, sizeof(v));
    const float ys[4] = { 0.0f, hy * 0.35f, hy * 0.68f, hy };
    const float ox[8] = { -1.0f, -0.5f, 0.5f, 1.0f, 1.0f, 0.5f, -0.5f, -1.0f };
    const float oz[8] = {  1.0f,  1.0f, 1.0f, 1.0f,-1.0f,-1.0f, -1.0f, -1.0f };
    for (int r = 0; r < 4; r++) {
        for (int k = 0; k < 8; k++) {
            int i = r * 8 + k;
            v[i].x = ox[k] * hx;
            v[i].y = ys[r];
            v[i].z = oz[k] * hz;
            v[i].color = 0xFFFFFFFFu;
        }
    }
    int n = 0;
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < 8; k++) {
            int kn = (k + 1) % 8;
            uint16_t a = (uint16_t)(r * 8 + k);
            uint16_t b = (uint16_t)(r * 8 + kn);
            uint16_t c = (uint16_t)((r + 1) * 8 + kn);
            uint16_t d = (uint16_t)((r + 1) * 8 + k);
            idx[n++] = a; idx[n++] = b; idx[n++] = c;
            idx[n++] = a; idx[n++] = c; idx[n++] = d;
        }
    }
    FnvPspModelHeader mh;
    memset(&mh, 0, sizeof(mh));
    mh.magic = FNVPSP_MAGIC_PMDL;
    mh.version = FNVPSP_FMT_VERSION;
    mh.vertex_count = 32;
    mh.index_count = (uint32_t)n;
    mh.bounds_min[0] = -hx; mh.bounds_min[1] = 0.0f; mh.bounds_min[2] = -hz;
    mh.bounds_max[0] =  hx; mh.bounds_max[1] = hy;   mh.bounds_max[2] =  hz;
    mh.flags = FNVPSP_PMDL_FLAG_NORMALS | FNVPSP_PMDL_FLAG_UVS | FNVPSP_PMDL_FLAG_COLORS;
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(&mh, 1, sizeof(mh), fp) == sizeof(mh));
    assert(fwrite(v, sizeof(FnvPspVertex), 32, fp) == 32);
    assert(fwrite(idx, sizeof(uint16_t), (size_t)n, fp) == (size_t)n);
    fclose(fp);
}

int main(void) {
    EngineState s;
    engine_init_defaults(&s);
    s.world_tex_slot = 5;
    s.rock_tex_slot = 99;
    s.char_tex_slot = 7;
    for (int i = 0; i < 6; i++) s.npc_tex_slots[i] = 80 + i;

    /* 1. Courier 6 Vault 21 TXST override (slot 42 on submesh 0, NOT base slot 12, NOT npc_tex_slots!) */
    LoadedModel v21_mdl;
    memset(&v21_mdl, 0, sizeof(v21_mdl));
    v21_mdl.loaded = 1;
    v21_mdl.tex_slot = 12;
    v21_mdl.submesh_count = 2;
    v21_mdl.submesh_tex[0] = 12;
    v21_mdl.submesh_tex[1] = 13;

    ActorEntity courier;
    memset(&courier, 0, sizeof(courier));
    snprintf(courier.name, sizeof(courier.name), "COURIER");
    courier.txst_tex_slot = 42;
    courier.txst_submesh_slot = 0;

    assert(gfx_resolve_char_submesh_tex(&s, &courier, 1, &v21_mdl, 0) == 42);
    assert(gfx_resolve_char_submesh_tex(&s, &courier, 1, &v21_mdl, 1) == 13);

    /* 2. Doc Mitchell & Powder Ganger keep real retail submesh_tex=17 (NO flat npc_tex_slots overwrite!) */
    LoadedModel doc_mdl;
    memset(&doc_mdl, 0, sizeof(doc_mdl));
    doc_mdl.loaded = 1;
    doc_mdl.tex_slot = 17;
    doc_mdl.submesh_count = 1;
    doc_mdl.submesh_tex[0] = 17;

    ActorEntity doc;
    memset(&doc, 0, sizeof(doc));
    snprintf(doc.name, sizeof(doc.name), "DOC MITCHELL");
    doc.txst_tex_slot = -1;
    assert(gfx_resolve_char_submesh_tex(&s, &doc, 0, &doc_mdl, 0) == 17);

    ActorEntity ganger;
    memset(&ganger, 0, sizeof(ganger));
    snprintf(ganger.name, sizeof(ganger.name), "POWDER GANGER");
    ganger.txst_tex_slot = -1;
    assert(gfx_resolve_char_submesh_tex(&s, &ganger, 0, &doc_mdl, 0) == 17);

    /* 3. Retail static prop (kind==2, use_raw_scale==1, 3 submeshes -> 10,11,12; NO rock_tex_slot=99 overwrite!) */
    LoadedModel prop_mdl;
    memset(&prop_mdl, 0, sizeof(prop_mdl));
    prop_mdl.loaded = 1;
    prop_mdl.tex_slot = 10;
    prop_mdl.submesh_count = 3;
    prop_mdl.submesh_tex[0] = 10;
    prop_mdl.submesh_tex[1] = 11;
    prop_mdl.submesh_tex[2] = 12;

    WorldProp wp;
    memset(&wp, 0, sizeof(wp));
    wp.kind = 2;
    wp.use_raw_scale = 1;
    wp.txst_tex_slot = -1;
    assert(gfx_resolve_prop_submesh_tex(&s, &wp, &prop_mdl, 0) == 10);
    assert(gfx_resolve_prop_submesh_tex(&s, &wp, &prop_mdl, 1) == 11);
    assert(gfx_resolve_prop_submesh_tex(&s, &wp, &prop_mdl, 2) == 12);

    /* Prop TXST override on submesh 1 */
    wp.txst_tex_slot = 55;
    wp.txst_submesh_slot = 1;
    assert(gfx_resolve_prop_submesh_tex(&s, &wp, &prop_mdl, 1) == 55);
    assert(gfx_resolve_prop_submesh_tex(&s, &wp, &prop_mdl, 0) == 10);

    /* 4. Per-species Creature & DLC Character retail .pmdl binding (distinct slots, NOT forced to -1!) */
    assert(system("rm -rf /tmp/fnv22_gfx_test && "
                  "mkdir -p /tmp/fnv22_gfx_test/disc/meshes/creatures/gecko "
                  "/tmp/fnv22_gfx_test/disc/meshes/creatures/deathclaw "
                  "/tmp/fnv22_gfx_test/disc/meshes/creatures/nvsecuritron "
                  "/tmp/fnv22_gfx_test/disc/meshes/nvdlc02/armor/joshuagraham "
                  "/tmp/fnv22_gfx_test/disc/meshes/nvdlc04/armor/ulysses "
                  "/tmp/fnv22_gfx_test/disc/meshes/nvdlc01/creatures/ghostperson "
                  "/tmp/fnv22_gfx_test/ms0/video") == 0);

    write_test_pmdl("/tmp/fnv22_gfx_test/disc/meshes/creatures/gecko/nvgecko.pmdl", 30, 80, 45);
    write_test_pmdl("/tmp/fnv22_gfx_test/disc/meshes/creatures/deathclaw/deathclaw.pmdl", 55, 160, 55);
    write_test_pmdl("/tmp/fnv22_gfx_test/disc/meshes/creatures/nvsecuritron/nvsecuritron.pmdl", 40, 120, 40);
    write_test_pmdl("/tmp/fnv22_gfx_test/disc/meshes/nvdlc02/armor/joshuagraham/outfitm.pmdl", 30, 115, 24);
    write_test_pmdl("/tmp/fnv22_gfx_test/disc/meshes/nvdlc04/armor/ulysses/outfitm.pmdl", 30, 115, 24);
    write_test_pmdl("/tmp/fnv22_gfx_test/disc/meshes/nvdlc01/creatures/ghostperson/ghostperson.pmdl", 30, 115, 24);

    snprintf(s.data_dir, sizeof(s.data_dir), "/tmp/fnv22_gfx_test/disc");
    snprintf(s.sidecar_dir, sizeof(s.sidecar_dir), "/tmp/fnv22_gfx_test/ms0");
    s.core_models_preloaded = 0;

    const char *names[6] = {
        "MOJAVE GECKO", "DEATHCLAW", "VICTOR (SECURITRON)",
        "JOSHUA GRAHAM", "ULYSSES", "GHOST TRAPPER"
    };
    s.enemy_count = 6;
    for (int i = 0; i < 6; i++) {
        memset(&s.enemies[i], 0, sizeof(ActorEntity));
        s.enemies[i].active = 1;
        s.enemies[i].model_idx = -1;
        s.enemies[i].txst_tex_slot = -1;
        snprintf(s.enemies[i].name, sizeof(s.enemies[i].name), "%s", names[i]);
    }
    assets_bind_character_models(&s);
    for (int i = 0; i < 6; i++) {
        assert(s.enemies[i].model_idx >= 0);
        for (int j = i + 1; j < 6; j++) {
            assert(s.enemies[i].model_idx != s.enemies[j].model_idx);
        }
    }

    /* 5. Suppress procedural interior room shell when retail_interior_loaded == 1 */
    s.in_interior = 1;
    s.retail_interior_loaded = 0;
    assert(gfx_should_draw_interior_room_shell(&s) == 1);
    s.retail_interior_loaded = 1;
    assert(gfx_should_draw_interior_room_shell(&s) == 0);

    /* 6. Paired .mps + .mp3 cutscene resolution across Hybrid dual-root VFS */
    FILE *fmps = fopen("/tmp/fnv22_gfx_test/ms0/video/fnvintro.mps", "wb"); assert(fmps != NULL);
    assert(fwrite("MPS0", 1, 4, fmps) == 4); fclose(fmps);
    FILE *fmp3 = fopen("/tmp/fnv22_gfx_test/ms0/video/fnvintro.mp3", "wb"); assert(fmp3 != NULL);
    uint8_t mp3h[4] = { 0xFF, 0xFB, 0x90, 0x00 }; assert(fwrite(mp3h, 1, 4, fmp3) == 4); fclose(fmp3);

    assert(media_open_cutscene(&s, "FNVIntro") == 0);
    assert(strstr(media_get_active_video_path(), "fnvintro.mps") != NULL);
    assert(strstr(media_get_active_audio_path(), "fnvintro.mp3") != NULL);

    engine_free_assets(&s);
    printf("ALL V22 RETAIL GFX, TXST, CREATURE & MEDIA TESTS PASSED\n");
    return 0;
}
