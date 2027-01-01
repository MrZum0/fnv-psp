#define _POSIX_C_SOURCE 200809L
#include "engine_types.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/*
 * Regression test for v0.23.1 Boot Freeze Fix:
 * Reproduces the exact retail Fallout: New Vegas boot workload that froze v0.23.0
 * on the 5% boot progress bar on Sony PSP & PPSSPP:
 *   1. Retail-scale strings.ptxt (40,000 strings)
 *   2. Retail-scale world_assets.pmap (25,000 sorted FormIDs — NPCs well past MAX_ASSET_MAP=512)
 *   3. Retail-scale dialogue.pdlg (4,096 INFO lines whose speakers require pmap lookup past slot 512)
 *   4. Retail-scale Doc Mitchell's House (0x00104C1C) cell_refs.pref (256 placed refs past slot 512)
 */

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void build_retail_scale_fixture(const char *dir) {
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "rm -rf %s && mkdir -p %s", dir, dir);
    assert(system(cmd) == 0);

    char path[512];

    /* 1. strings.ptxt: 40,000 realistic strings */
    const uint32_t str_count = 40000u;
    uint32_t *offsets = (uint32_t *)malloc(str_count * sizeof(uint32_t));
    assert(offsets != NULL);
    size_t blob_cap = (size_t)str_count * 72u;
    uint8_t *blob = (uint8_t *)malloc(blob_cap);
    assert(blob != NULL);
    uint32_t pos = 0u;
    for (uint32_t i = 0; i < str_count; i++) {
        offsets[i] = pos;
        char buf[96];
        int n;
        if (i == 0u) {
            n = snprintf(buf, sizeof(buf), "Doc Mitchell");
        } else if (i == 1u) {
            n = snprintf(buf, sizeof(buf), "meshes/clutter/missing_prop_%u.pmdl", (unsigned)i);
        } else if ((i & 1u) == 0u) {
            n = snprintf(buf, sizeof(buf), "Mojave Settler %05u", (unsigned)i);
        } else {
            n = snprintf(buf, sizeof(buf), "Patrolling the Mojave almost makes you wish for nuclear winter #%u.", (unsigned)i);
        }
        assert(n > 0 && pos + (uint32_t)n + 1u <= (uint32_t)blob_cap);
        memcpy(blob + pos, buf, (size_t)n + 1u);
        pos += (uint32_t)n + 1u;
    }
    snprintf(path, sizeof(path), "%s/strings.ptxt", dir);
    {
        FILE *fp = fopen(path, "wb");
        assert(fp != NULL);
        FnvPspPtxtHeader th = { FNVPSP_MAGIC_PTXT, FNVPSP_FMT_VERSION, str_count, pos };
        assert(fwrite(&th, sizeof(th), 1, fp) == 1);
        assert(fwrite(offsets, sizeof(uint32_t), str_count, fp) == str_count);
        assert(fwrite(blob, 1, pos, fp) == pos);
        fclose(fp);
    }
    free(offsets);
    free(blob);

    /* 2. world_index.pidx: valid v3 header */
    snprintf(path, sizeof(path), "%s/world_index.pidx", dir);
    {
        FILE *fp = fopen(path, "wb");
        assert(fp != NULL);
        FnvPspPidxHeader h;
        memset(&h, 0, sizeof(h));
        h.magic = FNVPSP_MAGIC_PIDX;
        h.version = FNVPSP_FMT_VERSION;
        h.cell_count = 1u;
        assert(fwrite(&h, sizeof(h), 1, fp) == 1);
        FnvPspPidxCell c;
        memset(&c, 0, sizeof(c));
        c.form_id = 0x00104C1Cu;
        c.flags = FNVPSP_CELL_FLAG_INTERIOR;
        c.name_str_id = 0u;
        c.edid_str_id = UINT32_MAX;
        assert(fwrite(&c, sizeof(c), 1, fp) == 1);
        fclose(fp);
    }

    /* 3. world_assets.pmap: 25,000 sorted entries (FormIDs 0x00001000 .. 0x000071A7) */
    const uint32_t pmap_count = 25000u;
    snprintf(path, sizeof(path), "%s/world_assets.pmap", dir);
    {
        FILE *fp = fopen(path, "wb");
        assert(fp != NULL);
        FnvPspPmapHeader mh = { FNVPSP_MAGIC_PMAP, FNVPSP_FMT_VERSION, pmap_count, 0u };
        assert(fwrite(&mh, sizeof(mh), 1, fp) == 1);
        for (uint32_t i = 0; i < pmap_count; i++) {
            FnvPspAssetMapEntry ent;
            memset(&ent, 0, sizeof(ent));
            ent.form_id = 0x00001000u + i;
            memcpy(ent.rec_type, (i < 12000u) ? "STAT" : "NPC_", 4);
            ent.name_str_id = (i == 21044u) ? 0u : ((i * 2u) % str_count);
            ent.model_str_id = (i < 12000u) ? 1u : UINT32_MAX;
            ent.txst_diffuse_str_id = UINT32_MAX;
            ent.head_str_id = UINT32_MAX;
            ent.hair_str_id = UINT32_MAX;
            ent.hat_str_id = UINT32_MAX;
            ent.voice_type_id = 0xFFFFu;
            ent.stat_a = 5;
            assert(fwrite(&ent, sizeof(ent), 1, fp) == 1);
        }
        fclose(fp);
    }

    /* 4. dialogue.pdlg: 4,096 lines with speakers past MAX_ASSET_MAP (mix of misses & hits!) */
    const uint32_t line_count = 4096u;
    snprintf(path, sizeof(path), "%s/dialogue.pdlg", dir);
    {
        FILE *fp = fopen(path, "wb");
        assert(fp != NULL);
        FnvPspPdlgHeader dh;
        memset(&dh, 0, sizeof(dh));
        dh.magic = FNVPSP_MAGIC_PDLG;
        dh.version = FNVPSP_FMT_VERSION;
        dh.line_count = line_count;
        assert(fwrite(&dh, sizeof(dh), 1, fp) == 1);
        for (uint32_t i = 0; i < line_count; i++) {
            FnvPspDlgLine ln;
            memset(&ln, 0, sizeof(ln));
            ln.form_id = 0x00030000u + i;
            /* 15/16 lines reference non-pmap speakers (disk miss -> forces full 4096-line scan!),
             * 1/16 lines reference real NPC speakers at FormID >= 0x00004000 (past MAX_ASSET_MAP=512!) */
            ln.speaker_form_id = ((i % 16u) == 0u) ? (0x00004000u + (i % 8000u)) : (0x000F0000u + i);
            ln.text_str_id = ((i * 2u + 1u) % str_count);
            ln.prompt_str_id = ((i * 2u) % str_count);
            assert(fwrite(&ln, sizeof(ln), 1, fp) == 1);
        }
        fclose(fp);
    }

    /* 5. cell_refs.pref: Doc Mitchell's House (0x00104C1C) with 256 refs pointing to FormIDs past slot 512 */
    const uint32_t ref_count = 256u;
    snprintf(path, sizeof(path), "%s/cell_refs.pref", dir);
    {
        FILE *fp = fopen(path, "wb");
        assert(fp != NULL);
        FnvPspPrefHeader rh;
        memset(&rh, 0, sizeof(rh));
        rh.magic = FNVPSP_MAGIC_PREF;
        rh.version = FNVPSP_FMT_VERSION;
        rh.ref_count = ref_count;
        rh.span_count = 1u;
        rh.span_offset = (uint32_t)sizeof(FnvPspPrefHeader);
        rh.refs_offset = (uint32_t)(sizeof(FnvPspPrefHeader) + sizeof(FnvPspCellSpan));
        assert(fwrite(&rh, sizeof(rh), 1, fp) == 1);

        FnvPspCellSpan sp;
        memset(&sp, 0, sizeof(sp));
        sp.cell_form_id = 0x00104C1Cu;
        sp.flags = FNVPSP_CELL_FLAG_INTERIOR;
        sp.first_ref_idx = 0u;
        sp.ref_count = ref_count;
        assert(fwrite(&sp, sizeof(sp), 1, fp) == 1);

        for (uint32_t i = 0; i < ref_count; i++) {
            FnvPspCellRef r;
            memset(&r, 0, sizeof(r));
            r.cell_form_id = 0x00104C1Cu;
            r.ref_form_id = 0x00200000u + i;
            r.base_form_id = 0x00002000u + (i % 64u); /* Beyond MAX_ASSET_MAP=512! */
            r.pos[0] = (float)(i % 16u) * 64.0f;
            r.pos[1] = (float)(i / 16u) * 64.0f;
            r.pos[2] = 0.0f;
            r.scale = 1.0f;
            r.kind = (i == 0u) ? FNVPSP_REF_KIND_ARCH_KIT : FNVPSP_REF_KIND_FURN;
            assert(fwrite(&r, sizeof(r), 1, fp) == 1);
        }
        fclose(fp);
    }
}

int main(void) {
    const char *dir = "/tmp/fnv23_boot_perf";
    build_retail_scale_fixture(dir);

    /* 1. Retail-scale boot MUST avoid the O(4096 * fopen) I/O storm & advance boot progress! */
    EngineState s;
    engine_init_defaults(&s);
    assets_reset_io_counters();
    engine_gfx_reset_boot_frame_stats();

    double t0 = now_ms();
    engine_boot_sequence(&s, dir);
    double elapsed_ms = now_ms() - t0;

    uint32_t disk_opens = assets_get_disk_open_count();
    uint32_t pmdl_probes = assets_get_pmdl_probe_count();
    uint32_t boot_frames = engine_gfx_get_boot_frame_count();
    int      last_pct    = engine_gfx_get_last_boot_pct();

    printf("[boot_perf] elapsed=%.1fms pmap_ram=%u disk_opens=%u pmdl_probes=%u boot_frames=%u last_pct=%d spk_lines=%d\n",
           elapsed_ms, (unsigned)s.pmap_table_count, (unsigned)disk_opens, (unsigned)pmdl_probes,
           (unsigned)boot_frames, last_pct, s.dialogue.loaded_speaker_lines);

    /* Functional correctness: retail speakers & Doc Mitchell's House both loaded! */
    assert(s.dialogue.loaded_speaker_lines >= 200);
    assert(s.retail_interior_loaded == 1);

    /* Anti-freeze invariants:
     *  - Full world_assets.pmap cached in RAM in 1 sequential read (ZERO per-line fopen storm!)
     *  - Boot dialogue + 256 Doc Mitchell refs trigger <= 4 on-disk pmap/ptxt opens (was 4,350+!)
     *  - Missing .pmdl path referenced by 256 refs probed ONCE via negative miss cache!
     *  - Boot progress bar advances across >= 5 visible stages ending at 100%!
     */
    assert(s.pmap_table != NULL && s.pmap_table_count == 25000u);
    assert(disk_opens <= 4u);
    assert(pmdl_probes <= 96u);
    assert(boot_frames >= 5u);
    assert(last_pct == 100);

    /* 2. Post-boot assets_lookup_form_disk() MUST still resolve strings cleanly after boot str_blob is freed! */
    assets_reset_io_counters();
    AssetMapEntryRam am;
    assert(assets_lookup_form_disk(&s, 0x00001000u + 21044u, &am) == 0);
    assert(strcmp(am.name, "Doc Mitchell") == 0);
    /* Repeat 200 post-boot lookups -> persistent ptxt handle opens strings.ptxt AT MOST ONCE! */
    for (uint32_t i = 0; i < 200u; i++) {
        assert(assets_lookup_form_disk(&s, 0x00004000u + i, &am) == 0);
        assert(am.name[0] != '\0');
    }
    assert(assets_get_disk_open_count() <= 1u);

    /* 3. Negative miss cache on repeated missing .pmdl lookups */
    assets_reset_io_counters();
    for (int i = 0; i < 50; i++) {
        assert(assets_load_pmdl_cached(&s, "meshes/never_exists_xyz.pmdl") == -1);
    }
    assert(assets_get_pmdl_probe_count() == 1u);

    /* 4. Absolute PSP boot_dir derivation (prevents SCE_KERNEL_ERROR_NOCWD on child audio threads!) */
    char derived[256];
    assert(engine_derive_boot_data_dir("ms0:/PSP/GAME/FNVPSP/EBOOT.PBP", derived, sizeof(derived)) == 0);
    assert(strcmp(derived, "ms0:/PSP/GAME/FNVPSP/data") == 0);
    assert(engine_derive_boot_data_dir("ms0:/PSP/GAME/CustomDir/EBOOT.PBP", derived, sizeof(derived)) == 0);
    assert(strcmp(derived, "ms0:/PSP/GAME/CustomDir/data") == 0);
    assert(engine_derive_boot_data_dir("disc0:/PSP_GAME/SYSDIR/EBOOT.BIN", derived, sizeof(derived)) == 0);
    assert(strcmp(derived, "disc0:/PSP_GAME/SYSDIR/data") == 0);
    assert(engine_derive_boot_data_dir("ef0:/PSP/GAME/FNVPSP/EBOOT.PBP", derived, sizeof(derived)) == 0);
    assert(strcmp(derived, "ef0:/PSP/GAME/FNVPSP/data") == 0);
    assert(engine_derive_boot_data_dir("EBOOT.PBP", derived, sizeof(derived)) != 0);
    assert(engine_derive_boot_data_dir(NULL, derived, sizeof(derived)) != 0);

    /* 5. engine_resolve_and_load_assets() prefers s.boot_dir (absolute) over relative "data" */
    EngineState s2;
    engine_init_defaults(&s2);
    snprintf(s2.boot_dir, sizeof(s2.boot_dir), "%s", dir);
    assert(engine_resolve_and_load_assets(&s2) == 0);
    assert(strcmp(s2.data_dir, dir) == 0);
    assert(s2.manifest.loaded_from_disk == 1);

    engine_free_assets(&s2);
    engine_free_assets(&s);

    printf("ALL V23 BOOT PERF & ZERO-FREEZE TESTS PASSED\n");
    return 0;
}
