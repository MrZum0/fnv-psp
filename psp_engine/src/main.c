#ifdef TARGET_PSP

#include "engine_types.h"
#include <pspkernel.h>
#include <pspctrl.h>
#include <psppower.h>
#include <pspdisplay.h>
#include <psputility.h>
#include <psputility_avmodules.h>
#include <stdio.h>

PSP_MODULE_INFO("FNV_PSP", 0, 0, 21);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-2048); /* Leave 2 MB headroom for PSP Media Engine AV PRX modules (62 MB user heap!) */

static volatile int g_exit_requested = 0;

void engine_apply_cpu_clock(int mhz_222) {
    if (mhz_222) {
        scePowerSetClockFrequency(222, 222, 111);
    } else {
        scePowerSetClockFrequency(333, 333, 166);
    }
}

static int exit_callback(int arg1, int arg2, void *common) {
    (void)arg1; (void)arg2; (void)common;
    g_exit_requested = 1;
    return 0;
}

static int callback_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void) {
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
}

int main(int argc, char **argv) {
    setup_callbacks();
    /* Lock PSP-2000/3000 to full 333 MHz CPU / 166 MHz bus (toggleable to 222 MHz in Pause Menu!) */
    engine_apply_cpu_clock(0);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    /* v0.21.0: Unlock full 4 MiB Slim/3000 eDRAM (`fnv_edram.prx`) & init mcidclan MIST ME BEFORE
     * loading Sony AV modules (per mcidclan/psp-media-engine-mist README & oot-PSP dvemgr order!) */
    me_init((argc > 0 && argv) ? argv[0] : NULL);

    /* Load Sony PSP 333 MHz Media Engine AV PRX modules using official PSPSDK 3.xx+/6.xx API
     * (with 2.xx sceUtilityLoadAvModule fallback for maximum PSP-2000/3000 & PPSSPP compatibility!) */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) {
        sceUtilityLoadAvModule(PSP_AV_MODULE_AVCODEC);
    }
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) {
        sceUtilityLoadAvModule(PSP_AV_MODULE_MP3);
    }
    if (sceUtilityLoadModule(PSP_MODULE_AV_MPEGBASE) < 0) {
        sceUtilityLoadAvModule(PSP_AV_MODULE_MPEGBASE);
    }

    static EngineState g_state;
    engine_init_defaults(&g_state);
    engine_audio_init();
    engine_gfx_init(); /* Init GU & dynamic 4MB/2MB eDRAM texture cache before loading .ptex assets */
    engine_resolve_and_load_assets(&g_state);
    engine_apply_cpu_clock(g_state.cfg_clock_222);

    const uint64_t target_us = 33333ull; /* 30 FPS target frame pacing */
    uint64_t prev_us = sceKernelGetSystemTimeWide();
    g_state.fps_smoothed = 30.0f;

    while (g_state.running && !g_exit_requested) {
        uint64_t now_us = sceKernelGetSystemTimeWide();
        float dt = (float)(now_us - prev_us) / 1000000.0f;
        if (dt < 0.001f) dt = 0.001f;
        if (dt > 0.1f) dt = 0.1f;
        prev_us = now_us;

        float inst_fps = 1.0f / dt;
        g_state.fps_smoothed = g_state.fps_smoothed * 0.90f + inst_fps * 0.10f;

        InputState in;
        engine_input_read_psp(&g_state.cfg, &in);
        engine_step_simulation(&g_state, &in, dt);
        engine_gfx_render_frame(&g_state);
        g_state.frame_count++;

        uint64_t frame_us = sceKernelGetSystemTimeWide() - now_us;
        g_state.perf_frame_us_cur = (uint32_t)frame_us;
        if ((uint32_t)frame_us > g_state.perf_frame_us_max) {
            g_state.perf_frame_us_max = (uint32_t)frame_us;
        }
        if (frame_us < target_us) {
            sceKernelDelayThread((SceUInt)(target_us - frame_us));
        }
    }

    engine_free_assets(&g_state);
    media_shutdown();
    engine_audio_shutdown();
    engine_gfx_shutdown();
    sceUtilityUnloadModule(PSP_MODULE_AV_MPEGBASE);
    sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
    sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    me_shutdown();
    sceKernelExitGame();
    return 0;
}

#endif /* TARGET_PSP */
