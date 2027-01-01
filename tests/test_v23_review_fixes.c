#define _POSIX_C_SOURCE 200809L
#include "fnvpsp_formats.h"
#include "fnv_decomp_bridge.h"
#include "engine_types.h"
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

static const DlcDescriptor kRevDlcs[] = {
    { "FalloutNV.esm", "Base", 22380, FNVPSP_DLC_BASE, 1 }
};
const DlcDescriptor *fnv_get_dlc_table(size_t *out_count) {
    if (out_count) *out_count = 1;
    return kRevDlcs;
}
void fnv_emit_log(const char *fmt, ...) { (void)fmt; }
uint64_t fs_file_size(const char *path) {
    struct stat st;
    return (path && stat(path, &st) == 0) ? (uint64_t)st.st_size : 0u;
}
int fs_mkdir_p(const char *path) {
    return (mkdir(path, 0755) == 0 || errno == EEXIST) ? 0 : -1;
}
int fs_str_ends_with_ci(const char *s, const char *suffix) {
    size_t sl = strlen(s), su = strlen(suffix);
    return (sl >= su && strcasecmp(s + sl - su, suffix) == 0) ? 1 : 0;
}

static void w_u16(FILE *f, uint16_t v) { fwrite(&v, 2, 1, f); }
static void w_u32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void sub_append(uint8_t **buf, size_t *len, const char *tag, const void *data, uint16_t sz) {
    *buf = (uint8_t *)realloc(*buf, *len + 6u + sz);
    memcpy(*buf + *len, tag, 4);
    memcpy(*buf + *len + 4, &sz, 2);
    if (sz > 0) memcpy(*buf + *len + 6, data, sz);
    *len += 6u + sz;
}
static void rec_write(FILE *f, const char *tag, uint32_t fid, const uint8_t *data, uint32_t sz) {
    fwrite(tag, 1, 4, f);
    w_u32(f, sz);
    w_u32(f, 0u);
    w_u32(f, fid);
    w_u32(f, 0u);
    w_u16(f, 15u);
    w_u16(f, 0u);
    if (sz > 0) fwrite(data, 1, sz, f);
}

static void write_review_esm(const char *esm_path) {
    FILE *f = fopen(esm_path, "wb");
    assert(f != NULL);
    uint8_t *b = NULL; size_t l = 0;

    /* TES4 header */
    uint8_t hedr[12]; float ver = 1.34f; uint32_t rc = 100u, nid = 0x1000u;
    memcpy(hedr, &ver, 4); memcpy(hedr + 4, &rc, 4); memcpy(hedr + 8, &nid, 4);
    sub_append(&b, &l, "HEDR", hedr, 12);
    rec_write(f, "TES4", 0u, b, (uint32_t)l);
    free(b); b = NULL; l = 0;

    /* Custom DLC WRLD with non-placeholder FormID 0x02007777 */
    sub_append(&b, &l, "EDID", "NVDLC02ZionCanyon", 18);
    rec_write(f, "WRLD", 0x02007777u, b, (uint32_t)l);
    free(b); b = NULL; l = 0;

    /* Mixed-case ALCH chems ("Jet", "Stealth Boy") */
    sub_append(&b, &l, "EDID", "ChemJet", 8);
    sub_append(&b, &l, "FULL", "Jet", 4);
    float w0 = 0.2f; sub_append(&b, &l, "DATA", &w0, 4);
    uint32_t enit_v = 20u; sub_append(&b, &l, "ENIT", &enit_v, 4);
    rec_write(f, "ALCH", 0x00150001u, b, (uint32_t)l);
    free(b); b = NULL; l = 0;

    sub_append(&b, &l, "EDID", "StealthBoy01", 13);
    sub_append(&b, &l, "FULL", "Stealth Boy", 12);
    float w1 = 1.0f; sub_append(&b, &l, "DATA", &w1, 4);
    uint32_t enit_sb = 150u; sub_append(&b, &l, "ENIT", &enit_sb, 4);
    rec_write(f, "ALCH", 0x00150002u, b, (uint32_t)l);
    free(b); b = NULL; l = 0;

    /* Entry #75 target item (beyond 64-entry pipeline cap & 32-entry runtime cap!) */
    sub_append(&b, &l, "EDID", "UniqueEndPrize", 15);
    sub_append(&b, &l, "FULL", "Unique End-Game Prize", 22);
    uint8_t mdata[8]; int32_t mval = 500; float mwt = 1.0f;
    memcpy(mdata, &mval, 4); memcpy(mdata + 4, &mwt, 4);
    sub_append(&b, &l, "DATA", mdata, 8);
    rec_write(f, "MISC", 0x00150075u, b, (uint32_t)l);
    free(b); b = NULL; l = 0;

    /* Filler item for entries 0..74 and 76..79 */
    sub_append(&b, &l, "EDID", "HighLvlJunk", 12);
    sub_append(&b, &l, "FULL", "High Level Junk", 16);
    sub_append(&b, &l, "DATA", mdata, 8);
    rec_write(f, "MISC", 0x00150010u, b, (uint32_t)l);
    free(b); b = NULL; l = 0;

    /* 80-entry LVLI: entries 0..74 & 76..79 require level 50, ONLY entry #75 requires level 1! */
    sub_append(&b, &l, "EDID", "GiantRetailLVLI", 16);
    uint8_t zero = 0u;
    sub_append(&b, &l, "LVLD", &zero, 1);
    sub_append(&b, &l, "LVLF", &zero, 1);
    for (int i = 0; i < 80; i++) {
        uint8_t lvlo[12]; memset(lvlo, 0, sizeof(lvlo));
        uint16_t lvl = (i == 75) ? 1u : 50u;
        uint32_t ifid = (i == 75) ? 0x00150075u : 0x00150010u;
        uint16_t cnt = 1u;
        memcpy(lvlo + 0, &lvl, 2);
        memcpy(lvlo + 4, &ifid, 4);
        memcpy(lvlo + 8, &cnt, 2);
        sub_append(&b, &l, "LVLO", lvlo, 12);
    }
    rec_write(f, "LVLI", 0x00160001u, b, (uint32_t)l);
    free(b); b = NULL; l = 0;

    /* Container holding mixed-case Jet + Stealth Boy + GiantRetailLVLI */
    sub_append(&b, &l, "EDID", "ReviewLootBox", 14);
    uint8_t c1[8], c2[8], c3[8];
    uint32_t id1 = 0x00150001u, id2 = 0x00150002u, id3 = 0x00160001u;
    int32_t q1 = 1;
    memcpy(c1, &id1, 4); memcpy(c1 + 4, &q1, 4);
    memcpy(c2, &id2, 4); memcpy(c2 + 4, &q1, 4);
    memcpy(c3, &id3, 4); memcpy(c3 + 4, &q1, 4);
    sub_append(&b, &l, "CNTO", c1, 8);
    sub_append(&b, &l, "CNTO", c2, 8);
    sub_append(&b, &l, "CNTO", c3, 8);
    rec_write(f, "CONT", 0x00170001u, b, (uint32_t)l);
    free(b); b = NULL; l = 0;

    /* INFO with GetPermActorValue (494) Speech >= 40 vs HasPerk (449) */
    sub_append(&b, &l, "NAM1", "Only true Mojave couriers know this secret.", 44);
    sub_append(&b, &l, "RNAM", "Test PermAV 494", 16);
    uint8_t ct_perm[24]; memset(ct_perm, 0, sizeof(ct_perm));
    ct_perm[0] = (uint8_t)(FNVPSP_CTDA_OP_GE << 5);
    float fv = 40.0f; memcpy(ct_perm + 4, &fv, 4);
    uint16_t fn_perm = 494u; memcpy(ct_perm + 8, &fn_perm, 2);
    int32_t av_sp = 45; memcpy(ct_perm + 12, &av_sp, 4);
    sub_append(&b, &l, "CTDA", ct_perm, 24);
    rec_write(f, "INFO", 0x00180001u, b, (uint32_t)l);
    free(b); b = NULL; l = 0;

    fclose(f);
}

int main(void) {
    /* 1. Critical #1: Exact Retail FNV CTDA Opcodes (449 HasPerk, 494 GetPermActorValue, 73 GetFactionRank, 573 GetReputation; 64 NOT GetFactionRank!) */
    EngineState *s = (EngineState *)calloc(1, sizeof(EngineState));
    assert(s != NULL);
    engine_init_defaults(s);
    s->mode = MODE_PLAY;

    {
        ActorEntity spk; memset(&spk, 0, sizeof(spk));
        s->player_stats.speech_skill = 55;
        s->player_stats.medicine_skill = 30;
        fnv_grant_perk(&s->player_stats, FNV_PERK_TERRIFYING_PRESENCE);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_NCR, 60, 0);
        s->player_stats.owned_armor_mask |= (1u << 3);
        s->player_stats.equipped_armor = 3; /* NCR Trooper disguise */

        /* 449 = HasPerk (true for Terrifying Presence, false for Sniper!) */
        FnvPspCtdaCond c_hp_yes = { FNVPSP_CTDA_OP_EQ, 0, 449u, 1.0f, 0x00106099, 0 };
        FnvPspCtdaCond c_hp_no  = { FNVPSP_CTDA_OP_EQ, 0, 449u, 1.0f, 0x00031DD9, 0 };
        assert(ctda_eval_conditions(s, &spk, &c_hp_yes, 1) == 1);
        assert(ctda_eval_conditions(s, &spk, &c_hp_no, 1) == 0);

        /* 494 = GetPermActorValue (Speech >= 50 true, Medicine >= 40 false!) */
        FnvPspCtdaCond c_pav_yes = { FNVPSP_CTDA_OP_GE, 0, 494u, 50.0f, 45, 0 };
        FnvPspCtdaCond c_pav_no  = { FNVPSP_CTDA_OP_GE, 0, 494u, 40.0f, 39, 0 };
        assert(ctda_eval_conditions(s, &spk, &c_pav_yes, 1) == 1);
        assert(ctda_eval_conditions(s, &spk, &c_pav_no, 1) == 0);

        /* 73 = GetFactionRank (NCR >= 0 true, Legion >= 0 false!) */
        FnvPspCtdaCond c_fr_yes = { FNVPSP_CTDA_OP_GE, 0, 73u, 0.0f, 0x000A46E7, 0 };
        FnvPspCtdaCond c_fr_no  = { FNVPSP_CTDA_OP_GE, 0, 73u, 0.0f, 0x000EE68A, 0 };
        assert(ctda_eval_conditions(s, &spk, &c_fr_yes, 1) == 1);
        assert(ctda_eval_conditions(s, &spk, &c_fr_no, 1) == 0);

        /* 64 is GetIsCreature (NOT GetFactionRank) -> must fail open (1), not reject! */
        FnvPspCtdaCond c_64 = { FNVPSP_CTDA_OP_GE, 0, 64u, 99.0f, 0x000EE68A, 0 };
        assert(ctda_eval_conditions(s, &spk, &c_64, 1) == 1);

        /* 573 = GetReputation (NCR >= 50 true, >= 90 false!) */
        FnvPspCtdaCond c_rep_yes = { FNVPSP_CTDA_OP_GE, 0, 573u, 50.0f, 0x000F43DE, 0 };
        FnvPspCtdaCond c_rep_no  = { FNVPSP_CTDA_OP_GE, 0, 573u, 90.0f, 0x000F43DE, 0 };
        assert(ctda_eval_conditions(s, &spk, &c_rep_yes, 1) == 1);
        assert(ctda_eval_conditions(s, &spk, &c_rep_no, 1) == 0);
        printf("[PASS] C1 Canonical Retail FNV CTDA Opcodes (449/494/73/573)\n");
    }

    /* 2. Critical #3 + Important #5 + Important #7: Pipeline 80-entry LVLI, ESM WRLD map, and mixed-case looted chems */
    {
        assert(system("rm -rf /tmp/fnv23_rev && mkdir -p /tmp/fnv23_rev/in /tmp/fnv23_rev/out") == 0);
        write_review_esm("/tmp/fnv23_rev/in/RevTest.esm");
        const char *esms[1] = { "/tmp/fnv23_rev/in/RevTest.esm" };
        PipelineStats st; memset(&st, 0, sizeof(st));
        assert(esm_build_index_ex(esms, 1, "/tmp/fnv23_rev/in", "/tmp/fnv23_rev/out", &st) == 0);

        /* I5: ESM WRLD map captured exact custom DLC FormID 0x02007777 for NVDLC02ZionCanyon! */
        int found_zion = 0;
        for (uint32_t i = 0; i < st.world_map_count; i++) {
            if (strcasecmp(st.world_map[i].edid, "NVDLC02ZionCanyon") == 0 &&
                st.world_map[i].form_id == 0x02007777u) {
                found_zion = 1;
            }
        }
        assert(found_zion == 1);

        /* C1 in esm_tool.c: INFO with func=494 populated skill_id=1 (Speech), skill_req=40! */
        FILE *fd = fopen("/tmp/fnv23_rev/out/dialogue.pdlg", "rb"); assert(fd != NULL);
        FnvPspPdlgHeader dh; assert(fread(&dh, 1, sizeof(dh), fd) == sizeof(dh));
        fseek(fd, (long)(dh.topic_count * sizeof(FnvPspDlgTopic)), SEEK_CUR);
        FnvPspDlgLine dl; assert(fread(&dl, 1, sizeof(dl), fd) == sizeof(dl));
        fclose(fd);
        assert(dl.skill_id == 1u && dl.skill_req == 40u);

        /* I7: 80-entry LVLI NOT truncated at 64 in esm_tool.c AND entry #75 reachable at runtime (>32 cap)! */
        snprintf(s->data_dir, sizeof(s->data_dir), "/tmp/fnv23_rev/out");
        s->player_stats.level = 5;
        char sum[128] = "";
        int got = loot_resolve_container_disk(s, 0x00170001u, 0x42u, sum, sizeof(sum));
        assert(got >= 3);
        int saw_prize = 0, idx_jet = -1, idx_sb = -1;
        for (int i = 0; i < s->inventory.count; i++) {
            if (strstr(s->inventory.items[i].name, "Unique End-Game")) saw_prize = 1;
            if (strcasecmp(s->inventory.items[i].name, "Jet") == 0) idx_jet = i;
            if (strcasecmp(s->inventory.items[i].name, "Stealth Boy") == 0) idx_sb = i;
        }
        assert(saw_prize == 1);
        assert(idx_jet >= 0 && idx_sb >= 0);

        /* C3: Mixed-case retail-looted "Jet" and "Stealth Boy" consume & activate via rpg_use_or_equip_inventory_item()! */
        assert(rpg_use_or_equip_inventory_item(s, idx_jet) == 1);
        assert(chem_is_active(s, CHEM_JET) == 1);
        idx_sb = -1;
        for (int i = 0; i < s->inventory.count; i++) {
            if (strcasecmp(s->inventory.items[i].name, "Stealth Boy") == 0) idx_sb = i;
        }
        assert(idx_sb >= 0);
        assert(rpg_use_or_equip_inventory_item(s, idx_sb) == 1);
        assert(chem_is_active(s, CHEM_STEALTH_BOY) == 1);
        printf("[PASS] C3/I5/I7 Mixed-case Looted Chems, Dynamic DLC WRLD Map & 80-Entry LVLI\n");
    }

    /* 3. Critical #2: Preloaded LOD model slots with negative caching (-2) so render never loads/evicts! */
    {
        FILE *fl = fopen("/tmp/fnv23_rev/out/lod_index.plod", "wb"); assert(fl != NULL);
        FnvPspPlodHeader lh = { FNVPSP_MAGIC_PLOD, FNVPSP_FMT_VERSION, 1u, 0u };
        FnvPspLodEntry le; memset(&le, 0, sizeof(le));
        le.world_form_id = 0x000DA726u;
        le.center_x_m = 200.0f; le.center_z_m = 0.0f;
        le.min_dist_m = 100.0f; le.max_dist_m = 3600.0f; le.radius_m = 120.0f;
        snprintf(le.model_path, sizeof(le.model_path), "meshes/landscape/lod/missing_chunk.pmdl");
        fwrite(&lh, 1, sizeof(lh), fl);
        fwrite(&le, 1, sizeof(le), fl);
        fclose(fl);

        assert(assets_load_lod_entries_disk(s, 0x000DA726u) == 1);
        assert(s->lod_model_slots[0] == -2); /* Negative cached at load time! */
        printf("[PASS] C2 Preloaded LOD Slots & Negative Cache Sentinel\n");
    }

    /* 4. Important #4: Case-insensitive weapon perk bonuses & Energy Skill scaling */
    {
        FnvActorStats st = s->player_stats;
        st.perk_mask = 0ULL;
        st.guns_skill = 20; st.energy_skill = 90;
        FnvWeaponDef lr; memset(&lr, 0, sizeof(lr));
        snprintf(lr.name, sizeof(lr.name), "Laser Rifle"); /* Mixed-case retail ESM name */
        lr.base_damage = 25; lr.condition = 100.0f; lr.ap_cost = 20; lr.weapon_class = FNV_WCLASS_GUN;
        int d_base = fnv_calc_weapon_eff_damage(&lr, &st);
        fnv_grant_perk(&st, FNV_PERK_LASER_COMMANDER);
        int d_lc = fnv_calc_weapon_eff_damage(&lr, &st);
        assert(d_lc > d_base);

        FnvWeaponDef sg; memset(&sg, 0, sizeof(sg));
        snprintf(sg.name, sizeof(sg.name), "Hunting Shotgun");
        sg.base_damage = 40; sg.condition = 100.0f; sg.ap_cost = 25;
        int d_sg0 = fnv_calc_weapon_eff_damage(&sg, &st);
        fnv_grant_perk(&st, FNV_PERK_SHOTGUN_SURGEON);
        assert(fnv_calc_weapon_eff_damage(&sg, &st) > d_sg0);

        FnvWeaponDef pr; memset(&pr, 0, sizeof(pr));
        snprintf(pr.name, sizeof(pr.name), "Plasma Rifle");
        pr.ap_cost = 25;
        int ap0 = fnv_calc_vats_ap_cost(&pr, &st);
        fnv_grant_perk(&st, FNV_PERK_PLASMA_SPAZ);
        assert(fnv_calc_vats_ap_cost(&pr, &st) < ap0);
        printf("[PASS] I4 Case-Insensitive Retail Weapon Perks & Energy Skill\n");
    }

    /* 5. Important #6: Buffout/Mentats buffs, All 7 Withdrawals & Previously Unwired Perks + Crit Perks */
    {
        engine_init_defaults(s);
        s->mode = MODE_PLAY;

        /* Buffout +2 STR -> +20 carry bonus & CTDA STR/END */
        float cw0 = fnv_calc_carry_weight(&s->player_stats) + chem_carry_bonus(s);
        assert(chem_use(s, CHEM_BUFFOUT) == 1);
        float cw1 = fnv_calc_carry_weight(&s->player_stats) + chem_carry_bonus(s);
        assert(cw1 >= cw0 + 19.5f);
        ActorEntity spk; memset(&spk, 0, sizeof(spk));
        FnvPspCtdaCond c_str = { FNVPSP_CTDA_OP_GE, 0, 14u, (float)(s->player_stats.special[0] + 2), 5, 0 };
        assert(ctda_eval_conditions(s, &spk, &c_str, 1) == 1);

        /* Mentats +2 PER -> chem_per_bonus == 2 */
        assert(chem_use(s, CHEM_MENTATS) == 1);
        assert(chem_per_bonus(s) == 2);

        /* Withdrawal penalties for Jet/Buffout/Med-X/Mentats + Fixer suppression */
        memset(s->active_chems, 0, sizeof(s->active_chems));
        s->fixer_timer = 0.0f;
        s->chem_addiction_mask = (1u << CHEM_JET) | (1u << CHEM_BUFFOUT) | (1u << CHEM_MEDX) | (1u << CHEM_MENTATS);
        assert(chem_ap_bonus(s) < 0);
        assert(chem_carry_bonus(s) < 0.0f);
        assert(chem_dt_bonus(s) < 0);
        assert(chem_per_bonus(s) < 0);
        assert(chem_use(s, CHEM_FIXER) == 1);
        assert(chem_ap_bonus(s) == 0 && chem_carry_bonus(s) == 0.0f && chem_dt_bonus(s) == 0 && chem_per_bonus(s) == 0);

        /* Long Haul: overencumbered fast-travel gate */
        s->inventory.carry_weight = 500.0f;
        s->inventory.max_carry_weight = 200.0f;
        assert(engine_can_fast_travel(s) == 0);
        fnv_grant_perk(&s->player_stats, FNV_PERK_LONG_HAUL);
        assert(engine_can_fast_travel(s) == 1);

        /* Crit perks (Light Touch, Laser Commander, Finesse) */
        FnvWeaponDef lw; memset(&lw, 0, sizeof(lw));
        snprintf(lw.name, sizeof(lw.name), "Laser Rifle");
        s->player_stats.equipped_armor = 0; /* Vault 21 light armor */
        int crit0 = fnv_calc_crit_chance(&s->player_stats, &lw);
        fnv_grant_perk(&s->player_stats, FNV_PERK_FINESSE);
        fnv_grant_perk(&s->player_stats, FNV_PERK_LIGHT_TOUCH);
        fnv_grant_perk(&s->player_stats, FNV_PERK_LASER_COMMANDER);
        int crit1 = fnv_calc_crit_chance(&s->player_stats, &lw);
        assert(crit1 >= crit0 + 20);

        /* Animal Friend calms Mojave Gecko */
        ActorEntity gecko; memset(&gecko, 0, sizeof(gecko));
        gecko.active = 1; gecko.is_hostile = 1; gecko.stats.hp = 60; gecko.stats.hp_max = 60;
        snprintf(gecko.name, sizeof(gecko.name), "MOJAVE GECKO");
        assert(world_is_animal_calm(s, &gecko) == 0);
        fnv_grant_perk(&s->player_stats, FNV_PERK_ANIMAL_FRIEND);
        assert(world_is_animal_calm(s, &gecko) == 1);

        /* Hit the Deck (+25 DT vs explosive damage) */
        s->player_stats.hp = 200; s->player_stats.hp_max = 200;
        rpg_damage_player_explosive(s, 45);
        int dmg_no_htd = 200 - s->player_stats.hp;
        s->player_stats.hp = 200;
        fnv_grant_perk(&s->player_stats, FNV_PERK_HIT_THE_DECK);
        rpg_damage_player_explosive(s, 45);
        int dmg_htd = 200 - s->player_stats.hp;
        assert(dmg_htd < dmg_no_htd);

        /* Robotics Expert (+25% dmg vs robots), Super Slam (heavy stagger >= 1.5s) & Meltdown (AoE energy kill blast) */
        s->prop_count = 0;
        s->enemy_count = 2;
        s->player_pos = (Vec3){ 0.0f, 0.0f, 0.0f };
        s->player_ammo = 20;
        s->weapon = lw;
        s->weapon.weapon_class = FNV_WCLASS_ENERGY;
        s->weapon.base_damage = 120; s->weapon.condition = 100.0f; s->weapon.range_units = 50.0f;
        memset(&s->enemies[0], 0, sizeof(ActorEntity));
        memset(&s->enemies[1], 0, sizeof(ActorEntity));
        s->enemies[0].active = 1; s->enemies[0].is_hostile = 1;
        snprintf(s->enemies[0].name, sizeof(s->enemies[0].name), "SENTRY BOT");
        s->enemies[0].pos = (Vec3){ 0.0f, 0.0f, -6.0f }; s->enemies[0].stats.hp = 300; s->enemies[0].stats.hp_max = 300;
        fnv_limbs_init(&s->enemies[0].stats);
        s->enemies[1].active = 1; s->enemies[1].is_hostile = 1;
        s->enemies[1].pos = (Vec3){ 1.0f, 0.0f, -6.0f }; s->enemies[1].stats.hp = 200; s->enemies[1].stats.hp_max = 200;
        fnv_limbs_init(&s->enemies[1].stats);

        /* Super Slam melee VATS stagger */
        s->weapon.weapon_class = FNV_WCLASS_MELEE;
        fnv_grant_perk(&s->player_stats, FNV_PERK_SUPER_SLAM);
        s->vats.executing = 1; s->vats.queue_count = 1; s->vats.exec_cursor = 0; s->vats.exec_timer = 0.0f;
        s->vats.queue[0] = (VatsQueuedShot){ 0, FNV_PART_TORSO, 100, 5 };
        engine_vats_update(s, 0.1f);
        assert(s->enemies[0].stagger_timer >= 1.5f);

        /* Robotics Expert + Meltdown energy kill damages nearby enemy[1] */
        s->weapon.weapon_class = FNV_WCLASS_ENERGY;
        s->enemies[0].stats.hp = 50;
        fnv_grant_perk(&s->player_stats, FNV_PERK_ROBOTICS_EXPERT);
        fnv_grant_perk(&s->player_stats, FNV_PERK_MELTDOWN);
        s->vats.executing = 1; s->vats.queue_count = 1; s->vats.exec_cursor = 0; s->vats.exec_timer = 0.0f;
        s->vats.queue[0] = (VatsQueuedShot){ 0, FNV_PART_TORSO, 100, 5 };
        engine_vats_update(s, 0.1f);
        assert(s->enemies[0].stats.hp == 0 && s->enemies[0].dying == 1);
        assert(s->enemies[1].stats.hp < 200);

        printf("[PASS] I6 Complete Chem Buffs/Withdrawals & All Wired Perks\n");
    }

    /* 6. Important #8: Save v12 NaN / Out-of-Range Clamping for active_chems[] & mines[] */
    {
        engine_init_defaults(s);
        assert(chem_use(s, CHEM_TURBO) == 1);
        s->active_chems[CHEM_TURBO].remaining_sec = NAN;
        s->active_chems[CHEM_TURBO].duration_sec = 99999.0f;
        s->sim_time_scale = 0.01f;
        s->mines[0].active = 1;
        s->mines[0].kind = 99u;
        s->mines[0].pos.x = NAN;
        s->mines[0].arm_timer = -50.0f;

        const char *svp = "/tmp/fnv23_rev/corrupt_v12.fnvsav";
        assert(save_write_slot(s, svp) == 0);

        EngineState *s2 = (EngineState *)calloc(1, sizeof(EngineState));
        assert(s2 != NULL);
        engine_init_defaults(s2);
        assert(save_read_slot(s2, svp) == 0);
        assert(s2->active_chems[CHEM_TURBO].active == 0u);
        assert(s2->sim_time_scale == 1.0f);
        assert(s2->mines[0].active == 0);
        engine_free_assets(s2);
        free(s2);
        printf("[PASS] I8 Save v12 NaN & Out-of-Range Chem/Mine Sanitization\n");
    }

    engine_free_assets(s);
    free(s);
    printf("ALL V23 REVIEW FIX REGRESSION TESTS PASSED\n");
    return 0;
}
