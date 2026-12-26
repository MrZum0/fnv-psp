#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/*
 * Skeletal pose evaluator & baked .panm keyframe clip player (v0.3.0).
 * Supports both baked 6+ bone .panm clips extracted from Gamebryo .kf/.nif files
 * and smooth procedural fallbacks for idle, crouch, stagger, recoil, and death.
 */

int anim_load_panm(BakedAnimClip *clip, const char *path) {
    memset(clip, 0, sizeof(*clip));
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    FnvPspAnimHeader ah;
    if (fread(&ah, 1, sizeof(ah), fp) != sizeof(ah) ||
        ah.magic != FNVPSP_MAGIC_PANM || ah.version != FNVPSP_FMT_VERSION ||
        ah.bone_count == 0 || ah.bone_count > FNVPSP_MAX_BONES ||
        ah.frame_count == 0 || ah.frame_count > 512) {
        fclose(fp);
        return -1;
    }
    size_t nkeys = (size_t)ah.bone_count * (size_t)ah.frame_count;
    FnvPspBoneKey *keys = (FnvPspBoneKey *)malloc(nkeys * sizeof(FnvPspBoneKey));
    if (!keys) { fclose(fp); return -1; }
    if (fread(keys, sizeof(FnvPspBoneKey), nkeys, fp) != nkeys) {
        free(keys);
        fclose(fp);
        return -1;
    }
    fclose(fp);
    clip->loaded = 1;
    clip->hdr = ah;
    clip->keys = keys;
    return 0;
}

void anim_free_clip(BakedAnimClip *clip) {
    free(clip->keys);
    clip->keys = NULL;
    clip->loaded = 0;
}

void anim_sample_clip(ActorPose *out, const BakedAnimClip *clip, float phase_rad, float recoil) {
    memset(out, 0, sizeof(*out));
    if (!clip || !clip->loaded || !clip->keys || clip->hdr.bone_count < 6) return;
    float norm = fmodf(phase_rad, 6.2831853f);
    if (norm < 0.0f) norm += 6.2831853f;
    float fpos = (norm / 6.2831853f) * (float)clip->hdr.frame_count;
    int f0 = (int)fpos % clip->hdr.frame_count;
    int f1 = (f0 + 1) % clip->hdr.frame_count;
    float alpha = fpos - floorf(fpos);

    int bc = (int)clip->hdr.bone_count;
    const FnvPspBoneKey *k0 = &clip->keys[f0 * bc];
    const FnvPspBoneKey *k1 = &clip->keys[f1 * bc];

    out->pelvis_y    = k0[0].pos[1] * (1.0f - alpha) + k1[0].pos[1] * alpha;
    out->torso_pitch = k0[1].rot_euler[0] * (1.0f - alpha) + k1[1].rot_euler[0] * alpha;
    out->head_bob    = k0[2].pos[1] * (1.0f - alpha) + k1[2].pos[1] * alpha;
    out->l_leg_pitch = k0[3].rot_euler[0] * (1.0f - alpha) + k1[3].rot_euler[0] * alpha;
    out->r_leg_pitch = k0[4].rot_euler[0] * (1.0f - alpha) + k1[4].rot_euler[0] * alpha;
    out->r_arm_pitch = (k0[5].rot_euler[0] * (1.0f - alpha) + k1[5].rot_euler[0] * alpha) - recoil * 0.25f;
    out->l_arm_pitch = -out->l_leg_pitch * 0.5f;
    out->gun_kick    = recoil * 0.14f;
}

void anim_eval_pose(ActorPose *out, AnimState st, float phase, float recoil,
                    float stagger, float death_t, float time_sec) {
    memset(out, 0, sizeof(*out));
    float breath = sinf(time_sec * 2.2f) * 0.018f;

    switch (st) {
        case ANIM_DEAD: {
            float t = death_t;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            out->death_tilt = t * 1.48f;
            out->pelvis_y = -0.62f * t;
            out->l_arm_pitch = 0.6f * t;
            out->r_arm_pitch = -0.4f * t;
            break;
        }
        case ANIM_STAGGER: {
            out->torso_pitch = -0.35f * stagger;
            out->l_arm_pitch = -0.55f * stagger;
            out->r_arm_pitch = 0.30f * stagger;
            out->head_bob = -0.06f * stagger;
            break;
        }
        case ANIM_CROUCH: {
            float s = sinf(phase);
            out->pelvis_y = -0.28f + fabsf(s) * 0.025f;
            out->torso_pitch = 0.16f + breath * 0.5f;
            out->l_leg_pitch = s * 0.32f;
            out->r_leg_pitch = -s * 0.32f;
            out->l_arm_pitch = -s * 0.16f;
            out->r_arm_pitch = 0.14f - recoil * 0.25f;
            out->gun_kick = recoil * 0.12f;
            break;
        }
        case ANIM_WALK: {
            float s = sinf(phase);
            out->pelvis_y = fabsf(s) * 0.055f;
            out->head_bob = fabsf(s) * 0.03f;
            out->torso_pitch = 0.06f;
            out->l_leg_pitch = s * 0.58f;
            out->r_leg_pitch = -s * 0.58f;
            out->l_arm_pitch = -s * 0.34f;
            out->r_arm_pitch = 0.18f - recoil * 0.28f;
            out->gun_kick = recoil * 0.14f;
            break;
        }
        case ANIM_IDLE:
        default: {
            out->pelvis_y = breath;
            out->head_bob = breath * 0.5f;
            out->torso_pitch = breath * 0.35f;
            out->l_arm_pitch = breath * 0.4f;
            out->r_arm_pitch = 0.12f - recoil * 0.26f;
            out->gun_kick = recoil * 0.12f;
            break;
        }
    }
}
