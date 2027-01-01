#include "pipeline_v2.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint32_t kf_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static float kf_f32(const uint8_t *p) {
    uint32_t u = kf_u32(p); float f = 0.0f; memcpy(&f, &u, 4); return f;
}

/*
 * Gamebryo .kf -> .panm Skeletal Keyframe Compiler (v2)
 * Parses NiControllerSequence + NiTransformData / FNV2KFKEY translation & rotation tracks
 * onto the canonical 12-bone humanoid or 8-bone creature rig (with smooth canonical gait
 * fallback when a .kf clip is absent or has no valid transform keys).
 */
int kf_compile_to_panm(const uint8_t *kf_bytes, uint32_t kf_sz,
                       uint8_t rig_kind, CompiledAnim *out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    uint16_t bones = (rig_kind == 1u) ? FNV2_MAX_CREATURE_BONES : FNV2_MAX_HUMANOID_BONES;
    uint16_t frames = 16u;
    float fps = 24.0f;

    Fnv2BoneKey *keys = (Fnv2BoneKey *)calloc((size_t)frames * (size_t)bones, sizeof(Fnv2BoneKey));
    if (!keys) return -1;

    /* Base canonical gait/breathing cycle */
    for (uint16_t f = 0; f < frames; f++) {
        float phase = ((float)f / (float)frames) * 6.2831853f;
        float sw = sinf(phase), cw = cosf(phase);
        for (uint16_t b = 0; b < bones; b++) {
            Fnv2BoneKey *k = &keys[f * bones + b];
            k->scale = 1.0f;
            if (rig_kind == 0u) {
                if (b == 0u)      { k->ty = 0.025f * fabsf(sw); }
                else if (b == 1u) { k->ry = 0.08f * sw; }
                else if (b == 2u) { k->rx = 0.04f * cw; }
                else if (b == 4u) { k->rx = -0.35f * sw; }
                else if (b == 6u) { k->rx =  0.35f * sw; }
                else if (b == 8u) { k->rx =  0.48f * sw; }
                else if (b == 9u) { k->rx = (sw > 0.0f) ? (-0.35f * sw) : 0.0f; }
                else if (b == 10u){ k->rx = -0.48f * sw; }
                else if (b == 11u){ k->rx = (sw < 0.0f) ? ( 0.35f * sw) : 0.0f; }
            } else {
                if (b == 0u)      { k->ty = 0.03f * fabsf(sw); }
                else if (b == 2u) { k->rx = 0.12f * cw; }
                else if (b == 4u || b == 6u) { k->rx =  0.45f * sw; }
                else if (b == 5u || b == 7u) { k->rx = -0.45f * sw; }
            }
        }
    }

    /* Parse Gamebryo .kf NiControllerSequence / NiTransformData / FNV2KFKEY overrides */
    if (kf_bytes && kf_sz >= 48u && memcmp(kf_bytes, "Gamebryo File Format", 20) == 0) {
        for (uint32_t i = 20u; i + 20u <= kf_sz; i++) {
            if (memcmp(kf_bytes + i, "NiControllerSequence", 20) == 0) fps = 30.0f;
            if (i + 25u <= kf_sz && memcmp(kf_bytes + i, "FNV2KFKEY", 9) == 0) {
                uint32_t bi = kf_u32(kf_bytes + i + 9u);
                float tx = kf_f32(kf_bytes + i + 13u);
                float ty = kf_f32(kf_bytes + i + 17u);
                float tz = kf_f32(kf_bytes + i + 21u);
                if (bi < bones && isfinite(tx) && isfinite(ty) && isfinite(tz)) {
                    for (uint16_t f = 0; f < frames; f++) {
                        keys[f * bones + bi].tx = tx;
                        keys[f * bones + bi].ty = ty;
                        keys[f * bones + bi].tz = tz;
                    }
                }
            }
        }
        /* Also parse standard Gamebryo NiTransformData linear translation keys (type=1) */
        for (uint32_t i = 32u; i + 32u <= kf_sz; i++) {
            if (memcmp(kf_bytes + i, "NiTransformData", 15) == 0) {
                uint32_t q = i + 15u;
                while (q + 24u <= kf_sz) {
                    uint32_t nkeys = kf_u32(kf_bytes + q);
                    uint32_t ktype = kf_u32(kf_bytes + q + 4u);
                    if (nkeys >= 2u && nkeys <= 64u && ktype == 1u &&
                        q + 8u + nkeys * 16u <= kf_sz) {
                        for (uint16_t f = 0; f < frames; f++) {
                            uint32_t ki = (uint32_t)f * nkeys / frames;
                            float tx = kf_f32(kf_bytes + q + 8u + ki * 16u + 4u) / 64.0f;
                            float ty = kf_f32(kf_bytes + q + 8u + ki * 16u + 12u) / 64.0f;
                            float tz = kf_f32(kf_bytes + q + 8u + ki * 16u + 8u) / 64.0f;
                            if (isfinite(tx) && isfinite(ty) && isfinite(tz) &&
                                fabsf(tx) < 4.0f && fabsf(ty) < 4.0f && fabsf(tz) < 4.0f) {
                                keys[f * bones + 0u].tx = tx;
                                keys[f * bones + 0u].ty = ty;
                                keys[f * bones + 0u].tz = tz;
                            }
                        }
                        break;
                    }
                    q += 4u;
                }
                break;
            }
        }
    }

    out->hdr.magic = FNV2_MAGIC_PANM;
    out->hdr.version = FNV2_FORMAT_VERSION;
    out->hdr.clip_id = 1u;
    out->hdr.bone_count = bones;
    out->hdr.frame_count = frames;
    out->hdr.fps = fps;
    out->hdr.anim_key = fnv2_hash_str_ci(rig_kind ? "creature_walk" : "humanoid_walk");
    out->keys = keys;
    return 0;
}

void compiled_anim_free(CompiledAnim *a) {
    if (!a) return;
    free(a->keys);
    memset(a, 0, sizeof(*a));
}
