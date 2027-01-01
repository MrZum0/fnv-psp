#include "pipeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

/*
 * High-Quality PSP Hardware Texture Optimizer (v0.6.0):
 *  - DDS decoder (DXT1, DXT3, DXT5, RGBA8/BGRA8/RGB8/BGR8)
 *  - Automatic non-diffuse filter (skips _n/_g/_m/_e/_sk maps unused by PSP GE)
 *  - Separable Mitchell-Netravali (B=1/3, C=1/3) downscaler + detail-preserving unsharp mask
 *  - Median-Cut 256-color quantizer -> swizzled GU_PSM_T8 (CLUT8: 50% less VRAM, 32-bit palette!)
 *  - 4x4 Ordered Bayer Dithering for both CLUT8 and 16-bit (RGB565 / RGBA4444 / RGBA5551)
 *  - Multi-level hardware mipmap chain (up to 3 levels) independently GE-swizzled (16B x 8R)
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

static inline uint8_t clamp_u8(int v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

int tex_is_non_diffuse_map(const char *path) {
    if (!path) return 0;
    const char *sl = strrchr(path, '/');
    const char *base = sl ? sl + 1 : path;
    char low[256];
    size_t i = 0;
    while (base[i] && i + 1 < sizeof(low)) {
        low[i] = (char)tolower((unsigned char)base[i]);
        i++;
    }
    low[i] = '\0';
    static const char *const kSkipSuffixes[] = {
        "_n.dds", "_nm.dds", "_msn.dds", "_g.dds", "_glow.dds",
        "_m.dds", "_e.dds", "_em.dds", "_sk.dds", "_s.dds", "_p.dds"
    };
    for (size_t k = 0; k < sizeof(kSkipSuffixes) / sizeof(kSkipSuffixes[0]); k++) {
        size_t slen = strlen(kSkipSuffixes[k]);
        if (i >= slen && strcmp(low + (i - slen), kSkipSuffixes[k]) == 0) return 1;
    }
    return 0;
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
    uint8_t a0 = blk[0], a1 = blk[1];
    uint8_t pal[8];
    pal[0] = a0; pal[1] = a1;
    if (a0 > a1) {
        for (int i = 1; i <= 6; i++) pal[i + 1] = (uint8_t)(((7 - i) * a0 + i * a1) / 7);
    } else {
        for (int i = 1; i <= 4; i++) pal[i + 1] = (uint8_t)(((5 - i) * a0 + i * a1) / 5);
        pal[6] = 0; pal[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; i++) bits |= ((uint64_t)blk[2 + i]) << (8 * i);
    for (int i = 0; i < 16; i++) out_a[i] = pal[(bits >> (3 * i)) & 7u];
}

static uint16_t clamp_pow2(uint32_t v, uint32_t max_dim) {
    uint32_t p = 1;
    while (p < v && p < max_dim) p <<= 1;
    if (p > v && (p >> 1) >= 16) p >>= 1;
    if (p > max_dim) p = max_dim;
    if (p < 16) p = 16;
    return (uint16_t)p;
}

/* Mitchell-Netravali cubic kernel (B=1/3, C=1/3): crisp edges with minimal ringing */
static float mitchell_weight(float x) {
    x = fabsf(x);
    if (x < 1.0f) {
        return ((7.0f * x * x * x) - (12.0f * x * x) + (16.0f / 3.0f)) / 6.0f;
    }
    if (x < 2.0f) {
        return (-(7.0f / 3.0f) * x * x * x + 12.0f * x * x - 20.0f * x + (32.0f / 3.0f)) / 6.0f;
    }
    return 0.0f;
}

static void resample_rgba_mitchell(const uint8_t *src, uint32_t sw, uint32_t sh,
                                   uint8_t *dst, uint32_t dw, uint32_t dh) {
    if (sw == dw && sh == dh) {
        memcpy(dst, src, (size_t)sw * sh * 4);
        return;
    }
    uint8_t *tmp = (uint8_t *)malloc((size_t)dw * sh * 4);
    if (!tmp) return;

    /* Pass 1: Horizontal */
    float sx_ratio = (float)sw / (float)dw;
    float x_scale = (sx_ratio > 1.0f) ? sx_ratio : 1.0f;
    float x_rad = 2.0f * x_scale;

    for (uint32_t y = 0; y < sh; y++) {
        const uint8_t *srow = src + (size_t)y * sw * 4;
        uint8_t *drow = tmp + (size_t)y * dw * 4;
        for (uint32_t x = 0; x < dw; x++) {
            float center = ((float)x + 0.5f) * sx_ratio - 0.5f;
            int left = (int)floorf(center - x_rad);
            int right = (int)ceilf(center + x_rad);
            float acc[4] = { 0, 0, 0, 0 }, wsum = 0.0f;
            for (int k = left; k <= right; k++) {
                int kk = k;
                if (kk < 0) kk = 0;
                if (kk >= (int)sw) kk = (int)sw - 1;
                float w = mitchell_weight(((float)k - center) / x_scale);
                if (w == 0.0f) continue;
                const uint8_t *p = srow + (size_t)kk * 4;
                acc[0] += p[0] * w; acc[1] += p[1] * w; acc[2] += p[2] * w; acc[3] += p[3] * w;
                wsum += w;
            }
            if (wsum < 1e-5f) wsum = 1.0f;
            drow[x * 4 + 0] = clamp_u8((int)lrintf(acc[0] / wsum));
            drow[x * 4 + 1] = clamp_u8((int)lrintf(acc[1] / wsum));
            drow[x * 4 + 2] = clamp_u8((int)lrintf(acc[2] / wsum));
            drow[x * 4 + 3] = clamp_u8((int)lrintf(acc[3] / wsum));
        }
    }

    /* Pass 2: Vertical */
    float sy_ratio = (float)sh / (float)dh;
    float y_scale = (sy_ratio > 1.0f) ? sy_ratio : 1.0f;
    float y_rad = 2.0f * y_scale;

    for (uint32_t y = 0; y < dh; y++) {
        float center = ((float)y + 0.5f) * sy_ratio - 0.5f;
        int top = (int)floorf(center - y_rad);
        int bot = (int)ceilf(center + y_rad);
        uint8_t *drow = dst + (size_t)y * dw * 4;
        for (uint32_t x = 0; x < dw; x++) {
            float acc[4] = { 0, 0, 0, 0 }, wsum = 0.0f;
            for (int k = top; k <= bot; k++) {
                int kk = k;
                if (kk < 0) kk = 0;
                if (kk >= (int)sh) kk = (int)sh - 1;
                float w = mitchell_weight(((float)k - center) / y_scale);
                if (w == 0.0f) continue;
                const uint8_t *p = tmp + ((size_t)kk * dw + x) * 4;
                acc[0] += p[0] * w; acc[1] += p[1] * w; acc[2] += p[2] * w; acc[3] += p[3] * w;
                wsum += w;
            }
            if (wsum < 1e-5f) wsum = 1.0f;
            drow[x * 4 + 0] = clamp_u8((int)lrintf(acc[0] / wsum));
            drow[x * 4 + 1] = clamp_u8((int)lrintf(acc[1] / wsum));
            drow[x * 4 + 2] = clamp_u8((int)lrintf(acc[2] / wsum));
            drow[x * 4 + 3] = clamp_u8((int)lrintf(acc[3] / wsum));
        }
    }
    free(tmp);
}

/* Gentle 3x3 unsharp mask to recover crisp micro-detail on the PSP's 480x272 LCD */
static void sharpen_rgba_unsharp(uint8_t *img, uint32_t w, uint32_t h, float amount) {
    if (w < 4 || h < 4 || amount <= 0.01f) return;
    uint8_t *copy = (uint8_t *)malloc((size_t)w * h * 4);
    if (!copy) return;
    memcpy(copy, img, (size_t)w * h * 4);
    for (uint32_t y = 1; y + 1 < h; y++) {
        for (uint32_t x = 1; x + 1 < w; x++) {
            const uint8_t *c = copy + ((size_t)y * w + x) * 4;
            const uint8_t *l = copy + ((size_t)y * w + (x - 1)) * 4;
            const uint8_t *r = copy + ((size_t)y * w + (x + 1)) * 4;
            const uint8_t *u = copy + ((size_t)(y - 1) * w + x) * 4;
            const uint8_t *d = copy + ((size_t)(y + 1) * w + x) * 4;
            uint8_t *o = img + ((size_t)y * w + x) * 4;
            for (int ch = 0; ch < 3; ch++) {
                float blur = (4.0f * c[ch] + l[ch] + r[ch] + u[ch] + d[ch]) * 0.125f;
                float val = (float)c[ch] + amount * ((float)c[ch] - blur);
                o[ch] = clamp_u8((int)lrintf(val));
            }
        }
    }
    free(copy);
}

/* 4x4 Ordered Bayer matrix (-0.5 .. +0.5) for band-free PSP dithering */
static const int8_t kBayer4[4][4] = {
    { -7,  1, -5,  3 },
    {  5, -3,  7, -1 },
    { -4,  4, -6,  2 },
    {  8,  0,  6, -2 }
};

/* ---------------- Median-Cut 256-Color Quantizer for PSP GU_PSM_T8 ---------------- */

typedef struct QPixel { uint8_t c[4]; } QPixel;
typedef struct QBox {
    size_t start;
    size_t count;
    int    range;
    int    axis;
} QBox;

static int g_sort_axis = 0;
static int cmp_qpixel(const void *a, const void *b) {
    const QPixel *pa = (const QPixel *)a;
    const QPixel *pb = (const QPixel *)b;
    return (int)pa->c[g_sort_axis] - (int)pb->c[g_sort_axis];
}

static void qbox_fit(const QPixel *pix, QBox *b) {
    uint8_t lo[4] = { 255, 255, 255, 255 }, hi[4] = { 0, 0, 0, 0 };
    for (size_t i = 0; i < b->count; i++) {
        const QPixel *p = &pix[b->start + i];
        for (int ch = 0; ch < 4; ch++) {
            if (p->c[ch] < lo[ch]) lo[ch] = p->c[ch];
            if (p->c[ch] > hi[ch]) hi[ch] = p->c[ch];
        }
    }
    int best_r = -1, best_a = 0;
    const int weights[4] = { 3, 4, 2, 3 };
    for (int ch = 0; ch < 4; ch++) {
        int r = ((int)hi[ch] - (int)lo[ch]) * weights[ch];
        if (r > best_r) { best_r = r; best_a = ch; }
    }
    b->range = best_r;
    b->axis = best_a;
}

static void build_clut256_median_cut(const uint8_t *rgba, size_t npix, uint8_t clut_rgba[256 * 4]) {
    /* Subsample up to 16384 pixels for fast deterministic palette generation */
    size_t stride = (npix > 16384u) ? (npix / 16384u) : 1u;
    size_t n = (npix + stride - 1u) / stride;
    QPixel *samples = (QPixel *)malloc(n * sizeof(QPixel));
    if (!samples) {
        memset(clut_rgba, 0, 256 * 4);
        return;
    }
    size_t si = 0;
    for (size_t i = 0; i < npix && si < n; i += stride) {
        memcpy(samples[si].c, rgba + i * 4, 4);
        si++;
    }

    QBox boxes[256];
    int nboxes = 1;
    boxes[0].start = 0;
    boxes[0].count = si;
    qbox_fit(samples, &boxes[0]);

    while (nboxes < 256) {
        int best = -1, best_score = 0;
        for (int i = 0; i < nboxes; i++) {
            if (boxes[i].count >= 2 && boxes[i].range > best_score) {
                best_score = boxes[i].range;
                best = i;
            }
        }
        if (best < 0) break;
        QBox *cur = &boxes[best];
        g_sort_axis = cur->axis;
        qsort(samples + cur->start, cur->count, sizeof(QPixel), cmp_qpixel);
        size_t half = cur->count / 2;
        QBox right;
        right.start = cur->start + half;
        right.count = cur->count - half;
        cur->count = half;
        qbox_fit(samples, cur);
        qbox_fit(samples, &right);
        boxes[nboxes++] = right;
    }

    memset(clut_rgba, 0, 256 * 4);
    for (int i = 0; i < nboxes; i++) {
        uint64_t sum[4] = { 0, 0, 0, 0 };
        for (size_t k = 0; k < boxes[i].count; k++) {
            const QPixel *p = &samples[boxes[i].start + k];
            for (int ch = 0; ch < 4; ch++) sum[ch] += p->c[ch];
        }
        size_t cnt = boxes[i].count ? boxes[i].count : 1;
        for (int ch = 0; ch < 4; ch++) {
            clut_rgba[i * 4 + ch] = (uint8_t)(sum[ch] / cnt);
        }
    }
    for (int i = nboxes; i < 256; i++) {
        memcpy(clut_rgba + i * 4, clut_rgba + (nboxes - 1) * 4, 4);
    }
    free(samples);
}

static uint8_t find_nearest_clut(const uint8_t clut_rgba[256 * 4], uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int best_idx = 0;
    int best_d = 0x7FFFFFFF;
    for (int i = 0; i < 256; i++) {
        int dr = (int)r - (int)clut_rgba[i * 4 + 0];
        int dg = (int)g - (int)clut_rgba[i * 4 + 1];
        int db = (int)b - (int)clut_rgba[i * 4 + 2];
        int da = (int)a - (int)clut_rgba[i * 4 + 3];
        int d = dr * dr * 3 + dg * dg * 4 + db * db * 2 + da * da * 4;
        if (d < best_d) {
            best_d = d;
            best_idx = i;
            if (d == 0) break;
        }
    }
    return (uint8_t)best_idx;
}

/* Standard PSP GE texture swizzling: 16-byte x 8-row tiles */
static void psp_swizzle(uint8_t *out, const uint8_t *in, uint32_t row_bytes, uint32_t height) {
    if (row_bytes < 16 || height < 8) {
        memcpy(out, in, (size_t)row_bytes * height);
        return;
    }
    uint32_t row_blocks = row_bytes / 16;
    uint32_t col_blocks = height / 8;
    uint8_t *dst = out;
    for (uint32_t yblock = 0; yblock < col_blocks; yblock++) {
        for (uint32_t xblock = 0; xblock < row_blocks; xblock++) {
            for (uint32_t row = 0; row < 8; row++) {
                size_t src_off = ((size_t)(yblock * 8 + row) * row_bytes) + (size_t)xblock * 16;
                memcpy(dst, in + src_off, 16);
                dst += 16;
            }
        }
    }
}

static void pack_rgba_level(const uint8_t *rgba, uint32_t w, uint32_t h,
                            uint32_t fmt, const uint8_t clut_rgba[256 * 4],
                            int do_swizzle, uint8_t *out_buf) {
    uint32_t bpp = (fmt == FNVPSP_PSM_T8) ? 1u : ((fmt == FNVPSP_PSM_8888) ? 4u : 2u);
    uint32_t row_bytes = w * bpp;
    uint32_t sz = row_bytes * h;
    uint8_t *linear = do_swizzle ? (uint8_t *)malloc(sz) : out_buf;
    if (!linear) return;

    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            size_t i = (size_t)y * w + x;
            int dith = kBayer4[y & 3][x & 3];
            uint8_t r = rgba[i * 4 + 0];
            uint8_t g = rgba[i * 4 + 1];
            uint8_t b = rgba[i * 4 + 2];
            uint8_t a = rgba[i * 4 + 3];

            if (fmt == FNVPSP_PSM_T8) {
                uint8_t dr = clamp_u8((int)r + (dith >> 1));
                uint8_t dg = clamp_u8((int)g + (dith >> 1));
                uint8_t db = clamp_u8((int)b + (dith >> 1));
                linear[i] = find_nearest_clut(clut_rgba, dr, dg, db, a);
            } else if (fmt == FNVPSP_PSM_5650) {
                uint8_t dr = clamp_u8((int)r + (dith >> 1));
                uint8_t dg = clamp_u8((int)g + (dith >> 2));
                uint8_t db = clamp_u8((int)b + (dith >> 1));
                uint16_t p = (uint16_t)(((db >> 3) << 11) | ((dg >> 2) << 5) | (dr >> 3));
                linear[i * 2 + 0] = (uint8_t)(p & 0xFF);
                linear[i * 2 + 1] = (uint8_t)(p >> 8);
            } else if (fmt == FNVPSP_PSM_5551) {
                uint8_t dr = clamp_u8((int)r + (dith >> 1));
                uint8_t dg = clamp_u8((int)g + (dith >> 1));
                uint8_t db = clamp_u8((int)b + (dith >> 1));
                uint16_t p = (uint16_t)(((a >= 128 ? 1 : 0) << 15) | ((db >> 3) << 10) | ((dg >> 3) << 5) | (dr >> 3));
                linear[i * 2 + 0] = (uint8_t)(p & 0xFF);
                linear[i * 2 + 1] = (uint8_t)(p >> 8);
            } else if (fmt == FNVPSP_PSM_4444) {
                uint8_t dr = clamp_u8((int)r + dith);
                uint8_t dg = clamp_u8((int)g + dith);
                uint8_t db = clamp_u8((int)b + dith);
                uint8_t da = clamp_u8((int)a + dith);
                uint16_t p = (uint16_t)(((da >> 4) << 12) | ((db >> 4) << 8) | ((dg >> 4) << 4) | (dr >> 4));
                linear[i * 2 + 0] = (uint8_t)(p & 0xFF);
                linear[i * 2 + 1] = (uint8_t)(p >> 8);
            } else {
                linear[i * 4 + 0] = r; linear[i * 4 + 1] = g; linear[i * 4 + 2] = b; linear[i * 4 + 3] = a;
            }
        }
    }

    if (do_swizzle) {
        psp_swizzle(out_buf, linear, row_bytes, h);
        free(linear);
    }
}

static int dds_decode_file_to_rgba(const char *dds_path, uint8_t **out_rgba,
                                   uint32_t *out_w, uint32_t *out_h,
                                   int *out_has_alpha, uint32_t *out_fourcc) {
    FILE *fp = fopen(dds_path, "rb");
    if (!fp) return -1;
    uint64_t fsize = fs_file_size(dds_path);
    if (fsize < 128 || fsize > 128u * 1024u * 1024u) { fclose(fp); return -1; }
    uint8_t *data = (uint8_t *)malloc((size_t)fsize);
    if (!data) { fclose(fp); return -1; }
    if (fread(data, 1, (size_t)fsize, fp) != (size_t)fsize) { free(data); fclose(fp); return -1; }
    fclose(fp);

    if (memcmp(data, "DDS ", 4) != 0 || rd_u32(data + 4) != 124u) { free(data); return -1; }
    uint32_t sh = rd_u32(data + 12);
    uint32_t sw = rd_u32(data + 16);
    uint32_t pf_flags = rd_u32(data + 80);
    uint32_t fourcc = rd_u32(data + 84);
    uint32_t rgb_bits = rd_u32(data + 88);
    uint32_t r_mask = rd_u32(data + 92);
    uint32_t b_mask = rd_u32(data + 100);

    if (sw == 0 || sh == 0 || sw > 8192 || sh > 8192) { free(data); return -1; }
    if ((pf_flags & DDPF_FOURCC) && fourcc == FOURCC_DX10) { free(data); return -1; }

    uint8_t *rgba = (uint8_t *)calloc((size_t)sw * sh, 4);
    if (!rgba) { free(data); return -1; }
    int has_alpha = 0;
    size_t pix_off = 128;

    if (pf_flags & DDPF_FOURCC) {
        uint32_t bw = (sw + 3) / 4, bh = (sh + 3) / 4;
        size_t block_size = (fourcc == FOURCC_DXT1) ? 8 : 16;
        if ((fourcc != FOURCC_DXT1 && fourcc != FOURCC_DXT3 && fourcc != FOURCC_DXT5) ||
            pix_off + (size_t)bw * bh * block_size > (size_t)fsize) {
            free(rgba); free(data); return -1;
        }
        const uint8_t *src = data + pix_off;
        for (uint32_t by = 0; by < bh; by++) {
            for (uint32_t bx = 0; bx < bw; bx++) {
                uint8_t blk_rgba[16][4], blk_a[16];
                if (fourcc == FOURCC_DXT1) {
                    decode_dxt_color_block(src, 1, blk_rgba); src += 8;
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
                    uint32_t y = by * 4 + py; if (y >= sh) continue;
                    for (uint32_t px = 0; px < 4; px++) {
                        uint32_t x = bx * 4 + px; if (x >= sw) continue;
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
            uint8_t c0 = src[i * bpp + 0], c1 = src[i * bpp + 1], c2 = src[i * bpp + 2];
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
    *out_rgba = rgba;
    *out_w = sw;
    *out_h = sh;
    if (out_has_alpha) *out_has_alpha = has_alpha;
    if (out_fourcc) *out_fourcc = (pf_flags & DDPF_FOURCC) ? fourcc : 0u;
    return 0;
}

static int path_wants_alpha_cutout(const char *path) {
    if (!path) return 0;
    char low[512];
    size_t i = 0;
    while (path[i] && i + 1 < sizeof(low)) { low[i] = (char)tolower((unsigned char)path[i]); i++; }
    low[i] = '\0';
    return (strstr(low, "/trees/") || strstr(low, "/plants/") || strstr(low, "/hair/") ||
            strstr(low, "fence") || strstr(low, "chainlink") || strstr(low, "decal") ||
            strstr(low, "glass") || strstr(low, "cobweb") || strstr(low, "eyelash") ||
            strstr(low, "grate") || strstr(low, "bush") || strstr(low, "shrub") ||
            strstr(low, "leaf") || strstr(low, "leaves") || strstr(low, "sign")) ? 1 : 0;
}

int tex_convert_dds_to_ptex_ex(const char *dds_path,
                               const char *ptex_path,
                               int max_dim,
                               int target_format,
                               int swizzle,
                               int is_ui_sprite,
                               int is_character,
                               int enable_mipmaps,
                               int enable_sharpen,
                               TexConvertStats *out_stats) {
    uint8_t *rgba = NULL;
    uint32_t sw = 0, sh = 0, fourcc = 0;
    int has_alpha = 0;
    if (dds_decode_file_to_rgba(dds_path, &rgba, &sw, &sh, &has_alpha, &fourcc) != 0) return -1;

    /* Preserve real alpha on UI sprites, DXT1 1-bit cutouts, and foliage/hair/fence/decal paths;
     * force opaque alpha=255 on standard DXT5 specular-in-alpha diffuse textures! */
    int keep_alpha = (is_ui_sprite || fourcc == FOURCC_DXT1 || path_wants_alpha_cutout(dds_path)) ? 1 : 0;
    if (!keep_alpha) {
        size_t total_px = (size_t)sw * sh;
        for (size_t i = 0; i < total_px; i++) {
            rgba[i * 4 + 3] = 255;
        }
        has_alpha = 0;
    }

    if (max_dim < 16) max_dim = 16;
    if (max_dim > 512) max_dim = 512;

    uint32_t fmt = (uint32_t)target_format;
    if (has_alpha && fmt == FNVPSP_PSM_5650) fmt = FNVPSP_PSM_4444;
    uint32_t psp_bpp = (fmt == FNVPSP_PSM_T8) ? 1u : ((fmt == FNVPSP_PSM_8888) ? 4u : 2u);

    uint16_t dw = 0, dh = 0;
    uint16_t out_src_w = (uint16_t)(sw > 65535u ? 65535u : sw);
    uint16_t out_src_h = (uint16_t)(sh > 65535u ? 65535u : sh);

    /* Level 0: Mitchell-Netravali downscale (or proportional top-left POT pad for non-POT UI sprites!) */
    uint8_t *mip_rgba[3] = { NULL, NULL, NULL };
    uint16_t mip_w[3] = { 0, 0, 0 }, mip_h[3] = { 0, 0, 0 };

    if (is_ui_sprite) {
        /* Fit proportionally within max_dim (1:1 if already <= max_dim), pad top-left into smallest POT! */
        uint32_t fit_w = sw, fit_h = sh;
        if (fit_w > (uint32_t)max_dim || fit_h > (uint32_t)max_dim) {
            double sx_s = (double)max_dim / (double)(fit_w ? fit_w : 1u);
            double sy_s = (double)max_dim / (double)(fit_h ? fit_h : 1u);
            double sc = (sx_s < sy_s) ? sx_s : sy_s;
            fit_w = (uint32_t)lrint((double)sw * sc);
            fit_h = (uint32_t)lrint((double)sh * sc);
            if (fit_w < 1u) fit_w = 1u;
            if (fit_h < 1u) fit_h = 1u;
            if (fit_w > (uint32_t)max_dim) fit_w = (uint32_t)max_dim;
            if (fit_h > (uint32_t)max_dim) fit_h = (uint32_t)max_dim;
        }
        uint32_t pw = 16u, ph = 16u;
        while (pw < fit_w && pw < (uint32_t)max_dim) pw <<= 1;
        while (ph < fit_h && ph < (uint32_t)max_dim) ph <<= 1;
        dw = (uint16_t)pw;
        dh = (uint16_t)ph;
        if (swizzle && (dw * psp_bpp) < 16u) dw = (uint16_t)(16u / psp_bpp);
        out_src_w = (uint16_t)fit_w;
        out_src_h = (uint16_t)fit_h;

        mip_rgba[0] = (uint8_t *)calloc((size_t)dw * dh * 4u, 1);
        if (!mip_rgba[0]) { free(rgba); return -1; }
        if (fit_w == sw && fit_h == sh) {
            for (uint32_t y = 0; y < fit_h; y++) {
                memcpy(mip_rgba[0] + (size_t)y * dw * 4u, rgba + (size_t)y * sw * 4u, (size_t)fit_w * 4u);
            }
        } else {
            uint8_t *scaled = (uint8_t *)malloc((size_t)fit_w * fit_h * 4u);
            if (!scaled) { free(mip_rgba[0]); free(rgba); return -1; }
            resample_rgba_mitchell(rgba, sw, sh, scaled, fit_w, fit_h);
            for (uint32_t y = 0; y < fit_h; y++) {
                memcpy(mip_rgba[0] + (size_t)y * dw * 4u, scaled + (size_t)y * fit_w * 4u, (size_t)fit_w * 4u);
            }
            free(scaled);
        }
        free(rgba);
    } else {
        dw = clamp_pow2(sw, (uint32_t)max_dim);
        dh = clamp_pow2(sh, (uint32_t)max_dim);
        if (swizzle && (dw * psp_bpp) < 16u) dw = (uint16_t)(16u / psp_bpp);
        mip_rgba[0] = (uint8_t *)malloc((size_t)dw * dh * 4u);
        if (!mip_rgba[0]) { free(rgba); return -1; }
        resample_rgba_mitchell(rgba, sw, sh, mip_rgba[0], dw, dh);
        free(rgba);
    }
    mip_w[0] = dw;
    mip_h[0] = dh;

    /* Measure actual decoded RGB average so tex_catalog.txt selects true warm sand/wood/plaster */
    uint64_t sum_r = 0, sum_g = 0, sum_b = 0;
    size_t np0 = (size_t)dw * dh;
    for (size_t i = 0; i < np0; i++) {
        sum_r += mip_rgba[0][i * 4 + 0];
        sum_g += mip_rgba[0][i * 4 + 1];
        sum_b += mip_rgba[0][i * 4 + 2];
    }
    uint8_t avg_r = np0 ? (uint8_t)(sum_r / np0) : 0;
    uint8_t avg_g = np0 ? (uint8_t)(sum_g / np0) : 0;
    uint8_t avg_b = np0 ? (uint8_t)(sum_b / np0) : 0;

    if (enable_sharpen && (dw < sw || dh < sh)) {
        sharpen_rgba_unsharp(mip_rgba[0], dw, dh, is_ui_sprite ? 0.25f : 0.38f);
    }

    /* Build hardware mipmap chain (up to 3 levels) while each level stays 16B x 8R swizzleable */
    int mip_count = 1;
    if (enable_mipmaps && !is_ui_sprite) {
        uint32_t min_w = (psp_bpp == 1u) ? 16u : (psp_bpp == 2u ? 8u : 4u);
        for (int lvl = 1; lvl < 3; lvl++) {
            uint16_t nw = (uint16_t)(mip_w[lvl - 1] >> 1);
            uint16_t nh = (uint16_t)(mip_h[lvl - 1] >> 1);
            if (nw < min_w || nh < 8) break;
            mip_rgba[lvl] = (uint8_t *)malloc((size_t)nw * nh * 4);
            if (!mip_rgba[lvl]) break;
            resample_rgba_mitchell(mip_rgba[lvl - 1], mip_w[lvl - 1], mip_h[lvl - 1], mip_rgba[lvl], nw, nh);
            if (enable_sharpen && lvl == 1) sharpen_rgba_unsharp(mip_rgba[lvl], nw, nh, 0.22f);
            mip_w[lvl] = nw;
            mip_h[lvl] = nh;
            mip_count++;
        }
    }

    uint8_t clut_rgba[256 * 4];
    uint32_t clut_bytes = 0;
    if (fmt == FNVPSP_PSM_T8) {
        build_clut256_median_cut(mip_rgba[0], (size_t)dw * dh, clut_rgba);
        clut_bytes = 1024u;
    }

    uint32_t payload_size = clut_bytes;
    for (int lvl = 0; lvl < mip_count; lvl++) {
        payload_size += (uint32_t)mip_w[lvl] * (uint32_t)mip_h[lvl] * psp_bpp;
    }

    uint8_t *payload = (uint8_t *)calloc(payload_size, 1);
    if (!payload) {
        for (int l = 0; l < mip_count; l++) free(mip_rgba[l]);
        return -1;
    }

    uint32_t off = 0;
    if (clut_bytes > 0) {
        memcpy(payload, clut_rgba, 1024u);
        off += 1024u;
    }
    int do_swizzle = (swizzle && (dw * psp_bpp) >= 16u && dh >= 8u) ? 1 : 0;
    for (int lvl = 0; lvl < mip_count; lvl++) {
        pack_rgba_level(mip_rgba[lvl], mip_w[lvl], mip_h[lvl], fmt, clut_rgba, do_swizzle, payload + off);
        off += (uint32_t)mip_w[lvl] * (uint32_t)mip_h[lvl] * psp_bpp;
        free(mip_rgba[lvl]);
    }

    FnvPspTexHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = FNVPSP_MAGIC_PTEX;
    hdr.version = FNVPSP_FMT_VERSION;
    hdr.width = dw;
    hdr.height = dh;
    hdr.src_width = out_src_w;
    hdr.src_height = out_src_h;
    hdr.format = (uint8_t)fmt;
    hdr.swizzled = (uint8_t)do_swizzle;
    hdr.mip_levels = (uint8_t)mip_count;
    hdr.flags = (has_alpha ? FNVPSP_PTEX_FLAG_ALPHA_CUTOUT : 0u) |
                (is_ui_sprite ? FNVPSP_PTEX_FLAG_UI_SPRITE : 0u) |
                (do_swizzle ? FNVPSP_PTEX_FLAG_SWIZZLED : 0u) |
                (clut_bytes ? FNVPSP_PTEX_FLAG_HAS_CLUT : 0u) |
                (mip_count > 1 ? FNVPSP_PTEX_FLAG_MIPMAPPED : 0u) |
                (is_character ? FNVPSP_PTEX_FLAG_CHARACTER : 0u);
    hdr.data_size = payload_size;
    hdr.src_fourcc = fourcc;

    FILE *ofp = fopen(ptex_path, "wb");
    if (!ofp) { free(payload); return -1; }
    int ok = (fwrite(&hdr, 1, sizeof(hdr), ofp) == sizeof(hdr) &&
              fwrite(payload, 1, payload_size, ofp) == payload_size);
    fclose(ofp);
    free(payload);

    if (!ok) return -1;
    if (out_stats) {
        out_stats->src_w = hdr.src_width;
        out_stats->src_h = hdr.src_height;
        out_stats->dst_w = dw;
        out_stats->dst_h = dh;
        out_stats->dst_bytes = (uint32_t)sizeof(hdr) + payload_size;
        out_stats->fourcc = hdr.src_fourcc;
        out_stats->mip_levels = (uint8_t)mip_count;
        out_stats->dst_format = (uint8_t)fmt;
        out_stats->avg_r = avg_r;
        out_stats->avg_g = avg_g;
        out_stats->avg_b = avg_b;
    }
    return 0;
}

int tex_convert_dds_to_ptex(const char *dds_path,
                            const char *ptex_path,
                            int max_dim,
                            int target_format,
                            int swizzle,
                            int is_ui_sprite,
                            TexConvertStats *out_stats) {
    return tex_convert_dds_to_ptex_ex(dds_path, ptex_path, max_dim, target_format,
                                      swizzle, is_ui_sprite, 0, 1, 1, out_stats);
}

static float sample_vtxt_17x17(const uint8_t weights[289], float qu, float qv) {
    float fx = qu * 16.0f, fy = qv * 16.0f;
    int x0 = (int)floorf(fx);
    int y0 = (int)floorf(fy);
    if (x0 < 0) x0 = 0;
    if (x0 > 15) x0 = 15;
    if (y0 < 0) y0 = 0;
    if (y0 > 15) y0 = 15;
    float tx = fx - (float)x0;
    float ty = fy - (float)y0;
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

typedef struct LandTexCacheEntry {
    char    path[256];
    uint8_t rgba[64 * 64 * 4];
    int     valid;
} LandTexCacheEntry;

static LandTexCacheEntry g_land_tex_cache[32];
static uint32_t          g_land_tex_next = 0;

static const uint8_t *load_land_dds_64(const char *path) {
    if (!path || !path[0]) return NULL;
    for (int i = 0; i < 32; i++) {
        if (g_land_tex_cache[i].valid && strcasecmp(g_land_tex_cache[i].path, path) == 0) {
            return g_land_tex_cache[i].rgba;
        }
    }
    uint8_t *raw = NULL;
    uint32_t sw = 0, sh = 0;
    if (dds_decode_file_to_rgba(path, &raw, &sw, &sh, NULL, NULL) != 0) return NULL;
    uint32_t slot = g_land_tex_next++ & 31u;
    LandTexCacheEntry *e = &g_land_tex_cache[slot];
    snprintf(e->path, sizeof(e->path), "%.255s", path);
    resample_rgba_mitchell(raw, sw, sh, e->rgba, 64, 64);
    free(raw);
    e->valid = 1;
    return e->rgba;
}

int tex_bake_land_tile_ptex_ex(const char *btxt_dds[4],
                               const char *atxt_dds[4][FNV_MAX_LAND_ATXT_LAYERS],
                               const uint8_t *vtxt_alpha[4][FNV_MAX_LAND_ATXT_LAYERS],
                               const int atxt_counts[4],
                               const char *out_ptex_path) {
    if (!out_ptex_path || !out_ptex_path[0]) return -1;
    const uint8_t *base_q[4] = { NULL, NULL, NULL, NULL };
    const uint8_t *ovl_q[4][FNV_MAX_LAND_ATXT_LAYERS];
    memset(ovl_q, 0, sizeof(ovl_q));
    int cnt_q[4] = { 0, 0, 0, 0 };
    int any = 0;
    for (int q = 0; q < 4; q++) {
        if (btxt_dds && btxt_dds[q] && btxt_dds[q][0]) base_q[q] = load_land_dds_64(btxt_dds[q]);
        if (base_q[q]) any = 1;
        int n = atxt_counts ? atxt_counts[q] : 0;
        if (n < 0) n = 0;
        if (n > FNV_MAX_LAND_ATXT_LAYERS) n = FNV_MAX_LAND_ATXT_LAYERS;
        cnt_q[q] = n;
        for (int li = 0; li < n; li++) {
            if (atxt_dds && atxt_dds[q][li] && atxt_dds[q][li][0]) {
                ovl_q[q][li] = load_land_dds_64(atxt_dds[q][li]);
                if (ovl_q[q][li]) any = 1;
            }
        }
    }
    if (!any) return -1;

    uint8_t *mip0 = (uint8_t *)malloc(128u * 128u * 4u);
    uint8_t *mip1 = (uint8_t *)malloc(64u * 64u * 4u);
    uint8_t *mip2 = (uint8_t *)malloc(32u * 32u * 4u);
    if (!mip0 || !mip1 || !mip2) { free(mip0); free(mip1); free(mip2); return -1; }

    /* Quadrant mapping: 0=BL (x<64,y<64), 1=BR (x>=64,y<64), 2=TL (x<64,y>=64), 3=TR (x>=64,y>=64) */
    for (int y = 0; y < 128; y++) {
        int qy = (y >= 64) ? 1 : 0;
        int ly = y & 63;
        float qv = (float)ly / 63.0f;
        for (int x = 0; x < 128; x++) {
            int qx = (x >= 64) ? 1 : 0;
            int lx = x & 63;
            float qu = (float)lx / 63.0f;
            int q = (qy << 1) | qx;
            /* Tile each 64x64 terrain diffuse 2x across quadrant for crisp Mojave ground grain */
            int tx = (lx * 2) & 63;
            int ty = (ly * 2) & 63;
            size_t pidx = (size_t)(ty * 64 + tx) * 4u;
            uint8_t br = 176, bg = 148, bb = 112;
            const uint8_t *bs = base_q[q] ? base_q[q] : (base_q[0] ? base_q[0] : ovl_q[q][0]);
            if (bs) { br = bs[pidx + 0]; bg = bs[pidx + 1]; bb = bs[pidx + 2]; }
            for (int li = 0; li < cnt_q[q]; li++) {
                if (ovl_q[q][li] && vtxt_alpha && vtxt_alpha[q][li]) {
                    float a = sample_vtxt_17x17(vtxt_alpha[q][li], qu, qv);
                    if (a > 0.005f) {
                        br = clamp_u8((int)lrintf((float)br * (1.0f - a) + (float)ovl_q[q][li][pidx + 0] * a));
                        bg = clamp_u8((int)lrintf((float)bg * (1.0f - a) + (float)ovl_q[q][li][pidx + 1] * a));
                        bb = clamp_u8((int)lrintf((float)bb * (1.0f - a) + (float)ovl_q[q][li][pidx + 2] * a));
                    }
                }
            }
            uint8_t *dst = mip0 + ((size_t)y * 128u + (size_t)x) * 4u;
            dst[0] = br; dst[1] = bg; dst[2] = bb; dst[3] = 255;
        }
    }

    resample_rgba_mitchell(mip0, 128, 128, mip1, 64, 64);
    resample_rgba_mitchell(mip1, 64, 64, mip2, 32, 32);

    uint8_t clut[256 * 4];
    build_clut256_median_cut(mip0, 128u * 128u, clut);
    uint32_t pay_sz = 1024u + 128u * 128u + 64u * 64u + 32u * 32u;
    uint8_t *payload = (uint8_t *)calloc(pay_sz, 1);
    if (!payload) { free(mip0); free(mip1); free(mip2); return -1; }
    memcpy(payload, clut, 1024u);
    pack_rgba_level(mip0, 128, 128, FNVPSP_PSM_T8, clut, 1, payload + 1024u);
    pack_rgba_level(mip1, 64, 64, FNVPSP_PSM_T8, clut, 1, payload + 1024u + 16384u);
    pack_rgba_level(mip2, 32, 32, FNVPSP_PSM_T8, clut, 1, payload + 1024u + 16384u + 4096u);
    free(mip0); free(mip1); free(mip2);

    FnvPspTexHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = FNVPSP_MAGIC_PTEX;
    hdr.version = FNVPSP_FMT_VERSION;
    hdr.width = 128; hdr.height = 128;
    hdr.src_width = 128; hdr.src_height = 128;
    hdr.format = FNVPSP_PSM_T8;
    hdr.swizzled = 1;
    hdr.mip_levels = 3;
    hdr.flags = FNVPSP_PTEX_FLAG_SWIZZLED | FNVPSP_PTEX_FLAG_HAS_CLUT | FNVPSP_PTEX_FLAG_MIPMAPPED;
    hdr.data_size = pay_sz;

    FILE *ofp = fopen(out_ptex_path, "wb");
    if (!ofp) { free(payload); return -1; }
    int ok = (fwrite(&hdr, 1, sizeof(hdr), ofp) == sizeof(hdr) &&
              fwrite(payload, 1, pay_sz, ofp) == pay_sz);
    if (fclose(ofp) != 0) ok = 0;
    free(payload);
    return ok ? 0 : -1;
}

int tex_bake_land_tile_ptex(const char *btxt_dds[4],
                            const char *atxt_dds[4],
                            const uint8_t *vtxt_alpha[4],
                            const char *out_ptex_path) {
    const char *atxt_ex[4][FNV_MAX_LAND_ATXT_LAYERS];
    const uint8_t *vtxt_ex[4][FNV_MAX_LAND_ATXT_LAYERS];
    int counts[4] = { 0, 0, 0, 0 };
    memset(atxt_ex, 0, sizeof(atxt_ex));
    memset(vtxt_ex, 0, sizeof(vtxt_ex));
    for (int q = 0; q < 4; q++) {
        if (atxt_dds && atxt_dds[q] && atxt_dds[q][0]) {
            atxt_ex[q][0] = atxt_dds[q];
            vtxt_ex[q][0] = vtxt_alpha ? vtxt_alpha[q] : NULL;
            counts[q] = 1;
        }
    }
    return tex_bake_land_tile_ptex_ex(btxt_dds, atxt_ex, vtxt_ex, counts, out_ptex_path);
}
