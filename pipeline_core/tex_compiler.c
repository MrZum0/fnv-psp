#include "pipeline_v2.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint16_t r16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t r32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void rgb565_to_rgb8(uint16_t c, uint8_t *r, uint8_t *g, uint8_t *b) {
    *r = (uint8_t)(((c >> 11) & 31u) * 255u / 31u);
    *g = (uint8_t)(((c >> 5)  & 63u) * 255u / 63u);
    *b = (uint8_t)((c & 31u) * 255u / 31u);
}

static int decode_dds_to_rgba(const uint8_t *dds, uint32_t sz,
                              uint8_t **out_rgba, uint32_t *out_w, uint32_t *out_h) {
    if (!dds || sz < 128u || memcmp(dds, "DDS ", 4) != 0) return -1;
    uint32_t h = r32(dds + 12), w = r32(dds + 16);
    if (w == 0u || h == 0u || w > 4096u || h > 4096u) return -1;
    uint32_t pf_flags = r32(dds + 80);
    uint8_t *rgba = (uint8_t *)calloc((size_t)w * (size_t)h * 4u, 1u);
    if (!rgba) return -1;

    if (pf_flags & 0x4u) {
        int is_dxt1 = (memcmp(dds + 84, "DXT1", 4) == 0);
        int is_dxt3 = (memcmp(dds + 84, "DXT3", 4) == 0);
        int is_dxt5 = (memcmp(dds + 84, "DXT5", 4) == 0);
        if (!is_dxt1 && !is_dxt3 && !is_dxt5) { free(rgba); return -1; }
        uint32_t bx_cnt = (w + 3u) / 4u, by_cnt = (h + 3u) / 4u;
        uint32_t bsz = is_dxt1 ? 8u : 16u;
        const uint8_t *src = dds + 128u;
        const uint8_t *end = dds + sz;

        for (uint32_t by = 0; by < by_cnt; by++) {
            for (uint32_t bx = 0; bx < bx_cnt; bx++) {
                if (src + bsz > end) break;
                uint8_t alphas[16];
                memset(alphas, 255, sizeof(alphas));
                const uint8_t *cblk = src;
                if (is_dxt3) {
                    for (int i = 0; i < 16; i++) {
                        uint8_t nib = (src[i / 2] >> ((i & 1) * 4)) & 0xFu;
                        alphas[i] = (uint8_t)(nib * 17u);
                    }
                    cblk = src + 8u;
                } else if (is_dxt5) {
                    uint8_t a[8]; a[0] = src[0]; a[1] = src[1];
                    if (a[0] > a[1]) {
                        for (int k = 1; k <= 6; k++) a[k + 1] = (uint8_t)(((7 - k) * a[0] + k * a[1]) / 7);
                    } else {
                        for (int k = 1; k <= 4; k++) a[k + 1] = (uint8_t)(((5 - k) * a[0] + k * a[1]) / 5);
                        a[6] = 0; a[7] = 255;
                    }
                    uint64_t bits = 0;
                    for (int k = 0; k < 6; k++) bits |= ((uint64_t)src[2 + k]) << (8 * k);
                    for (int i = 0; i < 16; i++) alphas[i] = a[(bits >> (3 * i)) & 7u];
                    cblk = src + 8u;
                }

                uint16_t c0 = r16(cblk), c1 = r16(cblk + 2);
                uint32_t cbits = r32(cblk + 4);
                uint8_t pal[4][4];
                rgb565_to_rgb8(c0, &pal[0][0], &pal[0][1], &pal[0][2]); pal[0][3] = 255;
                rgb565_to_rgb8(c1, &pal[1][0], &pal[1][1], &pal[1][2]); pal[1][3] = 255;
                if (!is_dxt1 || c0 > c1) {
                    for (int ch = 0; ch < 3; ch++) {
                        pal[2][ch] = (uint8_t)((2u * pal[0][ch] + pal[1][ch]) / 3u);
                        pal[3][ch] = (uint8_t)((pal[0][ch] + 2u * pal[1][ch]) / 3u);
                    }
                    pal[2][3] = 255; pal[3][3] = 255;
                } else {
                    for (int ch = 0; ch < 3; ch++) {
                        pal[2][ch] = (uint8_t)((pal[0][ch] + pal[1][ch]) / 2u);
                        pal[3][ch] = 0;
                    }
                    pal[2][3] = 255; pal[3][3] = 0;
                }

                for (int py = 0; py < 4; py++) {
                    for (int px = 0; px < 4; px++) {
                        uint32_t tx = bx * 4u + (uint32_t)px, ty = by * 4u + (uint32_t)py;
                        if (tx >= w || ty >= h) continue;
                        uint32_t idx = (cbits >> (2 * (py * 4 + px))) & 3u;
                        uint8_t *dst = rgba + (ty * w + tx) * 4u;
                        dst[0] = pal[idx][0]; dst[1] = pal[idx][1]; dst[2] = pal[idx][2];
                        dst[3] = is_dxt1 ? pal[idx][3] : alphas[py * 4 + px];
                    }
                }
                src += bsz;
            }
        }
    } else {
        uint32_t bpp = r32(dds + 88) / 8u;
        uint32_t rmask = r32(dds + 92);
        int is_bgra = (rmask == 0x00FF0000u);
        if (bpp != 4u && bpp != 3u) { free(rgba); return -1; }
        const uint8_t *src = dds + 128u;
        if ((uint64_t)128u + (uint64_t)w * (uint64_t)h * bpp > sz) { free(rgba); return -1; }
        for (uint32_t i = 0; i < w * h; i++) {
            rgba[i * 4u + 0u] = src[i * bpp + (is_bgra ? 2u : 0u)];
            rgba[i * 4u + 1u] = src[i * bpp + 1u];
            rgba[i * 4u + 2u] = src[i * bpp + (is_bgra ? 0u : 2u)];
            rgba[i * 4u + 3u] = (bpp == 4u) ? src[i * bpp + 3u] : 255u;
        }
    }
    *out_rgba = rgba; *out_w = w; *out_h = h;
    return 0;
}

static uint16_t clamp_pow2(uint32_t v, uint16_t max_dim) {
    uint16_t p = 16u;
    while ((uint32_t)p * 2u <= v && (uint32_t)p * 2u <= max_dim) p = (uint16_t)(p * 2u);
    return p;
}

static void resize_rgba_sharp(const uint8_t *src, uint32_t sw, uint32_t sh,
                              uint8_t *dst, uint32_t dw, uint32_t dh) {
    for (uint32_t y = 0; y < dh; y++) {
        float fy = ((float)y + 0.5f) * ((float)sh / (float)dh) - 0.5f;
        int y0 = (int)floorf(fy); float ty = fy - (float)y0;
        if (y0 < 0) { y0 = 0; ty = 0.0f; }
        int y1 = (y0 + 1 < (int)sh) ? (y0 + 1) : ((int)sh - 1);
        for (uint32_t x = 0; x < dw; x++) {
            float fx = ((float)x + 0.5f) * ((float)sw / (float)dw) - 0.5f;
            int x0 = (int)floorf(fx); float tx = fx - (float)x0;
            if (x0 < 0) { x0 = 0; tx = 0.0f; }
            int x1 = (x0 + 1 < (int)sw) ? (x0 + 1) : ((int)sw - 1);
            const uint8_t *p00 = src + ((uint32_t)y0 * sw + (uint32_t)x0) * 4u;
            const uint8_t *p10 = src + ((uint32_t)y0 * sw + (uint32_t)x1) * 4u;
            const uint8_t *p01 = src + ((uint32_t)y1 * sw + (uint32_t)x0) * 4u;
            const uint8_t *p11 = src + ((uint32_t)y1 * sw + (uint32_t)x1) * 4u;
            for (int c = 0; c < 4; c++) {
                float a = (float)p00[c] + ((float)p10[c] - (float)p00[c]) * tx;
                float b = (float)p01[c] + ((float)p11[c] - (float)p01[c]) * tx;
                int v = (int)(a + (b - a) * ty + 0.5f);
                dst[(y * dw + x) * 4u + (uint32_t)c] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
            }
        }
    }
}

static void swizzle_16x8(const uint8_t *src, uint8_t *dst, uint32_t w, uint32_t h) {
    if (w < 16u || h < 8u || (w & 15u) || (h & 7u)) {
        memcpy(dst, src, (size_t)w * (size_t)h);
        return;
    }
    uint32_t rblks = w >> 4, cblks = h >> 3;
    uint8_t *out = dst;
    for (uint32_t by = 0; by < cblks; by++) {
        for (uint32_t bx = 0; bx < rblks; bx++) {
            const uint8_t *tile = src + (by * 8u) * w + bx * 16u;
            for (uint32_t y = 0; y < 8u; y++) {
                memcpy(out, tile + y * w, 16u);
                out += 16u;
            }
        }
    }
}

static void build_clut_and_map(const uint8_t *rgba, uint32_t w, uint32_t h,
                               int alpha_tested, uint32_t clut[256], uint8_t *idx_out) {
    clut[0] = alpha_tested ? 0x00000000u : 0xFF181410u;
    int ci = 1;
    for (int r = 0; r < 6; r++) {
        for (int g = 0; g < 7; g++) {
            for (int b = 0; b < 6 && ci < 256; b++, ci++) {
                uint8_t rv = (uint8_t)(r * 255 / 5);
                uint8_t gv = (uint8_t)(g * 255 / 6);
                uint8_t bv = (uint8_t)(b * 255 / 5);
                if (rv == 0 && gv == 0 && bv == 0) { rv = 14; gv = 12; bv = 10; }
                clut[ci] = 0xFF000000u | ((uint32_t)bv << 16) | ((uint32_t)gv << 8) | rv;
            }
        }
    }
    while (ci < 256) clut[ci++] = 0xFF5A4E42u;

    for (uint32_t i = 0; i < w * h; i++) {
        uint8_t r = rgba[i * 4u + 0u], g = rgba[i * 4u + 1u], b = rgba[i * 4u + 2u], a = rgba[i * 4u + 3u];
        if (alpha_tested && a < 96u) { idx_out[i] = 0u; continue; }
        int ri = (r * 5 + 127) / 255;
        int gi = (g * 6 + 127) / 255;
        int bi = (b * 5 + 127) / 255;
        int slot = 1 + (ri * 7 + gi) * 6 + bi;
        if (slot > 255) slot = 255;
        idx_out[i] = (uint8_t)slot;
    }
}

int tex_compile_rgba_to_ptex(const uint8_t *rgba, uint32_t w, uint32_t h,
                             uint16_t max_dim, int alpha_tested, uint32_t tex_id,
                             uint16_t extra_flags, CompiledTex *out) {
    if (!rgba || w == 0u || h == 0u || !out) return -1;
    memset(out, 0, sizeof(*out));
    if (max_dim < 16u) max_dim = 16u;
    uint16_t tw = clamp_pow2(w, max_dim);
    uint16_t th = clamp_pow2(h, max_dim);
    uint8_t mips = (tw >= 64u && th >= 64u) ? 3u : ((tw >= 32u && th >= 32u) ? 2u : 1u);

    uint32_t m_sz[3] = {0, 0, 0}, m_off[3] = {0, 0, 0};
    uint32_t total_px = 0;
    for (uint8_t l = 0; l < mips; l++) {
        uint32_t lw = tw >> l, lh = th >> l;
        m_off[l] = total_px;
        m_sz[l] = (lw * lh + 15u) & ~15u;
        total_px += m_sz[l];
    }

    uint8_t *payload = (uint8_t *)calloc(1, 1024u + total_px);
    uint8_t *lvl_rgba = (uint8_t *)malloc((size_t)tw * (size_t)th * 4u);
    uint8_t *lin_idx  = (uint8_t *)malloc((size_t)tw * (size_t)th);
    if (!payload || !lvl_rgba || !lin_idx) {
        free(payload); free(lvl_rgba); free(lin_idx); return -1;
    }

    uint32_t clut[256];
    resize_rgba_sharp(rgba, w, h, lvl_rgba, tw, th);
    build_clut_and_map(lvl_rgba, tw, th, alpha_tested, clut, lin_idx);
    memcpy(payload, clut, 1024u);
    swizzle_16x8(lin_idx, payload + 1024u + m_off[0], tw, th);

    for (uint8_t l = 1; l < mips; l++) {
        uint32_t lw = tw >> l, lh = th >> l;
        uint8_t *sub = (uint8_t *)malloc((size_t)lw * (size_t)lh * 4u);
        if (sub) {
            resize_rgba_sharp(rgba, w, h, sub, lw, lh);
            build_clut_and_map(sub, lw, lh, alpha_tested, clut, lin_idx);
            swizzle_16x8(lin_idx, payload + 1024u + m_off[l], lw, lh);
            free(sub);
        }
    }

    free(lvl_rgba); free(lin_idx);
    out->hdr.magic = FNV2_MAGIC_PTEX; out->hdr.version = FNV2_FORMAT_VERSION;
    out->hdr.width = tw; out->hdr.height = th; out->hdr.format = FNV2_PSM_T8;
    out->hdr.mip_levels = mips; out->hdr.swizzled = 1u; out->hdr.has_clut = 1u;
    out->hdr.flags = (uint16_t)(FNV2_PTEX_HAS_CLUT | (alpha_tested ? FNV2_PTEX_ALPHA_TEST : 0u) | extra_flags);
    out->hdr.tex_id = tex_id; out->hdr.data_size = 1024u + total_px;
    memcpy(out->hdr.mip_offsets, m_off, sizeof(m_off));
    out->payload = payload;
    return 0;
}

int tex_compile_dds_to_ptex(const uint8_t *dds_bytes, uint32_t dds_sz,
                            uint16_t max_dim, int alpha_tested, CompiledTex *out) {
    uint8_t *rgba = NULL; uint32_t w = 0, h = 0;
    if (decode_dds_to_rgba(dds_bytes, dds_sz, &rgba, &w, &h) != 0) return -1;
    int rc = tex_compile_rgba_to_ptex(rgba, w, h, max_dim, alpha_tested,
                                      fnv2_crc32(dds_bytes, dds_sz < 512u ? dds_sz : 512u), 0u, out);
    free(rgba);
    return rc;
}

static float sample_quad_weight(const uint8_t weights[289], float qu, float qv) {
    float fx = qu * 16.0f, fy = qv * 16.0f;
    int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    if (x0 < 0) x0 = 0;
    if (x0 > 15) x0 = 15;
    if (y0 < 0) y0 = 0;
    if (y0 > 15) y0 = 15;
    float tx = fx - (float)x0, ty = fy - (float)y0;
    if (tx < 0.0f) tx = 0.0f;
    if (tx > 1.0f) tx = 1.0f;
    if (ty < 0.0f) ty = 0.0f;
    if (ty > 1.0f) ty = 1.0f;
    float w00 = (float)weights[y0 * 17 + x0] / 255.0f;
    float w10 = (float)weights[y0 * 17 + x0 + 1] / 255.0f;
    float w01 = (float)weights[(y0 + 1) * 17 + x0] / 255.0f;
    float w11 = (float)weights[(y0 + 1) * 17 + x0 + 1] / 255.0f;
    float a = w00 + (w10 - w00) * tx;
    float b = w01 + (w11 - w01) * tx;
    return a + (b - a) * ty;
}

/* Build-time 1-pass blended exterior LAND cell baker honoring BTXT + ATXT/VTXT quadrants & weights! */
int tex_bake_land_cell_ptex(const EsmLandCell *land, const EsmDatabase *db,
                            const BsaPool *bsa, CompiledTex *out) {
    if (!land || !out) return -1;
    const uint32_t dim = 128u;
    uint8_t *canvas = (uint8_t *)malloc(dim * dim * 4u);
    if (!canvas) return -1;

    uint32_t nly = land->layer_count < 12u ? land->layer_count : 12u;
    uint8_t *l_rgba[12] = {0}; uint32_t l_w[12] = {0}, l_h[12] = {0};
    if (db && bsa) {
        for (uint32_t i = 0; i < nly; i++) {
            const EsmLtexDef *lt = esm_find_ltex(db, land->layers[i].ltex_form_id);
            const EsmTxstDef *tx = lt ? esm_find_txst(db, lt->txst_form_id) : NULL;
            if (!tx || !tx->diffuse[0]) continue;
            uint8_t *dds = NULL; uint32_t dsz = 0;
            if (bsa_pool_read(bsa, tx->diffuse, &dds, &dsz) == 0) {
                (void)decode_dds_to_rgba(dds, dsz, &l_rgba[i], &l_w[i], &l_h[i]);
                free(dds);
            }
        }
    }

    for (uint32_t y = 0; y < dim; y++) {
        uint8_t qy = (y >= dim / 2u) ? 1u : 0u;
        float qv = (float)(y - qy * (dim / 2u)) / (float)(dim / 2u - 1u);
        for (uint32_t x = 0; x < dim; x++) {
            uint8_t qx = (x >= dim / 2u) ? 1u : 0u;
            uint8_t quad = (uint8_t)(qy * 2u + qx); /* 0=BL, 1=BR, 2=TL, 3=TR */
            float qu = (float)(x - qx * (dim / 2u)) / (float)(dim / 2u - 1u);

            uint32_t gy = (y * 32u) / dim, gx = (x * 32u) / dim;
            uint32_t vc = land->vcolors[gy * 33u + gx];
            float vr = (float)(vc & 0xFFu) / 255.0f;
            float vg = (float)((vc >> 8) & 0xFFu) / 255.0f;
            float vb = (float)((vc >> 16) & 0xFFu) / 255.0f;

            uint32_t hval = (x * 73856093u ^ y * 19349663u) & 31u;
            float r = 152.0f + (float)hval * 0.7f;
            float g = 122.0f + (float)hval * 0.55f;
            float b =  86.0f + (float)hval * 0.4f;

            /* Composite BTXT (layer_idx==0) first, then alpha-blend ATXT/VTXT layers in layer_idx order! */
            int has_base = 0;
            for (uint32_t pass = 0; pass < 9u; pass++) {
                for (uint32_t li = 0; li < nly; li++) {
                    if (!l_rgba[li] || land->layers[li].quadrant != quad) continue;
                    if (land->layers[li].layer_idx != pass) continue;
                    uint32_t tx = (x * 4u) % l_w[li], ty = (y * 4u) % l_h[li];
                    const uint8_t *sp = l_rgba[li] + (ty * l_w[li] + tx) * 4u;
                    if (pass == 0u || !has_base) {
                        r = (float)sp[0]; g = (float)sp[1]; b = (float)sp[2];
                        has_base = 1;
                    } else {
                        float alpha = sample_quad_weight(land->layers[li].weights, qu, qv);
                        if (alpha > 0.001f) {
                            r = r * (1.0f - alpha) + (float)sp[0] * alpha;
                            g = g * (1.0f - alpha) + (float)sp[1] * alpha;
                            b = b * (1.0f - alpha) + (float)sp[2] * alpha;
                        }
                    }
                }
            }

            r = fmaxf(16.0f, fminf(248.0f, r * (0.45f + 0.55f * vr)));
            g = fmaxf(16.0f, fminf(248.0f, g * (0.45f + 0.55f * vg)));
            b = fmaxf(16.0f, fminf(248.0f, b * (0.45f + 0.55f * vb)));
            uint8_t *dp = canvas + (y * dim + x) * 4u;
            dp[0] = (uint8_t)r; dp[1] = (uint8_t)g; dp[2] = (uint8_t)b; dp[3] = 255u;
        }
    }

    for (uint32_t li = 0; li < nly; li++) free(l_rgba[li]);
    uint32_t key = land->worldspace_id ^ ((uint32_t)(uint16_t)land->cell_x << 16) ^ (uint32_t)(uint16_t)land->cell_y;
    int rc = tex_compile_rgba_to_ptex(canvas, dim, dim, 128u, 0, key ? key : 1u, FNV2_PTEX_LAND_BAKED, out);
    free(canvas);
    return rc;
}

void compiled_tex_free(CompiledTex *t) {
    if (!t) return;
    free(t->payload);
    memset(t, 0, sizeof(*t));
}
