#include "pipeline_v2.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t u16le(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t u32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int32_t i32le(const uint8_t *p) { return (int32_t)u32le(p); }
static float f32le(const uint8_t *p) { uint32_t u = u32le(p); float f = 0.0f; memcpy(&f, &u, 4); return f; }

typedef struct Mat4 { float m[16]; } Mat4;

static Mat4 mat4_id(void) {
    Mat4 r; memset(&r, 0, sizeof(r));
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
    return r;
}

static Mat4 mat4_mul(Mat4 a, Mat4 b) {
    Mat4 r; memset(&r, 0, sizeof(r));
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 4; col++) {
            float s = 0.0f;
            for (int k = 0; k < 4; k++) s += a.m[row * 4 + k] * b.m[k * 4 + col];
            r.m[row * 4 + col] = s;
        }
    }
    return r;
}

static void mat4_xform_pt(const Mat4 *m, float x, float y, float z,
                          float *ox, float *oy, float *oz) {
    *ox = m->m[0] * x + m->m[1] * y + m->m[2] * z + m->m[3];
    *oy = m->m[4] * x + m->m[5] * y + m->m[6] * z + m->m[7];
    *oz = m->m[8] * x + m->m[9] * y + m->m[10] * z + m->m[11];
}

static int ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !*needle) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static int is_excluded_node_name(const char *nm) {
    if (!nm || !nm[0]) return 0;
    return ci_contains(nm, "1stperson") || ci_contains(nm, "meatcap") ||
           ci_contains(nm, "editormarker") || ci_contains(nm, "pipboyoff") ||
           ci_contains(nm, "gore") || ci_contains(nm, "lod");
}

static uint8_t map_bone_name_12(const char *nm) {
    if (!nm) return 0u;
    if (ci_contains(nm, "pelvis") || ci_contains(nm, "root")) return 0u;
    if (ci_contains(nm, "spine2") || ci_contains(nm, "chest")) return 2u;
    if (ci_contains(nm, "spine")) return 1u;
    if (ci_contains(nm, "head") || ci_contains(nm, "neck")) return 3u;
    if (ci_contains(nm, "l upperarm") || ci_contains(nm, "l clavicle")) return 4u;
    if (ci_contains(nm, "l forearm") || ci_contains(nm, "l hand")) return 5u;
    if (ci_contains(nm, "r upperarm") || ci_contains(nm, "r clavicle")) return 6u;
    if (ci_contains(nm, "r forearm") || ci_contains(nm, "r hand")) return 7u;
    if (ci_contains(nm, "l thigh")) return 8u;
    if (ci_contains(nm, "l calf") || ci_contains(nm, "l foot")) return 9u;
    if (ci_contains(nm, "r thigh")) return 10u;
    if (ci_contains(nm, "r calf") || ci_contains(nm, "r foot")) return 11u;
    return 1u;
}

typedef struct NifBlockMeta {
    const uint8_t *data;
    uint32_t       size;
    uint16_t       type_idx;
    int32_t        name_idx;
    Mat4           local_xf;
    Mat4           world_xf;
    int32_t        data_ref;
    int32_t        skin_ref;
    int32_t        props[8];
    uint32_t       prop_count;
    int32_t        children[32];
    uint32_t       child_count;
    uint8_t        excluded;
    uint8_t        visited;
} NifBlockMeta;

static void propagate_xforms(NifBlockMeta *blks, uint32_t nblks, uint32_t idx,
                             Mat4 parent_xf, uint8_t parent_excl) {
    if (idx >= nblks || blks[idx].visited) return;
    blks[idx].visited = 1;
    blks[idx].excluded |= parent_excl;
    blks[idx].world_xf = mat4_mul(parent_xf, blks[idx].local_xf);
    for (uint32_t i = 0; i < blks[idx].child_count; i++) {
        int32_t c = blks[idx].children[i];
        if (c >= 0 && (uint32_t)c < nblks) {
            propagate_xforms(blks, nblks, (uint32_t)c, blks[idx].world_xf, blks[idx].excluded);
        }
    }
}

static void parse_av_object(NifBlockMeta *bm, const uint8_t *d, uint32_t sz,
                            char **strs, uint32_t nstrs, int is_node, int is_shape) {
    if (sz < 70u) return;
    bm->name_idx = i32le(d + 0);
    if (bm->name_idx >= 0 && (uint32_t)bm->name_idx < nstrs) {
        if (is_excluded_node_name(strs[bm->name_idx])) bm->excluded = 1;
    }
    uint32_t p = 4u;
    uint32_t num_extra = u32le(d + p); p += 4u;
    if (num_extra > 1024u || (uint64_t)p + (uint64_t)num_extra * 4u + 62u > sz) return;
    p += num_extra * 4u + 6u; /* extra + controller(4) + flags(2) */
    float tx = f32le(d + p), ty = f32le(d + p + 4u), tz = f32le(d + p + 8u); p += 12u;
    float rot[9];
    for (int i = 0; i < 9; i++) { rot[i] = f32le(d + p); p += 4u; }
    float sc = f32le(d + p); p += 4u;
    if (!isfinite(sc) || fabsf(sc) < 1e-4f) sc = 1.0f;
    bm->local_xf = mat4_id();
    bm->local_xf.m[0] = rot[0] * sc; bm->local_xf.m[1] = rot[1] * sc; bm->local_xf.m[2] = rot[2] * sc; bm->local_xf.m[3] = tx;
    bm->local_xf.m[4] = rot[3] * sc; bm->local_xf.m[5] = rot[4] * sc; bm->local_xf.m[6] = rot[5] * sc; bm->local_xf.m[7] = ty;
    bm->local_xf.m[8] = rot[6] * sc; bm->local_xf.m[9] = rot[7] * sc; bm->local_xf.m[10] = rot[8] * sc; bm->local_xf.m[11] = tz;

    if (p + 4u > sz) return;
    uint32_t nprops = u32le(d + p); p += 4u;
    for (uint32_t i = 0; i < nprops && p + 4u <= sz; i++, p += 4u) {
        if (bm->prop_count < 8u) bm->props[bm->prop_count++] = i32le(d + p);
    }
    if (p + 4u > sz) return;
    p += 4u; /* collision ref */
    if (is_node && p + 4u <= sz) {
        uint32_t nch = u32le(d + p); p += 4u;
        for (uint32_t i = 0; i < nch && p + 4u <= sz; i++, p += 4u) {
            if (bm->child_count < 32u) bm->children[bm->child_count++] = i32le(d + p);
        }
    } else if (is_shape && p + 8u <= sz) {
        bm->data_ref = i32le(d + p);
        bm->skin_ref = i32le(d + p + 4u);
    }
}

/* Parse NiObjectNET header (name(4) + num_extra(4) + extra[4*n] + ctrl(4)) dynamically */
static int skip_ni_object_net(const uint8_t *d, uint32_t sz, uint32_t *out_off) {
    if (sz < 12u) return -1;
    uint32_t num_extra = u32le(d + 4u);
    if (num_extra > 1024u || (uint64_t)12u + (uint64_t)num_extra * 4u > sz) return -1;
    *out_off = 12u + num_extra * 4u;
    return 0;
}

static void parse_skin_weights(const NifBlockMeta *blks, uint32_t nblks,
                               char **strs, uint32_t nstrs,
                               int32_t skin_ref, uint32_t vcount,
                               Fnv2Vertex *verts_opt, Fnv2SkinWeight *out_w) {
    for (uint32_t i = 0; i < vcount; i++) {
        out_w[i].b0 = 0; out_w[i].b1 = 0; out_w[i].w0 = 255; out_w[i].w1 = 0;
    }
    if (skin_ref < 0 || (uint32_t)skin_ref >= nblks) return;
    const NifBlockMeta *si = &blks[skin_ref];
    if (si->size < 16u) return;
    int32_t data_ref = i32le(si->data + 0);
    uint32_t nbones = u32le(si->data + 12);
    if (data_ref < 0 || (uint32_t)data_ref >= nblks || nbones == 0u || nbones > 128u) return;

    uint8_t bone_map[128];
    for (uint32_t b = 0; b < nbones; b++) {
        bone_map[b] = (uint8_t)(b % FNV2_MAX_HUMANOID_BONES);
        if (16u + b * 4u + 4u <= si->size) {
            int32_t bnode = i32le(si->data + 16u + b * 4u);
            if (bnode >= 0 && (uint32_t)bnode < nblks) {
                int32_t ni = blks[bnode].name_idx;
                if (ni >= 0 && (uint32_t)ni < nstrs) bone_map[b] = map_bone_name_12(strs[ni]);
            }
        }
    }

    const NifBlockMeta *sd = &blks[data_ref];
    if (sd->size < 57u) return;
    /* Apply overall NiSkinData transform (rot 3x3 + trans 3 + scale 1 = 52B) to rest vertices when valid */
    if (verts_opt) {
        float sr[9];
        for (int k = 0; k < 9; k++) sr[k] = f32le(sd->data + (uint32_t)k * 4u);
        float stx = f32le(sd->data + 36u), sty = f32le(sd->data + 40u), stz = f32le(sd->data + 44u);
        float ssc = f32le(sd->data + 48u);
        if (isfinite(ssc) && ssc > 0.05f && ssc < 20.0f &&
            (fabsf(stx) > 1e-3f || fabsf(sty) > 1e-3f || fabsf(stz) > 1e-3f || fabsf(ssc - 1.0f) > 1e-3f)) {
            for (uint32_t i = 0; i < vcount; i++) {
                float gx = verts_opt[i].x * 64.0f, gy = verts_opt[i].z * 64.0f, gz = verts_opt[i].y * 64.0f;
                float nx = (sr[0] * gx + sr[1] * gy + sr[2] * gz) * ssc + stx;
                float ny = (sr[3] * gx + sr[4] * gy + sr[5] * gz) * ssc + sty;
                float nz = (sr[6] * gx + sr[7] * gy + sr[8] * gz) * ssc + stz;
                if (isfinite(nx) && isfinite(ny) && isfinite(nz)) {
                    verts_opt[i].x = nx / 64.0f; verts_opt[i].y = nz / 64.0f; verts_opt[i].z = ny / 64.0f;
                }
            }
        }
    }

    uint32_t sd_bones = u32le(sd->data + 52);
    uint8_t has_vw = sd->data[56];
    if (!has_vw || sd_bones == 0u) return;

    float *w0f = (float *)calloc(vcount, sizeof(float));
    float *w1f = (float *)calloc(vcount, sizeof(float));
    uint8_t *b0i = (uint8_t *)calloc(vcount, 1);
    uint8_t *b1i = (uint8_t *)calloc(vcount, 1);
    if (!w0f || !w1f || !b0i || !b1i) { free(w0f); free(w1f); free(b0i); free(b1i); return; }

    uint32_t p = 57u;
    for (uint32_t bi = 0; bi < sd_bones && p + 70u <= sd->size; bi++) {
        p += 68u; /* skin_transform(52) + bounding sphere(16) */
        uint16_t nv = u16le(sd->data + p); p += 2u;
        uint8_t cb = (bi < nbones) ? bone_map[bi] : 0u;
        for (uint16_t k = 0; k < nv && p + 6u <= sd->size; k++, p += 6u) {
            uint16_t vi = u16le(sd->data + p);
            float w = f32le(sd->data + p + 2u);
            if (vi >= vcount || !isfinite(w) || w <= 0.0f) continue;
            if (w > w0f[vi]) {
                w1f[vi] = w0f[vi]; b1i[vi] = b0i[vi];
                w0f[vi] = w;       b0i[vi] = cb;
            } else if (w > w1f[vi]) {
                w1f[vi] = w;       b1i[vi] = cb;
            }
        }
    }

    for (uint32_t i = 0; i < vcount; i++) {
        float sum = w0f[i] + w1f[i];
        if (!isfinite(sum) || sum <= 1e-5f) {
            out_w[i].b0 = 0; out_w[i].b1 = 0; out_w[i].w0 = 255; out_w[i].w1 = 0;
        } else {
            int q0 = (int)((w0f[i] / sum) * 255.0f + 0.5f);
            if (q0 < 0) q0 = 0;
            if (q0 > 255) q0 = 255;
            out_w[i].b0 = b0i[i]; out_w[i].b1 = b1i[i];
            out_w[i].w0 = (uint8_t)q0; out_w[i].w1 = (uint8_t)(255 - q0);
        }
    }
    free(w0f); free(w1f); free(b0i); free(b1i);
}

static void extract_shape_props(const NifBlockMeta *blks, uint32_t nblks,
                                char **btypes, uint32_t nbtypes, uint32_t user_ver2,
                                const NifBlockMeta *shape, Fnv2Submesh *sm, char tex_out[160]) {
    tex_out[0] = '\0';
    sm->alpha_mode = FNV2_ALPHA_OPAQUE;
    sm->alpha_threshold = 0u;
    sm->double_sided = 0u;
    for (uint32_t i = 0; i < shape->prop_count; i++) {
        int32_t pr = shape->props[i];
        if (pr < 0 || (uint32_t)pr >= nblks) continue;
        const NifBlockMeta *pb = &blks[pr];
        const char *tn = (pb->type_idx < nbtypes) ? btypes[pb->type_idx] : "";
        uint32_t off = 0u;
        if (skip_ni_object_net(pb->data, pb->size, &off) != 0) continue;

        if (strcmp(tn, "NiAlphaProperty") == 0 && off + 3u <= pb->size) {
            uint16_t aflags = u16le(pb->data + off);
            uint8_t thresh = pb->data[off + 2u];
            if (aflags & (1u << 9)) { sm->alpha_mode = FNV2_ALPHA_TEST; sm->alpha_threshold = thresh ? thresh : 128u; }
            else if (aflags & 1u)   { sm->alpha_mode = FNV2_ALPHA_BLEND; sm->alpha_threshold = thresh; }
        } else if (strcmp(tn, "NiStencilProperty") == 0 && off + 2u <= pb->size) {
            /* FNV (user_ver2==34): 2-byte flags where draw_mode is bits 10..11 (3 = DRAW_BOTH) */
            uint16_t sflags = u16le(pb->data + off);
            if (((sflags >> 10) & 3u) == 3u) sm->double_sided = 1u;
            else if (user_ver2 < 34u && off + 7u <= pb->size && pb->data[off + 6u] == 3u) sm->double_sided = 1u;
        } else if (strcmp(tn, "BSShaderPPLightingProperty") == 0 && off + 22u <= pb->size) {
            /* NiObjectNET(off) + BSShaderProperty(flags:2 + type:4 + sf1:4 + sf2:4 + env:4 = 18B) -> tex_set_ref at off+18 */
            int32_t ts_ref = i32le(pb->data + off + 18u);
            if (ts_ref >= 0 && (uint32_t)ts_ref < nblks) {
                const NifBlockMeta *ts = &blks[ts_ref];
                if (ts->size >= 8u && u32le(ts->data) >= 1u) {
                    uint32_t sl = u32le(ts->data + 4u);
                    if (sl > 0u && sl < 155u && 8u + sl <= ts->size) {
                        char raw[160]; memcpy(raw, ts->data + 8u, sl); raw[sl] = '\0';
                        bsa_normalize_path(raw, tex_out, 160u);
                        sm->tex_id = fnv2_hash_str_ci(tex_out);
                    }
                }
            }
        }
    }
}

static void add_col_tri_pts(CompiledModel *out, uint32_t *col_cap,
                            const float a[3], const float b[3], const float c[3]) {
    if (out->hdr.col_tri_count >= 512u) return;
    if (out->hdr.col_tri_count >= *col_cap) {
        uint32_t nc = *col_cap ? (*col_cap * 2u) : 64u;
        Fnv2ColTri *nt = (Fnv2ColTri *)realloc(out->col_tris, (size_t)nc * sizeof(Fnv2ColTri));
        if (!nt) return;
        out->col_tris = nt; *col_cap = nc;
    }
    float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
    float vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    float len = sqrtf(nx * nx + ny * ny + nz * nz);
    if (len < 1e-5f) return;
    Fnv2ColTri *t = &out->col_tris[out->hdr.col_tri_count++];
    memcpy(t->v0, a, 12); memcpy(t->v1, b, 12); memcpy(t->v2, c, 12);
    t->normal[0] = nx / len; t->normal[1] = ny / len; t->normal[2] = nz / len;
}

static void add_col_tri(CompiledModel *out, uint32_t *col_cap,
                        const Fnv2Vertex *a, const Fnv2Vertex *b, const Fnv2Vertex *c) {
    float pa[3] = {a->x, a->y, a->z}, pb[3] = {b->x, b->y, b->z}, pc[3] = {c->x, c->y, c->z};
    add_col_tri_pts(out, col_cap, pa, pb, pc);
}

static void add_bhk_box_tris(CompiledModel *out, uint32_t *col_cap, float hx, float hy, float hz) {
    /* Havok coordinates are ~1/7 Gamebryo units (~1.09m/unit -> emit 12 crisp box tris!) */
    if (!isfinite(hx) || !isfinite(hy) || !isfinite(hz) || hx <= 1e-3f || hy <= 1e-3f || hz <= 1e-3f) return;
    float ex = hx, ey = hz, ez = hy; /* Z-up -> Y-up */
    float p[8][3] = {
        {-ex, 0.0f, -ez}, { ex, 0.0f, -ez}, { ex, 0.0f,  ez}, {-ex, 0.0f,  ez},
        {-ex, ey*2, -ez}, { ex, ey*2, -ez}, { ex, ey*2,  ez}, {-ex, ey*2,  ez}
    };
    static const int q[6][4] = {
        {0,1,2,3}, {4,7,6,5}, {0,4,5,1}, {1,5,6,2}, {2,6,7,3}, {3,7,4,0}
    };
    for (int f = 0; f < 6; f++) {
        add_col_tri_pts(out, col_cap, p[q[f][0]], p[q[f][1]], p[q[f][2]]);
        add_col_tri_pts(out, col_cap, p[q[f][0]], p[q[f][2]], p[q[f][3]]);
    }
}

static void push_tri_idx(CompiledModel *out, uint32_t *icap, uint32_t *col_cap,
                         uint32_t vbase, uint32_t nv_out, uint32_t nv_in,
                         uint16_t i0, uint16_t i1, uint16_t i2, uint32_t *added_idx) {
    if (i0 >= nv_in || i1 >= nv_in || i2 >= nv_in) return;
    if (nv_out < nv_in) {
        i0 = (uint16_t)(((uint32_t)i0 * nv_out) / nv_in);
        i1 = (uint16_t)(((uint32_t)i1 * nv_out) / nv_in);
        i2 = (uint16_t)(((uint32_t)i2 * nv_out) / nv_in);
    }
    if (i0 == i1 || i1 == i2 || i0 == i2) return;
    uint32_t need = out->hdr.index_count + *added_idx + 3u;
    if (need > *icap) {
        *icap = (*icap ? *icap * 2u : 512u) + 64u;
        out->indices = (uint16_t *)realloc(out->indices, (size_t)(*icap) * sizeof(uint16_t));
    }
    uint32_t pos = out->hdr.index_count + *added_idx;
    out->indices[pos + 0u] = (uint16_t)(vbase + i0);
    out->indices[pos + 1u] = (uint16_t)(vbase + i1);
    out->indices[pos + 2u] = (uint16_t)(vbase + i2);
    *added_idx += 3u;
    add_col_tri(out, col_cap, &out->verts[vbase + i0], &out->verts[vbase + i1], &out->verts[vbase + i2]);
}

int nif_compile_to_pmdl(const uint8_t *nif_bytes, uint32_t nif_sz,
                        const BsaPool *bsa, uint32_t max_verts, CompiledModel *out) {
    (void)bsa;
    if (!nif_bytes || nif_sz < 64u || !out) return -1;
    memset(out, 0, sizeof(*out));
    out->hdr.magic = FNV2_MAGIC_PMDL;
    out->hdr.version = FNV2_FORMAT_VERSION;
    if (max_verts < 3u) max_verts = 2400u;

    uint32_t p = 0;
    while (p < nif_sz && nif_bytes[p] != '\n') p++;
    if (p + 18u >= nif_sz) return -1;
    p++;
    p += 5u; /* version + endian */
    uint32_t user_ver = u32le(nif_bytes + p); p += 4u;
    uint32_t num_blocks = u32le(nif_bytes + p); p += 4u;
    uint32_t user_ver2 = 0u;
    if (num_blocks == 0u || num_blocks > 8192u) return -1;
    if (user_ver >= 11u) {
        if (p + 4u > nif_sz) return -1;
        user_ver2 = u32le(nif_bytes + p); p += 4u;
        for (int e = 0; e < 3; e++) {
            if (p >= nif_sz) return -1;
            uint8_t el = nif_bytes[p++];
            if (p + el > nif_sz) return -1;
            p += el;
        }
    }

    if (p + 2u > nif_sz) return -1;
    uint16_t nbtypes = u16le(nif_bytes + p); p += 2u;
    if (nbtypes == 0u || nbtypes > 512u) return -1;
    char **btypes = (char **)calloc(nbtypes, sizeof(char *));
    NifBlockMeta *blks = (NifBlockMeta *)calloc(num_blocks, sizeof(NifBlockMeta));
    char **strs = NULL; uint32_t nstrs = 0;
    if (!btypes || !blks) { free(btypes); free(blks); return -1; }

    for (uint16_t i = 0; i < nbtypes; i++) {
        if (p + 4u > nif_sz) goto fail;
        uint32_t sl = u32le(nif_bytes + p); p += 4u;
        if (sl > 128u || (uint64_t)p + sl > nif_sz) goto fail;
        btypes[i] = (char *)malloc(sl + 1u);
        memcpy(btypes[i], nif_bytes + p, sl); btypes[i][sl] = '\0';
        p += sl;
    }
    if ((uint64_t)p + (uint64_t)num_blocks * 6u > nif_sz) goto fail;
    for (uint32_t i = 0; i < num_blocks; i++) {
        blks[i].type_idx = u16le(nif_bytes + p); p += 2u;
        blks[i].local_xf = mat4_id(); blks[i].world_xf = mat4_id();
        blks[i].data_ref = -1; blks[i].skin_ref = -1; blks[i].name_idx = -1;
    }
    for (uint32_t i = 0; i < num_blocks; i++) { blks[i].size = u32le(nif_bytes + p); p += 4u; }

    if (p + 8u > nif_sz) goto fail;
    nstrs = u32le(nif_bytes + p); p += 8u;
    if (nstrs > 16384u) goto fail;
    strs = (char **)calloc(nstrs ? nstrs : 1u, sizeof(char *));
    for (uint32_t i = 0; i < nstrs; i++) {
        if (p + 4u > nif_sz) goto fail;
        uint32_t sl = u32le(nif_bytes + p); p += 4u;
        if (sl > 256u || (uint64_t)p + sl > nif_sz) goto fail;
        strs[i] = (char *)malloc(sl + 1u);
        memcpy(strs[i], nif_bytes + p, sl); strs[i][sl] = '\0';
        p += sl;
    }
    if (p + 4u > nif_sz) goto fail;
    uint32_t ngroups = u32le(nif_bytes + p);
    if (ngroups > 65536u || (uint64_t)p + 4u + (uint64_t)ngroups * 4u > nif_sz) goto fail;
    p += 4u + ngroups * 4u;

    for (uint32_t i = 0; i < num_blocks; i++) {
        if ((uint64_t)p + blks[i].size > nif_sz) goto fail;
        blks[i].data = nif_bytes + p;
        p += blks[i].size;
    }

    for (uint32_t i = 0; i < num_blocks; i++) {
        const char *tn = (blks[i].type_idx < nbtypes) ? btypes[blks[i].type_idx] : "";
        if (strcmp(tn, "NiNode") == 0 || strcmp(tn, "BSFadeNode") == 0) {
            parse_av_object(&blks[i], blks[i].data, blks[i].size, strs, nstrs, 1, 0);
        } else if (strcmp(tn, "NiTriShape") == 0 || strcmp(tn, "NiTriStrips") == 0) {
            parse_av_object(&blks[i], blks[i].data, blks[i].size, strs, nstrs, 0, 1);
        }
    }
    for (uint32_t i = 0; i < num_blocks; i++) {
        if (!blks[i].visited) propagate_xforms(blks, num_blocks, i, mat4_id(), 0);
    }

    uint32_t vcap = 0, icap = 0, wcap = 0, ccap = 0;
    float bmin[3] = { 1e9f, 1e9f, 1e9f }, bmax[3] = { -1e9f, -1e9f, -1e9f };

    /* Extract Havok bhkBoxShape collision volumes FIRST (exact author collision geometry) */
    for (uint32_t i = 0; i < num_blocks; i++) {
        const char *tn = (blks[i].type_idx < nbtypes) ? btypes[blks[i].type_idx] : "";
        if (strcmp(tn, "bhkBoxShape") == 0 && blks[i].size >= 28u) {
            add_bhk_box_tris(out, &ccap,
                             f32le(blks[i].data + 16u), f32le(blks[i].data + 20u), f32le(blks[i].data + 24u));
        }
    }

    for (uint32_t i = 0; i < num_blocks && out->hdr.submesh_count < FNV2_MAX_SUBMESHES; i++) {
        const char *tn = (blks[i].type_idx < nbtypes) ? btypes[blks[i].type_idx] : "";
        int is_strips = (strcmp(tn, "NiTriStrips") == 0);
        if ((!is_strips && strcmp(tn, "NiTriShape") != 0) || blks[i].excluded) continue;
        int32_t dr = blks[i].data_ref;
        if (dr < 0 || (uint32_t)dr >= num_blocks) continue;
        const NifBlockMeta *db = &blks[dr];
        if (db->size < 20u) continue;
        uint32_t q = 4u;
        uint16_t nv = u16le(db->data + q); q += 4u; /* nverts + keep + compress */
        uint8_t has_v = db->data[q++];
        if (!has_v || nv < 3u || q + (uint32_t)nv * 12u > db->size) continue;
        if (out->hdr.vertex_count + 3u > max_verts) break;

        uint32_t avail_v = max_verts - out->hdr.vertex_count;
        uint32_t nv_out = (nv <= avail_v) ? (uint32_t)nv : avail_v;

        const uint8_t *vptr = db->data + q; q += (uint32_t)nv * 12u;
        if (q + 3u > db->size) continue;
        uint16_t bs_uv = u16le(db->data + q); q += 2u;
        uint8_t has_n = db->data[q++];
        const uint8_t *nptr = NULL;
        if (has_n && q + (uint32_t)nv * 12u <= db->size) {
            nptr = db->data + q; q += (uint32_t)nv * 12u;
            /* Retail Gamebryo normal-mapped NIFs: bs_uv bit 12 (0x1000) means tangents + bitangents follow normals! */
            if ((bs_uv & 0x1000u) && q + (uint32_t)nv * 24u <= db->size) q += (uint32_t)nv * 24u;
        }
        if (q + 17u > db->size) continue;
        q += 16u; /* center + radius */
        uint8_t has_vc = db->data[q++];
        const uint8_t *cptr = NULL;
        if (has_vc && q + (uint32_t)nv * 16u <= db->size) { cptr = db->data + q; q += (uint32_t)nv * 16u; }
        const uint8_t *uvptr = NULL;
        uint32_t uv_sets = bs_uv & 0x3Fu;
        if (uv_sets > 0u && q + (uint32_t)nv * 8u <= db->size) {
            uvptr = db->data + q; q += (uint32_t)nv * 8u * uv_sets;
        }
        if (q + 8u > db->size) continue;
        q += 6u; /* consistency(2) + additional_data(4) */

        uint32_t vbase = out->hdr.vertex_count;
        uint32_t ibase = out->hdr.index_count;
        if (vbase + nv_out > vcap) {
            vcap = (vcap ? vcap * 2u : 256u) + nv_out;
            out->verts = (Fnv2Vertex *)realloc(out->verts, (size_t)vcap * sizeof(Fnv2Vertex));
        }

        for (uint32_t vo = 0; vo < nv_out; vo++) {
            uint32_t vi = (nv_out == nv) ? vo : ((vo * (uint32_t)nv) / nv_out);
            float rx = f32le(vptr + vi * 12u), ry = f32le(vptr + vi * 12u + 4u), rz = f32le(vptr + vi * 12u + 8u);
            if (!isfinite(rx) || !isfinite(ry) || !isfinite(rz)) { rx = ry = rz = 0.0f; }
            float wx, wy, wz;
            mat4_xform_pt(&blks[i].world_xf, rx, ry, rz, &wx, &wy, &wz);
            float ex = wx / 64.0f, ey = wz / 64.0f, ez = wy / 64.0f;
            Fnv2Vertex *gv = &out->verts[vbase + vo];
            gv->x = ex; gv->y = ey; gv->z = ez;
            gv->u = uvptr ? f32le(uvptr + vi * 8u) : 0.0f;
            gv->v = uvptr ? f32le(uvptr + vi * 8u + 4u) : 0.0f;
            if (!isfinite(gv->u)) gv->u = 0.0f;
            if (!isfinite(gv->v)) gv->v = 0.0f;
            if (nptr) {
                float nx = f32le(nptr + vi * 12u), ny = f32le(nptr + vi * 12u + 8u), nz = f32le(nptr + vi * 12u + 4u);
                gv->nx = (int8_t)(nx * 127.0f); gv->ny = (int8_t)(ny * 127.0f); gv->nz = (int8_t)(nz * 127.0f);
            } else { gv->nx = 0; gv->ny = 127; gv->nz = 0; }
            gv->pad = 0;
            if (cptr) {
                uint8_t cr = (uint8_t)(fminf(fmaxf(f32le(cptr + vi * 16u), 0.0f), 1.0f) * 255.0f);
                uint8_t cg = (uint8_t)(fminf(fmaxf(f32le(cptr + vi * 16u + 4u), 0.0f), 1.0f) * 255.0f);
                uint8_t cb = (uint8_t)(fminf(fmaxf(f32le(cptr + vi * 16u + 8u), 0.0f), 1.0f) * 255.0f);
                uint8_t ca = (uint8_t)(fminf(fmaxf(f32le(cptr + vi * 16u + 12u), 0.0f), 1.0f) * 255.0f);
                gv->color = ((uint32_t)ca << 24) | ((uint32_t)cb << 16) | ((uint32_t)cg << 8) | cr;
            } else { gv->color = 0xFFFFFFFFu; }
            if (ex < bmin[0]) bmin[0] = ex;
            if (ey < bmin[1]) bmin[1] = ey;
            if (ez < bmin[2]) bmin[2] = ez;
            if (ex > bmax[0]) bmax[0] = ex;
            if (ey > bmax[1]) bmax[1] = ey;
            if (ez > bmax[2]) bmax[2] = ez;
        }

        uint32_t added_idx = 0;
        if (is_strips) {
            if (q + 4u > db->size) continue;
            q += 2u; /* num_tris */
            uint16_t nstrips = u16le(db->data + q); q += 2u;
            if (nstrips == 0u || q + (uint32_t)nstrips * 2u + 1u > db->size) continue;
            const uint8_t *lens_p = db->data + q; q += (uint32_t)nstrips * 2u;
            uint8_t has_pts = db->data[q++];
            if (!has_pts) continue;
            for (uint16_t si = 0; si < nstrips; si++) {
                uint16_t slen = u16le(lens_p + si * 2u);
                if (q + (uint32_t)slen * 2u > db->size) break;
                for (uint16_t k = 0; k + 2u < slen; k++) {
                    uint16_t a = u16le(db->data + q + k * 2u);
                    uint16_t b = u16le(db->data + q + (k + 1u) * 2u);
                    uint16_t c = u16le(db->data + q + (k + 2u) * 2u);
                    if (k & 1u) push_tri_idx(out, &icap, &ccap, vbase, nv_out, nv, a, c, b, &added_idx);
                    else        push_tri_idx(out, &icap, &ccap, vbase, nv_out, nv, a, b, c, &added_idx);
                }
                q += (uint32_t)slen * 2u;
            }
        } else {
            if (q + 7u > db->size) continue;
            uint16_t ntris = u16le(db->data + q); q += 2u;
            uint32_t ntpts = u32le(db->data + q); q += 4u;
            uint8_t has_t = db->data[q++];
            if (!has_t || ntris == 0u || ntpts < 3u || q + (uint32_t)ntris * 6u > db->size) continue;
            for (uint16_t ti = 0; ti < ntris; ti++) {
                push_tri_idx(out, &icap, &ccap, vbase, nv_out, nv,
                             u16le(db->data + q + ti * 6u),
                             u16le(db->data + q + ti * 6u + 2u),
                             u16le(db->data + q + ti * 6u + 4u), &added_idx);
            }
        }
        if (added_idx < 3u) continue;

        /* Ensure mixed skinned + unskinned submeshes NEVER leave uninitialized skin weights! */
        if (blks[i].skin_ref >= 0 || (out->hdr.flags & FNV2_PMDL_SKINNED)) {
            uint32_t old_wc = out->hdr.skin_weight_count;
            if (vbase + nv_out > wcap) {
                wcap = (wcap ? wcap * 2u : 256u) + nv_out;
                out->weights = (Fnv2SkinWeight *)realloc(out->weights, (size_t)wcap * sizeof(Fnv2SkinWeight));
            }
            for (uint32_t k = old_wc; k < vbase + nv_out; k++) {
                out->weights[k].b0 = 0; out->weights[k].b1 = 0; out->weights[k].w0 = 255; out->weights[k].w1 = 0;
            }
            if (blks[i].skin_ref >= 0 && nv_out == nv) {
                parse_skin_weights(blks, num_blocks, strs, nstrs, blks[i].skin_ref, nv_out,
                                   out->verts + vbase, out->weights + vbase);
                out->hdr.flags |= FNV2_PMDL_SKINNED;
                out->hdr.bone_count = FNV2_MAX_HUMANOID_BONES;
            }
            out->hdr.skin_weight_count = vbase + nv_out;
        }

        Fnv2Submesh *sm = &out->submeshes[out->hdr.submesh_count];
        memset(sm, 0, sizeof(*sm));
        sm->first_idx = ibase; sm->idx_count = added_idx;
        extract_shape_props(blks, num_blocks, btypes, nbtypes, user_ver2, &blks[i], sm,
                            out->submesh_tex_paths[out->hdr.submesh_count]);
        out->hdr.submesh_count++;
        out->hdr.vertex_count = vbase + nv_out;
        out->hdr.index_count = ibase + added_idx;
    }

    if (out->hdr.col_tri_count > 0u) out->hdr.flags |= FNV2_PMDL_HAS_COLTRIS;
    if (out->hdr.vertex_count > 0u) {
        memcpy(out->hdr.bbox_min, bmin, sizeof(bmin));
        memcpy(out->hdr.bbox_max, bmax, sizeof(bmax));
    }

    for (uint16_t i = 0; i < nbtypes; i++) free(btypes[i]);
    for (uint32_t i = 0; i < nstrs; i++) free(strs[i]);
    free(btypes); free(strs); free(blks);
    return (out->hdr.vertex_count >= 3u && out->hdr.index_count >= 3u) ? 0 : -1;

fail:
    for (uint16_t i = 0; i < nbtypes; i++) free(btypes[i]);
    for (uint32_t i = 0; i < nstrs; i++) free(strs[i]);
    free(btypes); free(strs); free(blks);
    compiled_model_free(out);
    return -1;
}

void compiled_model_free(CompiledModel *m) {
    if (!m) return;
    free(m->verts); free(m->indices); free(m->weights); free(m->col_tris);
    memset(m, 0, sizeof(*m));
}
