#include "engine_types.h"
#include <math.h>
#include <string.h>

/*
 * Real PSP Audio Mixer & Low-Latency Procedural SFX Synthesizer (v0.4.0).
 * On PSP hardware (TARGET_PSP), reserves a hardware stereo PCM channel via
 * sceAudioChReserve and runs a dedicated background audio thread mixing up to
 * 6 concurrent SFX voices (gunfire, V.A.T.S. chimes, UI blips, Stimpak, level-up,
 * hit-marker, reload, footsteps) without blocking the 30 FPS GU render thread.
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

#ifdef TARGET_PSP
static int g_audio_ch = -1;
static SceUID g_audio_thid = -1;
static int16_t __attribute__((aligned(64))) g_mix_buf[AUDIO_BUF_SAMPLES * 2];
#endif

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
            /* Warm western major triad arpeggio */
            float f = (t < 0.16f) ? 330.0f : ((t < 0.32f) ? 440.0f : 554.37f);
            return sinf(t * 6.283185f * f) * env * v->vol;
        }
        case SFX_DOOR:
            return sinf(t * 6.283185f * (140.0f - t * 260.0f)) * env * v->vol;
        default:
            return 0.0f;
    }
}

void audio_render_block(int16_t *stereo_out, int frames) {
    const float dt = 1.0f / (float)AUDIO_SAMPLE_RATE;
    for (int i = 0; i < frames; i++) {
        float acc = 0.0f;
        for (int v = 0; v < MAX_SFX_VOICES; v++) {
            if (!g_voices[v].active) continue;
            acc += synth_sample(&g_voices[v]);
            g_voices[v].pos += dt;
            if (g_voices[v].pos >= g_voices[v].dur) g_voices[v].active = 0;
        }
        if (acc > 0.95f) acc = 0.95f;
        if (acc < -0.95f) acc = -0.95f;
        int16_t s = (int16_t)(acc * 30000.0f);
        stereo_out[i * 2 + 0] = s;
        stereo_out[i * 2 + 1] = s;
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
