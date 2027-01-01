#include "engine_v2.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int g_stage_log[16];
static int g_stage_n = 0;
static void test_boot_hook(int stage_id) {
    if (g_stage_n < 16) g_stage_log[g_stage_n++] = stage_id;
}

static int g_gfx_inited = 0;
static int g_boot_frames_drawn = 0;
void gfx_init(uint32_t edram_bytes) { (void)edram_bytes; g_gfx_inited = 1; test_boot_hook(BOOT_STAGE_GFX_INIT); }
void gfx_shutdown(void) { g_gfx_inited = 0; }
void gfx_draw_boot_console(const EngineV2 *e) {
    (void)e;
    g_boot_frames_drawn++;
    if (g_boot_frames_drawn == 1) test_boot_hook(BOOT_STAGE_FRAME0);
}
int  world_init(EngineV2 *e) { (void)e; test_boot_hook(BOOT_STAGE_WORLD); return 0; }
int  audio_init(EngineV2 *e) { (void)e; test_boot_hook(BOOT_STAGE_AUDIO); return 0; }
void audio_shutdown(void) {}
void gameplay_init(EngineV2 *e) { (void)e; }
const Fnv2ItemRec *gameplay_find_item(const EngineV2 *e, uint32_t fid) {
    if (!e) return NULL;
    for (uint32_t i = 0; i < e->item_count; i++) if (e->items[i].form_id == fid) return &e->items[i];
    return NULL;
}

static void write_single_entry_pack(const char *path, uint32_t kind, uint32_t key, const char *payload) {
    uint32_t plen = (uint32_t)strlen(payload) + 1u;
    uint32_t padded = (plen + 15u) & ~15u;
    uint32_t pay_off = ((uint32_t)sizeof(Fnv2PackHeader) + (uint32_t)sizeof(Fnv2PackEntry) + 15u) & ~15u;
    Fnv2PackHeader h; memset(&h, 0, sizeof(h));
    h.magic = FNV2_MAGIC_PPAK; h.version = FNV2_FORMAT_VERSION; h.entry_count = 1u;
    h.table_offset = (uint32_t)sizeof(Fnv2PackHeader); h.payload_offset = pay_off;
    h.total_bytes = pay_off + padded;
    Fnv2PackEntry ent = { kind, key, pay_off, plen };
    uint8_t *buf = (uint8_t *)calloc(1, h.total_bytes);
    memcpy(buf, &h, sizeof(h));
    memcpy(buf + h.table_offset, &ent, sizeof(ent));
    memcpy(buf + pay_off, payload, plen);
    FILE *fp = fopen(path, "wb"); assert(fp != NULL);
    fwrite(buf, 1, h.total_bytes, fp); fclose(fp); free(buf);
}

int main(void) {
    /* Standalone self-test fixture creation (#19) */
    const char *st_dir = "/tmp/fnv2_core_standalone_st";
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "rm -rf %s && ./pipeline_core/fnv-pipeline --self-test --output %s >/dev/null", st_dir, st_dir);
    assert(system(cmd) == 0);

    /* 1. Review Focus #5: Zero data/ renders Frame 0 & enters MODE_NO_DATA_DIAG */
    const char *empty_dir = "/tmp/fnv2_empty_boot";
    mkdir(empty_dir, 0755);
    char fake_eboot[256];
    snprintf(fake_eboot, sizeof(fake_eboot), "%s/EBOOT.PBP", empty_dir);

    EngineV2 e; memset(&e, 0, sizeof(e));
    g_stage_n = 0; g_gfx_inited = 0; g_boot_frames_drawn = 0;
    engine_set_boot_stage_hook(test_boot_hook);
    engine_boot_sequence(&e, fake_eboot);
    assert(g_gfx_inited == 1 && g_boot_frames_drawn >= 1 && g_stage_n >= 4);
    assert(g_stage_log[0] == BOOT_STAGE_GFX_INIT && g_stage_log[1] == BOOT_STAGE_FRAME0);
    assert(e.mode == MODE_NO_DATA_DIAG && e.boot_log_count >= 2);
    pak_vfs_unmount(&e.vfs);

    /* 2. Review Focus #1 + #12: Corrupt pack AND 32-bit overflow catalog.pitm safely rejected */
    const char *corrupt_dir = "/tmp/fnv2_corrupt_pack";
    snprintf(cmd, sizeof(cmd), "rm -rf %s && mkdir -p %s/data/packs", corrupt_dir, corrupt_dir);
    assert(system(cmd) == 0);
    char cfile[256];
    snprintf(cfile, sizeof(cfile), "%s/data/packs/world_core.ppak", corrupt_dir);
    FILE *cf = fopen(cfile, "wb"); assert(cf != NULL);
    Fnv2PackHeader bad; memset(&bad, 0, sizeof(bad));
    bad.magic = FNV2_MAGIC_PPAK; bad.version = 2; bad.entry_count = 9999; bad.total_bytes = 999999;
    fwrite(&bad, 1, sizeof(bad), cf); fclose(cf);

    PakVfs cvfs; memset(&cvfs, 0, sizeof(cvfs));
    snprintf(fake_eboot, sizeof(fake_eboot), "%s/EBOOT.PBP", corrupt_dir);
    pak_vfs_mount(&cvfs, fake_eboot, NULL);
    assert(cvfs.pack_count == 0u);
    pak_vfs_unmount(&cvfs);

    /* Overflowing catalog.pitm (item_count = 0x40000000 wraps uint32_t multiply!) */
    snprintf(cmd, sizeof(cmd), "rm -rf /tmp/fnv2_ovf_test && cp -r %s /tmp/fnv2_ovf_test", st_dir);
    assert(system(cmd) == 0);
    {
        FILE *pf = fopen("/tmp/fnv2_ovf_test/data/catalog.pitm", "wb"); assert(pf != NULL);
        Fnv2CatalogHeader ch; memset(&ch, 0, sizeof(ch));
        ch.magic = FNV2_MAGIC_PITM; ch.version = FNV2_FORMAT_VERSION;
        ch.item_count = 0x40000000u; /* overflows 32-bit byte size if unchecked! */
        fwrite(&ch, 1, sizeof(ch), pf); fclose(pf);
        EngineV2 ov; memset(&ov, 0, sizeof(ov));
        engine_boot_sequence(&ov, "/tmp/fnv2_ovf_test/EBOOT.PBP");
        assert(ov.item_count == 0u);
        pak_vfs_unmount(&ov.vfs);
    }

    /* 3. Hybrid VFS + persistent FILE* handles + deterministic DLC override priority (#13) */
    const char *umd_sim = "/tmp/fnv2_umd_sim";
    const char *ms_sim  = "/tmp/fnv2_ms_sidecar";
    snprintf(cmd, sizeof(cmd),
             "rm -rf %s %s && mkdir -p %s/data/packs %s/packs && "
             "cp %s/data/world_index.pidx %s/data/ && "
             "cp %s/data/packs/world_core.ppak %s/data/packs/ && "
             "cp %s/data/packs/voices_base.pvpk %s/packs/",
             umd_sim, ms_sim, umd_sim, ms_sim, st_dir, umd_sim, st_dir, umd_sim, st_dir, ms_sim);
    assert(system(cmd) == 0);
    /* Add overlapping key in world_core vs dlc_deadmoney -> dlc MUST win deterministically! */
    write_single_entry_pack("/tmp/fnv2_umd_sim/data/packs/world_core.ppak", FNV2_KIND_CELL, 0x00DEAD01u, "BASE_WORLD");
    write_single_entry_pack("/tmp/fnv2_ms_sidecar/packs/dlc_deadmoney.ppak", FNV2_KIND_CELL, 0x00DEAD01u, "DLC_OVERRIDE");

    PakVfs hvfs; memset(&hvfs, 0, sizeof(hvfs));
    snprintf(fake_eboot, sizeof(fake_eboot), "%s/EBOOT.PBP", umd_sim);
    assert(pak_vfs_mount(&hvfs, fake_eboot, ms_sim) == 0);
    assert(hvfs.pack_count == 3u);
    assert(hvfs.packs[0].fp != NULL); /* Persistent open FILE* handle (#13a)! */
    void *rbuf = NULL; uint32_t rsz = 0;
    assert(pak_vfs_read_record(&hvfs, FNV2_KIND_CELL, 0x00DEAD01u, &rbuf, &rsz) == 0);
    assert(strcmp((const char *)rbuf, "DLC_OVERRIDE") == 0); /* DLC overrides base (#13b)! */
    free(rbuf);
    pak_vfs_unmount(&hvfs);

    /* 4. CFW-safe eDRAM/ME init (#20) */
    EngineCfg cfg; config_defaults(&cfg);
    assert(cfg.edram_4mb_prx == 0u);
    assert(edram_me_init(&cfg) >= 2u * 1024u * 1024u);

    /* 5. Save v2 round-trip + bounds clamping + weapon state restore (#18) + 1-bit CRC32 check */
    memset(&e, 0, sizeof(e));
    snprintf(e.save_dir, sizeof(e.save_dir), "/tmp/fnv2_saves_test");
    mkdir(e.save_dir, 0755);
    e.current_cell_id = FNV2_FORM_CELL_DOC_MITCHELL;
    e.stats.level = 5; e.stats.caps = 777;
    e.stats.equipped_weapon_form_id = FNV2_FORM_9MM_PISTOL;
    e.stats.perk_mask = (1u << FNV2_PERK_JURY_RIGGING);
    e.inv.count = 1u; e.inv.items[0].form_id = FNV2_FORM_9MM_PISTOL; e.inv.items[0].count = 1u;
    assert(save_v2_write(&e, 1) == 0);

    /* Craft a save with valid CRC32 but out-of-range inv.count & world_mem.count -> must clamp! */
    char svpath[300];
    snprintf(svpath, sizeof(svpath), "%s/save_slot_1.sav2", e.save_dir);
    {
        FILE *sf = fopen(svpath, "r+b"); assert(sf != NULL);
        Fnv2SaveFile sv; assert(fread(&sv, 1, sizeof(sv), sf) == sizeof(sv));
        sv.inv.count = 9999u;
        sv.world_mem.count = 9999u;
        sv.crc32 = fnv2_crc32(&sv.version, sizeof(sv) - offsetof(Fnv2SaveFile, version));
        fseek(sf, 0, SEEK_SET); fwrite(&sv, 1, sizeof(sv), sf); fclose(sf);
    }
    EngineV2 loaded; memset(&loaded, 0, sizeof(loaded));
    snprintf(loaded.save_dir, sizeof(loaded.save_dir), "/tmp/fnv2_saves_test");
    assert(save_v2_read(&loaded, 1) == 0);
    assert(loaded.inv.count <= FNV2_MAX_INV_SLOTS);
    assert(loaded.world_mem.count <= FNV2_MAX_WORLD_MEM);
    assert(loaded.weapon.form_id == FNV2_FORM_9MM_PISTOL && loaded.weapon.mag_max > 0u); /* #18 weapon restore! */

    /* Flip 1 bit -> CRC32 must reject */
    {
        FILE *sf = fopen(svpath, "r+b"); assert(sf != NULL);
        fseek(sf, 48, SEEK_SET); int ch = fgetc(sf);
        fseek(sf, 48, SEEK_SET); fputc(ch ^ 0x01, sf); fclose(sf);
        assert(save_v2_read(&loaded, 1) != 0);
    }

    /* 6. Strictly Third-Person Only input invariants */
    for (uint8_t preset = 0; preset < 3u; preset++) {
        e.cfg.control_preset = preset;
        PadSnapshot pad; memset(&pad, 0, sizeof(pad));
        pad.buttons = PAD_BTN_RTRIGGER | PAD_BTN_LTRIGGER;
        input_map_frame(&e, &pad);
        assert(e.actions.fire == 1 && e.actions.vats == 1);
        assert(e.actions.first_person_allowed == 0 && e.actions.ads_allowed == 0);
    }

    printf("ALL ENGINE CORE TESTS PASSED (FRAME-0/PERSISTENT-VFS/DLC-ORDER/OVF-GUARD/SAVE-V2-CLAMP)\n");
    return 0;
}
