#include <pspsdk.h>
#include <pspkernel.h>
#include <pspge.h>

/*
 * Fallout: New Vegas PSP — 4 MiB Slim/3000 Hardware eDRAM Unlock PRX (v0.21.0)
 * Open-source (MIT) kernel helper inspired by z2442/oot-PSP dvemgr & mcidclan/edram-0x400000.
 *
 * Sony PSP-2000 (Slim), PSP-3000, PSP Go & PSP Street physically ship 4 MiB (0x00400000)
 * of on-chip Graphics Engine eDRAM VRAM, but firmware boots capped at 2 MiB for PSP-1000
 * compatibility. Loading this tiny kernel module unlocks the full 4 MiB eDRAM on startup
 * so sceGeEdramGetSize() returns 4,194,304 bytes. On PSP-1000 or PPSSPP, loading cleanly
 * no-ops and EBOOT.PBP automatically falls back to 2 MiB eDRAM + 64 MB Main RAM overflow.
 */

PSP_MODULE_INFO("fnv_edram", 0x1006, 1, 0);
PSP_NO_CREATE_MAIN_THREAD();

extern int sceGeEdramSetSizeDriver(int size);
extern int sceGeEdramSetSizeUser(int size);

#define FNV_SLIM_EDRAM_BYTES 0x00400000

int module_start(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    int k1 = pspSdkSetK1(0);
    int res = sceGeEdramSetSizeUser(FNV_SLIM_EDRAM_BYTES);
    if (res < 0) {
        (void)sceGeEdramSetSizeDriver(FNV_SLIM_EDRAM_BYTES);
    }
    pspSdkSetK1(k1);
    return 0;
}

int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    return 0;
}
