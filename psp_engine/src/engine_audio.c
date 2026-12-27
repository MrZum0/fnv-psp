#include "engine_types.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/*
 * PSP Hardware Stereo Audio Mixer + Streamed WAV/PCM Radio New Vegas & Mojave Music Radio (v0.12.0).
 *  - Runs on a dedicated background PSP kernel thread (44.1 kHz stereo via sceAudioChReserve)
 *    with ZERO frame impact on the 30 FPS GU render thread.
 *  - Mixes up to 6 concurrent combat/UI SFX voices + live Pip-Boy Radio station stream:
 *      - Station 0: OFF
 *      - Station 1: Radio New Vegas (streams converted WAV from data/sound/songs/radionv/ or warm retro lounge synth!)
 *      - Station 2: Mojave Music Radio (streams converted WAV from data/music/ or warm western acoustic chord synth!)
 */

#ifdef TARGET_PSP
#include <pspaudio.h>
#include <pspkernel.h>
#endif

#define AUDIO_SAMPLE_RATE 44100
#define AUDIO_BUF_SAMPLES 512
#define MAX_SFX_VOICES    6

typedef struct SfxVoice {
    int   active;
    int   kind;
    float pos;
    float dur;
    float vol;
    uint32_t rng;
} SfxVoice;

static SfxVoice g_voices[MAX_SFX_VOICES];
static int      g_audio_inited = 0;
static volatile int g_audio_running = 0;
static volatile int g_radio_station = 0;
static float    g_radio_time = 0.0f;

/* Optional streamed 16-bit PCM WAV track from Memory Stick / UMD */
static FILE    *g_wav_fp = NULL;
static uint32_t g_wav_data_off = 44;
static uint32_t g_wav_data_len = 0;
static uint32_t g_wav_pos = 0;
static int      g_wav_channels = 1;
static int      g_wav_rate = 22050;
static float    g_wav_step_acc = 0.0f;
static int16_t  g_wav_cur_l = 0, g_wav_cur_r = 0;

#ifdef TARGET_PSP
static int g_audio_ch = -1;
static SceUID g_audio_thid = -1;
static int16_t __attribute__((aligned(64))) g_mix_buf[AUDIO_BUF_SAMPLES * 2];
#endif

static int open_wav_track(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    uint8_t hdr[44];
    if (fread(hdr, 1, 44, fp) != 44 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        fclose(fp);
        return -1;
    }
    uint16_t fmt = (uint16_t)(hdr[20] | (hdr[21] << 8));
    uint16_t ch  = (uint16_t)(hdr[22] | (hdr[23] << 8));
    uint32_t sr  = (uint32_t)(hdr[24] | (hdr[25] << 8) | (hdr[26] << 16) | (hdr[27] << 24));
    uint16_t bps = (uint16_t)(hdr[34] | (hdr[35] << 8));
    uint32_t dlen = (uint32_t)(hdr[40] | (hdr[41] << 8) | (hdr[42] << 16) | (hdr[43] << 24));
    if (fmt != 1 || bps != 16 || (ch != 1 && ch != 2) || sr < 8000 || sr > 48000 || dlen < 64) {
        fclose(fp);
        return -1;
    }
    if (g_wav_fp) fclose(g_wav_fp);
    g_wav_fp = fp;
    g_wav_data_off = 44;
    g_wav_data_len = dlen;
    g_wav_pos = 0;
    g_wav_channels = (int)ch;
    g_wav_rate = (int)sr;
    g_wav_step_acc = 0.0f;
    return 0;
}

void audio_set_radio_station(int station, const char *data_dir) {
    if (station < 0 || station > 2) station = 0;
    g_radio_station = station;
    if (g_wav_fp) {
        fclose(g_wav_fp);
        g_wav_fp = NULL;
    }
    if (station == 0 || !data_dir || !data_dir[0]) return;

    static const char *const kRnvPaths[3] = {
        "%s/sound/songs/radionv/mus_radionv_01.wav",
        "%s/music/radionv.wav",
        "%s/sound/songs/radionv/radio.wav"
    };
    static const char *const kMojavePaths[3] = {
        "%s/music/mojave_music.wav",
        "%s/music/scr_goodsprings.wav",
        "%s/sound/songs/mojave/radio.wav"
    };
    const char *const *list = (station == 1) ? kRnvPaths : kMojavePaths;
    char p[320];
    for (int i = 0; i < 3; i++) {
        snprintf(p, sizeof(p), list[i], data_dir);
        if (open_wav_track(p) == 0) break;
    }
}

void audio_play_sfx(SfxId sfx) {
    int slot = -1;
    for (int i = 0; i < MAX_SFX_VOICES; i++) {
        if (!g_voices[i].active) { slot = i; break; }
    }
    if (slot < 0) slot = 0;
    SfxVoice *v = &g_voices[slot];
    v->kind = (int)sfx;
    v->pos = 0.0f;
    v->rng = 0xA511E9B3u ^ ((uint32_t)sfx * 2654435761u);
    switch (sfx) {
        case SFX_GUNSHOT:  v->dur = 0.14f; v->vol = 0.65f; break;
        case SFX_VATS_IN:  v->dur = 0.18f; v->vol = 0.45f; break;
        case SFX_VATS_OUT: v->dur = 0.14f; v->vol = 0.40f; break;
        case SFX_UI_TICK:  v->dur = 0.04f; v->vol = 0.30f; break;
        case SFX_HIT:      v->dur = 0.06f; v->vol = 0.50f; break;
        case SFX_STIMPAK:  v->dur = 0.25f; v->vol = 0.42f; break;
        case SFX_RELOAD:   v->dur = 0.16f; v->vol = 0.40f; break;
        case SFX_LEVELUP:  v->dur = 0.55f; v->vol = 0.55f; break;
        case SFX_DOOR:     v->dur = 0.20f; v->vol = 0.45f; break;
        default:           v->dur = 0.08f; v->vol = 0.30f; break;
    }
    v->active = 1;
}

static float synth_sample(SfxVoice *v) {
    float t = v->pos;
    float env = 1.0f - (t / v->dur);
    if (env <= 0.0f) { v->active = 0; return 0.0f; }

    v->rng = v->rng * 1664525u + 1013904223u;
    float noise = ((float)((int32_t)(v->rng >> 8) & 0xFFFF) / 32768.0f) - 1.0f;

    switch ((SfxId)v->kind) {
        case SFX_GUNSHOT: {
            float crack = noise * env * env;
            float punch = sinf(t * 6.283185f * (150.0f - t * 650.0f)) * env * 0.6f;
            return (crack + punch) * v->vol;
        }
        case SFX_VATS_IN:
            return sinf(t * 6.283185f * (520.0f + t * 1800.0f)) * env * v->vol;
        case SFX_VATS_OUT:
            return sinf(t * 6.283185f * (780.0f - t * 2200.0f)) * env * v->vol;
        case SFX_UI_TICK:
            return sinf(t * 6.283185f * 1350.0f) * env * v->vol;
        case SFX_HIT:
            return sinf(t * 6.283185f * 920.0f) * env * env * v->vol;
        case SFX_STIMPAK:
            return (noise * 0.6f + sinf(t * 6.283185f * 680.0f) * 0.4f) * env * v->vol;
        case SFX_RELOAD:
            return (t < 0.04f || (t > 0.09f && t < 0.13f)) ? noise * 0.65f * v->vol : 0.0f;
        case SFX_LEVELUP: {
            float f = (t < 0.16f) ? 330.0f : ((t < 0.32f) ? 440.0f : 554.37f);
            return sinf(t * 6.283185f * f) * env * v->vol;
        }
        case SFX_DOOR:
            return sinf(t * 6.283185f * (140.0f - t * 260.0f)) * env * v->vol;
        default:
            return 0.0f;
    }
}

static void radio_next_sample(float dt, float *out_l, float *out_r) {
    int st = g_radio_station;
    if (st == 0) { *out_l = 0.0f; *out_r = 0.0f; return; }

    if (g_wav_fp) {
        g_wav_step_acc += (float)g_wav_rate / (float)AUDIO_SAMPLE_RATE;
        while (g_wav_step_acc >= 1.0f) {
            g_wav_step_acc -= 1.0f;
            int frame_bytes = g_wav_channels * 2;
            if (g_wav_pos + (uint32_t)frame_bytes > g_wav_data_len) {
                fseek(g_wav_fp, (long)g_wav_data_off, SEEK_SET);
                g_wav_pos = 0;
            }
            int16_t raw[2] = { 0, 0 };
            if (fread(raw, 2, (size_t)g_wav_channels, g_wav_fp) == (size_t)g_wav_channels) {
                g_wav_cur_l = raw[0];
                g_wav_cur_r = (g_wav_channels == 2) ? raw[1] : raw[0];
                g_wav_pos += (uint32_t)frame_bytes;
            }
        }
        *out_l = ((float)g_wav_cur_l / 32768.0f) * 0.28f;
        *out_r = ((float)g_wav_cur_r / 32768.0f) * 0.28f;
        return;
    }

    /* Warm Mojave Western acoustic/lounge radio synthesizer when WAV tracks aren't extracted */
    g_radio_time += dt;
    float t = g_radio_time;
    int bar = ((int)(t * 0.65f)) & 7;
    float beat_t = fmodf(t * 1.30f, 1.0f);
    float pluck = expf(-beat_t * 4.5f);
    static const float kRnvRoots[8] = { 130.81f, 164.81f, 196.00f, 174.61f, 146.83f, 196.00f, 130.81f, 146.83f };
    static const float kMojRoots[8] = { 110.00f, 146.83f, 164.81f, 130.81f, 110.00f, 130.81f, 146.83f, 164.81f };
    float root = (st == 1) ? kRnvRoots[bar] : kMojRoots[bar];
    float third = root * ((st == 1) ? 1.25f : 1.189f);
    float fifth = root * 1.50f;
    float sig = (sinf(t * 6.283185f * root) * 0.45f +
                 sinf(t * 6.283185f * third) * 0.30f * pluck +
                 sinf(t * 6.283185f * fifth) * 0.25f * pluck) * 0.14f;
    *out_l = sig;
    *out_r = sig;
}

void audio_render_block(int16_t *stereo_out, int frames) {
    const float dt = 1.0f / (float)AUDIO_SAMPLE_RATE;
    for (int i = 0; i < frames; i++) {
        float rl = 0.0f, rr = 0.0f;
        radio_next_sample(dt, &rl, &rr);
        float sfx_acc = 0.0f;
        for (int v = 0; v < MAX_SFX_VOICES; v++) {
            if (!g_voices[v].active) continue;
            sfx_acc += synth_sample(&g_voices[v]);
            g_voices[v].pos += dt;
            if (g_voices[v].pos >= g_voices[v].dur) g_voices[v].active = 0;
        }
        float l = sfx_acc + rl;
        float r = sfx_acc + rr;
        if (l > 0.95f) l = 0.95f;
        if (l < -0.95f) l = -0.95f;
        if (r > 0.95f) r = 0.95f;
        if (r < -0.95f) r = -0.95f;
        stereo_out[i * 2 + 0] = (int16_t)(l * 30000.0f);
        stereo_out[i * 2 + 1] = (int16_t)(r * 30000.0f);
    }
}

#ifdef TARGET_PSP
static int audio_thread_fn(SceSize args, void *argp) {
    (void)args; (void)argp;
    while (g_audio_running) {
        audio_render_block(g_mix_buf, AUDIO_BUF_SAMPLES);
        sceAudioOutputPannedBlocking(g_audio_ch, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, g_mix_buf);
    }
    return 0;
}
#endif

void engine_audio_init(void) {
    if (g_audio_inited) return;
    memset(g_voices, 0, sizeof(g_voices));
    g_audio_inited = 1;
    g_audio_running = 1;
#ifdef TARGET_PSP
    g_audio_ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, AUDIO_BUF_SAMPLES, PSP_AUDIO_FORMAT_STEREO);
    if (g_audio_ch >= 0) {
        g_audio_thid = sceKernelCreateThread("fnv_audio", audio_thread_fn, 0x12, 0x10000, 0, NULL);
        if (g_audio_thid >= 0) sceKernelStartThread(g_audio_thid, 0, NULL);
    }
#endif
}

void engine_audio_shutdown(void) {
    if (!g_audio_inited) return;
    g_audio_running = 0;
    if (g_wav_fp) { fclose(g_wav_fp); g_wav_fp = NULL; }
#ifdef TARGET_PSP
    if (g_audio_thid >= 0) {
        sceKernelWaitThreadEnd(g_audio_thid, NULL);
        sceKernelDeleteThread(g_audio_thid);
        g_audio_thid = -1;
    }
    if (g_audio_ch >= 0) {
        sceAudioChRelease(g_audio_ch);
        g_audio_ch = -1;
    }
#endif
    g_audio_inited = 0;
}
