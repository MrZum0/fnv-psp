#ifndef FNV_DECOMP_BRIDGE_H
#define FNV_DECOMP_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Hybrid Architecture Bridge (v0.4.0): momusdigital/fnv_decomp <-> New PSP Engine
 *
 * Isolates portable Fallout: New Vegas game logic cleanly from PSP hardware:
 *  - S.P.E.C.I.A.L., Skills, Perks, Leveling & Skill-Point Allocation
 *  - Limb Condition (6 body parts), Radiation (RAD), Stimpak / RadAway / Doctor's Bag
 *  - Faction Reputation (Fame / Infamy & authentic FNV Reputation Titles)
 *  - Weapon Condition (CND), Repair, Ammo pools, Barter pricing
 *  - V.A.T.S. AP & Hit-Chance, DT/DR with New Vegas 20% minimum damage floor
 */

#define FNV_MAX_INVENTORY 20
#define FNV_FACTION_COUNT 7
#define FNV_PERK_COUNT    8

typedef enum FnvBodyPart {
    FNV_PART_TORSO = 0,
    FNV_PART_HEAD  = 1,
    FNV_PART_L_ARM = 2,
    FNV_PART_R_ARM = 3,
    FNV_PART_L_LEG = 4,
    FNV_PART_R_LEG = 5,
    FNV_PART_COUNT = 6
} FnvBodyPart;

typedef enum FnvFactionId {
    FNV_FAC_GOODSPRINGS   = 0,
    FNV_FAC_POWDERGANGERS = 1,
    FNV_FAC_NCR           = 2,
    FNV_FAC_LEGION        = 3,
    FNV_FAC_STRIP         = 4,
    FNV_FAC_BOOMERS       = 5,
    FNV_FAC_KHANS         = 6
} FnvFactionId;

typedef enum FnvPerkId {
    FNV_PERK_TOUGHNESS    = 0, /* +3 DT */
    FNV_PERK_ACTION_BOY   = 1, /* +15 Max AP */
    FNV_PERK_BLOODY_MESS  = 2, /* +5% All Damage */
    FNV_PERK_SWIFT_LEARNER = 3, /* +10% XP */
    FNV_PERK_COMMANDO     = 4, /* +20% V.A.T.S. accuracy */
    FNV_PERK_RAPID_RELOAD = 5, /* -25% reload time */
    FNV_PERK_EDUCATED     = 6, /* +2 Skill Points per level */
    FNV_PERK_CONFIRMED    = 7  /* +10% damage vs humanoids */
} FnvPerkId;

typedef struct FnvFactionRep {
    uint8_t fame;   /* 0..100 */
    uint8_t infamy; /* 0..100 */
} FnvFactionRep;

typedef struct FnvActorStats {
    int32_t       hp;
    int32_t       hp_max;
    int32_t       ap;
    int32_t       ap_max;
    int32_t       level;
    int32_t       xp;
    int32_t       caps;
    int32_t       karma;
    int32_t       rads;               /* 0..1000 */
    int32_t       dt;                 /* Damage Threshold */
    float         dr;                 /* Damage Resistance (0.0..0.85) */
    uint8_t       special[7];         /* S, P, E, C, I, A, L */
    uint8_t       guns_skill;
    uint8_t       medicine_skill;
    uint8_t       speech_skill;
    uint8_t       barter_skill;
    uint8_t       science_skill;
    uint8_t       repair_skill;
    uint8_t       limb_cnd[FNV_PART_COUNT]; /* 0..100 (0 = crippled) */
    uint16_t      pending_skill_pts;
    uint8_t       pending_perk_picks;
    uint8_t       reserved;
    uint32_t      perk_mask;          /* bitmask of FnvPerkId */
    FnvFactionRep factions[FNV_FACTION_COUNT];
} FnvActorStats;

typedef enum FnvItemKind {
    FNV_ITEM_WEAPON = 0,
    FNV_ITEM_AID    = 1,
    FNV_ITEM_AMMO   = 2,
    FNV_ITEM_MISC   = 3
} FnvItemKind;

typedef struct FnvInventoryItem {
    uint32_t    form_id;
    char        name[28];
    FnvItemKind kind;
    int32_t     quantity;
    float       weight;
    int32_t     value;
    int32_t     effect_power;
} FnvInventoryItem;

typedef struct FnvInventory {
    FnvInventoryItem items[FNV_MAX_INVENTORY];
    int32_t          count;
    float            carry_weight;
    float            max_carry_weight;
} FnvInventory;

typedef struct FnvWeaponDef {
    uint32_t form_id;
    char     name[32];
    char     ammo_name[24];
    int32_t  base_damage;
    int32_t  ap_cost;
    int32_t  clip_size;
    float    range_units;
    float    fire_interval_sec;
    float    spread_deg;
    int32_t  crit_bonus_pct;
    float    condition; /* 0.0..100.0 (FNV CND) */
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

/* Portable game-logic functions */
const char *fnv_bridge_backend_name(void);
int32_t     fnv_calc_max_ap(const FnvActorStats *actor);
int32_t     fnv_calc_max_hp(const FnvActorStats *actor);
int32_t     fnv_calc_effective_dt(const FnvActorStats *actor);
float       fnv_calc_carry_weight(const FnvActorStats *actor);
int32_t     fnv_calc_xp_for_next_level(int32_t level);
int32_t     fnv_award_xp(FnvActorStats *actor, int32_t amount); /* returns 1 on level-up */
int32_t     fnv_calc_stimpak_heal(const FnvActorStats *actor);
int32_t     fnv_calc_radaway_cleanse(const FnvActorStats *actor);
int32_t     fnv_calc_weapon_eff_damage(const FnvWeaponDef *weapon, const FnvActorStats *attacker);
int32_t     fnv_calc_barter_buy_price(int32_t base_value, const FnvActorStats *buyer);
int32_t     fnv_calc_barter_sell_price(int32_t base_value, const FnvActorStats *seller);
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

/* Perks & Faction Reputations */
const char *fnv_perk_name(FnvPerkId perk);
const char *fnv_perk_desc(FnvPerkId perk);
int         fnv_has_perk(const FnvActorStats *actor, FnvPerkId perk);
int         fnv_grant_perk(FnvActorStats *actor, FnvPerkId perk);
const char *fnv_faction_name(FnvFactionId fac);
const char *fnv_faction_rep_title(const FnvFactionRep *rep);
void        fnv_faction_add_rep(FnvActorStats *actor, FnvFactionId fac, int fame_delta, int infamy_delta);

/* Limb condition helpers */
void        fnv_limbs_init(FnvActorStats *actor);
int         fnv_apply_limb_damage(FnvActorStats *actor, FnvBodyPart part, int amount); /* returns 1 if newly crippled */
int         fnv_has_crippled_leg(const FnvActorStats *actor);
int         fnv_has_crippled_arm(const FnvActorStats *actor);
void        fnv_heal_all_limbs(FnvActorStats *actor);

/* Inventory helpers */
void        fnv_inv_init(FnvInventory *inv, const FnvActorStats *actor);
int         fnv_inv_add(FnvInventory *inv, const FnvInventoryItem *item);
int         fnv_inv_find_kind(const FnvInventory *inv, FnvItemKind kind, const char *name_substr);
int         fnv_inv_count_ammo(const FnvInventory *inv, const char *ammo_name);
int         fnv_inv_take_ammo(FnvInventory *inv, const char *ammo_name, int max_take);
int         fnv_inv_consume(FnvInventory *inv, int idx, int qty);
void        fnv_inv_recalc_weight(FnvInventory *inv, const FnvActorStats *actor);

#ifdef __cplusplus
}
#endif

#endif /* FNV_DECOMP_BRIDGE_H */
