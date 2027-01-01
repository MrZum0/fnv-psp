#define _POSIX_C_SOURCE 200809L
#include "../psp_engine/src/engine_types.h"
#include "../pipeline_core/pipeline.h"

#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define test_mkdir(p) _mkdir(p)
#define test_strcasecmp _stricmp
#else
#include <strings.h>
#define test_mkdir(p) mkdir((p), 0755)
#define test_strcasecmp strcasecmp
#endif

static const DlcDescriptor kTestDlcs[] = {
    { "FalloutNV.esm",         "Base", 22380, FNVPSP_DLC_BASE,         1 },
    { "DeadMoney.esm",         "DM",   72730, FNVPSP_DLC_DEADMONEY,    1 },
    { "HonestHearts.esm",      "HH",   72740, FNVPSP_DLC_HONESTHEARTS, 1 },
    { "OldWorldBlues.esm",     "OWB",  72750, FNVPSP_DLC_OWB,          1 },
    { "LonesomeRoad.esm",      "LR",   72760, FNVPSP_DLC_LONESOMEROAD, 1 },
    { "GunRunnersArsenal.esm", "GRA",  72840, FNVPSP_DLC_GRA,          1 },
};
const DlcDescriptor *fnv_get_dlc_table(size_t *out_count) {
    if (out_count) *out_count = sizeof(kTestDlcs) / sizeof(kTestDlcs[0]);
    return kTestDlcs;
}
void fnv_emit_log(const char *fmt, ...) { (void)fmt; }
uint64_t fs_file_size(const char *path) {
    struct stat st;
    return (path && stat(path, &st) == 0) ? (uint64_t)st.st_size : 0u;
}
int fs_mkdir_p(const char *path) {
    char tmp[2048];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *q = tmp; *q; q++) if (*q == '\\') *q = '/';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            if (p == tmp + 2 && tmp[1] == ':') continue;
            *p = '\0';
            if (test_mkdir(tmp) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    return (test_mkdir(tmp) != 0 && errno != EEXIST) ? -1 : 0;
}
int fs_str_ends_with_ci(const char *s, const char *suffix) {
    size_t sl = strlen(s), su = strlen(suffix);
    return (sl >= su && test_strcasecmp(s + sl - su, suffix) == 0) ? 1 : 0;
}

typedef struct Buf { uint8_t *d; size_t n, c; } Buf;
static void bw(Buf *b, const void *p, size_t n) {
    if (b->n + n > b->c) {
        size_t nc = b->c ? b->c * 2u : 1024u;
        while (nc < b->n + n) nc *= 2u;
        b->d = (uint8_t *)realloc(b->d, nc);
        b->c = nc;
    }
    memcpy(b->d + b->n, p, n);
    b->n += n;
}
static void bu16(Buf *b, uint16_t v) { uint8_t t[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; bw(b, t, 2); }
static void bu32(Buf *b, uint32_t v) {
    uint8_t t[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    bw(b, t, 4);
}
static void bf32(Buf *b, float f) { uint32_t u; memcpy(&u, &f, 4); bu32(b, u); }
static void bsub(Buf *b, const char tag[4], const void *p, uint16_t n) { bw(b, tag, 4); bu16(b, n); bw(b, p, n); }
static void bsubstr(Buf *b, const char tag[4], const char *s) { bsub(b, tag, s, (uint16_t)(strlen(s) + 1u)); }
static void brec(Buf *b, const char tag[4], uint32_t fid, uint32_t flags, const Buf *sub) {
    bw(b, tag, 4); bu32(b, (uint32_t)sub->n); bu32(b, flags); bu32(b, fid); bu32(b, 0); bu32(b, 0);
    if (sub->n) bw(b, sub->d, sub->n);
}
static void bgrup(Buf *b, uint32_t label, int32_t gtype, const Buf *inner) {
    bw(b, "GRUP", 4); bu32(b, (uint32_t)(24u + inner->n)); bu32(b, label); bu32(b, (uint32_t)gtype);
    bu32(b, 0); bu32(b, 0);
    if (inner->n) bw(b, inner->d, inner->n);
}

static void write_solid_bgra_dds(const char *path, uint32_t w, uint32_t h,
                                 uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint8_t hdr[128];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "DDS ", 4);
    uint32_t dwSize = 124, dwFlags = 0x1007u, dwPitch = w * 4u, pfSize = 32, pfFlags = 0x41u, bpp = 32;
    uint32_t rm = 0x00FF0000u, gm = 0x0000FF00u, bm = 0x000000FFu, am = 0xFF000000u;
    memcpy(hdr + 4, &dwSize, 4);
    memcpy(hdr + 8, &dwFlags, 4);
    memcpy(hdr + 12, &h, 4);
    memcpy(hdr + 16, &w, 4);
    memcpy(hdr + 20, &dwPitch, 4);
    memcpy(hdr + 76, &pfSize, 4);
    memcpy(hdr + 80, &pfFlags, 4);
    memcpy(hdr + 88, &bpp, 4);
    memcpy(hdr + 92, &rm, 4);
    memcpy(hdr + 96, &gm, 4);
    memcpy(hdr + 100, &bm, 4);
    memcpy(hdr + 104, &am, 4);
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
    uint8_t px[4] = { b, g, r, a };
    for (uint32_t i = 0; i < w * h; i++) {
        assert(fwrite(px, 1, 4, fp) == 4);
    }
    fclose(fp);
}

static void write_corner_bgra_dds(const char *path, uint32_t w, uint32_t h) {
    uint8_t hdr[128];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "DDS ", 4);
    uint32_t dwSize = 124, dwFlags = 0x1007u, dwPitch = w * 4u, pfSize = 32, pfFlags = 0x41u, bpp = 32;
    uint32_t rm = 0x00FF0000u, gm = 0x0000FF00u, bm = 0x000000FFu, am = 0xFF000000u;
    memcpy(hdr + 4, &dwSize, 4);
    memcpy(hdr + 8, &dwFlags, 4);
    memcpy(hdr + 12, &h, 4);
    memcpy(hdr + 16, &w, 4);
    memcpy(hdr + 20, &dwPitch, 4);
    memcpy(hdr + 76, &pfSize, 4);
    memcpy(hdr + 80, &pfFlags, 4);
    memcpy(hdr + 88, &bpp, 4);
    memcpy(hdr + 92, &rm, 4);
    memcpy(hdr + 96, &gm, 4);
    memcpy(hdr + 100, &bm, 4);
    memcpy(hdr + 104, &am, 4);
    uint8_t *pix = (uint8_t *)calloc((size_t)w * h, 4);
    assert(pix != NULL);
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint8_t *p = pix + ((size_t)y * w + x) * 4u;
            if (x < 16 && y < 16) { p[0] = 255; p[1] = 0; p[2] = 0; p[3] = 255; } /* blue */
            else if (x >= w - 24 && y >= h - 24) { p[0] = 0; p[1] = 0; p[2] = 255; p[3] = 255; } /* red */
            else { p[0] = 80; p[1] = 80; p[2] = 80; p[3] = 255; }
        }
    }
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
    assert(fwrite(pix, 4, (size_t)w * h, fp) == (size_t)w * h);
    fclose(fp);
    free(pix);
}

static void write_asymmetric_pmdl(const char *path, float x0, float x1, float y0, float y1,
                                  float z0, float z1, uint32_t extra_flags) {
    FnvPspModelHeader mh;
    memset(&mh, 0, sizeof(mh));
    mh.magic = FNVPSP_MAGIC_PMDL;
    mh.version = FNVPSP_FMT_VERSION;
    mh.vertex_count = 4;
    mh.index_count = 6;
    mh.bounds_min[0] = x0; mh.bounds_min[1] = y0; mh.bounds_min[2] = z0;
    mh.bounds_max[0] = x1; mh.bounds_max[1] = y1; mh.bounds_max[2] = z1;
    mh.flags = FNVPSP_PMDL_FLAG_NORMALS | FNVPSP_PMDL_FLAG_UVS | FNVPSP_PMDL_FLAG_COLORS | extra_flags;
    FnvPspVertex v[4];
    memset(v, 0, sizeof(v));
    v[0].x = x0; v[0].y = y0; v[0].z = z0; v[0].color = 0xFFFFFFFFu;
    v[1].x = x1; v[1].y = y0; v[1].z = z1; v[1].color = 0xFFFFFFFFu;
    v[2].x = x1; v[2].y = y1; v[2].z = z1; v[2].color = 0xFFFFFFFFu;
    v[3].x = x0; v[3].y = y1; v[3].z = z0; v[3].color = 0xFFFFFFFFu;
    uint16_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(&mh, 1, sizeof(mh), fp) == sizeof(mh));
    assert(fwrite(v, sizeof(FnvPspVertex), 4, fp) == 4);
    assert(fwrite(idx, sizeof(uint16_t), 6, fp) == 6);
    fclose(fp);
}

static void write_dummy_ptex(const char *path) {
    FnvPspTexHeader th;
    memset(&th, 0, sizeof(th));
    th.magic = FNVPSP_MAGIC_PTEX;
    th.version = FNVPSP_FMT_VERSION;
    th.width = 16; th.height = 16; th.src_width = 16; th.src_height = 16;
    th.format = FNVPSP_PSM_5650; th.mip_levels = 1; th.data_size = 16u * 16u * 2u;
    uint8_t px[16 * 16 * 2];
    memset(px, 0x7Fu, sizeof(px));
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(&th, 1, sizeof(th), fp) == sizeof(th));
    assert(fwrite(px, 1, sizeof(px), fp) == sizeof(px));
    fclose(fp);
}

/* C3: Non-POT UI sprites must pad into top-left [0..fit_w, 0..fit_h], NEVER stretch-then-crop */
static void test_c3_nonpot_ui_sprite_no_crop(void) {
    assert(system("rm -rf /tmp/fnv22_rev_c3 && mkdir -p /tmp/fnv22_rev_c3") == 0);
    const char *dds480 = "/tmp/fnv22_rev_c3/load480.dds";
    const char *ptex480 = "/tmp/fnv22_rev_c3/load480.ptex";
    write_corner_bgra_dds(dds480, 480, 272);
    assert(tex_convert_dds_to_ptex_ex(dds480, ptex480, 512, FNVPSP_PSM_8888, 0, 1, 0, 0, 0, NULL) == 0);

    FILE *fp = fopen(ptex480, "rb");
    assert(fp != NULL);
    FnvPspTexHeader hdr;
    assert(fread(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
    assert(hdr.width == 512 && hdr.height == 512);
    assert(hdr.src_width == 480 && hdr.src_height == 272);
    uint8_t *px = (uint8_t *)malloc(hdr.data_size);
    assert(px != NULL);
    assert(fread(px, 1, hdr.data_size, fp) == hdr.data_size);
    fclose(fp);

    int u1 = 0, v1 = 0;
    ui_calc_sprite_uv(hdr.src_width, hdr.src_height, hdr.width, hdr.height, &u1, &v1);
    assert(u1 == 480 && v1 == 272);

    /* Bottom-right corner of 480x272 image (470, 262) MUST be bright red inside [0..u1, 0..v1] */
    const uint8_t *br = px + ((size_t)262 * 512u + 470u) * 4u;
    assert(br[0] > 220 && br[1] < 30 && br[2] < 30 && br[3] > 240);
    /* Padding area outside [0..480, 0..272] MUST be transparent */
    const uint8_t *pad = px + ((size_t)400 * 512u + 495u) * 4u;
    assert(pad[3] == 0);
    free(px);

    /* Oversized non-POT 1024x576 scaled proportionally to max_dim=512 -> fit 512x288 in 512x512 */
    const char *dds1024 = "/tmp/fnv22_rev_c3/load1024.dds";
    const char *ptex1024 = "/tmp/fnv22_rev_c3/load1024.ptex";
    write_corner_bgra_dds(dds1024, 1024, 576);
    assert(tex_convert_dds_to_ptex_ex(dds1024, ptex1024, 512, FNVPSP_PSM_8888, 0, 1, 0, 0, 0, NULL) == 0);
    fp = fopen(ptex1024, "rb");
    assert(fp != NULL);
    assert(fread(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
    assert(hdr.width == 512 && hdr.height == 512);
    assert(hdr.src_width == 512 && hdr.src_height == 288);
    px = (uint8_t *)malloc(hdr.data_size);
    assert(px != NULL);
    assert(fread(px, 1, hdr.data_size, fp) == hdr.data_size);
    fclose(fp);
    const uint8_t *br2 = px + ((size_t)284 * 512u + 506u) * 4u;
    assert(br2[0] > 200 && br2[2] < 40);
    const uint8_t *pad2 = px + ((size_t)420 * 512u + 256u) * 4u;
    assert(pad2[3] == 0);
    free(px);
    printf("[PASS] C3 non-POT UI sprite pad/UV contract\n");
}

/* C4: Multi-submesh character sanitization must preserve valid submesh index ranges */
static void test_c4_multimat_char_submesh_compaction(void) {
    assert(system("rm -rf /tmp/fnv22_rev_c4 && mkdir -p /tmp/fnv22_rev_c4/meshes/armor/vault21") == 0);
    const char *p = "/tmp/fnv22_rev_c4/meshes/armor/vault21/outfitm.pmdl";

    /* 4 rings x 8 verts = 32 main body verts (y=0..108) + 4 disconnected below-boot shard verts (y=-25..-18) */
    FnvPspVertex v[36];
    memset(v, 0, sizeof(v));
    const float ys[4] = { 0.0f, 36.0f, 72.0f, 108.0f };
    const float rads[4] = { 12.0f, 13.0f, 17.0f, 15.0f };
    for (int r = 0; r < 4; r++) {
        for (int k = 0; k < 8; k++) {
            float a = (float)k * (6.2831853f / 8.0f);
            FnvPspVertex *vp = &v[r * 8 + k];
            vp->x = cosf(a) * rads[r];
            vp->y = ys[r];
            vp->z = sinf(a) * rads[r] * 0.72f;
            vp->color = 0xFFFFFFFFu;
        }
    }
    /* Disconnected stray shard below boot soles (triggers Layer 1 & Layer 2a compaction!) */
    v[32].x = -2.0f; v[32].y = -24.0f; v[32].z = -2.0f; v[32].color = 0xFFFFFFFFu;
    v[33].x =  2.0f; v[33].y = -24.0f; v[33].z = -2.0f; v[33].color = 0xFFFFFFFFu;
    v[34].x =  2.0f; v[34].y = -18.0f; v[34].z =  2.0f; v[34].color = 0xFFFFFFFFu;
    v[35].x = -2.0f; v[35].y = -18.0f; v[35].z =  2.0f; v[35].color = 0xFFFFFFFFu;

    /* Submesh 0: 2 shard tris (6 idx) + ring 0..1 (48 idx) = 54 idx
     * Submesh 1: ring 1..2 (48 idx)
     * Submesh 2: ring 2..3 (48 idx) */
    uint16_t idx[150];
    int n = 0;
    /* Stray shard tris in submesh 0 */
    idx[n++] = 32; idx[n++] = 33; idx[n++] = 34;
    idx[n++] = 32; idx[n++] = 34; idx[n++] = 35;
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < 8; k++) {
            uint16_t a = (uint16_t)(r * 8 + k);
            uint16_t b = (uint16_t)(r * 8 + ((k + 1) & 7));
            uint16_t c = (uint16_t)((r + 1) * 8 + k);
            uint16_t d = (uint16_t)((r + 1) * 8 + ((k + 1) & 7));
            idx[n++] = a; idx[n++] = b; idx[n++] = d;
            idx[n++] = a; idx[n++] = d; idx[n++] = c;
        }
    }
    assert(n == 150);

    FnvPspSubmesh subs[3];
    memset(subs, 0, sizeof(subs));
    subs[0].first_idx = 0;   subs[0].idx_count = 54; snprintf(subs[0].texture_name, sizeof(subs[0].texture_name), "textures/armor/vault21_boots.ptex");
    subs[1].first_idx = 54;  subs[1].idx_count = 48; snprintf(subs[1].texture_name, sizeof(subs[1].texture_name), "textures/armor/vault21_torso.ptex");
    subs[2].first_idx = 102; subs[2].idx_count = 48; snprintf(subs[2].texture_name, sizeof(subs[2].texture_name), "textures/armor/vault21_arms.ptex");

    FnvPspModelHeader mh;
    memset(&mh, 0, sizeof(mh));
    mh.magic = FNVPSP_MAGIC_PMDL;
    mh.version = FNVPSP_FMT_VERSION;
    mh.vertex_count = 36;
    mh.index_count = 150;
    mh.flags = FNVPSP_PMDL_FLAG_NORMALS | FNVPSP_PMDL_FLAG_UVS | FNVPSP_PMDL_FLAG_COLORS |
               FNVPSP_PMDL_FLAG_CHARACTER | FNVPSP_PMDL_FLAG_MULTIMAT;
    uint32_t sc = 3;
    FILE *fp = fopen(p, "wb");
    assert(fp != NULL);
    assert(fwrite(&mh, 1, sizeof(mh), fp) == sizeof(mh));
    assert(fwrite(v, sizeof(FnvPspVertex), 36, fp) == 36);
    assert(fwrite(idx, sizeof(uint16_t), 150, fp) == 150);
    assert(fwrite(&sc, sizeof(uint32_t), 1, fp) == 1);
    assert(fwrite(subs, sizeof(FnvPspSubmesh), 3, fp) == 3);
    fclose(fp);

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "/tmp/fnv22_rev_c4");
    int slot = assets_load_pmdl_cached(&s, "meshes/armor/vault21/outfitm.pmdl");
    assert(slot >= 0);
    const LoadedModel *m = &s.models[slot];
    assert(m->submesh_count == 3);
    /* Shard (6 indices) MUST have been pruned, leaving 144 indices */
    assert(m->hdr.index_count == 144u);
    /* ALL 3 submeshes must stay strictly in-bounds and contiguous! */
    uint32_t sum_idx = 0;
    for (int si = 0; si < 3; si++) {
        assert(m->submeshes[si].idx_count == 48u);
        assert(m->submeshes[si].first_idx == sum_idx);
        assert(m->submeshes[si].first_idx + m->submeshes[si].idx_count <= m->hdr.index_count);
        sum_idx += m->submeshes[si].idx_count;
    }
    assert(sum_idx == m->hdr.index_count);
    engine_free_assets(&s);
    printf("[PASS] C4 multi-submesh character sanitization preserves submeshes\n");
}

/* C1 + C2 + I1 + I4 + I8: End-to-end retail boot, flagship interior, XTEL exterior return,
 * un-centered OBB collider, player-cell-first streaming & >96 refs, metric PMRK markers */
static void test_c1_c2_i1_i4_i8_world_e2e(void) {
    const char *dir = "/tmp/fnv22_rev_world";
    assert(system("rm -rf /tmp/fnv22_rev_world && mkdir -p /tmp/fnv22_rev_world/meshes/architecture/goodsprings "
                  "/tmp/fnv22_rev_world/meshes/furniture /tmp/fnv22_rev_world/land_tiles") == 0);

    char p[512];
    snprintf(p, sizeof(p), "%s/meshes/architecture/goodsprings/gs_house_int_room01.pmdl", dir);
    write_asymmetric_pmdl(p, -700.0f, 700.0f, 0.0f, 420.0f, -700.0f, 700.0f, FNVPSP_PMDL_FLAG_INTERIOR_SHELL);
    /* Un-centered asymmetric counter: x in [0..140] (0..2m), y in [0..70] (0..1m), z in [0..70] (0..1m) */
    snprintf(p, sizeof(p), "%s/meshes/furniture/asym_counter.pmdl", dir);
    write_asymmetric_pmdl(p, 0.0f, 140.0f, 0.0f, 70.0f, 0.0f, 70.0f, 0u);
    /* Baked land tile for WastelandNV (0x000DA726) cell (0, 0) */
    snprintf(p, sizeof(p), "%s/land_tiles/land_000da726_0_0.ptex", dir);
    write_dummy_ptex(p);

    Buf esm = {0}, sb = {0};
    bu32(&sb, 0); brec(&esm, "TES4", 0, 0, &sb); sb.n = 0;

    bsubstr(&sb, "MODL", "architecture\\goodsprings\\gs_house_int_room01.nif");
    brec(&esm, "STAT", 0x00400001u, 0, &sb); sb.n = 0;
    bsubstr(&sb, "FULL", "Asymmetric Counter");
    bsubstr(&sb, "MODL", "furniture\\asym_counter.nif");
    brec(&esm, "FURN", 0x00400002u, 0, &sb); sb.n = 0;
    bsubstr(&sb, "FULL", "Goodsprings Door");
    brec(&esm, "DOOR", 0x00400005u, 0, &sb); sb.n = 0;

    /* Flagship Interior: Doc Mitchell's House (0x00104C1C) */
    {
        uint8_t cf = 1;
        bsubstr(&sb, "EDID", "GSDoctorInterior");
        bsubstr(&sb, "FULL", "Doc Mitchell's House");
        bsub(&sb, "DATA", &cf, 1);
        brec(&esm, "CELL", 0x00104C1Cu, 0, &sb); sb.n = 0;
        Buf k = {0};
        /* Shell */
        {
            uint32_t base = 0x00400001u; bsub(&sb, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&sb, "DATA", d.d, (uint16_t)d.n); free(d.d);
            brec(&k, "REFR", 0x00510001u, 0, &sb); sb.n = 0;
        }
        /* Asymmetric Counter at origin (0,0,0) -> occupies [0..2m, 0..1m] */
        {
            uint32_t base = 0x00400002u; bsub(&sb, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&sb, "DATA", d.d, (uint16_t)d.n); free(d.d);
            brec(&k, "REFR", 0x00510002u, 0, &sb); sb.n = 0;
        }
        /* Exterior return XTEL door #1 (ref 0x00510010) -> exterior cell 0x00600000 at (700, -1400, 0) = (10m, 0m, +20m) */
        {
            uint32_t base = 0x00400005u; bsub(&sb, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, 350.0f); bf32(&d, 0.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&sb, "DATA", d.d, (uint16_t)d.n); free(d.d);
            Buf xt = {0}; bu32(&xt, 0x00610001u); bf32(&xt, 700.0f); bf32(&xt, -1400.0f); bf32(&xt, 0.0f); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 0.5f);
            bsub(&sb, "XTEL", xt.d, (uint16_t)xt.n); free(xt.d);
            brec(&k, "REFR", 0x00510010u, 0, &sb); sb.n = 0;
        }
        /* Second exterior return XTEL door #2 (ref 0x00510011) to SAME cell 0x00600000 at DIFFERENT arrival (1400, -700, 0) */
        {
            uint32_t base = 0x00400005u; bsub(&sb, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, -350.0f); bf32(&d, 0.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&sb, "DATA", d.d, (uint16_t)d.n); free(d.d);
            Buf xt = {0}; bu32(&xt, 0x00610001u); bf32(&xt, 1400.0f); bf32(&xt, -700.0f); bf32(&xt, 0.0f); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 1.0f);
            bsub(&sb, "XTEL", xt.d, (uint16_t)xt.n); free(xt.d);
            brec(&k, "REFR", 0x00510011u, 0, &sb); sb.n = 0;
        }
        bgrup(&esm, 0x00104C1Cu, 6, &k); free(k.d);
    }

    /* WastelandNV (0x000DA726) with cell (0,0) having 130 refs + diagonal (-1,-1) having 440 refs + XMRK map marker */
    {
        bsubstr(&sb, "FULL", "Mojave Wasteland");
        brec(&esm, "WRLD", 0x000DA726u, 0, &sb); sb.n = 0;
        Buf wk = {0};

        /* Diagonal cell (-1, -1) with 440 props */
        {
            uint8_t cf = 0; int32_t xclc[2] = { -1, -1 };
            bsub(&sb, "XCLC", xclc, 8); bsub(&sb, "DATA", &cf, 1);
            brec(&wk, "CELL", 0x00600099u, 0, &sb); sb.n = 0;
            Buf ck = {0};
            for (int i = 0; i < 440; i++) {
                uint32_t base = 0x00400002u; bsub(&sb, "NAME", &base, 4);
                Buf d = {0}; bf32(&d, -2000.0f + (float)(i % 20) * 50.0f); bf32(&d, -2000.0f + (float)(i / 20) * 50.0f);
                bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
                bsub(&sb, "DATA", d.d, (uint16_t)d.n); free(d.d);
                brec(&ck, "REFR", 0x00690000u + (uint32_t)i, 0, &sb); sb.n = 0;
            }
            bgrup(&wk, 0x00600099u, 6, &ck); free(ck.d);
        }

        /* Player cell (0, 0) with exterior door target + 130 props + XMRK marker at (-81920, -45056, 0) */
        {
            uint8_t cf = 0; int32_t xclc[2] = { 0, 0 };
            bsubstr(&sb, "FULL", "Goodsprings");
            bsub(&sb, "XCLC", xclc, 8); bsub(&sb, "DATA", &cf, 1);
            brec(&wk, "CELL", 0x00600000u, 0, &sb); sb.n = 0;
            Buf ck = {0};
            /* Exterior door target ref 0x00610001 */
            {
                uint32_t base = 0x00400005u; bsub(&sb, "NAME", &base, 4);
                Buf d = {0}; bf32(&d, 700.0f); bf32(&d, -1400.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
                bsub(&sb, "DATA", d.d, (uint16_t)d.n); free(d.d);
                brec(&ck, "REFR", 0x00610001u, 0, &sb); sb.n = 0;
            }
            for (int i = 0; i < 130; i++) {
                uint32_t base = 0x00400002u; bsub(&sb, "NAME", &base, 4);
                Buf d = {0}; bf32(&d, 200.0f + (float)(i % 15) * 40.0f); bf32(&d, 200.0f + (float)(i / 15) * 40.0f);
                bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
                bsub(&sb, "DATA", d.d, (uint16_t)d.n); free(d.d);
                brec(&ck, "REFR", 0x00620000u + (uint32_t)i, 0, &sb); sb.n = 0;
            }
            /* XMRK map marker at Gamebryo (-81920, -45056, 0) -> true metric (-1170.29m, +643.66m) */
            {
                uint32_t base = 0x00000010u; bsub(&sb, "NAME", &base, 4);
                bsub(&sb, "XMRK", "", 0);
                bsubstr(&sb, "FULL", "Goodsprings Marker Test");
                uint16_t tn = 1; bsub(&sb, "TNAM", &tn, 2);
                Buf d = {0}; bf32(&d, -81920.0f); bf32(&d, -45056.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
                bsub(&sb, "DATA", d.d, (uint16_t)d.n); free(d.d);
                brec(&ck, "REFR", 0x00630001u, 0, &sb); sb.n = 0;
            }
            bgrup(&wk, 0x00600000u, 6, &ck); free(ck.d);
        }
        bgrup(&esm, 0x000DA726u, 1, &wk); free(wk.d);
    }

    char esm_p[512];
    snprintf(esm_p, sizeof(esm_p), "%s/FalloutNV.esm", dir);
    FILE *fe = fopen(esm_p, "wb");
    assert(fe != NULL);
    assert(fwrite(esm.d, 1, esm.n, fe) == esm.n);
    fclose(fe);
    free(esm.d);

    const char *esms[1] = { esm_p };
    PipelineStats st;
    memset(&st, 0, sizeof(st));
    assert(esm_build_index_ex(esms, 1, dir, dir, &st) == 0);

    /* Boot cleanly via engine_init_defaults + engine_load_data_assets (NO manual active_world_form_id!) */
    EngineState s;
    engine_init_defaults(&s);
    assert(engine_load_data_assets(&s, dir) == 0);

    /* C1: Starting flagship interior Doc Mitchell's House MUST load retail cell_refs.pref (no procedural box!) */
    assert(s.retail_interior_loaded == 1);
    assert(gfx_should_draw_interior_room_shell(&s) == 0);

    /* I1: Asymmetric counter at [0..2m, 0..1m] MUST block (1.5, 0, 0.5) and NOT block (-0.8, 0, 0.5) */
    int cidx = -1;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].ref_form_id == 0x00510002u) { cidx = i; break; }
    }
    assert(cidx >= 0);
    Vec3 p_in = { 1.5f, 0.0f, 0.5f };
    physics_resolve_actor_props_obb(&p_in, 0.45f, &s.props[cidx], 1);
    assert(fabsf(p_in.x - 1.5f) > 0.05f || fabsf(p_in.z - 0.5f) > 0.05f);
    Vec3 p_out = { -0.8f, 0.0f, 0.5f };
    physics_resolve_actor_props_obb(&p_out, 0.45f, &s.props[cidx], 1);
    assert(fabsf(p_out.x - (-0.8f)) < 1e-4f && fabsf(p_out.z - 0.5f) < 1e-4f);

    /* C2: Both exterior return doors matched by exact src_ref_form_id with dest_world_id == 0x000DA726 */
    int d1 = -1, d2 = -1;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].ref_form_id == 0x00510010u) d1 = i;
        if (s.props[i].ref_form_id == 0x00510011u) d2 = i;
    }
    assert(d1 >= 0 && d2 >= 0);
    assert(s.props[d1].dest_is_interior == 0 && s.props[d1].dest_world_id == 0x000DA726u);
    assert(s.props[d2].dest_is_interior == 0 && s.props[d2].dest_world_id == 0x000DA726u);
    assert(fabsf(s.props[d1].dest_pos.x - 10.0f) < 0.05f && fabsf(s.props[d1].dest_pos.z - 20.0f) < 0.05f);
    assert(fabsf(s.props[d2].dest_pos.x - 20.0f) < 0.05f && fabsf(s.props[d2].dest_pos.z - 10.0f) < 0.05f);

    /* Interact with exterior return door #1 directly (empty cell_stack!) */
    s.player_pos = s.props[d1].pos;
    assert(engine_try_interact(&s) == 1);
    assert(s.in_interior == 0);
    assert(s.active_world_form_id == 0x000DA726u);
    assert(fabsf(s.player_pos.x - 10.0f) < 0.05f && fabsf(s.player_pos.z - 20.0f) < 0.05f);

    /* I4: Streaming exterior at (10, 0, -10) [cell (0,0)] MUST spawn ALL 130 player-cell props before (-1,-1) */
    s.player_pos = (Vec3){ 10.0f, 0.0f, -10.0f };
    world_stream_exterior_ring(&s, 1);
    assert(s.land_tile_slots[4] >= 0); /* center (0,0) baked tile loaded */
    int c00_count = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].ref_form_id >= 0x00620000u && s.props[i].ref_form_id < 0x00620082u) c00_count++;
    }
    assert(c00_count == 130);

    /* I8: world_markers.pmrk true Gamebryo metric projection (-81920/70 = -1170.29m) */
    int found_mk = 0;
    for (int i = 0; i < s.travel_cell_count; i++) {
        if (strcmp(s.travel_cells[i].name, "Goodsprings Marker Test") == 0) {
            found_mk = 1;
            assert(fabsf(s.travel_cells[i].world_x - (-81920.0f * FNV_GB_UNIT_SCALE)) < 1.0f);
            assert(fabsf(s.travel_cells[i].world_z - ( 45056.0f * FNV_GB_UNIT_SCALE)) < 1.0f);
        }
    }
    assert(found_mk == 1);

    /* C1: engine_load_zone(ZONE_GOODSPRINGS) sets active_world_form_id == 0x000DA726 */
    engine_load_zone(&s, ZONE_GOODSPRINGS);
    assert(s.active_world_form_id == 0x000DA726u);

    /* I8 + I9 + I10: headgear scale, species creature heights, HUD corner atlas guard, loading frame count */
    float sc_glasses = gfx_calc_headgear_scale(4.2f);
    assert(fabsf(sc_glasses * 4.2f - 0.06f) < 0.005f); /* Glasses stay ~6cm tall, NOT inflated to 24cm! */
    float sc_helmet = gfx_calc_headgear_scale(18.0f);
    assert(fabsf(sc_helmet * 18.0f - (18.0f * FNV_GB_UNIT_SCALE)) < 0.005f);

    float h_gecko = gfx_calc_actor_target_height("YOUNG GECKO", 0, 1);
    float h_dc    = gfx_calc_actor_target_height("ALPHA DEATHCLAW", 0, 1);
    assert(h_gecko < 1.0f && h_dc > 2.3f && (h_dc - h_gecko) > 1.4f);

    UiSpriteSlot atlas_hud  = { 1, 512, 512, 512, 512 };
    UiSpriteSlot full_hud   = { 1, 480, 272, 512, 512 };
    UiSpriteSlot corner_hud = { 1, 140, 40,  256, 64  };
    assert(ui_slot_fits_hud_corner(&atlas_hud) == 0);
    assert(ui_slot_fits_hud_corner(&full_hud) == 0);
    assert(ui_slot_fits_hud_corner(&corner_hud) == 1);

    uint32_t lf_before = engine_gfx_get_loading_frame_count();
    world_enter_cell_xtel(&s, 0x00104C1Cu, 0u, (Vec3){ 0, 0, 0 }, 0.0f, 1, "Doc Mitchell's House");
    assert(engine_gfx_get_loading_frame_count() > lf_before);

    engine_free_assets(&s);
    printf("[PASS] C1/C2/I1/I4/I8/I9/I10 end-to-end retail world, XTEL, OBB, streaming, markers, scaling & HUD\n");
}

/* C6: mojave_land.plnd > 4096 cells must load cleanly (up to 16384) */
static void test_c6_plnd_over_4096(void) {
    const char *dir = "/tmp/fnv22_rev_c6";
    assert(system("rm -rf /tmp/fnv22_rev_c6 && mkdir -p /tmp/fnv22_rev_c6") == 0);
    char p[512];
    snprintf(p, sizeof(p), "%s/mojave_land.plnd", dir);
    FILE *fp = fopen(p, "wb");
    assert(fp != NULL);
    FnvPspPlndHeader lh = { FNVPSP_MAGIC_PLND, FNVPSP_FMT_VERSION, 4200u, 0u };
    assert(fwrite(&lh, 1, sizeof(lh), fp) == sizeof(lh));
    FnvPspLandCell cell;
    memset(&cell, 0, sizeof(cell));
    cell.world_form_id = 0x000DA726u;
    cell.base_height_m = 12.0f;
    cell.scale_m = 0.05f;
    for (uint32_t i = 0; i < 4200u; i++) {
        cell.grid_x = (int16_t)((int)(i % 80u) - 40);
        cell.grid_y = (int16_t)((int)(i / 80u) - 26);
        assert(fwrite(&cell, 1, sizeof(cell), fp) == sizeof(cell));
    }
    fclose(fp);

    EngineState s;
    engine_init_defaults(&s);
    engine_load_data_assets(&s, dir);
    assert(s.land_cell_count == 4200u);
    engine_free_assets(&s);
    printf("[PASS] C6 mojave_land.plnd loads 4200 (>4096) cells\n");
}

/* C5: video_catalog.txt 3-token parsing + New Game cutscene trigger */
static void test_c5_video_catalog_and_trigger(void) {
    const char *dir = "/tmp/fnv22_rev_c5";
    assert(system("rm -rf /tmp/fnv22_rev_c5 && mkdir -p /tmp/fnv22_rev_c5/video") == 0);
    char p[512];
    snprintf(p, sizeof(p), "%s/video/fnvintro.mps", dir);
    FILE *f1 = fopen(p, "wb"); assert(f1 != NULL); assert(fwrite("MPS", 1, 3, f1) == 3); fclose(f1);
    snprintf(p, sizeof(p), "%s/video/fnvintro.mp3", dir);
    FILE *f2 = fopen(p, "wb"); assert(f2 != NULL); assert(fwrite("ID3", 1, 3, f2) == 3); fclose(f2);
    snprintf(p, sizeof(p), "%s/video_catalog.txt", dir);
    FILE *fc = fopen(p, "w");
    assert(fc != NULL);
    fprintf(fc, "VIDEO video/fnvintro.mps video/fnvintro.mp3\n");
    fclose(fc);

    media_shutdown();
    media_init(dir);
    /* Verify 3-token video_catalog.txt split cleanly (NO trailing " video/fnvintro.mp3" in intro path!) */
    const char *ipath = media_get_intro_path();
    assert(ipath && strstr(ipath, "video/fnvintro.mps") != NULL);
    assert(strstr(ipath, "fnvintro.mp3") == NULL);
    FILE *chk = fopen(ipath, "rb");
    assert(chk != NULL);
    fclose(chk);

    /* Verify pipeline_main.c transcode passes "-bf", "0" for PSP sceMpeg */
    FILE *pm = fopen("pipeline_core/pipeline_main.c", "rb");
    assert(pm != NULL);
    fseek(pm, 0, SEEK_END);
    long pmsz = ftell(pm);
    fseek(pm, 0, SEEK_SET);
    char *pmbuf = (char *)calloc((size_t)pmsz + 1u, 1);
    assert(pmbuf != NULL);
    assert(fread(pmbuf, 1, (size_t)pmsz, pm) == (size_t)pmsz);
    fclose(pm);
    assert(strstr(pmbuf, "\"-bf\", \"0\"") != NULL);
    free(pmbuf);

    /* Verify New Game transition MODE_TITLE -> MODE_INTRO triggers media_open_cutscene */
    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "%s", dir);
    s.has_save_slot = 0;
    s.mode = MODE_TITLE;
    InputState in;
    memset(&in, 0, sizeof(in));
    in.interact_pressed = 1;
    engine_step_simulation(&s, &in, 0.033f);
    assert(s.mode == MODE_INTRO);
    assert(strstr(media_get_active_video_path(), "fnvintro.mps") != NULL);
    assert(strstr(media_get_active_video_path(), "fnvintro.mp3") == NULL);
    assert(strstr(media_get_active_audio_path(), "fnvintro.mp3") != NULL);
    media_shutdown();
    engine_free_assets(&s);
    printf("[PASS] C5 video_catalog 3-token & intro cutscene trigger\n");
}

/* I2 + I5 + I6 + I7: ARMO MO2S precedence over MODS, DLC FormID dedup, multi-ATXT LAND baking, hat-name guard */
static void test_i2_i5_i6_i7_esm_and_land(void) {
    const char *dir = "/tmp/fnv22_rev_esm";
    assert(system("rm -rf /tmp/fnv22_rev_esm && mkdir -p /tmp/fnv22_rev_esm/textures/landscape") == 0);
    write_solid_bgra_dds("/tmp/fnv22_rev_esm/textures/landscape/base_black.dds", 32, 32, 10, 10, 10, 255);
    write_solid_bgra_dds("/tmp/fnv22_rev_esm/textures/landscape/layer1_red.dds", 32, 32, 240, 10, 10, 255);
    write_solid_bgra_dds("/tmp/fnv22_rev_esm/textures/landscape/layer2_green.dds", 32, 32, 10, 240, 10, 255);

    /* Base ESM */
    Buf base = {0}, sb = {0};
    bu32(&sb, 0); brec(&base, "TES4", 0, 0, &sb); sb.n = 0;

    /* TXSTs: ground vs worn, plus base version of 0x00090001 that DLC will override */
    bsubstr(&sb, "TX00", "armor\\ground_wrong.dds"); brec(&base, "TXST", 0x00111111u, 0, &sb); sb.n = 0;
    bsubstr(&sb, "TX00", "armor\\vault21_worn.dds"); brec(&base, "TXST", 0x00222222u, 0, &sb); sb.n = 0;
    bsubstr(&sb, "TX00", "armor\\base_v1.dds");      brec(&base, "TXST", 0x00090001u, 0, &sb); sb.n = 0;
    bsubstr(&sb, "TX00", "landscape\\base_black.dds");  brec(&base, "TXST", 0x00080001u, 0, &sb); sb.n = 0;
    bsubstr(&sb, "TX00", "landscape\\layer1_red.dds");  brec(&base, "TXST", 0x00080002u, 0, &sb); sb.n = 0;
    bsubstr(&sb, "TX00", "landscape\\layer2_green.dds");brec(&base, "TXST", 0x00080003u, 0, &sb); sb.n = 0;

    uint32_t t0 = 0x00080001u, t1 = 0x00080002u, t2 = 0x00080003u;
    bsub(&sb, "TNAM", &t0, 4); brec(&base, "LTEX", 0x00081001u, 0, &sb); sb.n = 0;
    bsub(&sb, "TNAM", &t1, 4); brec(&base, "LTEX", 0x00081002u, 0, &sb); sb.n = 0;
    bsub(&sb, "TNAM", &t2, 4); brec(&base, "LTEX", 0x00081003u, 0, &sb); sb.n = 0;

    /* I2: ARMO with MODS (ground) BEFORE MO2S (worn) */
    {
        bsubstr(&sb, "FULL", "Vault 21 Test");
        bsubstr(&sb, "MODL", "armor\\vault\\outfit_go.nif");
        Buf ms = {0}; bu32(&ms, 1); bu32(&ms, 6); bw(&ms, "Ground", 6); bu32(&ms, 0x00111111u); bu32(&ms, 0);
        bsub(&sb, "MODS", ms.d, (uint16_t)ms.n); free(ms.d);
        bsubstr(&sb, "MOD2", "armor\\vault\\outfitm.nif");
        Buf m2 = {0}; bu32(&m2, 1); bu32(&m2, 5); bw(&m2, "Torso", 5); bu32(&m2, 0x00222222u); bu32(&m2, 1);
        bsub(&sb, "MO2S", m2.d, (uint16_t)m2.n); free(m2.d);
        brec(&base, "ARMO", 0x0010D8DFu, 0, &sb); sb.n = 0;
    }

    /* I5: Base ARMO 0x00090002 referencing TXST 0x00090001 (DLC overrides both) */
    {
        bsubstr(&sb, "FULL", "Base Outfit");
        bsubstr(&sb, "MOD2", "armor\\base_outfit.nif");
        Buf m2 = {0}; bu32(&m2, 1); bu32(&m2, 4); bw(&m2, "Body", 4); bu32(&m2, 0x00090001u); bu32(&m2, 0);
        bsub(&sb, "MO2S", m2.d, (uint16_t)m2.n); free(m2.d);
        brec(&base, "ARMO", 0x00090002u, 0, &sb); sb.n = 0;
    }

    /* I7: Captain Coat ("cap" substring) vs Baseball Cap */
    {
        uint32_t bmdt_body = (1u << 2);
        bsubstr(&sb, "FULL", "Captain Coat");
        bsub(&sb, "BMDT", &bmdt_body, 4);
        bsubstr(&sb, "MOD2", "armor\\captain\\captain_coat.nif");
        brec(&base, "ARMO", 0x00091001u, 0, &sb); sb.n = 0;

        uint32_t bmdt_hat = (1u << 0);
        bsubstr(&sb, "FULL", "Baseball Cap");
        bsub(&sb, "BMDT", &bmdt_hat, 4);
        bsubstr(&sb, "MOD2", "armor\\headgear\\baseball_cap.nif");
        brec(&base, "ARMO", 0x00091002u, 0, &sb); sb.n = 0;

        bsubstr(&sb, "FULL", "Captain NPC");
        uint32_t c1 = 0x00091001u, c2 = 0x00091002u;
        bsub(&sb, "CNTO", &c1, 4);
        bsub(&sb, "CNTO", &c2, 4);
        brec(&base, "NPC_", 0x00091003u, 0, &sb); sb.n = 0;
    }

    /* I6: Multi-layer ATXT/VTXT LAND cell (BTXT=black, ATXT#1=red, ATXT#2=green over all verts of quad 0) */
    {
        bsubstr(&sb, "FULL", "Mojave Wasteland");
        brec(&base, "WRLD", 0x000DA726u, 0, &sb); sb.n = 0;
        Buf wk = {0};
        uint8_t cf = 0; int32_t xclc[2] = { 3, 4 };
        bsub(&sb, "XCLC", xclc, 8); bsub(&sb, "DATA", &cf, 1);
        brec(&wk, "CELL", 0x00700001u, 0, &sb); sb.n = 0;
        Buf lk = {0};
        uint8_t btxt[8] = {0}; uint32_t l0 = 0x00081001u; memcpy(btxt, &l0, 4); btxt[4] = 0;
        bsub(&sb, "BTXT", btxt, 8);
        /* ATXT layer 1: red on left half (x<8) */
        uint8_t at1[8] = {0}; uint32_t l1 = 0x00081002u; memcpy(at1, &l1, 4); at1[4] = 0;
        bsub(&sb, "ATXT", at1, 8);
        Buf vt1 = {0};
        for (int vy = 0; vy < 17; vy++) for (int vx = 0; vx < 8; vx++) {
            bu16(&vt1, (uint16_t)(vy * 17 + vx)); bu16(&vt1, 0); bf32(&vt1, 1.0f);
        }
        bsub(&sb, "VTXT", vt1.d, (uint16_t)vt1.n); free(vt1.d);
        /* ATXT layer 2: green on right half (x>=8) */
        uint8_t at2[8] = {0}; uint32_t l2 = 0x00081003u; memcpy(at2, &l2, 4); at2[4] = 0;
        bsub(&sb, "ATXT", at2, 8);
        Buf vt2 = {0};
        for (int vy = 0; vy < 17; vy++) for (int vx = 8; vx < 17; vx++) {
            bu16(&vt2, (uint16_t)(vy * 17 + vx)); bu16(&vt2, 0); bf32(&vt2, 1.0f);
        }
        bsub(&sb, "VTXT", vt2.d, (uint16_t)vt2.n); free(vt2.d);
        brec(&lk, "LAND", 0x00700002u, 0, &sb); sb.n = 0;
        bgrup(&wk, 0x00700001u, 6, &lk); free(lk.d);
        bgrup(&base, 0x000DA726u, 1, &wk); free(wk.d);
    }

    char base_p[512], dlc_p[512];
    snprintf(base_p, sizeof(base_p), "%s/FalloutNV.esm", dir);
    FILE *fb = fopen(base_p, "wb"); assert(fb != NULL); assert(fwrite(base.d, 1, base.n, fb) == base.n); fclose(fb); free(base.d);

    /* DLC ESM overriding 0x00090001 TXST and 0x00090002 ARMO */
    Buf dlc = {0};
    bu32(&sb, 0); brec(&dlc, "TES4", 0, 0, &sb); sb.n = 0;
    bsubstr(&sb, "TX00", "armor\\dlc_override.dds"); brec(&dlc, "TXST", 0x00090001u, 0, &sb); sb.n = 0;
    bsubstr(&sb, "FULL", "DLC Outfit");
    bsubstr(&sb, "MOD2", "armor\\dlc_outfit.nif");
    {
        Buf m2 = {0}; bu32(&m2, 1); bu32(&m2, 4); bw(&m2, "Body", 4); bu32(&m2, 0x00090001u); bu32(&m2, 0);
        bsub(&sb, "MO2S", m2.d, (uint16_t)m2.n); free(m2.d);
    }
    brec(&dlc, "ARMO", 0x00090002u, 0, &sb); sb.n = 0;
    snprintf(dlc_p, sizeof(dlc_p), "%s/HonestHearts.esm", dir);
    FILE *fd = fopen(dlc_p, "wb"); assert(fd != NULL); assert(fwrite(dlc.d, 1, dlc.n, fd) == dlc.n); fclose(fd); free(dlc.d);

    const char *esms[2] = { base_p, dlc_p };
    PipelineStats st;
    memset(&st, 0, sizeof(st));
    assert(esm_build_index_ex(esms, 2, dir, dir, &st) == 0);

    EngineState s;
    engine_init_defaults(&s);
    assert(engine_load_data_assets(&s, dir) == 0);

    /* I2 check: MO2S won over MODS */
    AssetMapEntryRam v21;
    assert(assets_lookup_form_disk(&s, 0x0010D8DFu, &v21) == 0);
    assert(strstr(v21.txst_diffuse_path, "vault21_worn.ptex") != NULL);
    assert(v21.txst_submesh_slot == 1u);

    /* I5 check: DLC override won AND no duplicate FormID in world_assets.pmap */
    AssetMapEntryRam dlc_item;
    assert(assets_lookup_form_disk(&s, 0x00090002u, &dlc_item) == 0);
    assert(strstr(dlc_item.model_path, "dlc_outfit.pmdl") != NULL);
    assert(strstr(dlc_item.txst_diffuse_path, "dlc_override.ptex") != NULL);
    char pmap_p[512];
    snprintf(pmap_p, sizeof(pmap_p), "%s/world_assets.pmap", dir);
    FILE *fm = fopen(pmap_p, "rb"); assert(fm != NULL);
    FnvPspPmapHeader pmh; assert(fread(&pmh, 1, sizeof(pmh), fm) == sizeof(pmh));
    int count_90002 = 0;
    for (uint32_t i = 0; i < pmh.entry_count; i++) {
        FnvPspAssetMapEntry ent;
        assert(fread(&ent, 1, sizeof(ent), fm) == sizeof(ent));
        if (ent.form_id == 0x00090002u) count_90002++;
    }
    fclose(fm);
    assert(count_90002 == 1);

    /* I7 check: Captain Coat -> armor_form_id, Baseball Cap -> hat_path */
    AssetMapEntryRam cap_npc;
    assert(assets_lookup_form_disk(&s, 0x00091003u, &cap_npc) == 0);
    assert(cap_npc.armor_form_id == 0x00091001u);
    assert(strstr(cap_npc.hat_path, "baseball_cap.pmdl") != NULL);

    /* I6 check: Baked land tile CLUT must contain BOTH red (layer 1) AND green (layer 2)! */
    char tile_p[512];
    snprintf(tile_p, sizeof(tile_p), "%s/land_tiles/land_000da726_3_4.ptex", dir);
    FILE *ft = fopen(tile_p, "rb");
    assert(ft != NULL);
    FnvPspTexHeader th;
    assert(fread(&th, 1, sizeof(th), ft) == sizeof(th));
    uint8_t clut[1024];
    assert(fread(clut, 1, 1024, ft) == 1024);
    fclose(ft);
    int saw_red = 0, saw_green = 0;
    for (int i = 0; i < 256; i++) {
        uint8_t r = clut[i * 4 + 0], g = clut[i * 4 + 1], b = clut[i * 4 + 2];
        if (r > 180 && g < 60 && b < 60) saw_red = 1;
        if (g > 180 && r < 60 && b < 60) saw_green = 1;
    }
    assert(saw_red == 1 && saw_green == 1);

    engine_free_assets(&s);
    printf("[PASS] I2/I5/I6/I7 MO2S precedence, DLC dedup, multi-ATXT baking & hat guard\n");
}

/* I3: Weapon/active slots pinned + monotonic model_lru_tick prevents evicting freshly loaded meshes */
static void test_i3_lru_pinning_and_tick(void) {
    const char *dir = "/tmp/fnv22_rev_i3";
    assert(system("rm -rf /tmp/fnv22_rev_i3 && mkdir -p /tmp/fnv22_rev_i3/meshes/props") == 0);
    for (int i = 0; i < 205; i++) {
        char p[512];
        snprintf(p, sizeof(p), "%s/meshes/props/p%03d.pmdl", dir, i);
        write_asymmetric_pmdl(p, -10, 10, 0, 20, -10, 10, 0u);
    }

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.data_dir, sizeof(s.data_dir), "%s", dir);
    s.frame_count = 0; /* Frozen frame count during single exterior ring load! */

    /* Pin slot 0 as cached_weap_slots[0] */
    int wslot = assets_load_pmdl_cached(&s, "meshes/props/p000.pmdl");
    assert(wslot >= 0);
    s.cached_weap_slots[0] = wslot;

    /* Load 204 more models (exceeds MAX_LOADED_MODELS = 192) */
    for (int i = 1; i < 205; i++) {
        char rel[64];
        snprintf(rel, sizeof(rel), "meshes/props/p%03d.pmdl", i);
        int sl = assets_load_pmdl_cached(&s, rel);
        assert(sl >= 0);
    }
    /* Weapon slot MUST still hold p000.pmdl! */
    assert(strstr(s.models[wslot].rel_path, "p000.pmdl") != NULL);
    /* Most recently loaded p204.pmdl AND p203.pmdl MUST still be present (not evicted by tied frame_count=0!) */
    int has_203 = 0, has_204 = 0;
    for (int i = 0; i < s.model_count; i++) {
        if (strstr(s.models[i].rel_path, "p203.pmdl")) has_203 = 1;
        if (strstr(s.models[i].rel_path, "p204.pmdl")) has_204 = 1;
    }
    assert(has_203 == 1 && has_204 == 1);
    engine_free_assets(&s);
    printf("[PASS] I3 LRU pinning & monotonic model_lru_tick\n");
}

int main(int argc, char **argv) {
    const char *only = (argc > 1) ? argv[1] : NULL;
    if (!only || strcmp(only, "c3") == 0) test_c3_nonpot_ui_sprite_no_crop();
    if (!only || strcmp(only, "c4") == 0) test_c4_multimat_char_submesh_compaction();
    if (!only || strcmp(only, "world") == 0) test_c1_c2_i1_i4_i8_world_e2e();
    if (!only || strcmp(only, "c6") == 0) test_c6_plnd_over_4096();
    if (!only || strcmp(only, "c5") == 0) test_c5_video_catalog_and_trigger();
    if (!only || strcmp(only, "esm") == 0) test_i2_i5_i6_i7_esm_and_land();
    if (!only || strcmp(only, "i3") == 0) test_i3_lru_pinning_and_tick();
    if (!only) printf("ALL V22 REVIEW FIX REGRESSION TESTS PASSED\n");
    return 0;
}
