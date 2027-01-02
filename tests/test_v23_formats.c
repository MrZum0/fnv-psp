#define _POSIX_C_SOURCE 200809L
#include "fnvpsp_formats.h"
#include "fnv_decomp_bridge.h"
#include "engine_types.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    /* 1. Format v3 version & magic contracts */
    assert(FNVPSP_VERSION_MAJOR == 0);
    assert(FNVPSP_VERSION_MINOR == 23);
    assert(FNVPSP_VERSION_PATCH == 2);
    assert(FNVPSP_FMT_VERSION == 3u);

    assert(FNVPSP_MAGIC_PLGT == 0x54474C50u); /* "PLGT" */
    assert(FNVPSP_MAGIC_PLUT == 0x54554C50u); /* "PLUT" */
    assert(FNVPSP_MAGIC_PLOD == 0x444F4C50u); /* "PLOD" */

    /* 2. Exact struct sizes & 4-byte Allegrex alignment */
    assert(sizeof(FnvPspPointLight) == 36u);
    assert(sizeof(FnvPspLootItemDef) == 68u);
    assert(sizeof(FnvPspLootContainer) == 16u);
    assert(sizeof(FnvPspLootEntry) == 12u);
    assert(sizeof(FnvPspLodEntry) == 124u);
    assert(sizeof(FnvPspCtdaCond) == 16u);
    assert(sizeof(FnvPspHwSkinVertex) == 36u);

    assert((sizeof(FnvPspPlgtHeader) % 4u) == 0u);
    assert((sizeof(FnvPspLightSpan) % 4u) == 0u);
    assert((sizeof(FnvPspPointLight) % 4u) == 0u);
    assert((sizeof(FnvPspPlutHeader) % 4u) == 0u);
    assert((sizeof(FnvPspLootItemDef) % 4u) == 0u);
    assert((sizeof(FnvPspLootContainer) % 4u) == 0u);
    assert((sizeof(FnvPspLootEntry) % 4u) == 0u);
    assert((sizeof(FnvPspPlodHeader) % 4u) == 0u);
    assert((sizeof(FnvPspLodEntry) % 4u) == 0u);
    assert((sizeof(FnvPspCtdaCond) % 4u) == 0u);
    assert((sizeof(FnvPspPdlgHeader) % 4u) == 0u);
    assert((sizeof(FnvPspDlgLine) % 4u) == 0u);
    assert((sizeof(FnvPspHwSkinVertex) % 4u) == 0u);

    /* Ensure FnvPspLodEntry.model_path has full 96 bytes for long Bethesda LOD paths */
    {
        FnvPspLodEntry le;
        memset(&le, 0, sizeof(le));
        assert(sizeof(le.model_path) == 96u);
    }

    /* Ensure dialogue.pdlg v3 CTDA fields exist */
    {
        FnvPspPdlgHeader dh;
        FnvPspDlgLine dl;
        memset(&dh, 0, sizeof(dh));
        memset(&dl, 0, sizeof(dl));
        dh.cond_count = 42u;
        dl.first_cond = 7u;
        dl.cond_count = 3u;
        assert(dh.cond_count == 42u && dl.first_cond == 7u && dl.cond_count == 3u);
    }

    /* 3. Expanded Retail Caps */
    assert(FNV_MAX_INVENTORY == 96);
    assert(MAX_WEAPONS == 48);
    assert(FNV_PERK_COUNT == 48);
    assert(FNV_ARMOR_COUNT == 28);
    assert(FNV_FACTION_COUNT == 12);
    assert(MAX_LOADED_QUESTS == 64);
    assert(MAX_DLG_CHOICES == 8);
    assert(MAX_CELL_LIGHTS == 32);
    assert(MAX_LOD_CHUNKS == 32);
    assert(MAX_MINES == 16);
    assert(MAX_COMP_ITEMS == 12);
    assert(CHEM_COUNT == 9);
    assert(MINE_KIND_COUNT == 3);

    /* 4. All 48 Perks (64-bit perk_mask) & Mechanical Formula Effects */
    {
        FnvActorStats st;
        memset(&st, 0, sizeof(st));
        st.level = 10;
        for (int i = 0; i < 7; i++) st.special[i] = 6;
        st.guns_skill = 60;
        st.energy_skill = 60;
        st.melee_skill = 60;
        st.unarmed_skill = 60;
        st.explosives_skill = 60;
        st.owned_armor_mask = 1u;
        st.equipped_armor = 1; /* Leather Armor (DT 6) */
        st.hp_max = fnv_calc_max_hp(&st);
        st.hp = st.hp_max;
        st.ap_max = fnv_calc_max_ap(&st);
        st.ap = st.ap_max;

        assert(sizeof(st.perk_mask) == 8u);

        for (int p = 0; p < FNV_PERK_COUNT; p++) {
            const char *nm = fnv_perk_name((FnvPerkId)p);
            const char *ds = fnv_perk_desc((FnvPerkId)p);
            assert(nm != NULL && nm[0] != '\0' && strcmp(nm, "PERK") != 0);
            assert(ds != NULL && ds[0] != '\0');
        }

        /* High-bit perks (> 31) in uint64_t perk_mask */
        assert(fnv_grant_perk(&st, FNV_PERK_MELTDOWN) == 1);
        assert(fnv_grant_perk(&st, FNV_PERK_TERRIFYING_PRESENCE) == 1);
        assert(fnv_has_perk(&st, FNV_PERK_MELTDOWN) == 1);
        assert(fnv_has_perk(&st, FNV_PERK_TERRIFYING_PRESENCE) == 1);
        assert((st.perk_mask & (1ULL << 42)) != 0ULL);
        assert((st.perk_mask & (1ULL << 47)) != 0ULL);
        /* Ensure bit 47 did NOT alias bit 15 via 32-bit shift truncation */
        assert(fnv_has_perk(&st, FNV_PERK_POWER_ARMOR_TRAINING) == 0);

        /* Strong Back -> Carry Weight (+50) */
        float cw_before = fnv_calc_carry_weight(&st);
        assert(fnv_grant_perk(&st, FNV_PERK_STRONG_BACK) == 1);
        assert(fnv_calc_carry_weight(&st) >= cw_before + 49.9f);

        /* Life Giver -> Max HP (+30) */
        int32_t hp_before = fnv_calc_max_hp(&st);
        assert(fnv_grant_perk(&st, FNV_PERK_LIFE_GIVER) == 1);
        assert(fnv_calc_max_hp(&st) == hp_before + 30);

        /* Toughness Rank 2 -> Effective DT (+3) */
        int32_t dt_before = fnv_calc_effective_dt(&st);
        assert(fnv_grant_perk(&st, FNV_PERK_TOUGHNESS_2) == 1);
        assert(fnv_calc_effective_dt(&st) == dt_before + 3);

        /* Action Boy Rank 2 -> Max AP (+15) */
        int32_t ap_before = fnv_calc_max_ap(&st);
        assert(fnv_grant_perk(&st, FNV_PERK_ACTION_BOY_2) == 1);
        assert(fnv_calc_max_ap(&st) == ap_before + 15);

        /* Weapon class perk bonuses: Cowboy, Grunt, Laser Commander, Shotgun Surgeon */
        FnvWeaponDef rev;
        memset(&rev, 0, sizeof(rev));
        snprintf(rev.name, sizeof(rev.name), ".357 MAGNUM REVOLVER");
        rev.base_damage = 40; rev.condition = 100.0f; rev.weapon_class = FNV_WCLASS_GUN;
        int32_t rev_d0 = fnv_calc_weapon_eff_damage(&rev, &st);
        assert(fnv_grant_perk(&st, FNV_PERK_COWBOY) == 1);
        assert(fnv_calc_weapon_eff_damage(&rev, &st) > rev_d0);

        FnvWeaponDef rifle;
        memset(&rifle, 0, sizeof(rifle));
        snprintf(rifle.name, sizeof(rifle.name), "SERVICE RIFLE");
        rifle.base_damage = 40; rifle.condition = 100.0f; rifle.weapon_class = FNV_WCLASS_GUN;
        int32_t rif_d0 = fnv_calc_weapon_eff_damage(&rifle, &st);
        assert(fnv_grant_perk(&st, FNV_PERK_GRUNT) == 1);
        assert(fnv_calc_weapon_eff_damage(&rifle, &st) > rif_d0);

        FnvWeaponDef laser;
        memset(&laser, 0, sizeof(laser));
        snprintf(laser.name, sizeof(laser.name), "LASER RIFLE");
        laser.base_damage = 40; laser.condition = 100.0f; laser.weapon_class = FNV_WCLASS_ENERGY;
        int32_t las_d0 = fnv_calc_weapon_eff_damage(&laser, &st);
        assert(fnv_grant_perk(&st, FNV_PERK_LASER_COMMANDER) == 1);
        assert(fnv_calc_weapon_eff_damage(&laser, &st) > las_d0);

        FnvWeaponDef shotty;
        memset(&shotty, 0, sizeof(shotty));
        snprintf(shotty.name, sizeof(shotty.name), "CARAVAN SHOTGUN");
        shotty.base_damage = 40; shotty.condition = 100.0f; shotty.weapon_class = FNV_WCLASS_GUN;
        int32_t sh_d0 = fnv_calc_weapon_eff_damage(&shotty, &st);
        assert(fnv_grant_perk(&st, FNV_PERK_SHOTGUN_SURGEON) == 1);
        assert(fnv_calc_weapon_eff_damage(&shotty, &st) > sh_d0);
    }

    /* 5. All 28 Armors & 12 Factions */
    for (int a = 0; a < FNV_ARMOR_COUNT; a++) {
        const FnvArmorDef *ad = fnv_get_armor((uint8_t)a);
        assert(ad != NULL && ad->id == (uint8_t)a);
        assert(ad->name[0] != '\0' && ad->dt > 0 && ad->value > 0);
    }
    for (int f = 0; f < FNV_FACTION_COUNT; f++) {
        const char *fn = fnv_faction_name((FnvFactionId)f);
        assert(fn != NULL && fn[0] != '\0' && strcmp(fn, "MOJAVE") != 0);
    }

    /* 6. Save v12 Round-Trip (64-bit perk_mask, 40+ items, companion gear, addiction) & Save v11 Rejection */
    assert(system("rm -rf /tmp/fnv23_fmt_test && mkdir -p /tmp/fnv23_fmt_test/saves") == 0);
    EngineState *s1 = (EngineState *)calloc(1, sizeof(EngineState));
    EngineState *s2 = (EngineState *)calloc(1, sizeof(EngineState));
    assert(s1 && s2);

    engine_init_defaults(s1);
    snprintf(s1->save_path, sizeof(s1->save_path), "/tmp/fnv23_fmt_test/saves/slot0.fnvsav");
    assert(fnv_grant_perk(&s1->player_stats, FNV_PERK_TERRIFYING_PRESENCE) == 1);
    assert(fnv_grant_perk(&s1->player_stats, FNV_PERK_MELTDOWN) == 1);
    assert(fnv_grant_perk(&s1->player_stats, FNV_PERK_STRONG_BACK) == 1);

    /* Add 45 distinct inventory items (well above legacy 28 cap) */
    for (int i = 0; i < 45; i++) {
        FnvInventoryItem it;
        memset(&it, 0, sizeof(it));
        it.form_id = 0x00AA0000u + (uint32_t)i;
        snprintf(it.name, sizeof(it.name), "MOJAVE ITEM %02d", i);
        it.kind = FNV_ITEM_MISC;
        it.quantity = 1 + (i % 3);
        it.weight = 0.5f;
        it.value = 10 + i;
        assert(fnv_inv_add(&s1->inventory, &it) >= 0);
    }
    assert(s1->inventory.count >= 45);

    /* Populate companion gear & chem addiction state */
    s1->companions[COMP_BOONE].recruited = 1;
    s1->companions[COMP_BOONE].gear_count = 2;
    snprintf(s1->companions[COMP_BOONE].gear[0].name, sizeof(s1->companions[COMP_BOONE].gear[0].name), "ANTI-MATERIEL RIFLE");
    s1->companions[COMP_BOONE].gear[0].kind = FNV_ITEM_WEAPON;
    s1->companions[COMP_BOONE].gear[0].quantity = 1;
    s1->companions[COMP_BOONE].gear[0].effect_power = 110;
    snprintf(s1->companions[COMP_BOONE].gear[1].name, sizeof(s1->companions[COMP_BOONE].gear[1].name), "ELITE RIOT GEAR");
    s1->companions[COMP_BOONE].gear[1].kind = FNV_ITEM_ARMOR;
    s1->companions[COMP_BOONE].gear[1].quantity = 1;
    s1->companions[COMP_BOONE].gear[1].effect_power = 23;
    s1->companions[COMP_BOONE].equipped_armor_dt = 22;
    s1->companions[COMP_BOONE].equipped_weap_dmg = 110;
    snprintf(s1->companions[COMP_BOONE].equipped_weap_name,
             sizeof(s1->companions[COMP_BOONE].equipped_weap_name), "ANTI-MATERIEL RIFLE");

    s1->chem_addiction_mask = (1u << CHEM_JET) | (1u << CHEM_PSYCHO);
    s1->fixer_timer = 45.0f;

    const char *sv12 = "/tmp/fnv23_fmt_test/saves/v12.fnvsav";
    assert(save_write_slot(s1, sv12) == 0);

    engine_init_defaults(s2);
    snprintf(s2->save_path, sizeof(s2->save_path), "/tmp/fnv23_fmt_test/saves/slot0.fnvsav");
    assert(save_read_slot(s2, sv12) == 0);

    assert(fnv_has_perk(&s2->player_stats, FNV_PERK_TERRIFYING_PRESENCE) == 1);
    assert(fnv_has_perk(&s2->player_stats, FNV_PERK_MELTDOWN) == 1);
    assert(fnv_has_perk(&s2->player_stats, FNV_PERK_STRONG_BACK) == 1);
    assert(s2->inventory.count == s1->inventory.count && s2->inventory.count >= 45);
    assert(s2->companions[COMP_BOONE].gear_count == 2);
    assert(strcmp(s2->companions[COMP_BOONE].gear[0].name, "ANTI-MATERIEL RIFLE") == 0);
    assert(s2->companions[COMP_BOONE].equipped_armor_dt == 22);
    assert(s2->companions[COMP_BOONE].equipped_weap_dmg == 110);
    assert(s2->chem_addiction_mask == ((1u << CHEM_JET) | (1u << CHEM_PSYCHO)));
    assert(fabsf(s2->fixer_timer - 45.0f) < 0.01f);

    /* Reject crafted Save v11 cleanly */
    const char *sv11 = "/tmp/fnv23_fmt_test/saves/v11.fnvsav";
    {
        FILE *fp = fopen(sv11, "wb");
        assert(fp != NULL);
        uint32_t hdr[16];
        memset(hdr, 0, sizeof(hdr));
        hdr[0] = FNVPSP_MAGIC_SAVE;
        hdr[1] = 11u;
        assert(fwrite(hdr, sizeof(hdr), 1, fp) == 1);
        fclose(fp);
    }
    s2->vats.last_banner[0] = '\0';
    assert(save_read_slot(s2, sv11) != 0);
    assert(strstr(s2->vats.last_banner, "INCOMPATIBLE SAVE V11") != NULL);

    engine_free_assets(s1);
    engine_free_assets(s2);
    free(s1);
    free(s2);

    printf("ALL V23 FORMAT, 48-PERK & SAVE V12 TESTS PASSED\n");
    return 0;
}
