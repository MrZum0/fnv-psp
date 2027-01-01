#include "engine_me.h"
#include <stdio.h>
#include <string.h>

#ifdef TARGET_PSP
#include <pspkernel.h>
#include <pspge.h>
#include <pspsdk.h>
#ifdef HAVE_MCIDCLAN_MIST
#include <me-core-mapper/me-core-mapper.h>
#include <me-mist/me-mist.h>
#endif
#endif

#define FNV_EDRAM_2MB (2u * 1024u * 1024u)
#define FNV_EDRAM_4MB (4u * 1024u * 1024u)

/*
 * 64-byte cache-line-aligned uncached command packet for SC <-> ME communication.
 * Keeping every shared field inside its own 64-byte line prevents Allegrex DCache
 * writeback eviction from clobbering Media Engine completion flags (oot-PSP rule!).
 */
typedef struct __attribute__((aligned(64))) MeJobPacket {
    volatile uint32_t job_kind;
    volatile uint32_t status;
    uintptr_t         arg0;
    uintptr_t         arg1;
    uintptr_t         arg2;
    uintptr_t         arg3;
    uint32_t          u0;
    uint32_t          u1;
    uint32_t          result;
    uint32_t          pad[7];
} MeJobPacket;

static MeJobPacket   g_me_pkt __attribute__((aligned(64)));
static MeBackendMode g_me_mode = ME_MODE_HOST_EMU;
static uint32_t      g_edram_bytes = FNV_EDRAM_2MB;
static uint32_t      g_me_jobs_done = 0;

#ifdef TARGET_PSP
static SceUID g_edram_prx_uid = -1;
#endif

/* ============================================================================
 * PURE CORE KERNELS (Safe on BOTH Allegrex SC AND bare-metal 333 MHz ME Core!)
 * ============================================================================ */

static void kernel_swizzle_tex_16x8(const uint8_t *src, uint8_t *dst,
                                    uint32_t width_bytes, uint32_t height) {
    if (!src || !dst || width_bytes < 16u || height < 8u ||
        (width_bytes & 15u) != 0u || (height & 7u) != 0u) {
        if (src && dst && width_bytes > 0u && height > 0u) {
            memcpy(dst, src, (size_t)width_bytes * (size_t)height);
        }
        return;
    }
    uint32_t row_blocks = width_bytes >> 4;
    uint32_t col_blocks = height >> 3;
    uint8_t *out = dst;
    for (uint32_t by = 0; by < col_blocks; by++) {
        const uint8_t *row_base = src + (by * 8u) * width_bytes;
        for (uint32_t bx = 0; bx < row_blocks; bx++) {
            const uint8_t *tile = row_base + bx * 16u;
            for (uint32_t y = 0; y < 8u; y++) {
                const uint32_t *s32 = (const uint32_t *)(tile + y * width_bytes);
                uint32_t *d32 = (uint32_t *)out;
                d32[0] = s32[0];
                d32[1] = s32[1];
                d32[2] = s32[2];
                d32[3] = s32[3];
                out += 16;
            }
        }
    }
}

static uint32_t kernel_frustum_clip_aabb(const float planes[6][4],
                                         const float eye[3],
                                         const float detail_dist[3],
                                         const MeFrustumClipBox *boxes,
                                         uint8_t *vis_out,
                                         uint32_t count) {
    uint32_t vis = 0;
    float dsq[3] = {
        detail_dist[0] * detail_dist[0],
        detail_dist[1] * detail_dist[1],
        detail_dist[2] * detail_dist[2]
    };
    for (uint32_t i = 0; i < count; i++) {
        const MeFrustumClipBox *b = &boxes[i];
        uint8_t dg = (b->detail_group < 3u) ? b->detail_group : 0u;
        float cx = 0.5f * (b->min_x + b->max_x);
        float cy = 0.5f * (b->min_y + b->max_y);
        float cz = 0.5f * (b->min_z + b->max_z);
        float dx = cx - eye[0];
        float dy = cy - eye[1];
        float dz = cz - eye[2];
        if (dx * dx + dy * dy + dz * dz > dsq[dg]) {
            vis_out[i] = 0;
            continue;
        }
        uint8_t inside = 1;
        for (int p = 0; p < 6; p++) {
            float a = planes[p][0], bp = planes[p][1], c = planes[p][2], d = planes[p][3];
            float px = (a >= 0.0f) ? b->max_x : b->min_x;
            float py = (bp >= 0.0f) ? b->max_y : b->min_y;
            float pz = (c >= 0.0f) ? b->max_z : b->min_z;
            if (a * px + bp * py + c * pz + d < 0.0f) {
                inside = 0;
                break;
            }
        }
        vis_out[i] = inside;
        vis += inside;
    }
    return vis;
}

/* 16-sample-block fixed-point Q15 envelope mixer (matches VME 4-PE 16-sample pipeline layout!) */
static void kernel_vme_mix_q15_block16(int32_t *accum_stereo,
                                       const int16_t *mono_pcm,
                                       uint32_t sample_count,
                                       int32_t gain_q8) {
    uint32_t i = 0;
    for (; i + 16u <= sample_count; i += 16u) {
        for (uint32_t k = 0; k < 16u; k++) {
            int32_t v = ((int32_t)mono_pcm[i + k] * gain_q8) >> 8;
            accum_stereo[(i + k) * 2 + 0] += v;
            accum_stereo[(i + k) * 2 + 1] += v;
        }
    }
    for (; i < sample_count; i++) {
        int32_t v = ((int32_t)mono_pcm[i] * gain_q8) >> 8;
        accum_stereo[i * 2 + 0] += v;
        accum_stereo[i * 2 + 1] += v;
    }
}

#if defined(TARGET_PSP) && defined(HAVE_MCIDCLAN_MIST)
/* Bare-metal Media Engine MIST task entry executed directly on the 2nd 333 MHz CPU! */
static void me_mist_worker_entry(void) {
    MeJobPacket *pkt = (MeJobPacket *)((uintptr_t)&g_me_pkt | 0x40000000u);
    if (pkt->job_kind == 1u) {
        kernel_swizzle_tex_16x8((const uint8_t *)pkt->arg0, (uint8_t *)pkt->arg1, pkt->u0, pkt->u1);
        pkt->result = 1u;
    } else if (pkt->job_kind == 2u) {
        const float (*planes)[4] = (const float (*)[4])pkt->arg0;
        const float *eye_and_dist = (const float *)pkt->arg1;
        const MeFrustumClipBox *boxes = (const MeFrustumClipBox *)pkt->arg2;
        uint8_t *vis = (uint8_t *)pkt->arg3;
        pkt->result = kernel_frustum_clip_aabb(planes, eye_and_dist, eye_and_dist + 3, boxes, vis, pkt->u0);
    } else if (pkt->job_kind == 3u) {
        kernel_vme_mix_q15_block16((int32_t *)pkt->arg0, (const int16_t *)pkt->arg1, pkt->u0, (int32_t)pkt->u1);
        pkt->result = pkt->u0;
    }
    pkt->status = 2u;
}
#endif

/* ============================================================================
 * 4 MiB SLIM / 3000 eDRAM UNLOCK (`fnv_edram.prx`) & ME LIFECYCLE
 * ============================================================================ */

uint32_t me_unlock_4mb_edram(const char *eboot_path) {
#ifdef TARGET_PSP
    uint32_t reported = (uint32_t)sceGeEdramGetSize();
    if (reported >= FNV_EDRAM_4MB) {
        g_edram_bytes = FNV_EDRAM_4MB;
        return g_edram_bytes;
    }
    /* Load our MIT kernel PRX next to EBOOT.PBP (unlocks 4 MiB on PSP-2000/3000/Go/Street!)
     * Verify file presence via sceIoGetstat first so missing PRX never spams kernel loader. */
    const char *candidates[5] = {
        "fnv_edram.prx",
        "ms0:/PSP/GAME/FNVPSP/fnv_edram.prx",
        "ef0:/PSP/GAME/FNVPSP/fnv_edram.prx",
        "disc0:/PSP_GAME/SYSDIR/fnv_edram.prx",
        "disc0:/PSP_GAME/USRDIR/fnv_edram.prx"
    };
    SceIoStat st;
    char rel_buf[256];
    if (eboot_path && eboot_path[0]) {
        const char *sl = strrchr(eboot_path, '/');
        if (sl && (size_t)(sl - eboot_path) + 20u < sizeof(rel_buf)) {
            size_t pre = (size_t)(sl - eboot_path) + 1u;
            memcpy(rel_buf, eboot_path, pre);
            snprintf(rel_buf + pre, sizeof(rel_buf) - pre, "fnv_edram.prx");
            if (sceIoGetstat(rel_buf, &st) >= 0) {
                g_edram_prx_uid = pspSdkLoadStartModule(rel_buf, PSP_MEMORY_PARTITION_KERNEL);
            }
        }
    }
    for (int i = 0; i < 5 && g_edram_prx_uid < 0; i++) {
        if (sceIoGetstat(candidates[i], &st) >= 0) {
            g_edram_prx_uid = pspSdkLoadStartModule(candidates[i], PSP_MEMORY_PARTITION_KERNEL);
        }
    }
    reported = (uint32_t)sceGeEdramGetSize();
    if (reported >= FNV_EDRAM_4MB) {
        g_edram_bytes = FNV_EDRAM_4MB;
    } else {
        g_edram_bytes = (reported >= FNV_EDRAM_2MB) ? reported : FNV_EDRAM_2MB;
    }
    return g_edram_bytes;
#else
    (void)eboot_path;
    /* Host simulation models PSP-2000/3000 4 MiB Slim eDRAM capacity */
    g_edram_bytes = FNV_EDRAM_4MB;
    return g_edram_bytes;
#endif
}

void me_init(const char *eboot_path) {
    memset(&g_me_pkt, 0, sizeof(g_me_pkt));
    g_me_jobs_done = 0;
    me_unlock_4mb_edram(eboot_path);

#ifdef TARGET_PSP
#ifdef HAVE_MCIDCLAN_MIST
    /* Per mcidclan/psp-media-engine-mist README: inject MIST BEFORE loading AV PRX modules! */
    if (meMistInit() >= 0) {
        g_me_mode = ME_MODE_MIST_DUAL;
        return;
    }
#endif
    g_me_mode = ME_MODE_AV_HW_ONLY;
#else
    g_me_mode = ME_MODE_HOST_EMU;
#endif
}

void me_shutdown(void) {
#ifdef TARGET_PSP
#ifdef HAVE_MCIDCLAN_MIST
    if (g_me_mode == ME_MODE_MIST_DUAL) {
        meMistExit();
    }
#endif
    if (g_edram_prx_uid >= 0) {
        int st = 0;
        sceKernelStopModule(g_edram_prx_uid, 0, NULL, &st, NULL);
        sceKernelUnloadModule(g_edram_prx_uid);
        g_edram_prx_uid = -1;
    }
#endif
    g_me_mode = ME_MODE_HOST_EMU;
}

uint32_t me_get_edram_bytes(void) {
    return g_edram_bytes;
}

MeBackendMode me_get_mode(void) {
    return g_me_mode;
}

const char *me_get_mode_label(void) {
    switch (g_me_mode) {
        case ME_MODE_MIST_DUAL:  return "ME:MIST+VME+AV";
        case ME_MODE_AV_HW_ONLY: return "ME:AV-HW(333M)";
        default:                 return "ME:HOST-SIM";
    }
}

uint32_t me_get_jobs_completed(void) {
    return g_me_jobs_done;
}

void me_dispatch_swizzle_tex(const uint8_t *src, uint8_t *dst, uint32_t width_bytes, uint32_t height) {
    if (!src || !dst || width_bytes == 0u || height == 0u) return;
#if defined(TARGET_PSP) && defined(HAVE_MCIDCLAN_MIST)
    if (g_me_mode == ME_MODE_MIST_DUAL) {
        uint32_t total = width_bytes * height;
        sceKernelDcacheWritebackInvalidateRange((void *)src, (int)((total + 63u) & ~63u));
        sceKernelDcacheWritebackInvalidateRange(dst, (int)((total + 63u) & ~63u));
        MeJobPacket *pkt = (MeJobPacket *)((uintptr_t)&g_me_pkt | 0x40000000u);
        pkt->job_kind = 1u;
        pkt->status = 1u;
        pkt->arg0 = (uintptr_t)src;
        pkt->arg1 = (uintptr_t)dst;
        pkt->u0 = width_bytes;
        pkt->u1 = height;
        meMistExec((void *)me_mist_worker_entry);
        meMistWait();
        g_me_jobs_done++;
        return;
    }
#endif
    kernel_swizzle_tex_16x8(src, dst, width_bytes, height);
    g_me_jobs_done++;
}

uint32_t me_dispatch_frustum_clip(const float planes[6][4],
                                  const float eye[3],
                                  const float detail_dist[3],
                                  const MeFrustumClipBox *boxes,
                                  uint8_t *vis_out,
                                  uint32_t count) {
    if (!planes || !eye || !detail_dist || !boxes || !vis_out || count == 0u) return 0u;
#if defined(TARGET_PSP) && defined(HAVE_MCIDCLAN_MIST)
    if (g_me_mode == ME_MODE_MIST_DUAL) {
        static float s_planes[6][4] __attribute__((aligned(64)));
        static float s_eye_dist[6] __attribute__((aligned(64)));
        memcpy(s_planes, planes, sizeof(s_planes));
        s_eye_dist[0] = eye[0]; s_eye_dist[1] = eye[1]; s_eye_dist[2] = eye[2];
        s_eye_dist[3] = detail_dist[0]; s_eye_dist[4] = detail_dist[1]; s_eye_dist[5] = detail_dist[2];
        sceKernelDcacheWritebackInvalidateRange(s_planes, sizeof(s_planes));
        sceKernelDcacheWritebackInvalidateRange(s_eye_dist, sizeof(s_eye_dist));
        sceKernelDcacheWritebackInvalidateRange((void *)boxes, (int)((count * sizeof(MeFrustumClipBox) + 63u) & ~63u));
        sceKernelDcacheWritebackInvalidateRange(vis_out, (int)((count + 63u) & ~63u));
        MeJobPacket *pkt = (MeJobPacket *)((uintptr_t)&g_me_pkt | 0x40000000u);
        pkt->job_kind = 2u;
        pkt->status = 1u;
        pkt->arg0 = (uintptr_t)s_planes;
        pkt->arg1 = (uintptr_t)s_eye_dist;
        pkt->arg2 = (uintptr_t)boxes;
        pkt->arg3 = (uintptr_t)vis_out;
        pkt->u0 = count;
        meMistExec((void *)me_mist_worker_entry);
        meMistWait();
        g_me_jobs_done++;
        return pkt->result;
    }
#endif
    uint32_t vis = kernel_frustum_clip_aabb(planes, eye, detail_dist, boxes, vis_out, count);
    g_me_jobs_done++;
    return vis;
}

void me_dispatch_vme_mix_q15(int32_t *accum_stereo,
                             const int16_t *mono_pcm,
                             uint32_t sample_count,
                             int32_t gain_q8) {
    if (!accum_stereo || !mono_pcm || sample_count == 0u) return;
#if defined(TARGET_PSP) && defined(HAVE_MCIDCLAN_MIST)
    if (g_me_mode == ME_MODE_MIST_DUAL && sample_count >= 128u) {
        sceKernelDcacheWritebackInvalidateRange(accum_stereo, (int)((sample_count * 8u + 63u) & ~63u));
        sceKernelDcacheWritebackInvalidateRange((void *)mono_pcm, (int)((sample_count * 2u + 63u) & ~63u));
        MeJobPacket *pkt = (MeJobPacket *)((uintptr_t)&g_me_pkt | 0x40000000u);
        pkt->job_kind = 3u;
        pkt->status = 1u;
        pkt->arg0 = (uintptr_t)accum_stereo;
        pkt->arg1 = (uintptr_t)mono_pcm;
        pkt->u0 = sample_count;
        pkt->u1 = (uint32_t)gain_q8;
        meMistExec((void *)me_mist_worker_entry);
        meMistWait();
        g_me_jobs_done++;
        return;
    }
#endif
    kernel_vme_mix_q15_block16(accum_stereo, mono_pcm, sample_count, gain_q8);
    g_me_jobs_done++;
}
