#ifndef FNV2_PSP_VFPU_H
#define FNV2_PSP_VFPU_H

/*
 * Safe Allegrex VFPU Hardware Math (v2)
 * STRICTLY confined to scratch Matrix 4 (S400..S433 / C400..C430).
 * NEVER touches Matrices 0..3 reserved by PSPSDK libpspgum!
 * NEVER performs VFPU stores directly into hardware EDRAM (0x04000000+).
 */

#include <math.h>

#define FNV2_TWO_OVER_PI 0.636619772f

#ifdef TARGET_PSP

static inline float vfpu_sinf(float rad) {
    float res;
    float scaled = rad * FNV2_TWO_OVER_PI;
    __asm__ volatile (
        "mtv    %1, S400\n"
        "vsin.s S400, S400\n"
        "mfv    %0, S400\n"
        : "=r"(res)
        : "r"(scaled)
    );
    return res;
}

static inline float vfpu_cosf(float rad) {
    float res;
    float scaled = rad * FNV2_TWO_OVER_PI;
    __asm__ volatile (
        "mtv    %1, S400\n"
        "vcos.s S400, S400\n"
        "mfv    %0, S400\n"
        : "=r"(res)
        : "r"(scaled)
    );
    return res;
}

static inline void vfpu_sincosf(float rad, float *out_s, float *out_c) {
    float s, c;
    float scaled = rad * FNV2_TWO_OVER_PI;
    __asm__ volatile (
        "mtv    %2, S400\n"
        "vrot.p C410, S400, [s, c]\n"
        "mfv    %0, S410\n"
        "mfv    %1, S411\n"
        : "=r"(s), "=r"(c)
        : "r"(scaled)
    );
    *out_s = s;
    *out_c = c;
}

static inline float vfpu_sqrtf(float x) {
    if (x <= 0.0f) return 0.0f;
    float res;
    __asm__ volatile (
        "mtv     %1, S400\n"
        "vsqrt.s S400, S400\n"
        "mfv     %0, S400\n"
        : "=r"(res)
        : "r"(x)
    );
    return res;
}

#else

static inline float vfpu_sinf(float rad) { return sinf(rad); }
static inline float vfpu_cosf(float rad) { return cosf(rad); }
static inline void  vfpu_sincosf(float rad, float *out_s, float *out_c) {
    *out_s = sinf(rad);
    *out_c = cosf(rad);
}
static inline float vfpu_sqrtf(float x) { return (x > 0.0f) ? sqrtf(x) : 0.0f; }

#endif /* TARGET_PSP */

#endif /* FNV2_PSP_VFPU_H */
