#define _POSIX_C_SOURCE 200809L
#include "pipeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/*
 * Gamebryo NIF v20.2.0.7 parser & spatial-clustering mesh decimator -> .pmdl.
 * Handles Fallout: New Vegas NiTriShapeData & NiTriStripsData safely with
 * strict per-block bounds checks, records Havok/skinning presence for diagnostics,
 * and packs output directly into PSP GU vertex layout (FnvPspVertex).
 */

typedef struct BufReader {
    const uint8_t *base;
    size_t         len;
    size_t         pos;
} BufReader;

static int br_has(const BufReader *r, size_t n) {
    return (r->pos <= r->len) && (n <= r->len - r->pos);
}

static int br_u8(BufReader *r, uint8_t *out) {
    if (!br_has(r, 1)) return 0;
    *out = r->base[r->pos++];
    return 1;
}

static int br_u16(BufReader *r, uint16_t *out) {
    if (!br_has(r, 2)) return 0;
    const uint8_t *p = r->base + r->pos;
    *out = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
    r->pos += 2;
    return 1;
}

static int br_u32(BufReader *r, uint32_t *out) {
    if (!br_has(r, 4)) return 0;
    const uint8_t *p = r->base + r->pos;
    *out = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    r->pos += 4;
    return 1;
}

static int br_f32(BufReader *r, float *out) {
    uint32_t u = 0;
    if (!br_u32(r, &u)) return 0;
    memcpy(out, &u, 4);
    return 1;
}

static int br_skip(BufReader *r, size_t n) {
    if (!br_has(r, n)) return 0;
    r->pos += n;
    return 1;
}

static int br_short_str(BufReader *r, char *out, size_t cap) {
    uint8_t n = 0;
    if (!br_u8(r, &n)) return 0;
    if (!br_has(r, n)) return 0;
    if (out && cap > 0) {
        size_t copy = n < cap - 1 ? n : cap - 1;
        memcpy(out, r->base + r->pos, copy);
        out[copy] = '\0';
    }
    r->pos += n;
    return 1;
}

static int br_sized_str(BufReader *r, char *out, size_t cap) {
    uint32_t n = 0;
    if (!br_u32(r, &n)) return 0;
    if (n > 1024u * 1024u || !br_has(r, n)) return 0;
    if (out && cap > 0) {
        size_t copy = n < cap - 1 ? n : cap - 1;
        memcpy(out, r->base + r->pos, copy);
        out[copy] = '\0';
    }
    r->pos += n;
    return 1;
}

typedef struct MeshAccum {
    FnvPspVertex     *verts;
    FnvPspSkinWeight *weights;
    uint32_t          vert_count;
    uint32_t          vert_cap;
    uint32_t         *indices;
    uint8_t          *tri_sub;
    uint32_t          idx_count;
    uint32_t          idx_cap;
    int               has_weights;
    FnvPspSubmesh     submeshes[FNVPSP_MAX_SUBMESHES];
    uint8_t           submesh_alpha[FNVPSP_MAX_SUBMESHES];        /* 1 = NiAlphaProperty alpha-test/blend */
    uint8_t           submesh_double_sided[FNVPSP_MAX_SUBMESHES]; /* 1 = NiStencilProperty DRAW_BOTH */
    uint32_t          submesh_count;
} MeshAccum;

static int accum_add_vert_w(MeshAccum *m, const FnvPspVertex *v, const FnvPspSkinWeight *w) {
    if (m->vert_count == m->vert_cap) {
        uint32_t nc = m->vert_cap ? m->vert_cap * 2 : 256;
        if (nc > 200000u) return -1;
        FnvPspVertex *nv = (FnvPspVertex *)realloc(m->verts, nc * sizeof(FnvPspVertex));
        if (!nv) return -1;
        m->verts = nv;
        FnvPspSkinWeight *nw = (FnvPspSkinWeight *)realloc(m->weights, nc * sizeof(FnvPspSkinWeight));
        if (!nw) return -1;
        m->weights = nw;
        m->vert_cap = nc;
    }
    m->verts[m->vert_count] = *v;
    if (w) {
        m->weights[m->vert_count] = *w;
        m->has_weights = 1;
    } else {
        m->weights[m->vert_count] = (FnvPspSkinWeight){ 1, 1, 255, 0 };
    }
    m->vert_count++;
    return 0;
}

static int accum_add_tri_sub(MeshAccum *m, uint32_t i0, uint32_t i1, uint32_t i2, uint8_t sub_id) {
    if (m->idx_count + 3 > m->idx_cap) {
        uint32_t nc = m->idx_cap ? m->idx_cap * 2 : 512;
        if (nc > 600000u) return -1;
        uint32_t *ni = (uint32_t *)realloc(m->indices, nc * sizeof(uint32_t));
        if (!ni) return -1;
        m->indices = ni;
        uint8_t *ns = (uint8_t *)realloc(m->tri_sub, (nc / 3u + 2u) * sizeof(uint8_t));
        if (!ns) return -1;
        m->tri_sub = ns;
        m->idx_cap = nc;
    }
    uint32_t tri_idx = m->idx_count / 3u;
    m->indices[m->idx_count++] = i0;
    m->indices[m->idx_count++] = i1;
    m->indices[m->idx_count++] = i2;
    m->tri_sub[tri_idx] = sub_id;
    return 0;
}

static uint8_t accum_get_or_add_submesh(MeshAccum *m, const char *tex_name, uint8_t is_alpha, uint8_t is_ds) {
    const char *tn = (tex_name && tex_name[0]) ? tex_name : "";
    for (uint32_t i = 0; i < m->submesh_count; i++) {
        if (strcasecmp(m->submeshes[i].texture_name, tn) == 0 &&
            m->submesh_alpha[i] == is_alpha &&
            m->submesh_double_sided[i] == is_ds) {
            return (uint8_t)i;
        }
    }
    if (m->submesh_count >= FNVPSP_MAX_SUBMESHES) return (uint8_t)(FNVPSP_MAX_SUBMESHES - 1);
    uint8_t id = (uint8_t)m->submesh_count++;
    memset(&m->submeshes[id], 0, sizeof(FnvPspSubmesh));
    snprintf(m->submeshes[id].texture_name, sizeof(m->submeshes[id].texture_name), "%.63s", tn);
    m->submesh_alpha[id] = is_alpha;
    m->submesh_double_sided[id] = is_ds;
    return id;
}

static uint8_t nif_map_bone_name(const char *nm) {
    if (!nm || !nm[0]) return 1;
    char low[96];
    size_t i = 0;
    for (; nm[i] && i + 1 < sizeof(low); i++) {
        char c = nm[i];
        low[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    low[i] = '\0';
    int is_l = (strstr(low, " l ") != NULL || strstr(low, "_l_") != NULL || strstr(low, "left") != NULL ||
                strstr(low, "l thigh") != NULL || strstr(low, "l calf") != NULL ||
                strstr(low, "l upperarm") != NULL || strstr(low, "l forearm") != NULL || strstr(low, "l hand") != NULL);
    int is_r = (strstr(low, " r ") != NULL || strstr(low, "_r_") != NULL || strstr(low, "right") != NULL ||
                strstr(low, "r thigh") != NULL || strstr(low, "r calf") != NULL ||
                strstr(low, "r upperarm") != NULL || strstr(low, "r forearm") != NULL || strstr(low, "r hand") != NULL);
    if (strstr(low, "thigh") || strstr(low, "calf") || strstr(low, "foot") || strstr(low, "toe") || strstr(low, "leg")) {
        return is_r ? 3 : 2;
    }
    if (strstr(low, "forearm") || strstr(low, "hand") || strstr(low, "finger") || strstr(low, "thumb") || strstr(low, "wrist")) {
        return is_r ? 7 : 6;
    }
    if (strstr(low, "upperarm") || strstr(low, "arm")) {
        return is_r ? 5 : (is_l ? 4 : 4);
    }
    if (strstr(low, "pelvis") || strcmp(low, "bip01") == 0 || strstr(low, "nonaccum")) {
        return 0;
    }
    return 1; /* Spine / Clavicle / Neck / Head / Torso */
}

static int8_t clamp_s8(float f) {
    float v = f * 127.0f;
    if (v > 127.0f) v = 127.0f;
    if (v < -127.0f) v = -127.0f;
    return (int8_t)lrintf(v);
}

static float sanitize_color_ch(float f) {
    /* Some shipped FNV meshes (e.g. WoodSteps01NV) contain NaN/uninitialized vertex color
     * channels; replace non-finite channels with opaque 1.0 instead of UB black! */
    if (!isfinite(f)) return 1.0f;
    if (f < 0.0f) return 0.0f;
    if (f > 1.0f) return 1.0f;
    return f;
}

static uint32_t pack_abgr(float r, float g, float b, float a) {
    int ri = (int)(sanitize_color_ch(r) * 255.0f + 0.5f);
    int gi = (int)(sanitize_color_ch(g) * 255.0f + 0.5f);
    int bi = (int)(sanitize_color_ch(b) * 255.0f + 0.5f);
    int ai = (int)(sanitize_color_ch(a) * 255.0f + 0.5f);
    return (uint32_t)ri | ((uint32_t)gi << 8) | ((uint32_t)bi << 16) | ((uint32_t)ai << 24);
}

typedef struct NifMat4 {
    float r[3][3];
    float t[3];
    float s;
} NifMat4;

static NifMat4 nif_mat_identity(void) {
    NifMat4 m;
    memset(&m, 0, sizeof(m));
    m.r[0][0] = 1.0f; m.r[1][1] = 1.0f; m.r[2][2] = 1.0f;
    m.s = 1.0f;
    return m;
}

static NifMat4 nif_mat_mul(const NifMat4 *parent, const NifMat4 *child) {
    NifMat4 out;
    out.s = parent->s * child->s;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            out.r[i][j] = parent->r[i][0] * child->r[0][j] +
                          parent->r[i][1] * child->r[1][j] +
                          parent->r[i][2] * child->r[2][j];
        }
        out.t[i] = parent->t[i] + parent->s * (
            parent->r[i][0] * child->t[0] +
            parent->r[i][1] * child->t[1] +
            parent->r[i][2] * child->t[2]);
    }
    return out;
}

static NifMat4 nif_mat_inv(const NifMat4 *m) {
    NifMat4 inv = nif_mat_identity();
    float s = (isfinite(m->s) && fabsf(m->s) > 1e-4f) ? m->s : 1.0f;
    float inv_s = 1.0f / s;
    inv.s = inv_s;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            inv.r[i][j] = m->r[j][i];
        }
    }
    for (int i = 0; i < 3; i++) {
        inv.t[i] = -inv_s * (inv.r[i][0] * m->t[0] + inv.r[i][1] * m->t[1] + inv.r[i][2] * m->t[2]);
    }
    return inv;
}

static int nif_path_is_interior_shell(const char *nif_path) {
    if (!nif_path) return 0;
    char low[512];
    size_t i = 0;
    for (; nif_path[i] && i + 1 < sizeof(low); i++) {
        char c = nif_path[i];
        low[i] = (c == '\\') ? '/' : (char)((c >= 'A' && c <= 'Z') ? (c + 32) : c);
    }
    low[i] = '\0';
    return (strstr(low, "_int_") != NULL || strstr(low, "/interiors/") != NULL ||
            strstr(low, "interiors/") != NULL || strstr(low, "dungeons/") != NULL ||
            strstr(low, "room") != NULL || strstr(low, "hallway") != NULL ||
            strstr(low, "corridor") != NULL || strstr(low, "house_int") != NULL ||
            strstr(low, "houseint") != NULL || strstr(low, "ranchint") != NULL ||
            strstr(low, "saloon_int") != NULL || strstr(low, "saloonint") != NULL ||
            strstr(low, "vault_int") != NULL || strstr(low, "vaultint") != NULL ||
            strstr(low, "casino_int") != NULL || strstr(low, "casinoint") != NULL ||
            strstr(low, "bunker_int") != NULL || strstr(low, "bunkerint") != NULL ||
            strstr(low, "shack_int") != NULL || strstr(low, "shackint") != NULL ||
            strstr(low, "interior") != NULL);
}

static int nif_name_is_excluded(const char *nm) {
    if (!nm || !nm[0]) return 0;
    /* Skip dismemberment meatcaps, gore overlays, hidden PipBoy/sleeve stubs, shadows, collision & markers! */
    static const char *const kBad[] = {
        "meatcap", "meat", "gore", "dismember", "caps", "pipboyon", "pipboyoff", "pipboy",
        "shadow", "collision", "editormarker", "marker", "1stperson",
        "bsx", "invmarker", "weaponnode", "projectile", "muzzle"
    };
    char low[128];
    size_t i = 0;
    for (; nm[i] && i + 1 < sizeof(low); i++) {
        char c = nm[i];
        low[i] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    low[i] = '\0';
    for (size_t k = 0; k < sizeof(kBad) / sizeof(kBad[0]); k++) {
        if (strstr(low, kBad[k]) != NULL) return 1;
    }
    return 0;
}

static int parse_geometry_block(const uint8_t *blk, size_t blk_size,
                                int is_strips, uint32_t version, uint32_t user_ver,
                                const NifMat4 *world_xform,
                                const FnvPspSkinWeight *opt_weights, uint32_t opt_weight_cnt,
                                uint8_t sub_id,
                                MeshAccum *accum, int *out_src_v, int *out_src_t) {
    BufReader r = { blk, blk_size, 0 };
    uint32_t group_id = 0;
    uint16_t num_verts = 0;
    uint8_t keep_flags = 0, compress_flags = 0, has_verts = 0;

    if (!br_u32(&r, &group_id)) return -1;
    if (!br_u16(&r, &num_verts)) return -1;
    if (num_verts == 0 || num_verts > 65000u) return -1;
    if (version >= 0x14010003u) {
        if (!br_u8(&r, &keep_flags) || !br_u8(&r, &compress_flags)) return -1;
    }
    if (!br_u8(&r, &has_verts) || !has_verts) return -1;

    float *pos = (float *)malloc((size_t)num_verts * 3 * sizeof(float));
    float *nrm = (float *)calloc((size_t)num_verts * 3, sizeof(float));
    float *uv  = (float *)calloc((size_t)num_verts * 2, sizeof(float));
    uint32_t *col = (uint32_t *)malloc((size_t)num_verts * sizeof(uint32_t));
    if (!pos || !nrm || !uv || !col) {
        free(pos); free(nrm); free(uv); free(col);
        return -1;
    }
    for (uint32_t i = 0; i < num_verts; i++) {
        nrm[i * 3 + 2] = 1.0f;
        col[i] = 0xFFFFFFFFu;
    }

    for (uint32_t i = 0; i < num_verts; i++) {
        if (!br_f32(&r, &pos[i * 3 + 0]) ||
            !br_f32(&r, &pos[i * 3 + 1]) ||
            !br_f32(&r, &pos[i * 3 + 2])) goto fail;
        if (!isfinite(pos[i * 3 + 0]) || !isfinite(pos[i * 3 + 1]) || !isfinite(pos[i * 3 + 2])) {
            goto fail;
        }
    }

    uint16_t bs_vec_flags = 0;
    if (!br_u16(&r, &bs_vec_flags)) goto fail;
    /* Note: Material CRC (uint32) was added in Skyrim (user_ver >= 12).
     * Fallout 3 / Fallout: New Vegas use user_ver == 11 (NO material_crc!). */
    if (version >= 0x14020007u && user_ver >= 12u) {
        uint32_t material_crc = 0;
        if (!br_u32(&r, &material_crc)) goto fail;
    }

    uint8_t has_normals = 0;
    if (!br_u8(&r, &has_normals)) goto fail;
    if (has_normals) {
        for (uint32_t i = 0; i < num_verts; i++) {
            if (!br_f32(&r, &nrm[i * 3 + 0]) ||
                !br_f32(&r, &nrm[i * 3 + 1]) ||
                !br_f32(&r, &nrm[i * 3 + 2])) goto fail;
        }
        if (bs_vec_flags & 0x1000u) {
            /* Skip tangents + bitangents */
            if (!br_skip(&r, (size_t)num_verts * 6 * sizeof(float))) goto fail;
        }
    }

    /* Bounding sphere: center[3], radius */
    if (!br_skip(&r, 4 * sizeof(float))) goto fail;

    uint8_t has_vcolors = 0;
    if (!br_u8(&r, &has_vcolors)) goto fail;
    if (has_vcolors) {
        for (uint32_t i = 0; i < num_verts; i++) {
            float cr, cg, cb, ca;
            if (!br_f32(&r, &cr) || !br_f32(&r, &cg) || !br_f32(&r, &cb) || !br_f32(&r, &ca)) goto fail;
            col[i] = pack_abgr(cr, cg, cb, ca);
        }
    }

    uint32_t num_uv_sets = (bs_vec_flags & 0x3Fu);
    if (num_uv_sets > 8u) num_uv_sets = 1u;
    for (uint32_t s = 0; s < num_uv_sets; s++) {
        for (uint32_t i = 0; i < num_verts; i++) {
            float u = 0.0f, v = 0.0f;
            if (!br_f32(&r, &u) || !br_f32(&r, &v)) goto fail;
            if (s == 0) {
                uv[i * 2 + 0] = u;
                uv[i * 2 + 1] = v;
            }
        }
    }

    uint16_t consistency = 0;
    uint32_t add_data = 0;
    if (!br_u16(&r, &consistency) || !br_u32(&r, &add_data)) goto fail;

    uint32_t base_v = accum->vert_count;
    NifMat4 xf = world_xform ? *world_xform : nif_mat_identity();
    for (uint32_t i = 0; i < num_verts; i++) {
        float lx = pos[i * 3 + 0], ly = pos[i * 3 + 1], lz = pos[i * 3 + 2];
        float wx = xf.t[0] + xf.s * (xf.r[0][0] * lx + xf.r[0][1] * ly + xf.r[0][2] * lz);
        float wy = xf.t[1] + xf.s * (xf.r[1][0] * lx + xf.r[1][1] * ly + xf.r[1][2] * lz);
        float wz = xf.t[2] + xf.s * (xf.r[2][0] * lx + xf.r[2][1] * ly + xf.r[2][2] * lz);

        float lnx = nrm[i * 3 + 0], lny = nrm[i * 3 + 1], lnz = nrm[i * 3 + 2];
        float wnx = xf.r[0][0] * lnx + xf.r[0][1] * lny + xf.r[0][2] * lnz;
        float wny = xf.r[1][0] * lnx + xf.r[1][1] * lny + xf.r[1][2] * lnz;
        float wnz = xf.r[2][0] * lnx + xf.r[2][1] * lny + xf.r[2][2] * lnz;
        float nlen = sqrtf(wnx * wnx + wny * wny + wnz * wnz);
        if (nlen > 1e-5f) { wnx /= nlen; wny /= nlen; wnz /= nlen; }

        /* Convert Gamebryo Z-up (X=right, Y=fwd, Z=up) -> PSP GU Y-up (X=right, Y=up, Z=-fwd) */
        FnvPspVertex v;
        v.u = uv[i * 2 + 0];
        v.v = uv[i * 2 + 1];
        v.color = col[i];
        v.nx = clamp_s8(wnx);
        v.ny = clamp_s8(wnz);
        v.nz = clamp_s8(-wny);
        v.pad = 0;
        v.x = wx;
        v.y = wz;
        v.z = -wy;
        const FnvPspSkinWeight *wp = (opt_weights && i < opt_weight_cnt) ? &opt_weights[i] : NULL;
        if (accum_add_vert_w(accum, &v, wp) != 0) goto fail;
    }

    int tris_added = 0;
    if (!is_strips) {
        uint16_t num_tris = 0;
        uint32_t num_pts = 0;
        uint8_t has_tris = 0;
        if (!br_u16(&r, &num_tris) || !br_u32(&r, &num_pts) || !br_u8(&r, &has_tris)) goto fail;
        (void)num_pts;
        if (has_tris) {
            for (uint32_t t = 0; t < num_tris; t++) {
                uint16_t i0, i1, i2;
                if (!br_u16(&r, &i0) || !br_u16(&r, &i1) || !br_u16(&r, &i2)) goto fail;
                if (i0 < num_verts && i1 < num_verts && i2 < num_verts) {
                    accum_add_tri_sub(accum, base_v + i0, base_v + i1, base_v + i2, sub_id);
                    tris_added++;
                }
            }
        }
    } else {
        uint16_t num_tris = 0, num_strips = 0;
        if (!br_u16(&r, &num_tris) || !br_u16(&r, &num_strips)) goto fail;
        (void)num_tris;
        uint16_t *slens = (uint16_t *)calloc(num_strips ? num_strips : 1, sizeof(uint16_t));
        if (!slens) goto fail;
        for (uint32_t s = 0; s < num_strips; s++) {
            if (!br_u16(&r, &slens[s])) { free(slens); goto fail; }
        }
        uint8_t has_pts = 0;
        if (!br_u8(&r, &has_pts)) { free(slens); goto fail; }
        if (has_pts) {
            for (uint32_t s = 0; s < num_strips; s++) {
                uint16_t len = slens[s];
                uint16_t a = 0, b = 0, c = 0;
                for (uint32_t k = 0; k < len; k++) {
                    if (!br_u16(&r, &c)) { free(slens); goto fail; }
                    if (k >= 2 && a != b && b != c && a != c &&
                        a < num_verts && b < num_verts && c < num_verts) {
                        if ((k & 1) == 0) accum_add_tri_sub(accum, base_v + a, base_v + b, base_v + c, sub_id);
                        else              accum_add_tri_sub(accum, base_v + a, base_v + c, base_v + b, sub_id);
                        tris_added++;
                    }
                    a = b;
                    b = c;
                }
            }
        }
        free(slens);
    }

    *out_src_v += num_verts;
    *out_src_t += tris_added;
    free(pos); free(nrm); free(uv); free(col);
    return (tris_added > 0) ? 0 : -1;

fail:
    free(pos); free(nrm); free(uv); free(col);
    return -1;
}

typedef struct ClusterBucket {
    int32_t  gx, gy, gz;
    int32_t  uv_u, uv_v;
    int8_t   norm_dir; /* Dominant normal axis + sign (0..5): preserves sharp 90-deg building corners! */
    uint8_t  sub_id;   /* Submesh ID: keeps material boundaries crisp! */
    uint32_t out_idx;
    uint32_t count;
    double   sx, sy, sz;
    double   su, sv;
    double   nx, ny, nz;
    uint32_t color;
    FnvPspSkinWeight weight;
    int      occupied;
} ClusterBucket;

static uint32_t hash_cell_ex(int32_t gx, int32_t gy, int32_t gz,
                             int32_t uvu, int32_t uvv, int8_t ndir, uint8_t sub_id) {
    uint32_t h = (uint32_t)gx * 73856093u ^ (uint32_t)gy * 19349663u ^ (uint32_t)gz * 83492791u;
    h ^= (uint32_t)uvu * 2654435761u ^ (uint32_t)uvv * 2246822519u;
    h ^= ((uint32_t)(uint8_t)ndir * 3266489917u) ^ ((uint32_t)sub_id * 668265263u);
    return h;
}

static int8_t dominant_normal_dir(int8_t nx, int8_t ny, int8_t nz) {
    int ax = nx < 0 ? -nx : nx;
    int ay = ny < 0 ? -ny : ny;
    int az = nz < 0 ? -nz : nz;
    if (ax >= ay && ax >= az) return (nx < 0) ? 1 : 0;
    if (ay >= az)             return (ny < 0) ? 3 : 2;
    return (nz < 0) ? 5 : 4;
}

static void pack_submesh_indices(const uint32_t *src_idx, const uint8_t *src_tri_sub,
                                 uint32_t src_ic, const uint32_t *remap,
                                 const MeshAccum *src,
                                 uint16_t **out_i, uint32_t *out_ic,
                                 FnvPspSubmesh out_subs[FNVPSP_MAX_SUBMESHES], uint32_t *out_sub_n,
                                 uint32_t *out_alpha_flags,
                                 uint16_t *out_sub_alpha_mask,
                                 uint16_t *out_sub_ds_mask) {
    uint16_t *ni = (uint16_t *)malloc((src_ic ? src_ic : 3) * sizeof(uint16_t));
    uint32_t ni_count = 0;
    uint32_t sc = (src->submesh_count > 1 && src_tri_sub) ? src->submesh_count : 1u;
    uint32_t osub = 0;
    uint32_t amask = 0;
    uint16_t sub_amask = 0;
    uint16_t sub_dsmask = 0;

    if (sc <= 1u) {
        for (uint32_t i = 0; i + 2 < src_ic; i += 3) {
            uint32_t a = remap ? remap[src_idx[i + 0]] : src_idx[i + 0];
            uint32_t b = remap ? remap[src_idx[i + 1]] : src_idx[i + 1];
            uint32_t c = remap ? remap[src_idx[i + 2]] : src_idx[i + 2];
            if (a != b && b != c && a != c && a < 65535u && b < 65535u && c < 65535u) {
                ni[ni_count++] = (uint16_t)a;
                ni[ni_count++] = (uint16_t)b;
                ni[ni_count++] = (uint16_t)c;
            }
        }
        if (src->submesh_count > 0 && src->submesh_alpha[0]) {
            amask |= FNVPSP_PMDL_FLAG_SUB_ALPHA(0) | FNVPSP_PMDL_FLAG_HAS_ALPHA;
            sub_amask |= 1u;
        }
        if (src->submesh_count > 0 && src->submesh_double_sided[0]) {
            sub_dsmask |= 1u;
        }
    } else {
        /* Bucket surviving triangles contiguously by submesh so multi-material drawing is 1 pass/material! */
        for (uint32_t s = 0; s < sc && osub < FNVPSP_MAX_SUBMESHES; s++) {
            uint32_t first = ni_count;
            for (uint32_t i = 0; i + 2 < src_ic; i += 3) {
                if (src_tri_sub[i / 3u] != (uint8_t)s) continue;
                uint32_t a = remap ? remap[src_idx[i + 0]] : src_idx[i + 0];
                uint32_t b = remap ? remap[src_idx[i + 1]] : src_idx[i + 1];
                uint32_t c = remap ? remap[src_idx[i + 2]] : src_idx[i + 2];
                if (a != b && b != c && a != c && a < 65535u && b < 65535u && c < 65535u) {
                    ni[ni_count++] = (uint16_t)a;
                    ni[ni_count++] = (uint16_t)b;
                    ni[ni_count++] = (uint16_t)c;
                }
            }
            if (ni_count > first) {
                out_subs[osub] = src->submeshes[s];
                out_subs[osub].first_idx = first;
                out_subs[osub].idx_count = ni_count - first;
                if (src->submesh_alpha[s]) {
                    if (osub < 8u) amask |= FNVPSP_PMDL_FLAG_SUB_ALPHA(osub);
                    amask |= FNVPSP_PMDL_FLAG_HAS_ALPHA;
                    sub_amask |= (uint16_t)(1u << osub);
                }
                if (src->submesh_double_sided[s]) {
                    sub_dsmask |= (uint16_t)(1u << osub);
                }
                osub++;
            }
        }
    }
    *out_i = ni;
    *out_ic = ni_count;
    *out_sub_n = osub;
    if (out_alpha_flags) *out_alpha_flags = amask;
    if (out_sub_alpha_mask) *out_sub_alpha_mask = sub_amask;
    if (out_sub_ds_mask) *out_sub_ds_mask = sub_dsmask;
}

static void decimate_mesh(const MeshAccum *src, int keep_pct,
                          FnvPspVertex **out_v, FnvPspSkinWeight **out_w, uint32_t *out_vc,
                          uint16_t **out_i, uint32_t *out_ic,
                          FnvPspSubmesh out_subs[FNVPSP_MAX_SUBMESHES], uint32_t *out_sub_n,
                          uint32_t *out_alpha_flags,
                          uint16_t *out_sub_alpha_mask,
                          uint16_t *out_sub_ds_mask,
                          float bounds_min[3], float bounds_max[3],
                          float bounds_center[3], float *bounds_radius) {
    if (keep_pct < 15) keep_pct = 15;
    if (keep_pct > 100) keep_pct = 100;
    *out_w = NULL;
    *out_sub_n = 0;
    if (out_alpha_flags) *out_alpha_flags = 0;
    if (out_sub_alpha_mask) *out_sub_alpha_mask = 0;
    if (out_sub_ds_mask) *out_sub_ds_mask = 0;

    float minp[3] = { src->verts[0].x, src->verts[0].y, src->verts[0].z };
    float maxp[3] = { src->verts[0].x, src->verts[0].y, src->verts[0].z };
    for (uint32_t i = 1; i < src->vert_count; i++) {
        const FnvPspVertex *v = &src->verts[i];
        if (v->x < minp[0]) minp[0] = v->x;
        if (v->y < minp[1]) minp[1] = v->y;
        if (v->z < minp[2]) minp[2] = v->z;
        if (v->x > maxp[0]) maxp[0] = v->x;
        if (v->y > maxp[1]) maxp[1] = v->y;
        if (v->z > maxp[2]) maxp[2] = v->z;
    }
    if (bounds_min) { bounds_min[0] = minp[0]; bounds_min[1] = minp[1]; bounds_min[2] = minp[2]; }
    if (bounds_max) { bounds_max[0] = maxp[0]; bounds_max[1] = maxp[1]; bounds_max[2] = maxp[2]; }

    bounds_center[0] = 0.5f * (minp[0] + maxp[0]);
    bounds_center[1] = minp[1]; /* Store base floor Y in bounds_center[1] so engine grounds meshes cleanly! */
    bounds_center[2] = 0.5f * (minp[2] + maxp[2]);
    float cy = 0.5f * (minp[1] + maxp[1]);
    float max_r2 = 0.0f;
    for (uint32_t i = 0; i < src->vert_count; i++) {
        float dx = src->verts[i].x - bounds_center[0];
        float dy = src->verts[i].y - cy;
        float dz = src->verts[i].z - bounds_center[2];
        float r2 = dx * dx + dy * dy + dz * dz;
        if (r2 > max_r2) max_r2 = r2;
    }
    *bounds_radius = sqrtf(max_r2);

    /* Lossless high-detail fast path (v0.14.0): preserve 100% of original retail FNV geometry,
     * UVs, normals, skin weights & submeshes for all PSP-budget meshes (<= 2,800 verts / <= 3,800 tris)
     * so characters, heads, weapons, Securitrons, flora, furniture & buildings stay razor-sharp! */
    if ((keep_pct >= 99 || (src->vert_count <= 2800u && src->idx_count <= 11400u)) && src->vert_count <= 65000u) {
        *out_v = (FnvPspVertex *)malloc(src->vert_count * sizeof(FnvPspVertex));
        memcpy(*out_v, src->verts, src->vert_count * sizeof(FnvPspVertex));
        if (src->has_weights && src->weights) {
            *out_w = (FnvPspSkinWeight *)malloc(src->vert_count * sizeof(FnvPspSkinWeight));
            if (*out_w) memcpy(*out_w, src->weights, src->vert_count * sizeof(FnvPspSkinWeight));
        }
        *out_vc = src->vert_count;
        pack_submesh_indices(src->indices, src->tri_sub, src->idx_count, NULL, src,
                             out_i, out_ic, out_subs, out_sub_n,
                             out_alpha_flags, out_sub_alpha_mask, out_sub_ds_mask);
        return;
    }

    float ext = fmaxf(maxp[0] - minp[0], fmaxf(maxp[1] - minp[1], maxp[2] - minp[2]));
    if (ext < 1e-4f) ext = 1.0f;

    uint32_t target_v = (uint32_t)((double)src->vert_count * (double)keep_pct / 100.0);
    if (target_v < 8) target_v = 8;
    if (target_v > 32000u) target_v = 32000u;
    float grid_res = (float)cbrt((double)target_v * 4.0);
    if (grid_res < 3.0f) grid_res = 3.0f;
    float cell = ext / grid_res;

    /* Determine primary submesh ownership per vertex so clustering NEVER welds across materials! */
    uint8_t *vert_sub = (uint8_t *)calloc(src->vert_count, 1);
    if (vert_sub && src->tri_sub && src->submesh_count > 1u) {
        for (uint32_t i = 0; i + 2 < src->idx_count; i += 3) {
            uint8_t sid = src->tri_sub[i / 3u];
            if (src->indices[i + 0] < src->vert_count) vert_sub[src->indices[i + 0]] = sid;
            if (src->indices[i + 1] < src->vert_count) vert_sub[src->indices[i + 1]] = sid;
            if (src->indices[i + 2] < src->vert_count) vert_sub[src->indices[i + 2]] = sid;
        }
    }

    uint32_t tbl_cap = 1;
    while (tbl_cap < src->vert_count * 2u) tbl_cap <<= 1;
    if (tbl_cap < 64) tbl_cap = 64;
    ClusterBucket *tbl = (ClusterBucket *)calloc(tbl_cap, sizeof(ClusterBucket));
    uint32_t *remap = (uint32_t *)malloc(src->vert_count * sizeof(uint32_t));
    uint32_t out_count = 0;

    /* v0.16.0 UV + Normal-Axis + Material-Preserving Spatial Clustering (learned from Vita FNV mesh_lod.h):
     * Keeps sharp 90-degree corners, UV islands, and submesh boundaries intact! */
    for (uint32_t i = 0; i < src->vert_count; i++) {
        const FnvPspVertex *v = &src->verts[i];
        int32_t gx = (int32_t)floorf((v->x - minp[0]) / cell);
        int32_t gy = (int32_t)floorf((v->y - minp[1]) / cell);
        int32_t gz = (int32_t)floorf((v->z - minp[2]) / cell);
        int32_t uvu = isfinite(v->u) ? (int32_t)floorf(v->u * 2.0f) : 0;
        int32_t uvv = isfinite(v->v) ? (int32_t)floorf(v->v * 2.0f) : 0;
        int8_t  ndir = dominant_normal_dir(v->nx, v->ny, v->nz);
        uint8_t sid  = vert_sub ? vert_sub[i] : 0u;
        uint32_t slot = hash_cell_ex(gx, gy, gz, uvu, uvv, ndir, sid) & (tbl_cap - 1);
        while (tbl[slot].occupied &&
               (tbl[slot].gx != gx || tbl[slot].gy != gy || tbl[slot].gz != gz ||
                tbl[slot].uv_u != uvu || tbl[slot].uv_v != uvv ||
                tbl[slot].norm_dir != ndir || tbl[slot].sub_id != sid)) {
            slot = (slot + 1) & (tbl_cap - 1);
        }
        if (!tbl[slot].occupied) {
            tbl[slot].occupied = 1;
            tbl[slot].gx = gx; tbl[slot].gy = gy; tbl[slot].gz = gz;
            tbl[slot].uv_u = uvu; tbl[slot].uv_v = uvv;
            tbl[slot].norm_dir = ndir; tbl[slot].sub_id = sid;
            tbl[slot].out_idx = out_count++;
            tbl[slot].color = v->color;
            tbl[slot].weight = (src->has_weights && src->weights) ? src->weights[i] : (FnvPspSkinWeight){ 1, 1, 255, 0 };
        }
        tbl[slot].count++;
        tbl[slot].sx += v->x; tbl[slot].sy += v->y; tbl[slot].sz += v->z;
        tbl[slot].su += v->u; tbl[slot].sv += v->v;
        tbl[slot].nx += v->nx; tbl[slot].ny += v->ny; tbl[slot].nz += v->nz;
        remap[i] = tbl[slot].out_idx;
    }
    free(vert_sub);

    FnvPspVertex *nv = (FnvPspVertex *)calloc(out_count ? out_count : 1, sizeof(FnvPspVertex));
    FnvPspSkinWeight *nw = src->has_weights ? (FnvPspSkinWeight *)calloc(out_count ? out_count : 1, sizeof(FnvPspSkinWeight)) : NULL;
    for (uint32_t s = 0; s < tbl_cap; s++) {
        if (!tbl[s].occupied) continue;
        uint32_t idx = tbl[s].out_idx;
        double inv = 1.0 / (double)tbl[s].count;
        double nx = tbl[s].nx * inv, ny = tbl[s].ny * inv, nz = tbl[s].nz * inv;
        double nlen = sqrt(nx * nx + ny * ny + nz * nz);
        if (nlen > 1e-6) { nx /= nlen; ny /= nlen; nz /= nlen; }
        else { nx = 0; ny = 0; nz = 1; }
        nv[idx].u = (float)(tbl[s].su * inv);
        nv[idx].v = (float)(tbl[s].sv * inv);
        nv[idx].color = tbl[s].color;
        nv[idx].nx = clamp_s8((float)nx);
        nv[idx].ny = clamp_s8((float)ny);
        nv[idx].nz = clamp_s8((float)nz);
        nv[idx].pad = 0;
        nv[idx].x = (float)(tbl[s].sx * inv);
        nv[idx].y = (float)(tbl[s].sy * inv);
        nv[idx].z = (float)(tbl[s].sz * inv);
        if (nw) nw[idx] = tbl[s].weight;
    }

    uint16_t *ni = NULL;
    uint32_t ni_count = 0;
    pack_submesh_indices(src->indices, src->tri_sub, src->idx_count, remap, src,
                         &ni, &ni_count, out_subs, out_sub_n,
                         out_alpha_flags, out_sub_alpha_mask, out_sub_ds_mask);

    free(tbl);
    free(remap);

    /* If clustering collapsed all triangles (tiny mesh), preserve original */
    if (ni_count == 0 && src->vert_count <= 65000u) {
        free(nv);
        free(nw);
        free(ni);
        *out_v = (FnvPspVertex *)malloc(src->vert_count * sizeof(FnvPspVertex));
        memcpy(*out_v, src->verts, src->vert_count * sizeof(FnvPspVertex));
        if (src->has_weights && src->weights) {
            *out_w = (FnvPspSkinWeight *)malloc(src->vert_count * sizeof(FnvPspSkinWeight));
            if (*out_w) memcpy(*out_w, src->weights, src->vert_count * sizeof(FnvPspSkinWeight));
        }
        *out_vc = src->vert_count;
        pack_submesh_indices(src->indices, src->tri_sub, src->idx_count, NULL, src,
                             out_i, out_ic, out_subs, out_sub_n,
                             out_alpha_flags, out_sub_alpha_mask, out_sub_ds_mask);
        return;
    }

    *out_v = nv;
    *out_w = nw;
    *out_vc = out_count;
    *out_i = ni;
    *out_ic = ni_count;
}

static int find_embedded_dds_path(const uint8_t *buf, size_t len, char *out_tex, size_t cap) {
    /* Scan BSShaderTextureSet / NiSourceTexture ASCII payloads for the primary diffuse *.dds path
     * while skipping normal/glow/spec masks (_n, _g, _m, _e, _sk). */
    for (size_t i = 0; i + 8 < len; i++) {
        if ((buf[i] == 't' || buf[i] == 'T') &&
            strncasecmp((const char *)(buf + i), "textures", 8) == 0 &&
            (buf[i + 8] == '\\' || buf[i + 8] == '/')) {
            char cand[256];
            size_t j = 0;
            while (i + j < len && j + 1 < sizeof(cand)) {
                unsigned char c = buf[i + j];
                if (c < 32 || c > 126) break;
                cand[j++] = (c == '\\') ? '/' : (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
                if (j >= 4 && strncasecmp(cand + j - 4, ".dds", 4) == 0) {
                    cand[j] = '\0';
                    if (tex_is_non_diffuse_map(cand)) break;
                    snprintf(cand + j - 4, sizeof(cand) - (j - 4), ".ptex");
                    snprintf(out_tex, cap, "%s", cand);
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int parse_kf_controller_header(const uint8_t *data, size_t len, char *out_name, size_t cap, float *out_fps) {
    /* Heuristic metadata extractor for NiControllerSequence / NiTransformData keyframe blocks */
    snprintf(out_name, cap, "clip");
    *out_fps = 30.0f;
    static const char *const kSeqWords[] = {
        "Forward", "Backward", "Idle", "Walk", "Run", "Sneak",
        "Attack", "Fire", "Reload", "Death", "Stagger", "Cast", "Equip", "Jump"
    };
    for (size_t i = 0; i + 4 < len && i < 8192; i++) {
        for (size_t w = 0; w < sizeof(kSeqWords) / sizeof(kSeqWords[0]); w++) {
            size_t wl = strlen(kSeqWords[w]);
            if (i + wl <= len && memcmp(data + i, kSeqWords[w], wl) == 0) {
                size_t j = 0;
                while (i + j < len && j + 1 < cap && data[i + j] >= 32 && data[i + j] < 127) {
                    out_name[j] = (char)data[i + j];
                    j++;
                }
                out_name[j] = '\0';
                return 1;
            }
        }
    }
    return 0;
}

static void quat_to_euler_xyz(float w, float x, float y, float z, float out[3]) {
    float sinr = 2.0f * (w * x + y * z);
    float cosr = 1.0f - 2.0f * (x * x + y * y);
    out[0] = atan2f(sinr, cosr);
    float sinp = 2.0f * (w * y - z * x);
    if (sinp > 1.0f) sinp = 1.0f;
    if (sinp < -1.0f) sinp = -1.0f;
    out[1] = asinf(sinp);
    float siny = 2.0f * (w * z + x * y);
    float cosy = 1.0f - 2.0f * (y * y + z * z);
    out[2] = atan2f(siny, cosy);
}

/*
 * Parse a real Gamebryo NiTransformData block into up to `frames` sampled FnvPspBoneKey entries.
 * Layout (NIF 20.2.0.7):
 *   uint32 num_rot_keys;
 *   if num_rot_keys > 0:
 *     uint32 rot_type; // 1=Linear, 2=Quadratic, 3=TBC, 4=XYZ
 *     for rot_type == 1/2: [float time, float w, x, y, z] * num_rot_keys (20 bytes/key)
 *   uint32 num_trans_keys;
 *   if num_trans_keys > 0:
 *     uint32 trans_type; // 1=Linear, 2=Quadratic
 *     for trans_type == 1: [float time, float x, y, z] * num_trans_keys (16 bytes/key)
 */
static int parse_transform_data_block(const uint8_t *blk, size_t bsz,
                                      FnvPspBoneKey *out_track, uint16_t frames) {
    BufReader r = { blk, bsz, 0 };
    uint32_t nrot = 0, rtype = 0;
    if (!br_u32(&r, &nrot) || nrot > 4096u) return 0;

    float rot_samples[64][3];
    uint32_t rot_got = 0;
    if (nrot > 0) {
        if (!br_u32(&r, &rtype)) return 0;
        if (rtype == 1u || rtype == 2u) {
            for (uint32_t k = 0; k < nrot; k++) {
                float t, qw, qx, qy, qz;
                if (!br_f32(&r, &t) || !br_f32(&r, &qw) || !br_f32(&r, &qx) ||
                    !br_f32(&r, &qy) || !br_f32(&r, &qz)) break;
                if (rot_got < 64) {
                    quat_to_euler_xyz(qw, qx, qy, qz, rot_samples[rot_got]);
                    rot_got++;
                }
            }
        } else {
            return 0;
        }
    }

    uint32_t ntrans = 0, ttype = 0;
    float tr_samples[64][3];
    uint32_t tr_got = 0;
    if (br_u32(&r, &ntrans) && ntrans > 0 && ntrans <= 4096u) {
        if (br_u32(&r, &ttype) && (ttype == 1u || ttype == 2u)) {
            size_t extra = (ttype == 2u) ? 24 : 0; /* Quadratic in/out tangents */
            for (uint32_t k = 0; k < ntrans; k++) {
                float t, tx, ty, tz;
                if (!br_f32(&r, &t) || !br_f32(&r, &tx) || !br_f32(&r, &ty) || !br_f32(&r, &tz)) break;
                if (extra && !br_skip(&r, extra)) break;
                if (tr_got < 64) {
                    tr_samples[tr_got][0] = tx;
                    tr_samples[tr_got][1] = ty;
                    tr_samples[tr_got][2] = tz;
                    tr_got++;
                }
            }
        }
    }

    if (rot_got == 0 && tr_got == 0) return 0;
    for (uint16_t f = 0; f < frames; f++) {
        memset(&out_track[f], 0, sizeof(FnvPspBoneKey));
        if (rot_got > 0) {
            uint32_t idx = (uint32_t)((f * rot_got) / frames);
            if (idx >= rot_got) idx = rot_got - 1;
            memcpy(out_track[f].rot_euler, rot_samples[idx], 3 * sizeof(float));
        }
        if (tr_got > 0) {
            uint32_t idx = (uint32_t)((f * tr_got) / frames);
            if (idx >= tr_got) idx = tr_got - 1;
            memcpy(out_track[f].pos, tr_samples[idx], 3 * sizeof(float));
        }
    }
    return 1;
}

int nif_bake_panm(const char *nif_or_kf_path,
                  const char *panm_path,
                  NifConvertStats *out_stats) {
    FILE *fp = fopen(nif_or_kf_path, "rb");
    if (!fp) return -1;
    uint64_t fsize = fs_file_size(nif_or_kf_path);
    if (fsize < 32 || fsize > 32u * 1024u * 1024u) { fclose(fp); return -1; }
    uint8_t *data = (uint8_t *)malloc((size_t)fsize);
    if (!data) { fclose(fp); return -1; }
    if (fread(data, 1, (size_t)fsize, fp) != (size_t)fsize) { free(data); fclose(fp); return -1; }
    fclose(fp);

    if (memcmp(data, "Gamebryo File Format", 20) != 0 &&
        memcmp(data, "NetImmerse File Format", 22) != 0) {
        free(data);
        return -1;
    }

    char clip_name[32];
    float fps = 30.0f;
    parse_kf_controller_header(data, (size_t)fsize, clip_name, sizeof(clip_name), &fps);

    const uint16_t max_bones = 12;
    const uint16_t frames = 16;
    FnvPspBoneKey baked[16][12];
    memset(baked, 0, sizeof(baked));
    int parsed_tracks = 0;

    /* Try full NIF v20.2.0.7 binary parse to decode real NiTransformData tracks */
    BufReader r = { data, (size_t)fsize, 0 };
    size_t nl = 0;
    while (nl < 128 && nl < r.len && data[nl] != '\n') nl++;
    if (nl < r.len) {
        r.pos = nl + 1;
        uint32_t ver = 0, uver = 0, nblocks = 0, uver2 = 0;
        uint8_t end = 0;
        if (br_u32(&r, &ver) && br_u8(&r, &end) && end == 1 &&
            br_u32(&r, &uver) && br_u32(&r, &nblocks) && nblocks > 0 && nblocks <= 50000u) {
            int ok = 1;
            if (ver >= 0x14020007u && uver >= 10u) {
                ok = br_u32(&r, &uver2) && br_short_str(&r, NULL, 0) &&
                     br_short_str(&r, NULL, 0) && br_short_str(&r, NULL, 0);
            }
            uint16_t ntypes = 0;
            if (ok && br_u16(&r, &ntypes) && ntypes > 0 && ntypes <= 2000u) {
                char **tnames = (char **)calloc(ntypes, sizeof(char *));
                uint16_t *btypes = (uint16_t *)calloc(nblocks, sizeof(uint16_t));
                uint32_t *bsizes = (uint32_t *)calloc(nblocks, sizeof(uint32_t));
                if (tnames && btypes && bsizes) {
                    for (uint32_t i = 0; i < ntypes && ok; i++) {
                        char tmp[128];
                        if (!br_sized_str(&r, tmp, sizeof(tmp))) ok = 0;
                        else tnames[i] = strdup(tmp);
                    }
                    for (uint32_t i = 0; i < nblocks && ok; i++) {
                        if (!br_u16(&r, &btypes[i]) || btypes[i] >= ntypes) ok = 0;
                    }
                    if (ver >= 0x14020007u) {
                        for (uint32_t i = 0; i < nblocks && ok; i++) ok = br_u32(&r, &bsizes[i]);
                    }
                    if (ok && ver >= 0x14010003u) {
                        uint32_t nstr = 0, mstr = 0;
                        if (!br_u32(&r, &nstr) || !br_u32(&r, &mstr) || nstr > 50000u) ok = 0;
                        for (uint32_t i = 0; i < nstr && ok; i++) ok = br_sized_str(&r, NULL, 0);
                    }
                    uint32_t ngrp = 0;
                    if (ok && br_u32(&r, &ngrp) && ngrp <= 10000u && br_skip(&r, (size_t)ngrp * 4)) {
                        size_t cur = r.pos;
                        for (uint32_t i = 0; i < nblocks && parsed_tracks < max_bones; i++) {
                            uint32_t bsz = bsizes[i];
                            if (bsz == 0 || cur > r.len || bsz > r.len - cur) break;
                            if (tnames[btypes[i]] && strcmp(tnames[btypes[i]], "NiTransformData") == 0) {
                                FnvPspBoneKey track[16];
                                if (parse_transform_data_block(data + cur, bsz, track, frames)) {
                                    for (uint16_t f = 0; f < frames; f++) baked[f][parsed_tracks] = track[f];
                                    parsed_tracks++;
                                }
                            }
                            cur += bsz;
                        }
                    }
                }
                if (tnames) { for (uint32_t i = 0; i < ntypes; i++) free(tnames[i]); free(tnames); }
                free(btypes); free(bsizes);
            }
        }
    }

    int has_seq = (parsed_tracks > 0);
    if (!has_seq) {
        for (size_t i = 0; i + 20 < (size_t)fsize; i++) {
            if (memcmp(data + i, "NiControllerSequence", 20) == 0 ||
                memcmp(data + i, "NiTransformData", 15) == 0) {
                has_seq = 1;
                break;
            }
        }
    }
    free(data);
    if (!has_seq) return 1;

    uint16_t bones = (parsed_tracks > 6) ? (uint16_t)parsed_tracks : 6u;
    /* Fill any unpopulated bone channels with smooth gait fallback */
    if (parsed_tracks == 0) {
        for (uint16_t f = 0; f < frames; f++) {
            float phase = ((float)f / (float)frames) * 6.2831853f;
            float s = sinf(phase);
            baked[f][0].pos[1] = fabsf(s) * 0.055f;
            baked[f][1].rot_euler[0] = 0.06f;
            baked[f][2].pos[1] = fabsf(s) * 0.03f;
            baked[f][3].rot_euler[0] = s * 0.58f;
            baked[f][4].rot_euler[0] = -s * 0.58f;
            baked[f][5].rot_euler[0] = 0.16f - s * 0.10f;
        }
    }

    FnvPspAnimHeader ah;
    memset(&ah, 0, sizeof(ah));
    ah.magic = FNVPSP_MAGIC_PANM;
    ah.version = FNVPSP_FMT_VERSION;
    snprintf(ah.name, sizeof(ah.name), "%s", clip_name);
    ah.bone_count = bones;
    ah.frame_count = frames;
    ah.fps = fps;
    ah.flags = 1u | (parsed_tracks > 0 ? 2u : 0u); /* bit 0=loop, bit 1=decoded real NiTransformData */

    FILE *ofp = fopen(panm_path, "wb");
    if (!ofp) return -1;
    fwrite(&ah, 1, sizeof(ah), ofp);
    for (uint16_t f = 0; f < frames; f++) {
        fwrite(baked[f], sizeof(FnvPspBoneKey), bones, ofp);
    }
    fclose(ofp);
    if (out_stats) out_stats->anim_clips_baked++;
    return 0;
}

/* Extract diffuse texture path, NiAlphaProperty & NiStencilProperty (draw_mode bits 10..11) for one shape */
static void extract_shape_material_props(const uint8_t *data,
                                         const size_t *block_offs,
                                         const uint32_t *block_sizes,
                                         const uint16_t *block_types,
                                         char *const *type_names,
                                         uint32_t num_blocks,
                                         const int32_t *props,
                                         uint8_t nprops,
                                         const char *default_tex,
                                         char out_tex[64],
                                         uint8_t *out_alpha,
                                         uint8_t *out_double_sided) {
    snprintf(out_tex, 64, "%.63s", default_tex ? default_tex : "");
    *out_alpha = 0;
    *out_double_sided = 0;
    int found_stex = 0;

    for (uint8_t p = 0; p < nprops; p++) {
        int32_t pb = props[p];
        if (pb < 0 || (uint32_t)pb >= num_blocks) continue;
        const char *ptn = type_names[block_types[pb]];
        if (!ptn) continue;

        /* NiAlphaProperty: NiObjectNET (name, dynamic num_extra_data, ctrl) + uint16 flags */
        if (strcmp(ptn, "NiAlphaProperty") == 0) {
            BufReader ar = { data + block_offs[pb], block_sizes[pb], 0 };
            uint32_t anm = 0, aext = 0, actrl = 0;
            uint16_t aflags = 0;
            if (br_u32(&ar, &anm) && br_u32(&ar, &aext) && aext <= 64u &&
                br_skip(&ar, (size_t)aext * 4u) && br_u32(&ar, &actrl) &&
                br_u16(&ar, &aflags)) {
                if ((aflags & 0x0201u) != 0u) *out_alpha = 1;
            }
            continue;
        }

        /* NiStencilProperty (Gamebryo 20.2.0.7 / v34): NiObjectNET + uint16 flags (bits 10..11 draw_mode: 0/3 = BOTH) */
        if (strcmp(ptn, "NiStencilProperty") == 0) {
            BufReader sr = { data + block_offs[pb], block_sizes[pb], 0 };
            uint32_t snm = 0, sext = 0, sctrl = 0;
            uint16_t sflags = 0;
            if (br_u32(&sr, &snm) && br_u32(&sr, &sext) && sext <= 64u &&
                br_skip(&sr, (size_t)sext * 4u) && br_u32(&sr, &sctrl) &&
                br_u16(&sr, &sflags)) {
                uint16_t draw_mode = (uint16_t)((sflags >> 10) & 3u);
                if (draw_mode == 3u || draw_mode == 0u) *out_double_sided = 1;
            }
            continue;
        }

        if (found_stex) continue;
        char cand_t[128];
        if (find_embedded_dds_path(data + block_offs[pb], block_sizes[pb], cand_t, sizeof(cand_t))) {
            const char *tb = (strlen(cand_t) >= 64u)
                ? (strrchr(cand_t, '/') ? strrchr(cand_t, '/') + 1 : cand_t) : cand_t;
            snprintf(out_tex, 64, "%.63s", tb);
            found_stex = 1;
            continue;
        }

        /* Follow BSShaderPPLightingProperty (dynamic num_extra_data!) -> BSShaderTextureSet ref */
        if (strstr(ptn, "Shader")) {
            BufReader sh = { data + block_offs[pb], block_sizes[pb], 0 };
            uint32_t sh_nm = 0, sh_ext = 0, sh_ctrl = 0;
            size_t scan_start = 0;
            if (br_u32(&sh, &sh_nm) && br_u32(&sh, &sh_ext) && sh_ext <= 64u &&
                br_skip(&sh, (size_t)sh_ext * 4u) && br_u32(&sh, &sh_ctrl)) {
                scan_start = sh.pos; /* Skip NiObjectNET + extra_data refs before reading shader fields */
            }
            size_t pbsz = block_sizes[pb];
            const uint8_t *pptr = data + block_offs[pb];
            /* Try exact v34 BSShaderPPLightingProperty offset (scan_start + 22: flags(2)+type(4)+sf1(4)+sf2(4)+env(4)+unk(4)) first */
            if (scan_start + 26u <= pbsz) {
                size_t off = scan_start + 22u;
                int32_t ref_i = (int32_t)((uint32_t)pptr[off] | ((uint32_t)pptr[off + 1] << 8) |
                                          ((uint32_t)pptr[off + 2] << 16) | ((uint32_t)pptr[off + 3] << 24));
                if (ref_i >= 0 && (uint32_t)ref_i < num_blocks &&
                    type_names[block_types[ref_i]] &&
                    strcmp(type_names[block_types[ref_i]], "BSShaderTextureSet") == 0) {
                    if (find_embedded_dds_path(data + block_offs[ref_i], block_sizes[ref_i], cand_t, sizeof(cand_t))) {
                        const char *tb = (strlen(cand_t) >= 64u)
                            ? (strrchr(cand_t, '/') ? strrchr(cand_t, '/') + 1 : cand_t) : cand_t;
                        snprintf(out_tex, 64, "%.63s", tb);
                        found_stex = 1;
                        continue;
                    }
                }
            }
            /* Fallback: scan remaining shader payload after NiObjectNET for a BSShaderTextureSet ref */
            for (size_t off = scan_start; off + 4 <= pbsz; off += 2) {
                int32_t ref_i = (int32_t)((uint32_t)pptr[off] | ((uint32_t)pptr[off + 1] << 8) |
                                          ((uint32_t)pptr[off + 2] << 16) | ((uint32_t)pptr[off + 3] << 24));
                if (ref_i >= 0 && (uint32_t)ref_i < num_blocks &&
                    type_names[block_types[ref_i]] &&
                    strcmp(type_names[block_types[ref_i]], "BSShaderTextureSet") == 0) {
                    if (find_embedded_dds_path(data + block_offs[ref_i], block_sizes[ref_i], cand_t, sizeof(cand_t))) {
                        const char *tb = (strlen(cand_t) >= 64u)
                            ? (strrchr(cand_t, '/') ? strrchr(cand_t, '/') + 1 : cand_t) : cand_t;
                        snprintf(out_tex, 64, "%.63s", tb);
                        found_stex = 1;
                        break;
                    }
                }
            }
        }
    }
}

/* Extract NiSkinData overall transform (inv maps geom->skeleton-root) & canonical 8-bone skin weights */
static FnvPspSkinWeight *extract_skin_data(const uint8_t *data,
                                           const size_t *block_offs,
                                           const uint32_t *block_sizes,
                                           const char *const *blk_names,
                                           uint32_t num_blocks,
                                           int32_t skin_ref,
                                           size_t geom_boff,
                                           uint32_t geom_bsz,
                                           uint32_t *out_sw_cnt,
                                           NifMat4 *out_overall_inv,
                                           int *out_has_overall) {
    *out_sw_cnt = 0;
    *out_has_overall = 0;
    *out_overall_inv = nif_mat_identity();
    if (skin_ref < 0 || (uint32_t)skin_ref >= num_blocks) return NULL;

    uint32_t si = (uint32_t)skin_ref;
    BufReader sr = { data + block_offs[si], block_sizes[si], 0 };
    uint32_t sd_u = 0xFFFFFFFFu, sp_u = 0xFFFFFFFFu, sr_u = 0xFFFFFFFFu, nb = 0;
    if (!br_u32(&sr, &sd_u) || !br_u32(&sr, &sp_u) || !br_u32(&sr, &sr_u) ||
        !br_u32(&sr, &nb) || nb == 0 || nb > 256u ||
        (int32_t)sd_u < 0 || (uint32_t)sd_u >= num_blocks) {
        return NULL;
    }

    uint8_t bmap[256];
    for (uint32_t bk = 0; bk < nb; bk++) {
        uint32_t bn_u = 0;
        if (!br_u32(&sr, &bn_u)) return NULL;
        int32_t bni = (int32_t)bn_u;
        const char *bnm = (bni >= 0 && (uint32_t)bni < num_blocks) ? blk_names[bni] : NULL;
        bmap[bk] = nif_map_bone_name(bnm);
    }

    if (geom_bsz < 6u) return NULL;
    uint16_t geom_nv = (uint16_t)(data[geom_boff + 4] | (data[geom_boff + 5] << 8));
    if (geom_nv == 0 || geom_nv > 32768u) return NULL;

    uint32_t sdi = sd_u;
    BufReader sdr = { data + block_offs[sdi], block_sizes[sdi], 0 };
    NifMat4 ov = nif_mat_identity();
    /* NiSkinData SkinTransform layout: rot[3][3] (36B), trans[3] (12B), scale (4B) */
    if (!br_f32(&sdr, &ov.r[0][0]) || !br_f32(&sdr, &ov.r[0][1]) || !br_f32(&sdr, &ov.r[0][2]) ||
        !br_f32(&sdr, &ov.r[1][0]) || !br_f32(&sdr, &ov.r[1][1]) || !br_f32(&sdr, &ov.r[1][2]) ||
        !br_f32(&sdr, &ov.r[2][0]) || !br_f32(&sdr, &ov.r[2][1]) || !br_f32(&sdr, &ov.r[2][2]) ||
        !br_f32(&sdr, &ov.t[0])    || !br_f32(&sdr, &ov.t[1])    || !br_f32(&sdr, &ov.t[2])    ||
        !br_f32(&sdr, &ov.s)) {
        return NULL;
    }
    float r0_n = ov.r[0][0] * ov.r[0][0] + ov.r[0][1] * ov.r[0][1] + ov.r[0][2] * ov.r[0][2];
    if (isfinite(ov.s) && ov.s > 1e-4f && ov.s < 1e4f && r0_n > 0.25f && r0_n < 4.0f &&
        isfinite(ov.t[0]) && isfinite(ov.t[1]) && isfinite(ov.t[2])) {
        *out_overall_inv = nif_mat_inv(&ov);
        *out_has_overall = 1;
    }

    uint32_t sd_nb = 0;
    uint8_t has_w = 0;
    if (!br_u32(&sdr, &sd_nb) || !br_u8(&sdr, &has_w) || !has_w || sd_nb != nb) {
        return NULL;
    }

    float (*wacc)[FNVPSP_SKIN_BONES] = (float (*)[FNVPSP_SKIN_BONES])calloc(geom_nv, sizeof(*wacc));
    if (!wacc) return NULL;

    int any_w = 0;
    for (uint32_t bk = 0; bk < sd_nb; bk++) {
        uint16_t bnv = 0;
        if (!br_skip(&sdr, 52 + 16) || !br_u16(&sdr, &bnv)) break;
        uint8_t cb = bmap[bk];
        for (uint32_t vk = 0; vk < bnv; vk++) {
            uint16_t vi = 0; float wt = 0.0f;
            if (!br_u16(&sdr, &vi) || !br_f32(&sdr, &wt)) break;
            if (vi < geom_nv && wt > 0.001f && isfinite(wt)) {
                wacc[vi][cb] += wt;
                any_w = 1;
            }
        }
    }

    FnvPspSkinWeight *sw = NULL;
    if (any_w) {
        sw = (FnvPspSkinWeight *)calloc(geom_nv, sizeof(FnvPspSkinWeight));
        if (sw) {
            *out_sw_cnt = geom_nv;
            for (uint32_t vi = 0; vi < geom_nv; vi++) {
                uint8_t b0 = 1, b1 = 1;
                float w0 = 0.0f, w1 = 0.0f;
                for (uint8_t cb = 0; cb < FNVPSP_SKIN_BONES; cb++) {
                    float w = wacc[vi][cb];
                    if (w > w0) { w1 = w0; b1 = b0; w0 = w; b0 = cb; }
                    else if (w > w1) { w1 = w; b1 = cb; }
                }
                float tot = w0 + w1;
                if (tot > 1e-4f) {
                    int iw0 = (int)lrintf((w0 / tot) * 255.0f);
                    if (iw0 < 0) iw0 = 0;
                    if (iw0 > 255) iw0 = 255;
                    sw[vi].b0 = b0;
                    sw[vi].b1 = b1;
                    sw[vi].w0 = (uint8_t)iw0;
                    sw[vi].w1 = (uint8_t)(255 - iw0);
                } else {
                    sw[vi] = (FnvPspSkinWeight){ 1, 1, 255, 0 };
                }
            }
        }
    }
    free(wacc);
    return sw;
}

/* Parse Havok bhkBoxShape & bhkConvexVerticesShape into raw Gamebryo Y-up AABB (1 Havok m = 70 GU) */
static int extract_havok_bounds(const uint8_t *data,
                                const size_t *block_offs,
                                const uint32_t *block_sizes,
                                const uint16_t *block_types,
                                char *const *type_names,
                                uint32_t num_blocks,
                                float out_min[3],
                                float out_max[3]) {
    int found = 0;
    float mn[3] = { 1e9f, 1e9f, 1e9f };
    float mx[3] = { -1e9f, -1e9f, -1e9f };
    const float kHavokToGu = 70.0f;

    for (uint32_t i = 0; i < num_blocks; i++) {
        const char *tn = type_names[block_types[i]];
        if (!tn || block_sizes[i] < 24u) continue;
        BufReader hr = { data + block_offs[i], block_sizes[i], 0 };

        if (strcmp(tn, "bhkBoxShape") == 0) {
            uint32_t mat = 0; float rad = 0.0f, hx = 0.0f, hy = 0.0f, hz = 0.0f;
            if (br_u32(&hr, &mat) && br_f32(&hr, &rad) && br_skip(&hr, 8) &&
                br_f32(&hr, &hx) && br_f32(&hr, &hy) && br_f32(&hr, &hz) &&
                isfinite(hx) && isfinite(hy) && isfinite(hz) &&
                hx > 0.0f && hy > 0.0f && hz > 0.0f && hx < 500.0f && hy < 500.0f && hz < 500.0f) {
                /* Gamebryo Z-up (hx,hy,hz) -> PSP Y-up (X=hx, Y=hz, Z=hy) */
                float ax = hx * kHavokToGu, ay = hz * kHavokToGu, az = hy * kHavokToGu;
                if (-ax < mn[0]) mn[0] = -ax;
                if (-ay < mn[1]) mn[1] = -ay;
                if (-az < mn[2]) mn[2] = -az;
                if (ax > mx[0]) mx[0] = ax;
                if (ay > mx[1]) mx[1] = ay;
                if (az > mx[2]) mx[2] = az;
                found = 1;
            }
        } else if (strcmp(tn, "bhkConvexVerticesShape") == 0) {
            uint32_t mat = 0, nverts = 0; float rad = 0.0f;
            if (br_u32(&hr, &mat) && br_f32(&hr, &rad) && br_skip(&hr, 16) &&
                br_u32(&hr, &nverts) && nverts > 0u && nverts <= 4096u &&
                br_has(&hr, (size_t)nverts * 16u)) {
                for (uint32_t k = 0; k < nverts; k++) {
                    float vx = 0, vy = 0, vz = 0, vw = 0;
                    if (!br_f32(&hr, &vx) || !br_f32(&hr, &vy) || !br_f32(&hr, &vz) || !br_f32(&hr, &vw)) break;
                    if (!isfinite(vx) || !isfinite(vy) || !isfinite(vz)) continue;
                    float px = vx * kHavokToGu, py = vz * kHavokToGu, pz = -vy * kHavokToGu;
                    if (px < mn[0]) mn[0] = px;
                    if (py < mn[1]) mn[1] = py;
                    if (pz < mn[2]) mn[2] = pz;
                    if (px > mx[0]) mx[0] = px;
                    if (py > mx[1]) mx[1] = py;
                    if (pz > mx[2]) mx[2] = pz;
                    found = 1;
                }
            }
        }
    }
    if (found) {
        out_min[0] = mn[0]; out_min[1] = mn[1]; out_min[2] = mn[2];
        out_max[0] = mx[0]; out_max[1] = mx[1]; out_max[2] = mx[2];
    }
    return found;
}

int nif_convert_to_pmdl(const char *nif_path,
                        const char *pmdl_path,
                        int keep_pct,
                        NifConvertStats *out_stats) {
    FILE *fp = fopen(nif_path, "rb");
    if (!fp) return -1;
    uint64_t fsize = fs_file_size(nif_path);
    if (fsize < 64 || fsize > 64u * 1024u * 1024u) { fclose(fp); return -1; }

    uint8_t *data = (uint8_t *)malloc((size_t)fsize);
    if (!data) { fclose(fp); return -1; }
    if (fread(data, 1, (size_t)fsize, fp) != (size_t)fsize) { free(data); fclose(fp); return -1; }
    fclose(fp);

    BufReader r = { data, (size_t)fsize, 0 };
    /* Header version line ending with '\n' */
    size_t nl = 0;
    while (nl < 128 && nl < r.len && data[nl] != '\n') nl++;
    if (nl >= r.len || (memcmp(data, "Gamebryo File Format", 20) != 0 &&
                        memcmp(data, "NetImmerse File Format", 22) != 0)) {
        free(data);
        return -1;
    }
    r.pos = nl + 1;

    uint32_t version = 0, user_ver = 0, num_blocks = 0, user_ver2 = 0;
    uint8_t endian = 1;
    if (!br_u32(&r, &version) || !br_u8(&r, &endian) || endian != 1 ||
        !br_u32(&r, &user_ver) || !br_u32(&r, &num_blocks)) {
        free(data);
        return -1;
    }
    if (num_blocks == 0 || num_blocks > 50000u) { free(data); return -1; }

    if (version >= 0x14020007u && user_ver >= 10u) {
        if (!br_u32(&r, &user_ver2)) { free(data); return -1; }
        /* Creator, Export Info 1, Export Info 2 short strings */
        if (!br_short_str(&r, NULL, 0) || !br_short_str(&r, NULL, 0) || !br_short_str(&r, NULL, 0)) {
            free(data);
            return -1;
        }
    }

    uint16_t num_types = 0;
    if (!br_u16(&r, &num_types) || num_types > 2000u) { free(data); return -1; }

    char **type_names = (char **)calloc(num_types ? num_types : 1, sizeof(char *));
    uint16_t *block_types = (uint16_t *)calloc(num_blocks, sizeof(uint16_t));
    uint32_t *block_sizes = (uint32_t *)calloc(num_blocks, sizeof(uint32_t));
    if (!type_names || !block_types || !block_sizes) {
        free(type_names); free(block_types); free(block_sizes); free(data);
        return -1;
    }

    int rc = -1;
    char **str_table = NULL;
    uint32_t num_strs = 0;
    uint32_t has_skinning = 0, has_havok = 0, has_anim_seq = 0, bone_nodes = 0;
    for (uint32_t i = 0; i < num_types; i++) {
        char tmp[128];
        if (!br_sized_str(&r, tmp, sizeof(tmp))) goto cleanup;
        type_names[i] = strdup(tmp);
        if (strstr(tmp, "NiSkin")) has_skinning = 1;
        if (strncmp(tmp, "bhk", 3) == 0) has_havok = 1;
        if (strcmp(tmp, "NiControllerSequence") == 0) has_anim_seq = 1;
        if (strcmp(tmp, "NiNode") == 0) bone_nodes++;
    }
    for (uint32_t i = 0; i < num_blocks; i++) {
        if (!br_u16(&r, &block_types[i]) || block_types[i] >= num_types) goto cleanup;
    }
    if (version >= 0x14020007u) {
        for (uint32_t i = 0; i < num_blocks; i++) {
            if (!br_u32(&r, &block_sizes[i])) goto cleanup;
        }
    }

    if (version >= 0x14010003u) {
        uint32_t max_str = 0;
        if (!br_u32(&r, &num_strs) || !br_u32(&r, &max_str)) goto cleanup;
        (void)max_str;
        if (num_strs > 50000u) goto cleanup;
        if (num_strs > 0) {
            str_table = (char **)calloc(num_strs, sizeof(char *));
            if (!str_table) goto cleanup;
            for (uint32_t i = 0; i < num_strs; i++) {
                char stmp[256];
                if (!br_sized_str(&r, stmp, sizeof(stmp))) goto cleanup;
                str_table[i] = strdup(stmp);
            }
        }
    }

    uint32_t num_groups = 0;
    if (!br_u32(&r, &num_groups) || num_groups > 10000u) goto cleanup;
    if (!br_skip(&r, (size_t)num_groups * 4)) goto cleanup;

    /* Pass 1: Index block byte offsets & parse NiNode / NiTriShape / NiTriStrips scene-graph,
     * per-shape BSShaderTextureSet diffuse paths, and NiSkinInstance/NiSkinData bone weights! */
    size_t *block_offs = (size_t *)calloc(num_blocks, sizeof(size_t));
    NifMat4 *local_xf  = (NifMat4 *)calloc(num_blocks, sizeof(NifMat4));
    NifMat4 *world_xf  = (NifMat4 *)calloc(num_blocks, sizeof(NifMat4));
    uint8_t *xf_valid  = (uint8_t *)calloc(num_blocks, sizeof(uint8_t));
    uint8_t *blk_skip  = (uint8_t *)calloc(num_blocks, sizeof(uint8_t));
    uint8_t *has_parent = (uint8_t *)calloc(num_blocks, sizeof(uint8_t));
    int32_t *shape_data_ref = (int32_t *)malloc(num_blocks * sizeof(int32_t));
    int32_t *data_skin_ref  = (int32_t *)malloc(num_blocks * sizeof(int32_t));
    int32_t *data_shape_ref = (int32_t *)malloc(num_blocks * sizeof(int32_t));
    const char **blk_names  = (const char **)calloc(num_blocks, sizeof(const char *));
    int32_t (*shape_props)[8] = (int32_t (*)[8])malloc(num_blocks * sizeof(*shape_props));
    uint8_t *shape_nprops     = (uint8_t *)calloc(num_blocks, sizeof(uint8_t));
    uint8_t *data_is_skinned = (uint8_t *)calloc(num_blocks, sizeof(uint8_t));
    uint8_t *data_has_xform  = (uint8_t *)calloc(num_blocks, sizeof(uint8_t));
    NifMat4 *data_xform      = (NifMat4 *)calloc(num_blocks, sizeof(NifMat4));
    uint8_t *data_excluded   = (uint8_t *)calloc(num_blocks, sizeof(uint8_t));
    int32_t **node_children  = (int32_t **)calloc(num_blocks, sizeof(int32_t *));
    uint32_t *node_nchild    = (uint32_t *)calloc(num_blocks, sizeof(uint32_t));
    if (!block_offs || !local_xf || !world_xf || !xf_valid || !blk_skip || !has_parent ||
        !shape_data_ref || !data_skin_ref || !data_shape_ref || !blk_names || !shape_props || !shape_nprops ||
        !data_is_skinned || !data_has_xform || !data_xform || !data_excluded ||
        !node_children || !node_nchild) {
        free(block_offs); free(local_xf); free(world_xf); free(xf_valid); free(blk_skip);
        free(has_parent); free(shape_data_ref); free(data_skin_ref); free(data_shape_ref);
        free(blk_names); free(shape_props); free(shape_nprops); free(data_is_skinned);
        free(data_has_xform); free(data_xform); free(data_excluded); free(node_children); free(node_nchild);
        goto cleanup;
    }
    for (uint32_t i = 0; i < num_blocks; i++) {
        local_xf[i] = nif_mat_identity();
        world_xf[i] = nif_mat_identity();
        data_xform[i] = nif_mat_identity();
        shape_data_ref[i] = -1;
        data_skin_ref[i] = -1;
        data_shape_ref[i] = -1;
    }

    size_t cursor = r.pos;
    for (uint32_t i = 0; i < num_blocks; i++) {
        uint32_t bsz = block_sizes[i];
        block_offs[i] = cursor;
        if (bsz == 0 || cursor > r.len || bsz > r.len - cursor) break;
        const char *tname = type_names[block_types[i]];
        int is_node = (tname && (strcmp(tname, "NiNode") == 0 || strcmp(tname, "BSFadeNode") == 0 ||
                                 strcmp(tname, "BSOrderedNode") == 0 || strcmp(tname, "BSMultiBoundNode") == 0 ||
                                 strcmp(tname, "NiBillboardNode") == 0 || strcmp(tname, "NiSwitchNode") == 0 ||
                                 strcmp(tname, "NiLODNode") == 0 || strcmp(tname, "BSLeafAnimNode") == 0));
        int is_geom = (tname && (strcmp(tname, "NiTriShape") == 0 || strcmp(tname, "NiTriStrips") == 0));
        if (is_node || is_geom) {
            BufReader br = { data + cursor, bsz, 0 };
            uint32_t name_u = 0, nextra = 0, ctrl_u = 0, nprops = 0, coll_u = 0;
            uint16_t av_flags = 0;
            NifMat4 lm = nif_mat_identity();
            int32_t saved_props[8];
            uint8_t saved_np = 0;
            int ok_av = 0;
            if (br_u32(&br, &name_u) && br_u32(&br, &nextra) && nextra <= 64u &&
                br_skip(&br, (size_t)nextra * 4u) && br_u32(&br, &ctrl_u) && br_u16(&br, &av_flags) &&
                br_f32(&br, &lm.t[0]) && br_f32(&br, &lm.t[1]) && br_f32(&br, &lm.t[2]) &&
                br_f32(&br, &lm.r[0][0]) && br_f32(&br, &lm.r[0][1]) && br_f32(&br, &lm.r[0][2]) &&
                br_f32(&br, &lm.r[1][0]) && br_f32(&br, &lm.r[1][1]) && br_f32(&br, &lm.r[1][2]) &&
                br_f32(&br, &lm.r[2][0]) && br_f32(&br, &lm.r[2][1]) && br_f32(&br, &lm.r[2][2]) &&
                br_f32(&br, &lm.s) && br_u32(&br, &nprops) && nprops <= 64u) {
                int p_ok = 1;
                for (uint32_t p = 0; p < nprops; p++) {
                    uint32_t pu = 0;
                    if (!br_u32(&br, &pu)) { p_ok = 0; break; }
                    if (saved_np < 8) saved_props[saved_np++] = (int32_t)pu;
                }
                if (p_ok && br_u32(&br, &coll_u)) {
                    float r0 = lm.r[0][0] * lm.r[0][0] + lm.r[0][1] * lm.r[0][1] + lm.r[0][2] * lm.r[0][2];
                    if (isfinite(lm.s) && lm.s > 1e-4f && lm.s < 1e4f && r0 > 0.25f && r0 < 4.0f) {
                        ok_av = 1;
                    }
                }
            }
            if (ok_av) {
                local_xf[i] = lm;
                xf_valid[i] = 1;
                int32_t sidx = (int32_t)name_u;
                const char *bname = (sidx >= 0 && (uint32_t)sidx < num_strs && str_table) ? str_table[sidx] : NULL;
                blk_names[i] = bname;
                if ((av_flags & 1u) || nif_name_is_excluded(bname)) {
                    blk_skip[i] = 1;
                }
                if (is_node) {
                    uint32_t nch = 0;
                    if (br_u32(&br, &nch) && nch > 0 && nch <= 2048u && br_has(&br, (size_t)nch * 4u)) {
                        node_children[i] = (int32_t *)malloc((size_t)nch * sizeof(int32_t));
                        if (node_children[i]) {
                            node_nchild[i] = nch;
                            for (uint32_t c = 0; c < nch; c++) {
                                uint32_t cu = 0;
                                br_u32(&br, &cu);
                                int32_t ci = (int32_t)cu;
                                node_children[i][c] = ci;
                                if (ci >= 0 && (uint32_t)ci < num_blocks) has_parent[ci] = 1;
                            }
                        }
                    }
                } else if (is_geom) {
                    shape_nprops[i] = saved_np;
                    for (uint8_t p = 0; p < saved_np; p++) shape_props[i][p] = saved_props[p];
                    uint32_t dref_u = 0xFFFFFFFFu, sref_u = 0xFFFFFFFFu;
                    if (br_u32(&br, &dref_u) && br_u32(&br, &sref_u)) {
                        int32_t dref = (int32_t)dref_u;
                        int32_t sref = (int32_t)sref_u;
                        if (dref >= 0 && (uint32_t)dref < num_blocks) {
                            shape_data_ref[i] = dref;
                            data_shape_ref[dref] = (int32_t)i;
                            if (sref >= 0 && (uint32_t)sref < num_blocks) {
                                data_is_skinned[dref] = 1;
                                data_skin_ref[dref] = sref;
                            }
                            if (blk_skip[i]) data_excluded[dref] = 1;
                        }
                    }
                }
            }
        }
        cursor += bsz;
    }

    /* Propagate cumulative NiNode scene-graph world transforms via iterative BFS stack (depth <= 32) */
    uint32_t baked_xforms = 0;
    {
        uint32_t stack_idx[4096];
        uint8_t  stack_skip[4096];
        uint8_t  visited_cap = 0;
        (void)visited_cap;
        uint8_t *visited = (uint8_t *)calloc(num_blocks, sizeof(uint8_t));
        if (visited) {
            int sp = 0;
            for (uint32_t i = 0; i < num_blocks && sp < 4095; i++) {
                if (!has_parent[i] && xf_valid[i]) {
                    world_xf[i] = local_xf[i];
                    visited[i] = 1;
                    stack_idx[sp] = i;
                    stack_skip[sp] = blk_skip[i];
                    sp++;
                }
            }
            while (sp > 0) {
                uint32_t u = stack_idx[--sp];
                uint8_t  sk = stack_skip[sp];
                if (shape_data_ref[u] >= 0) {
                    uint32_t dref = (uint32_t)shape_data_ref[u];
                    if (sk) {
                        data_excluded[dref] = 1;
                    } else if (!data_is_skinned[dref]) {
                        data_xform[dref] = world_xf[u];
                        data_has_xform[dref] = 1;
                        baked_xforms++;
                    }
                }
                for (uint32_t c = 0; c < node_nchild[u] && sp < 4095; c++) {
                    int32_t ci = node_children[u][c];
                    if (ci < 0 || (uint32_t)ci >= num_blocks || visited[ci]) continue;
                    visited[ci] = 1;
                    world_xf[ci] = xf_valid[ci] ? nif_mat_mul(&world_xf[u], &local_xf[ci]) : world_xf[u];
                    stack_idx[sp] = (uint32_t)ci;
                    stack_skip[sp] = (uint8_t)(sk | blk_skip[ci]);
                    sp++;
                }
            }
            free(visited);
        }
    }

    int is_char_nif = (has_skinning ||
                       strstr(nif_path, "characters") != NULL || strstr(nif_path, "Characters") != NULL ||
                       strstr(nif_path, "armor") != NULL || strstr(nif_path, "Armor") != NULL ||
                       strstr(nif_path, "creatures") != NULL || strstr(nif_path, "Creatures") != NULL);
    int is_human_body_nif = is_char_nif &&
                            strstr(nif_path, "head") == NULL && strstr(nif_path, "Head") == NULL &&
                            strstr(nif_path, "creatures") == NULL && strstr(nif_path, "Creatures") == NULL;

    MeshAccum accum;
    memset(&accum, 0, sizeof(accum));
    int src_v = 0, src_t = 0;
    uint32_t shapes_found = 0;

    /* Helper lambda-style logic: resolve per-shape diffuse .ptex from BSShaderPPLightingProperty / BSShaderTextureSet */
    char default_tex[64];
    default_tex[0] = '\0';
    {
        char embedded_tex[128];
        if (find_embedded_dds_path(data, (size_t)fsize, embedded_tex, sizeof(embedded_tex))) {
            const char *tbase = embedded_tex;
            if (strlen(embedded_tex) >= sizeof(default_tex)) {
                const char *sl = strrchr(embedded_tex, '/');
                tbase = sl ? sl + 1 : embedded_tex;
            }
            snprintf(default_tex, sizeof(default_tex), "%.63s", tbase);
        }
    }

    float havok_min[3] = { 0, 0, 0 }, havok_max[3] = { 0, 0, 0 };
    int has_havok_bounds = extract_havok_bounds(data, block_offs, block_sizes, block_types,
                                                type_names, num_blocks, havok_min, havok_max);
    if (has_havok_bounds) has_havok = 1;

    if (is_human_body_nif) {
        /* Parse each submesh independently so stray bone-origin/sub-foot sleeves or meatcaps
         * are rejected BEFORE merging & decimation, while extracting real NiSkinData bone weights,
         * NiSkinData overall transform, AND per-shape multi-material textures/alpha/double-sided! */
        typedef struct SubEntry {
            MeshAccum acc;
            int sv, st;
            float min_y, max_y;
            char tex_name[64];
            uint8_t is_alpha;
            uint8_t is_ds;
        } SubEntry;
        SubEntry subs[64];
        int sub_n = 0;
        memset(subs, 0, sizeof(subs));

        for (uint32_t i = 0; i < num_blocks && sub_n < 64; i++) {
            uint32_t bsz = block_sizes[i];
            size_t boff = block_offs[i];
            if (bsz == 0 || boff > r.len || bsz > r.len - boff) break;
            const char *tname = type_names[block_types[i]];
            if (tname && (strcmp(tname, "NiTriShapeData") == 0 || strcmp(tname, "NiTriStripsData") == 0)) {
                if (data_excluded[i]) continue;
                int is_strips = (strcmp(tname, "NiTriStripsData") == 0);
                const NifMat4 *xfp = data_has_xform[i] ? &data_xform[i] : NULL;

                uint32_t sw_cnt = 0;
                NifMat4 ov_inv;
                int has_ov = 0;
                FnvPspSkinWeight *sw = extract_skin_data(data, block_offs, block_sizes, blk_names,
                                                         num_blocks, data_skin_ref[i], boff, bsz,
                                                         &sw_cnt, &ov_inv, &has_ov);
                if (!xfp && has_ov) xfp = &ov_inv;

                char sub_tex[64];
                uint8_t sub_alpha = 0, sub_ds = 0;
                int32_t sh_blk = data_shape_ref[i];
                if (sh_blk >= 0 && (uint32_t)sh_blk < num_blocks) {
                    extract_shape_material_props(data, block_offs, block_sizes, block_types,
                                                 type_names, num_blocks, shape_props[sh_blk],
                                                 shape_nprops[sh_blk], default_tex,
                                                 sub_tex, &sub_alpha, &sub_ds);
                } else {
                    snprintf(sub_tex, sizeof(sub_tex), "%.63s", default_tex);
                }

                if (parse_geometry_block(data + boff, bsz, is_strips, version, user_ver, xfp,
                                         sw, sw_cnt, 0,
                                         &subs[sub_n].acc, &subs[sub_n].sv, &subs[sub_n].st) == 0 &&
                    subs[sub_n].acc.vert_count > 0) {
                    float mny = subs[sub_n].acc.verts[0].y, mxy = mny;
                    for (uint32_t k = 1; k < subs[sub_n].acc.vert_count; k++) {
                        float y = subs[sub_n].acc.verts[k].y;
                        if (y < mny) mny = y;
                        if (y > mxy) mxy = y;
                    }
                    subs[sub_n].min_y = mny;
                    subs[sub_n].max_y = mxy;
                    snprintf(subs[sub_n].tex_name, sizeof(subs[sub_n].tex_name), "%.63s", sub_tex);
                    subs[sub_n].is_alpha = sub_alpha;
                    subs[sub_n].is_ds = sub_ds;
                    sub_n++;
                } else {
                    free(subs[sub_n].acc.verts);
                    free(subs[sub_n].acc.weights);
                    free(subs[sub_n].acc.indices);
                    free(subs[sub_n].acc.tri_sub);
                    memset(&subs[sub_n], 0, sizeof(SubEntry));
                }
                free(sw);
            }
        }

        /* Identify primary humanoid torso/body submesh (largest vertical span * sqrt(tris)) */
        int pri = -1;
        float best_score = -1.0f;
        for (int s = 0; s < sub_n; s++) {
            float sp = subs[s].max_y - subs[s].min_y;
            float sc = sp * sqrtf((float)(subs[s].st > 0 ? subs[s].st : 1));
            if (sc > best_score) { best_score = sc; pri = s; }
        }
        float pri_min_y = (pri >= 0) ? subs[pri].min_y : 0.0f;
        float pri_max_y = (pri >= 0) ? subs[pri].max_y : 100.0f;
        float floor_guard = (pri_max_y > 45.0f && pri_min_y < -1.5f) ? -0.75f : (pri_min_y - 2.0f);

        for (int s = 0; s < sub_n; s++) {
            int keep = 1;
            if (s != pri && pri >= 0 && pri_max_y > 45.0f) {
                if (subs[s].min_y < floor_guard) keep = 0;
                if (subs[s].max_y < 14.0f) keep = 0;
            }
            if (keep) {
                uint8_t sub_id = accum_get_or_add_submesh(&accum, subs[s].tex_name, subs[s].is_alpha, subs[s].is_ds);
                uint32_t base_v = accum.vert_count;
                for (uint32_t k = 0; k < subs[s].acc.vert_count; k++) {
                    const FnvPspSkinWeight *wp = (subs[s].acc.has_weights && subs[s].acc.weights) ? &subs[s].acc.weights[k] : NULL;
                    accum_add_vert_w(&accum, &subs[s].acc.verts[k], wp);
                }
                for (uint32_t t = 0; t + 2 < subs[s].acc.idx_count; t += 3) {
                    uint32_t a = subs[s].acc.indices[t + 0];
                    uint32_t b = subs[s].acc.indices[t + 1];
                    uint32_t c = subs[s].acc.indices[t + 2];
                    if (pri_max_y > 45.0f &&
                        (subs[s].acc.verts[a].y < -0.75f ||
                         subs[s].acc.verts[b].y < -0.75f ||
                         subs[s].acc.verts[c].y < -0.75f)) {
                        continue;
                    }
                    accum_add_tri_sub(&accum, base_v + a, base_v + b, base_v + c, sub_id);
                }
                src_v += subs[s].sv;
                src_t += subs[s].st;
                shapes_found++;
            }
            free(subs[s].acc.verts);
            free(subs[s].acc.weights);
            free(subs[s].acc.indices);
            free(subs[s].acc.tri_sub);
        }
    } else {
        /* Multi-material world / building / interior / creature NIF: track per-shape texture, alpha, double-sided & skinning! */
        for (uint32_t i = 0; i < num_blocks; i++) {
            uint32_t bsz = block_sizes[i];
            size_t boff = block_offs[i];
            if (bsz == 0 || boff > r.len || bsz > r.len - boff) break;
            const char *tname = type_names[block_types[i]];
            if (tname && (strcmp(tname, "NiTriShapeData") == 0 || strcmp(tname, "NiTriStripsData") == 0)) {
                if (data_excluded[i]) continue;
                int is_strips = (strcmp(tname, "NiTriStripsData") == 0);
                const NifMat4 *xfp = data_has_xform[i] ? &data_xform[i] : NULL;

                uint32_t sw_cnt = 0;
                NifMat4 ov_inv;
                int has_ov = 0;
                FnvPspSkinWeight *sw = extract_skin_data(data, block_offs, block_sizes, blk_names,
                                                         num_blocks, data_skin_ref[i], boff, bsz,
                                                         &sw_cnt, &ov_inv, &has_ov);
                if (!xfp && has_ov) xfp = &ov_inv;

                char sub_tex[64];
                uint8_t sub_is_alpha = 0, sub_is_ds = 0;
                int32_t sh_blk = data_shape_ref[i];
                if (sh_blk >= 0 && (uint32_t)sh_blk < num_blocks) {
                    extract_shape_material_props(data, block_offs, block_sizes, block_types,
                                                 type_names, num_blocks, shape_props[sh_blk],
                                                 shape_nprops[sh_blk], default_tex,
                                                 sub_tex, &sub_is_alpha, &sub_is_ds);
                } else {
                    snprintf(sub_tex, sizeof(sub_tex), "%.63s", default_tex);
                }
                uint8_t sub_id = accum_get_or_add_submesh(&accum, sub_tex, sub_is_alpha, sub_is_ds);
                if (parse_geometry_block(data + boff, bsz, is_strips, version, user_ver, xfp,
                                         sw, sw_cnt, sub_id, &accum, &src_v, &src_t) == 0) {
                    shapes_found++;
                }
                free(sw);
            }
        }
    }

    for (uint32_t i = 0; i < num_blocks; i++) free(node_children[i]);
    free(block_offs); free(local_xf); free(world_xf); free(xf_valid); free(blk_skip);
    free(has_parent); free(shape_data_ref); free(data_skin_ref); free(data_shape_ref);
    free(blk_names); free(shape_props); free(shape_nprops); free(data_is_skinned);
    free(data_has_xform); free(data_xform); free(data_excluded); free(node_children); free(node_nchild);

    if (out_stats) {
        memset(out_stats, 0, sizeof(*out_stats));
        out_stats->version = version;
        out_stats->block_count = num_blocks;
        out_stats->shapes_found = shapes_found;
        out_stats->src_vertices = (uint32_t)src_v;
        out_stats->src_triangles = (uint32_t)src_t;
        out_stats->has_skinning = has_skinning;
        out_stats->has_havok = has_havok;
        out_stats->has_anim_seq = has_anim_seq;
        out_stats->bone_nodes = bone_nodes;
    }

    if (accum.vert_count > 0 && accum.idx_count >= 3 && pmdl_path) {
        FnvPspVertex *out_v = NULL;
        FnvPspSkinWeight *out_w = NULL;
        uint16_t *out_i = NULL;
        uint32_t out_vc = 0, out_ic = 0;
        FnvPspSubmesh out_subs[FNVPSP_MAX_SUBMESHES];
        uint32_t out_sub_n = 0;
        float bmin[3] = { 0, 0, 0 }, bmax[3] = { 0, 0, 0 };
        float center[3] = { 0, 0, 0 }, radius = 1.0f;
        /* Keep humanoid body & weapon meshes near-lossless (>=95%) to preserve retail silhouette & prevent welds! */
        int eff_keep = (is_human_body_nif && keep_pct < 95) ? 95 : keep_pct;
        if (eff_keep < 85 && (strstr(nif_path, "weapons") || strstr(nif_path, "Weapons") ||
                              strstr(nif_path, "creatures") || strstr(nif_path, "Creatures") ||
                              strstr(nif_path, "head") || strstr(nif_path, "Head"))) {
            eff_keep = 95;
        }
        uint32_t alpha_flags = 0;
        uint16_t sub_alpha_mask = 0, sub_ds_mask = 0;
        decimate_mesh(&accum, eff_keep, &out_v, &out_w, &out_vc, &out_i, &out_ic,
                      out_subs, &out_sub_n, &alpha_flags, &sub_alpha_mask, &sub_ds_mask,
                      bmin, bmax, center, &radius);

        FnvPspModelHeader mh;
        memset(&mh, 0, sizeof(mh));
        mh.magic = FNVPSP_MAGIC_PMDL;
        mh.version = FNVPSP_FMT_VERSION;
        mh.vertex_count = out_vc;
        mh.index_count = out_ic;
        mh.src_vertex_count = (uint32_t)src_v;
        mh.src_triangle_count = (uint32_t)src_t;
        mh.bounds_center[0] = center[0];
        mh.bounds_center[1] = center[1];
        mh.bounds_center[2] = center[2];
        mh.bounds_radius = radius;
        mh.bounds_min[0] = bmin[0]; mh.bounds_min[1] = bmin[1]; mh.bounds_min[2] = bmin[2];
        mh.bounds_max[0] = bmax[0]; mh.bounds_max[1] = bmax[1]; mh.bounds_max[2] = bmax[2];
        if (has_havok_bounds) {
            mh.havok_min[0] = havok_min[0]; mh.havok_min[1] = havok_min[1]; mh.havok_min[2] = havok_min[2];
            mh.havok_max[0] = havok_max[0]; mh.havok_max[1] = havok_max[1]; mh.havok_max[2] = havok_max[2];
        }
        mh.submesh_alpha_mask = sub_alpha_mask;
        mh.submesh_double_sided_mask = sub_ds_mask;
        int is_char = (has_skinning ||
                       strstr(nif_path, "characters") != NULL || strstr(nif_path, "Characters") != NULL ||
                       strstr(nif_path, "armor") != NULL || strstr(nif_path, "Armor") != NULL ||
                       strstr(nif_path, "creatures") != NULL || strstr(nif_path, "Creatures") != NULL);
        int is_int_shell = nif_path_is_interior_shell(nif_path);
        mh.flags = FNVPSP_PMDL_FLAG_NORMALS | FNVPSP_PMDL_FLAG_UVS | FNVPSP_PMDL_FLAG_COLORS |
                   ((eff_keep < 99) ? FNVPSP_PMDL_FLAG_DECIMATED : 0u) |
                   (is_char ? FNVPSP_PMDL_FLAG_CHARACTER : 0u) |
                   (baked_xforms > 0 ? FNVPSP_PMDL_FLAG_TRANSFORMED : 0u) |
                   (out_w ? FNVPSP_PMDL_FLAG_SKINNED : 0u) |
                   ((out_sub_n > 1u) ? FNVPSP_PMDL_FLAG_MULTIMAT : 0u) |
                   (is_int_shell ? FNVPSP_PMDL_FLAG_INTERIOR_SHELL : 0u) |
                   (has_havok_bounds ? FNVPSP_PMDL_FLAG_HAS_HAVOK : 0u) |
                   alpha_flags;

        if (default_tex[0]) {
            snprintf(mh.texture_name, sizeof(mh.texture_name), "%.63s", default_tex);
            if (out_stats) out_stats->tex_paths_found = 1;
        } else {
            const char *slash = strrchr(nif_path, '/');
            const char *base = slash ? slash + 1 : nif_path;
            snprintf(mh.texture_name, sizeof(mh.texture_name), "%.63s", base);
            char *dot = strrchr(mh.texture_name, '.');
            if (dot) snprintf(dot, sizeof(mh.texture_name) - (size_t)(dot - mh.texture_name), ".ptex");
        }

        FILE *ofp = fopen(pmdl_path, "wb");
        if (ofp) {
            int ok = (fwrite(&mh, 1, sizeof(mh), ofp) == sizeof(mh) &&
                      fwrite(out_v, sizeof(FnvPspVertex), out_vc, ofp) == out_vc &&
                      fwrite(out_i, sizeof(uint16_t), out_ic, ofp) == out_ic);
            if (ok && out_w) {
                ok = (fwrite(out_w, sizeof(FnvPspSkinWeight), out_vc, ofp) == out_vc);
            }
            if (ok && out_sub_n > 1u) {
                ok = (fwrite(&out_sub_n, sizeof(uint32_t), 1, ofp) == 1 &&
                      fwrite(out_subs, sizeof(FnvPspSubmesh), out_sub_n, ofp) == out_sub_n);
            }
            fclose(ofp);
            if (ok) {
                rc = 0;
                if (out_stats) {
                    out_stats->dst_vertices = out_vc;
                    out_stats->dst_triangles = out_ic / 3;
                    out_stats->skin_weights_baked = out_w ? out_vc : 0u;
                    out_stats->submeshes_baked = out_sub_n;
                }
            }
        }
        free(out_v);
        free(out_w);
        free(out_i);
    } else {
        /* Parsed NIF header cleanly even if no static mesh geometry (e.g. skeleton/collision-only) */
        rc = 1;
    }

    free(accum.verts);
    free(accum.weights);
    free(accum.indices);
    free(accum.tri_sub);
cleanup:
    if (str_table) {
        for (uint32_t i = 0; i < num_strs; i++) free(str_table[i]);
        free(str_table);
    }
    for (uint32_t i = 0; i < num_types; i++) free(type_names[i]);
    free(type_names);
    free(block_types);
    free(block_sizes);
    free(data);
    return rc;
}
