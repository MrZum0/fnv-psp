#define _POSIX_C_SOURCE 200809L
#include "pipeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <sys/stat.h>
#include <zlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <process.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

static volatile sig_atomic_t g_cancel_requested = 0;

static void handle_cancel_signal(int sig) {
    (void)sig;
    g_cancel_requested = 1;
}

int fnv_is_cancelled(void) {
    return g_cancel_requested ? 1 : 0;
}

static const DlcDescriptor kDlcTable[] = {
    { "FalloutNV.esm",         "Fallout: New Vegas (Base)", 22380, FNVPSP_DLC_BASE,         1 },
    { "DeadMoney.esm",         "Dead Money",                72730, FNVPSP_DLC_DEADMONEY,    1 },
    { "HonestHearts.esm",      "Honest Hearts",             72740, FNVPSP_DLC_HONESTHEARTS, 1 },
    { "OldWorldBlues.esm",     "Old World Blues",           72750, FNVPSP_DLC_OWB,          1 },
    { "LonesomeRoad.esm",      "Lonesome Road",             72760, FNVPSP_DLC_LONESOMEROAD, 1 },
    { "GunRunnersArsenal.esm", "Gun Runners' Arsenal",      72840, FNVPSP_DLC_GRA,          1 },
    { "CaravanPack.esm",       "Caravan Pack",              72780, FNVPSP_DLC_PREORDER,     0 },
    { "ClassicPack.esm",       "Classic Pack",              72770, FNVPSP_DLC_PREORDER,     0 },
    { "MercenaryPack.esm",     "Mercenary Pack",            72790, FNVPSP_DLC_PREORDER,     0 },
    { "TribalPack.esm",        "Tribal Pack",               72800, FNVPSP_DLC_PREORDER,     0 },
};

const DlcDescriptor *fnv_get_dlc_table(size_t *out_count) {
    if (out_count) *out_count = sizeof(kDlcTable) / sizeof(kDlcTable[0]);
    return kDlcTable;
}

void fnv_default_options(PipelineOptions *opts) {
    memset(opts, 0, sizeof(*opts));
    opts->psp_model = 3000;
    opts->target_fps = 30;
    opts->max_world_tex = 256;
    opts->max_char_tex = 256;
    opts->max_ui_tex = 256;
    opts->tex_format = FNVPSP_PSM_T8; /* CLUT8: 32-bit palette quality at HALF the VRAM of 16-bit! */
    opts->swizzle_textures = 1;
    opts->enable_mipmaps = 1;
    opts->enable_sharpen = 1;
    opts->skip_non_diffuse = 1;
    opts->decimation_pct = 85; /* High-detail retail fidelity; <=3,800-tri meshes stay 100% lossless! */
    opts->audio_sample_rate = 44100; /* MPEG-1 Layer III required by PSP 333 MHz Media Engine (sceMp3) */
    opts->audio_bitrate_kbps = 96;
    opts->audio_limit = 0;
    opts->extract_bsa_limit = 0;
    opts->include_dlc = 1;
    opts->control_preset = FNVPSP_CTRL_PEACE_WALKER;
    opts->hud_theme = FNVPSP_THEME_AMBER;
    opts->aim_assist = 65;
    opts->camera_sens = 1.0f;
    opts->invert_y = 0;
    opts->enable_audio_transcode = 1;
}

void fnv_emit_stage(const char *stage_id, const char *status, const char *detail) {
    printf("[STAGE] %s|%s|%s\n", stage_id, status, detail ? detail : "");
    fflush(stdout);
}

void fnv_emit_progress(int pct, const char *msg) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    printf("[PROGRESS] %d|%s\n", pct, msg ? msg : "");
    fflush(stdout);
}

void fnv_emit_log(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    printf("[LOG] %s\n", buf);
    fflush(stdout);
}

int fs_mkdir_p(const char *path) {
    if (!path || !*path) return -1;
    char tmp[2048];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *q = tmp; *q; q++) if (*q == '\\') *q = '/';
    size_t len = strlen(tmp);
    if (len > 1 && tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            if (p == tmp + 2 && tmp[1] == ':') continue; /* Windows drive C:/ */
            *p = '\0';
#ifdef _WIN32
            if (_mkdir(tmp) != 0 && errno != EEXIST) return -1;
#else
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
#endif
            *p = '/';
        }
    }
#ifdef _WIN32
    if (_mkdir(tmp) != 0 && errno != EEXIST) return -1;
#else
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
#endif
    return 0;
}

int fs_file_exists(const char *path) {
    if (!path || !*path) return 0;
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
#else
    struct stat st;
    return (stat(path, &st) == 0 && S_ISREG(st.st_mode));
#endif
}

int fs_dir_exists(const char *path) {
    if (!path || !*path) return 0;
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));
#else
    struct stat st;
    return (stat(path, &st) == 0 && S_ISDIR(st.st_mode));
#endif
}

uint64_t fs_file_size(const char *path) {
    if (!path || !*path) return 0;
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) return 0;
    return ((uint64_t)fad.nFileSizeHigh << 32) | (uint64_t)fad.nFileSizeLow;
#else
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return (uint64_t)st.st_size;
#endif
}

uint64_t fs_file_mtime(const char *path) {
    if (!path || !*path) return 0;
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) return 0;
    uint64_t ft = ((uint64_t)fad.ftLastWriteTime.dwHighDateTime << 32) | fad.ftLastWriteTime.dwLowDateTime;
    return (ft > 116444736000000000ULL) ? ((ft - 116444736000000000ULL) / 10000000ULL) : 0;
#else
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return (uint64_t)st.st_mtime;
#endif
}

int fs_list_dir(const char *dir_path, FsDirEntryCb cb, void *ctx) {
    if (!dir_path || !cb) return -1;
#ifdef _WIN32
    char pattern[2048];
    snprintf(pattern, sizeof(pattern), "%s\\*", dir_path);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    do {
        if (fd.cFileName[0] == '.') continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        int is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
        uint64_t sz = ((uint64_t)fd.nFileSizeHigh << 32) | (uint64_t)fd.nFileSizeLow;
        uint64_t ft = ((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        uint64_t mt = (ft > 116444736000000000ULL) ? ((ft - 116444736000000000ULL) / 10000000ULL) : 0;
        cb(fd.cFileName, is_dir, sz, mt, ctx);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return 0;
#else
    DIR *d = opendir(dir_path);
    if (!d) return -1;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char full[2048];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        struct stat st;
        if (lstat(full, &st) != 0 || S_ISLNK(st.st_mode)) continue;
        if (S_ISDIR(st.st_mode)) cb(ent->d_name, 1, 0, (uint64_t)st.st_mtime, ctx);
        else if (S_ISREG(st.st_mode)) cb(ent->d_name, 0, (uint64_t)st.st_size, (uint64_t)st.st_mtime, ctx);
    }
    closedir(d);
    return 0;
#endif
}

static void str_lower_copy(const char *src, char *dst, size_t cap) {
    size_t i = 0;
    while (src[i] && i + 1 < cap) {
        char c = src[i];
        if (c == '\\') c = '/';
        dst[i] = (char)tolower((unsigned char)c);
        i++;
    }
    dst[i] = '\0';
}

int fs_str_ends_with_ci(const char *s, const char *suffix) {
    if (!s || !suffix) return 0;
    size_t sl = strlen(s), xl = strlen(suffix);
    if (xl > sl) return 0;
    const char *p = s + (sl - xl);
    for (size_t i = 0; i < xl; i++) {
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)suffix[i])) return 0;
    }
    return 1;
}

int fs_copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    char parent[2048];
    snprintf(parent, sizeof(parent), "%s", dst);
    char *slash = strrchr(parent, '/');
    if (slash) { *slash = '\0'; fs_mkdir_p(parent); }
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return -1; }
    uint8_t buf[65536];
    size_t n;
    int rc = 0;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { rc = -1; break; }
    }
    fclose(in);
    fclose(out);
    return rc;
}

typedef struct FindCiCtx {
    const char *dir;
    const char *target;
    char       *out_path;
    size_t      cap;
    int         found;
} FindCiCtx;

static void find_ci_cb(const char *name, int is_dir, uint64_t sz, uint64_t mt, void *vctx) {
    (void)is_dir; (void)sz; (void)mt;
    FindCiCtx *c = (FindCiCtx *)vctx;
    if (c->found) return;
    if (strcasecmp(name, c->target) == 0) {
        snprintf(c->out_path, c->cap, "%s/%s", c->dir, name);
        c->found = 1;
    }
}

static int find_file_ci(const char *dir, const char *target, char *out_path, size_t cap) {
    FindCiCtx ctx = { dir, target, out_path, cap, 0 };
    fs_list_dir(dir, find_ci_cb, &ctx);
    return ctx.found;
}

typedef struct BsaScanCtx {
    const char *dir;
    int         count;
    uint64_t    bytes;
} BsaScanCtx;

static void bsa_scan_cb(const char *name, int is_dir, uint64_t sz, uint64_t mt, void *vctx) {
    (void)mt;
    if (is_dir) return;
    BsaScanCtx *c = (BsaScanCtx *)vctx;
    if (fs_str_ends_with_ci(name, ".bsa")) {
        c->count++;
        c->bytes += sz;
    }
}

int pipeline_scan_data_dir(const char *data_dir, int print_json) {
    char effective[1280];
    snprintf(effective, sizeof(effective), "%s", data_dir);
    char sub[1280];
    snprintf(sub, sizeof(sub), "%s/Data", data_dir);
    if (fs_dir_exists(sub)) {
        snprintf(effective, sizeof(effective), "%s", sub);
    }

    size_t dlc_count = 0;
    const DlcDescriptor *tbl = fnv_get_dlc_table(&dlc_count);

    BsaScanCtx bctx = { effective, 0, 0 };
    fs_list_dir(effective, bsa_scan_cb, &bctx);
    int bsa_count = bctx.count;
    uint64_t bsa_bytes = bctx.bytes;

    if (print_json) {
        printf("{\n  \"dataDir\": \"%s\",\n  \"bsaCount\": %d,\n  \"bsaBytes\": %llu,\n  \"plugins\": [\n",
               effective, bsa_count, (unsigned long long)bsa_bytes);
        for (size_t i = 0; i < dlc_count; i++) {
            char p[2048];
            int ok = find_file_ci(effective, tbl[i].esm_name, p, sizeof(p));
            uint64_t sz = ok ? fs_file_size(p) : 0;
            printf("    { \"esm\": \"%s\", \"name\": \"%s\", \"appId\": %u, \"major\": %s, \"present\": %s, \"sizeBytes\": %llu }%s\n",
                   tbl[i].esm_name, tbl[i].display_name, tbl[i].steam_app_id,
                   tbl[i].is_major ? "true" : "false", ok ? "true" : "false",
                   (unsigned long long)sz, (i + 1 < dlc_count) ? "," : "");
        }
        printf("  ]\n}\n");
    }
    return 0;
}

typedef struct TexTreeCtx {
    const char            *src_dir;
    const char            *dst_dir;
    const char            *rel_prefix;
    const PipelineOptions *opts;
    PipelineStats         *stats;
    FILE                  *tex_cat;
    uint32_t              *cat_written;
} TexTreeCtx;

static void convert_tex_tree(const char *src_dir, const char *dst_dir, const char *rel_prefix,
                             const PipelineOptions *opts, PipelineStats *stats,
                             FILE *tex_cat, uint32_t *cat_written);

static void convert_tex_cb(const char *name, int is_dir, uint64_t sz, uint64_t mt, void *vctx) {
    (void)mt;
    TexTreeCtx *c = (TexTreeCtx *)vctx;
    if (fnv_is_cancelled()) return;

    char low_name[512];
    str_lower_copy(name, low_name, sizeof(low_name));

    char spath[2048], dpath[2048], rel[1024];
    snprintf(spath, sizeof(spath), "%s/%s", c->src_dir, name);
    snprintf(dpath, sizeof(dpath), "%s/%s", c->dst_dir, low_name);
    snprintf(rel, sizeof(rel), "%s/%s", c->rel_prefix, low_name);

    if (is_dir) {
        convert_tex_tree(spath, dpath, rel, c->opts, c->stats, c->tex_cat, c->cat_written);
        return;
    }
    if (!fs_str_ends_with_ci(name, ".dds")) return;

    if (c->opts->skip_non_diffuse && tex_is_non_diffuse_map(spath)) {
        c->stats->tex_skipped++;
        return;
    }

    char out_ptex[2048], rel_ptex[1024];
    snprintf(out_ptex, sizeof(out_ptex), "%s", dpath);
    snprintf(rel_ptex, sizeof(rel_ptex), "%s", rel);
    char *dot = strrchr(out_ptex, '.');
    if (dot) snprintf(dot, sizeof(out_ptex) - (size_t)(dot - out_ptex), ".ptex");
    char *rdot = strrchr(rel_ptex, '.');
    if (rdot) snprintf(rdot, sizeof(rel_ptex) - (size_t)(rdot - rel_ptex), ".ptex");

    char parent[2048];
    snprintf(parent, sizeof(parent), "%s", out_ptex);
    char *sl = strrchr(parent, '/');
    if (sl) { *sl = '\0'; fs_mkdir_p(parent); }

    int is_ui = (strstr(rel_ptex, "interface") != NULL || strstr(rel_ptex, "hud") != NULL ||
                 strstr(rel_ptex, "pipboy") != NULL);
    int is_char = (strstr(rel_ptex, "characters") != NULL || strstr(rel_ptex, "armor") != NULL ||
                   strstr(rel_ptex, "creatures") != NULL || strstr(rel_ptex, "weapons") != NULL);
    int is_clutter = (strstr(rel_ptex, "clutter") != NULL || strstr(rel_ptex, "junk") != NULL ||
                      strstr(rel_ptex, "debris") != NULL);

    int max_dim = c->opts->max_world_tex;
    if (is_ui) max_dim = c->opts->max_ui_tex;
    else if (is_char) max_dim = c->opts->max_char_tex;
    else if (is_clutter && max_dim > 64) max_dim = max_dim / 2;

    c->stats->tex_src_bytes += sz;

    TexConvertStats ts;
    if (tex_convert_dds_to_ptex_ex(spath, out_ptex, max_dim, c->opts->tex_format,
                                   c->opts->swizzle_textures, is_ui, is_char,
                                   c->opts->enable_mipmaps, c->opts->enable_sharpen, &ts) == 0) {
        c->stats->tex_converted++;
        c->stats->tex_dst_bytes += ts.dst_bytes;
        if (c->tex_cat) {
            /* Color-verified multi-surface texture cataloging using real decoded RGBA brightness/hue */
            int bucket = 7;
            const char *tag = "PROP";
            int is_dark_ground = (strstr(rel_ptex, "rock") || strstr(rel_ptex, "asphalt") ||
                                  strstr(rel_ptex, "road") || strstr(rel_ptex, "ash") ||
                                  strstr(rel_ptex, "charred") || strstr(rel_ptex, "cave") ||
                                  strstr(rel_ptex, "rubble") || strstr(rel_ptex, "crater") ||
                                  strstr(rel_ptex, "lava") || strstr(rel_ptex, "water") ||
                                  strstr(rel_ptex, "black") || strstr(rel_ptex, "burnt") ||
                                  strstr(rel_ptex, "mud") || strstr(rel_ptex, "gravel") ||
                                  strstr(rel_ptex, "slate") || strstr(rel_ptex, "soot"));
            int is_non_western = (strstr(rel_ptex, "vault") || strstr(rel_ptex, "dungeon") ||
                                  strstr(rel_ptex, "metro") || strstr(rel_ptex, "sewer") ||
                                  strstr(rel_ptex, "cave") || strstr(rel_ptex, "tech") ||
                                  strstr(rel_ptex, "enclave") || strstr(rel_ptex, "brotherhood") ||
                                  strstr(rel_ptex, "bunker") || strstr(rel_ptex, "silo") ||
                                  strstr(rel_ptex, "office") || strstr(rel_ptex, "cabinet") ||
                                  strstr(rel_ptex, "furniture") || strstr(rel_ptex, "clutter") ||
                                  strstr(rel_ptex, "door") || strstr(rel_ptex, "sign") ||
                                  strstr(rel_ptex, "window") || strstr(rel_ptex, "trim") ||
                                  strstr(rel_ptex, "glass") || strstr(rel_ptex, "decal") ||
                                  strstr(rel_ptex, "grate") || strstr(rel_ptex, "fence") ||
                                  strstr(rel_ptex, "pipe") || strstr(rel_ptex, "machin") ||
                                  strstr(rel_ptex, "console") || strstr(rel_ptex, "panel") ||
                                  strstr(rel_ptex, "terminal") || strstr(rel_ptex, "neon") ||
                                  strstr(rel_ptex, "monitor") || strstr(rel_ptex, "locker") ||
                                  strstr(rel_ptex, "crate") || strstr(rel_ptex, "desk") ||
                                  strstr(rel_ptex, "table") || strstr(rel_ptex, "chair") ||
                                  strstr(rel_ptex, "shelf") || strstr(rel_ptex, "billboard") ||
                                  strstr(rel_ptex, "poster") || strstr(rel_ptex, "blood") ||
                                  strstr(rel_ptex, "gore") || strstr(rel_ptex, "nuka"));
            int is_warm_sand   = (ts.avg_r >= 95 && ts.avg_g >= 76 && (int)ts.avg_r >= (int)ts.avg_b + 10);
            int is_warm_plaster = (ts.avg_r >= 115 && ts.avg_g >= 102 && ts.avg_b >= 72 &&
                                   (int)ts.avg_g <= (int)ts.avg_r + 6 && (int)ts.avg_b <= (int)ts.avg_r + 6);
            int is_warm_wood   = (ts.avg_r >= 72 && ts.avg_g >= 46 && (int)ts.avg_r >= (int)ts.avg_b + 12 &&
                                  (int)ts.avg_g <= (int)ts.avg_r + 8);
            int is_warm_floor  = (ts.avg_r >= 76 && ts.avg_g >= 54 && (int)ts.avg_r >= (int)ts.avg_b + 10 &&
                                  (int)ts.avg_g <= (int)ts.avg_r + 6);
            int is_warm_rock   = (ts.avg_r >= 84 && ts.avg_g >= 62 && (int)ts.avg_r >= (int)ts.avg_b + 6 &&
                                  (int)ts.avg_r <= (int)ts.avg_g * 2);

            if (is_ui) {
                bucket = 7; tag = "UI";
            } else if (is_char) {
                bucket = 6; tag = "CHAR";
            } else if (!is_dark_ground && !is_non_western && is_warm_sand &&
                       (strstr(rel_ptex, "mojave_sand") || strstr(rel_ptex, "nv_sand") ||
                        strstr(rel_ptex, "nv_dirt") || strstr(rel_ptex, "nv_desert") ||
                        (strstr(rel_ptex, "landscape") && (strstr(rel_ptex, "sand") || strstr(rel_ptex, "dirt") || strstr(rel_ptex, "desert"))))) {
                bucket = 0; tag = "GROUND";
            } else if (!is_non_western && is_warm_plaster &&
                       (strstr(rel_ptex, "plaster") || strstr(rel_ptex, "stucco") || strstr(rel_ptex, "adobe"))) {
                bucket = 2; tag = "PLASTER";
            } else if (!is_non_western && is_warm_floor &&
                       (strstr(rel_ptex, "floor") || strstr(rel_ptex, "plank") || strstr(rel_ptex, "hardwood"))) {
                bucket = 3; tag = "FLOOR";
            } else if (!is_non_western && is_warm_wood &&
                       (strstr(rel_ptex, "wood") || strstr(rel_ptex, "saloon") || strstr(rel_ptex, "siding") || strstr(rel_ptex, "shack"))) {
                bucket = 1; tag = "WOOD";
            } else if (!is_non_western && is_warm_rock &&
                       (strstr(rel_ptex, "rock") || strstr(rel_ptex, "canyon") || strstr(rel_ptex, "cliff") || strstr(rel_ptex, "sandstone"))) {
                bucket = 4; tag = "ROCK";
            } else if (!is_non_western && (strstr(rel_ptex, "roof") || strstr(rel_ptex, "corrugated") || strstr(rel_ptex, "tin"))) {
                bucket = 5; tag = "METAL";
            } else if (strstr(rel_ptex, "architecture") && is_warm_wood) {
                bucket = 1; tag = "WOOD";
            }
            if (c->cat_written[bucket] < 128u) {
                fprintf(c->tex_cat, "%s %s\n", tag, rel_ptex);
                c->cat_written[bucket]++;
            }
        }
    } else {
        c->stats->tex_skipped++;
    }
    uint32_t done = c->stats->tex_converted + c->stats->tex_skipped;
    if (done % 50 == 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "%u converted, %u skipped", c->stats->tex_converted, c->stats->tex_skipped);
        fnv_emit_stage("textures", "active", msg);
        fnv_emit_progress(35 + (int)((done / 100) > 19 ? 19 : (done / 100)), msg);
    }
}

static void convert_tex_tree(const char *src_dir, const char *dst_dir, const char *rel_prefix,
                             const PipelineOptions *opts, PipelineStats *stats,
                             FILE *tex_cat, uint32_t *cat_written) {
    if (fnv_is_cancelled()) return;
    TexTreeCtx ctx = { src_dir, dst_dir, rel_prefix, opts, stats, tex_cat, cat_written };
    fs_list_dir(src_dir, convert_tex_cb, &ctx);
}

typedef struct LodIndexList {
    FnvPspLodEntry *entries;
    uint32_t        count;
    uint32_t        cap;
} LodIndexList;

static int str_contains_ci_pipe(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static uint32_t lod_world_id_from_path(const char *rel_pmdl, const PipelineStats *stats) {
    if (!rel_pmdl) return 0x000DA726u;
    /* Resolve exact parsed ESM WRLD FormID (Base + DLCs + mods) by matching WRLD EDID first! */
    if (stats && stats->world_map_count > 0u) {
        size_t best_len = 0u;
        uint32_t best_fid = 0u;
        for (uint32_t i = 0; i < stats->world_map_count; i++) {
            const char *ed = stats->world_map[i].edid;
            if (!ed[0]) continue;
            size_t el = strlen(ed);
            if (el > best_len && str_contains_ci_pipe(rel_pmdl, ed)) {
                best_len = el;
                best_fid = stats->world_map[i].form_id;
            }
        }
        if (best_fid != 0u) return best_fid;
    }
    if (str_contains_ci_pipe(rel_pmdl, "nvdlc01") || str_contains_ci_pipe(rel_pmdl, "sierramadre")) return 0x01001000u;
    if (str_contains_ci_pipe(rel_pmdl, "nvdlc02") || str_contains_ci_pipe(rel_pmdl, "zion"))        return 0x02001000u;
    if (str_contains_ci_pipe(rel_pmdl, "nvdlc03") || str_contains_ci_pipe(rel_pmdl, "bigmt"))       return 0x03001000u;
    if (str_contains_ci_pipe(rel_pmdl, "nvdlc04") || str_contains_ci_pipe(rel_pmdl, "divide"))      return 0x04001000u;
    return 0x000DA726u; /* WastelandNV */
}

static void lod_list_record_if_lod(LodIndexList *lods, const char *rel_pmdl) {
    if (!lods || !rel_pmdl) return;
    if (strstr(rel_pmdl, "meshes/landscape/lod/") == NULL &&
        strstr(rel_pmdl, "meshes/lod/") == NULL) {
        return;
    }
    if (lods->count >= 4096u) return;
    if (lods->count == lods->cap) {
        uint32_t nc = lods->cap ? lods->cap * 2u : 64u;
        FnvPspLodEntry *ne = (FnvPspLodEntry *)realloc(lods->entries, nc * sizeof(FnvPspLodEntry));
        if (!ne) return;
        lods->entries = ne;
        lods->cap = nc;
    }
    FnvPspLodEntry le;
    memset(&le, 0, sizeof(le));
    le.world_form_id = lod_world_id_from_path(rel_pmdl, NULL);
    le.min_dist_m = 160.0f;
    le.max_dist_m = 3600.0f;
    le.radius_m = 180.0f;
    snprintf(le.model_path, sizeof(le.model_path), "%.95s", rel_pmdl);

    const char *base = strrchr(rel_pmdl, '/');
    base = base ? base + 1 : rel_pmdl;
    int lvl = 4, gx = 0, gy = 0;
    const char *lp = strstr(base, ".level");
    if (lp && sscanf(lp, ".level%d.x%d.y%d", &lvl, &gx, &gy) == 3) {
        if (lvl < 1) lvl = 1;
        if (lvl > 32) lvl = 32;
        const float cell_m = 4096.0f / 70.0f;
        le.center_x_m = ((float)gx + 0.5f * (float)lvl) * cell_m;
        le.center_y_m = 0.0f;
        le.center_z_m = -((float)gy + 0.5f * (float)lvl) * cell_m;
        le.radius_m = (float)lvl * cell_m * 0.75f;
        if (le.radius_m < 80.0f) le.radius_m = 80.0f;
    }
    lods->entries[lods->count++] = le;
}

static int cmp_lod_entry(const void *a, const void *b) {
    const FnvPspLodEntry *la = (const FnvPspLodEntry *)a;
    const FnvPspLodEntry *lb = (const FnvPspLodEntry *)b;
    if (la->world_form_id != lb->world_form_id) return (la->world_form_id < lb->world_form_id) ? -1 : 1;
    return strcmp(la->model_path, lb->model_path);
}

typedef struct NifTreeCtx {
    const char            *src_dir;
    const char            *dst_dir;
    const char            *anims_out_dir;
    const char            *rel_prefix;
    const PipelineOptions *opts;
    PipelineStats         *stats;
    FILE                  *mdl_cat;
    uint32_t              *cat_written;
    LodIndexList          *lods;
} NifTreeCtx;

static void convert_nif_tree(const char *src_dir, const char *dst_dir, const char *anims_out_dir,
                             const char *rel_prefix, const PipelineOptions *opts, PipelineStats *stats,
                             FILE *mdl_cat, uint32_t *cat_written, LodIndexList *lods);

static void convert_nif_cb(const char *name, int is_dir, uint64_t sz, uint64_t mt, void *vctx) {
    (void)sz; (void)mt;
    NifTreeCtx *c = (NifTreeCtx *)vctx;
    if (fnv_is_cancelled()) return;

    char low_name[512];
    str_lower_copy(name, low_name, sizeof(low_name));

    char spath[2048], dpath[2048], rel[1024];
    snprintf(spath, sizeof(spath), "%.1500s/%.500s", c->src_dir, name);
    snprintf(dpath, sizeof(dpath), "%.1500s/%.500s", c->dst_dir, low_name);
    snprintf(rel, sizeof(rel), "%.500s/%.500s", c->rel_prefix, low_name);

    if (is_dir) {
        convert_nif_tree(spath, dpath, c->anims_out_dir, rel, c->opts, c->stats, c->mdl_cat, c->cat_written, c->lods);
        return;
    }

    if (fs_str_ends_with_ci(name, ".nif")) {
        char out_pmdl[2048], rel_pmdl[1024];
        snprintf(out_pmdl, sizeof(out_pmdl), "%s", dpath);
        snprintf(rel_pmdl, sizeof(rel_pmdl), "%s", rel);
        char *dot = strrchr(out_pmdl, '.');
        if (dot) snprintf(dot, sizeof(out_pmdl) - (size_t)(dot - out_pmdl), ".pmdl");
        char *rdot = strrchr(rel_pmdl, '.');
        if (rdot) snprintf(rdot, sizeof(rel_pmdl) - (size_t)(rdot - rel_pmdl), ".pmdl");

        char parent[2048];
        snprintf(parent, sizeof(parent), "%s", out_pmdl);
        char *sl = strrchr(parent, '/');
        if (sl) { *sl = '\0'; fs_mkdir_p(parent); }

        NifConvertStats ns;
        memset(&ns, 0, sizeof(ns));
        int mesh_keep = c->opts->decimation_pct;
        if ((strstr(rel_pmdl, "characters") || strstr(rel_pmdl, "armor") ||
             strstr(rel_pmdl, "weapons") || strstr(rel_pmdl, "creatures")) && mesh_keep < 95) {
            mesh_keep = 95;
        } else if ((strstr(rel_pmdl, "architecture") || strstr(rel_pmdl, "interiors") ||
                    strstr(rel_pmdl, "dungeons") || strstr(rel_pmdl, "landscape") ||
                    strstr(rel_pmdl, "rocks") || strstr(rel_pmdl, "furniture") ||
                    strstr(rel_pmdl, "plants") || strstr(rel_pmdl, "trees")) && mesh_keep < 85) {
            mesh_keep = 85;
        }
        int r = nif_convert_to_pmdl(spath, out_pmdl, mesh_keep, &ns);
        if (r == 0) {
            c->stats->nif_parsed++;
            c->stats->nif_converted++;
            c->stats->nif_src_tris += ns.src_triangles;
            c->stats->nif_dst_tris += ns.dst_triangles;
            lod_list_record_if_lod(c->lods, rel_pmdl);
            if (c->mdl_cat) {
                /* Unfiltered retail v0.22.0 cataloging: preserve ALL retail architecture kits, walls,
                 * floors, ceilings, doors, windows, signs, hats, hair, female/male outfits & creatures!
                 * Only skip invisible editor/collision/1stperson/skeleton placeholders from fallback lists. */
                int is_non_visual = (strstr(rel_pmdl, "1stperson") != NULL ||
                                     strstr(rel_pmdl, "skeleton") != NULL ||
                                     strstr(rel_pmdl, "editormarker") != NULL ||
                                     strstr(rel_pmdl, "collision") != NULL ||
                                     strstr(rel_pmdl, "_lod") != NULL);
                int bucket = -1;
                const char *tag = NULL;
                if (!is_non_visual) {
                    if (strstr(rel_pmdl, "headhuman") || (strstr(rel_pmdl, "characters/head/") && strstr(rel_pmdl, "head"))) {
                        bucket = 6; tag = "HEAD";
                    } else if (strstr(rel_pmdl, "hair") || strstr(rel_pmdl, "hat") || strstr(rel_pmdl, "helmet")) {
                        bucket = 9; tag = "HAT";
                    } else if (strstr(rel_pmdl, "creatures") || strstr(rel_pmdl, "securitron") ||
                               strstr(rel_pmdl, "eyebot") || strstr(rel_pmdl, "cyberdog") ||
                               strstr(rel_pmdl, "gecko") || strstr(rel_pmdl, "robot")) {
                        bucket = 1; tag = "CREA";
                    } else if (strstr(rel_pmdl, "armor/") || strstr(rel_pmdl, "outfit") ||
                               strstr(rel_pmdl, "vault21") || strstr(rel_pmdl, "courier_") ||
                               strstr(rel_pmdl, "benny_suit") || strstr(rel_pmdl, "raider_ganger") ||
                               strstr(rel_pmdl, "upperbody")) {
                        bucket = 0; tag = "CHAR";
                    } else if (strstr(rel_pmdl, "weapons")) {
                        bucket = 5; tag = "WEAP";
                    } else if (strstr(rel_pmdl, "trees") || strstr(rel_pmdl, "plants") ||
                               strstr(rel_pmdl, "saguaro") || strstr(rel_pmdl, "cactus") ||
                               strstr(rel_pmdl, "yucca") || strstr(rel_pmdl, "joshua")) {
                        bucket = 7; tag = "FLORA";
                    } else if (strstr(rel_pmdl, "furniture") || strstr(rel_pmdl, "vigortester") ||
                               strstr(rel_pmdl, "slotmachine") || strstr(rel_pmdl, "blackjack") ||
                               strstr(rel_pmdl, "saloonbar") || strstr(rel_pmdl, "desk") ||
                               strstr(rel_pmdl, "bed") || strstr(rel_pmdl, "table") ||
                               strstr(rel_pmdl, "chair") || strstr(rel_pmdl, "shelf")) {
                        bucket = 8; tag = "FURN";
                    } else if (strstr(rel_pmdl, "architecture") || strstr(rel_pmdl, "interiors") ||
                               strstr(rel_pmdl, "dungeons") || strstr(rel_pmdl, "saloon") ||
                               strstr(rel_pmdl, "shack") || strstr(rel_pmdl, "motel") ||
                               strstr(rel_pmdl, "ranch") || strstr(rel_pmdl, "house")) {
                        bucket = 2; tag = "ARCH";
                    } else if (strstr(rel_pmdl, "landscape") || strstr(rel_pmdl, "rocks")) {
                        bucket = 3; tag = "ROCK";
                    } else {
                        bucket = 4; tag = "PROP";
                    }
                }
                if (bucket >= 0 && tag) {
                    uint32_t cap = (bucket == 0 || bucket == 2) ? 256u : 128u;
                    if (c->cat_written[bucket] < cap) {
                        fprintf(c->mdl_cat, "%s %s\n", tag, rel_pmdl);
                        c->cat_written[bucket]++;
                    }
                }
            }
        } else if (r == 1) {
            c->stats->nif_parsed++;
            c->stats->nif_skipped++;
        } else {
            c->stats->nif_skipped++;
        }
        if (ns.has_anim_seq) {
            char out_panm[2048];
            snprintf(out_panm, sizeof(out_panm), "%s", dpath);
            char *adot = strrchr(out_panm, '.');
            if (adot) snprintf(adot, sizeof(out_panm) - (size_t)(adot - out_panm), ".panm");
            if (nif_bake_panm(spath, out_panm, &ns) == 0) c->stats->anim_baked++;
        }
        uint32_t done = c->stats->nif_converted + c->stats->nif_skipped;
        if (done % 50 == 0) {
            char msg[128];
            snprintf(msg, sizeof(msg), "%u models, %u skipped", c->stats->nif_converted, c->stats->nif_skipped);
            fnv_emit_stage("meshes", "active", msg);
            fnv_emit_progress(55 + (int)((done / 100) > 16 ? 16 : (done / 100)), msg);
        }
    } else if (fs_str_ends_with_ci(name, ".kf")) {
        char out_panm[2048];
        snprintf(out_panm, sizeof(out_panm), "%s", dpath);
        char *dot = strrchr(out_panm, '.');
        if (dot) snprintf(dot, sizeof(out_panm) - (size_t)(dot - out_panm), ".panm");
        char parent[2048];
        snprintf(parent, sizeof(parent), "%s", out_panm);
        char *sl = strrchr(parent, '/');
        if (sl) { *sl = '\0'; fs_mkdir_p(parent); }
        NifConvertStats ns;
        memset(&ns, 0, sizeof(ns));
        if (nif_bake_panm(spath, out_panm, &ns) == 0) {
            c->stats->anim_baked++;
            /* Also mirror into flat data/anims/<clip>.panm for O(1) engine_anim lookup */
            if (c->anims_out_dir && c->anims_out_dir[0]) {
                fs_mkdir_p(c->anims_out_dir);
                char flat_panm[2048];
                char base_anim[512];
                snprintf(base_anim, sizeof(base_anim), "%s", low_name);
                char *bdot = strrchr(base_anim, '.');
                if (bdot) snprintf(bdot, sizeof(base_anim) - (size_t)(bdot - base_anim), ".panm");
                snprintf(flat_panm, sizeof(flat_panm), "%.1500s/%.500s", c->anims_out_dir, base_anim);
                if (!fs_file_exists(flat_panm)) fs_copy_file(out_panm, flat_panm);
            }
        }
    }
}

static void convert_nif_tree(const char *src_dir, const char *dst_dir, const char *anims_out_dir,
                             const char *rel_prefix, const PipelineOptions *opts, PipelineStats *stats,
                             FILE *mdl_cat, uint32_t *cat_written, LodIndexList *lods) {
    if (fnv_is_cancelled()) return;
    NifTreeCtx ctx = { src_dir, dst_dir, anims_out_dir, rel_prefix, opts, stats, mdl_cat, cat_written, lods };
    fs_list_dir(src_dir, convert_nif_cb, &ctx);
}

typedef struct BsaNameList {
    char  **names;
    size_t  count;
    size_t  cap;
} BsaNameList;

static void bsa_collect_cb(const char *name, int is_dir, uint64_t sz, uint64_t mt, void *vctx) {
    (void)sz; (void)mt;
    if (is_dir || !fs_str_ends_with_ci(name, ".bsa")) return;
    BsaNameList *lst = (BsaNameList *)vctx;
    if (lst->count == lst->cap) {
        size_t nc = lst->cap ? lst->cap * 2u : 16u;
        char **nn = (char **)realloc(lst->names, nc * sizeof(char *));
        if (!nn) return;
        lst->names = nn; lst->cap = nc;
    }
    lst->names[lst->count++] = strdup(name);
}

static int cmp_bsa_name_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return bsa_compare_load_order(sa, sb);
}

static int spawn_tool_quiet(const char *const *argv) {
#ifdef _WIN32
    int rc = (int)_spawnvp(_P_WAIT, argv[0], (const char *const *)argv);
    return (rc == 0) ? 0 : -1;
#else
    pid_t pid = -1;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    int rc = posix_spawnp(&pid, argv[0], &fa, NULL, (char *const *)argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0 || pid <= 0) return -1;
    int st = 0;
    if (waitpid(pid, &st, 0) < 0) return -1;
    return (WIFEXITED(st) && WEXITSTATUS(st) == 0) ? 0 : -1;
#endif
}

typedef struct CopyLandCtx { const char *src_dir; const char *dst_dir; } CopyLandCtx;
static void stage_loose_land_cb(const char *name, int is_dir, uint64_t sz, uint64_t mt, void *vctx) {
    (void)sz; (void)mt;
    CopyLandCtx *c = (CopyLandCtx *)vctx;
    char low[512];
    str_lower_copy(name, low, sizeof(low));
    char sp[2048], dp[2048];
    snprintf(sp, sizeof(sp), "%.1500s/%.500s", c->src_dir, name);
    snprintf(dp, sizeof(dp), "%.1500s/%.500s", c->dst_dir, low);
    if (is_dir) {
        CopyLandCtx sub = { sp, dp };
        fs_list_dir(sp, stage_loose_land_cb, &sub);
    } else if (fs_str_ends_with_ci(name, ".dds") && !tex_is_non_diffuse_map(sp)) {
        fs_copy_file(sp, dp);
    }
}

int pipeline_run_build(const PipelineOptions *opts, PipelineStats *stats) {
    memset(stats, 0, sizeof(*stats));

    char data_dir[1280];
    snprintf(data_dir, sizeof(data_dir), "%s", opts->data_dir);
    char maybe_sub[1280];
    snprintf(maybe_sub, sizeof(maybe_sub), "%s/Data", opts->data_dir);
    if (fs_dir_exists(maybe_sub)) {
        snprintf(data_dir, sizeof(data_dir), "%s", maybe_sub);
    }

    char game_dir[2048], data_out[2048], stage_dir[2048];
    snprintf(game_dir, sizeof(game_dir), "%.1980s/PSP/GAME/FNVPSP", opts->output_dir);
    snprintf(data_out, sizeof(data_out), "%.2020s/data", game_dir);
    snprintf(stage_dir, sizeof(stage_dir), "%.2000s/.staging_extract", opts->output_dir);
    if (fs_mkdir_p(data_out) != 0 || fs_mkdir_p(stage_dir) != 0) {
        fnv_emit_stage("scan", "error", "Failed to create output directory");
        return -1;
    }

    fnv_emit_progress(5, "Scanning Fallout: New Vegas Data directory...");
    fnv_emit_stage("scan", "active", "Locating ESMs and BSA archives");

    size_t dlc_count = 0;
    const DlcDescriptor *tbl = fnv_get_dlc_table(&dlc_count);
    const char *esm_list[32];
    char esm_paths[32][2048];
    size_t esm_found = 0;

    for (size_t i = 0; i < dlc_count && esm_found < 32; i++) {
        if (!opts->include_dlc && tbl[i].dlc_bit != FNVPSP_DLC_BASE) continue;
        if (find_file_ci(data_dir, tbl[i].esm_name, esm_paths[esm_found], sizeof(esm_paths[0]))) {
            esm_list[esm_found] = esm_paths[esm_found];
            fnv_emit_log("Found plugin: %s (AppID %u)", tbl[i].display_name, tbl[i].steam_app_id);
            esm_found++;
        }
    }
    fnv_emit_stage("scan", "done", esm_found ? "Plugins located" : "No ESMs found");

    /* Stage 1: Deterministic Load-Order BSA Extraction (Base -> DM -> HH -> OWB -> LR -> GRA -> Preorder) */
    fnv_emit_progress(15, "Extracting BSA v104 archives in deterministic load order...");
    fnv_emit_stage("bsa", "active", "Reading Bethesda BSA v104 headers");
    BsaNameList bsas = { NULL, 0, 0 };
    fs_list_dir(data_dir, bsa_collect_cb, &bsas);
    if (bsas.count > 1) qsort(bsas.names, bsas.count, sizeof(char *), cmp_bsa_name_ptr);
    for (size_t bi = 0; bi < bsas.count && !fnv_is_cancelled(); bi++) {
        char bp[2048];
        snprintf(bp, sizeof(bp), "%.1500s/%.500s", data_dir, bsas.names[bi]);
        BsaSummary sum;
        memset(&sum, 0, sizeof(sum));
        if (bsa_extract_archive(bp, stage_dir, ".dds,.nif,.kf,.wav,.mp3,.ogg,.xwm",
                                (uint32_t)(opts->extract_bsa_limit > 0 ? opts->extract_bsa_limit : 0),
                                &sum) == 0) {
            stats->bsa_count++;
            stats->bsa_entries_total += sum.file_count;
            stats->bsa_entries_extracted += sum.extracted_count;
            fnv_emit_log("BSA [%zu/%zu] %s: %u/%u files extracted (%llu bytes)",
                         bi + 1, bsas.count, bsas.names[bi], sum.extracted_count, sum.file_count,
                         (unsigned long long)sum.extracted_bytes);
        }
        free(bsas.names[bi]);
    }
    free(bsas.names);
    char bsa_msg[128];
    snprintf(bsa_msg, sizeof(bsa_msg), "%u archive(s), %u files", stats->bsa_count, stats->bsa_entries_extracted);
    fnv_emit_stage("bsa", "done", bsa_msg);

    /* Stage 2: DDS -> Downscaled Swizzled PSP .ptex (+ data/tex_catalog.txt + UI interface sprites) */
    fnv_emit_progress(35, "Downscaling & swizzling DDS textures for PSP VRAM...");
    fnv_emit_stage("textures", "active", "Converting DDS to .ptex");
    char tex_out[2048], src_tex_a[2048], src_tex_b[2048], tex_cat_path[2048];
    snprintf(tex_out, sizeof(tex_out), "%.2000s/textures", data_out);
    if (!find_file_ci(data_dir, "textures", src_tex_a, sizeof(src_tex_a))) {
        snprintf(src_tex_a, sizeof(src_tex_a), "%.1500s/textures", data_dir);
    }
    snprintf(src_tex_b, sizeof(src_tex_b), "%.1500s/textures", stage_dir);
    snprintf(tex_cat_path, sizeof(tex_cat_path), "%.2000s/tex_catalog.txt", data_out);
    FILE *tex_cat = fopen(tex_cat_path, "w");
    uint32_t tex_cat_n[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    convert_tex_tree(src_tex_b, tex_out, "textures", opts, stats, tex_cat, tex_cat_n);
    convert_tex_tree(src_tex_a, tex_out, "textures", opts, stats, tex_cat, tex_cat_n);
    if (tex_cat) fclose(tex_cat);
    /* Mirror loose landscape DDS overrides into stage_dir/textures/landscape for 1-pass LAND baking */
    {
        char loose_lnd[2048], stage_lnd[2048];
        snprintf(loose_lnd, sizeof(loose_lnd), "%.1980s/landscape", src_tex_a);
        snprintf(stage_lnd, sizeof(stage_lnd), "%.1980s/landscape", src_tex_b);
        if (fs_dir_exists(loose_lnd)) {
            CopyLandCtx clc = { loose_lnd, stage_lnd };
            fs_list_dir(loose_lnd, stage_loose_land_cb, &clc);
        }
    }
    char tex_msg[128];
    snprintf(tex_msg, sizeof(tex_msg), "%u converted, %u skipped", stats->tex_converted, stats->tex_skipped);
    fnv_emit_stage("textures", "done", tex_msg);

    /* Stage 3: Unfiltered Retail NIF -> .pmdl & .kf -> data/anims/ .panm (+ data/model_catalog.txt) */
    fnv_emit_progress(55, "Converting Gamebryo v34 NIF meshes & .kf anims for PSP...");
    fnv_emit_stage("meshes", "active", "Converting NIF geometry to v2 .pmdl");
    char mdl_out[2048], anims_out[2048], src_mdl_a[2048], src_mdl_b[2048], mdl_cat_path[2048];
    snprintf(mdl_out, sizeof(mdl_out), "%.2000s/meshes", data_out);
    snprintf(anims_out, sizeof(anims_out), "%.2000s/anims", data_out);
    if (!find_file_ci(data_dir, "meshes", src_mdl_a, sizeof(src_mdl_a))) {
        snprintf(src_mdl_a, sizeof(src_mdl_a), "%.1500s/meshes", data_dir);
    }
    snprintf(src_mdl_b, sizeof(src_mdl_b), "%.1500s/meshes", stage_dir);
    snprintf(mdl_cat_path, sizeof(mdl_cat_path), "%.2000s/model_catalog.txt", data_out);
    FILE *mdl_cat = fopen(mdl_cat_path, "w");
    uint32_t mdl_cat_n[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    LodIndexList lods = { NULL, 0, 0 };
    convert_nif_tree(src_mdl_b, mdl_out, anims_out, "meshes", opts, stats, mdl_cat, mdl_cat_n, &lods);
    convert_nif_tree(src_mdl_a, mdl_out, anims_out, "meshes", opts, stats, mdl_cat, mdl_cat_n, &lods);
    if (mdl_cat) fclose(mdl_cat);
    char mdl_msg[128];
    snprintf(mdl_msg, sizeof(mdl_msg), "%u models (%llu->%llu tris), %u anims",
             stats->nif_converted,
             (unsigned long long)stats->nif_src_tris,
             (unsigned long long)stats->nif_dst_tris,
             stats->anim_baked);
    fnv_emit_stage("meshes", "done", mdl_msg);

    /* Stage 4: ESM -> v3 world_index.pidx, strings.ptxt, indexed cell_refs.pref, TXST/NPC world_assets.pmap, PLGT/PLUT & 1-pass LAND tiles */
    fnv_emit_progress(72, "Indexing world cells, TXST swaps, NPCs, interiors & baking LAND tiles...");
    fnv_emit_stage("world", "active", "Parsing TES4 ESM records & baking terrain splats");
    if (esm_found > 0) {
        esm_build_index_ex(esm_list, esm_found, stage_dir, data_out, stats);
    }
    /* Resolve exact parsed ESM WRLD FormIDs for Base + DLC + mod distant LOD chunks before writing lod_index.plod! */
    if (lods.count > 0u) {
        for (uint32_t i = 0; i < lods.count; i++) {
            lods.entries[i].world_form_id = lod_world_id_from_path(lods.entries[i].model_path, stats);
        }
        if (lods.count > 1u) {
            qsort(lods.entries, lods.count, sizeof(FnvPspLodEntry), cmp_lod_entry);
            uint32_t w = 0;
            for (uint32_t i = 0; i < lods.count; i++) {
                if (w > 0 && strcmp(lods.entries[w - 1].model_path, lods.entries[i].model_path) == 0) {
                    lods.entries[w - 1] = lods.entries[i];
                } else {
                    lods.entries[w++] = lods.entries[i];
                }
            }
            lods.count = w;
        }
        char lod_path[2048];
        snprintf(lod_path, sizeof(lod_path), "%.2000s/lod_index.plod", data_out);
        FILE *flod = fopen(lod_path, "wb");
        if (flod) {
            FnvPspPlodHeader lh = { FNVPSP_MAGIC_PLOD, FNVPSP_FMT_VERSION, lods.count, 0u };
            fwrite(&lh, 1, sizeof(lh), flod);
            fwrite(lods.entries, sizeof(FnvPspLodEntry), lods.count, flod);
            fclose(flod);
            stats->lod_meshes = lods.count;
            fnv_emit_log("Indexed %u retail distant landscape LOD meshes -> lod_index.plod", lods.count);
        }
    }
    free(lods.entries);
    char esm_msg[128];
    snprintf(esm_msg, sizeof(esm_msg), "%u ESMs, %u cells, %u quests, %u NPCs",
             stats->esm_parsed, stats->cells, stats->quests, stats->npcs);
    fnv_emit_stage("world", "done", esm_msg);

    /* Stage 5: Audio Optimization — prioritize original Radio Songs & Ambient Music FIRST (exempt from audio_limit!) */
    if (fnv_is_cancelled()) {
        fnv_emit_log("Build cancelled by user.");
        return 130;
    }
    fnv_emit_progress(84, "Cataloging & optimizing ALL original Radio, Music, DLC Scores, SFX & Voice assets...");
    fnv_emit_stage("audio", "active", "Pass 1/3: All original Music & 6 Radio Stations (44.1 kHz stereo)...");
    char src_snd_a[2048], src_mus_a[2048], src_snd_b[2048], src_mus_b[2048];
    char src_songs_a[2048], src_songs_b[2048], src_vox_a[2048], src_vox_b[2048];
    char dst_snd[2048], dst_mus[2048], dst_songs[2048], dst_vox[2048];
    /* Case-insensitive Sound / Music / Songs / Voice discovery (Windows/macOS/Linux Steam Data/ folders!) */
    if (!find_file_ci(data_dir, "Sound", src_snd_a, sizeof(src_snd_a))) {
        snprintf(src_snd_a, sizeof(src_snd_a), "%s/sound", data_dir);
    }
    if (!find_file_ci(data_dir, "Music", src_mus_a, sizeof(src_mus_a))) {
        snprintf(src_mus_a, sizeof(src_mus_a), "%s/music", data_dir);
    }
    snprintf(src_snd_b, sizeof(src_snd_b), "%s/sound", stage_dir);
    snprintf(src_mus_b, sizeof(src_mus_b), "%s/music", stage_dir);
    if (!find_file_ci(src_snd_a, "songs", src_songs_a, sizeof(src_songs_a))) {
        snprintf(src_songs_a, sizeof(src_songs_a), "%s/songs", src_snd_a);
    }
    if (!find_file_ci(src_snd_b, "songs", src_songs_b, sizeof(src_songs_b))) {
        snprintf(src_songs_b, sizeof(src_songs_b), "%s/songs", src_snd_b);
    }
    if (!find_file_ci(src_snd_a, "voice", src_vox_a, sizeof(src_vox_a))) {
        snprintf(src_vox_a, sizeof(src_vox_a), "%s/voice", src_snd_a);
    }
    if (!find_file_ci(src_snd_b, "voice", src_vox_b, sizeof(src_vox_b))) {
        snprintf(src_vox_b, sizeof(src_vox_b), "%s/voice", src_snd_b);
    }
    snprintf(dst_snd, sizeof(dst_snd), "%s/sound", data_out);
    snprintf(dst_mus, sizeof(dst_mus), "%s/music", data_out);
    snprintf(dst_songs, sizeof(dst_songs), "%s/sound/songs", data_out);
    snprintf(dst_vox, sizeof(dst_vox), "%s/sound/voice", data_out);

    /* Pass 5a: 100% of original Radio New Vegas, Mojave Music, BMR, Mysterious Broadcast, Sierra Madre & All Scores (stereo 96k, unlimited!) */
    const char *prio_srcs[4] = { src_songs_a, src_songs_b, src_mus_a, src_mus_b };
    const char *prio_dsts[4] = { dst_songs, dst_songs, dst_mus, dst_mus };
    audio_optimize_roots_ex(prio_srcs, prio_dsts, 4,
                            opts->audio_sample_rate,
                            opts->audio_bitrate_kbps,
                            2, /* Stereo for all music & radio songs */
                            opts->enable_audio_transcode,
                            0, /* Unlimited for original Radio & Music! */
                            stats);

    /* Pass 5b: 100% of original Base Game + 5 DLC NPC Voice Acting + Radio DJs (44.1 kHz MONO 48 kbps MPEG-1 -> 2x faster & 50% smaller on PSP!) */
    fnv_emit_stage("audio", "active", "Pass 2/3: All Base + 5 DLC NPC Voice Lines & DJs (44.1 kHz mono 48k)...");
    const char *vox_srcs[2] = { src_vox_a, src_vox_b };
    const char *vox_dsts[2] = { dst_vox, dst_vox };
    audio_optimize_roots_ex(vox_srcs, vox_dsts, 2,
                            44100,
                            48,
                            1, /* Mono 48 kbps for all ~65,000 voice lines (PSP sceMp3 native mono HW!) */
                            opts->enable_audio_transcode,
                            opts->audio_limit,
                            stats);

    /* Pass 5c: Remaining Sound SFX (skipping already-converted songs & voice files!) */
    fnv_emit_stage("audio", "active", "Pass 3/3: Core SFX & building voice_index.pvox + full music catalog...");
    const char *rest_srcs[2] = { src_snd_a, src_snd_b };
    const char *rest_dsts[2] = { dst_snd, dst_snd };
    audio_optimize_roots_ex(rest_srcs, rest_dsts, 2,
                            opts->audio_sample_rate,
                            opts->audio_bitrate_kbps,
                            2,
                            opts->enable_audio_transcode,
                            opts->audio_limit,
                            stats);
    audio_build_catalog_and_sfx(data_out, opts->enable_audio_transcode, stats);
    if (fnv_is_cancelled()) {
        fnv_emit_stage("audio", "error", "Cancelled");
        fnv_emit_log("Build cancelled by user.");
        return 130;
    }
    char aud_msg[160];
    snprintf(aud_msg, sizeof(aud_msg), "%u ok, %u skip, %u fail",
             stats->audio_converted, stats->audio_skipped, stats->audio_failed);
    fnv_emit_stage("audio", "done", aud_msg);

    /* Stage 5b: Catalog & Transcode Retail .bik Cutscenes -> PSP 480x272 MPEG-PS (.mps) + paired .mp3 via posix_spawn/_spawnvp */
    {
        char vid_src_a[2048], vid_src_b[2048], vid_out[2048], vid_cat_p[2048];
        snprintf(vid_src_a, sizeof(vid_src_a), "%.1980s/Video", data_dir);
        snprintf(vid_src_b, sizeof(vid_src_b), "%.1980s/video", data_dir);
        snprintf(vid_out, sizeof(vid_out), "%.1980s/video", data_out);
        snprintf(vid_cat_p, sizeof(vid_cat_p), "%.1980s/video_catalog.txt", data_out);
        const char *vdir = fs_dir_exists(vid_src_a) ? vid_src_a : (fs_dir_exists(vid_src_b) ? vid_src_b : NULL);
        if (vdir) {
            fs_mkdir_p(vid_out);
            FILE *vcat = fopen(vid_cat_p, "w");
            static const char *const kMovies[] = {
                "FNVIntro.bik", "FalloutINTRO.bik", "DeadMoneyIntro.bik",
                "HonestHeartsIntro.bik", "OldWorldBluesIntro.bik", "LonesomeRoadIntro.bik",
                "FNVOutro.bik"
            };
            for (size_t mi = 0; mi < sizeof(kMovies) / sizeof(kMovies[0]); mi++) {
                char mpath[2048];
                if (find_file_ci(vdir, kMovies[mi], mpath, sizeof(mpath))) {
                    stats->videos_found++;
                    char low_m[128], low_mps[140], low_mp3[140], out_mps[2048], out_mp3[2048];
                    str_lower_copy(kMovies[mi], low_m, sizeof(low_m));
                    char *dot = strrchr(low_m, '.');
                    if (dot) *dot = '\0';
                    snprintf(low_mps, sizeof(low_mps), "%.120s.mps", low_m);
                    snprintf(low_mp3, sizeof(low_mp3), "%.120s.mp3", low_m);
                    snprintf(out_mps, sizeof(out_mps), "%.1880s/%.140s", vid_out, low_mps);
                    snprintf(out_mp3, sizeof(out_mp3), "%.1880s/%.140s", vid_out, low_mp3);
                    if (vcat) fprintf(vcat, "VIDEO video/%s video/%s\n", low_mps, low_mp3);
                    if (opts->enable_audio_transcode && !fs_file_exists(out_mps)) {
                        const char *v_argv[] = {
                            "ffmpeg", "-nostdin", "-y", "-v", "error", "-i", mpath,
                            "-vf", "scale=480:272:force_original_aspect_ratio=decrease,pad=480:272:(ow-iw)/2:(oh-ih)/2",
                            "-an", "-c:v", "libx264", "-profile:v", "main", "-level", "3.0",
                            "-bf", "0", "-b:v", "768k", "-r", "29.97", "-f", "mpeg", out_mps, NULL
                        };
                        const char *a_argv[] = {
                            "ffmpeg", "-nostdin", "-y", "-v", "error", "-i", mpath,
                            "-vn", "-c:a", "libmp3lame", "-ar", "44100", "-ac", "2",
                            "-b:a", "96k", out_mp3, NULL
                        };
                        int v_ok = (spawn_tool_quiet(v_argv) == 0 && fs_file_exists(out_mps));
                        (void)spawn_tool_quiet(a_argv);
                        if (v_ok) stats->videos_converted++;
                    }
                }
            }
            if (vcat) fclose(vcat);
            if (stats->videos_found > 0) {
                fnv_emit_log("Cutscenes: %u retail .bik found, %u transcoded to 480x272 PSP .mps + .mp3",
                             stats->videos_found, stats->videos_converted);
            }
        }
    }

    /* Compute PSP-2000/3000 runtime memory estimate (accounting for CLUT8 1bpp + mips!) */
    double bpp_factor = (opts->tex_format == FNVPSP_PSM_T8) ? 1.15 :
                        ((opts->tex_format == FNVPSP_PSM_8888) ? 4.0 : 2.0);
    double mip_mult = opts->enable_mipmaps ? 1.31 : 1.0;
    uint64_t vram_fb = 512ull * 272 * 2 * 3; /* double buffer + 16-bit depth (~835 KB) */
    uint64_t active_tex_vram = (uint64_t)((double)opts->max_world_tex * (double)opts->max_world_tex * bpp_factor * mip_mult * 20.0);
    if (active_tex_vram > 1100ull * 1024) active_tex_vram = 1100ull * 1024;
    stats->est_peak_vram_bytes = vram_fb + active_tex_vram;
    stats->est_peak_ram_bytes = (6ull * 1024 * 1024) /* engine + GU lists + heap overhead */
                              + (8ull * 1024 * 1024) /* active cell geometry pool */
                              + (uint64_t)((double)opts->max_world_tex * (double)opts->max_world_tex * bpp_factor * mip_mult * 48.0)
                              + (4ull * 1024 * 1024) /* streaming world index + strings */
                              + (2ull * 1024 * 1024); /* audio ring buffer */

    /* Stage 6: Controls, 480x272 UI Layout & PSP EBOOT.PBP Packaging */
    fnv_emit_progress(94, "Generating 480x272 UI layout, third-person controls & EBOOT.PBP...");
    fnv_emit_stage("package", "active", "Writing PSP/GAME/FNVPSP package");
    if (profile_write_outputs(opts, stats) != 0) {
        fnv_emit_stage("package", "error", "Failed writing output package");
        return -1;
    }
    fnv_emit_stage("package", "done", "PSP/GAME/FNVPSP ready");
    fnv_emit_progress(100, "Build complete.");
    return 0;
}

/* ---------------- Synthetic valid binary fixture generator for self-tests ---------------- */

static void wr_u16(FILE *f, uint16_t v) { uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; fwrite(b, 1, 2, f); }
static void wr_u32(FILE *f, uint32_t v) {
    uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    fwrite(b, 1, 4, f);
}
static void wr_u64(FILE *f, uint64_t v) { wr_u32(f, (uint32_t)v); wr_u32(f, (uint32_t)(v >> 32)); }
static void wr_f32(FILE *f, float v) { uint32_t u; memcpy(&u, &v, 4); wr_u32(f, u); }

static void write_sub(uint8_t **buf, size_t *len, const char type[4], const void *data, uint16_t dlen) {
    *buf = (uint8_t *)realloc(*buf, *len + 6 + dlen);
    memcpy(*buf + *len, type, 4);
    (*buf)[*len + 4] = (uint8_t)(dlen & 0xFF);
    (*buf)[*len + 5] = (uint8_t)(dlen >> 8);
    if (dlen > 0) memcpy(*buf + *len + 6, data, dlen);
    *len += 6 + dlen;
}

static void write_rec(FILE *f, const char type[4], uint32_t form_id, const uint8_t *payload, uint32_t plen, int compress) {
    fwrite(type, 1, 4, f);
    if (compress) {
        uLongf clen = compressBound(plen);
        uint8_t *cbuf = (uint8_t *)malloc(clen);
        compress2(cbuf, &clen, payload, plen, 6);
        wr_u32(f, (uint32_t)(4 + clen));
        wr_u32(f, 0x00040000u); /* compressed flag */
        wr_u32(f, form_id);
        wr_u32(f, 0);
        wr_u16(f, 15);
        wr_u16(f, 0);
        wr_u32(f, plen);
        fwrite(cbuf, 1, clen, f);
        free(cbuf);
    } else {
        wr_u32(f, plen);
        wr_u32(f, 0);
        wr_u32(f, form_id);
        wr_u32(f, 0);
        wr_u16(f, 15);
        wr_u16(f, 0);
        if (plen > 0) fwrite(payload, 1, plen, f);
    }
}

static void make_synthetic_dds_dxt1(uint8_t **out_buf, size_t *out_len, uint32_t w, uint32_t h) {
    uint32_t bw = w / 4, bh = h / 4;
    size_t sz = 128 + (size_t)bw * bh * 8;
    uint8_t *b = (uint8_t *)calloc(sz, 1);
    memcpy(b, "DDS ", 4);
    b[4] = 124;
    /* flags = CAPS|HEIGHT|WIDTH|PIXELFORMAT */
    b[8] = 0x07; b[9] = 0x10;
    b[12] = (uint8_t)(h & 0xFF); b[13] = (uint8_t)((h >> 8) & 0xFF);
    b[16] = (uint8_t)(w & 0xFF); b[17] = (uint8_t)((w >> 8) & 0xFF);
    b[76] = 32;
    b[80] = 4; /* DDPF_FOURCC */
    memcpy(b + 84, "DXT1", 4);
    uint8_t *p = b + 128;
    for (uint32_t y = 0; y < bh; y++) {
        for (uint32_t x = 0; x < bw; x++) {
            /* Warm sunlit Mojave golden sand DXT1 endpoints (R~216, G~176, B~112 .. R~168, G~136, B~88) */
            uint16_t r0 = (uint16_t)(24 + ((x + y) & 5));
            uint16_t g0 = (uint16_t)(42 + ((x * 2 + y) & 7));
            uint16_t b0 = (uint16_t)(13 + (x & 3));
            uint16_t c0 = (uint16_t)((r0 << 11) | (g0 << 5) | b0);
            uint16_t c1 = (uint16_t)((20u << 11) | (34u << 5) | 11u);
            p[0] = (uint8_t)(c0 & 0xFF); p[1] = (uint8_t)(c0 >> 8);
            p[2] = (uint8_t)(c1 & 0xFF); p[3] = (uint8_t)(c1 >> 8);
            p[4] = 0xE4; p[5] = 0xE4; p[6] = 0xE4; p[7] = 0xE4;
            p += 8;
        }
    }
    *out_buf = b;
    *out_len = sz;
}

static void make_synthetic_dds_rgba(const char *path, uint32_t w, uint32_t h, int style) {
    /* Generate a detailed 256x256 uncompressed RGBA DDS texture (Mojave sand, wood, Vault 21, Raider, Securitron, Benny checkered suit) */
    size_t sz = 128 + (size_t)w * h * 4;
    uint8_t *b = (uint8_t *)calloc(sz, 1);
    if (!b) return;
    memcpy(b, "DDS ", 4);
    b[4] = 124;
    b[8] = 0x07; b[9] = 0x10;
    b[12] = (uint8_t)(h & 0xFF); b[13] = (uint8_t)((h >> 8) & 0xFF);
    b[16] = (uint8_t)(w & 0xFF); b[17] = (uint8_t)((w >> 8) & 0xFF);
    b[76] = 32;
    b[80] = 0x41; /* DDPF_RGB | DDPF_ALPHAPIXELS */
    b[88] = 32;   /* 32 bpp */
    b[92] = 0xFF; b[97] = 0xFF; b[102] = 0xFF; b[107] = 0xFF; /* R,G,B,A masks */
    uint8_t *p = b + 128;
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint8_t r = 180, g = 150, bl = 110, a = 255;
            uint32_t grain = ((x * 73u ^ y * 131u) & 15u);
            if (style == 0) { /* Weathered Saloon Wood Planks */
                int seam = (y % 32 == 0 || y % 32 == 1);
                r = (uint8_t)(seam ? 68 : 138 + grain);
                g = (uint8_t)(seam ? 46 : 96 + (grain >> 1));
                bl = (uint8_t)(seam ? 32 : 62 + (grain >> 2));
            } else if (style == 1) { /* Vault 21 Courier Blue & Gold Jumpsuit */
                int gold = (y > h / 3 && y < h / 3 + 22) || (x > w / 2 - 14 && x < w / 2 + 14 && y > h / 2 - 20 && y < h / 2 + 30);
                r = (uint8_t)(gold ? 228 - grain : 36 + grain);
                g = (uint8_t)(gold ? 182 - grain : 72 + grain);
                bl = (uint8_t)(gold ? 48 : 148 + grain);
            } else if (style == 2) { /* Powder Ganger Denim & Leather Vest */
                int strap = ((x + y) % 48 < 8) || (y > h / 2 && y < h / 2 + 18);
                r = (uint8_t)(strap ? 115 + grain : 66 + grain);
                g = (uint8_t)(strap ? 82 + (grain >> 1) : 78 + grain);
                bl = (uint8_t)(strap ? 54 : 112 + grain);
            } else if (style == 3) { /* Securitron Victor Brushed Steel + Cowboy CRT Screen */
                int screen = (x > w / 4 && x < (w * 3) / 4 && y > h / 5 && y < (h * 3) / 5);
                if (screen) {
                    int hat = (y < h / 3 && x > w / 3 && x < (w * 2) / 3);
                    r = (uint8_t)(hat ? 42 : 76 + grain);
                    g = (uint8_t)(hat ? 92 : 198 + grain);
                    bl = (uint8_t)(hat ? 54 : 112 + grain);
                } else {
                    r = (uint8_t)(122 + grain); g = (uint8_t)(128 + grain); bl = (uint8_t)(136 + grain);
                }
            } else { /* Benny's Iconic Checkered Black & White Suit */
                int chk = (((x / 16) + (y / 16)) & 1);
                r = (uint8_t)(chk ? 232 - grain : 38 + grain);
                g = (uint8_t)(chk ? 230 - grain : 38 + grain);
                bl = (uint8_t)(chk ? 226 - grain : 42 + grain);
            }
            size_t i = ((size_t)y * w + x) * 4;
            p[i + 0] = r; p[i + 1] = g; p[i + 2] = bl; p[i + 3] = a;
        }
    }
    FILE *fp = fopen(path, "wb");
    if (fp) { fwrite(b, 1, sz, fp); fclose(fp); }
    free(b);
}

static void add_box_to_nif_arrays(float *vx, float *vy, float *vz, float *nx, float *ny, float *nz,
                                  float *uu, float *vv, uint16_t *tris, uint16_t *vc, uint16_t *tc,
                                  float cx, float y0, float cz, float sx, float sy, float sz) {
    static const float face_p[6][4][3] = {
        {{-0.5f,0, 0.5f},{ 0.5f,0, 0.5f},{ 0.5f,1, 0.5f},{-0.5f,1, 0.5f}}, /* +Z */
        {{ 0.5f,0,-0.5f},{-0.5f,0,-0.5f},{-0.5f,1,-0.5f},{ 0.5f,1,-0.5f}}, /* -Z */
        {{ 0.5f,0, 0.5f},{ 0.5f,0,-0.5f},{ 0.5f,1,-0.5f},{ 0.5f,1, 0.5f}}, /* +X */
        {{-0.5f,0,-0.5f},{-0.5f,0, 0.5f},{-0.5f,1, 0.5f},{-0.5f,1,-0.5f}}, /* -X */
        {{-0.5f,1, 0.5f},{ 0.5f,1, 0.5f},{ 0.5f,1,-0.5f},{-0.5f,1,-0.5f}}, /* +Y */
        {{-0.5f,0,-0.5f},{ 0.5f,0,-0.5f},{ 0.5f,0, 0.5f},{-0.5f,0, 0.5f}}, /* -Y */
    };
    static const float face_n[6][3] = {
        {0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}
    };
    static const float fuv[4][2] = {{0,1},{1,1},{1,0},{0,0}};
    for (int f = 0; f < 6; f++) {
        uint16_t b = *vc;
        for (int k = 0; k < 4; k++) {
            uint16_t idx = (*vc)++;
            vx[idx] = cx + face_p[f][k][0] * sx;
            vy[idx] = y0 + face_p[f][k][1] * sy;
            vz[idx] = cz + face_p[f][k][2] * sz;
            nx[idx] = face_n[f][0]; ny[idx] = face_n[f][1]; nz[idx] = face_n[f][2];
            uu[idx] = fuv[k][0]; vv[idx] = fuv[k][1];
        }
        tris[(*tc) * 3 + 0] = b; tris[(*tc) * 3 + 1] = (uint16_t)(b + 1); tris[(*tc) * 3 + 2] = (uint16_t)(b + 2); (*tc)++;
        tris[(*tc) * 3 + 0] = b; tris[(*tc) * 3 + 1] = (uint16_t)(b + 2); tris[(*tc) * 3 + 2] = (uint16_t)(b + 3); (*tc)++;
    }
}

static void make_synthetic_character_nif(const char *path, const char *emb_tex, int is_securitron) {
    /* Build a proper multi-part humanoid or Securitron NIF v20.2.0.7 mesh (Y-up 0..1.75m) */
    float vx[256], vy[256], vz[256], nx[256], ny[256], nz[256], uu[256], vv[256];
    uint16_t tris[512 * 3];
    uint16_t nverts = 0, ntris = 0;
    if (is_securitron) {
        /* Mono-wheel base, central chassis screen, wide shoulders, gun arms */
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris,  0.0f, 0.00f, 0.0f, 0.34f, 0.48f, 0.42f);
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris,  0.0f, 0.48f, 0.0f, 0.68f, 0.92f, 0.48f);
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris, -0.46f, 0.85f, 0.0f, 0.24f, 0.50f, 0.28f);
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris,  0.46f, 0.85f, 0.0f, 0.24f, 0.50f, 0.28f);
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris,  0.0f, 1.40f, 0.0f, 0.22f, 0.24f, 0.22f);
    } else {
        /* Humanoid: 2 legs, torso, 2 arms, shoulders, head */
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris, -0.15f, 0.00f, 0.0f, 0.20f, 0.74f, 0.22f);
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris,  0.15f, 0.00f, 0.0f, 0.20f, 0.74f, 0.22f);
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris,  0.00f, 0.74f, 0.0f, 0.50f, 0.66f, 0.28f);
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris, -0.35f, 0.80f, 0.0f, 0.16f, 0.56f, 0.18f);
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris,  0.35f, 0.80f, 0.0f, 0.16f, 0.56f, 0.18f);
        add_box_to_nif_arrays(vx, vy, vz, nx, ny, nz, uu, vv, tris, &nverts, &ntris,  0.00f, 1.41f, 0.0f, 0.30f, 0.34f, 0.30f);
    }

    /* Authentic FNV user_ver=11 (NO Skyrim material_crc!) + Gamebryo Z-up + tangents (0x1001) */
    FILE *blk = tmpfile();
    if (!blk) return;
    wr_u32(blk, 0);
    wr_u16(blk, nverts);
    fputc(0, blk); fputc(0, blk); fputc(1, blk);
    for (uint16_t i = 0; i < nverts; i++) { wr_f32(blk, vx[i]); wr_f32(blk, -vz[i]); wr_f32(blk, vy[i]); }
    wr_u16(blk, 0x1001u); /* FNV BSVectorFlags: Has_UV (1) | Has_Tangents (0x1000) */
    fputc(1, blk);        /* has_normals */
    for (uint16_t i = 0; i < nverts; i++) { wr_f32(blk, nx[i]); wr_f32(blk, -nz[i]); wr_f32(blk, ny[i]); }
    /* Tangents + bitangents (6 floats per vertex, standard in retail Fallout: New Vegas!) */
    for (uint16_t i = 0; i < nverts * 6; i++) wr_f32(blk, 0.0f);
    wr_f32(blk, 0.0f); wr_f32(blk, 0.0f); wr_f32(blk, 0.88f); wr_f32(blk, 0.95f);
    fputc(0, blk);
    for (uint16_t i = 0; i < nverts; i++) { wr_f32(blk, uu[i]); wr_f32(blk, vv[i]); }
    wr_u16(blk, 0); wr_u32(blk, 0);
    wr_u16(blk, ntris); wr_u32(blk, (uint32_t)ntris * 3);
    fputc(1, blk);
    for (uint16_t i = 0; i < ntris * 3; i++) wr_u16(blk, tris[i]);
    long bsz = ftell(blk);
    fseek(blk, 0, SEEK_SET);
    uint8_t *bdata = (uint8_t *)malloc((size_t)bsz);
    if (fread(bdata, 1, (size_t)bsz, blk) != (size_t)bsz) { free(bdata); fclose(blk); return; }
    fclose(blk);

    FILE *f = fopen(path, "wb");
    if (!f) { free(bdata); return; }
    const char *hdr = "Gamebryo File Format, Version 20.2.0.7\n";
    fwrite(hdr, 1, strlen(hdr), f);
    wr_u32(f, 0x14020007u); fputc(1, f); wr_u32(f, 11); wr_u32(f, 1); wr_u32(f, 34);
    fputc(0, f); fputc(0, f); fputc(0, f);
    wr_u16(f, 1);
    const char *tname = "NiTriShapeData";
    wr_u32(f, (uint32_t)strlen(tname)); fwrite(tname, 1, strlen(tname), f);
    wr_u16(f, 0); wr_u32(f, (uint32_t)bsz);
    wr_u32(f, 1); wr_u32(f, (uint32_t)strlen(emb_tex));
    wr_u32(f, (uint32_t)strlen(emb_tex)); fwrite(emb_tex, 1, strlen(emb_tex), f);
    wr_u32(f, 0);
    fwrite(bdata, 1, (size_t)bsz, f);
    free(bdata);
    fclose(f);
}

static void make_synthetic_nif(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return;

    /* Build a NiTriShapeData grid mesh (6x6 = 36 verts, 50 tris) */
    FILE *blk = tmpfile();
    const uint16_t n = 6;
    const uint16_t nverts = (uint16_t)(n * n);
    const uint16_t ntris = (uint16_t)((n - 1) * (n - 1) * 2);
    wr_u32(blk, 0);        /* group_id */
    wr_u16(blk, nverts);
    fputc(0, blk); fputc(0, blk); /* keep/compress flags */
    fputc(1, blk);         /* has_vertices */
    for (uint16_t y = 0; y < n; y++) {
        for (uint16_t x = 0; x < n; x++) {
            wr_f32(blk, (float)x * 16.0f);
            wr_f32(blk, (float)y * 16.0f);
            wr_f32(blk, (float)((x + y) & 1) * 4.0f);
        }
    }
    wr_u16(blk, 1); /* bs_vector_flags: 1 UV set (FNV user_ver=11: NO material_crc!) */
    fputc(1, blk);  /* has_normals */
    for (uint16_t i = 0; i < nverts; i++) { wr_f32(blk, 0); wr_f32(blk, 0); wr_f32(blk, 1); }
    wr_f32(blk, 40); wr_f32(blk, 40); wr_f32(blk, 2); wr_f32(blk, 60); /* bounding sphere */
    fputc(0, blk);  /* has_vcolors */
    for (uint16_t y = 0; y < n; y++) {
        for (uint16_t x = 0; x < n; x++) {
            wr_f32(blk, (float)x / (n - 1));
            wr_f32(blk, (float)y / (n - 1));
        }
    }
    wr_u16(blk, 0); wr_u32(blk, 0); /* consistency, additional_data */
    wr_u16(blk, ntris);
    wr_u32(blk, (uint32_t)ntris * 3);
    fputc(1, blk); /* has_tris */
    for (uint16_t y = 0; y < n - 1; y++) {
        for (uint16_t x = 0; x < n - 1; x++) {
            uint16_t a = (uint16_t)(y * n + x);
            uint16_t b = (uint16_t)(a + 1);
            uint16_t c = (uint16_t)(a + n);
            uint16_t d = (uint16_t)(c + 1);
            wr_u16(blk, a); wr_u16(blk, b); wr_u16(blk, d);
            wr_u16(blk, a); wr_u16(blk, d); wr_u16(blk, c);
        }
    }
    long bsz = ftell(blk);
    fseek(blk, 0, SEEK_SET);
    uint8_t *bdata = (uint8_t *)malloc((size_t)bsz);
    if (fread(bdata, 1, (size_t)bsz, blk) != (size_t)bsz) { free(bdata); fclose(blk); return; }
    fclose(blk);

    const char *hdr = "Gamebryo File Format, Version 20.2.0.7\n";
    fwrite(hdr, 1, strlen(hdr), f);
    wr_u32(f, 0x14020007u);
    fputc(1, f);          /* little-endian */
    wr_u32(f, 11);        /* FNV user_version */
    wr_u32(f, 1);         /* num_blocks */
    wr_u32(f, 34);        /* FNV user_version_2 */
    fputc(0, f); fputc(0, f); fputc(0, f); /* 3 export short strings */
    wr_u16(f, 1);         /* num_types */
    const char *tname = "NiTriShapeData";
    wr_u32(f, (uint32_t)strlen(tname));
    fwrite(tname, 1, strlen(tname), f);
    wr_u16(f, 0);         /* block 0 type index */
    wr_u32(f, (uint32_t)bsz);
    /* Embed a BSShaderTextureSet diffuse path string in NIF string table */
    const char *emb_tex = "textures\\architecture\\saloon_wood.dds";
    wr_u32(f, 1); wr_u32(f, (uint32_t)strlen(emb_tex));
    wr_u32(f, (uint32_t)strlen(emb_tex));
    fwrite(emb_tex, 1, strlen(emb_tex), f);
    wr_u32(f, 0);         /* num_groups */
    fwrite(bdata, 1, (size_t)bsz, f);
    free(bdata);
    fclose(f);
}

static void make_synthetic_esm(const char *path, const char *world_name, const char *cell_name,
                               const char *quest_name, uint32_t base_id) {
    FILE *f = fopen(path, "wb");
    if (!f) return;

    uint8_t *buf = NULL; size_t len = 0;
    float hedr[3] = { 1.34f, 6.0f, base_id + 100 };
    uint8_t hbytes[12];
    memcpy(hbytes, &hedr[0], 4);
    uint32_t rc = 6; memcpy(hbytes + 4, &rc, 4);
    uint32_t next_id = base_id + 100; memcpy(hbytes + 8, &next_id, 4);
    write_sub(&buf, &len, "HEDR", hbytes, 12);
    write_rec(f, "TES4", 0, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    write_sub(&buf, &len, "EDID", world_name, (uint16_t)(strlen(world_name) + 1));
    write_sub(&buf, &len, "FULL", world_name, (uint16_t)(strlen(world_name) + 1));
    write_rec(f, "WRLD", base_id + 1, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* TXST + LTEX + Vault 21 ARMO with MO2S TXST swap + RACE Caucasian (v0.22.0 retail fixture) */
    const char *v21_tx = "armor\\vault21\\vault21suit.dds";
    write_sub(&buf, &len, "EDID", "Vault21SuitTXST", 16);
    write_sub(&buf, &len, "TX00", v21_tx, (uint16_t)(strlen(v21_tx) + 1));
    write_rec(f, "TXST", base_id + 70, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    const char *sand_tx = "landscape\\mojave_sand.dds";
    write_sub(&buf, &len, "EDID", "MojaveSandTXST", 15);
    write_sub(&buf, &len, "TX00", sand_tx, (uint16_t)(strlen(sand_tx) + 1));
    write_rec(f, "TXST", base_id + 71, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    {
        uint32_t tx_ref = base_id + 71;
        write_sub(&buf, &len, "TNAM", &tx_ref, 4);
        write_rec(f, "LTEX", base_id + 72, buf, (uint32_t)len, 0);
        free(buf); buf = NULL; len = 0;
    }

    {
        const char *m_go = "armor\\vault01\\outfit_go.nif";
        const char *m_bp = "armor\\vault01\\outfitm.nif";
        write_sub(&buf, &len, "EDID", "OutfitVault21", 14);
        write_sub(&buf, &len, "FULL", "Vault 21 Jumpsuit", 18);
        write_sub(&buf, &len, "MODL", m_go, (uint16_t)(strlen(m_go) + 1));
        write_sub(&buf, &len, "MOD2", m_bp, (uint16_t)(strlen(m_bp) + 1));
        uint8_t mo2s[4 + 4 + 11 + 8];
        uint32_t one_u = 1u, sl_u = 11u, tx_u = base_id + 70, slot_u = 0u;
        memcpy(mo2s + 0, &one_u, 4);
        memcpy(mo2s + 4, &sl_u, 4);
        memcpy(mo2s + 8, "UpperBody:0", 11);
        memcpy(mo2s + 19, &tx_u, 4);
        memcpy(mo2s + 23, &slot_u, 4);
        write_sub(&buf, &len, "MO2S", mo2s, (uint16_t)sizeof(mo2s));
        write_rec(f, "ARMO", base_id + 73, buf, (uint32_t)len, 0);
        free(buf); buf = NULL; len = 0;
    }

    {
        const char *hd = "characters\\head\\headhuman.nif";
        write_sub(&buf, &len, "EDID", "Caucasian", 10);
        write_sub(&buf, &len, "MODL", hd, (uint16_t)(strlen(hd) + 1));
        write_rec(f, "RACE", base_id + 74, buf, (uint32_t)len, 0);
        free(buf); buf = NULL; len = 0;
    }

    int32_t xclc[2] = { -17, 1 };
    write_sub(&buf, &len, "EDID", cell_name, (uint16_t)(strlen(cell_name) + 1));
    write_sub(&buf, &len, "FULL", cell_name, (uint16_t)(strlen(cell_name) + 1));
    write_sub(&buf, &len, "XCLC", xclc, 8);
    write_rec(f, "CELL", base_id + 2, buf, (uint32_t)len, 1); /* test zlib-compressed record! */
    free(buf); buf = NULL; len = 0;

    /* Exterior LAND record (VHGT + 4-quadrant BTXT -> LTEX) so land_tiles/ bakes in --self-test! */
    {
        uint8_t vhgt[4 + 33 * 33];
        memset(vhgt, 0, sizeof(vhgt));
        float h0 = 4.0f; memcpy(vhgt, &h0, 4);
        write_sub(&buf, &len, "VHGT", vhgt, (uint16_t)sizeof(vhgt));
        for (uint8_t q = 0; q < 4; q++) {
            uint8_t btxt[8]; memset(btxt, 0, sizeof(btxt));
            uint32_t lt = base_id + 72; memcpy(btxt, &lt, 4); btxt[4] = q;
            write_sub(&buf, &len, "BTXT", btxt, 8);
        }
        write_rec(f, "LAND", base_id + 75, buf, (uint32_t)len, 0);
        free(buf); buf = NULL; len = 0;
    }

    const char *npc = "DocMitchell";
    const char *npc_modl = "meshes\\characters\\courier_vault21.nif";
    write_sub(&buf, &len, "EDID", npc, (uint16_t)(strlen(npc) + 1));
    write_sub(&buf, &len, "FULL", "Doc Mitchell", 13);
    write_sub(&buf, &len, "MODL", npc_modl, (uint16_t)(strlen(npc_modl) + 1));
    write_rec(f, "NPC_", base_id + 3, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    const char *weap = "Weap9mmPistol";
    uint8_t wdata[16]; memset(wdata, 0, sizeof(wdata));
    uint32_t val = 100; memcpy(wdata, &val, 4);
    uint16_t dmg = 16; memcpy(wdata + 12, &dmg, 2);
    write_sub(&buf, &len, "EDID", weap, (uint16_t)(strlen(weap) + 1));
    write_sub(&buf, &len, "FULL", "9mm Pistol", 11);
    write_sub(&buf, &len, "DATA", wdata, sizeof(wdata));
    write_rec(f, "WEAP", base_id + 4, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    write_sub(&buf, &len, "EDID", quest_name, (uint16_t)(strlen(quest_name) + 1));
    write_sub(&buf, &len, "FULL", quest_name, (uint16_t)(strlen(quest_name) + 1));
    uint16_t stage1 = 10, stage2 = 20;
    const char *log1 = "Met Doc Mitchell in Goodsprings. The Powder Gangers are closing in.";
    const char *obj1 = "Speak with Victor or defend Goodsprings (0/3)";
    write_sub(&buf, &len, "INDX", &stage1, 2);
    write_sub(&buf, &len, "CNAM", log1, (uint16_t)(strlen(log1) + 1));
    write_sub(&buf, &len, "NNAM", obj1, (uint16_t)(strlen(obj1) + 1));
    write_sub(&buf, &len, "INDX", &stage2, 2);
    write_rec(f, "QUST", base_id + 5, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* STAT record linking FormID -> real FNV MODL path (omitting "meshes\\" just like FalloutNV.esm!) */
    const char *saloon_edid = "GoodspringsSaloon01";
    const char *saloon_modl = "Architecture\\goodsprings_saloon.nif";
    write_sub(&buf, &len, "EDID", saloon_edid, (uint16_t)(strlen(saloon_edid) + 1));
    write_sub(&buf, &len, "FULL", "Prospector Saloon", 18);
    write_sub(&buf, &len, "MODL", saloon_modl, (uint16_t)(strlen(saloon_modl) + 1));
    write_rec(f, "STAT", base_id + 10, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* DIAL topic + INFO line with CTDA Speech 25 skill check */
    uint32_t qsti = base_id + 5;
    write_sub(&buf, &len, "FULL", "Who pulled me out of that grave?", 33);
    write_sub(&buf, &len, "QSTI", &qsti, 4);
    write_rec(f, "DIAL", base_id + 30, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    const char *info_txt = "That was Victor, the local Securitron. Powder Gangers are stirring up trouble outside.";
    const char *info_prm = "Tell me about the town.";
    uint32_t doc_fid = base_id + 3;
    uint8_t ctda[24];
    memset(ctda, 0, sizeof(ctda));
    ctda[0] = (uint8_t)(FNVPSP_CTDA_OP_GE << 5); /* Speech >= 25 */
    float sreq = 25.0f; memcpy(ctda + 4, &sreq, 4);
    uint16_t func_gav = 14; memcpy(ctda + 8, &func_gav, 2);
    int32_t av_speech = 45; memcpy(ctda + 12, &av_speech, 4);
    write_sub(&buf, &len, "ANAM", &doc_fid, 4);
    write_sub(&buf, &len, "NAM1", info_txt, (uint16_t)(strlen(info_txt) + 1));
    write_sub(&buf, &len, "RNAM", info_prm, (uint16_t)(strlen(info_prm) + 1));
    write_sub(&buf, &len, "CTDA", ctda, sizeof(ctda));
    write_rec(f, "INFO", base_id + 31, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* Second INFO line using CTDA GetIsID (func=72) + Explosives 25 (av=35) skill check */
    const char *info2_txt = "Easy Pete keeps old blasting sticks buried by the schoolhouse if you know safe priming.";
    const char *info2_prm = "Ask about Easy Pete's dynamite stash.";
    uint8_t ctda_id[24]; memset(ctda_id, 0, sizeof(ctda_id));
    float one = 1.0f; memcpy(ctda_id + 4, &one, 4);
    uint16_t func_gid = 72; memcpy(ctda_id + 8, &func_gid, 2);
    memcpy(ctda_id + 12, &doc_fid, 4);
    uint8_t ctda_exp[24]; memset(ctda_exp, 0, sizeof(ctda_exp));
    ctda_exp[0] = (uint8_t)(FNVPSP_CTDA_OP_GE << 5); /* Explosives >= 25 */
    float ereq = 25.0f; memcpy(ctda_exp + 4, &ereq, 4);
    memcpy(ctda_exp + 8, &func_gav, 2);
    int32_t av_exp = 35; memcpy(ctda_exp + 12, &av_exp, 4);
    write_sub(&buf, &len, "NAM1", info2_txt, (uint16_t)(strlen(info2_txt) + 1));
    write_sub(&buf, &len, "RNAM", info2_prm, (uint16_t)(strlen(info2_prm) + 1));
    write_sub(&buf, &len, "CTDA", ctda_id, sizeof(ctda_id));
    write_sub(&buf, &len, "CTDA", ctda_exp, sizeof(ctda_exp));
    write_rec(f, "INFO", base_id + 32, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* Retail NOTE + TERM story lore records -> story_notes.pnot */
    const char *note_title = "Mojave Express Delivery Order";
    const char *note_body  = "Courier Six: deliver the Platinum Chip to New Vegas Strip. Signed Johnson Nash, Primm.";
    write_sub(&buf, &len, "EDID", "MojaveOrder06", 14);
    write_sub(&buf, &len, "FULL", note_title, (uint16_t)(strlen(note_title) + 1));
    write_sub(&buf, &len, "TNAM", note_body, (uint16_t)(strlen(note_body) + 1));
    write_rec(f, "NOTE", base_id + 50, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    const char *term_title = "Goodsprings Clinic Terminal";
    const char *term_body  = "Patient survived two 9mm cranial slugs. Issued Vault 21 jumpsuit and Pip-Boy 3000.";
    write_sub(&buf, &len, "EDID", "DocClinicTerm", 14);
    write_sub(&buf, &len, "FULL", term_title, (uint16_t)(strlen(term_title) + 1));
    write_sub(&buf, &len, "DESC", term_body, (uint16_t)(strlen(term_body) + 1));
    write_rec(f, "TERM", base_id + 51, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* Emit sample REFR (placed static) and ACHR (placed NPC) inside the cell */
    uint32_t stat_base = base_id + 10;
    float rdata[6] = { -9.5f, 0.0f, -9.0f, 0.0f, 0.08f, 0.0f };
    float scale = 1.0f;
    write_sub(&buf, &len, "NAME", &stat_base, 4);
    write_sub(&buf, &len, "XSCL", &scale, 4);
    write_sub(&buf, &len, "DATA", rdata, sizeof(rdata));
    write_rec(f, "REFR", base_id + 20, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    uint32_t npc_base = base_id + 3;
    float adata[6] = { -4.0f, 0.0f, -6.5f, 0.0f, 0.0f, 0.0f };
    write_sub(&buf, &len, "NAME", &npc_base, 4);
    write_sub(&buf, &len, "DATA", adata, sizeof(adata));
    write_rec(f, "ACHR", base_id + 21, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* Emit DOOR definition + full 28-byte XTEL teleport link into Interior CELL + XMRK Map Marker! */
    write_sub(&buf, &len, "EDID", "SaloonDoor01", 13);
    write_sub(&buf, &len, "FULL", "Goodsprings General Store", 26);
    write_rec(f, "DOOR", base_id + 40, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* Retail XMRK Map Marker -> world_markers.pmrk */
    uint32_t mrk_base = base_id + 10;
    uint16_t tnam_settle = 2;
    uint8_t  fnam_vis = 3;
    float mdata[6] = { -16384.0f, -12288.0f, 128.0f, 0.0f, 0.0f, 0.0f };
    write_sub(&buf, &len, "NAME", &mrk_base, 4);
    write_sub(&buf, &len, "XMRK", "", 0);
    write_sub(&buf, &len, "FNAM", &fnam_vis, 1);
    write_sub(&buf, &len, "FULL", "Goodsprings Schoolhouse", 24);
    write_sub(&buf, &len, "TNAM", &tnam_settle, 2);
    write_sub(&buf, &len, "DATA", mdata, sizeof(mdata));
    write_rec(f, "REFR", base_id + 65, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* Exterior XTEL Door linking to destination door REFR (base_id + 99) inside Interior CELL (base_id + 60) */
    uint32_t door_base = base_id + 40;
    uint8_t xtel[28];
    memset(xtel, 0, sizeof(xtel));
    uint32_t xtel_dest = base_id + 99;
    float dpos[3] = { 0.0f, -192.0f, 0.0f };
    memcpy(xtel + 0, &xtel_dest, 4);
    memcpy(xtel + 4, dpos, 12);
    float ddata[6] = { -6.0f, 0.0f, -6.2f, 0.0f, 0.0f, 0.0f };
    write_sub(&buf, &len, "NAME", &door_base, 4);
    write_sub(&buf, &len, "XTEL", xtel, sizeof(xtel));
    write_sub(&buf, &len, "DATA", ddata, sizeof(ddata));
    write_rec(f, "REFR", base_id + 41, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* Destination Interior CELL (base_id + 60) containing linked return door (base_id + 99) & interior prop! */
    uint8_t int_flag = 0x01;
    write_sub(&buf, &len, "EDID", "GSGeneralStoreInt", 18);
    write_sub(&buf, &len, "FULL", "Goodsprings General Store", 26);
    write_sub(&buf, &len, "DATA", &int_flag, 1);
    write_rec(f, "CELL", base_id + 60, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    uint8_t xtel_back[28];
    memset(xtel_back, 0, sizeof(xtel_back));
    uint32_t back_ref = base_id + 41;
    memcpy(xtel_back + 0, &back_ref, 4);
    float bdata[6] = { 0.0f, -256.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    write_sub(&buf, &len, "NAME", &door_base, 4);
    write_sub(&buf, &len, "XTEL", xtel_back, sizeof(xtel_back));
    write_sub(&buf, &len, "DATA", bdata, sizeof(bdata));
    write_rec(f, "REFR", base_id + 99, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    float idata[6] = { 128.0f, 64.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    write_sub(&buf, &len, "NAME", &stat_base, 4);
    write_sub(&buf, &len, "DATA", idata, sizeof(idata));
    write_rec(f, "REFR", base_id + 61, buf, (uint32_t)len, 0);
    free(buf); buf = NULL; len = 0;

    /* v0.23.0 Self-Test Records: LIGH point light + ALCH (Jet) + LVLI + CONT + placed LIGH REFR */
    {
        uint8_t ldata[24]; memset(ldata, 0, sizeof(ldata));
        uint32_t tneg = 0xFFFFFFFFu, rad = 560u, lfl = 0x0008u;
        float falloff = 1.0f, fov = 90.0f, fade = 1.0f;
        memcpy(ldata + 0, &tneg, 4); memcpy(ldata + 4, &rad, 4);
        ldata[8] = 255; ldata[9] = 180; ldata[10] = 96; ldata[11] = 0;
        memcpy(ldata + 12, &lfl, 4); memcpy(ldata + 16, &falloff, 4); memcpy(ldata + 20, &fov, 4);
        write_sub(&buf, &len, "EDID", "GoodspringsLamp01", 18);
        write_sub(&buf, &len, "DATA", ldata, sizeof(ldata));
        write_sub(&buf, &len, "FNAM", &fade, 4);
        write_rec(f, "LIGH", base_id + 80, buf, (uint32_t)len, 0);
        free(buf); buf = NULL; len = 0;

        uint32_t lbase = base_id + 80;
        float lp[6] = { 140.0f, -140.0f, 175.0f, 0.0f, 0.0f, 0.0f };
        write_sub(&buf, &len, "NAME", &lbase, 4);
        write_sub(&buf, &len, "DATA", lp, sizeof(lp));
        write_rec(f, "REFR", base_id + 81, buf, (uint32_t)len, 0);
        free(buf); buf = NULL; len = 0;

        float jwt = 0.1f; uint8_t enit[20]; memset(enit, 0, sizeof(enit));
        int32_t jval = 20; memcpy(enit, &jval, 4);
        write_sub(&buf, &len, "EDID", "ChemJet", 8);
        write_sub(&buf, &len, "FULL", "Jet", 4);
        write_sub(&buf, &len, "DATA", &jwt, 4);
        write_sub(&buf, &len, "ENIT", enit, sizeof(enit));
        write_rec(f, "ALCH", base_id + 82, buf, (uint32_t)len, 0);
        free(buf); buf = NULL; len = 0;

        uint8_t cn = 0u, fl = 3u; uint8_t lvlo[12]; memset(lvlo, 0, sizeof(lvlo));
        uint16_t llvl = 1, lcnt = 2; uint32_t litem = base_id + 82;
        memcpy(lvlo + 0, &llvl, 2); memcpy(lvlo + 4, &litem, 4); memcpy(lvlo + 8, &lcnt, 2);
        write_sub(&buf, &len, "EDID", "LootChemStash", 14);
        write_sub(&buf, &len, "LVLD", &cn, 1);
        write_sub(&buf, &len, "LVLF", &fl, 1);
        write_sub(&buf, &len, "LVLO", lvlo, sizeof(lvlo));
        write_rec(f, "LVLI", base_id + 83, buf, (uint32_t)len, 0);
        free(buf); buf = NULL; len = 0;

        uint8_t cnto[8]; uint32_t cfid = base_id + 83; int32_t ccnt = 1;
        memcpy(cnto, &cfid, 4); memcpy(cnto + 4, &ccnt, 4);
        write_sub(&buf, &len, "EDID", "DocChemCrate", 13);
        write_sub(&buf, &len, "FULL", "Medical Footlocker", 19);
        write_sub(&buf, &len, "CNTO", cnto, sizeof(cnto));
        write_rec(f, "CONT", base_id + 84, buf, (uint32_t)len, 0);
        free(buf); buf = NULL; len = 0;
    }
    fclose(f);
}

static void make_synthetic_bsa(const char *path, const uint8_t *dds, size_t dds_len) {
    /* Valid BSA v104 archive with 1 zlib-compressed DXT1 DDS texture inside textures/landscape/ */
    const char *dir = "textures/landscape";
    const char *fname = "mojave_sand.dds";
    uint8_t dlen = (uint8_t)(strlen(dir) + 1);
    uint32_t flen = (uint32_t)(strlen(fname) + 1);

    uLongf clen = compressBound((uLong)dds_len);
    uint8_t *cbuf = (uint8_t *)malloc(clen);
    compress2(cbuf, &clen, dds, (uLong)dds_len, 6);
    uint32_t payload_sz = (uint32_t)(4 + clen);
    uint32_t data_offset = 36 + 16 + (1 + dlen) + 16 + flen;

    FILE *f = fopen(path, "wb");
    if (!f) { free(cbuf); return; }
    fwrite("BSA\0", 1, 4, f);
    wr_u32(f, 104);
    wr_u32(f, 36);
    wr_u32(f, 0x0007u); /* dir names | file names | default compressed */
    wr_u32(f, 1);       /* folder count */
    wr_u32(f, 1);       /* file count */
    wr_u32(f, dlen);    /* total folder name len */
    wr_u32(f, flen);    /* total file name len */
    wr_u32(f, 0x0002u); /* textures flag */

    /* Folder record (16 bytes) */
    wr_u64(f, 0x1122334455667788ull);
    wr_u32(f, 1);
    wr_u32(f, 36 + 16 + flen);

    /* Folder name block + file record */
    fputc(dlen, f);
    fwrite(dir, 1, dlen, f);
    wr_u64(f, 0x8877665544332211ull);
    wr_u32(f, payload_sz);
    wr_u32(f, data_offset);

    /* File name block */
    fwrite(fname, 1, flen, f);

    /* Compressed file payload (orig_size + zlib bytes) */
    wr_u32(f, (uint32_t)dds_len);
    fwrite(cbuf, 1, clen, f);
    free(cbuf);
    fclose(f);
}

int pipeline_generate_selftest_fixture(const char *out_data_dir) {
    if (fs_mkdir_p(out_data_dir) != 0) return -1;
    char meshes_dir[1280], gs_dir[1280], armor_dir[1280], chars_dir[1280];
    char tex_arch[1280], tex_char[1280], tex_v21[1280], tex_ui[1280], bsa_path[1280], nif_path[1280], tp[1280];
    snprintf(meshes_dir, sizeof(meshes_dir), "%.1200s/meshes/architecture", out_data_dir);
    snprintf(gs_dir,     sizeof(gs_dir),     "%.1200s/meshes/architecture/goodsprings", out_data_dir);
    snprintf(armor_dir,  sizeof(armor_dir),  "%.1200s/meshes/armor/vault01", out_data_dir);
    snprintf(chars_dir,  sizeof(chars_dir),  "%.1200s/meshes/characters", out_data_dir);
    snprintf(tex_arch,   sizeof(tex_arch),   "%.1200s/textures/architecture", out_data_dir);
    snprintf(tex_char,   sizeof(tex_char),   "%.1200s/textures/characters", out_data_dir);
    snprintf(tex_v21,    sizeof(tex_v21),    "%.1200s/textures/armor/vault21", out_data_dir);
    snprintf(tex_ui,     sizeof(tex_ui),     "%.1200s/textures/interface", out_data_dir);
    fs_mkdir_p(meshes_dir);
    fs_mkdir_p(gs_dir);
    fs_mkdir_p(armor_dir);
    fs_mkdir_p(chars_dir);
    fs_mkdir_p(tex_arch);
    fs_mkdir_p(tex_char);
    fs_mkdir_p(tex_v21);
    fs_mkdir_p(tex_ui);

    uint8_t *dds = NULL; size_t dds_len = 0;
    make_synthetic_dds_dxt1(&dds, &dds_len, 256, 256);
    snprintf(bsa_path, sizeof(bsa_path), "%.1200s/Fallout - Textures.bsa", out_data_dir);
    make_synthetic_bsa(bsa_path, dds, dds_len);
    free(dds);

    /* Generate rich 256x256 character, Vault 21 TXST, world & interface UI DDS textures */
    snprintf(tp, sizeof(tp), "%.1200s/saloon_wood.dds", tex_arch);        make_synthetic_dds_rgba(tp, 256, 256, 0);
    snprintf(tp, sizeof(tp), "%.1200s/saloon_wood_n.dds", tex_arch);      make_synthetic_dds_rgba(tp, 256, 256, 0);
    snprintf(tp, sizeof(tp), "%.1200s/courier_vault21.dds", tex_char);    make_synthetic_dds_rgba(tp, 256, 256, 1);
    snprintf(tp, sizeof(tp), "%.1200s/vault21suit.dds", tex_v21);         make_synthetic_dds_rgba(tp, 256, 256, 1);
    snprintf(tp, sizeof(tp), "%.1200s/raider_ganger.dds", tex_char);      make_synthetic_dds_rgba(tp, 256, 256, 2);
    snprintf(tp, sizeof(tp), "%.1200s/securitron_victor.dds", tex_char);  make_synthetic_dds_rgba(tp, 256, 256, 3);
    snprintf(tp, sizeof(tp), "%.1200s/benny_suit.dds", tex_char);         make_synthetic_dds_rgba(tp, 256, 256, 4);
    snprintf(tp, sizeof(tp), "%.1200s/hud_main.dds", tex_ui);             make_synthetic_dds_rgba(tp, 128, 128, 1);
    snprintf(tp, sizeof(tp), "%.1200s/title_bg.dds", tex_ui);             make_synthetic_dds_rgba(tp, 256, 256, 0);
    snprintf(tp, sizeof(tp), "%.1200s/pipboy_frame.dds", tex_ui);         make_synthetic_dds_rgba(tp, 256, 256, 3);
    snprintf(tp, sizeof(tp), "%.1200s/vaultboy_limbs.dds", tex_ui);       make_synthetic_dds_rgba(tp, 64, 128, 1);
    snprintf(tp, sizeof(tp), "%.1200s/loading_screen01.dds", tex_ui);     make_synthetic_dds_rgba(tp, 256, 256, 2);

    /* Architecture, Interior Kit Shell & Character NIF v20.2.0.7 models */
    snprintf(nif_path, sizeof(nif_path), "%.1200s/goodsprings_saloon.nif", meshes_dir);
    make_synthetic_nif(nif_path);
    snprintf(nif_path, sizeof(nif_path), "%.1200s/gs_house_int_room01.nif", gs_dir);
    make_synthetic_nif(nif_path);
    snprintf(nif_path, sizeof(nif_path), "%.1200s/outfitm.nif", armor_dir);
    make_synthetic_character_nif(nif_path, "textures\\characters\\courier_vault21.dds", 0);
    snprintf(nif_path, sizeof(nif_path), "%s/courier_vault21.nif", chars_dir);
    make_synthetic_character_nif(nif_path, "textures\\characters\\courier_vault21.dds", 0);
    snprintf(nif_path, sizeof(nif_path), "%s/raider_ganger.nif", chars_dir);
    make_synthetic_character_nif(nif_path, "textures\\characters\\raider_ganger.dds", 0);
    snprintf(nif_path, sizeof(nif_path), "%s/securitron_victor.nif", chars_dir);
    make_synthetic_character_nif(nif_path, "textures\\characters\\securitron_victor.dds", 1);
    snprintf(nif_path, sizeof(nif_path), "%s/benny_suit.nif", chars_dir);
    make_synthetic_character_nif(nif_path, "textures\\characters\\benny_suit.dds", 0);
    char head_dir[1280], lod_dir[1280];
    snprintf(head_dir, sizeof(head_dir), "%s/head", chars_dir);
    fs_mkdir_p(head_dir);
    snprintf(nif_path, sizeof(nif_path), "%s/headhuman.nif", head_dir);
    make_synthetic_character_nif(nif_path, "textures\\characters\\courier_vault21.dds", 0);

    /* v0.23.0 Self-Test: 72+ char retail WastelandNV distant landscape LOD mesh */
    snprintf(lod_dir, sizeof(lod_dir), "%.1150s/meshes/landscape/lod/wastelandnv/blocks", out_data_dir);
    fs_mkdir_p(lod_dir);
    snprintf(nif_path, sizeof(nif_path), "%.1200s/wastelandnv.level4.x-16.y-16.nif", lod_dir);
    make_synthetic_nif(nif_path);

    char kf_path[1280];
    snprintf(kf_path, sizeof(kf_path), "%s/forward_walk.kf", chars_dir);
    FILE *kfp = fopen(kf_path, "wb");
    if (kfp) {
        /* Build a genuine binary NIF v20.2.0.7 .kf file with 6 real NiTransformData blocks */
        const char *hdr = "Gamebryo File Format, Version 20.2.0.7\n";
        fwrite(hdr, 1, strlen(hdr), kfp);
        wr_u32(kfp, 0x14020007u);
        fputc(1, kfp);
        wr_u32(kfp, 11);
        wr_u32(kfp, 6); /* 6 NiTransformData blocks (pelvis, torso, head, l_leg, r_leg, r_arm) */
        wr_u32(kfp, 34);
        fputc(0, kfp); fputc(0, kfp); fputc(0, kfp);
        wr_u16(kfp, 1);
        const char *tn = "NiTransformData";
        wr_u32(kfp, (uint32_t)strlen(tn));
        fwrite(tn, 1, strlen(tn), kfp);
        for (int b = 0; b < 6; b++) wr_u16(kfp, 0);
        /* Each block: 4 rot keys (8 + 4*20 = 88B) + 4 trans keys (8 + 4*16 = 72B) = 160 bytes */
        for (int b = 0; b < 6; b++) wr_u32(kfp, 160);
        const char *sname = "Forward";
        wr_u32(kfp, 1); wr_u32(kfp, (uint32_t)strlen(sname));
        wr_u32(kfp, (uint32_t)strlen(sname)); fwrite(sname, 1, strlen(sname), kfp);
        wr_u32(kfp, 0); /* num_groups */
        const float pitch_amps[6] = { 0.0f, 0.08f, 0.0f, 0.62f, -0.62f, 0.22f };
        const float y_amps[6]     = { 0.06f, 0.0f, 0.03f, 0.0f, 0.0f, 0.0f };
        for (int b = 0; b < 6; b++) {
            wr_u32(kfp, 4); wr_u32(kfp, 1); /* 4 linear quaternion keys */
            for (int k = 0; k < 4; k++) {
                float ph = (float)k * 1.5707963f;
                float rx = sinf(ph) * pitch_amps[b];
                float qw = cosf(rx * 0.5f), qx = sinf(rx * 0.5f);
                wr_f32(kfp, (float)k * 0.25f);
                wr_f32(kfp, qw); wr_f32(kfp, qx); wr_f32(kfp, 0.0f); wr_f32(kfp, 0.0f);
            }
            wr_u32(kfp, 4); wr_u32(kfp, 1); /* 4 linear translation keys */
            for (int k = 0; k < 4; k++) {
                float ph = (float)k * 1.5707963f;
                wr_f32(kfp, (float)k * 0.25f);
                wr_f32(kfp, 0.0f); wr_f32(kfp, fabsf(sinf(ph)) * y_amps[b]); wr_f32(kfp, 0.0f);
            }
        }
        fclose(kfp);
    }

    char p[1280];
    snprintf(p, sizeof(p), "%s/FalloutNV.esm", out_data_dir);
    make_synthetic_esm(p, "Mojave Wasteland", "Goodsprings", "Ain't That a Kick in the Head", 0x00001000u);
    snprintf(p, sizeof(p), "%s/DeadMoney.esm", out_data_dir);
    make_synthetic_esm(p, "Sierra Madre", "Villa Piazza", "Find the Sierra Madre", 0x01001000u);
    snprintf(p, sizeof(p), "%s/HonestHearts.esm", out_data_dir);
    make_synthetic_esm(p, "Zion Canyon", "Sorrows Camp", "Happy Trails Expedition", 0x02001000u);
    snprintf(p, sizeof(p), "%s/OldWorldBlues.esm", out_data_dir);
    make_synthetic_esm(p, "Big MT", "The Think Tank", "Midnight Science Fiction Feature!", 0x03001000u);
    snprintf(p, sizeof(p), "%s/LonesomeRoad.esm", out_data_dir);
    make_synthetic_esm(p, "The Divide", "Hopeville Silo", "The Reunion", 0x04001000u);
    snprintf(p, sizeof(p), "%s/GunRunnersArsenal.esm", out_data_dir);
    make_synthetic_esm(p, "Mojave Arsenal", "Gun Runners Kiosk", "GRA Challenges", 0x05001000u);

    /* Generate valid synthetic MPEG-1 Layer III 44.1 kHz MP3 music, 6 radio stations & exact INFO FormID voice fixtures */
    static const char *const kAudFix[] = {
        "music/special/mus_maintitle.mp3",
        "music/base/mus_explore_mojave.mp3",
        "music/battle/mus_combat_mojave.mp3",
        "music/dungeon/mus_vault_interior.mp3",
        "music/dlc01/mus_sierramadre_villa.mp3",
        "music/dlc02/mus_zion_canyon.mp3",
        "music/dlc03/mus_bigmt_thinktank.mp3",
        "music/dlc04/mus_divide_hopeville.mp3",
        "music/special/mus_ending_outro.mp3",
        "sound/songs/radionv/mus_rnv_bigiron.mp3",
        "sound/songs/mojave/mus_moj_lonestar.mp3",
        "sound/songs/mysterious/mus_myst_slowsax.mp3",
        "sound/songs/sierramadre/mus_dm_beginagain.mp3",
        "sound/voice/falloutnv.esm/maleuniquedocmitchell/cg01_greeting_0000101f_1.mp3",
        "sound/voice/falloutnv.esm/maleuniquemrnewvegas/rnv_intro_00001090_1.mp3",
        "sound/voice/falloutnv.esm/blackmountain/tabitha_bmr_00001091_1.mp3",
        "sound/voice/falloutnv.esm/maleuniquecaesar/fort_caesar_00001092_1.mp3",
        "sound/voice/falloutnv.esm/maleuniquevulpes/nipton_vulpes_00001093_1.mp3",
        "sound/voice/honesthearts.esm/maleuniquejoshuagraham/zion_joshua_02001094_1.mp3",
        "sound/voice/oldworldblues.esm/maleuniquedrmobius/bigmt_mobius_03001095_1.mp3",
        "sound/voice/lonesomeroad.esm/maleuniqueulysses/divide_ulysses_04001096_1.mp3"
    };
    uint8_t mp3_frame[417];
    memset(mp3_frame, 0, sizeof(mp3_frame));
    mp3_frame[0] = 0xFFu; mp3_frame[1] = 0xFBu; mp3_frame[2] = 0x90u; mp3_frame[3] = 0x00u; /* MPEG-1 L3 128k 44.1kHz stereo */
    for (size_t ai = 0; ai < sizeof(kAudFix) / sizeof(kAudFix[0]); ai++) {
        char fp_out[1536], parent[1536];
        snprintf(fp_out, sizeof(fp_out), "%s/%s", out_data_dir, kAudFix[ai]);
        snprintf(parent, sizeof(parent), "%s", fp_out);
        char *sl = strrchr(parent, '/');
        if (sl) { *sl = '\0'; fs_mkdir_p(parent); }
        FILE *af = fopen(fp_out, "wb");
        if (af) {
            fwrite(mp3_frame, 1, sizeof(mp3_frame), af);
            fwrite(mp3_frame, 1, sizeof(mp3_frame), af);
            fclose(af);
        }
    }

    fnv_emit_log("Generated synthetic FNV + 5 DLC fixture in %s", out_data_dir);
    return 0;
}

static void print_usage(void) {
    printf("fnv-pipeline v%d.%d.%d — Fallout: New Vegas PSP Asset Pipeline\n",
           FNVPSP_VERSION_MAJOR, FNVPSP_VERSION_MINOR, FNVPSP_VERSION_PATCH);
    printf("Commands:\n");
    printf("  scan --data <dir>\n");
    printf("  bsa-list <archive.bsa>\n");
    printf("  convert-dds <in.dds> <out.ptex> [--max-dim 128] [--fmt 0|1|2|3] [--no-swizzle]\n");
    printf("  convert-nif <in.nif> <out.pmdl> [--keep-pct 45]\n");
    printf("  parse-esm <out_dir> <plugin1.esm> [plugin2.esm ...]\n");
    printf("  selftest-fixture --out <dir>\n");
    printf("  build --data <dir> --out <dir> [options]\n");
}

int main(int argc, char **argv) {
    if (argc < 2) { print_usage(); return 1; }
    const char *cmd = argv[1];

    if (strcmp(cmd, "scan") == 0) {
        const char *data = ".";
        for (int i = 2; i + 1 < argc; i++) {
            if (strcmp(argv[i], "--data") == 0) data = argv[++i];
        }
        return pipeline_scan_data_dir(data, 1);
    }

    if (strcmp(cmd, "bsa-list") == 0 && argc >= 3) {
        BsaSummary s;
        memset(&s, 0, sizeof(s));
        int rc = bsa_list_archive(argv[2], &s, 1);
        fprintf(stderr, "BSA v%u: %u folders, %u files\n", s.version, s.folder_count, s.file_count);
        return rc;
    }

    if (strcmp(cmd, "convert-dds") == 0 && argc >= 4) {
        int max_dim = 128, fmt = FNVPSP_PSM_4444, swiz = 1;
        for (int i = 4; i < argc; i++) {
            if (strcmp(argv[i], "--max-dim") == 0 && i + 1 < argc) max_dim = atoi(argv[++i]);
            else if (strcmp(argv[i], "--fmt") == 0 && i + 1 < argc) fmt = atoi(argv[++i]);
            else if (strcmp(argv[i], "--no-swizzle") == 0) swiz = 0;
        }
        TexConvertStats ts;
        if (tex_convert_dds_to_ptex(argv[2], argv[3], max_dim, fmt, swiz, 0, &ts) != 0) return 1;
        printf("PTEX %ux%u -> %ux%u (%u bytes, swizzle=%d)\n",
               ts.src_w, ts.src_h, ts.dst_w, ts.dst_h, ts.dst_bytes, swiz);
        return 0;
    }

    if (strcmp(cmd, "convert-nif") == 0 && argc >= 4) {
        int keep = 45;
        for (int i = 4; i < argc; i++) {
            if (strcmp(argv[i], "--keep-pct") == 0 && i + 1 < argc) keep = atoi(argv[++i]);
        }
        NifConvertStats ns;
        int rc = nif_convert_to_pmdl(argv[2], argv[3], keep, &ns);
        printf("NIF v0x%08x: %u shapes, %u->%u tris, %u->%u verts (skin=%u havok=%u)\n",
               ns.version, ns.shapes_found, ns.src_triangles, ns.dst_triangles,
               ns.src_vertices, ns.dst_vertices, ns.has_skinning, ns.has_havok);
        return (rc == 0) ? 0 : 1;
    }

    if (strcmp(cmd, "parse-esm") == 0 && argc >= 4) {
        PipelineStats st;
        memset(&st, 0, sizeof(st));
        return esm_build_index((const char * const *)&argv[3], (size_t)(argc - 3), argv[2], &st);
    }

    if (strcmp(cmd, "selftest-fixture") == 0) {
        const char *out = "./selftest_data";
        for (int i = 2; i + 1 < argc; i++) {
            if (strcmp(argv[i], "--out") == 0 || strcmp(argv[i], "--output") == 0) out = argv[++i];
        }
        return pipeline_generate_selftest_fixture(out);
    }

    if (strcmp(cmd, "--self-test") == 0 || strcmp(cmd, "self-test") == 0) {
        const char *out = "./selftest_out";
        for (int i = 2; i + 1 < argc; i++) {
            if (strcmp(argv[i], "--out") == 0 || strcmp(argv[i], "--output") == 0) out = argv[++i];
        }
        if (fs_mkdir_p(out) != 0) {
            fprintf(stderr, "self-test: cannot create output directory %s\n", out);
            return 1;
        }
        char src_dir[1536];
        snprintf(src_dir, sizeof(src_dir), "%.1450s/.selftest_src", out);
        if (pipeline_generate_selftest_fixture(src_dir) != 0) {
            fprintf(stderr, "self-test: failed generating fixture in %s\n", src_dir);
            return 1;
        }
        PipelineOptions opts;
        fnv_default_options(&opts);
        opts.enable_audio_transcode = 0; /* Keep self-test fast & offline-deterministic */
        snprintf(opts.data_dir, sizeof(opts.data_dir), "%.1020s", src_dir);
        snprintf(opts.output_dir, sizeof(opts.output_dir), "%.1020s", out);
        PipelineStats st;
        int rc = pipeline_run_build(&opts, &st);
        printf("[SELFTEST] rc=%d tex=%u nif=%u esm=%u cells=%u land=%u\n",
               rc, st.tex_converted, st.nif_converted, st.esm_parsed, st.cells, st.land_cells);
        return (rc == 0) ? 0 : 1;
    }

    if (strcmp(cmd, "build") == 0) {
        signal(SIGTERM, handle_cancel_signal);
        signal(SIGINT, handle_cancel_signal);
        PipelineOptions opts;
        fnv_default_options(&opts);
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "--data") == 0 && i + 1 < argc) snprintf(opts.data_dir, sizeof(opts.data_dir), "%s", argv[++i]);
            else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) snprintf(opts.output_dir, sizeof(opts.output_dir), "%s", argv[++i]);
            else if (strcmp(argv[i], "--eboot") == 0 && i + 1 < argc) snprintf(opts.eboot_path, sizeof(opts.eboot_path), "%s", argv[++i]);
            else if (strcmp(argv[i], "--psp-model") == 0 && i + 1 < argc) opts.psp_model = atoi(argv[++i]);
            else if (strcmp(argv[i], "--max-world-tex") == 0 && i + 1 < argc) opts.max_world_tex = atoi(argv[++i]);
            else if (strcmp(argv[i], "--max-char-tex") == 0 && i + 1 < argc) opts.max_char_tex = atoi(argv[++i]);
            else if (strcmp(argv[i], "--max-ui-tex") == 0 && i + 1 < argc) opts.max_ui_tex = atoi(argv[++i]);
            else if (strcmp(argv[i], "--tex-fmt") == 0 && i + 1 < argc) opts.tex_format = atoi(argv[++i]);
            else if (strcmp(argv[i], "--no-swizzle") == 0) opts.swizzle_textures = 0;
            else if (strcmp(argv[i], "--no-mipmaps") == 0) opts.enable_mipmaps = 0;
            else if (strcmp(argv[i], "--no-sharpen") == 0) opts.enable_sharpen = 0;
            else if (strcmp(argv[i], "--keep-non-diffuse") == 0) opts.skip_non_diffuse = 0;
            else if (strcmp(argv[i], "--decimation-pct") == 0 && i + 1 < argc) opts.decimation_pct = atoi(argv[++i]);
            else if (strcmp(argv[i], "--bsa-limit") == 0 && i + 1 < argc) opts.extract_bsa_limit = atoi(argv[++i]);
            else if (strcmp(argv[i], "--no-dlc") == 0) opts.include_dlc = 0;
            else if (strcmp(argv[i], "--preset") == 0 && i + 1 < argc) opts.control_preset = atoi(argv[++i]);
            else if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) opts.hud_theme = atoi(argv[++i]);
            else if (strcmp(argv[i], "--aim-assist") == 0 && i + 1 < argc) opts.aim_assist = atoi(argv[++i]);
            else if (strcmp(argv[i], "--sens") == 0 && i + 1 < argc) opts.camera_sens = (float)atof(argv[++i]);
            else if (strcmp(argv[i], "--invert-y") == 0) opts.invert_y = 1;
            else if (strcmp(argv[i], "--no-audio") == 0) opts.enable_audio_transcode = 0;
            else if (strcmp(argv[i], "--audio-rate") == 0 && i + 1 < argc) opts.audio_sample_rate = atoi(argv[++i]);
            else if (strcmp(argv[i], "--audio-bitrate") == 0 && i + 1 < argc) opts.audio_bitrate_kbps = atoi(argv[++i]);
            else if (strcmp(argv[i], "--audio-limit") == 0 && i + 1 < argc) opts.audio_limit = atoi(argv[++i]);
        }
        if (!opts.data_dir[0] || !opts.output_dir[0]) {
            fprintf(stderr, "build requires --data and --out\n");
            return 1;
        }
        PipelineStats st;
        int rc = pipeline_run_build(&opts, &st);
        printf("[SUMMARY] tex=%u nif=%u esm=%u cells=%u quests=%u npcs=%u vram=%llu ram=%llu\n",
               st.tex_converted, st.nif_converted, st.esm_parsed, st.cells, st.quests, st.npcs,
               (unsigned long long)st.est_peak_vram_bytes,
               (unsigned long long)st.est_peak_ram_bytes);
        return rc;
    }

    print_usage();
    return 1;
}
