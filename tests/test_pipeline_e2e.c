#include "fnvpsp_v2.h"
#include "fnv_decomp_bridge.h"

#include <assert.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int file_exists(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && st.st_size > 0;
}

static void check_pack_sorted_and_aligned(const char *path, uint32_t expected_magic) {
    FILE *fp = fopen(path, "rb");
    assert(fp != NULL);
    Fnv2PackHeader hdr;
    assert(fread(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
    assert(hdr.magic == expected_magic);
    assert(hdr.version == FNV2_FORMAT_VERSION);
    assert(hdr.entry_count > 0u);
    assert((hdr.payload_offset % 16u) == 0u);
    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    assert((uint32_t)fsz == hdr.total_bytes);

    fseek(fp, (long)hdr.table_offset, SEEK_SET);
    Fnv2PackEntry prev = {0, 0, 0, 0};
    for (uint32_t i = 0; i < hdr.entry_count; i++) {
        Fnv2PackEntry e;
        assert(fread(&e, 1, sizeof(e), fp) == sizeof(e));
        assert((e.offset % 16u) == 0u);
        assert(e.offset + e.size <= hdr.total_bytes);
        if (i > 0u) {
            assert(e.kind > prev.kind || (e.kind == prev.kind && e.key >= prev.key));
        }
        prev = e;
    }
    fclose(fp);
}

int main(void) {
    const char *out_dir = "/tmp/fnv2_selftest_nested/sub/out";
    char cmd[768];
    snprintf(cmd, sizeof(cmd),
             "rm -rf /tmp/fnv2_selftest_nested && ./pipeline_core/fnv-pipeline --self-test --output %s --report-json %s/budget.json > /tmp/fnv2_cli_stdout.txt",
             out_dir, out_dir);
    assert(system(cmd) == 0);

    /* Verify [STAGE] and [SUMMARY] markers emitted for GUI parsers (Critical #9) */
    {
        FILE *sf = fopen("/tmp/fnv2_cli_stdout.txt", "rb");
        assert(sf != NULL);
        char sbuf[4096];
        size_t sn = fread(sbuf, 1, sizeof(sbuf) - 1, sf);
        sbuf[sn] = '\0';
        fclose(sf);
        assert(strstr(sbuf, "[STAGE]") != NULL);
        assert(strstr(sbuf, "[SUMMARY]") != NULL);
    }

    char p[512];
    snprintf(p, sizeof(p), "%s/data/world_index.pidx", out_dir);        assert(file_exists(p));
    snprintf(p, sizeof(p), "%s/data/packs/world_core.ppak", out_dir);  assert(file_exists(p));
    check_pack_sorted_and_aligned(p, FNV2_MAGIC_PPAK);

    snprintf(p, sizeof(p), "%s/data/packs/voices_base.pvpk", out_dir); assert(file_exists(p));
    check_pack_sorted_and_aligned(p, FNV2_MAGIC_PVPK);

    /* Critical #4: Verify voice_index.pvox TRUE offsets point to valid MPEG sync bytes inside voices_base.pvpk AND spans[vt] are contiguous! */
    snprintf(p, sizeof(p), "%s/data/voice_index.pvox", out_dir);
    FILE *vfp = fopen(p, "rb");
    assert(vfp != NULL);
    Fnv2VoiceIndexHeader vh;
    assert(fread(&vh, 1, sizeof(vh), vfp) == sizeof(vh));
    assert(vh.magic == FNV2_MAGIC_PVOX && vh.total_entries > 0u);
    Fnv2VoiceEntry *ventries = (Fnv2VoiceEntry *)calloc(vh.total_entries, sizeof(Fnv2VoiceEntry));
    fseek(vfp, (long)vh.table_offset, SEEK_SET);
    assert(fread(ventries, sizeof(Fnv2VoiceEntry), vh.total_entries, vfp) == vh.total_entries);
    fclose(vfp);

    snprintf(p, sizeof(p), "%s/data/packs/voices_base.pvpk", out_dir);
    FILE *pvpk = fopen(p, "rb");
    assert(pvpk != NULL);
    for (uint32_t i = 0; i < vh.total_entries; i++) {
        assert(ventries[i].offset >= sizeof(Fnv2PackHeader));
        assert(ventries[i].size >= 4u);
        uint8_t hdr4[4] = {0};
        assert(fseek(pvpk, (long)ventries[i].offset, SEEK_SET) == 0);
        assert(fread(hdr4, 1, 4, pvpk) == 4);
        int is_mp3 = ((hdr4[0] == 0xFFu && (hdr4[1] & 0xE0u) == 0xE0u) || memcmp(hdr4, "ID3", 3) == 0);
        assert(is_mp3);
    }
    fclose(pvpk);

    /* Verify every span[vt] is 100% contiguous and matches voice_type_id == vt! */
    for (uint32_t vt = 0; vt < FNV2_VOICE_TYPE_COUNT; vt++) {
        uint32_t s0 = vh.spans[vt].first_idx, cnt = vh.spans[vt].count;
        for (uint32_t k = 0; k < cnt; k++) {
            assert(s0 + k < vh.total_entries);
            assert(ventries[s0 + k].voice_type_id == vt);
        }
    }
    free(ventries);

    /* Verify ZERO loose .pcel/.pmdl/.ptex files directly under data/ */
    snprintf(p, sizeof(p), "%s/data", out_dir);
    DIR *d = opendir(p);
    assert(d != NULL);
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        assert(strstr(ent->d_name, ".pcel") == NULL);
        assert(strstr(ent->d_name, ".pmdl") == NULL);
        assert(strstr(ent->d_name, ".ptex") == NULL);
    }
    closedir(d);

    /* Verify --scan properly escapes backslashes for Windows paths (Important #16) */
    assert(system("./pipeline_core/fnv-pipeline --scan 'C:\\Games\\FNV\\Data' > /tmp/fnv2_scan.json") == 0);
    {
        FILE *jf = fopen("/tmp/fnv2_scan.json", "rb");
        assert(jf != NULL);
        char jbuf[2048]; size_t jn = fread(jbuf, 1, sizeof(jbuf) - 1, jf); jbuf[jn] = '\0'; fclose(jf);
        assert(strstr(jbuf, "C:\\\\Games\\\\FNV\\\\Data") != NULL);
    }

    /* Verify unwritable output exits non-zero (Critical #6) */
    assert(system("./pipeline_core/fnv-pipeline --self-test --output /dev/null/impossible >/dev/null 2>&1") != 0);

    /* Verify retail build sets start_cell_id == Doc Mitchell (not cells[0] TestQAEmptyCell!) */
    struct stat st;
    if (stat("/tmp/fnv2_comp_test/FalloutNV.esm", &st) == 0) {
        const char *ret_out = "/tmp/fnv2_retail_e2e";
        snprintf(cmd, sizeof(cmd),
                 "rm -rf %s && ./pipeline_core/fnv-pipeline --source /tmp/fnv2_comp_test --output %s --skip-audio",
                 ret_out, ret_out);
        assert(system(cmd) == 0);
        snprintf(p, sizeof(p), "%s/data/world_index.pidx", ret_out);
        FILE *ifp = fopen(p, "rb");
        assert(ifp != NULL);
        Fnv2WorldIndexHeader ih;
        assert(fread(&ih, 1, sizeof(ih), ifp) == sizeof(ih));
        fclose(ifp);
        assert(ih.start_cell_id == FNV2_FORM_CELL_DOC_MITCHELL);
    }

    printf("ALL PIPELINE E2E TESTS PASSED (PPAK/PVPK-OFFSETS/SPANS/STAGE/ESCAPE/START-CELL)\n");
    return 0;
}
