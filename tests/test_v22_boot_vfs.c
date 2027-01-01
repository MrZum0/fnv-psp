#include "engine_types.h"
#include "engine_me.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int g_stages[16];
static int g_stage_cnt = 0;

static void boot_hook_cb(int stage) {
    if (g_stage_cnt < 16) g_stages[g_stage_cnt++] = stage;
}

static int file_contains(const char *path, const char *needle) {
    FILE *fp = fopen(path, "rb");
    assert(fp != NULL);
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *buf = (char *)calloc((size_t)sz + 1u, 1);
    assert(buf != NULL);
    size_t n = fread(buf, 1, (size_t)sz, fp);
    buf[n] = '\0';
    fclose(fp);
    int hit = (strstr(buf, needle) != NULL);
    free(buf);
    return hit;
}

int main(void) {
    /* 1. Static safety checks: ZERO user-mode kernel PRX loads & ZERO VFPU bank 0-3 clobbers! */
    assert(!file_contains("psp_engine/src/engine_me.c", "pspSdkLoadStartModule"));
    assert(!file_contains("psp_engine/src/psp_vfpu_math.h", "C000"));
    assert(!file_contains("psp_engine/src/psp_vfpu_math.h", "S000"));
    assert(!file_contains("psp_engine/src/engine_anim.c", "C000"));
    assert(!file_contains("psp_engine/src/engine_anim.c", "C100"));
    assert(!file_contains("psp_engine/src/engine_anim.c", "C200"));

    assert(me_unlock_4mb_edram(NULL) >= 2u * 1024u * 1024u);

    /* 2. Review Focus #1: Frame 0 renders BEFORE asset load, and stale v1 / corrupt data is cleanly rejected! */
    const char *stale_dir = "/tmp/fnv22_stale_v1_data";
    assert(system("rm -rf /tmp/fnv22_stale_v1_data && mkdir -p /tmp/fnv22_stale_v1_data") == 0);
    {
        FILE *fp = fopen("/tmp/fnv22_stale_v1_data/world_index.pidx", "wb");
        assert(fp != NULL);
        FnvPspPidxHeader h;
        memset(&h, 0, sizeof(h));
        h.magic = FNVPSP_MAGIC_PIDX;
        h.version = 1u; /* Stale v0.21 format! */
        h.cell_count = 500u;
        assert(fwrite(&h, 1, sizeof(h), fp) == sizeof(h));
        fclose(fp);
    }

    EngineState s;
    engine_init_defaults(&s);
    g_stage_cnt = 0;
    engine_set_boot_hook(boot_hook_cb);
    engine_boot_sequence(&s, stale_dir);
    assert(g_stage_cnt >= 3);
    assert(g_stages[0] == BOOT_STAGE_GFX_INIT);
    assert(g_stages[1] == BOOT_STAGE_FRAME0);
    assert(g_stages[2] == BOOT_STAGE_ASSETS);
    /* Stale v1 data must be rejected cleanly (0 cells loaded, banner explains rebuild needed) */
    assert(s.manifest.cell_count == 0u);
    assert(s.stale_v1_detected == 1);

    /* 3. Dual-root VFS (disc0:/ primary + ms0:/ sidecar fallback) */
    assert(system("rm -rf /tmp/fnv22_vfs_pri /tmp/fnv22_vfs_sid && "
                  "mkdir -p /tmp/fnv22_vfs_pri/meshes /tmp/fnv22_vfs_sid/voices /tmp/fnv22_vfs_sid/meshes") == 0);
    {
        FILE *f1 = fopen("/tmp/fnv22_vfs_pri/meshes/core.pmdl", "wb"); assert(f1 != NULL); fputs("PRI", f1); fclose(f1);
        FILE *f2 = fopen("/tmp/fnv22_vfs_sid/meshes/core.pmdl", "wb"); assert(f2 != NULL); fputs("SID", f2); fclose(f2);
        FILE *f3 = fopen("/tmp/fnv22_vfs_sid/voices/line1.mp3", "wb"); assert(f3 != NULL); fputs("MP3", f3); fclose(f3);
    }

    snprintf(s.data_dir, sizeof(s.data_dir), "/tmp/fnv22_vfs_pri");
    snprintf(s.sidecar_dir, sizeof(s.sidecar_dir), "/tmp/fnv22_vfs_sid");

    char resolved[512];
    assert(assets_resolve_file_path(&s, "meshes/core.pmdl", resolved, sizeof(resolved)) == 0);
    assert(strstr(resolved, "/tmp/fnv22_vfs_pri/meshes/core.pmdl") != NULL);

    assert(assets_resolve_file_path(&s, "voices/line1.mp3", resolved, sizeof(resolved)) == 0);
    assert(strstr(resolved, "/tmp/fnv22_vfs_sid/voices/line1.mp3") != NULL);

    assert(assets_resolve_file_path(&s, "voices/missing.mp3", resolved, sizeof(resolved)) != 0);

    engine_free_assets(&s);
    printf("ALL V22 BOOT & DUAL-ROOT VFS TESTS PASSED\n");
    return 0;
}
