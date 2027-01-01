#include "fnvpsp_v2.h"
#include "fnv_decomp_bridge.h"
#include "pipeline_v2.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void w16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
}
static void w32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}
static void wf32(uint8_t *p, float f) {
    uint32_t u = 0; memcpy(&u, &f, 4); w32(p, u);
}

/* Build a valid 64x64 DXT5 DDS with explicit RGB565 colors */
static uint8_t *make_test_dds_dxt5_color(uint32_t *out_sz, int with_transparent, uint16_t c0, uint16_t c1) {
    uint32_t blocks = (64u / 4u) * (64u / 4u);
    uint32_t sz = 128u + blocks * 16u;
    uint8_t *b = (uint8_t *)calloc(1, sz);
    memcpy(b, "DDS ", 4);
    w32(b + 4, 124); w32(b + 8, 0x1007u);
    w32(b + 12, 64); w32(b + 16, 64);
    w32(b + 76, 32); w32(b + 80, 0x4u);
    memcpy(b + 84, "DXT5", 4);
    for (uint32_t i = 0; i < blocks; i++) {
        uint8_t *blk = b + 128u + i * 16u;
        uint8_t a = (with_transparent && (i % 2u == 0u)) ? 0u : 255u;
        blk[0] = a; blk[1] = a;
        w16(blk + 8, c0); w16(blk + 10, c1);
        w32(blk + 12, 0x55AA55AAu);
    }
    *out_sz = sz;
    return b;
}

/* Build an uncompressed 16x16 B8G8R8A8 DDS filled with pure RED (R=255,G=0,B=0,A=255) */
static uint8_t *make_test_dds_bgra_red(uint32_t *out_sz) {
    uint32_t sz = 128u + 16u * 16u * 4u;
    uint8_t *b = (uint8_t *)calloc(1, sz);
    memcpy(b, "DDS ", 4);
    w32(b + 4, 124); w32(b + 8, 0x1007u);
    w32(b + 12, 16); w32(b + 16, 16);
    w32(b + 76, 32); w32(b + 80, 0x41u); /* DDPF_RGB | DDPF_ALPHAPIXELS */
    w32(b + 88, 32);                     /* RGBBitCount = 32 */
    w32(b + 92, 0x00FF0000u);            /* RBitMask (BGRA in memory!) */
    w32(b + 96, 0x0000FF00u);            /* GBitMask */
    w32(b + 100, 0x000000FFu);           /* BBitMask */
    w32(b + 104, 0xFF000000u);           /* ABitMask */
    for (uint32_t i = 0; i < 16u * 16u; i++) {
        b[128u + i * 4u + 0u] = 0u;   /* B */
        b[128u + i * 4u + 1u] = 0u;   /* G */
        b[128u + i * 4u + 2u] = 255u; /* R */
        b[128u + i * 4u + 3u] = 255u; /* A */
    }
    *out_sz = sz;
    return b;
}

/* Write a minimal valid BSA v104 archive with 3 DDS files */
static void write_test_bsa(const char *path) {
    uint32_t d1_sz = 0, d2_sz = 0, d3_sz = 0;
    uint8_t *d1 = make_test_dds_dxt5_color(&d1_sz, 1, 0x249Fu, 0xFE44u); /* Vault 21 */
    uint8_t *d2 = make_test_dds_dxt5_color(&d2_sz, 0, 0x109Fu, 0x109Fu); /* Deep Blue ground */
    uint8_t *d3 = make_test_dds_dxt5_color(&d3_sz, 0, 0xFFE0u, 0xFFE0u); /* Bright Yellow road */

    const char *dir1 = "textures\\armor\\vaultsuit21";
    const char *dir2 = "textures\\landscape";
    const char *fn1  = "outfitm_21.dds";
    const char *fn2  = "mojavedirt01.dds";
    const char *fn3  = "mojaveroad01.dds";

    uint32_t header_sz = 36u;
    uint32_t folder_recs_sz = 2u * 16u;
    uint32_t dir1_blk = 1u + (uint32_t)strlen(dir1) + 1u + 16u;
    uint32_t dir2_blk = 1u + (uint32_t)strlen(dir2) + 1u + 2u * 16u;
    uint32_t fnames_sz = (uint32_t)strlen(fn1) + 1u + (uint32_t)strlen(fn2) + 1u + (uint32_t)strlen(fn3) + 1u;
    uint32_t data_off = header_sz + folder_recs_sz + dir1_blk + dir2_blk + fnames_sz;

    uint32_t total = data_off + d1_sz + d2_sz + d3_sz;
    uint8_t *buf = (uint8_t *)calloc(1, total);
    memcpy(buf, "BSA\0", 4);
    w32(buf + 4, 104u); w32(buf + 8, header_sz); w32(buf + 12, 0x3u);
    w32(buf + 16, 2u);  w32(buf + 20, 3u);
    w32(buf + 24, (uint32_t)strlen(dir1) + 1u + (uint32_t)strlen(dir2) + 1u);
    w32(buf + 28, fnames_sz); w32(buf + 32, 0x2u);

    uint32_t fr1_off = header_sz + folder_recs_sz + fnames_sz;
    uint32_t fr2_off = fr1_off + dir1_blk;
    w32(buf + 36 + 8, 1u); w32(buf + 36 + 12, fr1_off);
    w32(buf + 52 + 8, 2u); w32(buf + 52 + 12, fr2_off);

    uint32_t cur = header_sz + folder_recs_sz;
    buf[cur++] = (uint8_t)(strlen(dir1) + 1u);
    memcpy(buf + cur, dir1, strlen(dir1) + 1u); cur += (uint32_t)strlen(dir1) + 1u;
    w32(buf + cur + 8, d1_sz); w32(buf + cur + 12, data_off); cur += 16u;

    buf[cur++] = (uint8_t)(strlen(dir2) + 1u);
    memcpy(buf + cur, dir2, strlen(dir2) + 1u); cur += (uint32_t)strlen(dir2) + 1u;
    w32(buf + cur + 8, d2_sz); w32(buf + cur + 12, data_off + d1_sz); cur += 16u;
    w32(buf + cur + 8, d3_sz); w32(buf + cur + 12, data_off + d1_sz + d2_sz); cur += 16u;

    memcpy(buf + cur, fn1, strlen(fn1) + 1u); cur += (uint32_t)strlen(fn1) + 1u;
    memcpy(buf + cur, fn2, strlen(fn2) + 1u); cur += (uint32_t)strlen(fn2) + 1u;
    memcpy(buf + cur, fn3, strlen(fn3) + 1u); cur += (uint32_t)strlen(fn3) + 1u;
    assert(cur == data_off);

    memcpy(buf + data_off, d1, d1_sz);
    memcpy(buf + data_off + d1_sz, d2, d2_sz);
    memcpy(buf + data_off + d1_sz + d2_sz, d3, d3_sz);

    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    fwrite(buf, 1, total, fp);
    fclose(fp);
    free(buf); free(d1); free(d2); free(d3);
}

typedef struct DynBuf { uint8_t *d; uint32_t n, cap; } DynBuf;
static void db_push(DynBuf *b, const void *src, uint32_t len) {
    if (b->n + len > b->cap) {
        b->cap = (b->cap ? b->cap * 2u : 4096u) + len;
        b->d = (uint8_t *)realloc(b->d, b->cap);
    }
    memcpy(b->d + b->n, src, len);
    b->n += len;
}
static void db_sub(DynBuf *b, const char tag[4], const void *data, uint16_t sz) {
    uint8_t h[6]; memcpy(h, tag, 4); w16(h + 4, sz);
    db_push(b, h, 6);
    if (sz) db_push(b, data, sz);
}
static void db_sub_str(DynBuf *b, const char tag[4], const char *s) {
    db_sub(b, tag, s, (uint16_t)(strlen(s) + 1u));
}
static void db_sub_u32(DynBuf *b, const char tag[4], uint32_t v) {
    uint8_t tmp[4]; w32(tmp, v); db_sub(b, tag, tmp, 4);
}
static void db_rec(DynBuf *out, const char tag[4], uint32_t form_id, const DynBuf *body) {
    uint8_t h[24]; memset(h, 0, sizeof(h));
    memcpy(h, tag, 4); w32(h + 4, body->n); w32(h + 12, form_id);
    db_push(out, h, 24);
    db_push(out, body->d, body->n);
}

static void write_test_esm(const char *path) {
    DynBuf esm = {0};
    DynBuf b = {0};

    uint8_t hedr[12] = {0}; wf32(hedr, 1.34f); w32(hedr + 4, 20);
    db_sub(&b, "HEDR", hedr, 12);
    db_rec(&esm, "TES4", 0, &b);

    /* TXSTs + LTEXs (Vault 21, Dirt, Road) */
    b.n = 0; db_sub_str(&b, "TX00", "ARMOR\\VAULTSUIT21\\OUTFITM_21.DDS");
    db_rec(&esm, "TXST", 0x00127C6Au, &b);
    b.n = 0; db_sub_str(&b, "TX00", "landscape\\mojavedirt01.dds");
    db_rec(&esm, "TXST", 0x00127C6Eu, &b);
    b.n = 0; db_sub_str(&b, "TX00", "landscape\\mojaveroad01.dds");
    db_rec(&esm, "TXST", 0x00127C7Eu, &b);

    b.n = 0; db_sub_u32(&b, "TNAM", 0x00127C6Eu);
    db_rec(&esm, "LTEX", 0x00127C6Fu, &b);
    b.n = 0; db_sub_u32(&b, "TNAM", 0x00127C7Eu);
    db_rec(&esm, "LTEX", 0x00127C7Fu, &b);

    /* RACE + NPC_ + CREA (NIFZ) + FACT + MISC + KEYM (Critical #2!) */
    b.n = 0;
    db_sub_str(&b, "FULL", "Caucasian");
    db_sub_str(&b, "MODL", "characters\\head\\headhuman.nif");
    db_sub_u32(&b, "VTCK", 1u);
    db_rec(&esm, "RACE", 0x00000019u, &b);

    b.n = 0;
    db_sub_str(&b, "FULL", "Goodsprings Settlers");
    db_rec(&esm, "FACT", 0x00104C99u, &b);

    /* ARMO Vault 21 jumpsuit (MODS) + Female outfit (MOD3S) */
    b.n = 0;
    db_sub_str(&b, "FULL", "Vault 21 Jumpsuit");
    db_sub_str(&b, "MODL", "armor\\vaultsuit\\outfitm.nif");
    {
        uint8_t mods[20]; memset(mods, 0, sizeof(mods));
        w32(mods + 0, 1u); w32(mods + 4, 4u); memcpy(mods + 8, "Suit", 4);
        w32(mods + 12, 0x00127C6Au); w32(mods + 16, 0u);
        db_sub(&b, "MODS", mods, 20);
    }
    db_rec(&esm, "ARMO", FNV2_FORM_VAULT21_SUIT, &b);

    b.n = 0;
    db_sub_str(&b, "FULL", "Female Vault 21 Jumpsuit");
    db_sub_str(&b, "MOD3", "armor\\vaultsuit\\outfitf.nif");
    {
        uint8_t mods[20]; memset(mods, 0, sizeof(mods));
        w32(mods + 0, 1u); w32(mods + 4, 4u); memcpy(mods + 8, "Suit", 4);
        w32(mods + 12, 0x00127C6Au); w32(mods + 16, 0u);
        db_sub(&b, "MO3S", mods, 20);
    }
    db_rec(&esm, "ARMO", 0x00127C71u, &b);

    /* ARMO with missing/dangling MODS -> TXST (Review Focus #2 fallback) */
    b.n = 0;
    db_sub_str(&b, "FULL", "Broken Override Suit");
    db_sub_str(&b, "MODL", "armor\\vaultsuit\\outfitm.nif");
    {
        uint8_t mods[20]; memset(mods, 0, sizeof(mods));
        w32(mods + 0, 1u); w32(mods + 4, 4u); memcpy(mods + 8, "Suit", 4);
        w32(mods + 12, 0x00999999u); w32(mods + 16, 0u);
        db_sub(&b, "MODS", mods, 20);
    }
    db_rec(&esm, "ARMO", 0x00127C70u, &b);

    /* MISC & KEYM */
    b.n = 0; db_sub_str(&b, "FULL", "Sunset Sarsaparilla Star Cap");
    db_rec(&esm, "MISC", 0x00130001u, &b);
    b.n = 0; db_sub_str(&b, "FULL", "Doc Mitchell's House Key");
    db_rec(&esm, "KEYM", 0x00130002u, &b);

    /* NPC_ Doc Mitchell (wears Vault 21 suit via CNTO + race + faction) */
    b.n = 0;
    db_sub_str(&b, "FULL", "Doc Mitchell");
    db_sub_u32(&b, "RNAM", 0x00000019u);
    db_sub_u32(&b, "VTCK", 1u);
    { uint8_t cnto[8]; w32(cnto, FNV2_FORM_VAULT21_SUIT); w32(cnto + 4, 1u); db_sub(&b, "CNTO", cnto, 8); }
    { uint8_t snam[8]; w32(snam, 0x00104C99u); snam[4] = 1u; db_sub(&b, "SNAM", snam, 8); }
    db_rec(&esm, "NPC_", FNV2_FORM_NPC_DOC_MITCHELL, &b);

    /* CREA Gecko with NIFZ list */
    b.n = 0;
    db_sub_str(&b, "FULL", "Mojave Gecko");
    db_sub_str(&b, "MODL", "creatures\\gecko\\skeleton.nif");
    { const char nifz[] = "gecko.nif\0geckotail.nif\0"; db_sub(&b, "NIFZ", nifz, (uint16_t)sizeof(nifz)); }
    db_rec(&esm, "CREA", 0x00090001u, &b);

    /* STAT + DOOR */
    b.n = 0; db_sub_str(&b, "MODL", "architecture\\goodsprings\\gs_cabin.nif");
    db_rec(&esm, "STAT", 0x00050001u, &b);
    b.n = 0; db_sub_str(&b, "FULL", "Goodsprings"); db_sub_str(&b, "MODL", "architecture\\goodsprings\\gs_door.nif");
    db_rec(&esm, "DOOR", 0x00050002u, &b);

    /* Put a dummy TestCell FIRST to verify start_cell_id picks Doc Mitchell, not cells[0]! */
    b.n = 0; db_sub_str(&b, "FULL", "TestQAEmptyCell");
    { uint8_t d = 1; db_sub(&b, "DATA", &d, 1); }
    db_rec(&esm, "CELL", 0x00001234u, &b);

    /* Interior CELL Doc Mitchell's House + NPC ACHR + XTEL door pointing to DEST DOOR REFR 0x00105002u! (Critical #1!) */
    b.n = 0;
    db_sub_str(&b, "FULL", "Doc Mitchell's House");
    { uint8_t d = 1; db_sub(&b, "DATA", &d, 1); }
    db_rec(&esm, "CELL", FNV2_FORM_CELL_DOC_MITCHELL, &b);

    /* Door REFR 0x00105001u -> XTEL links to DOOR REFR 0x00105002u (inside Goodsprings CELL) */
    b.n = 0;
    db_sub_u32(&b, "NAME", 0x00050002u);
    {
        uint8_t xtel[32]; memset(xtel, 0, sizeof(xtel));
        w32(xtel + 0, 0x00105002u); /* Retail XTEL stores linked DOOR REFR FormID! */
        wf32(xtel + 4, 128.0f); wf32(xtel + 8, 64.0f); wf32(xtel + 12, 0.0f);
        db_sub(&b, "XTEL", xtel, 32);
        uint8_t pos[24]; memset(pos, 0, sizeof(pos));
        wf32(pos + 0, 0.0f); wf32(pos + 4, 256.0f); wf32(pos + 8, 0.0f);
        db_sub(&b, "DATA", pos, 24);
    }
    db_rec(&esm, "REFR", 0x00105001u, &b);

    /* Placed NPC ACHR for Doc Mitchell -> must inherit armor MODS->TXST override! */
    b.n = 0;
    db_sub_u32(&b, "NAME", FNV2_FORM_NPC_DOC_MITCHELL);
    { uint8_t pos[24] = {0}; wf32(pos, 64.0f); db_sub(&b, "DATA", pos, 24); }
    db_rec(&esm, "ACHR", 0x00105009u, &b);

    /* Exterior WRLD + Goodsprings CELL containing target DOOR REFR 0x00105002u + LAND + XMRK */
    b.n = 0; db_sub_str(&b, "FULL", "Mojave Wasteland");
    db_rec(&esm, "WRLD", FNV2_FORM_WORLD_MOJAVE, &b);

    b.n = 0;
    db_sub_str(&b, "FULL", "Goodsprings");
    { uint8_t xclc[12] = {0}; w32(xclc + 0, (uint32_t)-15); w32(xclc + 4, (uint32_t)-14); db_sub(&b, "XCLC", xclc, 12); }
    db_rec(&esm, "CELL", FNV2_FORM_CELL_GOODSPRINGS, &b);

    b.n = 0;
    db_sub_u32(&b, "NAME", 0x00050002u);
    { uint8_t pos[24] = {0}; wf32(pos, 128.0f); wf32(pos + 4, 64.0f); db_sub(&b, "DATA", pos, 24); }
    db_rec(&esm, "REFR", 0x00105002u, &b);

    /* LAND with BTXT (blue dirt) + ATXT/VTXT (yellow road ONLY in Quadrant 0!) */
    b.n = 0;
    {
        uint8_t vhgt[4 + 1089 + 3]; memset(vhgt, 0, sizeof(vhgt));
        wf32(vhgt, 10.0f);
        db_sub(&b, "VHGT", vhgt, (uint16_t)sizeof(vhgt));
        for (uint8_t q = 0; q < 4u; q++) {
            uint8_t btxt[8] = {0}; w32(btxt, 0x00127C6Fu); btxt[4] = q;
            db_sub(&b, "BTXT", btxt, 8);
        }
        uint8_t atxt[8] = {0}; w32(atxt, 0x00127C7Fu); atxt[4] = 0u; atxt[6] = 0u; /* Quadrant 0 only */
        db_sub(&b, "ATXT", atxt, 8);
        uint8_t vtxt[289 * 8]; memset(vtxt, 0, sizeof(vtxt));
        for (uint16_t idx = 0; idx < 289u; idx++) {
            w16(vtxt + idx * 8u, idx);
            wf32(vtxt + idx * 8u + 4u, 1.0f);
        }
        db_sub(&b, "VTXT", vtxt, (uint16_t)sizeof(vtxt));
    }
    db_rec(&esm, "LAND", 0x00106001u, &b);

    b.n = 0;
    db_sub(&b, "XMRK", NULL, 0);
    db_sub_str(&b, "FULL", "Goodsprings");
    { uint8_t pos[24] = {0}; wf32(pos, 100.0f); wf32(pos + 4, 200.0f); db_sub(&b, "DATA", pos, 24); }
    db_rec(&esm, "REFR", 0x00107001u, &b);

    /* QUST 1 + QUST 2 + DIAL + INFO with explicit QSTI pointing back to QUST 1! */
    b.n = 0; db_sub_str(&b, "FULL", "Ain't That a Kick in the Head");
    db_sub_str(&b, "NNAM", "Talk to Doc Mitchell");
    db_rec(&esm, "QUST", 0x00104C1Cu, &b);

    b.n = 0; db_sub_str(&b, "FULL", "Unrelated Quest");
    db_rec(&esm, "QUST", 0x00104C99u, &b);

    b.n = 0; db_sub_str(&b, "FULL", "Who are you?");
    db_rec(&esm, "DIAL", 0x00104C20u, &b);

    b.n = 0;
    db_sub_u32(&b, "QSTI", 0x00104C1Cu); /* Explicit quest link overrides cur_quest_id! */
    db_sub_u32(&b, "ANAM", FNV2_FORM_NPC_DOC_MITCHELL);
    db_sub_u32(&b, "TCLT", 0x00104C21u);
    db_sub_str(&b, "NAM1", "Whoa. Easy there. Easy. You've been out cold a couple of days now.");
    {
        uint8_t ctda[24]; memset(ctda, 0, sizeof(ctda));
        wf32(ctda + 4, 25.0f); w16(ctda + 8, 14u); w32(ctda + 12, 34u);
        db_sub(&b, "CTDA", ctda, 24);
    }
    db_rec(&esm, "INFO", 0x00104C30u, &b);

    b.n = 0;
    db_sub_str(&b, "FULL", "Doc Mitchell's Welcome Note");
    db_sub_str(&b, "TNAM", "Welcome back to the land of the living, Courier.");
    db_rec(&esm, "NOTE", 0x00104C40u, &b);

    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    fwrite(esm.d, 1, esm.n, fp);
    fclose(fp);
    free(esm.d); free(b.d);
}

/* Exact retail Gamebryo 20.2.0.7 (user_ver=11, user_ver2=34) NIF test:
 * - Unskinned NiTriStrips (4 verts, 1 strip -> 2 tris) BEFORE skinned NiTriShape
 *   (tests NiTriStripsData unpacking AND zero-init skin weights for earlier submesh!)
 * - Skinned NiTriShapeData with bs_uv=0x1001 (has_tangents = 2*nv*12B!)
 * - BSShaderPPLightingProperty with num_extra=1 (texture_set at offset 30+4=34!)
 * - NiStencilProperty exact 14-byte FNV user_ver2==34 layout (flags bits 10..11 == 3!)
 * - bhkBoxShape Havok collision box (adds 12 box triangles!) */
static uint8_t *make_test_nif_retail_v34(uint32_t *out_sz) {
    DynBuf b = {0};
    const char *hdr = "Gamebryo File Format, Version 20.2.0.7\n";
    db_push(&b, hdr, (uint32_t)strlen(hdr));
    uint8_t meta[17]; memset(meta, 0, sizeof(meta));
    w32(meta + 0, 0x14020007u); meta[4] = 1;
    w32(meta + 5, 11u); w32(meta + 9, 13u); w32(meta + 13, 34u);
    db_push(&b, meta, 17);
    uint8_t exp_empty[3] = {0, 0, 0};
    db_push(&b, exp_empty, 3);

    const char *btypes[12] = {
        "NiNode", "NiTriShape", "NiTriShapeData", "BSShaderPPLightingProperty",
        "BSShaderTextureSet", "NiAlphaProperty", "NiStencilProperty",
        "NiSkinInstance", "NiSkinData", "bhkBoxShape", "NiTriStrips", "NiTriStripsData"
    };
    uint8_t u16b[2]; w16(u16b, 12); db_push(&b, u16b, 2);
    for (int i = 0; i < 12; i++) {
        uint8_t l[4]; w32(l, (uint32_t)strlen(btypes[i]));
        db_push(&b, l, 4); db_push(&b, btypes[i], (uint32_t)strlen(btypes[i]));
    }
    /* 13 blocks:
     * 0:NiNode(Root), 1:NiNode(1stperson), 2:NiTriStrips(UnskinnedQuad), 3:NiTriStripsData,
     * 4:NiTriShape(SkinnedBody), 5:NiTriShapeData(+tangents), 6:BSShaderPPLightingProperty(num_extra=1),
     * 7:BSShaderTextureSet, 8:NiAlphaProperty, 9:NiStencilProperty(14B v34),
     * 10:NiSkinInstance, 11:NiSkinData, 12:bhkBoxShape */
    uint16_t bti[13] = {0, 0, 10, 11, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    for (int i = 0; i < 13; i++) { w16(u16b, bti[i]); db_push(&b, u16b, 2); }

    DynBuf blks[13]; memset(blks, 0, sizeof(blks));
    uint8_t m4[4]; w32(m4, 0xFFFFFFFFu);
    const char *strs[5] = { "Scene Root", "1stperson", "ArmorBuckle", "UpperBody", "Bip01 Spine" };

    /* Block 0: NiNode("Scene Root") children=[1, 2, 4] */
    {
        uint8_t d[74]; memset(d, 0, sizeof(d));
        w32(d + 0, 0u); w32(d + 8, 0xFFFFFFFFu); w16(d + 12, 14u);
        wf32(d + 26, 1.0f); wf32(d + 42, 1.0f); wf32(d + 58, 1.0f); wf32(d + 62, 1.0f);
        w32(d + 70, 0xFFFFFFFFu);
        db_push(&blks[0], d, 74);
        uint8_t ch[20]; w32(ch, 3u); w32(ch + 4, 1u); w32(ch + 8, 2u); w32(ch + 12, 4u); w32(ch + 16, 0u);
        db_push(&blks[0], ch, 20);
    }
    /* Block 1: NiNode("1stperson") excluded */
    {
        uint8_t d[74]; memset(d, 0, sizeof(d));
        w32(d + 0, 1u); w32(d + 8, 0xFFFFFFFFu); w16(d + 12, 14u);
        wf32(d + 26, 1.0f); wf32(d + 42, 1.0f); wf32(d + 58, 1.0f); wf32(d + 62, 1.0f);
        w32(d + 70, 0xFFFFFFFFu);
        db_push(&blks[1], d, 74);
        uint8_t ch[8] = {0}; db_push(&blks[1], ch, 8);
    }
    /* Block 2: Unskinned NiTriStrips("ArmorBuckle"), data=3, skin=-1 */
    {
        uint8_t d[70]; memset(d, 0, sizeof(d));
        w32(d + 0, 2u); w32(d + 8, 0xFFFFFFFFu); w16(d + 12, 14u);
        wf32(d + 26, 1.0f); wf32(d + 42, 1.0f); wf32(d + 58, 1.0f); wf32(d + 62, 1.0f);
        w32(d + 66, 0u);
        db_push(&blks[2], d, 70);
        uint8_t tail[16]; w32(tail, 0xFFFFFFFFu); w32(tail + 4, 3u); w32(tail + 8, 0xFFFFFFFFu); w32(tail + 12, 0u);
        db_push(&blks[2], tail, 16);
    }
    /* Block 3: NiTriStripsData (4 verts, 1 strip of length 4 -> 2 tris!) */
    {
        uint8_t g[9] = {0,0,0,0, 4,0, 0, 0, 1};
        db_push(&blks[3], g, 9);
        float vs[12] = { 0,0,0,  32,0,0,  0,0,32,  32,0,32 };
        for (int i = 0; i < 12; i++) { uint8_t t[4]; wf32(t, vs[i]); db_push(&blks[3], t, 4); }
        uint8_t bsflags[2]; w16(bsflags, 1u); db_push(&blks[3], bsflags, 2);
        uint8_t has_n = 0; db_push(&blks[3], &has_n, 1);
        uint8_t bsph[16] = {0}; wf32(bsph + 12, 64.0f); db_push(&blks[3], bsph, 16);
        uint8_t has_vc = 0; db_push(&blks[3], &has_vc, 1);
        float uvs[8] = { 0,0, 1,0, 0,1, 1,1 };
        for (int i = 0; i < 8; i++) { uint8_t t[4]; wf32(t, uvs[i]); db_push(&blks[3], t, 4); }
        uint8_t c2[2] = {0,0}; db_push(&blks[3], c2, 2);
        db_push(&blks[3], m4, 4);
        /* NiTriStripsData tail: u16 num_tris=2, u16 num_strips=1, u16 strip_lens[1]=4, u8 has_pts=1, u16 pts[4]={0,1,2,3} */
        uint8_t st[15];
        w16(st + 0, 2u); w16(st + 2, 1u); w16(st + 4, 4u); st[6] = 1u;
        w16(st + 7, 0u); w16(st + 9, 1u); w16(st + 11, 2u); w16(st + 13, 3u);
        db_push(&blks[3], st, 15);
    }
    /* Block 4: Skinned NiTriShape("UpperBody") props=[6,8,9], data=5, skin=10 */
    {
        uint8_t d[70]; memset(d, 0, sizeof(d));
        w32(d + 0, 3u); w32(d + 8, 0xFFFFFFFFu); w16(d + 12, 14u);
        wf32(d + 26, 1.0f); wf32(d + 42, 1.0f); wf32(d + 58, 1.0f); wf32(d + 62, 1.0f);
        w32(d + 66, 3u);
        db_push(&blks[4], d, 70);
        uint8_t pr[12]; w32(pr, 6u); w32(pr + 4, 8u); w32(pr + 8, 9u);
        db_push(&blks[4], pr, 12);
        uint8_t tail[16]; w32(tail, 0xFFFFFFFFu); w32(tail + 4, 5u); w32(tail + 8, 10u); w32(tail + 12, 0u);
        db_push(&blks[4], tail, 16);
    }
    /* Block 5: NiTriShapeData WITH has_tangents (bs_uv = 0x1001!) -> 3 verts + normals + tangents + bitangents! */
    {
        uint8_t g[9] = {0,0,0,0, 3,0, 0, 0, 1};
        db_push(&blks[5], g, 9);
        float vs[9] = { 0.0f, 0.0f, 0.0f,  64.0f, 0.0f, 0.0f,  0.0f, 0.0f, 110.0f };
        for (int i = 0; i < 9; i++) { uint8_t t[4]; wf32(t, vs[i]); db_push(&blks[5], t, 4); }
        uint8_t bsflags[2]; w16(bsflags, 0x1001u); db_push(&blks[5], bsflags, 2); /* 1 UV + has_tangents! */
        uint8_t has_n = 1; db_push(&blks[5], &has_n, 1);
        float ns[9] = { 0, -1, 0,  0, -1, 0,  0, -1, 0 };
        for (int i = 0; i < 9; i++) { uint8_t t[4]; wf32(t, ns[i]); db_push(&blks[5], t, 4); }
        /* 2 * 3 * 12 = 72 bytes of tangents + bitangents! */
        uint8_t tang[72]; memset(tang, 0, sizeof(tang)); db_push(&blks[5], tang, 72);
        uint8_t bsph[16] = {0}; wf32(bsph + 12, 128.0f); db_push(&blks[5], bsph, 16);
        uint8_t has_vc = 0; db_push(&blks[5], &has_vc, 1);
        float uvs[6] = { 0.0f, 0.0f,  1.0f, 0.0f,  0.0f, 1.0f };
        for (int i = 0; i < 6; i++) { uint8_t t[4]; wf32(t, uvs[i]); db_push(&blks[5], t, 4); }
        uint8_t c2[2] = {0,0}; db_push(&blks[5], c2, 2);
        db_push(&blks[5], m4, 4);
        uint8_t nt[2]; w16(nt, 1u); db_push(&blks[5], nt, 2);
        uint8_t ntp[4]; w32(ntp, 3u); db_push(&blks[5], ntp, 4);
        uint8_t has_t = 1; db_push(&blks[5], &has_t, 1);
        uint8_t idx[6]; w16(idx, 0); w16(idx + 2, 1); w16(idx + 4, 2);
        db_push(&blks[5], idx, 6);
        db_push(&blks[5], c2, 2);
    }
    /* Block 6: BSShaderPPLightingProperty (EXACT FNV layout: NiObjectNET with num_extra=1 -> 16B, BSShaderProperty 18B -> texset at offset 34!) */
    {
        uint8_t d[40]; memset(d, 0, sizeof(d));
        w32(d + 0, 0xFFFFFFFFu); /* name */
        w32(d + 4, 1u);          /* num_extra = 1 */
        w32(d + 8, 0xFFFFFFFFu); /* extra[0] */
        w32(d + 12, 0xFFFFFFFFu);/* controller */
        w16(d + 16, 1u);         /* BSShaderProperty.flags */
        w32(d + 18, 1u);         /* shader_type */
        w32(d + 22, 0u);         /* shader_flags */
        w32(d + 26, 0u);         /* shader_flags2 */
        wf32(d + 30, 1.0f);      /* envmap_scale */
        w32(d + 34, 7u);         /* texture_set_ref = block 7! */
        db_push(&blks[6], d, 38);
    }
    /* Block 7: BSShaderTextureSet */
    {
        const char *t0 = "textures\\armor\\vaultsuit\\outfitm_101.dds";
        uint8_t nt[4]; w32(nt, 1u); db_push(&blks[7], nt, 4);
        uint8_t sl[4]; w32(sl, (uint32_t)strlen(t0)); db_push(&blks[7], sl, 4);
        db_push(&blks[7], t0, (uint32_t)strlen(t0));
    }
    /* Block 8: NiAlphaProperty */
    {
        uint8_t d[15]; memset(d, 0, sizeof(d));
        w32(d + 0, 0xFFFFFFFFu); w32(d + 8, 0xFFFFFFFFu);
        w16(d + 12, 0x12EDu); d[14] = 128u;
        db_push(&blks[8], d, 15);
    }
    /* Block 9: NiStencilProperty EXACT 14-byte FNV user_ver2==34 layout (draw_mode=3 in bits 10..11 of flags!) */
    {
        uint8_t d[14]; memset(d, 0, sizeof(d));
        w32(d + 0, 0xFFFFFFFFu); w32(d + 4, 0u); w32(d + 8, 0xFFFFFFFFu);
        w16(d + 12, (uint16_t)(3u << 10));
        db_push(&blks[9], d, 14);
    }
    /* Block 10: NiSkinInstance */
    {
        uint8_t d[32]; memset(d, 0, sizeof(d));
        w32(d + 0, 11u); w32(d + 4, 0xFFFFFFFFu); w32(d + 8, 0u);
        w32(d + 12, 4u);
        db_push(&blks[10], d, 32);
    }
    /* Block 11: NiSkinData — vertex 0 has 4 weights, vertex 1 has 0 weights */
    {
        uint8_t d[57]; memset(d, 0, sizeof(d));
        wf32(d + 0, 1.0f); wf32(d + 16, 1.0f); wf32(d + 32, 1.0f); wf32(d + 48, 1.0f);
        w32(d + 52, 4u); d[56] = 1u;
        db_push(&blks[11], d, 57);
        float bw[4] = { 0.45f, 0.30f, 0.15f, 0.10f };
        for (int bi = 0; bi < 4; bi++) {
            uint8_t bd[70]; memset(bd, 0, sizeof(bd));
            wf32(bd + 0, 1.0f); wf32(bd + 16, 1.0f); wf32(bd + 32, 1.0f); wf32(bd + 48, 1.0f);
            w16(bd + 68, (bi == 0) ? 2u : 1u);
            db_push(&blks[11], bd, 70);
            uint8_t vw[6]; w16(vw, 0u); wf32(vw + 2, bw[bi]); db_push(&blks[11], vw, 6);
            if (bi == 0) { w16(vw, 2u); wf32(vw + 2, 1.0f); db_push(&blks[11], vw, 6); }
        }
    }
    /* Block 12: bhkBoxShape (material u32 + radius f32 + unused 8B + half_extents 3*f32 + pad 4B = 32B) */
    {
        uint8_t d[32]; memset(d, 0, sizeof(d));
        w32(d + 0, 1u); wf32(d + 4, 0.1f);
        wf32(d + 16, 1.0f); wf32(d + 20, 1.0f); wf32(d + 24, 2.0f);
        db_push(&blks[12], d, 32);
    }

    for (int i = 0; i < 13; i++) { uint8_t sz4[4]; w32(sz4, blks[i].n); db_push(&b, sz4, 4); }
    {
        uint8_t st[8]; w32(st, 5u); w32(st + 4, 32u); db_push(&b, st, 8);
        for (int i = 0; i < 5; i++) {
            uint8_t l[4]; w32(l, (uint32_t)strlen(strs[i]));
            db_push(&b, l, 4); db_push(&b, strs[i], (uint32_t)strlen(strs[i]));
        }
        uint8_t ng[4] = {0}; db_push(&b, ng, 4);
    }
    for (int i = 0; i < 13; i++) { db_push(&b, blks[i].d, blks[i].n); free(blks[i].d); }
    *out_sz = b.n;
    return b.d;
}

/* Build a minimal .kf with a NiTransformData translation key (ty = 0.75m) */
static uint8_t *make_test_kf(uint32_t *out_sz) {
    DynBuf b = {0};
    const char *hdr = "Gamebryo File Format, Version 20.2.0.7\n";
    db_push(&b, hdr, (uint32_t)strlen(hdr));
    const char *tag = "NiControllerSequence";
    db_push(&b, tag, (uint32_t)strlen(tag));
    const char *td = "FNV2KFKEY";
    db_push(&b, td, (uint32_t)strlen(td));
    uint8_t k[16];
    w32(k + 0, 0u);     /* bone 0 */
    wf32(k + 4, 0.0f);  /* tx */
    wf32(k + 8, 0.75f); /* ty */
    wf32(k + 12, 0.0f); /* tz */
    db_push(&b, k, 16);
    *out_sz = b.n;
    return b.d;
}

int main(void) {
    const char *dir = "/tmp/fnv2_comp_test";
    mkdir(dir, 0755);
    char bsa_path[256], esm_path[256];
    snprintf(bsa_path, sizeof(bsa_path), "%s/Fallout - Textures.bsa", dir);
    snprintf(esm_path, sizeof(esm_path), "%s/FalloutNV.esm", dir);
    write_test_bsa(bsa_path);
    write_test_esm(esm_path);

    /* 1. BSA case-insensitive lookup */
    BsaPool pool;
    assert(bsa_pool_open(&pool, dir) == 0);
    uint8_t *dds_buf = NULL; uint32_t dds_sz = 0;
    assert(bsa_pool_read(&pool, "TEXTURES\\ARMOR\\VAULTSUIT21\\OUTFITM_21.DDS", &dds_buf, &dds_sz) == 0);
    assert(dds_sz > 128u && memcmp(dds_buf, "DDS ", 4) == 0);

    /* 2. ESM parser: XTEL door REFR->CELL (#1), RACE/NPC_/CREA/MISC/KEYM/MO3S (#2), INFO QSTI (#25) */
    EsmDatabase db;
    assert(esm_load_order(&db, dir) == 0);
    assert(db.race_count >= 1u);
    assert(db.npc_count >= 1u);
    assert(esm_find_item(&db, 0x00130001u) != NULL); /* MISC */
    assert(esm_find_item(&db, 0x00130002u) != NULL); /* KEYM */
    const EsmItemDef *fv21 = esm_find_item(&db, 0x00127C71u); /* MO3S female override */
    assert(fv21 != NULL && fv21->rec.txst_override_id != 0u);
    assert(esm_find_base(&db, 0x00090001u) != NULL); /* CREA */

    /* Critical #1: XTEL door REFR 0x00105002 -> resolved to Goodsprings CELL! */
    int found_xtel = 0, found_npc_txst = 0;
    for (uint32_t ci = 0; ci < db.cell_count; ci++) {
        if (db.cells[ci].hdr.cell_form_id == FNV2_FORM_CELL_DOC_MITCHELL) {
            for (uint32_t ri = 0; ri < db.cells[ci].ref_count; ri++) {
                const Fnv2CellRef *rf = &db.cells[ci].refs[ri];
                if (rf->form_id == 0x00105001u) {
                    assert(rf->xtel_dest_cell == FNV2_FORM_CELL_GOODSPRINGS);
                    found_xtel = 1;
                }
                if (rf->form_id == 0x00105009u) {
                    assert(rf->kind == FNV2_REF_NPC);
                    assert(rf->txst_override_id != 0u);
                    found_npc_txst = 1;
                }
            }
        }
    }
    assert(found_xtel == 1);
    assert(found_npc_txst == 1);

    /* INFO.QSTI must link back to QUST 0x00104C1C, not unrelated QUST 0x00104C99 */
    assert(db.dial_count >= 1u && db.dials[0].quest_form_id == 0x00104C1Cu);

    /* 3. Retail Gamebryo v34 NIF: NiTriStrips + has_tangents + BSShaderPPLightingProperty(num_extra=1, off=34) + 14B NiStencilProperty + zero-init mixed skin weights + bhkBoxShape! */
    uint32_t nif_sz = 0;
    uint8_t *nif_bytes = make_test_nif_retail_v34(&nif_sz);
    CompiledModel cm;
    assert(nif_compile_to_pmdl(nif_bytes, nif_sz, &pool, 2400u, &cm) == 0);
    assert(cm.hdr.submesh_count == 2u); /* NiTriStrips quad + NiTriShape body */
    assert(cm.hdr.vertex_count == 7u);
    assert(cm.hdr.index_count == 9u);   /* 2 tris (6 idx) from strip + 1 tri (3 idx) from shape */
    /* Submesh 1 (skinned body) properties must parse exact v34 offsets! */
    assert(cm.submeshes[1].alpha_mode == FNV2_ALPHA_TEST && cm.submeshes[1].alpha_threshold == 128u);
    assert(cm.submeshes[1].double_sided == 1u);
    assert(strstr(cm.submesh_tex_paths[1], "outfitm_101.dds") != NULL && cm.submeshes[1].tex_id != 0u);
    /* Mixed unskinned+skinned weights: earlier submesh verts 0..3 must be validly initialized (root bone 0, w0=255, w1=0), NOT heap garbage! */
    assert(cm.hdr.skin_weight_count == 7u);
    for (uint32_t i = 0; i < 4u; i++) {
        assert(cm.weights[i].b0 == 0u && cm.weights[i].w0 == 255u && cm.weights[i].w1 == 0u);
    }
    assert((uint32_t)cm.weights[4].w0 + (uint32_t)cm.weights[4].w1 == 255u);
    assert(cm.weights[5].b0 == 0u && cm.weights[5].w0 == 255u && cm.weights[5].w1 == 0u);
    /* bhkBoxShape contributes 12 Havok collision tris (plus visual tris >= 12) */
    assert(cm.hdr.col_tri_count >= 12u);
    compiled_model_free(&cm);

    /* Large-submesh decimation (max_verts=5 on 7-vert NIF must decimate rather than drop all!) */
    assert(nif_compile_to_pmdl(nif_bytes, nif_sz, &pool, 5u, &cm) == 0);
    assert(cm.hdr.vertex_count <= 5u && cm.hdr.index_count >= 3u);
    compiled_model_free(&cm);
    free(nif_bytes);

    /* 4. KF animation compiler: parses keyframe data when present */
    uint32_t kf_sz = 0; uint8_t *kf_bytes = make_test_kf(&kf_sz);
    CompiledAnim ca;
    assert(kf_compile_to_panm(kf_bytes, kf_sz, 0, &ca) == 0);
    assert(ca.hdr.magic == FNV2_MAGIC_PANM && ca.keys[0].ty > 0.5f);
    compiled_anim_free(&ca);
    free(kf_bytes);

    /* 5. Uncompressed BGRA DDS must preserve RED channel (not swap to blue!) */
    uint32_t bgra_sz = 0; uint8_t *bgra = make_test_dds_bgra_red(&bgra_sz);
    CompiledTex ct_red;
    assert(tex_compile_dds_to_ptex(bgra, bgra_sz, 64u, 0, &ct_red) == 0);
    const uint32_t *rclut = (const uint32_t *)ct_red.payload;
    uint8_t rslot = ct_red.payload[1024u];
    uint32_t rcol = rclut[rslot];
    assert((rcol & 0xFFu) > 200u && ((rcol >> 16) & 0xFFu) < 50u); /* R > 200, B < 50 */
    compiled_tex_free(&ct_red);
    free(bgra);

    /* 6. LAND ATXT/VTXT quadrant splatting: Q0 (yellow road) MUST differ markedly from Q3 (blue dirt)! */
    CompiledTex land_tex;
    assert(tex_bake_land_cell_ptex(&db.lands[0], &db, &pool, &land_tex) == 0);
    const uint32_t *lclut = (const uint32_t *)land_tex.payload;
    /* Unswizzle sample pixels in Q0 (x=16,y=16) vs Q3 (x=112,y=112) by checking tile offsets */
    uint32_t q0_tile = ((16u / 8u) * (128u / 16u) + (16u / 16u)) * 128u;
    uint32_t q3_tile = ((112u / 8u) * (128u / 16u) + (112u / 16u)) * 128u;
    uint32_t c_q0 = lclut[land_tex.payload[1024u + q0_tile]];
    uint32_t c_q3 = lclut[land_tex.payload[1024u + q3_tile]];
    int q0_r = (int)(c_q0 & 0xFFu), q0_b = (int)((c_q0 >> 16) & 0xFFu);
    int q3_r = (int)(c_q3 & 0xFFu), q3_b = (int)((c_q3 >> 16) & 0xFFu);
    assert(q0_r > q0_b + 60); /* Q0 is bright yellow (R >> B) */
    assert(q3_b > q3_r + 60); /* Q3 is deep blue (B >> R) */
    compiled_tex_free(&land_tex);

    free(dds_buf);
    esm_database_free(&db);
    bsa_pool_close(&pool);
    printf("ALL PIPELINE COMPILER TESTS PASSED (BSA/ESM-XTEL-NPC/NIF-V34/KF/BGRA/LAND-SPLAT)\n");
    return 0;
}
