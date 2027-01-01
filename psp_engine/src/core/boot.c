#include "engine_v2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef TARGET_PSP
#include <pspkernel.h>
#include <psputility.h>
#include <psputility_avmodules.h>
#endif

static BootStageHook g_boot_hook = NULL;

void engine_set_boot_stage_hook(BootStageHook fn) { g_boot_hook = fn; }
static void notify_stage(int stage_id) { if (g_boot_hook) g_boot_hook(stage_id); }

void engine_boot_log(EngineV2 *e, const char *msg) {
    if (!e || !msg) return;
    if (e->boot_log_count < 12) {
        snprintf(e->boot_log[e->boot_log_count++], 64, "%.63s", msg);
    } else {
        for (int i = 1; i < 12; i++) memcpy(e->boot_log[i - 1], e->boot_log[i], 64);
        snprintf(e->boot_log[11], 64, "%.63s", msg);
    }
}

/* Read ONLY the 408-byte voice_index.pvox header into RAM (never buffer 1+ MB table!) */
static void load_voice_index_header_only(EngineV2 *e) {
    const char *roots[2] = { e->vfs.base_dir, e->vfs.sidecar_dir };
    for (int r = 0; r < 2; r++) {
        if (!roots[r][0]) continue;
        char full[512];
        snprintf(full, sizeof(full), "%.255s/data/voice_index.pvox", roots[r]);
        FILE *fp = fopen(full, "rb");
        if (!fp) continue;
        Fnv2VoiceIndexHeader vh;
        int ok = (fread(&vh, 1, sizeof(vh), fp) == sizeof(vh));
        fclose(fp);
        if (ok && vh.magic == FNV2_MAGIC_PVOX && vh.version == FNV2_FORMAT_VERSION) {
            e->voice_hdr = vh;
            e->voice_index_loaded = 1;
            return;
        }
    }
}

static void load_optional_table_files(EngineV2 *e) {
    void *buf = NULL; uint32_t sz = 0;

    if (pak_vfs_read_file(&e->vfs, "data/world_index.pidx", &buf, &sz) == 0) {
        if (sz >= sizeof(Fnv2WorldIndexHeader)) {
            Fnv2WorldIndexHeader ih; memcpy(&ih, buf, sizeof(ih));
            if (ih.magic == FNV2_MAGIC_PIDX && ih.version == FNV2_FORMAT_VERSION) {
                e->world_idx = ih;
                e->is_self_test_fixture = (ih.flags & 1u) ? 1 : 0;
            }
        }
        free(buf); buf = NULL;
    }
    if (pak_vfs_read_file(&e->vfs, "data/catalog.pitm", &buf, &sz) == 0) {
        if (sz >= sizeof(Fnv2CatalogHeader)) {
            Fnv2CatalogHeader ch; memcpy(&ch, buf, sizeof(ch));
            if (ch.magic == FNV2_MAGIC_PITM && ch.version == FNV2_FORMAT_VERSION &&
                ch.item_count <= 200000u && ch.race_count <= 10000u && ch.npc_count <= 200000u) {
                uint64_t off = (uint64_t)sizeof(ch);
                uint64_t isz = (uint64_t)ch.item_count * (uint64_t)sizeof(Fnv2ItemRec);
                uint64_t rsz = (uint64_t)ch.race_count * (uint64_t)sizeof(Fnv2RaceRec);
                uint64_t nsz = (uint64_t)ch.npc_count  * (uint64_t)sizeof(Fnv2NpcRec);
                if (off + isz + rsz + nsz <= (uint64_t)sz) {
                    if (ch.item_count) { e->items = (Fnv2ItemRec *)malloc((size_t)isz); if (e->items) { memcpy(e->items, (uint8_t *)buf + off, (size_t)isz); e->item_count = ch.item_count; } }
                    off += isz;
                    if (ch.race_count) { e->races = (Fnv2RaceRec *)malloc((size_t)rsz); if (e->races) { memcpy(e->races, (uint8_t *)buf + off, (size_t)rsz); e->race_count = ch.race_count; } }
                    off += rsz;
                    if (ch.npc_count)  { e->npcs  = (Fnv2NpcRec *)malloc((size_t)nsz);  if (e->npcs)  { memcpy(e->npcs,  (uint8_t *)buf + off, (size_t)nsz); e->npc_count = ch.npc_count; } }
                }
            }
        }
        free(buf); buf = NULL;
    }
    if (pak_vfs_read_file(&e->vfs, "data/story.psto", &buf, &sz) == 0) {
        if (sz >= sizeof(Fnv2StoryHeader)) {
            Fnv2StoryHeader sh; memcpy(&sh, buf, sizeof(sh));
            if (sh.magic == FNV2_MAGIC_PSTO && sh.version == FNV2_FORMAT_VERSION &&
                sh.quest_count <= 50000u && sh.dial_count <= 200000u && sh.note_count <= 50000u) {
                uint64_t off = (uint64_t)sizeof(sh);
                uint64_t qsz = (uint64_t)sh.quest_count * (uint64_t)sizeof(Fnv2QuestRec);
                uint64_t dsz = (uint64_t)sh.dial_count  * (uint64_t)sizeof(Fnv2DialRec);
                uint64_t nsz = (uint64_t)sh.note_count  * (uint64_t)sizeof(Fnv2NoteRec);
                if (off + qsz + dsz + nsz <= (uint64_t)sz) {
                    if (sh.quest_count) { e->quests_db = (Fnv2QuestRec *)malloc((size_t)qsz); if (e->quests_db) { memcpy(e->quests_db, (uint8_t *)buf + off, (size_t)qsz); e->quests_db_count = sh.quest_count; } }
                    off += qsz;
                    if (sh.dial_count)  { e->dials_db  = (Fnv2DialRec *)malloc((size_t)dsz);  if (e->dials_db)  { memcpy(e->dials_db,  (uint8_t *)buf + off, (size_t)dsz); e->dials_db_count = sh.dial_count; } }
                    off += dsz;
                    if (sh.note_count)  { e->notes_db  = (Fnv2NoteRec *)malloc((size_t)nsz);  if (e->notes_db)  { memcpy(e->notes_db,  (uint8_t *)buf + off, (size_t)nsz); e->notes_db_count = sh.note_count; } }
                }
            }
        }
        free(buf); buf = NULL;
    }
    if (pak_vfs_read_file(&e->vfs, "data/world_markers.pmrk", &buf, &sz) == 0) {
        if (sz >= sizeof(Fnv2MarkerFileHeader)) {
            Fnv2MarkerFileHeader mh; memcpy(&mh, buf, sizeof(mh));
            uint32_t cnt = mh.count < FNV2_MAX_MARKERS ? mh.count : FNV2_MAX_MARKERS;
            uint64_t need = (uint64_t)sizeof(mh) + (uint64_t)cnt * (uint64_t)sizeof(Fnv2MarkerRec);
            if (mh.magic == FNV2_MAGIC_PMRK && need <= (uint64_t)sz) {
                memcpy(e->markers, (uint8_t *)buf + sizeof(mh), cnt * sizeof(Fnv2MarkerRec));
                e->marker_count = cnt;
            }
        }
        free(buf); buf = NULL;
    }
    load_voice_index_header_only(e);
}

int engine_boot_sequence(EngineV2 *e, const char *argv0) {
    if (!e) return -1;
    e->mode = MODE_BOOT;
    e->edram_bytes = 2u * 1024u * 1024u;
    e->active_hum_comp = 0xFFu;
    e->active_non_comp = 0xFFu;
    e->time_of_day = 9.0f;
    e->player_o2 = 100.0f;
    e->cam_dist = 3.2f;
    e->rng_state = 0x20771023u;
    config_defaults(&e->cfg);

    /* [1/6] Display init FIRST + immediate Frame 0 render */
    gfx_init(e->edram_bytes);
    engine_boot_log(e, "[1/6] DISPLAY GU_DIRECT 480x272 READY");
    gfx_draw_boot_console(e);

    /* [2/6] Storage & Config */
    notify_stage(BOOT_STAGE_CONFIG);
    pak_vfs_mount(&e->vfs, argv0, NULL);
    {
        char cfg_path[300];
        snprintf(cfg_path, sizeof(cfg_path), "%s/fnv_psp.cfg",
                 e->vfs.base_dir[0] ? e->vfs.base_dir : ".");
        config_load(&e->cfg, cfg_path);
    }
    e->edram_prx_requested = e->cfg.edram_4mb_prx ? 1 : 0;
    if (!e->save_dir[0]) {
#ifdef TARGET_PSP
        snprintf(e->save_dir, sizeof(e->save_dir), "ms0:/PSP/SAVEDATA/FNVPSP2");
#else
        snprintf(e->save_dir, sizeof(e->save_dir), "%s/saves",
                 e->vfs.base_dir[0] ? e->vfs.base_dir : "/tmp");
#endif
    }
    notify_stage(BOOT_STAGE_VFS);
    {
        char ln[64];
        snprintf(ln, sizeof(ln), "[2/6] VFS PACKS MOUNTED: %u", (unsigned)e->vfs.pack_count);
        engine_boot_log(e, ln);
    }
    gfx_draw_boot_console(e);

    /* [3/6] CFW-safe eDRAM / ME probe (ZERO user-mode kernel PRX load!) */
    notify_stage(BOOT_STAGE_EDRAM_ME);
    e->edram_bytes = edram_me_init(&e->cfg);
    edram_me_apply_clock(e->cfg.cpu_222);
    {
        char ln[64];
        snprintf(ln, sizeof(ln), "[3/6] EDRAM: %u KB  %s",
                 (unsigned)(e->edram_bytes / 1024u), edram_me_label());
        engine_boot_log(e, ln);
    }
    gfx_draw_boot_console(e);

    /* [4/6] Sony Media Engine AV modules (loaded AFTER display is live!) */
    notify_stage(BOOT_STAGE_AV);
#ifdef TARGET_PSP
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0)  sceUtilityLoadAvModule(PSP_AV_MODULE_AVCODEC);
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0)      sceUtilityLoadAvModule(PSP_AV_MODULE_MP3);
    if (sceUtilityLoadModule(PSP_MODULE_AV_MPEGBASE) < 0) sceUtilityLoadAvModule(PSP_AV_MODULE_MPEGBASE);
#endif
    engine_boot_log(e, "[4/6] MEDIA ENGINE AV MODULES READY");
    gfx_draw_boot_console(e);

    /* Review Focus #5: Zero packs present -> live diagnostic screen instead of black screen! */
    if (e->vfs.pack_count == 0u) {
        engine_boot_log(e, "[!] NO DATA PACKS FOUND (RUN FNV PSP BUILDER)");
        engine_boot_log(e, "[!] COPY data/packs/*.ppak NEXT TO EBOOT.PBP");
        engine_boot_log(e, "[!] PRESS [START] FOR DIAGNOSTIC ROOM OR [HOME] EXIT");
        e->mode = MODE_NO_DATA_DIAG;
        gfx_draw_boot_console(e);
        notify_stage(BOOT_STAGE_DONE);
        return 0;
    }

    /* [5/6] Load retail index, catalog, story, markers, voice index & Audio */
    load_optional_table_files(e);
    audio_init(e);
    engine_boot_log(e, e->is_self_test_fixture
                    ? "[5/6] SELF-TEST FIXTURE & AUDIO READY"
                    : "[5/6] RETAIL ESM INDEX & AUDIO READY");
    gfx_draw_boot_console(e);

    /* [6/6] World & Gameplay Init -> Title Screen */
    world_init(e);
    gameplay_init(e);
    engine_boot_log(e, "[6/6] MOJAVE ENGINE ONLINE - LAUNCHING TITLE");
    gfx_draw_boot_console(e);

    e->mode = MODE_TITLE;
    notify_stage(BOOT_STAGE_DONE);
    return 0;
}
