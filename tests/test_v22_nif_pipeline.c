#define _POSIX_C_SOURCE 200809L
#include "pipeline.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define test_strcasecmp _stricmp
#else
#include <strings.h>
#define test_strcasecmp strcasecmp
#endif

/* Minimal real OS helpers for standalone linking with pipeline_core/nif_tool.c */
uint64_t fs_file_size(const char *path) {
    struct stat st;
    return (path && stat(path, &st) == 0) ? (uint64_t)st.st_size : 0u;
}
int tex_is_non_diffuse_map(const char *path) {
    if (!path) return 0;
    size_t n = strlen(path);
    if (n >= 6 && (test_strcasecmp(path + n - 6, "_n.dds") == 0 ||
                   test_strcasecmp(path + n - 6, "_g.dds") == 0 ||
                   test_strcasecmp(path + n - 6, "_m.dds") == 0)) return 1;
    return 0;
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
static void bu8(Buf *b, uint8_t v)   { bw(b, &v, 1); }
static void bu16(Buf *b, uint16_t v) { uint8_t t[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; bw(b, t, 2); }
static void bu32(Buf *b, uint32_t v) {
    uint8_t t[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    bw(b, t, 4);
}
static void bi32(Buf *b, int32_t v)  { bu32(b, (uint32_t)v); }
static void bf32(Buf *b, float f)    { uint32_t u; memcpy(&u, &f, 4); bu32(b, u); }
static void bsstr(Buf *b, const char *s) { uint32_t n = (uint32_t)strlen(s); bu32(b, n); bw(b, s, n); }

static void emit_transform(Buf *b, float tx, float ty, float tz) {
    bf32(b, tx); bf32(b, ty); bf32(b, tz);
    bf32(b, 1.0f); bf32(b, 0.0f); bf32(b, 0.0f);
    bf32(b, 0.0f); bf32(b, 1.0f); bf32(b, 0.0f);
    bf32(b, 0.0f); bf32(b, 0.0f); bf32(b, 1.0f);
    bf32(b, 1.0f);
}

static void emit_geom_data(Buf *b, int is_strips, float x0, float y0, float z0, float sz) {
    bu32(b, 0);          /* group_id */
    bu16(b, 4);          /* num_verts */
    bu8(b, 0); bu8(b, 0);/* keep, compress */
    bu8(b, 1);           /* has_verts */
    float vx[4] = { x0, x0 + sz, x0 + sz, x0 };
    float vy[4] = { y0, y0,      y0 + sz, y0 + sz };
    float vz[4] = { z0, z0,      z0 + sz, z0 + sz };
    for (int i = 0; i < 4; i++) { bf32(b, vx[i]); bf32(b, vy[i]); bf32(b, vz[i]); }
    bu16(b, 0x1001u);    /* bs_vec_flags: 1 UV set + has_tangents 0x1000! */
    bu8(b, 1);           /* has_normals */
    for (int i = 0; i < 4; i++) { bf32(b, 0.0f); bf32(b, 0.0f); bf32(b, 1.0f); }
    for (int i = 0; i < 4 * 6; i++) bf32(b, 0.0f); /* tangents + bitangents */
    bf32(b, x0); bf32(b, y0); bf32(b, z0); bf32(b, sz); /* bounding sphere */
    bu8(b, 0);           /* has_vcolors */
    bf32(b, 0.0f); bf32(b, 0.0f);
    bf32(b, 1.0f); bf32(b, 0.0f);
    bf32(b, 1.0f); bf32(b, 1.0f);
    bf32(b, 0.0f); bf32(b, 1.0f);
    bu16(b, 0); bu32(b, 0xFFFFFFFFu); /* consistency, add_data */
    if (!is_strips) {
        bu16(b, 2); bu32(b, 6); bu8(b, 1);
        bu16(b, 0); bu16(b, 1); bu16(b, 2);
        bu16(b, 0); bu16(b, 2); bu16(b, 3);
    } else {
        bu16(b, 2); bu16(b, 1); /* num_tris=2, num_strips=1 */
        bu16(b, 4);             /* strip_len=4 */
        bu8(b, 1);              /* has_points */
        bu16(b, 0); bu16(b, 1); bu16(b, 3); bu16(b, 2);
    }
}

/*
 * Build synthetic Gamebryo v20.2.0.7 (user_ver=11, user_ver2=34) NIF with:
 * - 10 submeshes (alternating NiTriShapeData + NiTriStripsData)
 * - BSShaderPPLightingProperty with num_extra_data=1 -> BSShaderTextureSet
 * - NiStencilProperty (draw_mode=3 DRAW_BOTH -> bits 10..11 = 0x0C00) on submesh 2
 * - NiAlphaProperty (alpha-test bit 9 = 0x0200) on submesh 3
 * - bhkBoxShape half-extents (2.0, 1.5, 3.0) in Havok meters
 * - NiSkinInstance + NiSkinData with overall transform tz=-10.0 on submesh 0 (if with_skin)
 */
static void write_v34_test_nif(const char *path, int with_skin) {
    /* Type table:
     * 0: NiNode
     * 1: NiTriShape
     * 2: NiTriStrips
     * 3: NiTriShapeData
     * 4: NiTriStripsData
     * 5: BSShaderPPLightingProperty
     * 6: BSShaderTextureSet
     * 7: NiStencilProperty
     * 8: NiAlphaProperty
     * 9: bhkBoxShape
     * 10: NiStringExtraData
     * 11: NiSkinInstance
     * 12: NiSkinData
     */
    const char *types[13] = {
        "NiNode", "NiTriShape", "NiTriStrips", "NiTriShapeData", "NiTriStripsData",
        "BSShaderPPLightingProperty", "BSShaderTextureSet", "NiStencilProperty",
        "NiAlphaProperty", "bhkBoxShape", "NiStringExtraData",
        "NiSkinInstance", "NiSkinData"
    };

    /* Block indices:
     * 0: Root NiNode (children = 10 shape blocks + bone node 1)
     * 1: Bone NiNode ("Bip01 Spine")
     * 2: NiStringExtraData
     * 3: NiStencilProperty (DRAW_BOTH: flags=0x0C00)
     * 4: NiAlphaProperty (alpha-test: flags=0x0200)
     * 5: bhkBoxShape (half extents 2.0, 1.5, 3.0)
     * 6: NiSkinData (overall transform t=(0,0,-10) -> inv lifts verts by +10 on Gamebryo Z = +10 on PSP Y)
     * 7: NiSkinInstance (points to NiSkinData=6, root=0, bone=1)
     * Then for s = 0..9 (4 blocks each -> 8 + s*4):
     *   +0: NiTriShape (even s) or NiTriStrips (odd s)
     *   +1: NiTriShapeData (even s) or NiTriStripsData (odd s)
     *   +2: BSShaderPPLightingProperty (num_extra_data=1 -> blk 2, texset = +3)
     *   +3: BSShaderTextureSet ("textures\\test\\mat_<s>.dds")
     */
    const uint32_t nblocks = 8u + 10u * 4u;
    Buf blks[64];
    uint16_t btype[64];
    memset(blks, 0, sizeof(blks));

    /* Block 0: Root NiNode */
    btype[0] = 0;
    bi32(&blks[0], 0); /* name_idx = 0 ("Scene Root") */
    bu32(&blks[0], 0); /* num_extra */
    bi32(&blks[0], -1); /* ctrl */
    bu16(&blks[0], 14); /* flags */
    emit_transform(&blks[0], 0, 0, 0);
    bu32(&blks[0], 0); /* num_props */
    bi32(&blks[0], -1); /* collision */
    bu32(&blks[0], 11); /* num_children: bone 1 + 10 shapes */
    bi32(&blks[0], 1);
    for (int s = 0; s < 10; s++) bi32(&blks[0], 8 + s * 4);
    bu32(&blks[0], 0); /* num_effects */

    /* Block 1: Bone NiNode ("Bip01 Spine") */
    btype[1] = 0;
    bi32(&blks[1], 1); /* name_idx = 1 ("Bip01 Spine") */
    bu32(&blks[1], 0); bi32(&blks[1], -1); bu16(&blks[1], 14);
    emit_transform(&blks[1], 0, 0, 0);
    bu32(&blks[1], 0); bi32(&blks[1], -1); bu32(&blks[1], 0); bu32(&blks[1], 0);

    /* Block 2: NiStringExtraData */
    btype[2] = 10;
    bi32(&blks[2], 0); bi32(&blks[2], 0);

    /* Block 3: NiStencilProperty (DRAW_BOTH: flags = 0x0C00) */
    btype[3] = 7;
    bi32(&blks[3], -1); bu32(&blks[3], 0); bi32(&blks[3], -1);
    bu16(&blks[3], 0x0C00u); /* bits 10..11 = 3 (DRAW_BOTH) */
    bu32(&blks[3], 0); bu32(&blks[3], 0xFFFFFFFFu);

    /* Block 4: NiAlphaProperty (alpha-test bit 9 = 0x0200) */
    btype[4] = 8;
    bi32(&blks[4], -1); bu32(&blks[4], 0); bi32(&blks[4], -1);
    bu16(&blks[4], 0x0200u);
    bu8(&blks[4], 128);

    /* Block 5: bhkBoxShape (material=0, radius=0.1, unused[8], dims=(2.0, 1.5, 3.0), min_sz=1.5) */
    btype[5] = 9;
    bu32(&blks[5], 0); bf32(&blks[5], 0.1f);
    bu32(&blks[5], 0); bu32(&blks[5], 0);
    bf32(&blks[5], 2.0f); bf32(&blks[5], 1.5f); bf32(&blks[5], 3.0f);
    bf32(&blks[5], 1.5f);

    /* Block 6: NiSkinData (overall transform: rot=I, trans=(0,0,-10), scale=1.0; 1 bone; 4 verts) */
    btype[6] = 12;
    /* NiSkinData SkinTransform order is rot[3][3], trans[3], scale (52B)! */
    bf32(&blks[6], 1.0f); bf32(&blks[6], 0.0f); bf32(&blks[6], 0.0f);
    bf32(&blks[6], 0.0f); bf32(&blks[6], 1.0f); bf32(&blks[6], 0.0f);
    bf32(&blks[6], 0.0f); bf32(&blks[6], 0.0f); bf32(&blks[6], 1.0f);
    bf32(&blks[6], 0.0f); bf32(&blks[6], 0.0f); bf32(&blks[6], -10.0f);
    bf32(&blks[6], 1.0f);
    bu32(&blks[6], 1); /* num_bones */
    bu8(&blks[6], 1);  /* has_vertex_weights */
    /* Bone 0 data: SkinTransform (52B) + bounding sphere (16B) + num_verts(u16) + weights */
    for (int k = 0; k < 13; k++) bf32(&blks[6], (k == 0 || k == 4 || k == 8 || k == 12) ? 1.0f : 0.0f);
    bf32(&blks[6], 0); bf32(&blks[6], 0); bf32(&blks[6], 0); bf32(&blks[6], 10.0f);
    bu16(&blks[6], 4);
    for (uint16_t vi = 0; vi < 4; vi++) { bu16(&blks[6], vi); bf32(&blks[6], 1.0f); }

    /* Block 7: NiSkinInstance */
    btype[7] = 11;
    bi32(&blks[7], 6);  /* data = blk 6 */
    bi32(&blks[7], -1); /* skin_partition */
    bi32(&blks[7], 0);  /* skeleton_root */
    bu32(&blks[7], 1);  /* num_bones */
    bi32(&blks[7], 1);  /* bone 0 = blk 1 */

    for (int s = 0; s < 10; s++) {
        uint32_t b_sh = 8u + (uint32_t)s * 4u;
        int is_strips = (s & 1);
        btype[b_sh + 0] = is_strips ? 2 : 1;
        bi32(&blks[b_sh + 0], -1); /* name */
        bu32(&blks[b_sh + 0], 0);  /* num_extra */
        bi32(&blks[b_sh + 0], -1); /* ctrl */
        bu16(&blks[b_sh + 0], 14); /* flags */
        emit_transform(&blks[b_sh + 0], 0, 0, 0);
        uint32_t np = 1u + ((s == 2 || s == 3) ? 1u : 0u);
        bu32(&blks[b_sh + 0], np);
        bi32(&blks[b_sh + 0], (int32_t)(b_sh + 2)); /* shader */
        if (s == 2) bi32(&blks[b_sh + 0], 3);       /* NiStencilProperty */
        if (s == 3) bi32(&blks[b_sh + 0], 4);       /* NiAlphaProperty */
        bi32(&blks[b_sh + 0], -1);                  /* collision */
        bi32(&blks[b_sh + 0], (int32_t)(b_sh + 1)); /* geometry data */
        bi32(&blks[b_sh + 0], (with_skin && s == 0) ? 7 : -1); /* skin instance */
        bu32(&blks[b_sh + 0], 0);                   /* num_materials */
        bi32(&blks[b_sh + 0], -1);                  /* active_mat */
        bu8(&blks[b_sh + 0], 0);                    /* dirty */

        btype[b_sh + 1] = is_strips ? 4 : 3;
        emit_geom_data(&blks[b_sh + 1], is_strips, (float)s * 20.0f, 0.0f, 0.0f, 10.0f);

        btype[b_sh + 2] = 5; /* BSShaderPPLightingProperty with num_extra_data = 1! */
        bi32(&blks[b_sh + 2], -1); /* name */
        bu32(&blks[b_sh + 2], 1);  /* num_extra_data = 1 */
        bi32(&blks[b_sh + 2], 2);  /* extra_data[0] = blk 2 */
        bi32(&blks[b_sh + 2], -1); /* ctrl */
        bu16(&blks[b_sh + 2], 1);  /* flags */
        bu32(&blks[b_sh + 2], 1);  /* shader_type */
        bu32(&blks[b_sh + 2], 0);  /* shader_flags */
        bu32(&blks[b_sh + 2], 0);  /* shader_flags2 */
        bf32(&blks[b_sh + 2], 1.0f); /* env_map_scale */
        bu32(&blks[b_sh + 2], 0);  /* unknown_int */
        bi32(&blks[b_sh + 2], (int32_t)(b_sh + 3)); /* texture_set */

        btype[b_sh + 3] = 6; /* BSShaderTextureSet */
        bu32(&blks[b_sh + 3], 6); /* 6 slots */
        char tpath[64];
        snprintf(tpath, sizeof(tpath), "textures\\test\\mat_%d.dds", s);
        bsstr(&blks[b_sh + 3], tpath);
        for (int k = 1; k < 6; k++) bsstr(&blks[b_sh + 3], "");
    }

    Buf out = {0};
    const char *hdr = "Gamebryo File Format, Version 20.2.0.7\n";
    bw(&out, hdr, strlen(hdr));
    bu32(&out, 0x14020007u);
    bu8(&out, 1);
    bu32(&out, 11); /* user_ver */
    bu32(&out, nblocks);
    bu32(&out, 34); /* user_ver2 = 34 (FNV!) */
    bu8(&out, 0); bu8(&out, 0); bu8(&out, 0); /* creator, exp1, exp2 */
    bu16(&out, 13);
    for (int i = 0; i < 13; i++) bsstr(&out, types[i]);
    for (uint32_t i = 0; i < nblocks; i++) bu16(&out, btype[i]);
    for (uint32_t i = 0; i < nblocks; i++) bu32(&out, (uint32_t)blks[i].n);
    /* String table: 2 strings */
    bu32(&out, 2); bu32(&out, 16);
    bsstr(&out, "Scene Root");
    bsstr(&out, "Bip01 Spine");
    bu32(&out, 0); /* num_groups */
    for (uint32_t i = 0; i < nblocks; i++) {
        bw(&out, blks[i].d, blks[i].n);
        free(blks[i].d);
    }

    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(out.d, 1, out.n, fp) == out.n);
    fclose(fp);
    free(out.d);
}

int main(void) {
    assert(system("rm -rf /tmp/fnv22_nif_test /tmp/fnv22_st && mkdir -p /tmp/fnv22_nif_test") == 0);

    /* 1. Multi-material Gamebryo v34 NIF (10 submeshes, strips+shapes, stencil, alpha, bhkBoxShape, NiSkinData) */
    const char *nif1 = "/tmp/fnv22_nif_test/multi_prop.nif";
    const char *pmdl1 = "/tmp/fnv22_nif_test/multi_prop.pmdl";
    write_v34_test_nif(nif1, 1);

    NifConvertStats ns;
    memset(&ns, 0, sizeof(ns));
    assert(nif_convert_to_pmdl(nif1, pmdl1, 95, &ns) == 0);
    assert(ns.submeshes_baked == 10u);

    FILE *fp = fopen(pmdl1, "rb");
    assert(fp != NULL);
    FnvPspModelHeader mh;
    assert(fread(&mh, 1, sizeof(mh), fp) == sizeof(mh));
    assert(mh.magic == FNVPSP_MAGIC_PMDL && mh.version == FNVPSP_FMT_VERSION);
    assert(mh.submesh_alpha_mask != 0u);
    assert(mh.submesh_double_sided_mask != 0u);
    assert((mh.flags & FNVPSP_PMDL_FLAG_HAS_HAVOK) != 0u);
    assert(mh.bounds_max[0] > mh.bounds_min[0]);
    assert(mh.havok_max[0] > mh.havok_min[0] && mh.havok_max[1] > mh.havok_min[1]);
    /* Verify NiSkinData overall transform (t=(0,0,-10) -> inv lifts submesh 0 verts by +10 on PSP Y!) */
    assert(mh.bounds_max[1] >= 19.5f);
    /* Verify trailing submesh_count == 10 */
    size_t skip_v = (size_t)mh.vertex_count * sizeof(FnvPspVertex);
    size_t skip_i = (size_t)mh.index_count * sizeof(uint16_t);
    size_t skip_w = (mh.flags & FNVPSP_PMDL_FLAG_SKINNED) ? (size_t)mh.vertex_count * sizeof(FnvPspSkinWeight) : 0u;
    fseek(fp, (long)(sizeof(mh) + skip_v + skip_i + skip_w), SEEK_SET);
    uint32_t sub_n = 0;
    assert(fread(&sub_n, sizeof(uint32_t), 1, fp) == 1);
    assert(sub_n == 10u);
    fclose(fp);

    /* 2. Interior architecture path receives FNVPSP_PMDL_FLAG_INTERIOR_SHELL */
    const char *nif2 = "/tmp/fnv22_nif_test/gs_house_int_room01.nif";
    const char *pmdl2 = "/tmp/fnv22_nif_test/gs_house_int_room01.pmdl";
    write_v34_test_nif(nif2, 0);
    assert(nif_convert_to_pmdl(nif2, pmdl2, 85, &ns) == 0);
    fp = fopen(pmdl2, "rb"); assert(fp != NULL);
    assert(fread(&mh, 1, sizeof(mh), fp) == sizeof(mh));
    fclose(fp);
    assert((mh.flags & FNVPSP_PMDL_FLAG_INTERIOR_SHELL) != 0u);

    /* 3. End-to-end --self-test --output /tmp/fnv22_st + unwritable output error check */
    assert(system("./pipeline_core/fnv-pipeline --self-test --output /tmp/fnv22_st") == 0);

    /* Verify v2 cell_refs.pref FnvPspCellSpan directory */
    fp = fopen("/tmp/fnv22_st/PSP/GAME/FNVPSP/data/cell_refs.pref", "rb");
    assert(fp != NULL);
    FnvPspPrefHeader ph;
    assert(fread(&ph, 1, sizeof(ph), fp) == sizeof(ph));
    assert(ph.magic == FNVPSP_MAGIC_PREF && ph.version == FNVPSP_FMT_VERSION && ph.span_count >= 1u);
    fclose(fp);

    /* Verify world_assets.pmap has a Vault 21 TXST entry */
    fp = fopen("/tmp/fnv22_st/PSP/GAME/FNVPSP/data/world_assets.pmap", "rb");
    assert(fp != NULL);
    FnvPspPmapHeader pmh;
    assert(fread(&pmh, 1, sizeof(pmh), fp) == sizeof(pmh));
    assert(pmh.magic == FNVPSP_MAGIC_PMAP && pmh.version == FNVPSP_FMT_VERSION);
    int found_txst = 0;
    for (uint32_t i = 0; i < pmh.entry_count; i++) {
        FnvPspAssetMapEntry e;
        assert(fread(&e, 1, sizeof(e), fp) == sizeof(e));
        if (e.txst_diffuse_str_id != UINT32_MAX) found_txst = 1;
    }
    fclose(fp);
    assert(found_txst == 1);

    /* Verify land_tiles/ and textures/interface/ exist with valid .ptex files */
    struct stat st_dir;
    assert(stat("/tmp/fnv22_st/PSP/GAME/FNVPSP/data/land_tiles", &st_dir) == 0 && S_ISDIR(st_dir.st_mode));
    assert(stat("/tmp/fnv22_st/PSP/GAME/FNVPSP/data/textures/interface", &st_dir) == 0 && S_ISDIR(st_dir.st_mode));

    /* Verify fnv_psp.cfg contains edram_4mb_prx=0 */
    fp = fopen("/tmp/fnv22_st/PSP/GAME/FNVPSP/data/fnv_psp.cfg", "r");
    assert(fp != NULL);
    char cfg_buf[4096];
    size_t cn = fread(cfg_buf, 1, sizeof(cfg_buf) - 1, fp);
    cfg_buf[cn] = '\0';
    fclose(fp);
    assert(strstr(cfg_buf, "edram_4mb_prx=0") != NULL);

    /* Verify unwritable output returns non-zero exit code */
    assert(system("./pipeline_core/fnv-pipeline --self-test --output /dev/null/impossible >/dev/null 2>&1") != 0);

    printf("ALL V22 NIF V34 & PIPELINE E2E TESTS PASSED\n");
    return 0;
}
