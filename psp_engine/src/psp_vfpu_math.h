#ifndef FNV_PSP_VFPU_MATH_H
#define FNV_PSP_VFPU_MATH_H

/*
 * Safe Single-Precision Hardware FPU Math & Memory Helpers (v0.22.0)
 * Uses Allegrex single-precision hardware FPU (zero double-promotion, zero VFPU
 * bank 0-3 clobbers against libpspgum_vfpu's active matrix stack!).
 */

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static inline float fnv_vfpu_sinf(float rad) { return sinf(rad); }
static inline float fnv_vfpu_cosf(float rad) { return cosf(rad); }
static inline void fnv_vfpu_sincosf(float rad, float *out_s, float *out_c) {
    *out_s = sinf(rad);
    *out_c = cosf(rad);
}
static inline float fnv_vfpu_sqrtf(float x) { return (x > 0.0f) ? sqrtf(x) : 0.0f; }
static inline float fnv_vfpu_rsqrtf(float x) { return (x > 1e-12f) ? (1.0f / sqrtf(x)) : 0.0f; }
static inline void fnv_vfpu_memcpy16(void *dst, const void *src, size_t nbytes) {
    memcpy(dst, src, nbytes);
}

#endif /* FNV_PSP_VFPU_MATH_H */
