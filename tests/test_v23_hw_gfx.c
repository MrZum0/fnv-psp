#define _POSIX_C_SOURCE 200809L
#include "fnvpsp_formats.h"
#include "engine_types.h"
#include "psp_vfpu_math.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_skinned_char_pmdl(const char *path) {
    FnvPspModelHeader mh;
    memset(&mh, 0, sizeof(mh));
    mh.magic = FNVPSP_MAGIC_PMDL;
    mh.version = FNVPSP_FMT_VERSION;
    mh.vertex_count = 4;
    mh.index_count = 6;
    mh.bounds_min[0] = -20.0f; mh.bounds_min[1] = 0.0f;   mh.bounds_min[2] = -10.0f;
    mh.bounds_max[0] =  20.0f; mh.bounds_max[1] = 100.0f; mh.bounds_max[2] =  10.0f;
    mh.flags = FNVPSP_PMDL_FLAG_NORMALS | FNVPSP_PMDL_FLAG_UVS | FNVPSP_PMDL_FLAG_COLORS |
               FNVPSP_PMDL_FLAG_CHARACTER | FNVPSP_PMDL_FLAG_SKINNED;

    FnvPspVertex v[4];
    memset(v, 0, sizeof(v));
    v[0] = (FnvPspVertex){ 0.0f, 0.0f, 0xFFFFFFFFu, 0, 0, 127, 0, -15.0f,  0.0f, 0.0f };
    v[1] = (FnvPspVertex){ 1.0f, 0.0f, 0xFFEEDDCCu, 0, 0, 127, 0,  15.0f,  0.0f, 0.0f };
    v[2] = (FnvPspVertex){ 1.0f, 1.0f, 0xFFCCBBAAu, 0, 0, 127, 0,  15.0f, 95.0f, 0.0f };
    v[3] = (FnvPspVertex){ 0.0f, 1.0f, 0xFFAA9988u, 0, 0, 127, 0, -15.0f, 95.0f, 0.0f };
    uint16_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    FnvPspSkinWeight sw[4] = {
        { 2, 0, 200, 55 },
        { 3, 0, 255, 0  },
        { 5, 1, 180, 75 },
        { 4, 1, 128, 127 }
    };
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(&mh, 1, sizeof(mh), fp) == sizeof(mh));
    assert(fwrite(v, sizeof(FnvPspVertex), 4, fp) == 4);
    assert(fwrite(idx, sizeof(uint16_t), 6, fp) == 6);
    assert(fwrite(sw, sizeof(FnvPspSkinWeight), 4, fp) == 4);
    fclose(fp);
}

int main(void) {
    /* 1. Review Focus #1: anim_pack_ge_skin_verts() exact 128==1.0f sum & corrupted weight clamping */
    {
        FnvPspVertex src[4] = {
            { 0.25f, 0.75f, 0xFFAABBCCu,  12, -34,  90, 0,  1.5f,  2.5f, -3.5f },
            { 0.50f, 0.50f, 0xFF112233u, -64,  64,   0, 0, -4.0f,  5.0f,  6.0f },
            { 0.10f, 0.90f, 0xFF445566u,   0, 127,   0, 0,  7.0f, -8.0f,  9.0f },
            { 0.80f, 0.20f, 0xFF778899u, 127,   0, -12, 0,  0.0f,  1.0f,  2.0f }
        };
        FnvPspSkinWeight w[4] = {
            {  1,  4, 200,  55 }, /* Normal 2-bone */
            {  2,  2, 255,   0 }, /* Single-bone */
            { 15, 99, 250, 250 }, /* Corrupted out-of-range bones & >255 sum */
            {  0,  7,   0,   0 }  /* Degenerate zero weights */
        };
        FnvPspHwSkinVertex dst[4];
        memset(dst, 0xAA, sizeof(dst));
        anim_pack_ge_skin_verts(src, w, dst, 4u);

        for (int i = 0; i < 4; i++) {
            unsigned sum = 0;
            for (int b = 0; b < 8; b++) sum += (unsigned)dst[i].weights[b];
            assert(sum == 128u);
            assert(dst[i].u == src[i].u && dst[i].v == src[i].v);
            assert(dst[i].color == src[i].color);
            assert(dst[i].nx == src[i].nx && dst[i].ny == src[i].ny && dst[i].nz == src[i].nz);
            assert(dst[i].x == src[i].x && dst[i].y == src[i].y && dst[i].z == src[i].z);
        }
        /* Vertex 0: bone 1 & bone 4 only */
        assert(dst[0].weights[1] > 90u && dst[0].weights[4] > 20u);
        assert(dst[0].weights[1] + dst[0].weights[4] == 128u);
        /* Vertex 1: single bone 2 == 128 */
        assert(dst[1].weights[2] == 128u);
    }

    /* 2. assets_load_pmdl_cached populates m->hw_skin_verts & engine_free_assets frees it */
    assert(system("rm -rf /tmp/fnv23_hw_test && mkdir -p /tmp/fnv23_hw_test/data/meshes/characters") == 0);
    const char *data_dir = "/tmp/fnv23_hw_test/data";
    write_skinned_char_pmdl("/tmp/fnv23_hw_test/data/meshes/characters/courier_vault21.pmdl");

    EngineState *s = (EngineState *)calloc(1, sizeof(EngineState));
    assert(s != NULL);
    engine_init_defaults(s);
    snprintf(s->data_dir, sizeof(s->data_dir), "%s", data_dir);

    int mslot = assets_load_pmdl_cached(s, "meshes/characters/courier_vault21.pmdl");
    assert(mslot >= 0);
    assert(s->models[mslot].hw_skin_verts != NULL);
    for (uint32_t vi = 0; vi < s->models[mslot].hdr.vertex_count; vi++) {
        unsigned sum = 0;
        for (int b = 0; b < 8; b++) sum += s->models[mslot].hw_skin_verts[vi].weights[b];
        assert(sum == 128u);
    }

    /* 3. Write Format v3 cell_lights.plgt & lod_index.plod, load via disk loaders */
    {
        char p[256];
        snprintf(p, sizeof(p), "%s/cell_lights.plgt", data_dir);
        FILE *fp = fopen(p, "wb"); assert(fp != NULL);
        FnvPspPlgtHeader gh = { FNVPSP_MAGIC_PLGT, FNVPSP_FMT_VERSION, 1u, 3u,
                                (uint32_t)sizeof(FnvPspPlgtHeader),
                                (uint32_t)(sizeof(FnvPspPlgtHeader) + sizeof(FnvPspLightSpan)) };
        FnvPspLightSpan sp = { 0u, 0x00104C1Cu, 0, 0, 0u, 3u };
        FnvPspPointLight ls[3];
        memset(ls, 0, sizeof(ls));
        /* Near steady lamp (3m away) */
        ls[0].cell_form_id = 0x00104C1Cu; ls[0].pos[0] = 3.0f; ls[0].pos[1] = 2.0f; ls[0].pos[2] = 0.0f;
        ls[0].radius_m = 10.0f; ls[0].color_abgr = 0xFF80C0FFu; ls[0].fade_q8 = 256u;
        /* Near flickering campfire (5m away) */
        ls[1].cell_form_id = 0x00104C1Cu; ls[1].pos[0] = -5.0f; ls[1].pos[1] = 1.0f; ls[1].pos[2] = 0.0f;
        ls[1].radius_m = 12.0f; ls[1].color_abgr = 0xFF40A0FFu; ls[1].flags = FNVPSP_LIGHT_FLICKER | FNVPSP_LIGHT_FIRE; ls[1].fade_q8 = 256u;
        /* Far out-of-range lamp (80m away, radius 6m -> 80 > 6+18) */
        ls[2].cell_form_id = 0x00104C1Cu; ls[2].pos[0] = 80.0f; ls[2].pos[1] = 2.0f; ls[2].pos[2] = 0.0f;
        ls[2].radius_m = 6.0f; ls[2].color_abgr = 0xFFFFFFFFu; ls[2].fade_q8 = 256u;
        fwrite(&gh, 1, sizeof(gh), fp);
        fwrite(&sp, 1, sizeof(sp), fp);
        fwrite(ls, sizeof(FnvPspPointLight), 3, fp);
        fclose(fp);

        int loaded_l = assets_load_cell_lights_disk(s, 0u, 0x00104C1Cu);
        assert(loaded_l == 3 && s->cell_light_count == 3);
    }

    /* 4. gfx_select_active_lights(): Flashlight + Muzzle Flash + Retail LIGH priority & flicker */
    {
        s->player_pos = (Vec3){ 0.0f, 0.0f, 0.0f };
        s->flashlight_on = 1;
        s->muzzle_flash_timer = 0.06f;
        s->blast_flash_timer = 0.0f;
        s->time_sec = 0.0f;

        GfxActiveLight al[3];
        int active_cnt = gfx_select_active_lights(s, al);
        assert(active_cnt == 3);
        assert(al[0].kind == 1u); /* GU_LIGHT1 = Pip-Boy wrist flashlight */
        assert(al[1].kind == 3u); /* GU_LIGHT2 = nearest retail LIGH (ls[0] at x=3) */
        assert(fabsf(al[1].pos.x - 3.0f) < 0.01f);
        assert(al[2].kind == 2u); /* GU_LIGHT3 = gunfire muzzle flash */

        /* Disable flashlight & muzzle flash -> picks ls[0] and ls[1] (skipping far ls[2] at 80m!) */
        s->flashlight_on = 0;
        s->muzzle_flash_timer = 0.0f;
        s->time_sec = 0.1f;
        active_cnt = gfx_select_active_lights(s, al);
        assert(active_cnt == 2);
        assert(al[0].kind == 3u && fabsf(al[0].pos.x - 3.0f) < 0.01f);
        assert(al[1].kind == 3u && fabsf(al[1].pos.x - (-5.0f)) < 0.01f);
        uint32_t col_t1 = al[1].color_abgr;
        s->time_sec = 0.43f;
        assert(gfx_select_active_lights(s, al) == 2);
        /* Flicker modulates color intensity over time */
        assert(al[1].color_abgr != col_t1);
    }

    /* 5. lod_index.plod disk load (72+ char path) & distance band filtering */
    {
        char p[256];
        snprintf(p, sizeof(p), "%s/lod_index.plod", data_dir);
        FILE *fp = fopen(p, "wb"); assert(fp != NULL);
        FnvPspPlodHeader lh = { FNVPSP_MAGIC_PLOD, FNVPSP_FMT_VERSION, 2u, 0u };
        FnvPspLodEntry entries[2];
        memset(entries, 0, sizeof(entries));
        entries[0].world_form_id = 0x000DA726u;
        entries[0].center_x_m = 400.0f; entries[0].center_y_m = 0.0f; entries[0].center_z_m = 0.0f;
        entries[0].radius_m = 180.0f; entries[0].min_dist_m = 160.0f; entries[0].max_dist_m = 3600.0f;
        snprintf(entries[0].model_path, sizeof(entries[0].model_path),
                 "meshes/landscape/lod/wastelandnv/blocks/wastelandnv.level4.x-16.y-16.pmdl");
        entries[1].world_form_id = 0x000DA726u;
        entries[1].center_x_m = 50.0f; entries[1].center_y_m = 0.0f; entries[1].center_z_m = 0.0f;
        entries[1].radius_m = 80.0f; entries[1].min_dist_m = 160.0f; entries[1].max_dist_m = 3600.0f;
        snprintf(entries[1].model_path, sizeof(entries[1].model_path),
                 "meshes/landscape/lod/wastelandnv/blocks/wastelandnv.level4.x0.y0.pmdl");
        fwrite(&lh, 1, sizeof(lh), fp);
        fwrite(entries, sizeof(FnvPspLodEntry), 2, fp);
        fclose(fp);

        int loaded_lod = assets_load_lod_entries_disk(s, 0x000DA726u);
        assert(loaded_lod == 2 && s->lod_chunk_count == 2);
        assert(strlen(s->lod_chunks[0].model_path) > 64u);
        assert(strstr(s->lod_chunks[0].model_path, "wastelandnv.level4.x-16.y-16.pmdl") != NULL);

        s->in_interior = 0;
        s->cam_eye = (Vec3){ 0.0f, 5.0f, 0.0f };
        assert(gfx_should_draw_lod_chunk(s, &s->lod_chunks[0]) == 1); /* 400m inside [160..3600] */
        assert(gfx_should_draw_lod_chunk(s, &s->lod_chunks[1]) == 0); /* 50m < 160m near cutoff */
    }

    /* 6. Safe-bank VFPU math helpers accuracy on host */
    {
        float ss = 0.0f, cc = 0.0f;
        fnv_vfpu_sincosf(0.75f, &ss, &cc);
        assert(fabsf(fnv_vfpu_sinf(0.75f) - sinf(0.75f)) < 1e-4f);
        assert(fabsf(fnv_vfpu_cosf(0.75f) - cosf(0.75f)) < 1e-4f);
        assert(fabsf(ss - sinf(0.75f)) < 1e-4f && fabsf(cc - cosf(0.75f)) < 1e-4f);
        assert(fabsf(fnv_vfpu_sqrtf(17.25f) - sqrtf(17.25f)) < 1e-4f);
        assert(fabsf(fnv_vfpu_rsqrtf(9.0f) - (1.0f / 3.0f)) < 1e-4f);
        float a[3] = { 1.5f, -2.0f, 3.25f };
        float b[3] = { -4.0f, 0.5f, 2.0f };
        assert(fabsf(fnv_vfpu_dot3(a, b) - (-6.0f - 1.0f + 6.5f)) < 1e-4f);
    }

    engine_free_assets(s);
    assert(s->models[mslot].hw_skin_verts == NULL);
    free(s);

    printf("ALL V23 PSP HARDWARE SKINNING, 4-LIGHT, VFPU & LOD TESTS PASSED\n");
    return 0;
}
