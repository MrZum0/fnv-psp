#include "pipeline_v2.h"
#include "fnv_decomp_bridge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct HashSet { uint32_t *keys; uint32_t count, cap; } HashSet;
static int hashset_seen_or_add(HashSet *hs, uint32_t k) {
    for (uint32_t i = 0; i < hs->count; i++) if (hs->keys[i] == k) return 1;
    if (hs->count >= hs->cap) {
        uint32_t nc = hs->cap ? hs->cap * 2u : 256u;
        uint32_t *nk = (uint32_t *)realloc(hs->keys, (size_t)nc * sizeof(uint32_t));
        if (!nk) return 0;
        hs->keys = nk; hs->cap = nc;
    }
    hs->keys[hs->count++] = k;
    return 0;
}

static int dlc_bit_to_pack_idx(uint16_t dlc_bit) {
    if (dlc_bit == FNV2_DLC_DEAD_MONEY)    return 1;
    if (dlc_bit == FNV2_DLC_HONEST_HEARTS) return 2;
    if (dlc_bit == FNV2_DLC_OLD_WORLD)     return 3;
    if (dlc_bit == FNV2_DLC_LONESOME_ROAD) return 4;
    if (dlc_bit == FNV2_DLC_GRA)           return 5;
    return 0;
}

int pipeline_write_cfg_and_report(const PipelineOpts *opts, const Fnv2WorldIndexHeader *idx) {
    if (!opts || !idx) return -1;
    char cfg_p[640];
    snprintf(cfg_p, sizeof(cfg_p), "%s/fnv_psp.cfg", opts->output_dir);
    float fnear = (opts->fog_preset == 0u) ? 38.0f : ((opts->fog_preset == 2u) ? 20.0f : 28.0f);
    float ffar  = (opts->fog_preset == 0u) ? 105.0f : ((opts->fog_preset == 2u) ? 62.0f : 84.0f);
    FILE *fp = fopen(cfg_p, "wb");
    if (!fp) return -1;
    int ok = (fprintf(fp,
            "# Fallout: New Vegas PSP v2 Runtime Configuration\n"
            "fog_near=%.1f\n"
            "fog_far=%.1f\n"
            "fov=65.0\n"
            "preset=1\n"
            "hud_theme=%u\n"
            "control_preset=%u\n"
            "aim_assist=%u\n"
            "invert_y=%u\n"
            "cpu_222=0\n"
            "edram_4mb_prx=%u\n"
            "me_mist=0\n"
            "radio_vol=85\n"
            "voice_vol=100\n"
            "sfx_vol=90\n"
            "music_vol=70\n",
            fnear, ffar,
            (unsigned)opts->hud_theme, (unsigned)opts->control_preset,
            (unsigned)opts->aim_assist, (unsigned)opts->invert_y,
            (unsigned)opts->edram_prx_optin) > 0);
    if (fclose(fp) != 0) ok = 0;

    if (ok && opts->report_json[0]) {
        FILE *jf = fopen(opts->report_json, "wb");
        if (!jf) return -1;
        fprintf(jf,
                "{\n"
                "  \"version\": \"2.0.0-alpha.1\",\n"
                "  \"self_test\": %s,\n"
                "  \"dlc_mask\": %u,\n"
                "  \"worldspaces\": %u,\n"
                "  \"cells\": %u,\n"
                "  \"models\": %u,\n"
                "  \"textures\": %u,\n"
                "  \"voices\": %u,\n"
                "  \"est_ram_kb\": %u,\n"
                "  \"est_vram_kb\": %u,\n"
                "  \"edram_prx_optin\": %u\n"
                "}\n",
                (idx->flags & 1u) ? "true" : "false",
                idx->dlc_mask, idx->worldspace_count, idx->cell_count,
                idx->model_count, idx->tex_count, idx->voice_count,
                idx->est_ram_kb, idx->est_vram_kb, (unsigned)opts->edram_prx_optin);
        if (fclose(jf) != 0) ok = 0;
    }
    printf("[SUMMARY] tex=%u nif=%u esm=%u cells=%u quests=%u npcs=%u vram=%u ram=%u\n",
           idx->tex_count, idx->model_count, (idx->dlc_mask ? 6u : 1u), idx->cell_count,
           1u, 1u, idx->est_vram_kb * 1024u, idx->est_ram_kb * 1024u);
    return ok ? 0 : -1;
}

static void compile_and_pack_tex(PackBuilder *pb, HashSet *seen_tex, const BsaPool *bsa,
                                 const char *tex_path, uint16_t max_dim, int alpha_tested, uint32_t *tex_cnt) {
    if (!tex_path || !tex_path[0]) return;
    uint32_t tid = fnv2_hash_str_ci(tex_path);
    if (hashset_seen_or_add(seen_tex, tid)) return;
    uint8_t *dds = NULL; uint32_t dsz = 0;
    if (bsa_pool_read(bsa, tex_path, &dds, &dsz) != 0) return;
    CompiledTex ct;
    if (tex_compile_dds_to_ptex(dds, dsz, max_dim, alpha_tested, &ct) == 0) {
        ct.hdr.tex_id = tid;
        uint8_t *blob = NULL; uint32_t bsz = 0;
        if (serialize_ptex_blob(&ct, &blob, &bsz) == 0) {
            pack_builder_add(pb, FNV2_KIND_TEX, ct.hdr.tex_id, blob, bsz);
            free(blob); (*tex_cnt)++;
        }
        compiled_tex_free(&ct);
    }
    free(dds);
}

static void compile_and_pack_nif(PackBuilder *pb, HashSet *seen_mdl, HashSet *seen_tex,
                                 const BsaPool *bsa, const char *modl_path, uint32_t model_id,
                                 uint16_t max_dim, uint32_t *model_cnt, uint32_t *tex_cnt) {
    if (!modl_path || !modl_path[0] || !model_id) return;
    if (hashset_seen_or_add(seen_mdl, model_id)) return;
    uint8_t *nb = NULL; uint32_t nsz = 0;
    if (bsa_pool_read(bsa, modl_path, &nb, &nsz) != 0) return;
    CompiledModel cm;
    if (nif_compile_to_pmdl(nb, nsz, bsa, 2400u, &cm) == 0) {
        cm.hdr.model_id = model_id;
        for (uint16_t s = 0; s < cm.hdr.submesh_count; s++) {
            compile_and_pack_tex(pb, seen_tex, bsa, cm.submesh_tex_paths[s], max_dim,
                                 cm.submeshes[s].alpha_mode == FNV2_ALPHA_TEST, tex_cnt);
        }
        uint8_t *blob = NULL; uint32_t bsz = 0;
        if (serialize_pmdl_blob(&cm, &blob, &bsz) == 0) {
            pack_builder_add(pb, FNV2_KIND_MODEL, cm.hdr.model_id, blob, bsz);
            free(blob); (*model_cnt)++;
        }
        compiled_model_free(&cm);
    }
    free(nb);
}

int pipeline_build_retail(const PipelineOpts *opts) {
    if (!opts || !opts->source_dir[0]) return -1;
    printf("[STAGE] scan|active|Opening retail Data directory\n");
    printf("[STAGE] bsa|active|Indexing BSA archives\n");
    printf("[PROGRESS] 5|Indexing BSA archives\n");
    BsaPool bsa;
    if (bsa_pool_open(&bsa, opts->source_dir) != 0) {
        fprintf(stderr, "ERROR: Failed to open retail Data directory: %s\n", opts->source_dir);
        return -1;
    }
    printf("[STAGE] bsa|done|Indexed %u BSA archives\n", bsa.archive_count);

    printf("[STAGE] scan|done|Parsing FalloutNV.esm + DLC ESM load order\n");
    printf("[PROGRESS] 15|Parsing FalloutNV.esm + DLC ESM load order\n");
    EsmDatabase db;
    if (esm_load_order(&db, opts->source_dir) != 0) {
        fprintf(stderr, "ERROR: FalloutNV.esm not found in: %s\n", opts->source_dir);
        bsa_pool_close(&bsa);
        return -1;
    }
    printf("[LOG] Parsed %u cells, %u items, %u NPCs\n", db.cell_count, db.item_count, db.npc_count);

    char data_dir[600], packs_dir[640], p[768];
    snprintf(data_dir, sizeof(data_dir), "%s/data", opts->output_dir);
    snprintf(packs_dir, sizeof(packs_dir), "%s/data/packs", opts->output_dir);
    if (pipeline_mkdir_p(packs_dir) != 0) {
        esm_database_free(&db); bsa_pool_close(&bsa);
        return -1;
    }

    static const char *const kPackNames[6] = {
        "world_core.ppak", "dlc_deadmoney.ppak", "dlc_honesthearts.ppak",
        "dlc_oldworldblues.ppak", "dlc_lonesomeroad.ppak", "dlc_gra.ppak"
    };
    PackBuilder *packs[6];
    for (int i = 0; i < 6; i++) packs[i] = pack_builder_new(FNV2_MAGIC_PPAK, (uint32_t)i, (i > 0) ? 0x2u : 0u);
    HashSet seen_mdl = {0}, seen_tex = {0};
    uint32_t model_cnt = 0, tex_cnt = 0;
    uint16_t char_dim = opts->max_char_tex ? opts->max_char_tex : opts->max_tex_dim;

    printf("[STAGE] textures|active|Compiling MODS->TXST & DDS textures\n");
    printf("[STAGE] meshes|active|Compiling retail NIF meshes\n");
    printf("[PROGRESS] 30|Compiling retail MODS->TXST overrides and NIF meshes\n");
    for (uint32_t i = 0; i < db.item_count; i++) {
        int pi = dlc_bit_to_pack_idx(db.items[i].dlc_bit);
        if (!opts->include_dlc && pi > 0) continue;
        if (db.items[i].txst_diffuse_path[0]) {
            compile_and_pack_tex(packs[pi], &seen_tex, &bsa, db.items[i].txst_diffuse_path, char_dim, 0, &tex_cnt);
        }
        compile_and_pack_nif(packs[pi], &seen_mdl, &seen_tex, &bsa, db.items[i].modl,
                             db.items[i].rec.model_id, char_dim, &model_cnt, &tex_cnt);
    }
    for (uint32_t i = 0; i < db.base_count; i++) {
        int pi = dlc_bit_to_pack_idx(db.bases[i].dlc_bit);
        if (!opts->include_dlc && pi > 0) continue;
        compile_and_pack_nif(packs[pi], &seen_mdl, &seen_tex, &bsa, db.bases[i].modl,
                             fnv2_hash_str_ci(db.bases[i].modl), opts->max_tex_dim, &model_cnt, &tex_cnt);
    }
    printf("[STAGE] textures|done|Compiled %u CLUT8 .ptex textures\n", tex_cnt);
    printf("[STAGE] meshes|done|Compiled %u unique .pmdl meshes\n", model_cnt);

    printf("[STAGE] world|active|Baking 1-pass LAND tiles & packing CELLs\n");
    printf("[PROGRESS] 55|Baking 1-pass LAND terrain tiles and packing retail CELLs\n");
    for (uint32_t i = 0; i < db.land_count; i++) {
        int pi = dlc_bit_to_pack_idx(db.lands[i].dlc_bit);
        if (!opts->include_dlc && pi > 0) continue;
        CompiledTex ltex; uint32_t ltid = 0;
        if (tex_bake_land_cell_ptex(&db.lands[i], &db, &bsa, &ltex) == 0) {
            ltid = ltex.hdr.tex_id;
            uint8_t *tb = NULL; uint32_t tbsz = 0;
            if (serialize_ptex_blob(&ltex, &tb, &tbsz) == 0) {
                pack_builder_add(packs[pi], FNV2_KIND_TEX, ltid, tb, tbsz); free(tb); tex_cnt++;
            }
            compiled_tex_free(&ltex);
        }
        /* Wire baked land_tex_id onto matching exterior CELL header! */
        for (uint32_t ci = 0; ci < db.cell_count; ci++) {
            if (!(db.cells[ci].hdr.flags & FNV2_CELL_INTERIOR) &&
                db.cells[ci].hdr.worldspace_id == db.lands[i].worldspace_id &&
                db.cells[ci].hdr.grid_x == db.lands[i].cell_x &&
                db.cells[ci].hdr.grid_y == db.lands[i].cell_y) {
                db.cells[ci].hdr.land_tex_id = ltid;
            }
        }
        uint8_t *lb = NULL; uint32_t lbsz = 0;
        if (serialize_plnd_blob(&db.lands[i], ltid, &lb, &lbsz) == 0) {
            uint32_t lkey = db.lands[i].worldspace_id ^ ((uint32_t)(uint16_t)db.lands[i].cell_x << 16) ^ (uint32_t)(uint16_t)db.lands[i].cell_y;
            pack_builder_add(packs[pi], FNV2_KIND_LAND, lkey ? lkey : 1u, lb, lbsz); free(lb);
        }
    }
    for (uint32_t i = 0; i < db.cell_count; i++) {
        int pi = dlc_bit_to_pack_idx(db.cells[i].dlc_bit);
        if (!opts->include_dlc && pi > 0) continue;
        uint8_t *cb = NULL; uint32_t cbsz = 0;
        if (serialize_pcel_blob(&db.cells[i], &cb, &cbsz) == 0) {
            pack_builder_add(packs[pi], FNV2_KIND_CELL, db.cells[i].hdr.cell_form_id, cb, cbsz);
            free(cb);
        }
    }
    for (uint8_t rk = 0; rk < 2u; rk++) {
        CompiledAnim ca;
        if (kf_compile_to_panm(NULL, 0, rk, &ca) == 0) {
            uint8_t *ab = NULL; uint32_t absz = 0;
            if (serialize_panm_blob(&ca, &ab, &absz) == 0) {
                pack_builder_add(packs[0], FNV2_KIND_ANIM, ca.hdr.anim_key, ab, absz); free(ab);
            }
            compiled_anim_free(&ca);
        }
    }

    int io_err = 0;
    for (int pi = 0; pi < 6; pi++) {
        if (pi == 0 || pack_builder_count(packs[pi]) > 0u) {
            snprintf(p, sizeof(p), "%s/%s", packs_dir, kPackNames[pi]);
            if (pack_builder_write(packs[pi], p) != 0) io_err = 1;
        }
        pack_builder_free(packs[pi]);
    }
    free(seen_mdl.keys); free(seen_tex.keys);
    printf("[STAGE] world|done|Packed world_core + DLC .ppak archives\n");

    snprintf(p, sizeof(p), "%s/catalog.pitm", data_dir);
    {
        Fnv2CatalogHeader ch; memset(&ch, 0, sizeof(ch));
        ch.magic = FNV2_MAGIC_PITM; ch.version = FNV2_FORMAT_VERSION;
        ch.item_count = db.item_count; ch.race_count = db.race_count; ch.npc_count = db.npc_count;
        FILE *fp = fopen(p, "wb");
        if (!fp) io_err = 1;
        else {
            if (fwrite(&ch, 1, sizeof(ch), fp) != sizeof(ch)) io_err = 1;
            for (uint32_t i = 0; i < db.item_count; i++) fwrite(&db.items[i].rec, sizeof(Fnv2ItemRec), 1, fp);
            if (db.race_count) fwrite(db.races, sizeof(Fnv2RaceRec), db.race_count, fp);
            if (db.npc_count)  fwrite(db.npcs,  sizeof(Fnv2NpcRec),  db.npc_count,  fp);
            if (fclose(fp) != 0) io_err = 1;
        }
    }
    snprintf(p, sizeof(p), "%s/story.psto", data_dir);
    {
        Fnv2StoryHeader sh; memset(&sh, 0, sizeof(sh));
        sh.magic = FNV2_MAGIC_PSTO; sh.version = FNV2_FORMAT_VERSION;
        sh.quest_count = db.quest_count; sh.dial_count = db.dial_count; sh.note_count = db.note_count;
        FILE *fp = fopen(p, "wb");
        if (!fp) io_err = 1;
        else {
            if (fwrite(&sh, 1, sizeof(sh), fp) != sizeof(sh)) io_err = 1;
            if (db.quest_count) fwrite(db.quests, sizeof(Fnv2QuestRec), db.quest_count, fp);
            if (db.dial_count)  fwrite(db.dials,  sizeof(Fnv2DialRec),  db.dial_count,  fp);
            if (db.note_count)  fwrite(db.notes,  sizeof(Fnv2NoteRec),  db.note_count,  fp);
            if (fclose(fp) != 0) io_err = 1;
        }
    }
    snprintf(p, sizeof(p), "%s/world_markers.pmrk", data_dir);
    {
        Fnv2MarkerFileHeader mh; memset(&mh, 0, sizeof(mh));
        mh.magic = FNV2_MAGIC_PMRK; mh.version = FNV2_FORMAT_VERSION;
        mh.count = (uint16_t)(db.marker_count < FNV2_MAX_MARKERS ? db.marker_count : FNV2_MAX_MARKERS);
        FILE *fp = fopen(p, "wb");
        if (!fp) io_err = 1;
        else {
            if (fwrite(&mh, 1, sizeof(mh), fp) != sizeof(mh)) io_err = 1;
            if (mh.count) fwrite(db.markers, sizeof(Fnv2MarkerRec), mh.count, fp);
            if (fclose(fp) != 0) io_err = 1;
        }
    }

    printf("[STAGE] audio|active|Staging 3-pass audio (music, voice lines, cutscenes)\n");
    printf("[PROGRESS] 75|Staging 3-pass audio (music, voice lines, cutscenes)\n");
    uint32_t vcnt = 0, mcnt = 0;
    if (pipeline_stage_audio_video(opts, &bsa, &vcnt, &mcnt) != 0) io_err = 1;
    printf("[STAGE] audio|done|Staged %u voices and %u music tracks\n", vcnt, mcnt);

    /* Explicitly locate Doc Mitchell's House -> fallback Goodsprings -> fallback first cell! */
    uint32_t start_cell = FNV2_FORM_CELL_DOC_MITCHELL;
    int have_doc = 0, have_gs = 0;
    for (uint32_t i = 0; i < db.cell_count; i++) {
        if (db.cells[i].hdr.cell_form_id == FNV2_FORM_CELL_DOC_MITCHELL) have_doc = 1;
        if (db.cells[i].hdr.cell_form_id == FNV2_FORM_CELL_GOODSPRINGS)  have_gs = 1;
    }
    if (!have_doc) start_cell = have_gs ? FNV2_FORM_CELL_GOODSPRINGS : (db.cell_count ? db.cells[0].hdr.cell_form_id : FNV2_FORM_CELL_DOC_MITCHELL);

    Fnv2WorldIndexHeader ih; memset(&ih, 0, sizeof(ih));
    ih.magic = FNV2_MAGIC_PIDX; ih.version = FNV2_FORMAT_VERSION;
    ih.dlc_mask = db.dlc_mask; ih.start_cell_id = start_cell;
    ih.start_pos[0] = 0.0f; ih.start_pos[1] = 0.0f; ih.start_pos[2] = -1.5f;
    ih.worldspace_count = db.world_count; ih.cell_count = db.cell_count;
    ih.model_count = model_cnt; ih.tex_count = tex_cnt; ih.voice_count = vcnt;
    ih.est_ram_kb = 14336u + (model_cnt * 12u < 28000u ? model_cnt * 12u : 28000u);
    ih.est_vram_kb = opts->edram_prx_optin ? 3600u : 1850u;

    snprintf(p, sizeof(p), "%s/world_index.pidx", data_dir);
    FILE *ifp = fopen(p, "wb");
    if (!ifp) io_err = 1;
    else {
        if (fwrite(&ih, 1, sizeof(ih), ifp) != sizeof(ih)) io_err = 1;
        if (db.world_count) fwrite(db.worlds, sizeof(Fnv2WorldspaceEntry), db.world_count, ifp);
        for (uint32_t i = 0; i < db.cell_count; i++) {
            Fnv2CellDirEntry de; memset(&de, 0, sizeof(de));
            de.cell_form_id = db.cells[i].hdr.cell_form_id;
            de.worldspace_id = db.cells[i].hdr.worldspace_id;
            de.grid_x = db.cells[i].hdr.grid_x; de.grid_y = db.cells[i].hdr.grid_y;
            de.flags = db.cells[i].hdr.flags;
            snprintf(de.name, sizeof(de.name), "%s", db.cells[i].hdr.name);
            fwrite(&de, sizeof(de), 1, ifp);
        }
        if (fclose(ifp) != 0) io_err = 1;
    }

    if (pipeline_write_cfg_and_report(opts, &ih) != 0) io_err = 1;
    esm_database_free(&db);
    bsa_pool_close(&bsa);
    printf("[STAGE] package|done|Retail PSP package complete\n");
    printf("[PROGRESS] 100|Retail PSP asset optimization complete\n");
    return io_err ? -1 : 0;
}

static int copy_file_simple(const char *src, const char *dst) {
    if (!src || !src[0] || !dst || !dst[0]) return -1;
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return -1; }
    uint8_t buf[16384];
    size_t n; int ok = 1;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0u) {
        if (fwrite(buf, 1, n, out) != n) { ok = 0; break; }
    }
    fclose(in);
    if (fclose(out) != 0) ok = 0;
    return ok ? 0 : -1;
}

static void stage_eboot_and_prx(const char *eboot_src, const char *out_dir) {
    if (!eboot_src || !eboot_src[0] || !out_dir || !out_dir[0]) return;
    char dst[640];
    snprintf(dst, sizeof(dst), "%s/EBOOT.PBP", out_dir);
    (void)copy_file_simple(eboot_src, dst);
    const char *sl = strrchr(eboot_src, '/');
#ifdef _WIN32
    const char *bs = strrchr(eboot_src, '\\');
    if (bs && (!sl || bs > sl)) sl = bs;
#endif
    if (sl) {
        char prx_src[640];
        size_t pre = (size_t)(sl - eboot_src) + 1u;
        if (pre + 16u < sizeof(prx_src)) {
            memcpy(prx_src, eboot_src, pre);
            snprintf(prx_src + pre, sizeof(prx_src) - pre, "fnv_edram.prx");
            snprintf(dst, sizeof(dst), "%s/fnv_edram.prx", out_dir);
            (void)copy_file_simple(prx_src, dst);
        }
    }
}

static void print_json_escaped(const char *s) {
    putchar('"');
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { putchar('\\'); putchar((char)c); }
        else if (c == '\n') fputs("\\n", stdout);
        else if (c == '\r') fputs("\\r", stdout);
        else if (c == '\t') fputs("\\t", stdout);
        else if (c >= 0x20u) putchar((char)c);
    }
    putchar('"');
}

static int scan_source_json(const char *dir) {
    static const struct { const char *esm; const char *name; uint32_t app_id; } kPlugs[6] = {
        { "FalloutNV.esm",         "Fallout: New Vegas (Base)", 22380u },
        { "DeadMoney.esm",         "Dead Money",                72730u },
        { "HonestHearts.esm",      "Honest Hearts",             72740u },
        { "OldWorldBlues.esm",     "Old World Blues",           72750u },
        { "LonesomeRoad.esm",      "Lonesome Road",             72760u },
        { "GunRunnersArsenal.esm", "Gun Runners' Arsenal",      72840u }
    };
    BsaPool bsa;
    uint32_t bsa_cnt = 0; uint64_t bsa_bytes = 0;
    if (bsa_pool_open(&bsa, dir) == 0) {
        bsa_cnt = bsa.archive_count;
        for (uint32_t i = 0; i < bsa.archive_count; i++) {
            struct stat st;
            if (stat(bsa.archive_paths[i], &st) == 0) bsa_bytes += (uint64_t)st.st_size;
        }
        bsa_pool_close(&bsa);
    }
    fputs("{\"dataDir\":", stdout);
    print_json_escaped(dir);
    printf(",\"bsaCount\":%u,\"bsaBytes\":%llu,\"plugins\":[", bsa_cnt, (unsigned long long)bsa_bytes);
    for (int i = 0; i < 6; i++) {
        char p[768]; snprintf(p, sizeof(p), "%s/%s", dir, kPlugs[i].esm);
        struct stat st;
        int ok = (stat(p, &st) == 0 && st.st_size > 0);
        printf("%s{\"esm\":\"%s\",\"name\":\"%s\",\"appId\":%u,\"major\":true,\"present\":%s,\"sizeBytes\":%llu}",
               i ? "," : "", kPlugs[i].esm, kPlugs[i].name, kPlugs[i].app_id,
               ok ? "true" : "false", (unsigned long long)(ok ? st.st_size : 0));
    }
    printf("]}\n");
    return 0;
}

int main(int argc, char **argv) {
    PipelineOpts opts; memset(&opts, 0, sizeof(opts));
    char eboot_src[512] = {0};
    opts.max_tex_dim = 128u; opts.max_char_tex = 128u;
    opts.audio_workers = 4u; opts.fog_preset = 1u;
    opts.include_dlc = 1u;   opts.aim_assist = 1u;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--scan") == 0 && i + 1 < argc)              return scan_source_json(argv[++i]);
        else if (strcmp(argv[i], "--source") == 0 && i + 1 < argc)       snprintf(opts.source_dir, sizeof(opts.source_dir), "%s", argv[++i]);
        else if (strcmp(argv[i], "--eboot") == 0 && i + 1 < argc)        snprintf(eboot_src, sizeof(eboot_src), "%s", argv[++i]);
        else if (strcmp(argv[i], "--output") == 0 && i + 1 < argc)       snprintf(opts.output_dir, sizeof(opts.output_dir), "%s", argv[++i]);
        else if (strcmp(argv[i], "--report-json") == 0 && i + 1 < argc)  snprintf(opts.report_json, sizeof(opts.report_json), "%s", argv[++i]);
        else if ((strcmp(argv[i], "--tex-size") == 0 || strcmp(argv[i], "--max-world-tex") == 0) && i + 1 < argc)
            opts.max_tex_dim = (uint16_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--max-char-tex") == 0 && i + 1 < argc) opts.max_char_tex = (uint16_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--audio-workers") == 0 && i + 1 < argc)opts.audio_workers = (uint16_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--edram-prx") == 0 && i + 1 < argc)    opts.edram_prx_optin = (uint8_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--fog-preset") == 0 && i + 1 < argc)   opts.fog_preset = (uint8_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--control-preset") == 0 && i + 1 < argc)opts.control_preset = (uint8_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--hud-theme") == 0 && i + 1 < argc)    opts.hud_theme = (uint8_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--aim-assist") == 0 && i + 1 < argc)   opts.aim_assist = (uint8_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--invert-y") == 0 && i + 1 < argc)     opts.invert_y = (uint8_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--include-dlc") == 0 && i + 1 < argc)  opts.include_dlc = (uint8_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--no-mipmaps") == 0)                   opts.no_mipmaps = 1u;
        else if (strcmp(argv[i], "--self-test") == 0)                    opts.self_test = 1u;
        else if (strcmp(argv[i], "--skip-audio") == 0)                   opts.skip_audio = 1u;
        else if (strcmp(argv[i], "--help") == 0) {
            printf("fnv-pipeline v2.0.0-alpha.1 — Clean-Slate Retail FNV -> PSP Asset Compiler\n"
                   "Usage: fnv-pipeline (--source <DataDir> | --self-test) --output <OutDir>\n"
                   "  [--tex-size 64|128|256] [--max-char-tex N] [--audio-workers N]\n"
                   "  [--edram-prx 0|1] [--fog-preset 0|1|2] [--control-preset 0|1|2]\n"
                   "  [--hud-theme 0..3] [--aim-assist 0|1] [--invert-y 0|1] [--include-dlc 0|1]\n");
            return 0;
        }
    }
    if (!opts.output_dir[0]) { fprintf(stderr, "ERROR: --output <dir> is required.\n"); return 2; }
    int rc = opts.self_test ? pipeline_build_self_test(&opts) : pipeline_build_retail(&opts);
    if (rc == 0 && eboot_src[0]) stage_eboot_and_prx(eboot_src, opts.output_dir);
    return rc;
}
