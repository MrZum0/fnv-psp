#ifndef FNV_DECOMP_BRIDGE_H
#define FNV_DECOMP_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Hybrid Architecture Bridge: momusdigital/fnv_decomp <-> New PSP Engine
 *
 * The original Fallout: New Vegas decompilation (https://github.com/momusdigital/fnv_decomp)
 * reconstructs x86/MSVC 2008 SP1 game logic for version 1.4.0.525.
 * Direct x86 assembly / Direct3D 9 / Havok / Win32 calls cannot run natively on the
 * PSP's 333 MHz MIPS Allegrex CPU, so this bridge defines a strict platform-neutral
 * ABI separating:
 *   1. Game Logic (ported incrementally from fnv_decomp): S.P.E.C.I.A.L. stats,
 *      V.A.T.S. AP & hit-chance math, weapon DT/DR damage formulas, quest stage FSM,
 *      faction disposition, inventory weight/value, leveling curves.
 *   2. New PSP Runtime (psp_engine/): GU 480x272 renderer, swizzled texture cache,
 *      third-person camera, PSP R/L controls, cell streaming, audio, UI layout.
 *
 * Define FNVPSP_USE_UPSTREAM_DECOMP=1 when linking adapted portable C++ units from
 * a user-provided checkout of momusdigital/fnv_decomp.
 */

typedef struct FnvActorStats {
    int32_t  hp;
    int32_t  hp_max;
    int32_t  ap;
    int32_t  ap_max;
    int32_t  level;
    int32_t  xp;
    int32_t  caps;
    int32_t  dt;         /* Damage Threshold */
    float    dr;         /* Damage Resistance (0.0..0.85) */
    uint8_t  special[7]; /* S, P, E, C, I, A, L */
    uint8_t  guns_skill;
    uint8_t  medicine_skill;
    uint8_t  speech_skill;
    uint8_t  barter_skill;
    uint8_t  science_skill;
    uint8_t  repair_skill;
} FnvActorStats;

typedef enum FnvItemKind {
    FNV_ITEM_WEAPON = 0,
    FNV_ITEM_AID    = 1,
    FNV_ITEM_AMMO   = 2,
    FNV_ITEM_MISC   = 3
} FnvItemKind;

#define FNV_MAX_INVENTORY 16

typedef struct FnvInventoryItem {
    uint32_t    form_id;
    char        name[28];
    FnvItemKind kind;
    int32_t     quantity;
    float       weight;
    int32_t     value;
    int32_t     effect_power; /* e.g., Stimpak heal bonus or weapon damage */
} FnvInventoryItem;

typedef struct FnvInventory {
    FnvInventoryItem items[FNV_MAX_INVENTORY];
    int32_t          count;
    float            carry_weight;
    float            max_carry_weight;
} FnvInventory;

typedef enum FnvBodyPart {
    FNV_PART_TORSO = 0,
    FNV_PART_HEAD  = 1,
    FNV_PART_L_ARM = 2,
    FNV_PART_R_ARM = 3,
    FNV_PART_L_LEG = 4,
    FNV_PART_R_LEG = 5,
    FNV_PART_COUNT = 6
} FnvBodyPart;

typedef struct FnvWeaponDef {
    uint32_t form_id;
    char     name[32];
    int32_t  base_damage;
    int32_t  ap_cost;
    int32_t  clip_size;
    float    range_units;
    float    fire_interval_sec;
    float    spread_deg;
    int32_t  crit_bonus_pct;
} FnvWeaponDef;

typedef struct FnvQuestState {
    uint32_t form_id;
    char     title[40];
    char     objective[48];
    uint16_t stage;
    uint16_t total_stages;
    uint8_t  active;
    uint8_t  completed;
} FnvQuestState;

/* Portable game-logic functions (backed by clean-room equivalents until decomp units link) */
const char *fnv_bridge_backend_name(void);
int32_t     fnv_calc_max_ap(const FnvActorStats *actor);
int32_t     fnv_calc_max_hp(const FnvActorStats *actor);
float       fnv_calc_carry_weight(const FnvActorStats *actor);
int32_t     fnv_calc_xp_for_next_level(int32_t level);
int32_t     fnv_award_xp(FnvActorStats *actor, int32_t amount); /* returns 1 on level-up */
int32_t     fnv_calc_stimpak_heal(const FnvActorStats *actor);
int32_t     fnv_calc_vats_hit_chance(const FnvActorStats *attacker,
                                     const FnvWeaponDef *weapon,
                                     float distance,
                                     FnvBodyPart part);
int32_t     fnv_calc_damage_after_dt_dr(int32_t raw_damage,
                                        const FnvActorStats *target,
                                        FnvBodyPart part,
                                        int is_crit);
int32_t     fnv_calc_vats_ap_cost(const FnvWeaponDef *weapon,
                                  const FnvActorStats *attacker);
const char *fnv_body_part_name(FnvBodyPart part);

/* Inventory helpers */
void        fnv_inv_init(FnvInventory *inv, const FnvActorStats *actor);
int         fnv_inv_add(FnvInventory *inv, const FnvInventoryItem *item);
int         fnv_inv_find_kind(const FnvInventory *inv, FnvItemKind kind, const char *name_substr);
int         fnv_inv_consume(FnvInventory *inv, int idx, int qty);
void        fnv_inv_recalc_weight(FnvInventory *inv, const FnvActorStats *actor);

#ifdef __cplusplus
}
#endif

#endif /* FNV_DECOMP_BRIDGE_H */
