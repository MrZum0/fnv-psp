#ifndef FNV_PSP_VFPU_MATH_H
#define FNV_PSP_VFPU_MATH_H

/*
 * Allegrex VFPU Hardware Math & 16-Byte Memory Acceleration (v0.21.0)
 * Based on Sony PSP Allegrex VFPU ISA, PSPSDK pspgum_vfpu, DaedalusX64 FastMemcpyPSP,
 * and TheMrIron2's PSP Survival Guide (eliminates software double-precision libm traps!).
 *
 * VFPU trig units: 1 full turn (2*pi rad) = 4.0 in VFPU units, so x_vfpu = x_rad * (2 / pi).
 */

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

#define FNV_TWO_OVER_PI 0.636619772f

#ifdef TARGET_PSP

static inline float fnv_vfpu_sinf(float rad) {
    float res;
    float scaled = rad * FNV_TWO_OVER_PI;
    __asm__ volatile (
        "mtv   %1, S000\n"
        "vsin.s S000, S000\n"
        "mfv   %0, S000\n"
        : "=r"(res)
        : "r"(scaled)
    );
    return res;
}

static inline float fnv_vfpu_cosf(float rad) {
    float res;
    float scaled = rad * FNV_TWO_OVER_PI;
    __asm__ volatile (
        "mtv   %1, S000\n"
        "vcos.s S000, S000\n"
        "mfv   %0, S000\n"
        : "=r"(res)
        : "r"(scaled)
    );
    return res;
}

static inline void fnv_vfpu_sincosf(float rad, float *out_s, float *out_c) {
    float s, c;
    float scaled = rad * FNV_TWO_OVER_PI;
    __asm__ volatile (
        "mtv   %2, S000\n"
        "vrot.p C010, S000, [s, c]\n"
        "mfv   %0, S010\n"
        "mfv   %1, S011\n"
        : "=r"(s), "=r"(c)
        : "r"(scaled)
    );
    *out_s = s;
    *out_c = c;
}

static inline float fnv_vfpu_sqrtf(float x) {
    if (x <= 0.0f) return 0.0f;
    float res;
    __asm__ volatile (
        "mtv    %1, S000\n"
        "vsqrt.s S000, S000\n"
        "mfv    %0, S000\n"
        : "=r"(res)
        : "r"(x)
    );
    return res;
}

static inline float fnv_vfpu_rsqrtf(float x) {
    if (x <= 1e-12f) return 0.0f;
    float res;
    __asm__ volatile (
        "mtv   %1, S000\n"
        "vrsq.s S000, S000\n"
        "mfv   %0, S000\n"
        : "=r"(res)
        : "r"(x)
    );
    return res;
}

/* DaedalusX64-style VFPU 16-byte quadword memcpy (lv.q / sv.q: 2 insns per 16 bytes vs 8 scalar!) */
static inline void fnv_vfpu_memcpy16(void *dst, const void *src, size_t nbytes) {
    uintptr_t d = (uintptr_t)dst;
    uintptr_t s = (uintptr_t)src;
    if (((d | s) & 15u) != 0u || nbytes < 64u) {
        memcpy(dst, src, nbytes);
        return;
    }
    uint8_t *dp = (uint8_t *)dst;
    const uint8_t *sp = (const uint8_t *)src;
    size_t blocks64 = nbytes >> 6;
    while (blocks64--) {
        __asm__ volatile (
            "lv.q C000,  0(%1)\n"
            "lv.q C010, 16(%1)\n"
            "lv.q C020, 32(%1)\n"
            "lv.q C030, 48(%1)\n"
            "sv.q C000,  0(%0)\n"
            "sv.q C010, 16(%0)\n"
            "sv.q C020, 32(%0)\n"
            "sv.q C030, 48(%0)\n"
            :
            : "r"(dp), "r"(sp)
            : "memory"
        );
        dp += 64;
        sp += 64;
    }
    size_t rem = nbytes & 63u;
    while (rem >= 16u) {
        __asm__ volatile (
            "lv.q C000, 0(%1)\n"
            "sv.q C000, 0(%0)\n"
            :
            : "r"(dp), "r"(sp)
            : "memory"
        );
        dp += 16;
        sp += 16;
        rem -= 16u;
    }
    if (rem > 0u) memcpy(dp, sp, rem);
}

#else /* Host C11 fallback */

static inline float fnv_vfpu_sinf(float rad) { return sinf(rad); }
static inline float fnv_vfpu_cosf(float rad) { return cosf(rad); }
static inline void  fnv_vfpu_sincosf(float rad, float *out_s, float *out_c) {
    *out_s = sinf(rad);
    *out_c = cosf(rad);
}
static inline float fnv_vfpu_sqrtf(float x) { return (x > 0.0f) ? sqrtf(x) : 0.0f; }
static inline float fnv_vfpu_rsqrtf(float x) { return (x > 1e-12f) ? (1.0f / sqrtf(x)) : 0.0f; }
static inline void  fnv_vfpu_memcpy16(void *dst, const void *src, size_t nbytes) {
    memcpy(dst, src, nbytes);
}

#endif /* TARGET_PSP */

#endif /* FNV_PSP_VFPU_MATH_H */
