#define _DARWIN_C_SOURCE
#include "pipeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#define AUDIO_PER_FILE_TIMEOUT_MS 15000
#define AUDIO_MAX_WORKERS         8

static int has_ffmpeg(void) {
    return (fs_file_exists("/opt/homebrew/bin/ffmpeg") ||
            fs_file_exists("/usr/local/bin/ffmpeg") ||
            fs_file_exists("/usr/bin/ffmpeg"));
}

static const char *ffmpeg_bin(void) {
    if (fs_file_exists("/opt/homebrew/bin/ffmpeg")) return "/opt/homebrew/bin/ffmpeg";
    if (fs_file_exists("/usr/local/bin/ffmpeg")) return "/usr/local/bin/ffmpeg";
    return "/usr/bin/ffmpeg";
}

typedef struct AudioJob {
    char *src_path;
    char *dst_mp3;
    int   skip_transcode; /* 1 = .xwm or already up-to-date */
    int   is_xwm;
} AudioJob;

typedef struct AudioJobList {
    AudioJob *items;
    size_t    count;
    size_t    cap;
} AudioJobList;

static void job_list_push(AudioJobList *list, const char *src, const char *dst, int skip, int is_xwm) {
    if (list->count == list->cap) {
        size_t nc = list->cap ? list->cap * 2 : 256;
        AudioJob *ni = (AudioJob *)realloc(list->items, nc * sizeof(AudioJob));
        if (!ni) return;
        list->items = ni;
        list->cap = nc;
    }
    AudioJob *j = &list->items[list->count++];
    j->src_path = strdup(src);
    j->dst_mp3 = dst ? strdup(dst) : NULL;
    j->skip_transcode = skip;
    j->is_xwm = is_xwm;
}

static void job_list_free(AudioJobList *list) {
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i].src_path);
        free(list->items[i].dst_mp3);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)(ts.tv_nsec / 1000000ull);
}

static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

static void collect_audio_dir(const char *src_dir, const char *dst_dir,
                              int use_ffmpeg, int audio_limit,
                              uint64_t *last_scan_ms,
                              AudioJobList *jobs, PipelineStats *stats) {
    if (fnv_is_cancelled()) return;
    if (audio_limit > 0 && jobs->count >= (size_t)audio_limit) return;

    DIR *d = opendir(src_dir);
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (fnv_is_cancelled()) break;
        if (audio_limit > 0 && jobs->count >= (size_t)audio_limit) break;
        if (ent->d_name[0] == '.') continue;

        char spath[2048], dpath[2048];
        snprintf(spath, sizeof(spath), "%s/%s", src_dir, ent->d_name);
        snprintf(dpath, sizeof(dpath), "%s/%s", dst_dir, ent->d_name);

        struct stat st;
        /* Use lstat so symlinks can never cause infinite recursion */
        if (lstat(spath, &st) != 0) continue;
        if (S_ISLNK(st.st_mode)) continue;

        if (S_ISDIR(st.st_mode)) {
            collect_audio_dir(spath, dpath, use_ffmpeg, audio_limit, last_scan_ms, jobs, stats);
        } else if (S_ISREG(st.st_mode)) {
            int is_xwm = fs_str_ends_with_ci(ent->d_name, ".xwm");
            int is_audio = is_xwm ||
                           fs_str_ends_with_ci(ent->d_name, ".wav") ||
                           fs_str_ends_with_ci(ent->d_name, ".mp3") ||
                           fs_str_ends_with_ci(ent->d_name, ".ogg");
            if (!is_audio) continue;

            stats->audio_found++;
            uint64_t t = now_ms();
            if (t - *last_scan_ms >= 300) {
                *last_scan_ms = t;
                char msg[128];
                snprintf(msg, sizeof(msg), "Cataloged %u audio files...", stats->audio_found);
                fnv_emit_stage("audio", "active", msg);
                fnv_emit_progress(84, msg);
            }

            if (!use_ffmpeg || is_xwm) {
                job_list_push(jobs, spath, NULL, 1, is_xwm);
                continue;
            }

            char out_mp3[2048];
            snprintf(out_mp3, sizeof(out_mp3), "%s", dpath);
            char *dot = strrchr(out_mp3, '.');
            if (dot) snprintf(dot, sizeof(out_mp3) - (size_t)(dot - out_mp3), ".mp3");

            struct stat dst_st;
            if (stat(out_mp3, &dst_st) == 0 && S_ISREG(dst_st.st_mode) &&
                dst_st.st_size > 0 && dst_st.st_mtime >= st.st_mtime) {
                job_list_push(jobs, spath, out_mp3, 1, 0);
            } else {
                job_list_push(jobs, spath, out_mp3, 0, 0);
            }
        }
    }
    closedir(d);
}

/*
 * Run ffmpeg safely without a shell via posix_spawn:
 *  - -nostdin + /dev/null on stdin/stdout/stderr (prevents hanging in GUI subprocesses)
 *  - -threads 1 so our worker pool scales cleanly across Apple Silicon cores
 *  - 15s watchdog timeout + SIGKILL on cancel so corrupt files can never wedge the build
 */
static int spawn_ffmpeg_one(const char *ff_path,
                            const char *src_path,
                            const char *dst_mp3,
                            const char *rate_str,
                            const char *br_str,
                            int *out_timed_out) {
    *out_timed_out = 0;

    char parent[2048];
    snprintf(parent, sizeof(parent), "%s", dst_mp3);
    char *slash = strrchr(parent, '/');
    if (slash) {
        *slash = '\0';
        fs_mkdir_p(parent);
    }

    char *argv[] = {
        (char *)ff_path,
        "-nostdin",
        "-y",
        "-loglevel", "error",
        "-threads", "1",
        "-i", (char *)src_path,
        "-vn",
        "-ac", "1",
        "-ar", (char *)rate_str,
        "-b:a", (char *)br_str,
        "-f", "mp3",
        (char *)dst_mp3,
        NULL
    };

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

    pid_t pid = -1;
    int sp = posix_spawn(&pid, ff_path, &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (sp != 0 || pid <= 0) {
        return -1;
    }

    uint64_t start = now_ms();
    int status = 0;
    for (;;) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) {
            if (WIFEXITED(status) && WEXITSTATUS(status) == 0 && fs_file_size(dst_mp3) > 0) {
                return 0;
            }
            unlink(dst_mp3);
            return -1;
        }
        if (w < 0 && errno != EINTR) {
            unlink(dst_mp3);
            return -1;
        }
        if (fnv_is_cancelled()) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            unlink(dst_mp3);
            return -1;
        }
        if (now_ms() - start >= AUDIO_PER_FILE_TIMEOUT_MS) {
            *out_timed_out = 1;
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            unlink(dst_mp3);
            return -1;
        }
        sleep_ms(10);
    }
}

typedef struct AudioPoolCtx {
    AudioJobList    *jobs;
    const char      *ff_path;
    char             rate_str[16];
    char             br_str[16];
    pthread_mutex_t  mu;
    size_t           next_idx;
    size_t           done_count;
    uint32_t         converted;
    uint32_t         skipped;
    uint32_t         failed;
    uint64_t         dst_bytes;
    uint64_t         last_emit_ms;
    uint32_t         logged_failures;
} AudioPoolCtx;

static void emit_audio_progress_locked(AudioPoolCtx *ctx, int force) {
    uint64_t t = now_ms();
    size_t total = ctx->jobs->count;
    if (!force && (t - ctx->last_emit_ms < 400) && (ctx->done_count % 25 != 0)) return;
    ctx->last_emit_ms = t;

    int pct = 84;
    if (total > 0) {
        pct = 84 + (int)((ctx->done_count * 9) / total);
        if (pct > 93) pct = 93;
    }
    char msg[160];
    snprintf(msg, sizeof(msg), "%zu/%zu (%u ok, %u skip, %u fail)",
             ctx->done_count, total, ctx->converted, ctx->skipped, ctx->failed);
    fnv_emit_stage("audio", "active", msg);
    fnv_emit_progress(pct, msg);
}

static void *audio_worker_main(void *arg) {
    AudioPoolCtx *ctx = (AudioPoolCtx *)arg;
    for (;;) {
        if (fnv_is_cancelled()) break;

        pthread_mutex_lock(&ctx->mu);
        if (ctx->next_idx >= ctx->jobs->count) {
            pthread_mutex_unlock(&ctx->mu);
            break;
        }
        size_t idx = ctx->next_idx++;
        pthread_mutex_unlock(&ctx->mu);

        const AudioJob *j = &ctx->jobs->items[idx];
        int ok = 0;
        int skipped = 0;
        int timed_out = 0;
        uint64_t bytes = 0;

        if (j->skip_transcode) {
            skipped = 1;
            if (j->dst_mp3) bytes = fs_file_size(j->dst_mp3);
        } else {
            if (spawn_ffmpeg_one(ctx->ff_path, j->src_path, j->dst_mp3,
                                 ctx->rate_str, ctx->br_str, &timed_out) == 0) {
                ok = 1;
                bytes = fs_file_size(j->dst_mp3);
            }
        }

        pthread_mutex_lock(&ctx->mu);
        ctx->done_count++;
        if (skipped) {
            ctx->skipped++;
            ctx->dst_bytes += bytes;
        } else if (ok) {
            ctx->converted++;
            ctx->dst_bytes += bytes;
        } else {
            ctx->failed++;
            if (!fnv_is_cancelled() && ctx->logged_failures < 8) {
                ctx->logged_failures++;
                fnv_emit_log("Audio %s: %s", timed_out ? "timed out (15s)" : "failed", j->src_path);
            }
        }
        emit_audio_progress_locked(ctx, ctx->done_count == ctx->jobs->count);
        pthread_mutex_unlock(&ctx->mu);
    }
    return NULL;
}

int audio_optimize_roots(const char * const *src_roots,
                         const char * const *dst_roots,
                         size_t root_count,
                         int sample_rate,
                         int bitrate_kbps,
                         int enable_ffmpeg,
                         int audio_limit,
                         PipelineStats *stats) {
    int use_ff = (enable_ffmpeg && has_ffmpeg()) ? 1 : 0;
    if (enable_ffmpeg && !use_ff) {
        fnv_emit_log("ffmpeg not found; audio files cataloged only (install ffmpeg to transcode)");
    }

    AudioJobList jobs;
    memset(&jobs, 0, sizeof(jobs));
    uint64_t last_scan_ms = now_ms();

    for (size_t i = 0; i < root_count; i++) {
        if (fnv_is_cancelled()) break;
        collect_audio_dir(src_roots[i], dst_roots[i], use_ff, audio_limit,
                          &last_scan_ms, &jobs, stats);
    }

    if (jobs.count == 0 || fnv_is_cancelled()) {
        job_list_free(&jobs);
        return fnv_is_cancelled() ? -1 : 0;
    }

    if (!use_ff) {
        stats->audio_skipped = (uint32_t)jobs.count;
        fnv_emit_log("Cataloged %zu audio files (transcoding disabled).", jobs.count);
        job_list_free(&jobs);
        return 0;
    }

    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    int workers = (ncpu > 0 && ncpu < AUDIO_MAX_WORKERS) ? (int)ncpu : AUDIO_MAX_WORKERS;
    if (workers < 1) workers = 1;
    if ((size_t)workers > jobs.count) workers = (int)jobs.count;

    fnv_emit_log("Optimizing %zu audio files across %d worker(s) (-nostdin, 15s timeout/file)...",
                 jobs.count, workers);

    AudioPoolCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.jobs = &jobs;
    ctx.ff_path = ffmpeg_bin();
    snprintf(ctx.rate_str, sizeof(ctx.rate_str), "%d", sample_rate);
    snprintf(ctx.br_str, sizeof(ctx.br_str), "%dk", bitrate_kbps);
    ctx.last_emit_ms = now_ms();
    pthread_mutex_init(&ctx.mu, NULL);

    if (workers == 1) {
        audio_worker_main(&ctx);
    } else {
        pthread_t tids[AUDIO_MAX_WORKERS];
        for (int w = 0; w < workers; w++) {
            pthread_create(&tids[w], NULL, audio_worker_main, &ctx);
        }
        for (int w = 0; w < workers; w++) {
            pthread_join(tids[w], NULL);
        }
    }

    stats->audio_converted = ctx.converted;
    stats->audio_skipped = ctx.skipped;
    stats->audio_failed = ctx.failed;
    stats->audio_dst_bytes = ctx.dst_bytes;

    fnv_emit_log("Audio pass complete: %u transcoded, %u skipped, %u failed.",
                 ctx.converted, ctx.skipped, ctx.failed);

    pthread_mutex_destroy(&ctx.mu);
    job_list_free(&jobs);
    return fnv_is_cancelled() ? -1 : 0;
}

static const char *preset_name(int preset) {
    switch (preset) {
        case FNVPSP_CTRL_RESISTANCE: return "resistance_retribution";
        case FNVPSP_CTRL_CLASSIC_TPS: return "classic_tps";
        default: return "peace_walker";
    }
}

static const char *theme_name(int theme) {
    switch (theme) {
        case FNVPSP_THEME_GREEN: return "vault_green";
        case FNVPSP_THEME_WHITE: return "high_contrast_white";
        default: return "mojave_amber";
    }
}

static const char *theme_hex(int theme) {
    switch (theme) {
        case FNVPSP_THEME_GREEN: return "#4AFF78";
        case FNVPSP_THEME_WHITE: return "#F5F7FA";
        default: return "#FFB642";
    }
}

int profile_write_outputs(const PipelineOptions *opts, const PipelineStats *stats) {
    char game_dir[2048], data_out[2048];
    snprintf(game_dir, sizeof(game_dir), "%s/PSP/GAME/FNVPSP", opts->output_dir);
    snprintf(data_out, sizeof(data_out), "%s/data", game_dir);
    fs_mkdir_p(data_out);

    /* 1. Controls config strictly enforcing Third-Person Only, No ADS, R=Fire, L=VATS */
    char cfg_path[2048];
    snprintf(cfg_path, sizeof(cfg_path), "%s/psp_controls.cfg", data_out);
    FILE *cf = fopen(cfg_path, "w");
    if (!cf) return -1;
    fprintf(cf, "# Fallout: New Vegas PSP Control Profile (PSP-2000/3000)\n");
    fprintf(cf, "version=1\n");
    fprintf(cf, "preset=%s\n", preset_name(opts->control_preset));
    fprintf(cf, "third_person_only=1\n");
    fprintf(cf, "first_person_enabled=0\n");
    fprintf(cf, "ads_enabled=0\n");
    fprintf(cf, "trigger_r=FIRE\n");
    fprintf(cf, "trigger_l=VATS\n");
    fprintf(cf, "analog_nub=MOVE\n");
    if (opts->control_preset == FNVPSP_CTRL_PEACE_WALKER) {
        fprintf(cf, "face_buttons=CAMERA_AIM\n");
        fprintf(cf, "dpad_up=STIMPAK_PIPBOY\n");
        fprintf(cf, "dpad_down=CROUCH\n");
        fprintf(cf, "dpad_left=RELOAD\n");
        fprintf(cf, "dpad_right=INTERACT\n");
    } else if (opts->control_preset == FNVPSP_CTRL_RESISTANCE) {
        fprintf(cf, "face_buttons=ACTION_SOFT_LOCK\n");
        fprintf(cf, "cross=INTERACT\n");
        fprintf(cf, "square=RELOAD\n");
        fprintf(cf, "triangle=SWAP_WEAPON\n");
        fprintf(cf, "circle=JUMP\n");
        fprintf(cf, "dpad=CAMERA_TURN_AND_PIPBOY\n");
    } else {
        fprintf(cf, "face_buttons=ACTION_CLASSIC\n");
        fprintf(cf, "cross=JUMP\n");
        fprintf(cf, "square=RELOAD\n");
        fprintf(cf, "triangle=INTERACT\n");
        fprintf(cf, "circle=CROUCH\n");
        fprintf(cf, "dpad=CAMERA_ORBIT\n");
    }
    fprintf(cf, "select=PIPBOY_QUICK\n");
    fprintf(cf, "start=PAUSE_MENU\n");
    fprintf(cf, "aim_assist=%d\n", opts->aim_assist);
    fprintf(cf, "camera_sensitivity=%.2f\n", opts->camera_sens);
    fprintf(cf, "invert_y=%d\n", opts->invert_y);
    fprintf(cf, "hud_theme=%s\n", theme_name(opts->hud_theme));
    fprintf(cf, "target_fps=%d\n", opts->target_fps);
    fclose(cf);

    /* 2. Redesigned 480x272 UI layout manifest */
    char ui_path[2048];
    snprintf(ui_path, sizeof(ui_path), "%s/psp_ui_layout.json", data_out);
    FILE *uf = fopen(ui_path, "w");
    if (!uf) return -1;
    fprintf(uf, "{\n");
    fprintf(uf, "  \"screenWidth\": %d,\n", FNVPSP_SCREEN_W);
    fprintf(uf, "  \"screenHeight\": %d,\n", FNVPSP_SCREEN_H);
    fprintf(uf, "  \"safeMargin\": 8,\n");
    fprintf(uf, "  \"theme\": \"%s\",\n", theme_name(opts->hud_theme));
    fprintf(uf, "  \"accentHex\": \"%s\",\n", theme_hex(opts->hud_theme));
    fprintf(uf, "  \"fontScale\": 1.0,\n");
    fprintf(uf, "  \"cameraMode\": \"THIRD_PERSON_ONLY\",\n");
    fprintf(uf, "  \"adsRemoved\": true,\n");
    fprintf(uf, "  \"widgets\": {\n");
    fprintf(uf, "    \"hpBar\":     { \"x\": 10,  \"y\": 244, \"w\": 108, \"h\": 18 },\n");
    fprintf(uf, "    \"compass\":   { \"x\": 150, \"y\": 8,   \"w\": 180, \"h\": 16 },\n");
    fprintf(uf, "    \"apBar\":     { \"x\": 362, \"y\": 244, \"w\": 108, \"h\": 18 },\n");
    fprintf(uf, "    \"ammo\":      { \"x\": 378, \"y\": 222, \"w\": 92,  \"h\": 18 },\n");
    fprintf(uf, "    \"questChip\": { \"x\": 10,  \"y\": 8,   \"w\": 132, \"h\": 16 },\n");
    fprintf(uf, "    \"vatsBadge\": { \"x\": 10,  \"y\": 218, \"w\": 68,  \"h\": 18, \"bind\": \"L\" },\n");
    fprintf(uf, "    \"fireBadge\": { \"x\": 402, \"y\": 198, \"w\": 68,  \"h\": 18, \"bind\": \"R\" },\n");
    fprintf(uf, "    \"reticle\":   { \"x\": 240, \"y\": 130, \"w\": 18,  \"h\": 18 }\n");
    fprintf(uf, "  }\n");
    fprintf(uf, "}\n");
    fclose(uf);

    /* 3. PSP-2000/3000 RAM/VRAM budget report */
    char rep_path[2048];
    snprintf(rep_path, sizeof(rep_path), "%s/budget_report.json", data_out);
    FILE *rf = fopen(rep_path, "w");
    if (!rf) return -1;
    uint64_t ram_cap = (opts->psp_model == 1000) ? (24ull * 1024 * 1024) : (52ull * 1024 * 1024);
    uint64_t vram_cap = 2ull * 1024 * 1024;
    fprintf(rf, "{\n");
    fprintf(rf, "  \"pspModel\": %d,\n", opts->psp_model);
    fprintf(rf, "  \"targetFps\": %d,\n", opts->target_fps);
    fprintf(rf, "  \"usableRamBytes\": %llu,\n", (unsigned long long)ram_cap);
    fprintf(rf, "  \"estimatedPeakRamBytes\": %llu,\n", (unsigned long long)stats->est_peak_ram_bytes);
    fprintf(rf, "  \"usableVramBytes\": %llu,\n", (unsigned long long)vram_cap);
    fprintf(rf, "  \"estimatedPeakVramBytes\": %llu,\n", (unsigned long long)stats->est_peak_vram_bytes);
    fprintf(rf, "  \"dlcMask\": %u,\n", stats->dlc_mask);
    fprintf(rf, "  \"bsaArchives\": %u,\n", stats->bsa_count);
    fprintf(rf, "  \"texturesConverted\": %u,\n", stats->tex_converted);
    fprintf(rf, "  \"texturesSkipped\": %u,\n", stats->tex_skipped);
    fprintf(rf, "  \"meshesConverted\": %u,\n", stats->nif_converted);
    fprintf(rf, "  \"meshesSkipped\": %u,\n", stats->nif_skipped);
    fprintf(rf, "  \"sourceTriangles\": %llu,\n", (unsigned long long)stats->nif_src_tris);
    fprintf(rf, "  \"outputTriangles\": %llu,\n", (unsigned long long)stats->nif_dst_tris);
    fprintf(rf, "  \"esmsParsed\": %u,\n", stats->esm_parsed);
    fprintf(rf, "  \"worldspaces\": %u,\n", stats->worldspaces);
    fprintf(rf, "  \"cells\": %u,\n", stats->cells);
    fprintf(rf, "  \"npcs\": %u,\n", stats->npcs);
    fprintf(rf, "  \"creatures\": %u,\n", stats->creatures);
    fprintf(rf, "  \"weapons\": %u,\n", stats->weapons);
    fprintf(rf, "  \"quests\": %u,\n", stats->quests);
    fprintf(rf, "  \"references\": %u,\n", stats->references);
    fprintf(rf, "  \"stringsIndexed\": %u,\n", stats->strings_indexed);
    fprintf(rf, "  \"assetMapEntries\": %u,\n", stats->asset_map_entries);
    fprintf(rf, "  \"questLogs\": %u,\n", stats->quest_logs);
    fprintf(rf, "  \"animBaked\": %u,\n", stats->anim_baked);
    fprintf(rf, "  \"audioFound\": %u,\n", stats->audio_found);
    fprintf(rf, "  \"audioConverted\": %u,\n", stats->audio_converted);
    fprintf(rf, "  \"audioSkipped\": %u,\n", stats->audio_skipped);
    fprintf(rf, "  \"audioFailed\": %u\n", stats->audio_failed);
    fprintf(rf, "}\n");
    fclose(rf);

    /* 4. Copy prebuilt PSP EBOOT.PBP if provided */
    if (opts->eboot_path[0] && fs_file_exists(opts->eboot_path)) {
        char eboot_dst[2048];
        snprintf(eboot_dst, sizeof(eboot_dst), "%s/EBOOT.PBP", game_dir);
        if (fs_copy_file(opts->eboot_path, eboot_dst) == 0) {
            fnv_emit_log("Packaged EBOOT.PBP -> %s", eboot_dst);
        } else {
            fnv_emit_log("Warning: failed to copy EBOOT.PBP from %s", opts->eboot_path);
        }
    }

    /* 5. Write human-readable PSP installation README */
    char readme_path[2048];
    snprintf(readme_path, sizeof(readme_path), "%s/README_INSTALL_PSP.txt", opts->output_dir);
    FILE *rm = fopen(readme_path, "w");
    if (rm) {
        fprintf(rm, "Fallout: New Vegas PSP (v%d.%d.%d-scaffold)\n",
                FNVPSP_VERSION_MAJOR, FNVPSP_VERSION_MINOR, FNVPSP_VERSION_PATCH);
        fprintf(rm, "==============================================\n\n");
        fprintf(rm, "Copy the folder PSP/GAME/FNVPSP onto your PSP-2000/3000 Memory Stick:\n");
        fprintf(rm, "  ms0:/PSP/GAME/FNVPSP/EBOOT.PBP\n");
        fprintf(rm, "  ms0:/PSP/GAME/FNVPSP/data/...\n\n");
        fprintf(rm, "Controls (Third-Person Only, ADS Removed):\n");
        fprintf(rm, "  R Trigger : Fire weapon\n");
        fprintf(rm, "  L Trigger : Enter / toggle V.A.T.S.\n");
        fprintf(rm, "  Analog    : Move\n");
        fprintf(rm, "  Preset    : %s\n", preset_name(opts->control_preset));
        fprintf(rm, "  HUD Theme : %s\n\n", theme_name(opts->hud_theme));
        fprintf(rm, "Note: This initial build provides the working PSP GU engine scaffold,\n");
        fprintf(rm, "asset converter outputs (.ptex/.pmdl/.pidx/.ptxt), and interactive\n");
        fprintf(rm, "third-person desert prototype. Full game scripting/animation parity with\n");
        fprintf(rm, "momusdigital/fnv_decomp is tracked in fnv_decomp_bridge/README.md.\n");
        fclose(rm);
    }

    return 0;
}
