#define _POSIX_C_SOURCE 200809L
#include "../common/fnvpsp_formats.h"
#include "../fnv_decomp_bridge/fnv_decomp_bridge.h"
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

static void write_synthetic_base_and_dlc_esms(const char *base_path, const char *dlc_path) {
    /* Base ESM: LIGH (orange, radius 560 -> 8.0m, flicker), WEAP, ARMO, ALCH (Jet), Frag Mine, LVLI, CONT, DIAL+INFO CTDA */
    Buf esm = {0}, s = {0};
    bu32(&s, 0); brec(&esm, "TES4", 0, 0, &s); s.n = 0;

    /* Base LIGH 0x00800001: orange RGB(255,160,64), radius 560 (8.0m), flicker flag (0x08) */
    {
        Buf ld = {0};
        bu32(&ld, 0xFFFFFFFFu); /* time = -1 */
        bu32(&ld, 560u);        /* radius = 560 GU -> 8.0m */
        uint8_t rgba[4] = { 255, 160, 64, 0 };
        bw(&ld, rgba, 4);
        bu32(&ld, 0x0008u);     /* Flicker */
        bf32(&ld, 1.0f);        /* falloff */
        bf32(&ld, 90.0f);       /* fov */
        bsubstr(&s, "EDID", "CampfireLight01");
        bsub(&s, "DATA", ld.d, (uint16_t)ld.n);
        float fade = 1.0f;
        bsub(&s, "FNAM", &fade, 4);
        brec(&esm, "LIGH", 0x00800001u, 0, &s);
        free(ld.d); s.n = 0;
    }

    /* WEAP 0x00700010: 9mm Pistol (dmg=18, clip=13, val=100, wt=1.5) */
    {
        uint8_t wd[15]; memset(wd, 0, sizeof(wd));
        int32_t val = 100; float wt = 1.5f; uint16_t dmg = 18;
        memcpy(wd + 0, &val, 4); memcpy(wd + 8, &wt, 4); memcpy(wd + 12, &dmg, 2); wd[14] = 13;
        bsubstr(&s, "EDID", "Weap9mmPistol");
        bsubstr(&s, "FULL", "9mm Pistol");
        bsub(&s, "DATA", wd, (uint16_t)sizeof(wd));
        brec(&esm, "WEAP", 0x00700010u, 0, &s); s.n = 0;
    }

    /* ARMO 0x00700011: NCR Ranger Armor (DT=15, val=950, wt=30.0) */
    {
        uint8_t ad[12]; memset(ad, 0, sizeof(ad));
        int32_t val = 950; float wt = 30.0f;
        memcpy(ad + 0, &val, 4); memcpy(ad + 8, &wt, 4);
        uint8_t dn[12]; memset(dn, 0, sizeof(dn));
        float dt = 15.0f; memcpy(dn + 4, &dt, 4);
        bsubstr(&s, "EDID", "ArmorNCRRanger");
        bsubstr(&s, "FULL", "NCR Ranger Armor");
        bsub(&s, "DATA", ad, (uint16_t)sizeof(ad));
        bsub(&s, "DNAM", dn, (uint16_t)sizeof(dn));
        brec(&esm, "ARMO", 0x00700011u, 0, &s); s.n = 0;
    }

    /* ALCH 0x00700012: Jet chem */
    {
        float wt = 0.1f;
        uint8_t enit[20]; memset(enit, 0, sizeof(enit));
        int32_t val = 20; memcpy(enit, &val, 4);
        bsubstr(&s, "EDID", "ChemJet");
        bsubstr(&s, "FULL", "Jet");
        bsub(&s, "DATA", &wt, 4);
        bsub(&s, "ENIT", enit, (uint16_t)sizeof(enit));
        brec(&esm, "ALCH", 0x00700012u, 0, &s); s.n = 0;
    }

    /* WEAP 0x00700013: Frag Mine (dmg=90, val=25, anim_type=11 LandMine) */
    {
        uint8_t wd[15]; memset(wd, 0, sizeof(wd));
        int32_t val = 25; float wt = 0.5f; uint16_t dmg = 90;
        memcpy(wd + 0, &val, 4); memcpy(wd + 8, &wt, 4); memcpy(wd + 12, &dmg, 2); wd[14] = 1;
        uint8_t dnam[56]; memset(dnam, 0, sizeof(dnam));
        uint32_t anim_mine = 11u; memcpy(dnam, &anim_mine, 4);
        bsubstr(&s, "EDID", "WeapFragMine");
        bsubstr(&s, "FULL", "Frag Mine");
        bsub(&s, "DATA", wd, (uint16_t)sizeof(wd));
        bsub(&s, "DNAM", dnam, (uint16_t)sizeof(dnam));
        brec(&esm, "WEAP", 0x00700013u, 0, &s); s.n = 0;
    }

    /* LVLI 0x00700001: Jet + 9mm Pistol, chance_none=0, flags=3 */
    {
        uint8_t cn = 0u, fl = 3u;
        bsubstr(&s, "EDID", "LootChemAndGun");
        bsub(&s, "LVLD", &cn, 1);
        bsub(&s, "LVLF", &fl, 1);
        uint8_t l1[12]; memset(l1, 0, sizeof(l1));
        uint16_t lvl1 = 1, cnt1 = 2; uint32_t fid1 = 0x00700012u;
        memcpy(l1 + 0, &lvl1, 2); memcpy(l1 + 4, &fid1, 4); memcpy(l1 + 8, &cnt1, 2);
        bsub(&s, "LVLO", l1, 12);
        uint8_t l2[12]; memset(l2, 0, sizeof(l2));
        uint16_t lvl2 = 1, cnt2 = 1; uint32_t fid2 = 0x00700010u;
        memcpy(l2 + 0, &lvl2, 2); memcpy(l2 + 4, &fid2, 4); memcpy(l2 + 8, &cnt2, 2);
        bsub(&s, "LVLO", l2, 12);
        brec(&esm, "LVLI", 0x00700001u, 0, &s); s.n = 0;
    }

    /* CONT 0x00700002: LVLI 0x00700001 + NCR Ranger Armor */
    {
        bsubstr(&s, "EDID", "RangerFootlocker");
        bsubstr(&s, "FULL", "Ranger Footlocker");
        uint8_t c1[8]; uint32_t fid1 = 0x00700001u; int32_t cnt1 = 1;
        memcpy(c1, &fid1, 4); memcpy(c1 + 4, &cnt1, 4);
        bsub(&s, "CNTO", c1, 8);
        uint8_t c2[8]; uint32_t fid2 = 0x00700011u; int32_t cnt2 = 1;
        memcpy(c2, &fid2, 4); memcpy(c2 + 4, &cnt2, 4);
        bsub(&s, "CNTO", c2, 8);
        brec(&esm, "CONT", 0x00700002u, 0, &s); s.n = 0;
    }

    /* Interior CELL 0x00104C1C with placed LIGH REFR (140, -210, 105) -> metric (2.0, 1.5, 3.0) + DELETED LIGH REFR */
    {
        uint8_t cf = 1u;
        bsubstr(&s, "EDID", "DocMitchellsHouse");
        bsubstr(&s, "FULL", "Doc Mitchell's House");
        bsub(&s, "DATA", &cf, 1);
        brec(&esm, "CELL", 0x00104C1Cu, 0, &s); s.n = 0;

        Buf ck = {0};
        uint32_t lbase = 0x00800001u;
        bsub(&s, "NAME", &lbase, 4);
        Buf d = {0}; bf32(&d, 140.0f); bf32(&d, -210.0f); bf32(&d, 105.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
        bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
        brec(&ck, "REFR", 0x00810001u, 0, &s); s.n = 0;

        /* Deleted light REFR (0x0020): MUST be skipped! */
        bsub(&s, "NAME", &lbase, 4);
        Buf d2 = {0}; bf32(&d2, 70.0f); bf32(&d2, 0.0f); bf32(&d2, 70.0f); bf32(&d2, 0); bf32(&d2, 0); bf32(&d2, 0);
        bsub(&s, "DATA", d2.d, (uint16_t)d2.n); free(d2.d);
        brec(&ck, "REFR", 0x00810002u, 0x00000020u, &s); s.n = 0;

        bgrup(&esm, 0x00104C1Cu, 6, &ck); free(ck.d);
    }

    /* Exterior WRLD WastelandNV (0x000DA726) cell (0,0) with placed LIGH REFR at (0,0,70) -> (0.0, 1.0, 0.0) */
    {
        bsubstr(&s, "FULL", "Mojave Wasteland");
        brec(&esm, "WRLD", 0x000DA726u, 0, &s); s.n = 0;
        Buf wk = {0};
        uint8_t cf = 0u; int32_t xclc[2] = { 0, 0 };
        bsub(&s, "XCLC", xclc, 8); bsub(&s, "DATA", &cf, 1);
        brec(&wk, "CELL", 0x00820001u, 0, &s); s.n = 0;
        Buf ck = {0};
        uint32_t lbase = 0x00800001u;
        bsub(&s, "NAME", &lbase, 4);
        Buf d = {0}; bf32(&d, 0.0f); bf32(&d, 0.0f); bf32(&d, 70.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
        bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
        brec(&ck, "REFR", 0x00820002u, 0, &s); s.n = 0;
        bgrup(&wk, 0x00820001u, 6, &ck); free(ck.d);
        bgrup(&esm, 0x000DA726u, 1, &wk); free(wk.d);
    }

    /* DIAL + INFO with 2 CTDA conditions: GetStage(0x00100001) >= 20 OR GetActorValue(Speech=45) >= 50 */
    {
        bsubstr(&s, "FULL", "Ask about the Platinum Chip");
        brec(&esm, "DIAL", 0x00700020u, 0, &s); s.n = 0;

        bsubstr(&s, "NAM1", "House wants that chip delivered straight to the Lucky 38.");
        bsubstr(&s, "RNAM", "Tell me about the chip.");
        uint8_t c1[20]; memset(c1, 0, sizeof(c1));
        c1[0] = (uint8_t)((FNVPSP_CTDA_OP_GE << 5) | 0x01u); /* GE + OR_NEXT */
        float v1 = 20.0f; memcpy(c1 + 4, &v1, 4);
        uint16_t f1 = 58u; memcpy(c1 + 8, &f1, 2); /* GetStage */
        int32_t p1 = 0x00100001; memcpy(c1 + 12, &p1, 4);
        bsub(&s, "CTDA", c1, 20);

        uint8_t c2[20]; memset(c2, 0, sizeof(c2));
        c2[0] = (uint8_t)(FNVPSP_CTDA_OP_GE << 5); /* GE */
        float v2 = 50.0f; memcpy(c2 + 4, &v2, 4);
        uint16_t f2 = 14u; memcpy(c2 + 8, &f2, 2); /* GetActorValue */
        int32_t p2 = 45; memcpy(c2 + 12, &p2, 4);  /* Speech */
        bsub(&s, "CTDA", c2, 20);
        brec(&esm, "INFO", 0x00700021u, 0, &s); s.n = 0;
    }

    FILE *fp = fopen(base_path, "wb"); assert(fp != NULL);
    assert(fwrite(esm.d, 1, esm.n, fp) == esm.n);
    fclose(fp); free(esm.d);

    /* DLC override ESM: overrides LIGH 0x00800001 with blue RGB(64,128,255), radius 700 (10.0m), pulse+flicker */
    Buf dlc = {0};
    bu32(&s, 0); brec(&dlc, "TES4", 0, 0, &s); s.n = 0;
    {
        Buf ld = {0};
        bu32(&ld, 0xFFFFFFFFu);
        bu32(&ld, 700u);        /* 10.0m */
        uint8_t rgba[4] = { 64, 128, 255, 0 };
        bw(&ld, rgba, 4);
        bu32(&ld, 0x0088u);     /* Flicker (0x08) | Pulse (0x80) */
        bf32(&ld, 1.0f);
        bf32(&ld, 90.0f);
        bsub(&s, "DATA", ld.d, (uint16_t)ld.n);
        float fade = 1.5f;
        bsub(&s, "FNAM", &fade, 4);
        brec(&dlc, "LIGH", 0x00800001u, 0, &s);
        free(ld.d); s.n = 0;
    }
    FILE *dfp = fopen(dlc_path, "wb"); assert(dfp != NULL);
    assert(fwrite(dlc.d, 1, dlc.n, dfp) == dlc.n);
    fclose(dfp); free(dlc.d);
}

int main(void) {
    assert(system("rm -rf /tmp/fnv23_esm_test /tmp/fnv23_st && mkdir -p /tmp/fnv23_esm_test/out") == 0);
    const char *base_esm = "/tmp/fnv23_esm_test/FalloutNV.esm";
    const char *dlc_esm  = "/tmp/fnv23_esm_test/DeadMoney.esm";
    const char *out_dir  = "/tmp/fnv23_esm_test/out";
    write_synthetic_base_and_dlc_esms(base_esm, dlc_esm);

    PipelineStats st;
    memset(&st, 0, sizeof(st));
    const char *esms[2] = { base_esm, dlc_esm };
    assert(esm_build_index_ex(esms, 2, NULL, out_dir, &st) == 0);
    assert(st.lights_indexed == 2u);
    assert(st.loot_containers >= 2u);
    assert(st.loot_items >= 4u);
    assert(st.ctda_conditions == 2u);

    /* 1. Verify cell_lights.plgt */
    {
        char p[256]; snprintf(p, sizeof(p), "%s/cell_lights.plgt", out_dir);
        FILE *fp = fopen(p, "rb"); assert(fp != NULL);
        FnvPspPlgtHeader hdr;
        assert(fread(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
        assert(hdr.magic == FNVPSP_MAGIC_PLGT && hdr.version == 3u);
        assert(hdr.span_count == 2u && hdr.light_count == 2u);
        FnvPspLightSpan spans[2];
        assert(fread(spans, sizeof(FnvPspLightSpan), 2, fp) == 2);
        FnvPspPointLight lights[2];
        assert(fread(lights, sizeof(FnvPspPointLight), 2, fp) == 2);
        fclose(fp);

        /* Sorted by (world_form_id, cell_form_id): interior world=0 comes before WastelandNV 0x000DA726 */
        assert(spans[0].world_form_id == 0u && spans[0].cell_form_id == 0x00104C1Cu && spans[0].light_count == 1u);
        assert(spans[1].world_form_id == 0x000DA726u && spans[1].cell_form_id == 0x00820001u && spans[1].light_count == 1u);

        /* Interior light metric PSP Y-up: (140/70, 105/70, -(-210)/70) == (2.0, 1.5, 3.0) */
        assert(fabsf(lights[0].pos[0] - 2.0f) < 0.01f);
        assert(fabsf(lights[0].pos[1] - 1.5f) < 0.01f);
        assert(fabsf(lights[0].pos[2] - 3.0f) < 0.01f);
        /* DLC override won: radius 10.0m, blue ABGR 0xFFFF8040, flicker+pulse, fade 1.5 -> 384 */
        assert(fabsf(lights[0].radius_m - 10.0f) < 0.01f);
        assert(lights[0].color_abgr == 0xFFFF8040u);
        assert((lights[0].flags & FNVPSP_LIGHT_FLICKER) != 0u);
        assert((lights[0].flags & FNVPSP_LIGHT_PULSE) != 0u);
        assert(lights[0].fade_q8 == 384u);
    }

    /* 2. Verify world_loot.plut */
    {
        char p[256]; snprintf(p, sizeof(p), "%s/world_loot.plut", out_dir);
        FILE *fp = fopen(p, "rb"); assert(fp != NULL);
        FnvPspPlutHeader hdr;
        assert(fread(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
        assert(hdr.magic == FNVPSP_MAGIC_PLUT && hdr.version == 3u);
        assert(hdr.item_count >= 4u && hdr.cont_count >= 2u && hdr.entry_count >= 4u);

        FnvPspLootItemDef *items = (FnvPspLootItemDef *)calloc(hdr.item_count, sizeof(FnvPspLootItemDef));
        FnvPspLootContainer *conts = (FnvPspLootContainer *)calloc(hdr.cont_count, sizeof(FnvPspLootContainer));
        FnvPspLootEntry *entries = (FnvPspLootEntry *)calloc(hdr.entry_count, sizeof(FnvPspLootEntry));
        assert(fread(items, sizeof(FnvPspLootItemDef), hdr.item_count, fp) == hdr.item_count);
        assert(fread(conts, sizeof(FnvPspLootContainer), hdr.cont_count, fp) == hdr.cont_count);
        assert(fread(entries, sizeof(FnvPspLootEntry), hdr.entry_count, fp) == hdr.entry_count);
        fclose(fp);

        int saw_pistol = 0, saw_armor = 0, saw_jet = 0, saw_mine = 0;
        for (uint32_t i = 0; i < hdr.item_count; i++) {
            if (i > 0) assert(items[i].form_id > items[i - 1].form_id);
            if (items[i].form_id == 0x00700010u) {
                assert(items[i].item_kind == FNV_ITEM_WEAPON);
                assert(items[i].stat_power == 18 && items[i].clip_size == 13);
                saw_pistol = 1;
            } else if (items[i].form_id == 0x00700011u) {
                assert(items[i].item_kind == FNV_ITEM_ARMOR);
                assert(items[i].stat_power == 15);
                assert(items[i].weapon_class < FNV_ARMOR_COUNT);
                saw_armor = 1;
            } else if (items[i].form_id == 0x00700012u) {
                assert(items[i].item_kind == FNV_ITEM_AID);
                assert(items[i].chem_id == CHEM_JET);
                saw_jet = 1;
            } else if (items[i].form_id == 0x00700013u) {
                assert(items[i].mine_id == MINE_FRAG);
                saw_mine = 1;
            }
        }
        assert(saw_pistol && saw_armor && saw_jet && saw_mine);

        int saw_lvli = 0, saw_cont = 0;
        for (uint32_t i = 0; i < hdr.cont_count; i++) {
            if (i > 0) assert(conts[i].form_id > conts[i - 1].form_id);
            if (conts[i].form_id == 0x00700001u) {
                assert((conts[i].flags & FNVPSP_LOOT_FLAG_IS_LVLI) != 0u);
                assert(conts[i].entry_count == 2u);
                saw_lvli = 1;
            } else if (conts[i].form_id == 0x00700002u) {
                assert((conts[i].flags & FNVPSP_LOOT_FLAG_IS_LVLI) == 0u);
                assert(conts[i].entry_count == 2u);
                saw_cont = 1;
            }
        }
        assert(saw_lvli && saw_cont);
        free(items); free(conts); free(entries);
    }

    /* 3. Verify dialogue.pdlg v3 CTDA conditions */
    {
        char p[256]; snprintf(p, sizeof(p), "%s/dialogue.pdlg", out_dir);
        FILE *fp = fopen(p, "rb"); assert(fp != NULL);
        FnvPspPdlgHeader dh;
        assert(fread(&dh, 1, sizeof(dh), fp) == sizeof(dh));
        assert(dh.magic == FNVPSP_MAGIC_PDLG && dh.version == 3u);
        assert(dh.line_count == 1u && dh.cond_count == 2u);
        fseek(fp, (long)(sizeof(FnvPspPdlgHeader) + dh.topic_count * sizeof(FnvPspDlgTopic)), SEEK_SET);
        FnvPspDlgLine ln;
        assert(fread(&ln, 1, sizeof(ln), fp) == sizeof(ln));
        assert(ln.first_cond == 0u && ln.cond_count == 2u);
        fseek(fp, (long)(dh.quest_log_count * sizeof(FnvPspQuestLogEntry)), SEEK_CUR);
        FnvPspCtdaCond c[2];
        assert(fread(c, sizeof(FnvPspCtdaCond), 2, fp) == 2);
        fclose(fp);

        assert(c[0].func_id == 58u && c[0].comp_op == (FNVPSP_CTDA_OP_GE | FNVPSP_CTDA_FLAG_OR));
        assert(fabsf(c[0].comp_val - 20.0f) < 0.01f && c[0].param1 == 0x00100001);
        assert(c[1].func_id == 14u && c[1].comp_op == FNVPSP_CTDA_OP_GE);
        assert(fabsf(c[1].comp_val - 50.0f) < 0.01f && c[1].param1 == 45);
    }

    /* 4. Verify ./pipeline_core/fnv-pipeline --self-test emits all four v3 files + long 72+ char LOD path */
    assert(system("./pipeline_core/fnv-pipeline --self-test --out /tmp/fnv23_st > /tmp/fnv23_st.log") == 0);
    {
        const char *d = "/tmp/fnv23_st/PSP/GAME/FNVPSP/data";
        char p[512];
        FnvPspPlgtHeader gh;
        snprintf(p, sizeof(p), "%s/cell_lights.plgt", d);
        FILE *f1 = fopen(p, "rb"); assert(f1 != NULL);
        assert(fread(&gh, 1, sizeof(gh), f1) == sizeof(gh) && gh.magic == FNVPSP_MAGIC_PLGT && gh.version == 3u && gh.light_count > 0u);
        fclose(f1);

        FnvPspPlutHeader uh;
        snprintf(p, sizeof(p), "%s/world_loot.plut", d);
        FILE *f2 = fopen(p, "rb"); assert(f2 != NULL);
        assert(fread(&uh, 1, sizeof(uh), f2) == sizeof(uh) && uh.magic == FNVPSP_MAGIC_PLUT && uh.version == 3u && uh.cont_count > 0u);
        fclose(f2);

        FnvPspPdlgHeader dh;
        snprintf(p, sizeof(p), "%s/dialogue.pdlg", d);
        FILE *f3 = fopen(p, "rb"); assert(f3 != NULL);
        assert(fread(&dh, 1, sizeof(dh), f3) == sizeof(dh) && dh.magic == FNVPSP_MAGIC_PDLG && dh.version == 3u && dh.cond_count > 0u);
        fclose(f3);

        FnvPspPlodHeader lh;
        snprintf(p, sizeof(p), "%s/lod_index.plod", d);
        FILE *f4 = fopen(p, "rb"); assert(f4 != NULL);
        assert(fread(&lh, 1, sizeof(lh), f4) == sizeof(lh) && lh.magic == FNVPSP_MAGIC_PLOD && lh.version == 3u && lh.entry_count >= 1u);
        FnvPspLodEntry le;
        int saw_long_lod = 0;
        for (uint32_t i = 0; i < lh.entry_count; i++) {
            assert(fread(&le, 1, sizeof(le), f4) == sizeof(le));
            if (strlen(le.model_path) > 64u && strstr(le.model_path, "wastelandnv.level4.x-16.y-16.pmdl") != NULL) {
                saw_long_lod = 1;
            }
        }
        fclose(f4);
        assert(saw_long_lod == 1);
    }

    printf("ALL V23 PIPELINE V3 EXTRACTION TESTS PASSED\n");
    return 0;
}
