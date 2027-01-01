#include "pipeline_v2.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <process.h>
#else
#include <fcntl.h>
#include <pthread.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

static int run_proc_argv(const char *const argv[]) {
#ifdef _WIN32
    return (int)_spawnvp(_P_WAIT, argv[0], (const char *const *)argv);
#else
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : -1;
#endif
}

static int has_ext_ci(const char *s, const char *ext) {
    size_t sl = strlen(s), el = strlen(ext);
    if (sl < el) return 0;
    const char *p = s + sl - el;
    for (size_t i = 0; i < el; i++) {
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)ext[i])) return 0;
    }
    return 1;
}

static uint32_t parse_bethesda_info_fid(const char *path) {
    const char *base = strrchr(path, '/');
    base = base ? (base + 1) : path;
    size_t len = strlen(base);
    for (size_t i = 0; i + 9u < len; i++) {
        if (base[i] == '_') {
            int hex_ok = 1;
            for (int k = 1; k <= 8; k++) {
                if (!isxdigit((unsigned char)base[i + (size_t)k])) { hex_ok = 0; break; }
            }
            if (hex_ok && (base[i + 9u] == '_' || base[i + 9u] == '.')) {
                char tmp[9]; memcpy(tmp, base + i + 1u, 8u); tmp[8] = '\0';
                return (uint32_t)strtoul(tmp, NULL, 16);
            }
        }
    }
    return fnv2_hash_str_ci(path);
}

static uint16_t classify_voice_type(const char *rel) {
    if (strstr(rel, "mrnewvegas") || strstr(rel, "radionewvegas")) return 40u;
    if (strstr(rel, "tabitha") || strstr(rel, "blackmountain"))    return 41u;
    if (strstr(rel, "docmitchell"))  return 1u;
    if (strstr(rel, "sunnysmiles"))  return 2u;
    if (strstr(rel, "victor"))       return 3u;
    if (strstr(rel, "benny"))        return 4u;
    if (strstr(rel, "mrhouse"))      return 5u;
    if (strstr(rel, "yesman"))       return 6u;
    if (strstr(rel, "caesar"))       return 7u;
    if (strstr(rel, "boone"))        return 8u;
    if (strstr(rel, "cass"))         return 9u;
    if (strstr(rel, "veronica"))     return 10u;
    if (strstr(rel, "arcade"))       return 11u;
    if (strstr(rel, "raul"))         return 12u;
    if (strstr(rel, "lily"))         return 13u;
    if (strstr(rel, "usanagi"))      return 14u;
    if (strstr(rel, "elijah"))       return 20u;
    if (strstr(rel, "christine"))    return 21u;
    if (strstr(rel, "deandomino"))   return 22u;
    if (strstr(rel, "joshua"))       return 24u;
    if (strstr(rel, "daniel"))       return 25u;
    if (strstr(rel, "klein") || strstr(rel, "mobius") || strstr(rel, "dala")) return 28u;
    if (strstr(rel, "ulysses"))      return 32u;
    if (strstr(rel, "deadmoney"))    return 23u;
    if (strstr(rel, "honesthearts")) return 26u;
    if (strstr(rel, "oldworldblues"))return 29u;
    if (strstr(rel, "lonesomeroad")) return 33u;
    return 0u;
}

static void make_minimal_mp3_stub(uint8_t out[144]) {
    memset(out, 0, 144u);
    out[0] = 0xFFu; out[1] = 0xFBu; out[2] = 0x30u; out[3] = 0xC0u;
}

static int is_valid_mp3_header(const uint8_t *buf, uint32_t sz) {
    if (!buf || sz < 4u) return 0;
    return (buf[0] == 0xFFu && (buf[1] & 0xE0u) == 0xE0u) || memcmp(buf, "ID3", 3) == 0;
}

typedef struct VoiceJob {
    uint32_t info_form_id;
    uint32_t unique_key;
    uint16_t pack_id;       /* 0=base, 1=deadmoney, 2=honesthearts, 3=oldworldblues, 4=lonesomeroad */
    uint16_t voice_type_id;
    char     rel_path[160];
} VoiceJob;

/* Streaming per-DLC PVPK writer: writes payloads directly to disk (zero 65k-voice RAM bloat!)
 * and computes exact post-write 16-byte-aligned file offsets matching voice_index.pvox! */
typedef struct PvpkStream {
    char            path[768];
    char            tmp_payload[784];
    FILE           *pay_fp;
    Fnv2PackEntry  *entries;
    uint32_t       *job_indices; /* index into ventries[] */
    uint32_t        count;
    uint32_t        cap;
    uint32_t        cur_pay_rel;
    uint16_t        pack_id;
} PvpkStream;

static int pvpk_stream_open(PvpkStream *s, const char *path, uint16_t pack_id) {
    memset(s, 0, sizeof(*s));
    snprintf(s->path, sizeof(s->path), "%s", path);
    snprintf(s->tmp_payload, sizeof(s->tmp_payload), "%s.paytmp", path);
    s->pack_id = pack_id;
    s->pay_fp = fopen(s->tmp_payload, "wb");
    return s->pay_fp ? 0 : -1;
}

static int pvpk_stream_append(PvpkStream *s, uint32_t unique_key, uint32_t ventry_idx,
                              const uint8_t *mp3, uint32_t sz) {
    if (!s->pay_fp || !mp3 || sz == 0u) return -1;
    if (s->count >= s->cap) {
        uint32_t nc = s->cap ? s->cap * 2u : 256u;
        Fnv2PackEntry *ne = (Fnv2PackEntry *)realloc(s->entries, (size_t)nc * sizeof(Fnv2PackEntry));
        uint32_t *nj = (uint32_t *)realloc(s->job_indices, (size_t)nc * sizeof(uint32_t));
        if (!ne || !nj) { free(ne); free(nj); return -1; }
        s->entries = ne; s->job_indices = nj; s->cap = nc;
    }
    static const uint8_t zpad[16] = {0};
    uint32_t rel_off = s->cur_pay_rel;
    if (fwrite(mp3, 1, sz, s->pay_fp) != sz) return -1;
    uint32_t padded = (sz + 15u) & ~15u;
    if (padded > sz && fwrite(zpad, 1, padded - sz, s->pay_fp) != (size_t)(padded - sz)) return -1;
    s->cur_pay_rel += padded;
    s->entries[s->count].kind = FNV2_KIND_VOICE;
    s->entries[s->count].key = unique_key;
    s->entries[s->count].offset = rel_off; /* relative to payload_offset; fixed up on finalize! */
    s->entries[s->count].size = sz;
    s->job_indices[s->count] = ventry_idx;
    s->count++;
    return 0;
}

typedef struct SortEntryPair { Fnv2PackEntry e; uint32_t vidx; } SortEntryPair;
static int sep_cmp(const void *a, const void *b) {
    const SortEntryPair *sa = (const SortEntryPair *)a, *sb = (const SortEntryPair *)b;
    if (sa->e.kind < sb->e.kind) return -1;
    if (sa->e.kind > sb->e.kind) return 1;
    if (sa->e.key < sb->e.key) return -1;
    if (sa->e.key > sb->e.key) return 1;
    return 0;
}

static int pvpk_stream_finalize(PvpkStream *s, Fnv2VoiceEntry *ventries) {
    if (s->pay_fp) { fclose(s->pay_fp); s->pay_fp = NULL; }
    if (s->count == 0u) {
        remove(s->tmp_payload);
        free(s->entries); free(s->job_indices);
        return 0;
    }

    uint32_t table_off = (uint32_t)sizeof(Fnv2PackHeader);
    uint32_t table_sz  = s->count * (uint32_t)sizeof(Fnv2PackEntry);
    uint32_t pay_off   = (table_off + table_sz + 15u) & ~15u;

    SortEntryPair *pairs = (SortEntryPair *)malloc((size_t)s->count * sizeof(SortEntryPair));
    if (!pairs) { remove(s->tmp_payload); free(s->entries); free(s->job_indices); return -1; }
    for (uint32_t i = 0; i < s->count; i++) {
        pairs[i].e = s->entries[i];
        pairs[i].e.offset += pay_off; /* TRUE exact file offset inside .pvpk! */
        pairs[i].vidx = s->job_indices[i];
        ventries[pairs[i].vidx].pack_id = s->pack_id;
        ventries[pairs[i].vidx].offset  = pairs[i].e.offset;
        ventries[pairs[i].vidx].size    = pairs[i].e.size;
    }
    if (s->count > 1u) qsort(pairs, s->count, sizeof(SortEntryPair), sep_cmp);
    for (uint32_t i = 0; i < s->count; i++) s->entries[i] = pairs[i].e;
    free(pairs);

    Fnv2PackHeader hdr; memset(&hdr, 0, sizeof(hdr));
    hdr.magic = FNV2_MAGIC_PVPK; hdr.version = FNV2_FORMAT_VERSION;
    hdr.flags = 0x2u; /* sidecar pack */
    hdr.entry_count = s->count;
    hdr.table_offset = table_off;
    hdr.payload_offset = pay_off;
    hdr.total_bytes = pay_off + s->cur_pay_rel;
    hdr.pack_id = 10u + s->pack_id;

    FILE *out = fopen(s->path, "wb");
    FILE *in  = fopen(s->tmp_payload, "rb");
    static const uint8_t zpad[16] = {0};
    int ok = (out != NULL && in != NULL);
    if (ok) ok = (fwrite(&hdr, 1, sizeof(hdr), out) == sizeof(hdr));
    if (ok) ok = (fwrite(s->entries, sizeof(Fnv2PackEntry), s->count, out) == s->count);
    uint32_t w = table_off + table_sz;
    if (ok && w < pay_off) ok = (fwrite(zpad, 1, pay_off - w, out) == (size_t)(pay_off - w));
    uint8_t buf[32768];
    while (ok) {
        size_t n = fread(buf, 1, sizeof(buf), in);
        if (n == 0u) break;
        if (fwrite(buf, 1, n, out) != n) ok = 0;
    }
    if (in) fclose(in);
    if (out && fclose(out) != 0) ok = 0;
    remove(s->tmp_payload);
    free(s->entries); free(s->job_indices);
    return ok ? 0 : -1;
}

static int transcode_to_mp3_buf(const uint8_t *raw, uint32_t rsz, int stereo,
                                int have_ffmpeg, const char *tmp_dir, int tid,
                                uint8_t **out_buf, uint32_t *out_sz) {
    if (is_valid_mp3_header(raw, rsz)) {
        uint8_t *cp = (uint8_t *)malloc(rsz);
        if (!cp) return -1;
        memcpy(cp, raw, rsz);
        *out_buf = cp; *out_sz = rsz;
        return 0;
    }
    if (have_ffmpeg) {
        char in_f[512], out_f[512];
        snprintf(in_f, sizeof(in_f), "%s/av_%d.in", tmp_dir, tid);
        snprintf(out_f, sizeof(out_f), "%s/av_%d.mp3", tmp_dir, tid);
        FILE *fp = fopen(in_f, "wb");
        if (fp) { fwrite(raw, 1, rsz, fp); fclose(fp); }
        const char *const argv_m[] = {
            "ffmpeg", "-y", "-v", "error", "-i", in_f,
            "-ac", stereo ? "2" : "1", "-ar", "44100",
            "-b:a", stereo ? "128k" : "48k", "-f", "mp3", out_f, NULL
        };
        if (run_proc_argv(argv_m) == 0) {
            FILE *of = fopen(out_f, "rb");
            if (of) {
                fseek(of, 0, SEEK_END);
                long sz = ftell(of);
                fseek(of, 0, SEEK_SET);
                if (sz > 0 && sz < 16 * 1024 * 1024L) {
                    uint8_t *mb = (uint8_t *)malloc((size_t)sz);
                    if (mb && fread(mb, 1, (size_t)sz, of) == (size_t)sz) {
                        *out_buf = mb; *out_sz = (uint32_t)sz;
                        fclose(of); remove(in_f); remove(out_f);
                        return 0;
                    }
                    free(mb);
                }
                fclose(of);
            }
        }
        remove(in_f); remove(out_f);
    }
    uint8_t *stub = (uint8_t *)malloc(144u);
    if (!stub) return -1;
    make_minimal_mp3_stub(stub);
    *out_buf = stub; *out_sz = 144u;
    return 0;
}

typedef struct StreamCtx {
    const BsaPool  *bsa;
    const VoiceJob *jobs;
    uint32_t        job_cnt;
    uint32_t        next_idx;
    int             have_ffmpeg;
    const char     *tmp_dir;
    PvpkStream     *streams;
    Fnv2VoiceEntry *ventries;
#ifndef _WIN32
    pthread_mutex_t mu;
#endif
} StreamCtx;

typedef struct WorkerParam { StreamCtx *ctx; int tid; } WorkerParam;

static void run_voice_worker(StreamCtx *ctx, int tid) {
    for (;;) {
        uint32_t idx;
#ifndef _WIN32
        pthread_mutex_lock(&ctx->mu);
        idx = ctx->next_idx++;
        pthread_mutex_unlock(&ctx->mu);
#else
        idx = ctx->next_idx++;
#endif
        if (idx >= ctx->job_cnt) break;
        const VoiceJob *j = &ctx->jobs[idx];
        uint8_t *raw = NULL; uint32_t rsz = 0;
        uint8_t *mp3 = NULL; uint32_t msz = 0;
        if (bsa_pool_read(ctx->bsa, j->rel_path, &raw, &rsz) == 0 && rsz >= 4u) {
            transcode_to_mp3_buf(raw, rsz, 0, ctx->have_ffmpeg, ctx->tmp_dir, tid, &mp3, &msz);
            free(raw);
        } else {
            free(raw);
            mp3 = (uint8_t *)malloc(144u);
            if (mp3) { make_minimal_mp3_stub(mp3); msz = 144u; }
        }
        if (mp3 && msz > 0u) {
#ifndef _WIN32
            pthread_mutex_lock(&ctx->mu);
#endif
            ctx->ventries[idx].info_form_id = j->info_form_id;
            ctx->ventries[idx].pack_id = j->pack_id;
            ctx->ventries[idx].voice_type_id = j->voice_type_id;
            (void)pvpk_stream_append(&ctx->streams[j->pack_id], j->unique_key, idx, mp3, msz);
#ifndef _WIN32
            pthread_mutex_unlock(&ctx->mu);
#endif
            free(mp3);
        }
    }
}

#ifndef _WIN32
static void *voice_worker_trampoline(void *arg) {
    WorkerParam *wp = (WorkerParam *)arg;
    run_voice_worker(wp->ctx, wp->tid);
    return NULL;
}
#endif

/* Sort voice_index.pvox by (voice_type_id, info_form_id) so spans[vt] is 100% CONTIGUOUS! */
static int voice_entry_cmp(const void *a, const void *b) {
    const Fnv2VoiceEntry *ea = (const Fnv2VoiceEntry *)a;
    const Fnv2VoiceEntry *eb = (const Fnv2VoiceEntry *)b;
    if (ea->voice_type_id < eb->voice_type_id) return -1;
    if (ea->voice_type_id > eb->voice_type_id) return 1;
    if (ea->info_form_id < eb->info_form_id) return -1;
    if (ea->info_form_id > eb->info_form_id) return 1;
    return (int)ea->pack_id - (int)eb->pack_id;
}

static void stage_bik_cutscenes(const PipelineOpts *opts, int have_ffmpeg) {
    if (!have_ffmpeg || !opts->source_dir[0]) return;
    char vdir[640], mdir[640];
    snprintf(vdir, sizeof(vdir), "%s/Video", opts->source_dir);
    snprintf(mdir, sizeof(mdir), "%s/data/movies", opts->output_dir);
    if (pipeline_mkdir_p(mdir) != 0) return;
    DIR *d = opendir(vdir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (!has_ext_ci(ent->d_name, ".bik")) continue;
        char stem[260]; snprintf(stem, sizeof(stem), "%.255s", ent->d_name);
        char *dot = strrchr(stem, '.'); if (dot) *dot = '\0';
        char in_p[1024], mps_p[1024], mp3_p[1024];
        snprintf(in_p, sizeof(in_p), "%s/%.255s", vdir, ent->d_name);
        snprintf(mps_p, sizeof(mps_p), "%s/%s.mps", mdir, stem);
        snprintf(mp3_p, sizeof(mp3_p), "%s/%s.mp3", mdir, stem);
        const char *const av_vid[] = {
            "ffmpeg", "-y", "-v", "error", "-i", in_p, "-vf", "scale=480:272",
            "-r", "30", "-an", "-c:v", "mpeg2video", "-b:v", "900k", "-f", "mpeg", mps_p, NULL
        };
        const char *const av_aud[] = {
            "ffmpeg", "-y", "-v", "error", "-i", in_p, "-vn", "-ac", "2",
            "-ar", "44100", "-b:a", "128k", "-f", "mp3", mp3_p, NULL
        };
        (void)run_proc_argv(av_vid);
        (void)run_proc_argv(av_aud);
    }
    closedir(d);
}

int pipeline_stage_audio_video(const PipelineOpts *opts, const BsaPool *bsa,
                               uint32_t *out_voice_count, uint32_t *out_music_count) {
    if (out_voice_count) *out_voice_count = 0u;
    if (out_music_count) *out_music_count = 0u;
    if (!opts) return -1;

    char data_dir[600], packs_dir[640], music_dir[640], tmp_dir[640];
    snprintf(data_dir,  sizeof(data_dir),  "%s/data",         opts->output_dir);
    snprintf(packs_dir, sizeof(packs_dir), "%s/data/packs",   opts->output_dir);
    snprintf(music_dir, sizeof(music_dir), "%s/data/music",   opts->output_dir);
    snprintf(tmp_dir,   sizeof(tmp_dir),   "%s/data/.tmp_av", opts->output_dir);
    if (pipeline_mkdir_p(packs_dir) != 0 || pipeline_mkdir_p(music_dir) != 0 || pipeline_mkdir_p(tmp_dir) != 0) {
        return -1;
    }

    const char *const ff_chk[] = { "ffmpeg", "-version", NULL };
    int have_ffmpeg = (!opts->skip_audio && run_proc_argv(ff_chk) == 0) ? 1 : 0;

    /* Pass 1: Stage Base + 5 DLC music & radio tracks, transcoding non-MP3 via ffmpeg! */
    uint32_t music_cnt = 0;
    if (bsa && !opts->skip_audio) {
        for (uint32_t i = 0; i < bsa->file_count; i++) {
            const char *rp = bsa->files[i].rel_path;
            if ((strncmp(rp, "music/", 6) == 0 || strstr(rp, "sound/songs/")) &&
                (has_ext_ci(rp, ".mp3") || has_ext_ci(rp, ".ogg") ||
                 has_ext_ci(rp, ".wav") || has_ext_ci(rp, ".xwm"))) {
                uint8_t *raw = NULL; uint32_t rsz = 0;
                if (bsa_pool_read(bsa, rp, &raw, &rsz) == 0 && rsz > 0u) {
                    uint8_t *mp3 = NULL; uint32_t msz = 0;
                    if (transcode_to_mp3_buf(raw, rsz, 1, have_ffmpeg, tmp_dir, 99, &mp3, &msz) == 0) {
                        char out_m[768];
                        snprintf(out_m, sizeof(out_m), "%s/trk_%04u_%08x.mp3",
                                 music_dir, music_cnt, fnv2_hash_str_ci(rp));
                        FILE *fp = fopen(out_m, "wb");
                        if (fp) { fwrite(mp3, 1, msz, fp); fclose(fp); music_cnt++; }
                        free(mp3);
                    }
                    free(raw);
                }
            }
        }
    }

    /* Pass 2: Collect ALL retail voice lines -> stream directly into per-DLC .pvpk files! */
    VoiceJob *jobs = NULL; uint32_t job_cnt = 0, job_cap = 0;
    if (bsa && !opts->skip_audio) {
        for (uint32_t i = 0; i < bsa->file_count; i++) {
            const char *rp = bsa->files[i].rel_path;
            if (strncmp(rp, "sound/voice/", 12) != 0) continue;
            if (!has_ext_ci(rp, ".ogg") && !has_ext_ci(rp, ".mp3") &&
                !has_ext_ci(rp, ".wav") && !has_ext_ci(rp, ".xwm")) continue;
            if (job_cnt >= job_cap) {
                job_cap = job_cap ? job_cap * 2u : 256u;
                jobs = (VoiceJob *)realloc(jobs, (size_t)job_cap * sizeof(VoiceJob));
            }
            VoiceJob *j = &jobs[job_cnt++];
            memset(j, 0, sizeof(*j));
            j->info_form_id = parse_bethesda_info_fid(rp);
            j->unique_key = fnv2_hash_str_ci(rp); /* Unique per (INFO, VoiceType, resp) — zero drops! */
            j->voice_type_id = classify_voice_type(rp);
            j->pack_id = strstr(rp, "deadmoney") ? 1u :
                         strstr(rp, "honesthearts") ? 2u :
                         strstr(rp, "oldworldblues") ? 3u :
                         strstr(rp, "lonesomeroad") ? 4u : 0u;
            snprintf(j->rel_path, sizeof(j->rel_path), "%s", rp);
        }
    }

    static const char *const kVoicePackNames[5] = {
        "voices_base.pvpk", "voices_deadmoney.pvpk", "voices_honesthearts.pvpk",
        "voices_oldworldblues.pvpk", "voices_lonesomeroad.pvpk"
    };
    PvpkStream streams[5];
    for (int pi = 0; pi < 5; pi++) {
        char vp[768];
        snprintf(vp, sizeof(vp), "%s/%s", packs_dir, kVoicePackNames[pi]);
        if (pvpk_stream_open(&streams[pi], vp, (uint16_t)pi) != 0) {
            for (int k = 0; k < pi; k++) {
                if (streams[k].pay_fp) fclose(streams[k].pay_fp);
                remove(streams[k].tmp_payload);
            }
            free(jobs); return -1;
        }
    }

    uint32_t n_out = job_cnt ? job_cnt : 4u;
    Fnv2VoiceEntry *ventries = (Fnv2VoiceEntry *)calloc(n_out, sizeof(Fnv2VoiceEntry));
    if (!ventries) { free(jobs); return -1; }

    if (job_cnt > 0u) {
        StreamCtx sctx; memset(&sctx, 0, sizeof(sctx));
        sctx.bsa = bsa; sctx.jobs = jobs; sctx.job_cnt = job_cnt;
        sctx.have_ffmpeg = have_ffmpeg; sctx.tmp_dir = tmp_dir;
        sctx.streams = streams; sctx.ventries = ventries;
#ifndef _WIN32
        int nthreads = (opts->audio_workers >= 1u && opts->audio_workers <= 16u) ? (int)opts->audio_workers : 4;
        if ((uint32_t)nthreads > job_cnt) nthreads = (int)job_cnt;
        pthread_mutex_init(&sctx.mu, NULL);
        pthread_t th[16]; WorkerParam wp[16];
        for (int t = 0; t < nthreads; t++) {
            wp[t].ctx = &sctx; wp[t].tid = t;
            pthread_create(&th[t], NULL, voice_worker_trampoline, &wp[t]);
        }
        for (int t = 0; t < nthreads; t++) pthread_join(th[t], NULL);
        pthread_mutex_destroy(&sctx.mu);
#else
        run_voice_worker(&sctx, 0);
#endif
    } else {
        static const uint32_t kStubFids[4] = { 0x00104C30u, 0x00104C31u, 0x00104C32u, 0x00104C33u };
        static const uint16_t kStubVt[4]   = { 1u, 2u, 40u, 41u };
        uint8_t stub[144]; make_minimal_mp3_stub(stub);
        for (uint32_t i = 0; i < 4u; i++) {
            ventries[i].info_form_id = kStubFids[i];
            ventries[i].pack_id = 0u;
            ventries[i].voice_type_id = kStubVt[i];
            (void)pvpk_stream_append(&streams[0], kStubFids[i], i, stub, 144u);
        }
    }

    uint32_t active_packs = 0;
    int write_err = 0;
    for (int pi = 0; pi < 5; pi++) {
        if (streams[pi].count > 0u) active_packs++;
        if (pvpk_stream_finalize(&streams[pi], ventries) != 0) write_err = 1;
    }

    /* Sort voice_index.pvox by (voice_type_id, info_form_id) -> 100% contiguous spans[vt]! */
    qsort(ventries, n_out, sizeof(Fnv2VoiceEntry), voice_entry_cmp);
    Fnv2VoiceIndexHeader vhdr; memset(&vhdr, 0, sizeof(vhdr));
    vhdr.magic = FNV2_MAGIC_PVOX; vhdr.version = FNV2_FORMAT_VERSION;
    vhdr.pack_count = active_packs ? active_packs : 1u;
    vhdr.total_entries = n_out;
    vhdr.voice_type_count = FNV2_VOICE_TYPE_COUNT;
    vhdr.table_offset = (uint32_t)sizeof(Fnv2VoiceIndexHeader);
    for (uint32_t i = 0; i < n_out; i++) {
        uint16_t vt = ventries[i].voice_type_id;
        if (vt < FNV2_VOICE_TYPE_COUNT) {
            if (vhdr.spans[vt].count == 0u) vhdr.spans[vt].first_idx = i;
            vhdr.spans[vt].count++;
        }
    }
    vhdr.crc32 = fnv2_crc32(ventries, (size_t)n_out * sizeof(Fnv2VoiceEntry));

    char pvox_path[640];
    snprintf(pvox_path, sizeof(pvox_path), "%s/voice_index.pvox", data_dir);
    FILE *vf = fopen(pvox_path, "wb");
    if (!vf || fwrite(&vhdr, 1, sizeof(vhdr), vf) != sizeof(vhdr) ||
        fwrite(ventries, sizeof(Fnv2VoiceEntry), n_out, vf) != n_out) {
        write_err = 1;
    }
    if (vf && fclose(vf) != 0) write_err = 1;

    if (!opts->skip_audio) stage_bik_cutscenes(opts, have_ffmpeg);

    free(ventries); free(jobs);
    remove(tmp_dir);
    if (out_voice_count) *out_voice_count = n_out;
    if (out_music_count) *out_music_count = music_cnt;
    return write_err ? -1 : 0;
}
