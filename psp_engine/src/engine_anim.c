#include "engine_types.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * ============================================================================
 * Multi-Clip `.kf`/`.panm` Animation State Machine & PSP VFPU 2-Bone Skinning
 * ============================================================================
 *  - Loads up to 4 baked `.panm` keyframe clips (`walk`, `idle`, `attack`, `crouch`)
 *  - Evaluates all 8 humanoid animation states (`IDLE`, `WALK`, `CROUCH`,
 *    `AIM_FIRE`, `RELOAD`, `MELEE`, `STAGGER`, `DEAD`) with smooth cross-fading
 *  - Builds 8 rigid 4x4 column-major humanoid bone matrices (Pelvis, Torso,
 *    L/R Thigh, L/R UpperArm, L/R Forearm) with anatomically seated shoulder &
 *    elbow pivots (eliminates T-pose, chicken-wing shoulders & groin ripping!)
 *  - Skins vertices via Sony PSP Allegrex VFPU vector-matrix assembly (`lv.q`,
 *    `vtfm4.q`, `vscl.q`, `vadd.q`, `sv.q`) on hardware, with bit-exact host C
 *    equivalent for cross-platform verification.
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

int anim_load_state_clips(EngineState *s, const char *data_dir) {
    if (!s || !data_dir || !data_dir[0]) return 0;
    int loaded = 0;
    char path[512];

    static const char *const kWalkCands[] = {
        "meshes/characters/forward_walk.panm",
        "meshes/characters/_male/locomotion/mtforward.panm",
        "meshes/characters/_male/mtforward.panm"
    };
    for (size_t i = 0; i < sizeof(kWalkCands) / sizeof(kWalkCands[0]) && !s->walk_clip.loaded; i++) {
        snprintf(path, sizeof(path), "%s/%s", data_dir, kWalkCands[i]);
        if (anim_load_panm(&s->walk_clip, path) == 0) {
            loaded++;
            s->manifest.has_baked_panm = 1;
            if (s->walk_clip.hdr.flags & 2u) s->manifest.panm_decoded_real_kf = 1;
        }
    }

    static const char *const kIdleCands[] = {
        "meshes/characters/idle.panm",
        "meshes/characters/_male/mtidle.panm"
    };
    for (size_t i = 0; i < sizeof(kIdleCands) / sizeof(kIdleCands[0]) && !s->idle_clip.loaded; i++) {
        snprintf(path, sizeof(path), "%s/%s", data_dir, kIdleCands[i]);
        if (anim_load_panm(&s->idle_clip, path) == 0) loaded++;
    }

    static const char *const kAtkCands[] = {
        "meshes/characters/attack.panm",
        "meshes/characters/_male/1hpattackright.panm",
        "meshes/characters/_male/2haattackloop.panm"
    };
    for (size_t i = 0; i < sizeof(kAtkCands) / sizeof(kAtkCands[0]) && !s->attack_clip.loaded; i++) {
        snprintf(path, sizeof(path), "%s/%s", data_dir, kAtkCands[i]);
        if (anim_load_panm(&s->attack_clip, path) == 0) loaded++;
    }

    static const char *const kCrouchCands[] = {
        "meshes/characters/crouch.panm",
        "meshes/characters/_male/sneakmtforward.panm"
    };
    for (size_t i = 0; i < sizeof(kCrouchCands) / sizeof(kCrouchCands[0]) && !s->crouch_clip.loaded; i++) {
        snprintf(path, sizeof(path), "%s/%s", data_dir, kCrouchCands[i]);
        if (anim_load_panm(&s->crouch_clip, path) == 0) loaded++;
    }
    return loaded;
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
    out->l_arm_pitch = -out->l_leg_pitch * 0.45f;
    out->gun_kick    = recoil * 0.14f;

    /* v0.17.0: Clamp raw .kf/.panm bone tracks to strict anatomical bounds so no retail
     * Gamebryo world-unit translation or 180-deg Euler keyframe can sink pelvis or flip arms! */
    if (!isfinite(out->pelvis_y))    out->pelvis_y = 0.0f;
    if (!isfinite(out->torso_pitch)) out->torso_pitch = 0.0f;
    if (!isfinite(out->head_bob))    out->head_bob = 0.0f;
    if (!isfinite(out->l_leg_pitch)) out->l_leg_pitch = 0.0f;
    if (!isfinite(out->r_leg_pitch)) out->r_leg_pitch = 0.0f;
    if (!isfinite(out->l_arm_pitch)) out->l_arm_pitch = 0.0f;
    if (!isfinite(out->r_arm_pitch)) out->r_arm_pitch = 0.0f;
    if (out->pelvis_y < -0.10f)    out->pelvis_y = -0.10f;
    if (out->pelvis_y >  0.08f)    out->pelvis_y =  0.08f;
    if (out->torso_pitch < -0.14f) out->torso_pitch = -0.14f;
    if (out->torso_pitch >  0.18f) out->torso_pitch =  0.18f;
    if (out->head_bob < -0.04f)    out->head_bob = -0.04f;
    if (out->head_bob >  0.04f)    out->head_bob =  0.04f;
    if (out->l_leg_pitch < -0.60f) out->l_leg_pitch = -0.60f;
    if (out->l_leg_pitch >  0.60f) out->l_leg_pitch =  0.60f;
    if (out->r_leg_pitch < -0.60f) out->r_leg_pitch = -0.60f;
    if (out->r_leg_pitch >  0.60f) out->r_leg_pitch =  0.60f;
    if (out->l_arm_pitch < -0.65f) out->l_arm_pitch = -0.65f;
    if (out->l_arm_pitch >  0.65f) out->l_arm_pitch =  0.65f;
    if (out->r_arm_pitch < -0.75f) out->r_arm_pitch = -0.75f;
    if (out->r_arm_pitch >  0.75f) out->r_arm_pitch =  0.75f;
}

void anim_blend_pose(ActorPose *dst, const ActorPose *a, const ActorPose *b, float t) {
    if (t <= 0.0f) { *dst = *a; return; }
    if (t >= 1.0f) { *dst = *b; return; }
    float it = 1.0f - t;
    dst->pelvis_y    = a->pelvis_y    * it + b->pelvis_y    * t;
    dst->torso_pitch = a->torso_pitch * it + b->torso_pitch * t;
    dst->l_leg_pitch = a->l_leg_pitch * it + b->l_leg_pitch * t;
    dst->r_leg_pitch = a->r_leg_pitch * it + b->r_leg_pitch * t;
    dst->l_arm_pitch = a->l_arm_pitch * it + b->l_arm_pitch * t;
    dst->r_arm_pitch = a->r_arm_pitch * it + b->r_arm_pitch * t;
    dst->head_bob    = a->head_bob    * it + b->head_bob    * t;
    dst->gun_kick    = a->gun_kick    * it + b->gun_kick    * t;
    dst->death_tilt  = a->death_tilt  * it + b->death_tilt  * t;
}

void anim_eval_pose(ActorPose *out, AnimState st, float phase, float recoil,
                    float stagger, float death_t, float time_sec) {
    memset(out, 0, sizeof(*out));
    float breath = sinf(time_sec * 2.2f) * 0.016f;

    switch (st) {
        case ANIM_DEAD: {
            float t = death_t;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            out->death_tilt  = t * 1.48f;
            out->pelvis_y    = -0.62f * t;
            out->l_arm_pitch = 0.55f * t;
            out->r_arm_pitch = -0.35f * t;
            break;
        }
        case ANIM_STAGGER: {
            out->torso_pitch = -0.32f * stagger;
            out->l_arm_pitch = -0.45f * stagger;
            out->r_arm_pitch = 0.28f * stagger;
            out->head_bob    = -0.05f * stagger;
            break;
        }
        case ANIM_RELOAD: {
            float cyc = sinf(time_sec * 8.5f);
            out->pelvis_y    = breath;
            out->torso_pitch = 0.10f;
            out->l_arm_pitch = -0.58f + cyc * 0.18f;
            out->r_arm_pitch = -0.48f - cyc * 0.12f;
            out->head_bob    = -0.02f;
            break;
        }
        case ANIM_MELEE: {
            float sw = sinf(recoil * 3.14159f);
            out->pelvis_y    = breath;
            out->torso_pitch = 0.14f * sw;
            out->l_arm_pitch = 0.24f * sw;
            out->r_arm_pitch = -0.25f - sw * 1.25f;
            out->gun_kick    = sw * 0.40f;
            break;
        }
        case ANIM_AIM_FIRE: {
            float s = sinf(phase);
            out->pelvis_y    = fabsf(s) * 0.03f;
            out->torso_pitch = 0.05f;
            out->l_leg_pitch = s * 0.38f;
            out->r_leg_pitch = -s * 0.38f;
            out->l_arm_pitch = -0.22f - s * 0.12f;
            out->r_arm_pitch = -0.78f - recoil * 0.36f;
            out->gun_kick    = recoil * 0.18f;
            break;
        }
        case ANIM_CROUCH: {
            float s = sinf(phase);
            out->pelvis_y    = -0.26f + fabsf(s) * 0.022f;
            out->torso_pitch = 0.16f + breath * 0.5f;
            out->l_leg_pitch = s * 0.32f;
            out->r_leg_pitch = -s * 0.32f;
            out->l_arm_pitch = -s * 0.16f;
            out->r_arm_pitch = -0.28f - recoil * 0.25f;
            out->gun_kick    = recoil * 0.12f;
            break;
        }
        case ANIM_WALK: {
            float s = sinf(phase);
            out->pelvis_y    = fabsf(s) * 0.050f;
            out->head_bob    = fabsf(s) * 0.025f;
            out->torso_pitch = 0.06f;
            out->l_leg_pitch = s * 0.52f;
            out->r_leg_pitch = -s * 0.52f;
            out->l_arm_pitch = -s * 0.30f;
            out->r_arm_pitch = -0.22f - recoil * 0.28f;
            out->gun_kick    = recoil * 0.14f;
            break;
        }
        case ANIM_IDLE:
        default: {
            out->pelvis_y    = breath;
            out->head_bob    = breath * 0.5f;
            out->torso_pitch = breath * 0.35f;
            out->l_arm_pitch = breath * 0.35f;
            out->r_arm_pitch = -0.18f - recoil * 0.26f;
            out->gun_kick    = recoil * 0.12f;
            break;
        }
    }
}

/* ============================================================================
 * Column-Major 4x4 Rigid Matrix Helpers & 8-Bone Humanoid Skeleton Builder
 * ============================================================================ */

static void mat4_identity(float m[16]) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static void mat4_mul(float out[16], const float a[16], const float b[16]) {
    float r[16];
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            r[col * 4 + row] =
                a[0 * 4 + row] * b[col * 4 + 0] +
                a[1 * 4 + row] * b[col * 4 + 1] +
                a[2 * 4 + row] * b[col * 4 + 2] +
                a[3 * 4 + row] * b[col * 4 + 3];
        }
    }
    memcpy(out, r, sizeof(r));
}

static void mat4_translate(float m[16], float tx, float ty, float tz) {
    mat4_identity(m);
    m[12] = tx; m[13] = ty; m[14] = tz;
}

static void mat4_rot_x(float m[16], float rad) {
    mat4_identity(m);
    float c = cosf(rad), s = sinf(rad);
    m[5] = c;  m[9]  = -s;
    m[6] = s;  m[10] =  c;
}

static void mat4_rot_z(float m[16], float rad) {
    mat4_identity(m);
    float c = cosf(rad), s = sinf(rad);
    m[0] = c;  m[4] = -s;
    m[1] = s;  m[5] =  c;
}

/* Build rigid transform rotating by rx then rz around pivot (px, py, pz) */
static void mat4_pivot_rot_xz(float out[16], float px, float py, float pz, float rx, float rz) {
    float t_to[16], t_bk[16], mrx[16], mrz[16], tmp[16], tmp2[16];
    mat4_translate(t_to, -px, -py, -pz);
    mat4_rot_z(mrz, rz);
    mat4_rot_x(mrx, rx);
    mat4_translate(t_bk, px, py, pz);
    /* out = T(p) * Rx(rx) * Rz(rz) * T(-p): first lowers T-pose arm cleanly, then pitches arm! */
    mat4_mul(tmp, mrz, t_to);
    mat4_mul(tmp2, mrx, tmp);
    mat4_mul(out, t_bk, tmp2);
}

static Vec3 mat4_transform_pt(const float m[16], Vec3 p) {
    Vec3 r;
    r.x = m[0] * p.x + m[4] * p.y + m[8]  * p.z + m[12];
    r.y = m[1] * p.x + m[5] * p.y + m[9]  * p.z + m[13];
    r.z = m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14];
    return r;
}

void anim_build_humanoid_bones(const LoadedModel *m, const ActorPose *pose, int has_gun,
                               float bone_mats[FNVPSP_SKIN_BONES][16],
                               Vec3 *out_l_wrist, Vec3 *out_r_wrist) {
    for (uint32_t b = 0; b < FNVPSP_SKIN_BONES; b++) mat4_identity(bone_mats[b]);
    if (!m) return;

    float min_y  = m->bounds_min[1];
    float span_y = m->bounds_max[1] - min_y;
    if (span_y < 1e-4f) span_y = 1.0f;
    float cx     = 0.5f * (m->bounds_min[0] + m->bounds_max[0]);
    float cz     = 0.5f * (m->bounds_min[2] + m->bounds_max[2]);
    float half_x = 0.5f * (m->bounds_max[0] - m->bounds_min[0]);
    if (half_x < 1e-4f) half_x = 0.25f * span_y;

    float hip_y   = min_y + span_y * 0.46f;
    float waist_y = min_y + span_y * 0.55f;
    float sh_y    = min_y + span_y * 0.845f;
    /* Keep shoulder pivot cleanly OUTSIDE ribcage so torso sides NEVER distort! */
    float sh_x = span_y * 0.165f;
    if (m->is_tpose) {
        float alt = half_x * 0.29f;
        if (alt > sh_x) sh_x = alt;
        if (sh_x > half_x * 0.36f) sh_x = half_x * 0.36f;
    }

    /* Bone 0: Pelvis (identity) */
    /* Bone 1: Torso / Spine */
    mat4_pivot_rot_xz(bone_mats[1], cx, waist_y, cz, pose ? pose->torso_pitch * 0.35f : 0.0f, 0.0f);

    /* Bone 2 & 3: Left & Right Legs (pure rigid rotation around hip sockets) */
    float ll = pose ? pose->l_leg_pitch : 0.0f;
    float rl = pose ? pose->r_leg_pitch : 0.0f;
    mat4_pivot_rot_xz(bone_mats[2], cx - span_y * 0.085f, hip_y, cz, ll, 0.0f);
    mat4_pivot_rot_xz(bone_mats[3], cx + span_y * 0.085f, hip_y, cz, rl, 0.0f);

    /* Bone 4 & 5: Left & Right Upper Arms
     * Use EXACT measured m->arm_drop_rad (0.0 for already-hanging retail FNV jumpsuits,
     * ~0.55 for 45-deg A-pose, ~1.18 for 90-deg T-pose!) -> ZERO crossed waist wings! */
    float drop = m->arm_drop_rad;
    if (drop < 0.0f) drop = 0.0f;
    if (drop > 1.25f) drop = 1.25f;
    float dt_l =  drop;
    float dt_r = -drop;
    float la_p = pose ? (pose->l_arm_pitch * 0.55f) : 0.0f;
    float ra_p = has_gun
                 ? (0.48f + (pose ? pose->gun_kick * 0.35f : 0.0f))
                 : (pose ? (pose->r_arm_pitch * 0.55f) : 0.0f);

    /* Note: in PSP Y-up with -Z forward, positive Rx pitches a hanging (-Y) arm FORWARD (-Z)! */
    mat4_pivot_rot_xz(bone_mats[4], cx - sh_x, sh_y, cz, -la_p, dt_l);
    mat4_pivot_rot_xz(bone_mats[5], cx + sh_x, sh_y, cz,  ra_p, dt_r);

    /* Bone 6 & 7: Left & Right Forearms (child of UpperArm along the ACTUAL measured arm axis!) */
    float arm_len = (drop > 0.45f) ? fmaxf(half_x - sh_x, span_y * 0.28f) : (span_y * 0.36f);
    float sin_a = sinf(drop + 0.14f);
    float cos_a = cosf(drop + 0.14f);
    float elb_d = arm_len * 0.46f;
    Vec3 l_elb_bind = { cx - sh_x - sin_a * elb_d, sh_y - cos_a * elb_d, cz };
    Vec3 r_elb_bind = { cx + sh_x + sin_a * elb_d, sh_y - cos_a * elb_d, cz };
    Vec3 l_elb_cur = mat4_transform_pt(bone_mats[4], l_elb_bind);
    Vec3 r_elb_cur = mat4_transform_pt(bone_mats[5], r_elb_bind);

    float l_elb_rot[16], r_elb_rot[16];
    mat4_pivot_rot_xz(l_elb_rot, l_elb_cur.x, l_elb_cur.y, l_elb_cur.z, 0.14f, 0.0f);
    mat4_pivot_rot_xz(r_elb_rot, r_elb_cur.x, r_elb_cur.y, r_elb_cur.z, has_gun ? 0.32f : 0.12f, 0.0f);
    mat4_mul(bone_mats[6], l_elb_rot, bone_mats[4]);
    mat4_mul(bone_mats[7], r_elb_rot, bone_mats[5]);

    /* Compute exact deformed wrist attachment positions in model-local space for Pip-Boy & Weapon! */
    float wr_d = arm_len * 0.80f;
    if (out_l_wrist) {
        Vec3 lw_bind = { cx - sh_x - sin_a * wr_d, sh_y - cos_a * wr_d, cz };
        *out_l_wrist = mat4_transform_pt(bone_mats[6], lw_bind);
    }
    if (out_r_wrist) {
        Vec3 rw_bind = { cx + sh_x + sin_a * wr_d, sh_y - cos_a * wr_d, cz };
        *out_r_wrist = mat4_transform_pt(bone_mats[7], rw_bind);
    }
}

/* ============================================================================
 * PSP Hardware Allegrex VFPU 2-Bone Linear Blend Skinning (with Host C Parity)
 * ============================================================================ */

void anim_vfpu_skin_mesh(const FnvPspVertex *src, const FnvPspSkinWeight *weights,
                         FnvPspVertex *dst, uint32_t count,
                         const float bone_mats[FNVPSP_SKIN_BONES][16]) {
    if (!src || !dst || count == 0) return;
    if (!weights) {
        if (dst != src) memcpy(dst, src, count * sizeof(FnvPspVertex));
        return;
    }

#ifdef TARGET_PSP
    /* Copy bone matrices into 16-byte aligned buffer for Allegrex VFPU `lv.q` hardware loads! */
    static float __attribute__((aligned(16))) s_bm[FNVPSP_SKIN_BONES][16];
    memcpy(s_bm, bone_mats, sizeof(s_bm));

    float __attribute__((aligned(16))) vin[4];
    float __attribute__((aligned(16))) vout[4];
    int cur_m0 = -1;
    int cur_m1 = -1;

    for (uint32_t i = 0; i < count; i++) {
        FnvPspVertex v = src[i];
        FnvPspSkinWeight sw = weights[i];
        uint8_t b0 = (sw.b0 < FNVPSP_SKIN_BONES) ? sw.b0 : 1u;
        uint8_t b1 = (sw.b1 < FNVPSP_SKIN_BONES) ? sw.b1 : b0;

        vin[0] = v.x; vin[1] = v.y; vin[2] = v.z; vin[3] = 1.0f;

        if (b0 != cur_m0) {
            const float *m0 = s_bm[b0];
            __asm__ volatile (
                "lv.q  C000,  0(%0)\n"
                "lv.q  C010, 16(%0)\n"
                "lv.q  C020, 32(%0)\n"
                "lv.q  C030, 48(%0)\n"
                : : "r"(m0) : "memory"
            );
            cur_m0 = (int)b0;
        }

        if (sw.w1 == 0 || b0 == b1) {
            /* Fast 1-bone VFPU hardware vector-matrix transform (3 instructions!).
             * Note: bone_mats[] is column-major loaded into C000..C030, so E000 (transposed view)
             * exposes R000..R003 to vtfm4.q, computing exact M * v (matching libpspgum_vfpu)! */
            __asm__ volatile (
                "lv.q    C200, 0(%0)\n"
                "vtfm4.q C210, E000, C200\n"
                "sv.q    C210, 0(%1)\n"
                : : "r"(vin), "r"(vout) : "memory"
            );
        } else {
            if (b1 != cur_m1) {
                const float *m1 = s_bm[b1];
                __asm__ volatile (
                    "lv.q  C100,  0(%0)\n"
                    "lv.q  C110, 16(%0)\n"
                    "lv.q  C120, 32(%0)\n"
                    "lv.q  C130, 48(%0)\n"
                    : : "r"(m1) : "memory"
                );
                cur_m1 = (int)b1;
            }
            float fw0 = (float)sw.w0 * (1.0f / 255.0f);
            float fw1 = (float)sw.w1 * (1.0f / 255.0f);
            __asm__ volatile (
                "lv.q    C200, 0(%0)\n"
                "vtfm4.q C210, E000, C200\n"
                "vtfm4.q C220, E100, C200\n"
                "mtv     %2, S230\n"
                "mtv     %3, S231\n"
                "vscl.q  C210, C210, S230\n"
                "vscl.q  C220, C220, S231\n"
                "vadd.q  C210, C210, C220\n"
                "sv.q    C210, 0(%1)\n"
                : : "r"(vin), "r"(vout), "r"(fw0), "r"(fw1) : "memory"
            );
        }
        v.x = vout[0];
        v.y = vout[1];
        v.z = vout[2];
        dst[i] = v;
    }
#else
    for (uint32_t i = 0; i < count; i++) {
        FnvPspVertex v = src[i];
        FnvPspSkinWeight sw = weights[i];
        uint8_t b0 = (sw.b0 < FNVPSP_SKIN_BONES) ? sw.b0 : 1u;
        uint8_t b1 = (sw.b1 < FNVPSP_SKIN_BONES) ? sw.b1 : b0;
        const float *m0 = bone_mats[b0];
        float x0 = m0[0] * v.x + m0[4] * v.y + m0[8]  * v.z + m0[12];
        float y0 = m0[1] * v.x + m0[5] * v.y + m0[9]  * v.z + m0[13];
        float z0 = m0[2] * v.x + m0[6] * v.y + m0[10] * v.z + m0[14];
        if (sw.w1 == 0 || b0 == b1) {
            v.x = x0; v.y = y0; v.z = z0;
        } else {
            const float *m1 = bone_mats[b1];
            float x1 = m1[0] * v.x + m1[4] * v.y + m1[8]  * v.z + m1[12];
            float y1 = m1[1] * v.x + m1[5] * v.y + m1[9]  * v.z + m1[13];
            float z1 = m1[2] * v.x + m1[6] * v.y + m1[10] * v.z + m1[14];
            float fw0 = (float)sw.w0 * (1.0f / 255.0f);
            float fw1 = (float)sw.w1 * (1.0f / 255.0f);
            v.x = x0 * fw0 + x1 * fw1;
            v.y = y0 * fw0 + y1 * fw1;
            v.z = z0 * fw0 + z1 * fw1;
        }
        dst[i] = v;
    }
#endif
}
