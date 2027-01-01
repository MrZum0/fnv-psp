#ifdef TARGET_PSP

#include "engine_v2.h"

#include <pspkernel.h>
#include <pspctrl.h>
#include <psppower.h>
#include <psputility.h>
#include <psputility_avmodules.h>
#include <string.h>

PSP_MODULE_INFO("FNV_PSP", 0, 2, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-2048); /* 62 MB user heap + 2 MB headroom for AV PRX modules */

static volatile int g_exit_flag = 0;

static int exit_cb(int a1, int a2, void *common) {
    (void)a1; (void)a2; (void)common;
    g_exit_flag = 1;
    return 0;
}

static int cb_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    int cbid = sceKernelCreateCallback("Exit Callback", exit_cb, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void) {
    int thid = sceKernelCreateThread("fnv_cb", cb_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
}

static EngineV2 g_engine;

int main(int argc, char **argv) {
    setup_callbacks();
    scePowerSetClockFrequency(333, 333, 166);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    sceKernelDcacheWritebackInvalidateAll();

    memset(&g_engine, 0, sizeof(g_engine));
    engine_boot_sequence(&g_engine, (argc > 0 && argv) ? argv[0] : NULL);

    const uint64_t target_us = 33333ull; /* Locked 30 FPS pacing */
    uint64_t prev_us = sceKernelGetSystemTimeWide();
    g_engine.fps_smoothed = 30.0f;

    while (!g_exit_flag && !g_engine.exit_requested) {
        uint64_t t0 = sceKernelGetSystemTimeWide();
        uint64_t elapsed = (t0 > prev_us) ? (t0 - prev_us) : target_us;
        prev_us = t0;
        float dt = (float)elapsed * 0.000001f;
        if (dt < 0.004f) dt = 0.004f;
        if (dt > 0.066f) dt = 0.066f;
        g_engine.dt_sec = dt;

        PadSnapshot pad;
        input_poll_pad(&g_engine, &pad);
        input_map_frame(&g_engine, &pad);

        if (g_engine.actions.perf_toggle) g_engine.perf_monitor ^= 1;

        if (g_engine.mode == MODE_NO_DATA_DIAG) {
            if (g_engine.actions.pause) {
                /* Launch clean built-in diagnostic room (floor + walls + Doc Mitchell) instead of empty void (#19) */
                gameplay_init(&g_engine);
                world_load_diagnostic_room(&g_engine);
                g_engine.mode = MODE_PLAY;
                engine_toast(&g_engine, "DIAGNOSTIC ROOM (NO RETAIL PACKS)");
            }
            gfx_draw_boot_console(&g_engine);
        } else {
            gameplay_step(&g_engine, dt);
            world_step_frame(&g_engine, dt);
            audio_step(&g_engine, dt);
            gfx_render_frame(&g_engine);
        }

        uint64_t t1 = sceKernelGetSystemTimeWide();
        g_engine.perf_cpu_us = (uint32_t)(t1 - t0);
        if (t1 - t0 < target_us) {
            sceKernelDelayThread((SceUInt)(target_us - (t1 - t0)));
        }
        uint64_t t2 = sceKernelGetSystemTimeWide();
        g_engine.perf_frame_us = (uint32_t)(t2 - t0);
        float inst_fps = (g_engine.perf_frame_us > 1000u)
                         ? (1000000.0f / (float)g_engine.perf_frame_us) : 30.0f;
        if (inst_fps > 30.0f) inst_fps = 30.0f;
        g_engine.fps_smoothed = g_engine.fps_smoothed * 0.85f + inst_fps * 0.15f;
        g_engine.frame_count++;
    }

    audio_shutdown();
    gfx_shutdown();
    pak_vfs_unmount(&g_engine.vfs);
    sceUtilityUnloadModule(PSP_MODULE_AV_MPEGBASE);
    sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
    sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    edram_me_shutdown();
    sceKernelExitGame();
    return 0;
}

#endif /* TARGET_PSP */
