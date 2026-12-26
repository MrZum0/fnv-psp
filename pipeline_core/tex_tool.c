#include "pipeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * DDS decoder (DXT1, DXT3, DXT5, uncompressed RGBA8/BGRA8/RGB8/BGR8),
 * box-filter power-of-two downscaler, PSP 16-bit/32-bit format packer,
 * and PSP GE hardware swizzler (16-byte x 8-row blocks) -> .ptex.
 */

#define FOURCC_DXT1 0x31545844u /* "DXT1" */
#define FOURCC_DXT3 0x33545844u /* "DXT3" */
#define FOURCC_DXT5 0x35545844u /* "DXT5" */
#define FOURCC_DX10 0x30315844u /* "DX10" */

#define DDPF_ALPHAPIXELS 0x1u
#define DDPF_FOURCC      0x4u
#define DDPF_RGB         0x40u

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t rd_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void rgb565_to_rgb8(uint16_t c, uint8_t *r, uint8_t *g, uint8_t *b) {
    uint32_t rv = (c >> 11) & 0x1Fu;
    uint32_t gv = (c >> 5) & 0x3Fu;
    uint32_t bv = c & 0x1Fu;
    *r = (uint8_t)((rv << 3) | (rv >> 2));
    *g = (uint8_t)((gv << 2) | (gv >> 4));
    *b = (uint8_t)((bv << 3) | (bv >> 2));
}

static void decode_dxt_color_block(const uint8_t *blk, int allow_transparent, uint8_t out_rgba[16][4]) {
    uint16_t c0 = rd_u16(blk);
    uint16_t c1 = rd_u16(blk + 2);
    uint32_t idx = rd_u32(blk + 4);

    uint8_t pal[4][4];
    rgb565_to_rgb8(c0, &pal[0][0], &pal[0][1], &pal[0][2]); pal[0][3] = 255;
    rgb565_to_rgb8(c1, &pal[1][0], &pal[1][1], &pal[1][2]); pal[1][3] = 255;

    if (c0 > c1 || !allow_transparent) {
        for (int k = 0; k < 3; k++) {
            pal[2][k] = (uint8_t)((2 * pal[0][k] + pal[1][k]) / 3);
            pal[3][k] = (uint8_t)((pal[0][k] + 2 * pal[1][k]) / 3);
        }
        pal[2][3] = 255;
        pal[3][3] = 255;
    } else {
        for (int k = 0; k < 3; k++) {
            pal[2][k] = (uint8_t)((pal[0][k] + pal[1][k]) / 2);
            pal[3][k] = 0;
        }
        pal[2][3] = 255;
        pal[3][3] = 0;
    }

    for (int i = 0; i < 16; i++) {
        uint32_t sel = (idx >> (i * 2)) & 3u;
        out_rgba[i][0] = pal[sel][0];
        out_rgba[i][1] = pal[sel][1];
        out_rgba[i][2] = pal[sel][2];
        out_rgba[i][3] = pal[sel][3];
    }
}

static void decode_dxt5_alpha_block(const uint8_t *blk, uint8_t out_a[16]) {
    uint8_t a0 = blk[0];
    uint8_t a1 = blk[1];
    uint8_t pal[8];
    pal[0] = a0;
    pal[1] = a1;
    if (a0 > a1) {
        for (int i = 1; i <= 6; i++) pal[i + 1] = (uint8_t)(((7 - i) * a0 + i * a1) / 7);
    } else {
        for (int i = 1; i <= 4; i++) pal[i + 1] = (uint8_t)(((5 - i) * a0 + i * a1) / 5);
        pal[6] = 0;
        pal[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; i++) bits |= ((uint64_t)blk[2 + i]) << (8 * i);
    for (int i = 0; i < 16; i++) {
        out_a[i] = pal[(bits >> (3 * i)) & 7u];
    }
}

static uint16_t clamp_pow2(uint32_t v, uint32_t max_dim) {
    uint32_t p = 1;
    while (p < v && p < max_dim) p <<= 1;
    if (p > v && (p >> 1) >= 8) {
        /* Prefer downscaling rather than upscaling on PSP */
        if (p > v) p >>= 1;
    }
    if (p > max_dim) p = max_dim;
    if (p < 8) p = 8;
    return (uint16_t)p;
}

static void downscale_rgba_box(const uint8_t *src, uint32_t sw, uint32_t sh,
                               uint8_t *dst, uint32_t dw, uint32_t dh) {
    for (uint32_t y = 0; y < dh; y++) {
        uint32_t y0 = (y * sh) / dh;
        uint32_t y1 = ((y + 1) * sh) / dh;
        if (y1 <= y0) y1 = (y0 + 1 <= sh) ? (y0 + 1) : sh;
        for (uint32_t x = 0; x < dw; x++) {
            uint32_t x0 = (x * sw) / dw;
            uint32_t x1 = ((x + 1) * sw) / dw;
            if (x1 <= x0) x1 = (x0 + 1 <= sw) ? (x0 + 1) : sw;

            uint32_t r = 0, g = 0, b = 0, a = 0, count = 0;
            for (uint32_t sy = y0; sy < y1; sy++) {
                for (uint32_t sx = x0; sx < x1; sx++) {
                    const uint8_t *p = src + ((size_t)sy * sw + sx) * 4;
                    r += p[0]; g += p[1]; b += p[2]; a += p[3];
                    count++;
                }
            }
            if (count == 0) count = 1;
            uint8_t *o = dst + ((size_t)y * dw + x) * 4;
            o[0] = (uint8_t)(r / count);
            o[1] = (uint8_t)(g / count);
            o[2] = (uint8_t)(b / count);
            o[3] = (uint8_t)(a / count);
        }
    }
}

/*
 * Standard PSP GE texture swizzling: arranges linear rows into 16-byte x 8-row tiles
 * for optimal GE texture cache hit rate on PSP-2000/3000.
 */
static void psp_swizzle(uint8_t *out, const uint8_t *in, uint32_t row_bytes, uint32_t height) {
    if (row_bytes < 16 || height < 8) {
        memcpy(out, in, (size_t)row_bytes * height);
        return;
    }
    uint32_t row_blocks = row_bytes / 16;
    uint32_t col_blocks = height / 8;
    const uint8_t *src = in;
    uint8_t *dst = out;
    for (uint32_t yblock = 0; yblock < col_blocks; yblock++) {
        for (uint32_t xblock = 0; xblock < row_blocks; xblock++) {
            for (uint32_t row = 0; row < 8; row++) {
                size_t src_off = ((size_t)(yblock * 8 + row) * row_bytes) + (size_t)xblock * 16;
                memcpy(dst, src + src_off, 16);
                dst += 16;
            }
        }
    }
}

int tex_convert_dds_to_ptex(const char *dds_path,
                            const char *ptex_path,
                            int max_dim,
                            int target_format,
                            int swizzle,
                            int is_ui_sprite,
                            TexConvertStats *out_stats) {
    FILE *fp = fopen(dds_path, "rb");
    if (!fp) return -1;

    uint64_t fsize = fs_file_size(dds_path);
    if (fsize < 128 || fsize > 128u * 1024u * 1024u) {
        fclose(fp);
        return -1;
    }

    uint8_t *data = (uint8_t *)malloc((size_t)fsize);
    if (!data) { fclose(fp); return -1; }
    if (fread(data, 1, (size_t)fsize, fp) != (size_t)fsize) {
        free(data);
        fclose(fp);
        return -1;
    }
    fclose(fp);

    if (memcmp(data, "DDS ", 4) != 0 || rd_u32(data + 4) != 124u) {
        free(data);
        return -1;
    }

    uint32_t sh = rd_u32(data + 12);
    uint32_t sw = rd_u32(data + 16);
    uint32_t pf_flags = rd_u32(data + 80);
    uint32_t fourcc = rd_u32(data + 84);
    uint32_t rgb_bits = rd_u32(data + 88);
    uint32_t r_mask = rd_u32(data + 92);
    uint32_t b_mask = rd_u32(data + 100);

    if (sw == 0 || sh == 0 || sw > 8192 || sh > 8192) {
        free(data);
        return -1;
    }

    size_t pix_off = 128;
    if ((pf_flags & DDPF_FOURCC) && fourcc == FOURCC_DX10) {
        /* Unsupported DX10 extended header for FNV (FNV uses DXT1/3/5 & RGB/RGBA) */
        free(data);
        return -1;
    }

    uint8_t *rgba = (uint8_t *)calloc((size_t)sw * sh, 4);
    if (!rgba) { free(data); return -1; }

    int has_alpha = 0;

    if (pf_flags & DDPF_FOURCC) {
        uint32_t bw = (sw + 3) / 4;
        uint32_t bh = (sh + 3) / 4;
        size_t block_size = (fourcc == FOURCC_DXT1) ? 8 : 16;
        if (fourcc != FOURCC_DXT1 && fourcc != FOURCC_DXT3 && fourcc != FOURCC_DXT5) {
            free(rgba); free(data); return -1;
        }
        if (pix_off + (size_t)bw * bh * block_size > (size_t)fsize) {
            free(rgba); free(data); return -1;
        }

        const uint8_t *src = data + pix_off;
        for (uint32_t by = 0; by < bh; by++) {
            for (uint32_t bx = 0; bx < bw; bx++) {
                uint8_t blk_rgba[16][4];
                uint8_t blk_a[16];
                if (fourcc == FOURCC_DXT1) {
                    decode_dxt_color_block(src, 1, blk_rgba);
                    src += 8;
                } else if (fourcc == FOURCC_DXT3) {
                    for (int i = 0; i < 8; i++) {
                        blk_a[i * 2 + 0] = (uint8_t)((src[i] & 0x0Fu) * 17u);
                        blk_a[i * 2 + 1] = (uint8_t)(((src[i] >> 4) & 0x0Fu) * 17u);
                    }
                    decode_dxt_color_block(src + 8, 0, blk_rgba);
                    for (int i = 0; i < 16; i++) blk_rgba[i][3] = blk_a[i];
                    src += 16;
                } else {
                    decode_dxt5_alpha_block(src, blk_a);
                    decode_dxt_color_block(src + 8, 0, blk_rgba);
                    for (int i = 0; i < 16; i++) blk_rgba[i][3] = blk_a[i];
                    src += 16;
                }
                for (uint32_t py = 0; py < 4; py++) {
                    uint32_t y = by * 4 + py;
                    if (y >= sh) continue;
                    for (uint32_t px = 0; px < 4; px++) {
                        uint32_t x = bx * 4 + px;
                        if (x >= sw) continue;
                        uint8_t *o = rgba + ((size_t)y * sw + x) * 4;
                        memcpy(o, blk_rgba[py * 4 + px], 4);
                        if (o[3] < 250) has_alpha = 1;
                    }
                }
            }
        }
    } else if (pf_flags & DDPF_RGB) {
        uint32_t bpp = rgb_bits / 8;
        if ((bpp != 3 && bpp != 4) || pix_off + (size_t)sw * sh * bpp > (size_t)fsize) {
            free(rgba); free(data); return -1;
        }
        int is_bgr = (b_mask < r_mask);
        int pf_alpha = (pf_flags & DDPF_ALPHAPIXELS) ? 1 : 0;
        const uint8_t *src = data + pix_off;
        for (size_t i = 0; i < (size_t)sw * sh; i++) {
            uint8_t c0 = src[i * bpp + 0];
            uint8_t c1 = src[i * bpp + 1];
            uint8_t c2 = src[i * bpp + 2];
            uint8_t a  = (bpp == 4 && pf_alpha) ? src[i * bpp + 3] : 255;
            rgba[i * 4 + 0] = is_bgr ? c2 : c0;
            rgba[i * 4 + 1] = c1;
            rgba[i * 4 + 2] = is_bgr ? c0 : c2;
            rgba[i * 4 + 3] = a;
            if (a < 250) has_alpha = 1;
        }
    } else {
        free(rgba); free(data); return -1;
    }

    free(data);

    if (max_dim < 16) max_dim = 16;
    if (max_dim > 512) max_dim = 512;
    uint16_t dw = clamp_pow2(sw, (uint32_t)max_dim);
    uint16_t dh = clamp_pow2(sh, (uint32_t)max_dim);

    /* Ensure 16-byte aligned row width for PSP GE swizzle */
    uint32_t psp_bpp = (target_format == FNVPSP_PSM_8888) ? 4 : 2;
    if (swizzle && (dw * psp_bpp) < 16) {
        dw = (uint16_t)(16 / psp_bpp);
    }

    uint8_t *scaled = (uint8_t *)malloc((size_t)dw * dh * 4);
    if (!scaled) { free(rgba); return -1; }
    downscale_rgba_box(rgba, sw, sh, scaled, dw, dh);
    free(rgba);

    uint32_t fmt = (uint32_t)target_format;
    if (has_alpha && fmt == FNVPSP_PSM_5650) {
        fmt = FNVPSP_PSM_4444; /* Preserve alpha automatically */
    }
    psp_bpp = (fmt == FNVPSP_PSM_8888) ? 4 : 2;
    uint32_t row_bytes = (uint32_t)dw * psp_bpp;
    uint32_t payload_size = row_bytes * (uint32_t)dh;

    uint8_t *linear = (uint8_t *)calloc(payload_size, 1);
    if (!linear) { free(scaled); return -1; }

    size_t npix = (size_t)dw * dh;
    for (size_t i = 0; i < npix; i++) {
        uint8_t r = scaled[i * 4 + 0];
        uint8_t g = scaled[i * 4 + 1];
        uint8_t b = scaled[i * 4 + 2];
        uint8_t a = scaled[i * 4 + 3];
        if (fmt == FNVPSP_PSM_5650) {
            /* PSP GU_PSM_5650: B(15..11) G(10..5) R(4..0) */
            uint16_t p = (uint16_t)(((b >> 3) << 11) | ((g >> 2) << 5) | (r >> 3));
            linear[i * 2 + 0] = (uint8_t)(p & 0xFF);
            linear[i * 2 + 1] = (uint8_t)(p >> 8);
        } else if (fmt == FNVPSP_PSM_5551) {
            /* PSP GU_PSM_5551: A(15) B(14..10) G(9..5) R(4..0) */
            uint16_t p = (uint16_t)(((a >= 128 ? 1 : 0) << 15) | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3));
            linear[i * 2 + 0] = (uint8_t)(p & 0xFF);
            linear[i * 2 + 1] = (uint8_t)(p >> 8);
        } else if (fmt == FNVPSP_PSM_4444) {
            /* PSP GU_PSM_4444: A(15..12) B(11..8) G(7..4) R(3..0) */
            uint16_t p = (uint16_t)(((a >> 4) << 12) | ((b >> 4) << 8) | ((g >> 4) << 4) | (r >> 4));
            linear[i * 2 + 0] = (uint8_t)(p & 0xFF);
            linear[i * 2 + 1] = (uint8_t)(p >> 8);
        } else {
            /* PSP GU_PSM_8888: R G B A in little-endian bytes */
            linear[i * 4 + 0] = r;
            linear[i * 4 + 1] = g;
            linear[i * 4 + 2] = b;
            linear[i * 4 + 3] = a;
        }
    }
    free(scaled);

    int do_swizzle = (swizzle && row_bytes >= 16 && dh >= 8) ? 1 : 0;
    uint8_t *final_pix = linear;
    uint8_t *swizzled = NULL;
    if (do_swizzle) {
        swizzled = (uint8_t *)malloc(payload_size);
        if (!swizzled) { free(linear); return -1; }
        psp_swizzle(swizzled, linear, row_bytes, dh);
        final_pix = swizzled;
    }

    FnvPspTexHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = FNVPSP_MAGIC_PTEX;
    hdr.version = FNVPSP_FMT_VERSION;
    hdr.width = dw;
    hdr.height = dh;
    hdr.src_width = (uint16_t)(sw > 65535 ? 65535 : sw);
    hdr.src_height = (uint16_t)(sh > 65535 ? 65535 : sh);
    hdr.format = (uint8_t)fmt;
    hdr.swizzled = (uint8_t)do_swizzle;
    hdr.mip_levels = 1;
    hdr.flags = (has_alpha ? FNVPSP_PTEX_FLAG_ALPHA_CUTOUT : 0u) |
                (is_ui_sprite ? FNVPSP_PTEX_FLAG_UI_SPRITE : 0u) |
                (do_swizzle ? FNVPSP_PTEX_FLAG_SWIZZLED : 0u);
    hdr.data_size = payload_size;
    hdr.src_fourcc = (pf_flags & DDPF_FOURCC) ? fourcc : 0u;

    FILE *ofp = fopen(ptex_path, "wb");
    if (!ofp) {
        free(swizzled);
        free(linear);
        return -1;
    }
    int ok = (fwrite(&hdr, 1, sizeof(hdr), ofp) == sizeof(hdr) &&
              fwrite(final_pix, 1, payload_size, ofp) == payload_size);
    fclose(ofp);

    free(swizzled);
    free(linear);

    if (!ok) return -1;
    if (out_stats) {
        out_stats->src_w = hdr.src_width;
        out_stats->src_h = hdr.src_height;
        out_stats->dst_w = dw;
        out_stats->dst_h = dh;
        out_stats->dst_bytes = (uint32_t)sizeof(hdr) + payload_size;
        out_stats->fourcc = hdr.src_fourcc;
    }
    return 0;
}
