#include "engine_v2.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef TARGET_PSP
#include <pspkernel.h>
#include <pspaudio.h>
#include <pspmp3.h>
#endif

/* Internal Media Engine Audio Hooks shared with audio_radio.c / audio_voice.c / media_video.c */
int  audio_me_play_mp3_file(const char *path, int loop);
int  audio_me_play_voice_mem(const uint8_t *mp3, uint32_t sz);
void audio_me_set_ducking(int duck);

static volatile int g_audio_ready = 0;
static volatile int g_audio_run   = 0;
static volatile int g_duck_flag   = 0;
static volatile int g_pending_sfx = 0;
static uint32_t     g_sfx_played  = 0u;

static char         g_music_path[320];
static volatile int g_music_reload = 0;
static volatile int g_music_loop   = 1;

static uint8_t     *g_voice_buf    = NULL;
static uint32_t     g_voice_sz     = 0u;
static volatile int g_voice_reload = 0;

#ifdef TARGET_PSP
static SceUID g_audio_thid = -1;
static uint8_t __attribute__((aligned(64))) g_mp3_in[16 * 1024];
static int16_t __attribute__((aligned(64))) g_mp3_pcm[1152 * 4];
static int16_t __attribute__((aligned(64))) g_sfx_pcm[1024 * 2];

static void synth_sfx_buffer(int sfx_id) {
    /* Synthesize crisp zero-latency PCM sound effects (gunshot / VATS / UI click / levelup) */
    uint32_t seed = 0x13572468u ^ (uint32_t)(sfx_id * 7919);
    for (int i = 0; i < 1024; i++) {
        float t = (float)i / 1024.0f;
        float env = (1.0f - t) * (1.0f - t);
        float sample = 0.0f;
        if (sfx_id == 1) { /* Gunshot crack */
            seed = seed * 1664525u + 1013904223u;
            float n = ((float)((int)(seed >> 16) & 0xFFFF) / 32768.0f) - 1.0f;
            sample = n * env * 22000.0f;
        } else if (sfx_id == 2) { /* V.A.T.S. activation chime */
            sample = sinf((float)i * 0.14f) * env * 14000.0f;
        } else { /* Pip-Boy / UI click */
            sample = sinf((float)i * 0.35f) * env * (i < 256 ? 12000.0f : 0.0f);
        }
        int16_t s = (int16_t)sample;
        g_sfx_pcm[i * 2] = s;
        g_sfx_pcm[i * 2 + 1] = s;
    }
}

static void feed_mp3_stream(int handle, FILE *fp, const uint8_t *mem, uint32_t msz,
                            uint32_t *pos, int loop) {
    SceUChar8 *dst = NULL;
    SceInt32 to_write = 0, src_pos = 0;
    if (sceMp3GetInfoToAddStreamData(handle, &dst, &to_write, &src_pos) < 0 || to_write <= 0) return;
    if (mem && msz > 0u) {
        uint32_t p = (uint32_t)src_pos;
        if (p >= msz) { sceMp3NotifyAddStreamData(handle, 0); return; }
        uint32_t avail = msz - p;
        uint32_t n = ((uint32_t)to_write < avail) ? (uint32_t)to_write : avail;
        memcpy(dst, mem + p, n);
        *pos = p + n;
        sceMp3NotifyAddStreamData(handle, (int)n);
    } else if (fp) {
        fseek(fp, src_pos, SEEK_SET);
        size_t n = fread(dst, 1, (size_t)to_write, fp);
        if (n == 0u && loop) {
            fseek(fp, 0, SEEK_SET);
            n = fread(dst, 1, (size_t)to_write, fp);
        }
        sceMp3NotifyAddStreamData(handle, (int)n);
    }
}

static int me_audio_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    int sfx_ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 1024, PSP_AUDIO_FORMAT_STEREO);
    int src_ch = -1;
    int mp3_h  = -1;
    FILE *cur_fp = NULL;
    uint8_t *cur_mem = NULL;
    uint32_t cur_msz = 0u, cur_pos = 0u;
    int cur_is_voice = 0;

    while (g_audio_run) {
        int sfx = g_pending_sfx;
        if (sfx != 0 && sfx_ch >= 0) {
            g_pending_sfx = 0;
            synth_sfx_buffer(sfx);
            sceAudioOutputBlocking(sfx_ch, PSP_AUDIO_VOLUME_MAX * 3 / 4, g_sfx_pcm);
        }

        if (g_voice_reload || g_music_reload) {
            if (mp3_h >= 0) { sceMp3ReleaseMp3Handle(mp3_h); mp3_h = -1; }
            if (cur_fp)     { fclose(cur_fp); cur_fp = NULL; }
            if (cur_mem)    { free(cur_mem); cur_mem = NULL; cur_msz = 0u; }

            SceMp3InitArg arg; memset(&arg, 0, sizeof(arg));
            arg.mp3Buf = g_mp3_in; arg.mp3BufSize = sizeof(g_mp3_in);
            arg.pcmBuf = (SceUChar8 *)g_mp3_pcm; arg.pcmBufSize = sizeof(g_mp3_pcm);
            if (g_voice_reload && g_voice_buf && g_voice_sz > 0u) {
                cur_mem = g_voice_buf; cur_msz = g_voice_sz; cur_pos = 0u;
                g_voice_buf = NULL; g_voice_sz = 0u; g_voice_reload = 0;
                cur_is_voice = 1;
                arg.mp3StreamEnd = (SceInt64)cur_msz;
                mp3_h = sceMp3ReserveMp3Handle(&arg);
                if (mp3_h >= 0) {
                    feed_mp3_stream(mp3_h, NULL, cur_mem, cur_msz, &cur_pos, 0);
                    if (sceMp3Init(mp3_h) < 0) { sceMp3ReleaseMp3Handle(mp3_h); mp3_h = -1; }
                }
            } else if (g_music_reload && g_music_path[0]) {
                g_music_reload = 0; cur_is_voice = 0;
                cur_fp = fopen(g_music_path, "rb");
                if (cur_fp) {
                    fseek(cur_fp, 0, SEEK_END); long fsz = ftell(cur_fp); fseek(cur_fp, 0, SEEK_SET);
                    if (fsz > 128L) {
                        arg.mp3StreamEnd = (SceInt64)fsz;
                        mp3_h = sceMp3ReserveMp3Handle(&arg);
                        if (mp3_h >= 0) {
                            feed_mp3_stream(mp3_h, cur_fp, NULL, 0u, &cur_pos, g_music_loop);
                            if (sceMp3Init(mp3_h) < 0) { sceMp3ReleaseMp3Handle(mp3_h); mp3_h = -1; }
                            else sceMp3SetLoopNum(mp3_h, g_music_loop ? -1 : 0);
                        }
                    }
                }
            }
        }

        if (mp3_h >= 0) {
            if (sceMp3CheckStreamDataNeeded(mp3_h) > 0) {
                feed_mp3_stream(mp3_h, cur_fp, cur_mem, cur_msz, &cur_pos, cur_is_voice ? 0 : g_music_loop);
            }
            short *pcm = NULL;
            int decoded = sceMp3Decode(mp3_h, &pcm);
            if (decoded > 0 && pcm) {
                int sr = sceMp3GetSamplingRate(mp3_h);
                int ch = sceMp3GetMp3ChannelNum(mp3_h);
                int samples = decoded / ((ch > 1 ? 2 : 1) * 2);
                if (src_ch < 0 && samples > 0) {
                    src_ch = sceAudioSRCChReserve(samples, sr > 0 ? sr : 44100, ch > 1 ? 2 : 1);
                }
                if (src_ch >= 0) {
                    int vol = (!cur_is_voice && g_duck_flag) ? (PSP_AUDIO_VOLUME_MAX / 3) : (PSP_AUDIO_VOLUME_MAX * 4 / 5);
                    sceAudioSRCOutputBlocking(vol, pcm);
                }
            } else {
                sceMp3ReleaseMp3Handle(mp3_h); mp3_h = -1;
                if (cur_is_voice) { g_duck_flag = 0; g_music_reload = 1; }
                sceKernelDelayThread(10000);
            }
        } else {
            sceKernelDelayThread(16000);
        }
    }

    if (mp3_h >= 0) sceMp3ReleaseMp3Handle(mp3_h);
    if (src_ch >= 0) sceAudioSRCChRelease();
    if (sfx_ch >= 0) sceAudioChRelease(sfx_ch);
    if (cur_fp) fclose(cur_fp);
    free(cur_mem);
    return 0;
}
#endif

int audio_me_play_mp3_file(const char *path, int loop) {
    if (!path || !path[0]) return -1;
    snprintf(g_music_path, sizeof(g_music_path), "%.319s", path);
    g_music_loop = loop;
    g_music_reload = 1;
    return 0;
}

int audio_me_play_voice_mem(const uint8_t *mp3, uint32_t sz) {
    if (!mp3 || sz < 4u) return -1;
    uint8_t *cp = (uint8_t *)malloc(sz);
    if (!cp) return -1;
    memcpy(cp, mp3, sz);
    free(g_voice_buf);
    g_voice_buf = cp;
    g_voice_sz = sz;
    g_duck_flag = 1;
    g_voice_reload = 1;
    return 0;
}

void audio_me_set_ducking(int duck) { g_duck_flag = duck ? 1 : 0; }

int audio_init(EngineV2 *e) {
    if (!e) return -1;
    g_sfx_played = 0u;
    g_music_path[0] = '\0';
    g_music_reload = 0;
    g_voice_reload = 0;
#ifdef TARGET_PSP
    if (sceMp3InitResource() >= 0) {
        g_audio_run = 1;
        g_audio_thid = sceKernelCreateThread("fnv_me_audio", me_audio_thread, 0x18, 0x8000, 0, 0);
        if (g_audio_thid >= 0) sceKernelStartThread(g_audio_thid, 0, NULL);
    }
#endif
    g_audio_ready = 1;
    e->radio_station = RADIO_OFF;
    e->music_score = SCORE_TITLE;
    snprintf(e->audio_status, sizeof(e->audio_status), "ME:333MHz SCORE:TITLE");
    return 0;
}

void audio_shutdown(void) {
    g_audio_run = 0;
#ifdef TARGET_PSP
    if (g_audio_thid >= 0) {
        sceKernelWaitThreadEnd(g_audio_thid, NULL);
        sceKernelDeleteThread(g_audio_thid);
        g_audio_thid = -1;
    }
    if (g_audio_ready) sceMp3TermResource();
#endif
    free(g_voice_buf); g_voice_buf = NULL; g_voice_sz = 0u;
    g_audio_ready = 0;
}

void audio_play_sfx(int sfx_id) {
    if (sfx_id <= 0) return;
    g_pending_sfx = sfx_id;
    g_sfx_played++;
}
