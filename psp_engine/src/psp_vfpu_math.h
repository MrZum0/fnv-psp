#ifndef FNV_PSP_VFPU_MATH_H
#define FNV_PSP_VFPU_MATH_H

/*
 * Safe-Bank Sony PSP Allegrex VFPU Math Helpers (v0.23.0)
 *
 * CRITICAL HARDWARE INVARIANT:
 *   libpspgum / libpspgum_vfpu owns VFPU register banks 0..3 (M000..M300).
 *   Every Allegrex VFPU instruction here STRICTLY touches bank 4 ONLY
 *   (S400, S410..S412, S420..S422, C410, C420) — ZERO bank 0..3 clobbers!
 *   Verified statically in CI via ELF AUDIT 2 (bank 0..3 == 0) & AUDIT 3 (bank 4..7 > 0).
 */

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef TARGET_PSP

static inline uint32_t fnv_f2u(float f) {
    uint32_t u = 0;
    memcpy(&u, &f, 4);
    return u;
}

static inline float fnv_u2f(uint32_t u) {
    float f = 0.0f;
    memcpy(&f, &u, 4);
    return f;
}

static inline float fnv_vfpu_sinf(float rad) {
    /* Allegrex vsin.s computes sin(x * PI / 2), so pre-scale by 2/PI */
    uint32_t in_u = fnv_f2u(rad * 0.63661977236758134f);
    uint32_t out_u = 0;
    __asm__ volatile(
        "mtv     %1, S400\n"
        "vsin.s  S400, S400\n"
        "mfv     %0, S400\n"
        : "=r"(out_u)
        : "r"(in_u)
    );
    return fnv_u2f(out_u);
}

static inline float fnv_vfpu_cosf(float rad) {
    uint32_t in_u = fnv_f2u(rad * 0.63661977236758134f);
    uint32_t out_u = 0;
    __asm__ volatile(
        "mtv     %1, S400\n"
        "vcos.s  S400, S400\n"
        "mfv     %0, S400\n"
        : "=r"(out_u)
        : "r"(in_u)
    );
    return fnv_u2f(out_u);
}

static inline void fnv_vfpu_sincosf(float rad, float *out_s, float *out_c) {
    uint32_t in_u = fnv_f2u(rad * 0.63661977236758134f);
    uint32_t s_u = 0, c_u = 0;
    __asm__ volatile(
        "mtv     %2, S400\n"
        "vrot.p  C410, S400, [s, c]\n"
        "mfv     %0, S410\n"
        "mfv     %1, S411\n"
        : "=r"(s_u), "=r"(c_u)
        : "r"(in_u)
    );
    if (out_s) *out_s = fnv_u2f(s_u);
    if (out_c) *out_c = fnv_u2f(c_u);
}

static inline float fnv_vfpu_sqrtf(float x) {
    if (x <= 0.0f) return 0.0f;
    uint32_t in_u = fnv_f2u(x);
    uint32_t out_u = 0;
    __asm__ volatile(
        "mtv     %1, S400\n"
        "vsqrt.s S400, S400\n"
        "mfv     %0, S400\n"
        : "=r"(out_u)
        : "r"(in_u)
    );
    return fnv_u2f(out_u);
}

static inline float fnv_vfpu_rsqrtf(float x) {
    if (x <= 1e-12f) return 0.0f;
    uint32_t in_u = fnv_f2u(x);
    uint32_t out_u = 0;
    __asm__ volatile(
        "mtv     %1, S400\n"
        "vrsq.s  S400, S400\n"
        "mfv     %0, S400\n"
        : "=r"(out_u)
        : "r"(in_u)
    );
    return fnv_u2f(out_u);
}

static inline float fnv_vfpu_dot3(const float a[3], const float b[3]) {
    uint32_t a0 = fnv_f2u(a[0]), a1 = fnv_f2u(a[1]), a2 = fnv_f2u(a[2]);
    uint32_t b0 = fnv_f2u(b[0]), b1 = fnv_f2u(b[1]), b2 = fnv_f2u(b[2]);
    uint32_t out_u = 0;
    __asm__ volatile(
        "mtv     %1, S410\n"
        "mtv     %2, S411\n"
        "mtv     %3, S412\n"
        "mtv     %4, S420\n"
        "mtv     %5, S421\n"
        "mtv     %6, S422\n"
        "vdot.t  S400, C410, C420\n"
        "mfv     %0, S400\n"
        : "=r"(out_u)
        : "r"(a0), "r"(a1), "r"(a2), "r"(b0), "r"(b1), "r"(b2)
    );
    return fnv_u2f(out_u);
}

#else

static inline float fnv_vfpu_sinf(float rad) { return sinf(rad); }
static inline float fnv_vfpu_cosf(float rad) { return cosf(rad); }
static inline void fnv_vfpu_sincosf(float rad, float *out_s, float *out_c) {
    if (out_s) *out_s = sinf(rad);
    if (out_c) *out_c = cosf(rad);
}
static inline float fnv_vfpu_sqrtf(float x) { return (x > 0.0f) ? sqrtf(x) : 0.0f; }
static inline float fnv_vfpu_rsqrtf(float x) { return (x > 1e-12f) ? (1.0f / sqrtf(x)) : 0.0f; }
static inline float fnv_vfpu_dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

#endif

static inline void fnv_vfpu_memcpy16(void *dst, const void *src, size_t nbytes) {
    memcpy(dst, src, nbytes);
}

#endif /* FNV_PSP_VFPU_MATH_H */
