#ifndef FNV_ENGINE_ME_H
#define FNV_ENGINE_ME_H

#include <stdint.h>
#include <stddef.h>

/*
 * Fallout: New Vegas PSP — Three-Pipeline Media Engine (ME + MIST + VME) & 4 MiB eDRAM Bridge (v0.21.0)
 *
 * Implements the PSP hardware lessons from TheMrIron2's PSP Survival Guide,
 * mcidclan/psp-media-engine-custom-core, mcidclan/psp-media-engine-mist, and z2442/oot-PSP:
 *   1. Loads optional `fnv_edram.prx` at startup to unlock the full 4 MiB (0x00400000) hardware
 *      GE eDRAM on PSP-2000/3000/Go/Street (auto-falls back to 2 MiB on PSP-1000 & PPSSPP).
 *   2. Provides a 64-byte cache-line-aligned, uncached-safe (`0x40000000`) Media Engine job ring
 *      for three real parallel workloads:
 *        - ME_JOB_SWIZZLE_TEX  : Parallel 16x8 PSP GE hardware texture swizzling (oot-PSP pattern)
 *        - ME_JOB_FRUSTUM_CLIP : Parallel 6-plane AABB + detailGroup frustum clipping (re4-psp pattern)
 *        - ME_JOB_VME_MIX_Q15  : 16-sample-block Q15 fixed-point SFX mixing (sf64-psp VME layout)
 *   3. Coexists cleanly with Sony's official AV PRX modules (`sceMp3`/`sceMpeg`) via mcidclan's
 *      MIST syscall injection when built with `-DHAVE_MCIDCLAN_MIST=1`, while remaining 100%
 *      plug-and-play in standard user-mode EBOOT on every PSP & PPSSPP!
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum MeBackendMode {
    ME_MODE_HOST_EMU   = 0, /* Host desktop test build */
    ME_MODE_AV_HW_ONLY = 1, /* PSP User Mode: Sony official 333 MHz ME AV (sceMp3 + sceMpeg) */
    ME_MODE_MIST_DUAL  = 2  /* PSP Dual-Core: mcidclan MIST ME + VME custom tasks + Sony AV */
} MeBackendMode;

typedef struct MeFrustumClipBox {
    float   min_x, min_y, min_z;
    float   max_x, max_y, max_z;
    uint8_t detail_group;
    uint8_t pad[3];
} MeFrustumClipBox;

/* Call BEFORE sceUtilityLoadModule(AV) per mcidclan/psp-media-engine-mist guidelines! */
void          me_init(const char *eboot_path);
void          me_shutdown(void);

/* 4 MiB Slim/3000 GE eDRAM unlock via fnv_edram.prx; returns active VRAM size in bytes (2MB or 4MB). */
uint32_t      me_unlock_4mb_edram(const char *eboot_path);
uint32_t      me_get_edram_bytes(void);

MeBackendMode me_get_mode(void);
const char   *me_get_mode_label(void);
uint32_t      me_get_jobs_completed(void);

/* Job 1: PSP GE 16-byte x 8-row hardware texture swizzle (runs on ME under MIST, SC fallback otherwise) */
void me_dispatch_swizzle_tex(const uint8_t *src, uint8_t *dst, uint32_t width_bytes, uint32_t height);

/* Job 2: 6-plane homogeneous AABB frustum + 3-tier detailGroup clipping (returns visible count) */
uint32_t me_dispatch_frustum_clip(const float planes[6][4],
                                  const float eye[3],
                                  const float detail_dist[3],
                                  const MeFrustumClipBox *boxes,
                                  uint8_t *vis_out,
                                  uint32_t count);

/* Job 3: 16-sample-block Q15 fixed-point SFX mix accumulation (VME PE-aligned 16-sample pipeline) */
void me_dispatch_vme_mix_q15(int32_t *accum_stereo,
                             const int16_t *mono_pcm,
                             uint32_t sample_count,
                             int32_t gain_q8);

#ifdef __cplusplus
}
#endif

#endif /* FNV_ENGINE_ME_H */
