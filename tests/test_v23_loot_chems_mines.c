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

static const DlcDescriptor kLcmDlcs[] = {
    { "FalloutNV.esm", "Base", 22380, FNVPSP_DLC_BASE, 1 }
};
const DlcDescriptor *fnv_get_dlc_table(size_t *out_count) {
    if (out_count) *out_count = 1;
    return kLcmDlcs;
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

static void write_test_plut(const char *path) {
    FnvPspLootItemDef items[4];
    memset(items, 0, sizeof(items));

    /* 0x00700010: WEAP 9mm Submachine Gun */
    items[0].form_id = 0x00700010u;
    items[0].item_kind = (uint8_t)FNV_ITEM_WEAPON;
    items[0].chem_id = 0xFFu; items[0].mine_id = 0xFFu;
    items[0].weapon_class = (uint8_t)FNV_WCLASS_GUN;
    items[0].ammo_kind = 0u; items[0].crit_bonus = 8u;
    items[0].clip_size = 30u; items[0].ap_cost = 20u; items[0].fire_ms = 140u;
    snprintf(items[0].name, sizeof(items[0].name), "9MM SUBMACHINE GUN");
    items[0].value = 240; items[0].stat_power = 20; items[0].weight_q8 = 4u * 256u; items[0].range_m = 30.0f;

    /* 0x00700011: ARMO NCR Ranger Armor (archetype 6) */
    items[1].form_id = 0x00700011u;
    items[1].item_kind = (uint8_t)FNV_ITEM_ARMOR;
    items[1].chem_id = 0xFFu; items[1].mine_id = 0xFFu;
    items[1].weapon_class = 6u; /* NCR RANGER ARMOR archetype */
    snprintf(items[1].name, sizeof(items[1].name), "NCR RANGER ARMOR");
    items[1].value = 950; items[1].stat_power = 20; items[1].weight_q8 = 30u * 256u;

    /* 0x00700012: ALCH Jet chem */
    items[2].form_id = 0x00700012u;
    items[2].item_kind = (uint8_t)FNV_ITEM_AID;
    items[2].chem_id = (uint8_t)CHEM_JET; items[2].mine_id = 0xFFu;
    snprintf(items[2].name, sizeof(items[2].name), "JET");
    items[2].value = 20; items[2].stat_power = 30; items[2].weight_q8 = 26u;

    /* 0x00700013: AMMO 9MM ROUNDS */
    items[3].form_id = 0x00700013u;
    items[3].item_kind = (uint8_t)FNV_ITEM_AMMO;
    items[3].chem_id = 0xFFu; items[3].mine_id = 0xFFu;
    snprintf(items[3].name, sizeof(items[3].name), "9MM ROUNDS");
    items[3].value = 2; items[3].stat_power = 1; items[3].weight_q8 = 5u;

    FnvPspLootContainer conts[5];
    memset(conts, 0, sizeof(conts));
    /* 0x00700001: LVLI (all levels, each item, 0% chance_none) -> SMG + Jet */
    conts[0].form_id = 0x00700001u;
    conts[0].first_entry = 0u; conts[0].entry_count = 2u;
    conts[0].flags = FNVPSP_LOOT_FLAG_IS_LVLI | FNVPSP_LOOT_FLAG_CALC_ALL_LVLS | FNVPSP_LOOT_FLAG_CALC_EACH_ITEM;

    /* 0x00700002: CONT -> LVLI 0x00700001 + NCR Ranger Armor */
    conts[1].form_id = 0x00700002u;
    conts[1].first_entry = 2u; conts[1].entry_count = 2u;
    conts[1].flags = 0u;

    /* 0x00700003 & 0x00700004: Cyclic LVLI A <-> LVLI B (Review Focus #2!) */
    conts[2].form_id = 0x00700003u;
    conts[2].first_entry = 4u; conts[2].entry_count = 1u;
    conts[2].flags = FNVPSP_LOOT_FLAG_IS_LVLI | FNVPSP_LOOT_FLAG_CALC_ALL_LVLS | FNVPSP_LOOT_FLAG_CALC_EACH_ITEM;

    conts[3].form_id = 0x00700004u;
    conts[3].first_entry = 5u; conts[3].entry_count = 2u;
    conts[3].flags = FNVPSP_LOOT_FLAG_IS_LVLI | FNVPSP_LOOT_FLAG_CALC_ALL_LVLS | FNVPSP_LOOT_FLAG_CALC_EACH_ITEM;

    /* 0x00700005: CONT -> Cyclic LVLI 0x00700003 */
    conts[4].form_id = 0x00700005u;
    conts[4].first_entry = 7u; conts[4].entry_count = 1u;
    conts[4].flags = 0u;

    FnvPspLootEntry entries[8] = {
        { 0x00700010u, 1u, 1u, 0u }, /* 0: SMG */
        { 0x00700012u, 1u, 2u, 0u }, /* 1: 2x Jet */
        { 0x00700001u, 1u, 1u, 0u }, /* 2: nested LVLI */
        { 0x00700011u, 1u, 1u, 0u }, /* 3: NCR Ranger Armor */
        { 0x00700004u, 1u, 1u, 0u }, /* 4: cycle A -> B */
        { 0x00700003u, 1u, 1u, 0u }, /* 5: cycle B -> A */
        { 0x00700013u, 1u, 10u, 0u },/* 6: 10x 9mm rounds */
        { 0x00700003u, 1u, 1u, 0u }  /* 7: CONT -> cycle A */
    };

    FnvPspPlutHeader hdr = { FNVPSP_MAGIC_PLUT, FNVPSP_FMT_VERSION, 4u, 5u, 8u, 0u };
    FILE *fp = fopen(path, "wb"); assert(fp != NULL);
    assert(fwrite(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
    assert(fwrite(items, sizeof(FnvPspLootItemDef), 4, fp) == 4);
    assert(fwrite(conts, sizeof(FnvPspLootContainer), 5, fp) == 5);
    assert(fwrite(entries, sizeof(FnvPspLootEntry), 8, fp) == 8);
    fclose(fp);
}

int main(void) {
    assert(system("rm -rf /tmp/fnv23_lcm_test && mkdir -p /tmp/fnv23_lcm_test/data") == 0);
    write_test_plut("/tmp/fnv23_lcm_test/data/world_loot.plut");

    EngineState *s = (EngineState *)calloc(1, sizeof(EngineState));
    assert(s != NULL);
    engine_init_defaults(s);
    snprintf(s->data_dir, sizeof(s->data_dir), "/tmp/fnv23_lcm_test/data");

    /* 1. Data-driven CONT -> LVLI -> WEAP/ARMO/ALCH resolution */
    {
        char summary[96] = "";
        int weaps_before = s->weapon_count;
        int n = loot_resolve_container_disk(s, 0x00700002u, 0x12345u, summary, sizeof(summary));
        assert(n >= 2);
        assert(s->weapon_count == weaps_before + 1);
        int found_smg = 0;
        for (int i = 0; i < s->weapon_count; i++) {
            if (strstr(s->weapons[i].name, "SUBMACHINE") != NULL) found_smg = 1;
        }
        assert(found_smg == 1);

        int ar_idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_ARMOR, "RANGER");
        assert(ar_idx >= 0 && s->inventory.items[ar_idx].effect_power == 6);
        int jet_idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "JET");
        assert(jet_idx >= 0 && s->inventory.items[jet_idx].quantity >= 2);
    }

    /* 2. Review Focus #2: Cyclic LVLI A -> B -> A terminates cleanly at depth cap 4 */
    {
        char summary[96] = "";
        int n = loot_resolve_container_disk(s, 0x00700005u, 0x54321u, summary, sizeof(summary));
        assert(n >= 0); /* Terminated cleanly without infinite loop or stack overflow */
    }

    /* 3. Review Focus #3: Chems, Jet/Turbo slow-mo isolation & expiry, Chemist 2x, Addiction & Fixer */
    {
        s->player_stats.ap = 20;
        s->player_stats.ap_max = 100;
        assert(chem_use(s, CHEM_JET) == 1);
        assert(chem_is_active(s, CHEM_JET) == 1);
        assert(s->sim_time_scale < 0.65f && s->sim_time_scale > 0.45f);
        assert(s->player_stats.ap == 50); /* +30 AP */

        assert(chem_use(s, CHEM_PSYCHO) == 1);
        assert(chem_damage_multiplier(s) >= 1.24f);

        /* Chemist perk doubles duration (Med-X 45s -> 90s) */
        assert(fnv_grant_perk(&s->player_stats, FNV_PERK_CHEMIST) == 1);
        assert(chem_use(s, CHEM_MEDX) == 1);
        assert(s->active_chems[CHEM_MEDX].duration_sec >= 89.0f);

        /* Tick real seconds past Jet's 20s duration (40s with Chemist -> tick 25s first, still active, then 20s more -> expires) */
        chem_step(s, 25.0f);
        assert(chem_is_active(s, CHEM_JET) == 0); /* Jet was used BEFORE Chemist was granted (20s duration!) */
        assert(fabsf(s->sim_time_scale - 1.0f) < 0.001f);

        /* Turbo sets extreme 0.35x slow-mo and expires cleanly to 1.0f */
        assert(chem_use(s, CHEM_TURBO) == 1);
        assert(s->sim_time_scale <= 0.36f && s->sim_time_scale >= 0.34f);
        chem_step(s, 20.0f); /* 8s * 2 (Chemist) = 16s -> expires at 20s */
        assert(chem_is_active(s, CHEM_TURBO) == 0);
        assert(fabsf(s->sim_time_scale - 1.0f) < 0.001f);

        /* Stealth Boy cloak activates with 0% addiction */
        assert(chem_use(s, CHEM_STEALTH_BOY) == 1);
        assert(chem_is_active(s, CHEM_STEALTH_BOY) == 1);
        assert((s->chem_addiction_mask & (1u << CHEM_STEALTH_BOY)) == 0u);

        /* Hydra heals crippled limbs over time */
        s->player_stats.limb_cnd[FNV_PART_L_LEG] = 0;
        assert(fnv_has_crippled_leg(&s->player_stats) == 1);
        assert(chem_use(s, CHEM_HYDRA) == 1);
        chem_step(s, 5.0f);
        assert(s->player_stats.limb_cnd[FNV_PART_L_LEG] > 0);
        assert(fnv_has_crippled_leg(&s->player_stats) == 0);

        /* Repeated Psycho triggers deterministic addiction; Fixer suppresses; Doctor cures */
        for (int k = 0; k < 12; k++) {
            chem_use(s, CHEM_PSYCHO);
        }
        assert((s->chem_addiction_mask & (1u << CHEM_PSYCHO)) != 0u);
        assert(chem_use(s, CHEM_FIXER) == 1);
        assert(s->fixer_timer >= 119.0f);
        chem_clear_addictions(s);
        assert(s->chem_addiction_mask == 0u);
    }

    /* 4. Proximity Landmines: place -> arm -> trigger blast & leg damage -> crouch disarm */
    {
        FnvInventoryItem fm;
        memset(&fm, 0, sizeof(fm));
        snprintf(fm.name, sizeof(fm.name), "FRAG MINE");
        fm.kind = FNV_ITEM_AMMO; fm.quantity = 2; fm.weight = 0.5f; fm.value = 25;
        assert(fnv_inv_add(&s->inventory, &fm) >= 0);

        s->player_pos = (Vec3){ 10.0f, 0.0f, 10.0f };
        s->player_yaw = 0.0f;
        assert(mine_place(s, MINE_FRAG) == 1);
        int mi = -1;
        for (int i = 0; i < MAX_MINES; i++) if (s->mines[i].active) { mi = i; break; }
        assert(mi >= 0 && s->mines[mi].armed == 0u);

        mine_update(s, 0.5f);
        assert(s->mines[mi].armed == 0u);
        mine_update(s, 1.0f);
        assert(s->mines[mi].armed == 1u);

        /* Spawn hostile enemy within 1.5m of armed mine */
        s->enemy_count = 1;
        memset(&s->enemies[0], 0, sizeof(ActorEntity));
        s->enemies[0].active = 1;
        s->enemies[0].is_hostile = 1;
        snprintf(s->enemies[0].name, sizeof(s->enemies[0].name), "POWDER GANGER");
        s->enemies[0].pos = (Vec3){ s->mines[mi].pos.x + 1.0f, 0.0f, s->mines[mi].pos.z };
        s->enemies[0].stats.hp = 150; s->enemies[0].stats.hp_max = 150;
        fnv_limbs_init(&s->enemies[0].stats);

        s->blast_flash_timer = 0.0f;
        mine_update(s, 0.05f);
        assert(s->mines[mi].active == 0);
        assert(s->blast_flash_timer > 0.0f);
        assert(s->enemies[0].stats.hp < 150);
        assert(s->enemies[0].stats.limb_cnd[FNV_PART_L_LEG] < 100);

        /* Place second mine, arm it, crouch near it, and disarm back into inventory */
        s->enemies[0].active = 0;
        int count_before_place = fnv_inv_count_ammo(&s->inventory, "FRAG MINE");
        assert(mine_place(s, MINE_FRAG) == 1);
        assert(fnv_inv_count_ammo(&s->inventory, "FRAG MINE") == count_before_place - 1);
        mine_update(s, 1.5f);
        s->player_crouching = 0;
        assert(mine_try_disarm(s) == 0); /* Must be crouched to disarm! */
        s->player_crouching = 1;
        assert(mine_try_disarm(s) == 1);
        assert(fnv_inv_count_ammo(&s->inventory, "FRAG MINE") == count_before_place);
    }

    engine_free_assets(s);
    free(s);
    printf("ALL V23 LOOT, CHEMS, ADDICTION & LANDMINE TESTS PASSED\n");
    return 0;
}
