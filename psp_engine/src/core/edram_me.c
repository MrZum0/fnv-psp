#include "engine_v2.h"

#ifdef TARGET_PSP
#include <pspge.h>
#include <psppower.h>
#ifdef HAVE_KUBRIDGE
#include <kubridge.h>
#endif
#ifdef HAVE_MCIDCLAN_MIST
#include <me-mist/me-mist.h>
#endif
#endif

#define FNV2_EDRAM_2MB (2u * 1024u * 1024u)
#define FNV2_EDRAM_4MB (4u * 1024u * 1024u)

static uint32_t g_edram_bytes = FNV2_EDRAM_2MB;
static int      g_me_mist_active = 0;
static int      g_edram_requested = 0;

/*
 * CFW-Safe 4 MiB eDRAM & Media Engine Probe:
 *   - ZERO user-mode pspSdkLoadStartModule(..., PSP_MEMORY_PARTITION_KERNEL) calls!
 *   - Queries sceGeEdramGetSize() to auto-detect 4 MiB eDRAM on PPSSPP or when
 *     fnv_edram.prx is configured in CFW seplugins/game.txt or ARK-4 PLUGINS.TXT.
 *   - When compiled with optional kubridge SDK (-DHAVE_KUBRIDGE) and cfg->edram_4mb_prx==1,
 *     safely attempts kuKernelLoadModule() without crashing non-kubridge CFWs.
 */
uint32_t edram_me_init(const EngineCfg *cfg) {
    g_me_mist_active = 0;
    g_edram_requested = (cfg && cfg->edram_4mb_prx) ? 1 : 0;
#ifdef TARGET_PSP
    uint32_t reported = (uint32_t)sceGeEdramGetSize();
#ifdef HAVE_KUBRIDGE
    if (g_edram_requested && reported < FNV2_EDRAM_4MB) {
        SceUID mod = kuKernelLoadModule("ms0:/PSP/GAME/FNVPSP/fnv_edram.prx", 0, NULL);
        if (mod >= 0) {
            int status = 0;
            sceKernelStartModule(mod, 0, NULL, &status, NULL);
            reported = (uint32_t)sceGeEdramGetSize();
        }
    }
#endif
    g_edram_bytes = (reported >= FNV2_EDRAM_4MB) ? FNV2_EDRAM_4MB : FNV2_EDRAM_2MB;
    gfx_set_vram_limit(g_edram_bytes);
#ifdef HAVE_MCIDCLAN_MIST
    if (cfg && cfg->me_mist && meMistInit() >= 0) {
        g_me_mist_active = 1;
    }
#endif
#else
    g_edram_bytes = g_edram_requested ? FNV2_EDRAM_4MB : FNV2_EDRAM_2MB;
#endif
    return g_edram_bytes;
}

void edram_me_shutdown(void) {
#if defined(TARGET_PSP) && defined(HAVE_MCIDCLAN_MIST)
    if (g_me_mist_active) {
        meMistExit();
        g_me_mist_active = 0;
    }
#endif
}

uint32_t edram_me_get_bytes(void) { return g_edram_bytes; }

const char *edram_me_label(void) {
    if (g_me_mist_active) return "ME:MIST+VME+AV";
#ifdef TARGET_PSP
    if (g_edram_bytes >= FNV2_EDRAM_4MB) return "ME:AV-HW (4MB)";
    if (g_edram_requested) return "ME:AV-HW (ADD PLUGINS.TXT)";
    return "ME:AV-HW (2MB SAFE)";
#else
    return g_edram_requested ? "ME:HOST-4MB" : "ME:HOST-2MB";
#endif
}

void edram_me_apply_clock(int cpu_222) {
#ifdef TARGET_PSP
    if (cpu_222) scePowerSetClockFrequency(222, 222, 111);
    else         scePowerSetClockFrequency(333, 333, 166);
#else
    (void)cpu_222;
#endif
}
