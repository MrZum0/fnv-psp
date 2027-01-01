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

#define FNV_MAX_INVENTORY 96
#define FNV_FACTION_COUNT 12
#define FNV_PERK_COUNT    48
#define FNV_IMPLANT_COUNT 9
#define FNV_TRAIT_COUNT   8
#define FNV_SKILL_COUNT   13
#define FNV_ARMOR_COUNT   28
#define FNV_HELM_COUNT    5

/* 3-Slot Weapon Modification Bitmask (v0.13.0) */
#define FNV_WMOD_SCOPE    (1u << 0) /* Optics/Scope: +25% range, +6% crit */
#define FNV_WMOD_EXTMAG   (1u << 1) /* Extended Mag / Heavy Frame: +50% clip */
#define FNV_WMOD_BARREL   (1u << 2) /* Silencer / Rifled Barrel / Splitter: +20% DMG + silent sneak */

typedef enum FnvWeaponClass {
    FNV_WCLASS_GUN       = 0,
    FNV_WCLASS_ENERGY    = 1,
    FNV_WCLASS_MELEE     = 2,
    FNV_WCLASS_UNARMED   = 3,
    FNV_WCLASS_EXPLOSIVE = 4
} FnvWeaponClass;

typedef enum FnvTraitId {
    FNV_TRAIT_WILD_WASTELAND    = 0, /* Unlocks quirky Mojave events & encounters */
    FNV_TRAIT_BUILT_TO_DESTROY  = 1, /* +3% Crit Chance, +15% faster weapon wear */
    FNV_TRAIT_TRIGGER_DISC      = 2, /* +20% V.A.T.S. accuracy, -20% fire rate */
    FNV_TRAIT_FAST_SHOT         = 3, /* +20% fire rate, -20% V.A.T.S. accuracy */
    FNV_TRAIT_GOOD_NATURED      = 4, /* +5 non-combat skills, -5 combat skills */
    FNV_TRAIT_FOUR_EYES         = 5, /* +2 PER with headgear, -1 PER without */
    FNV_TRAIT_KAMIKAZE          = 6, /* +10 Max AP, -2 DT */
    FNV_TRAIT_SKILLED           = 7  /* +5 to all 13 skills, -10% XP gain */
} FnvTraitId;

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
    FNV_FAC_KHANS         = 6,
    FNV_FAC_BROTHERHOOD   = 7,
    FNV_FAC_FOLLOWERS     = 8,
    FNV_FAC_FREESIDE      = 9,
    FNV_FAC_NOVAC         = 10,
    FNV_FAC_WHITE_GLOVE   = 11
} FnvFactionId;

typedef enum FnvChemId {
    CHEM_JET         = 0,
    CHEM_TURBO       = 1,
    CHEM_PSYCHO      = 2,
    CHEM_BUFFOUT     = 3,
    CHEM_MEDX        = 4,
    CHEM_MENTATS     = 5,
    CHEM_STEALTH_BOY = 6,
    CHEM_HYDRA       = 7,
    CHEM_FIXER       = 8,
    CHEM_COUNT       = 9
} FnvChemId;

typedef enum FnvMineKind {
    MINE_FRAG       = 0,
    MINE_PULSE      = 1,
    MINE_BOTTLECAP  = 2,
    MINE_KIND_COUNT = 3
} FnvMineKind;

typedef enum FnvPerkId {
    FNV_PERK_TOUGHNESS            = 0,  /* +3 DT */
    FNV_PERK_ACTION_BOY           = 1,  /* +15 Max AP */
    FNV_PERK_BLOODY_MESS          = 2,  /* +5% All Damage */
    FNV_PERK_SWIFT_LEARNER        = 3,  /* +10% XP */
    FNV_PERK_COMMANDO             = 4,  /* +20% V.A.T.S. accuracy */
    FNV_PERK_RAPID_RELOAD         = 5,  /* -25% reload time */
    FNV_PERK_EDUCATED             = 6,  /* +2 Skill Points per level */
    FNV_PERK_CONFIRMED            = 7,  /* +10% damage vs humanoids */
    FNV_PERK_JURY_RIGGING         = 8,  /* Half repair cap cost + +35% bonus CND restored */
    FNV_PERK_GRIM_REAPERS_SPRINT  = 9,  /* +20 AP restored on every V.A.T.S. kill */
    FNV_PERK_BETTER_CRITICALS     = 10, /* +50% Critical Hit damage */
    FNV_PERK_ADAMANTIUM_SKELETON  = 11, /* -50% incoming limb damage */
    FNV_PERK_CHEMIST              = 12, /* +100% Stimpak / Hardcore chem duration & effectiveness */
    FNV_PERK_RAD_CHILD            = 13, /* Passive HP regeneration when irradiated (RAD >= 200) */
    FNV_PERK_SILENT_RUNNING       = 14, /* Full movement speed while sneaking & harder to spot */
    FNV_PERK_POWER_ARMOR_TRAINING = 15, /* Unlocks full T-45d / T-51b / Remnants Power Armor (+4 DT) */
    /* v0.23.0: 32 New Canonical Fallout: New Vegas Perks (total 48, 64-bit perk_mask) */
    FNV_PERK_SNIPER               = 16, /* +25% V.A.T.S. headshot accuracy */
    FNV_PERK_FINESSE              = 17, /* +5% Critical Chance */
    FNV_PERK_GUNSLINGER           = 18, /* +25% V.A.T.S. accuracy with one-handed pistols/revolvers */
    FNV_PERK_SHOTGUN_SURGEON      = 19, /* Shotguns ignore 10 DT and deal +15% damage */
    FNV_PERK_COWBOY               = 20, /* +25% damage with revolvers, lever-actions, dynamite & knives */
    FNV_PERK_GRUNT                = 21, /* +25% damage with military rifles, 9mm/45 pistols & frags */
    FNV_PERK_LASER_COMMANDER      = 22, /* +15% damage & +10% crit chance with laser weapons */
    FNV_PERK_PLASMA_SPAZ          = 23, /* -20% V.A.T.S. AP cost with plasma weapons */
    FNV_PERK_DEMOLITION_EXPERT    = 24, /* +20% damage with explosives, grenades & landmines */
    FNV_PERK_HIT_THE_DECK         = 25, /* +25 DT against explosive blasts */
    FNV_PERK_SUPER_SLAM           = 26, /* Melee & unarmed hits can stagger/knock down enemies */
    FNV_PERK_PIERCING_STRIKE      = 27, /* Melee & unarmed attacks negate 15 DT (+15% dmg) */
    FNV_PERK_UNSTOPPABLE_FORCE    = 28, /* +20% melee & unarmed damage through blocks */
    FNV_PERK_SLAYER               = 29, /* +30% melee & unarmed attack speed */
    FNV_PERK_STRONG_BACK          = 30, /* +50 lb maximum carry weight */
    FNV_PERK_PACK_RAT             = 31, /* Items weighing <= 2 lb weigh half as much */
    FNV_PERK_LONG_HAUL            = 32, /* Fast travel allowed even while overencumbered */
    FNV_PERK_SCROUNGER            = 33, /* Find extra ammunition inside containers */
    FNV_PERK_FORTUNE_FINDER       = 34, /* Find extra Bottle Caps inside containers */
    FNV_PERK_NERD_RAGE            = 35, /* +15 DT and +20% damage when HP <= 20% */
    FNV_PERK_LIFE_GIVER           = 36, /* +30 permanent Max HP */
    FNV_PERK_TOUGHNESS_2          = 37, /* +3 additional Damage Threshold (DT) */
    FNV_PERK_ACTION_BOY_2         = 38, /* +15 additional Max Action Points */
    FNV_PERK_MATH_WRATH           = 39, /* -10% V.A.T.S. Action Point cost for all weapons */
    FNV_PERK_CONCENTRATED_FIRE    = 40, /* +5% V.A.T.S. accuracy bonus on follow-up shots */
    FNV_PERK_CENTER_OF_MASS       = 41, /* +15% V.A.T.S. torso & limb damage */
    FNV_PERK_MELTDOWN             = 42, /* Energy weapon kills emit a plasma corona blast */
    FNV_PERK_LIVING_ANATOMY       = 43, /* +5% all weapon damage & reveals target DT */
    FNV_PERK_ANIMAL_FRIEND        = 44, /* Wasteland wildlife becomes less aggressive */
    FNV_PERK_ROBOTICS_EXPERT      = 45, /* +25% damage vs Securitrons & robots */
    FNV_PERK_LIGHT_TOUCH          = 46, /* +5% crit chance & +2 DT in light armor (<=15 lb) */
    FNV_PERK_TERRIFYING_PRESENCE  = 47  /* Unlocks intimidating dialogue options & CTDA checks */
} FnvPerkId;

/* New Vegas Medical Clinic (Dr. Usanagi) 9 Canonical Implants (capped by Endurance!) */
typedef enum FnvImplantId {
    FNV_IMPLANT_STR      = 0, /* Hypertrophy Accelerator (+1 STR, 4000 caps) */
    FNV_IMPLANT_PER      = 1, /* Optics Enhancer (+1 PER, 4000 caps) */
    FNV_IMPLANT_END      = 2, /* Nociception Regulator (+1 END, 4000 caps) */
    FNV_IMPLANT_CHA      = 3, /* Empathy Synthesizer (+1 CHA, 4000 caps) */
    FNV_IMPLANT_INT      = 4, /* Logic Co-Processor (+1 INT, 4000 caps) */
    FNV_IMPLANT_AGI      = 5, /* Reflex Booster (+1 AGI, 4000 caps) */
    FNV_IMPLANT_LCK      = 6, /* Probability Calculator (+1 LCK, 4000 caps) */
    FNV_IMPLANT_SUBDERMAL= 7, /* Sub-Dermal Armor (+4 DT permanent, 8000 caps) */
    FNV_IMPLANT_MONOCYTE = 8  /* Monocyte Breeder (passive HP regeneration, 12000 caps) */
} FnvImplantId;

typedef struct FnvFactionRep {
    uint8_t fame;   /* 0..100 */
    uint8_t infamy; /* 0..100 */
} FnvFactionRep;

typedef struct FnvArmorDef {
    uint8_t  id;
    char     name[28];
    int32_t  dt;
    float    weight;
    int32_t  value;
    uint32_t torso_abgr;
    uint32_t leg_abgr;
    uint32_t tint_abgr;
    char     bonus_desc[24];
} FnvArmorDef;

typedef struct FnvHelmDef {
    uint8_t  id;
    char     name[24];
    int32_t  dt;
    int32_t  crit_bonus;
    int32_t  value;
    uint32_t color_abgr;
    uint8_t  has_visor; /* 1 = glowing red NCR Ranger Riot visor */
} FnvHelmDef;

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
    int32_t       dehydration;        /* 0..1000 Hardcore H2O */
    int32_t       starvation;         /* 0..1000 Hardcore FOD */
    int32_t       dt;                 /* Base/Bonus Damage Threshold */
    float         dr;                 /* Damage Resistance (0.0..0.85) */
    uint8_t       special[7];         /* S, P, E, C, I, A, L */
    /* All 13 Original Fallout: New Vegas Skills */
    uint8_t       guns_skill;
    uint8_t       medicine_skill;
    uint8_t       speech_skill;
    uint8_t       barter_skill;
    uint8_t       science_skill;
    uint8_t       repair_skill;
    uint8_t       energy_skill;
    uint8_t       explosives_skill;
    uint8_t       lockpick_skill;
    uint8_t       melee_skill;
    uint8_t       sneak_skill;
    uint8_t       survival_skill;
    uint8_t       unarmed_skill;
    uint8_t       limb_cnd[FNV_PART_COUNT]; /* 0..100 (0 = crippled) */
    uint16_t      pending_skill_pts;
    uint8_t       pending_perk_picks;
    uint8_t       difficulty;         /* 0=NORMAL, 1=HARD, 2=VERY HARD */
    uint8_t       hardcore;           /* 0=OFF, 1=HARDCORE MODE */
    uint8_t       equipped_armor;     /* 0..FNV_ARMOR_COUNT-1 */
    uint8_t       equipped_helm;      /* 0..FNV_HELM_COUNT-1 */
    uint8_t       chargen_done;       /* 1 after Doc Mitchell Vigor Tester / CharGen */
    uint32_t      owned_armor_mask;
    uint32_t      owned_helm_mask;
    uint64_t      perk_mask;          /* 64-bit bitmask of FnvPerkId (48 canonical perks) */
    uint32_t      trait_mask;         /* bitmask of FnvTraitId (max 2 active) */
    uint32_t      tag_skill_mask;     /* bitmask of 3 tagged skills (+15 each) */
    uint16_t      implant_mask;       /* bitmask of FnvImplantId (0..8 Dr. Usanagi Clinic Implants) */
    uint16_t      implant_pad;
    FnvFactionRep factions[FNV_FACTION_COUNT];
} FnvActorStats;

typedef enum FnvItemKind {
    FNV_ITEM_WEAPON = 0,
    FNV_ITEM_AID    = 1,
    FNV_ITEM_AMMO   = 2,
    FNV_ITEM_MISC   = 3,
    FNV_ITEM_ARMOR  = 4,
    FNV_ITEM_HELM   = 5,
    FNV_ITEM_MOD    = 6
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
    float    condition;    /* 0.0..100.0 (FNV CND) */
    uint8_t  mod_mask;     /* Bitmask of FNV_WMOD_* attached mods */
    uint8_t  weapon_class; /* FnvWeaponClass */
    uint16_t w_pad;
} FnvWeaponDef;

#define FNV_MAX_QUEST_OBJS 6

typedef struct FnvQuestObjective {
    char    text[44];
    uint8_t status;   /* 0=hidden, 1=active [ ], 2=completed [X], 3=failed [-] */
    uint8_t optional; /* 1=(OPT) optional sub-objective */
} FnvQuestObjective;

typedef struct FnvQuestState {
    uint32_t          form_id;
    char              title[40];
    char              objective[48];
    char              journal_note[68];
    uint16_t          stage;
    uint16_t          total_stages;
    uint8_t           active;
    uint8_t           completed;
    uint8_t           failed;
    uint8_t           target_hub; /* Exact Mojave hub index (0..27) for compass & Pip-Boy Map */
    uint8_t           obj_count;
    FnvQuestObjective objectives[FNV_MAX_QUEST_OBJS];
} FnvQuestState;

/* Portable game-logic functions */
const char *fnv_bridge_backend_name(void);
int         fnv_str_contains_ci(const char *hay, const char *needle);
int32_t     fnv_calc_crit_chance(const FnvActorStats *attacker, const FnvWeaponDef *weapon);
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

/* Full 13 Skills, Original FNV Armor & Headgear Systems */
const char        *fnv_skill_name(int skill_idx);
uint8_t           *fnv_skill_ptr(FnvActorStats *actor, int skill_idx);
const FnvArmorDef *fnv_get_armor(uint8_t armor_id);
const FnvHelmDef  *fnv_get_helm(uint8_t helm_id);
const char        *fnv_difficulty_name(uint8_t diff);

/* Perks, Traits, Karma, Weapon Mods & Faction Disguises */
const char *fnv_perk_name(FnvPerkId perk);
const char *fnv_perk_desc(FnvPerkId perk);
int         fnv_has_perk(const FnvActorStats *actor, FnvPerkId perk);
int         fnv_grant_perk(FnvActorStats *actor, FnvPerkId perk);
const char *fnv_implant_name(FnvImplantId imp);
int32_t     fnv_implant_cost(FnvImplantId imp);
int         fnv_implant_count_installed(const FnvActorStats *actor);
int         fnv_can_install_implant(const FnvActorStats *actor, FnvImplantId imp);
int         fnv_install_implant(FnvActorStats *actor, FnvImplantId imp);
const char *fnv_trait_name(FnvTraitId trait);
const char *fnv_trait_desc(FnvTraitId trait);
int         fnv_has_trait(const FnvActorStats *actor, FnvTraitId trait);
const char *fnv_karma_title(int32_t karma);
int         fnv_armor_disguise_faction(uint8_t armor_id); /* -1 if non-faction armor */
const char *fnv_weapon_mod_name(uint8_t mod_bit);
int32_t     fnv_calc_weapon_eff_clip(const FnvWeaponDef *weapon);
float       fnv_calc_weapon_eff_range(const FnvWeaponDef *weapon);
float       fnv_calc_weapon_eff_interval(const FnvWeaponDef *weapon, const FnvActorStats *attacker);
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
