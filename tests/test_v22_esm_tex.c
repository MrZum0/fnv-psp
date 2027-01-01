#define _POSIX_C_SOURCE 200809L
#include "pipeline.h"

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

/* Real OS fs/DLC helpers needed when linking {bsa,esm,tex}_tool.c standalone without pipeline_main.c */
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

static void write_solid_bgra_dds(const char *path, uint8_t r, uint8_t g, uint8_t bl, uint8_t a) {
    uint8_t hdr[128];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "DDS ", 4);
    uint32_t w32;
    w32 = 124; memcpy(hdr + 4, &w32, 4);
    w32 = 0x00021007u; memcpy(hdr + 8, &w32, 4);
    w32 = 16; memcpy(hdr + 12, &w32, 4); /* height */
    w32 = 16; memcpy(hdr + 16, &w32, 4); /* width */
    w32 = 64; memcpy(hdr + 20, &w32, 4); /* pitch */
    w32 = 32; memcpy(hdr + 76, &w32, 4); /* ddpf.size */
    w32 = 0x41u; memcpy(hdr + 80, &w32, 4); /* DDPF_RGB | DDPF_ALPHAPIXELS */
    w32 = 32; memcpy(hdr + 88, &w32, 4); /* bpp */
    w32 = 0x00FF0000u; memcpy(hdr + 92, &w32, 4); /* R mask (BGRA!) */
    w32 = 0x0000FF00u; memcpy(hdr + 96, &w32, 4); /* G mask */
    w32 = 0x000000FFu; memcpy(hdr + 100, &w32, 4); /* B mask */
    w32 = 0xFF000000u; memcpy(hdr + 104, &w32, 4); /* A mask */

    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
    uint8_t px[4] = { bl, g, r, a }; /* BGRA byte order! */
    for (int i = 0; i < 16 * 16; i++) assert(fwrite(px, 1, 4, fp) == 4);
    fclose(fp);
}

static char *read_ptxt_str(const char *ptxt_path, uint32_t id) {
    if (id == UINT32_MAX) return NULL;
    FILE *fp = fopen(ptxt_path, "rb");
    assert(fp != NULL);
    FnvPspPtxtHeader h;
    assert(fread(&h, 1, sizeof(h), fp) == sizeof(h));
    assert(h.version == FNVPSP_FMT_VERSION && id < h.string_count);
    uint32_t off = 0;
    fseek(fp, (long)(sizeof(h) + id * sizeof(uint32_t)), SEEK_SET);
    assert(fread(&off, sizeof(uint32_t), 1, fp) == 1);
    fseek(fp, (long)(sizeof(h) + h.string_count * sizeof(uint32_t) + off), SEEK_SET);
    char *s = (char *)calloc(256, 1);
    size_t n = fread(s, 1, 255, fp);
    s[n] = '\0';
    fclose(fp);
    return s;
}

int main(void) {
    /* 1. Deterministic BSA load order */
    assert(bsa_compare_load_order("Fallout - Textures.bsa", "Fallout - Textures2.bsa") < 0);
    assert(bsa_compare_load_order("Fallout - Textures2.bsa", "DeadMoney - Main.bsa") < 0);
    assert(bsa_compare_load_order("DeadMoney - Main.bsa", "HonestHearts - Main.bsa") < 0);
    assert(bsa_compare_load_order("OldWorldBlues - Main.bsa", "LonesomeRoad - Main.bsa") < 0);

    assert(system("rm -rf /tmp/fnv22_esm_test && mkdir -p /tmp/fnv22_esm_test/assets/textures/landscape /tmp/fnv22_esm_test/out") == 0);

    /* 2. Review Focus #2: BGRA8888 DDS decoding preserves true R/B channels (no red/blue swap!) */
    const char *red_dds  = "/tmp/fnv22_esm_test/assets/textures/landscape/red_sand.dds";
    const char *blue_dds = "/tmp/fnv22_esm_test/assets/textures/landscape/road_asphalt.dds";
    const char *red_ptex = "/tmp/fnv22_esm_test/out/red_test.ptex";
    write_solid_bgra_dds(red_dds, 240, 20, 10, 255);
    write_solid_bgra_dds(blue_dds, 30, 40, 220, 255);
    TexConvertStats ts;
    assert(tex_convert_dds_to_ptex_ex(red_dds, red_ptex, 64, FNVPSP_PSM_T8, 1, 0, 0, 1, 0, &ts) == 0);
    assert(ts.avg_r > 210 && ts.avg_b < 30);

    /* 3. Synthetic FalloutNV.esm covering TXST, MODS->TXST Vault 21, RACE, NPC_, CREA NIFZ,
     *    2 WRLDs + LAND VHGT/BTXT/ATXT/VTXT, 2 interior CELLs linked via XTEL, CONT XLOC/XOWN, 60 REFRs */
    Buf esm = {0};
    Buf s = {0};
    bu32(&s, 0); brec(&esm, "TES4", 0, 0, &s); s.n = 0;

    /* TXST 0x10D8DE (Vault 21), 0x200001 (sand), 0x200002 (road) */
    bsubstr(&s, "EDID", "Vault21SuitTXST"); bsubstr(&s, "TX00", "armor\\vault21\\vault21suit.dds");
    brec(&esm, "TXST", 0x0010D8DEu, 0, &s); s.n = 0;
    bsubstr(&s, "EDID", "MojaveSandTXST"); bsubstr(&s, "TX00", "landscape\\red_sand.dds");
    brec(&esm, "TXST", 0x00200001u, 0, &s); s.n = 0;
    bsubstr(&s, "EDID", "MojaveRoadTXST"); bsubstr(&s, "TX00", "landscape\\road_asphalt.dds");
    brec(&esm, "TXST", 0x00200002u, 0, &s); s.n = 0;

    /* LTEX 0x300001 -> TXST 0x200001 (sand), 0x300002 -> TXST 0x200002 (road) */
    { uint32_t tx = 0x00200001u; bsub(&s, "TNAM", &tx, 4); brec(&esm, "LTEX", 0x00300001u, 0, &s); s.n = 0; }
    { uint32_t tx = 0x00200002u; bsub(&s, "TNAM", &tx, 4); brec(&esm, "LTEX", 0x00300002u, 0, &s); s.n = 0; }

    /* ARMO Vault 21 Jumpsuit 0x0010D8DF: MODL=_go, MOD2=outfitm.nif, MO2S slot 0 -> TXST 0x10D8DE */
    bsubstr(&s, "EDID", "OutfitVault21");
    bsubstr(&s, "FULL", "Vault 21 Jumpsuit");
    bsubstr(&s, "MODL", "armor\\vault01\\outfit_go.nif");
    bsubstr(&s, "MOD2", "armor\\vault01\\outfitm.nif");
    {
        Buf mods = {0};
        bu32(&mods, 1u); /* count */
        const char *sname = "UpperBody:0";
        bu32(&mods, (uint32_t)strlen(sname)); bw(&mods, sname, strlen(sname));
        bu32(&mods, 0x0010D8DEu); /* TXST FormID */
        bu32(&mods, 0u);          /* 3D index = submesh 0 */
        bsub(&s, "MO2S", mods.d, (uint16_t)mods.n);
        free(mods.d);
    }
    brec(&esm, "ARMO", 0x0010D8DFu, 0, &s); s.n = 0;

    /* WEAP 9mm Pistol 0x000E3778 */
    bsubstr(&s, "FULL", "9mm Pistol");
    bsubstr(&s, "MODL", "weapons\\1handpistol\\9mmpistol.nif");
    brec(&esm, "WEAP", 0x000E3778u, 0, &s); s.n = 0;

    /* RACE Caucasian 0x00000019 */
    bsubstr(&s, "EDID", "Caucasian");
    bsubstr(&s, "MODL", "characters\\head\\headhuman.nif");
    brec(&esm, "RACE", 0x00000019u, 0, &s); s.n = 0;

    /* NPC_ Doc Mitchell 0x00104C22 */
    bsubstr(&s, "FULL", "Doc Mitchell");
    { uint32_t r = 0x00000019u; bsub(&s, "RNAM", &r, 4); }
    { uint32_t c1[2] = { 0x0010D8DFu, 1u }; bsub(&s, "CNTO", c1, 8); }
    { uint32_t c2[2] = { 0x000E3778u, 1u }; bsub(&s, "CNTO", c2, 8); }
    brec(&esm, "NPC_", 0x00104C22u, 0, &s); s.n = 0;

    /* CREA Gecko 0x00108001 with MODL skeleton + NIFZ body mesh */
    bsubstr(&s, "FULL", "Mojave Gecko");
    bsubstr(&s, "MODL", "creatures\\gecko\\skeleton.nif");
    { const char nz[] = "nvgecko.nif\0"; bsub(&s, "NIFZ", nz, sizeof(nz)); }
    brec(&esm, "CREA", 0x00108001u, 0, &s); s.n = 0;

    /* STAT wall piece 0x00400001 & CONT safe 0x00400002 & DOOR 0x00400003 */
    bsubstr(&s, "MODL", "architecture\\goodsprings\\gs_house_int_room01.nif");
    brec(&esm, "STAT", 0x00400001u, 0, &s); s.n = 0;
    bsubstr(&s, "FULL", "Medical Safe");
    bsubstr(&s, "MODL", "clutter\\safe\\floorsafe01.nif");
    brec(&esm, "CONT", 0x00400002u, 0, &s); s.n = 0;
    bsubstr(&s, "FULL", "Basement Door");
    bsubstr(&s, "MODL", "architecture\\goodsprings\\gs_door01.nif");
    brec(&esm, "DOOR", 0x00400003u, 0, &s); s.n = 0;

    /* Two interior CELLs linked by XTEL (DocMitchellsHouse 0x104C1C with 60 REFRs -> TestBasement 0x104C1D) */
    {
        uint8_t cflag = 1u;
        bsubstr(&s, "EDID", "DocMitchellsHouse"); bsubstr(&s, "FULL", "Doc Mitchell's House");
        bsub(&s, "DATA", &cflag, 1);
        brec(&esm, "CELL", 0x00104C1Cu, 0, &s); s.n = 0;

        Buf ckids = {0};
        /* Door REFR 0x00500001 linking via XTEL to target door REFR 0x00509999 in TestBasement */
        {
            uint32_t base = 0x00400003u; bsub(&s, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, 140.0f); bf32(&d, 70.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 1.57f);
            bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
            Buf xt = {0}; bu32(&xt, 0x00509999u); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 0);
            bsub(&s, "XTEL", xt.d, (uint16_t)xt.n); free(xt.d);
            brec(&ckids, "REFR", 0x00500001u, 0, &s); s.n = 0;
        }
        /* Locked owned CONT REFR 0x00500002 */
        {
            uint32_t base = 0x00400002u; bsub(&s, "NAME", &base, 4);
            uint8_t xloc[12] = { 50, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }; bsub(&s, "XLOC", xloc, 12);
            uint32_t own = 0x00104C22u; bsub(&s, "XOWN", &own, 4);
            Buf d = {0}; bf32(&d, 70.0f); bf32(&d, 0.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
            brec(&ckids, "REFR", 0x00500002u, 0, &s); s.n = 0;
        }
        /* 58 more STAT REFRs (total 60 in cell!) */
        for (uint32_t k = 0; k < 58u; k++) {
            uint32_t base = 0x00400001u; bsub(&s, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, (float)k * 10.0f); bf32(&d, 0.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
            brec(&ckids, "REFR", 0x00500010u + k, 0, &s); s.n = 0;
        }
        bgrup(&esm, 0x00104C1Cu, 6, &ckids); free(ckids.d);

        bsubstr(&s, "EDID", "TestBasement"); bsubstr(&s, "FULL", "Clinic Basement");
        bsub(&s, "DATA", &cflag, 1);
        brec(&esm, "CELL", 0x00104C1Du, 0, &s); s.n = 0;
        Buf bkids = {0};
        uint32_t base = 0x00400003u; bsub(&s, "NAME", &base, 4);
        Buf d = {0}; bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
        bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
        brec(&bkids, "REFR", 0x00509999u, 0, &s); s.n = 0;
        bgrup(&esm, 0x00104C1Du, 6, &bkids); free(bkids.d);
    }

    /* Two WRLDs (WastelandNV 0x000DA726 + Zion 0x02001000) each with exterior CELL + LAND VHGT/BTXT/ATXT/VTXT */
    const uint32_t wrlds[2] = { 0x000DA726u, 0x02001000u };
    for (int wi = 0; wi < 2; wi++) {
        bsubstr(&s, "FULL", wi == 0 ? "Mojave Wasteland" : "Zion Canyon");
        brec(&esm, "WRLD", wrlds[wi], 0, &s); s.n = 0;
        Buf wkids = {0};
        uint8_t cflag = 0u;
        int32_t xclc[2] = { -14, -11 };
        bsub(&s, "XCLC", xclc, 8); bsub(&s, "DATA", &cflag, 1);
        uint32_t cfid = 0x00600000u + (uint32_t)wi;
        brec(&wkids, "CELL", cfid, 0, &s); s.n = 0;

        Buf lkids = {0};
        uint8_t vhgt[4 + 33 * 33]; memset(vhgt, 0, sizeof(vhgt));
        float h0 = wi == 0 ? 10.0f : 40.0f; memcpy(vhgt, &h0, 4);
        bsub(&s, "VHGT", vhgt, sizeof(vhgt));
        /* BTXT quad 0..3 -> LTEX 0x300001 (red sand), ATXT quad 0 -> LTEX 0x300002 (blue road) + VTXT */
        for (uint8_t q = 0; q < 4; q++) {
            uint8_t btxt[8] = {0};
            uint32_t lt = 0x00300001u; memcpy(btxt, &lt, 4); btxt[4] = q;
            bsub(&s, "BTXT", btxt, 8);
        }
        {
            uint8_t atxt[8] = {0};
            uint32_t lt = 0x00300002u; memcpy(atxt, &lt, 4); atxt[4] = 0; /* quad 0 */
            bsub(&s, "ATXT", atxt, 8);
            Buf vt = {0};
            for (uint16_t pi = 0; pi < 289; pi++) { bu16(&vt, pi); bu16(&vt, 0); bf32(&vt, 0.5f); }
            bsub(&s, "VTXT", vt.d, (uint16_t)vt.n); free(vt.d);
        }
        brec(&lkids, "LAND", 0x00700000u + (uint32_t)wi, 0, &s); s.n = 0;
        bgrup(&wkids, cfid, 6, &lkids); free(lkids.d);
        bgrup(&esm, wrlds[wi], 1, &wkids); free(wkids.d);
    }

    const char *esm_path = "/tmp/fnv22_esm_test/FalloutNV.esm";
    FILE *ef = fopen(esm_path, "wb"); assert(ef != NULL);
    assert(fwrite(esm.d, 1, esm.n, ef) == esm.n);
    fclose(ef); free(esm.d);

    PipelineStats st; memset(&st, 0, sizeof(st));
    const char *esms[1] = { esm_path };
    assert(esm_build_index_ex(esms, 1, "/tmp/fnv22_esm_test/assets", "/tmp/fnv22_esm_test/out", &st) == 0);

    const char *ptxt_p = "/tmp/fnv22_esm_test/out/strings.ptxt";

    /* Verify world_assets.pmap v2: Vault 21 TXST swap, CREA NIFZ, NPC_ gear/race */
    FILE *fm = fopen("/tmp/fnv22_esm_test/out/world_assets.pmap", "rb"); assert(fm != NULL);
    FnvPspPmapHeader mh; assert(fread(&mh, 1, sizeof(mh), fm) == sizeof(mh));
    assert(mh.magic == FNVPSP_MAGIC_PMAP && mh.version == FNVPSP_FMT_VERSION && mh.entry_count >= 5u);
    int found_v21 = 0, found_gecko = 0, found_doc = 0;
    for (uint32_t i = 0; i < mh.entry_count; i++) {
        FnvPspAssetMapEntry e; assert(fread(&e, 1, sizeof(e), fm) == sizeof(e));
        if (e.form_id == 0x0010D8DFu) {
            char *mdl = read_ptxt_str(ptxt_p, e.model_str_id);
            char *tx  = read_ptxt_str(ptxt_p, e.txst_diffuse_str_id);
            assert(mdl && strstr(mdl, "outfitm.pmdl") != NULL); /* MOD2 biped preferred over _go! */
            assert(tx  && strstr(tx, "vault21suit.ptex") != NULL);
            assert(e.txst_submesh_slot == 0u);
            free(mdl); free(tx);
            found_v21 = 1;
        } else if (e.form_id == 0x00108001u) {
            char *mdl = read_ptxt_str(ptxt_p, e.model_str_id);
            assert(mdl && strstr(mdl, "creatures/gecko/nvgecko.pmdl") != NULL);
            free(mdl);
            found_gecko = 1;
        } else if (e.form_id == 0x00104C22u) {
            char *hd = read_ptxt_str(ptxt_p, e.head_str_id);
            assert(e.race_form_id == 0x00000019u);
            assert(e.armor_form_id == 0x0010D8DFu);
            assert(e.weapon_form_id == 0x000E3778u);
            assert(hd && strstr(hd, "headhuman.pmdl") != NULL);
            free(hd);
            found_doc = 1;
        }
    }
    fclose(fm);
    assert(found_v21 && found_gecko && found_doc);

    /* Verify indexed cell_refs.pref FnvPspCellSpan directory (>= 60 refs, lock_level=50, owned=1, XTEL->0x104C1D) */
    FILE *fr = fopen("/tmp/fnv22_esm_test/out/cell_refs.pref", "rb"); assert(fr != NULL);
    FnvPspPrefHeader ph; assert(fread(&ph, 1, sizeof(ph), fr) == sizeof(ph));
    assert(ph.magic == FNVPSP_MAGIC_PREF && ph.version == FNVPSP_FMT_VERSION && ph.span_count >= 2u);
    int found_doc_span = 0;
    FnvPspCellSpan doc_span; memset(&doc_span, 0, sizeof(doc_span));
    fseek(fr, (long)ph.span_offset, SEEK_SET);
    for (uint32_t i = 0; i < ph.span_count; i++) {
        FnvPspCellSpan sp; assert(fread(&sp, 1, sizeof(sp), fr) == sizeof(sp));
        if (sp.cell_form_id == 0x00104C1Cu) { doc_span = sp; found_doc_span = 1; }
    }
    assert(found_doc_span && doc_span.ref_count == 60u);
    int saw_locked_cont = 0, saw_xtel_door = 0;
    fseek(fr, (long)(ph.refs_offset + doc_span.first_ref_idx * sizeof(FnvPspCellRef)), SEEK_SET);
    for (uint32_t i = 0; i < doc_span.ref_count; i++) {
        FnvPspCellRef r; assert(fread(&r, 1, sizeof(r), fr) == sizeof(r));
        if (r.ref_form_id == 0x00500002u) { assert(r.lock_level == 50u && r.owned == 1u && r.kind == FNVPSP_REF_KIND_CONT); saw_locked_cont = 1; }
        if (r.ref_form_id == 0x00500001u) { assert(r.kind == FNVPSP_REF_KIND_DOOR && r.dest_form_id == 0x00104C1Du); saw_xtel_door = 1; }
    }
    fclose(fr);
    assert(saw_locked_cont && saw_xtel_door);

    /* Verify multi-worldspace mojave_land.plnd & baked 1-pass land_tiles .ptex */
    FILE *fl = fopen("/tmp/fnv22_esm_test/out/mojave_land.plnd", "rb"); assert(fl != NULL);
    FnvPspPlndHeader lh; assert(fread(&lh, 1, sizeof(lh), fl) == sizeof(lh));
    assert(lh.magic == FNVPSP_MAGIC_PLND && lh.version == FNVPSP_FMT_VERSION && lh.cell_count == 2u);
    FnvPspLandCell lc[2]; assert(fread(lc, sizeof(FnvPspLandCell), 2, fl) == 2);
    fclose(fl);
    assert(lc[0].world_form_id == 0x000DA726u && lc[1].world_form_id == 0x02001000u);
    assert(lc[0].has_splat_tile == 1u);

    FILE *ft = fopen("/tmp/fnv22_esm_test/out/land_tiles/land_000da726_-14_-11.ptex", "rb");
    assert(ft != NULL);
    FnvPspTexHeader lth; assert(fread(&lth, 1, sizeof(lth), ft) == sizeof(lth));
    assert(lth.magic == FNVPSP_MAGIC_PTEX && lth.version == FNVPSP_FMT_VERSION && lth.width == 128 && lth.height == 128);
    assert(lth.format == FNVPSP_PSM_T8 && lth.swizzled == 1 && lth.mip_levels >= 2u && (lth.flags & FNVPSP_PTEX_FLAG_HAS_CLUT));
    uint32_t clut[256];
    assert(fread(clut, sizeof(uint32_t), 256, ft) == 256);
    fclose(ft);
    int saw_red = 0, saw_blended = 0;
    for (int ci = 0; ci < 256; ci++) {
        uint8_t cr = (uint8_t)(clut[ci] & 0xFFu);
        uint8_t cb = (uint8_t)((clut[ci] >> 16) & 0xFFu);
        if (cr > 200 && cb < 40) saw_red = 1;
        if (cr > 100 && cr < 175 && cb > 80 && cb < 155) saw_blended = 1;
    }
    assert(saw_red && saw_blended);

    printf("ALL V22 ESM, TXST, BGRA & LAND SPLAT TESTS PASSED\n");
    return 0;
}
