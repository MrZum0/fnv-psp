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

static void write_dummy_pmdl(const char *path, float hx, float hy, float hz, uint32_t extra_flags) {
    FnvPspModelHeader mh;
    memset(&mh, 0, sizeof(mh));
    mh.magic = FNVPSP_MAGIC_PMDL;
    mh.version = FNVPSP_FMT_VERSION;
    mh.vertex_count = 4;
    mh.index_count = 6;
    mh.bounds_min[0] = -hx; mh.bounds_min[1] = 0.0f; mh.bounds_min[2] = -hz;
    mh.bounds_max[0] =  hx; mh.bounds_max[1] = hy;   mh.bounds_max[2] =  hz;
    mh.flags = FNVPSP_PMDL_FLAG_NORMALS | FNVPSP_PMDL_FLAG_UVS | FNVPSP_PMDL_FLAG_COLORS | extra_flags;
    FnvPspVertex v[4];
    memset(v, 0, sizeof(v));
    v[0].x = -hx; v[0].y = 0;  v[0].z = -hz; v[0].color = 0xFFFFFFFFu;
    v[1].x =  hx; v[1].y = 0;  v[1].z =  hz; v[1].color = 0xFFFFFFFFu;
    v[2].x =  hx; v[2].y = hy; v[2].z =  hz; v[2].color = 0xFFFFFFFFu;
    v[3].x = -hx; v[3].y = hy; v[3].z = -hz; v[3].color = 0xFFFFFFFFu;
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

static void build_v2_world_fixture(const char *data_dir) {
    char cmd[512];
    snprintf(cmd, sizeof(cmd),
             "rm -rf %s && mkdir -p %s/meshes/architecture/goodsprings %s/meshes/furniture %s/meshes/clutter %s/land_tiles",
             data_dir, data_dir, data_dir, data_dir, data_dir);
    assert(system(cmd) == 0);

    char p[512];
    /* Room shell (20x6x20m in Gamebryo units: 700x420x700) */
    snprintf(p, sizeof(p), "%s/meshes/architecture/goodsprings/gs_house_int_room01.pmdl", data_dir);
    write_dummy_pmdl(p, 700.0f, 420.0f, 700.0f, FNVPSP_PMDL_FLAG_INTERIOR_SHELL);
    /* Solid rotated desk (2.0 x 1.0 x 1.0m -> 70 x 70 x 35 GU) */
    snprintf(p, sizeof(p), "%s/meshes/furniture/doc_desk.pmdl", data_dir);
    write_dummy_pmdl(p, 70.0f, 70.0f, 35.0f, 0u);
    /* Lootable safe */
    snprintf(p, sizeof(p), "%s/meshes/clutter/safe01.pmdl", data_dir);
    write_dummy_pmdl(p, 35.0f, 55.0f, 35.0f, 0u);

    /* Baked 1-pass land tiles for WastelandNV (0x000DA726) & Zion (0x02001000) */
    snprintf(p, sizeof(p), "%s/land_tiles/land_000da726_-17_-11.ptex", data_dir);
    write_dummy_ptex(p);
    snprintf(p, sizeof(p), "%s/land_tiles/land_02001000_-17_-11.ptex", data_dir);
    write_dummy_ptex(p);

    /* Build v2 world_index.pidx, strings.ptxt, cell_refs.pref, world_assets.pmap, mojave_land.plnd via esm_build_index_ex! */
    Buf esm = {0}, s = {0};
    bu32(&s, 0); brec(&esm, "TES4", 0, 0, &s); s.n = 0;

    bsubstr(&s, "MODL", "architecture\\goodsprings\\gs_house_int_room01.nif");
    brec(&esm, "STAT", 0x00400001u, 0, &s); s.n = 0;
    bsubstr(&s, "FULL", "Clinic Desk");
    bsubstr(&s, "MODL", "furniture\\doc_desk.nif");
    brec(&esm, "FURN", 0x00400002u, 0, &s); s.n = 0;
    bsubstr(&s, "FULL", "Basement Stash");
    bsubstr(&s, "MODL", "clutter\\safe01.nif");
    brec(&esm, "CONT", 0x00400003u, 0, &s); s.n = 0;
    bsubstr(&s, "FULL", "Cellar Radroach");
    brec(&esm, "CREA", 0x00400004u, 0, &s); s.n = 0;
    bsubstr(&s, "FULL", "Basement Door");
    brec(&esm, "DOOR", 0x00400005u, 0, &s); s.n = 0;

    /* Interior 1: Doc Mitchell's House (0x00104C1C) with room shell + rotated desk at (0, -210, 0) [z=+3.0m] + door to Basement */
    {
        uint8_t cf = 1;
        bsubstr(&s, "EDID", "DocMitchellsHouse"); bsubstr(&s, "FULL", "Doc Mitchell's House");
        bsub(&s, "DATA", &cf, 1);
        brec(&esm, "CELL", 0x00104C1Cu, 0, &s); s.n = 0;
        Buf k = {0};
        /* Shell at (0,0,0) */
        {
            uint32_t base = 0x00400001u; bsub(&s, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
            brec(&k, "REFR", 0x00510001u, 0, &s); s.n = 0;
        }
        /* Solid desk at x=0, y=-210 (PSP z=+3.0m), rot_z=0.7854 rad (45 deg!) */
        {
            uint32_t base = 0x00400002u; bsub(&s, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, 0.0f); bf32(&d, -210.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0.785398f);
            bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
            brec(&k, "REFR", 0x00510002u, 0, &s); s.n = 0;
        }
        /* XTEL Door to TestBasement (0x00104C1D) */
        {
            uint32_t base = 0x00400005u; bsub(&s, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, 280.0f); bf32(&d, 0.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
            Buf xt = {0}; bu32(&xt, 0x00520001u); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 0); bf32(&xt, 0);
            bsub(&s, "XTEL", xt.d, (uint16_t)xt.n); free(xt.d);
            brec(&k, "REFR", 0x00510003u, 0, &s); s.n = 0;
        }
        bgrup(&esm, 0x00104C1Cu, 6, &k); free(k.d);
    }

    /* Interior 2: Non-flagship TestBasement (0x00104C1D) with CONT safe + hostile ACRE radroach */
    {
        uint8_t cf = 1;
        bsubstr(&s, "EDID", "TestBasement"); bsubstr(&s, "FULL", "Clinic Basement");
        bsub(&s, "DATA", &cf, 1);
        brec(&esm, "CELL", 0x00104C1Du, 0, &s); s.n = 0;
        Buf k = {0};
        /* Return door ref 0x00520001 */
        {
            uint32_t base = 0x00400005u; bsub(&s, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
            brec(&k, "REFR", 0x00520001u, 0, &s); s.n = 0;
        }
        /* Lootable CONT (unlocked) at (70, 0, 0) -> (1m, 0, 0) */
        {
            uint32_t base = 0x00400003u; bsub(&s, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, 70.0f); bf32(&d, 0.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
            brec(&k, "REFR", 0x00520002u, 0, &s); s.n = 0;
        }
        /* Hostile ACRE radroach at (-140, 0, 0) -> (-2m, 0, 0) */
        {
            uint32_t base = 0x00400004u; bsub(&s, "NAME", &base, 4);
            Buf d = {0}; bf32(&d, -140.0f); bf32(&d, 0.0f); bf32(&d, 0.0f); bf32(&d, 0); bf32(&d, 0); bf32(&d, 0);
            bsub(&s, "DATA", d.d, (uint16_t)d.n); free(d.d);
            brec(&k, "ACRE", 0x00520003u, 0, &s); s.n = 0;
        }
        bgrup(&esm, 0x00104C1Du, 6, &k); free(k.d);
    }

    /* Two exterior WRLDs: WastelandNV (0x000DA726, height ~5m) & Zion (0x02001000, height ~25m) at (-17, -11) */
    const uint32_t wrlds[2] = { 0x000DA726u, 0x02001000u };
    const float hvals[2] = { 44.0f, 220.0f }; /* * 8/70 = ~5.0m vs ~25.1m */
    for (int wi = 0; wi < 2; wi++) {
        bsubstr(&s, "FULL", wi == 0 ? "Mojave Wasteland" : "Zion Canyon");
        brec(&esm, "WRLD", wrlds[wi], 0, &s); s.n = 0;
        Buf wk = {0};
        uint8_t cf = 0;
        int32_t xclc[2] = { -17, -11 };
        bsub(&s, "XCLC", xclc, 8); bsub(&s, "DATA", &cf, 1);
        uint32_t cid = 0x00600000u + (uint32_t)wi;
        brec(&wk, "CELL", cid, 0, &s); s.n = 0;
        Buf lk = {0};
        uint8_t vhgt[4 + 33 * 33]; memset(vhgt, 0, sizeof(vhgt));
        memcpy(vhgt, &hvals[wi], 4);
        bsub(&s, "VHGT", vhgt, sizeof(vhgt));
        brec(&lk, "LAND", 0x00700000u + (uint32_t)wi, 0, &s); s.n = 0;
        bgrup(&wk, cid, 6, &lk); free(lk.d);
        bgrup(&esm, wrlds[wi], 1, &wk); free(wk.d);
    }

    char esm_p[512];
    snprintf(esm_p, sizeof(esm_p), "%s/FalloutNV.esm", data_dir);
    FILE *ef = fopen(esm_p, "wb"); assert(ef != NULL);
    assert(fwrite(esm.d, 1, esm.n, ef) == esm.n);
    fclose(ef); free(esm.d);

    PipelineStats st; memset(&st, 0, sizeof(st));
    const char *esms[1] = { esm_p };
    assert(esm_build_index_ex(esms, 1, NULL, data_dir, &st) == 0);
}

int main(void) {
    const char *data_dir = "/tmp/fnv22_world_test/data";
    const char *save_dir = "/tmp/fnv22_world_test/saves";
    build_v2_world_fixture(data_dir);
    assert(system("mkdir -p /tmp/fnv22_world_test/saves") == 0);

    EngineState s;
    engine_init_defaults(&s);
    snprintf(s.save_path, sizeof(s.save_path), "%s/slot0.fnvsav", save_dir);
    assert(engine_load_data_assets(&s, data_dir) == 0);

    /* 1. Enter Doc Mitchell's House via world_enter_cell_xtel() */
    s.in_interior = 0;
    s.active_world_form_id = 0x000DA726u;
    s.player_pos = (Vec3){ -970.0f, 5.0f, 670.0f };
    s.cam_yaw = 1.25f;
    Vec3 doc_spawn = { 0.0f, 0.0f, 0.0f };
    world_enter_cell_xtel(&s, 0x00104C1Cu, 0u, doc_spawn, 0.0f, 1, "Doc Mitchell's House");
    assert(s.retail_interior_loaded == 1);
    assert(s.cell_stack_depth == 1);

    int saw_shell = 0, saw_desk = 0;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].ref_form_id == 0x00510001u) {
            assert(s.props[i].use_raw_scale == 1 && s.props[i].is_interior_shell == 1);
            saw_shell = 1;
        }
        if (s.props[i].ref_form_id == 0x00510002u) {
            assert(s.props[i].use_raw_scale == 1 && s.props[i].is_interior_shell == 0);
            saw_desk = 1;
        }
    }
    assert(saw_shell && saw_desk);

    /* Walk across center of room inside concave shell: must NOT be ejected! */
    Vec3 p = { 0.0f, 0.0f, 0.0f };
    physics_resolve_actor_props_obb(&p, 0.45f, s.props, s.prop_count);
    assert(fabsf(p.x) < 0.01f && fabsf(p.z) < 0.01f);

    /* Walk into solid rotated desk at (0, 0, 3.0): must be pushed back tightly! */
    Vec3 hit_p = { 0.0f, 0.0f, 2.85f };
    physics_resolve_actor_props_obb(&hit_p, 0.45f, s.props, s.prop_count);
    assert(hit_p.z < 2.65f);

    /* 2. Recursive interior->interior chain: Doc Mitchell's -> Clinic Basement -> pop back -> pop to Mojave */
    Vec3 b_spawn = { 0.0f, 0.0f, 0.0f };
    world_enter_cell_xtel(&s, 0x00104C1Du, 0u, b_spawn, 0.5f, 1, "Clinic Basement");
    assert(s.cell_stack_depth == 2);
    assert(s.active_cell_form_id == 0x00104C1Du);

    /* Loot retail CONT 0x00520002 & kill hostile retail ACRE 0x00520003 inside non-flagship Basement */
    int cont_idx = -1, acre_idx = -1;
    for (int i = 0; i < s.prop_count; i++) {
        if (s.props[i].ref_form_id == 0x00520002u) cont_idx = i;
    }
    for (int i = 0; i < s.enemy_count; i++) {
        if (s.enemies[i].ref_form_id == 0x00520003u) acre_idx = i;
    }
    assert(cont_idx >= 0 && acre_idx >= 0);
    assert(s.enemies[acre_idx].is_hostile == 1);
    s.props[cont_idx].looted = 1;
    world_mem_mark_looted(&s, s.props[cont_idx].persist_key);
    s.enemies[acre_idx].active = 0;
    world_mem_mark_dead(&s, s.enemies[acre_idx].persist_key, s.enemies[acre_idx].name);

    /* Save v11 while inside Basement (depth=2), reload into fresh EngineState, verify persistence + stack! */
    const char *sv11 = "/tmp/fnv22_world_test/saves/v11.fnvsav";
    assert(save_game_slot(&s, sv11) == 0);

    EngineState s2;
    engine_init_defaults(&s2);
    snprintf(s2.save_path, sizeof(s2.save_path), "%s/slot0.fnvsav", save_dir);
    assert(engine_load_data_assets(&s2, data_dir) == 0);
    assert(load_game_slot(&s2, sv11) == 0);
    assert(s2.cell_stack_depth == 2);
    assert(s2.active_cell_form_id == 0x00104C1Du);
    int cont_looted_ok = 0, acre_alive = 0;
    for (int i = 0; i < s2.prop_count; i++) {
        if (s2.props[i].ref_form_id == 0x00520002u && s2.props[i].looted == 1) cont_looted_ok = 1;
    }
    for (int i = 0; i < s2.enemy_count; i++) {
        if (s2.enemies[i].ref_form_id == 0x00520003u && s2.enemies[i].active) acre_alive = 1;
    }
    assert(cont_looted_ok == 1 && acre_alive == 0);

    /* Pop Basement -> Doc Mitchell's House -> Mojave exterior with exact restored coords */
    assert(world_pop_cell_stack(&s2) == 1);
    assert(s2.cell_stack_depth == 1 && s2.active_cell_form_id == 0x00104C1Cu && s2.in_interior == 1);
    assert(world_pop_cell_stack(&s2) == 1);
    assert(s2.cell_stack_depth == 0 && s2.in_interior == 0 && s2.active_world_form_id == 0x000DA726u);
    assert(fabsf(s2.player_pos.x - (-970.0f)) < 0.1f && fabsf(s2.player_pos.z - 670.0f) < 0.1f);

    /* 3. Review Focus #4: Reject Save v11 cleanly AND clamp corrupt out-of-range counts in Save v12! */
    const char *sv11_old = "/tmp/fnv22_world_test/saves/v11_old.fnvsav";
    {
        FILE *fp = fopen(sv11_old, "wb"); assert(fp != NULL);
        uint32_t hdr[16]; memset(hdr, 0, sizeof(hdr));
        hdr[0] = FNVPSP_MAGIC_SAVE; hdr[1] = 11u; /* Save v11 rejected by v12! */
        assert(fwrite(hdr, sizeof(hdr), 1, fp) == 1);
        fclose(fp);
    }
    s2.vats.last_banner[0] = '\0';
    assert(load_game_slot(&s2, sv11_old) != 0);
    assert(strstr(s2.vats.last_banner, "V11") != NULL || strstr(s2.vats.last_banner, "INCOMPATIBLE") != NULL);

    /* Corrupt v11 counts -> safe clamp on load (no OOB crash!) */
    const char *sv11_corrupt = "/tmp/fnv22_world_test/saves/v11_corrupt.fnvsav";
    {
        FILE *in = fopen(sv11, "rb"); assert(in != NULL);
        fseek(in, 0, SEEK_END); long sz = ftell(in); fseek(in, 0, SEEK_SET);
        uint8_t *buf = (uint8_t *)malloc((size_t)sz);
        assert(fread(buf, 1, (size_t)sz, in) == (size_t)sz);
        fclose(in);
        /* Patch dead_count and cell_stack_depth fields to corrupt huge values by finding known values in struct */
        /* Instead, serialize a snapshot with temporarily boosted counts via save_game_slot! */
        s.world_mem.dead_count = 9999;
        s.cell_stack_depth = 99;
        assert(save_game_slot(&s, sv11_corrupt) == 0);
        s.world_mem.dead_count = 1;
        s.cell_stack_depth = 2;
        free(buf);
    }
    assert(load_game_slot(&s2, sv11_corrupt) == 0);
    assert(s2.world_mem.dead_count <= MAX_PERSIST_DEAD);
    assert(s2.cell_stack_depth <= MAX_CELL_STACK);

    /* 4. Multi-worldspace LAND height & land_tiles resolution (WastelandNV vs Zion at same cell -17,-11!) */
    float mx = -16.5f * FNV_GB_CELL_M; /* Inside cell gx=-17 */
    float mz =  10.5f * FNV_GB_CELL_M; /* -z/cell = -10.5 -> floor = -11 */
    float h_moj = 0.0f, h_zion = 0.0f;
    s2.in_interior = 0;
    s2.active_world_form_id = 0x000DA726u;
    assert(world_sample_plnd_height(&s2, mx, mz, &h_moj) == 1);
    s2.active_world_form_id = 0x02001000u;
    assert(world_sample_plnd_height(&s2, mx, mz, &h_zion) == 1);
    assert(h_zion > h_moj + 10.0f);

    char tpath[512];
    assert(assets_resolve_land_tile_path(&s2, 0x000DA726u, -17, -11, tpath, sizeof(tpath)) == 0);
    assert(strstr(tpath, "land_000da726_-17_-11.ptex") != NULL);
    assert(assets_resolve_land_tile_path(&s2, 0x02001000u, -17, -11, tpath, sizeof(tpath)) == 0);
    assert(strstr(tpath, "land_02001000_-17_-11.ptex") != NULL);

    engine_free_assets(&s);
    engine_free_assets(&s2);
    printf("ALL V22 WORLD, XTEL, OBB COLLISION & SAVE V12 TESTS PASSED\n");
    return 0;
}
