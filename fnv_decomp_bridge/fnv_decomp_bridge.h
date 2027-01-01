#ifndef FNV_DECOMP_BRIDGE_H
#define FNV_DECOMP_BRIDGE_H

#include "fnvpsp_v2.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * momusdigital/fnv_decomp Compatible FormID Game-Logic ABI Bridge (v2)
 * Clean-slate FormID-driven RPG, Combat, V.A.T.S., Companion, World Memory &
 * Save v2 contracts shared between psp_engine, psp_rust_core, and host tests.
 * ============================================================================ */

/* Canonical Fallout: New Vegas retail FormIDs (used for default starts & checks) */
#define FNV2_FORM_CELL_DOC_MITCHELL 0x00104C1Au
#define FNV2_FORM_CELL_GOODSPRINGS  0x000DA726u
#define FNV2_FORM_WORLD_MOJAVE      0x000DA726u
#define FNV2_FORM_VAULT21_SUIT      0x00127C6Bu
#define FNV2_FORM_9MM_PISTOL        0x000E3778u
#define FNV2_FORM_NPC_DOC_MITCHELL  0x00104C0Cu
#define FNV2_FORM_NPC_USANAGI       0x0012224Fu
#define FNV2_FORM_NPC_SUNNY_SMILES  0x00104E85u
#define FNV2_FORM_NPC_VICTOR        0x00104E93u
#define FNV2_FORM_NPC_BENNY         0x0010C6F1u
#define FNV2_FORM_NPC_CAESAR        0x00121139u

/* S.P.E.C.I.A.L. indices */
enum {
    FNV2_STAT_STR = 0, FNV2_STAT_PER = 1, FNV2_STAT_END = 2,
    FNV2_STAT_CHR = 3, FNV2_STAT_INT = 4, FNV2_STAT_AGL = 5,
    FNV2_STAT_LCK = 6, FNV2_STAT_COUNT = 7
};

/* All 13 Fallout: New Vegas skills */
enum {
    FNV2_SKILL_BARTER = 0, FNV2_SKILL_ENERGY = 1, FNV2_SKILL_EXPLOSIVES = 2,
    FNV2_SKILL_GUNS = 3, FNV2_SKILL_LOCKPICK = 4, FNV2_SKILL_MEDICINE = 5,
    FNV2_SKILL_MELEE = 6, FNV2_SKILL_REPAIR = 7, FNV2_SKILL_SCIENCE = 8,
    FNV2_SKILL_SNEAK = 9, FNV2_SKILL_SPEECH = 10, FNV2_SKILL_SURVIVAL = 11,
    FNV2_SKILL_UNARMED = 12, FNV2_SKILL_COUNT = 13
};

/* 16 Core Perks (bit indices into perk_mask) */
enum {
    FNV2_PERK_CONFIRMED_BACHELOR = 0,
    FNV2_PERK_RAPID_RELOAD       = 1,
    FNV2_PERK_EDUCATED           = 2,
    FNV2_PERK_BLOODY_MESS        = 3,
    FNV2_PERK_TOUGHNESS          = 4,
    FNV2_PERK_COMMANDO           = 5,
    FNV2_PERK_SNIPER             = 6,
    FNV2_PERK_ACTION_BOY         = 7,
    FNV2_PERK_JURY_RIGGING       = 8,
    FNV2_PERK_GRIM_REAPER        = 9,
    FNV2_PERK_BETTER_CRITICALS   = 10,
    FNV2_PERK_ADAMANTIUM         = 11,
    FNV2_PERK_CHEMIST            = 12,
    FNV2_PERK_RAD_CHILD          = 13,
    FNV2_PERK_SILENT_RUNNING     = 14,
    FNV2_PERK_POWER_ARMOR_TRAIN  = 15,
    FNV2_PERK_COUNT              = 16
};

/* 9 Canonical New Vegas Medical Clinic Implants (Endurance-capped!) */
enum {
    FNV2_IMPLANT_STR      = 0,
    FNV2_IMPLANT_PER      = 1,
    FNV2_IMPLANT_END      = 2,
    FNV2_IMPLANT_CHR      = 3,
    FNV2_IMPLANT_INT      = 4,
    FNV2_IMPLANT_AGL      = 5,
    FNV2_IMPLANT_LCK      = 6,
    FNV2_IMPLANT_SUBDERM  = 7, /* +4 DT */
    FNV2_IMPLANT_MONOCYTE = 8, /* Slow HP regen */
    FNV2_IMPLANT_COUNT    = 9
};

/* Ammo subtypes */
enum {
    FNV2_AMMO_STD = 0, /* 1.0x dmg, 0 DT mod */
    FNV2_AMMO_HP  = 1, /* 1.75x dmg, 3x target DT */
    FNV2_AMMO_AP  = 2, /* 0.95x dmg, -15 target DT */
    FNV2_AMMO_OC  = 3, /* 1.25x dmg, -2 DT */
    FNV2_AMMO_MC  = 4, /* 1.50x dmg, -5 DT */
    FNV2_AMMO_COUNT = 5
};

/* V.A.T.S. target limbs */
enum {
    FNV2_LIMB_HEAD  = 0,
    FNV2_LIMB_TORSO = 1,
    FNV2_LIMB_LARMS = 2,
    FNV2_LIMB_RARMS = 3,
    FNV2_LIMB_LEGS  = 4,
    FNV2_LIMB_COUNT = 5
};

/* 8 Iconic Companions */
enum {
    FNV2_COMP_EDE     = 0,
    FNV2_COMP_REX     = 1,
    FNV2_COMP_BOONE   = 2,
    FNV2_COMP_CASS    = 3,
    FNV2_COMP_VERONICA= 4,
    FNV2_COMP_ARCADE  = 5,
    FNV2_COMP_RAUL    = 6,
    FNV2_COMP_LILY    = 7,
    FNV2_COMP_COUNT   = 8
};

/* Faction reputation slots */
enum {
    FNV2_FAC_GOODSPRINGS = 0,
    FNV2_FAC_POWDER      = 1,
    FNV2_FAC_NCR         = 2,
    FNV2_FAC_LEGION      = 3,
    FNV2_FAC_STRIP       = 4,
    FNV2_FAC_BOS         = 5,
    FNV2_FAC_BOOMERS     = 6,
    FNV2_FAC_KHANS       = 7,
    FNV2_FAC_COUNT       = 8
};

#define FNV2_MAX_INV_SLOTS     64u
#define FNV2_MAX_QUEST_SLOTS   48u
#define FNV2_MAX_WORLD_MEM     256u
#define FNV2_MAX_NOTES_UNLOCK  64u

typedef struct Fnv2PlayerStats {
    uint8_t  special[FNV2_STAT_COUNT];
    uint8_t  base_endurance; /* Implant cap uses base END before implants */
    uint8_t  skills[FNV2_SKILL_COUNT];
    uint8_t  tag_mask_lo;
    uint8_t  tag_mask_hi;
    uint8_t  traits_mask;
    uint16_t level;
    uint32_t xp;
    int32_t  caps;
    int32_t  karma;
    float    hp, max_hp;
    float    ap, max_ap;
    float    rads;
    float    h2o, fod, slp;  /* Hardcore survival meters (0..1000) */
    uint8_t  hardcore_mode;
    uint8_t  implants_installed;
    uint16_t implant_mask;
    uint32_t perk_mask;
    int16_t  faction_fame[FNV2_FAC_COUNT];
    int16_t  faction_infamy[FNV2_FAC_COUNT];
    uint32_t equipped_weapon_form_id;
    uint32_t equipped_armor_form_id;
    uint32_t equipped_helm_form_id;
    uint8_t  ammo_subtype;
    uint8_t  disguise_faction;
    uint16_t stimpaks;
    float    limb_hp[FNV2_LIMB_COUNT];
} Fnv2PlayerStats;

typedef struct Fnv2InvEntry {
    uint32_t form_id;
    uint16_t count;
    uint8_t  condition_pct; /* 0..100 */
    uint8_t  mod_mask;
} Fnv2InvEntry;

typedef struct Fnv2Inventory {
    uint16_t     count;
    uint16_t     reserved;
    float        carry_weight;
    float        max_carry_weight;
    Fnv2InvEntry items[FNV2_MAX_INV_SLOTS];
} Fnv2Inventory;

typedef struct Fnv2WeaponState {
    uint32_t form_id;
    uint16_t mag_cur;
    uint16_t mag_max;
    uint16_t reserve_ammo;
    uint8_t  ammo_subtype;
    uint8_t  mod_mask;
    float    damage;
    float    condition_pct;
    float    fire_cooldown;
    float    reload_timer;
} Fnv2WeaponState;

typedef struct Fnv2QuestRuntime {
    uint32_t quest_form_id;
    uint16_t stage;
    uint8_t  active;
    uint8_t  completed;
} Fnv2QuestRuntime;

typedef struct Fnv2CompanionState {
    uint8_t recruited;
    uint8_t following;
    uint8_t aggressive;
    uint8_t ranged_pref;
    uint8_t loyalty_stage;
    uint8_t pad[3];
    float   hp;
    float   max_hp;
} Fnv2CompanionState;

/* RAM + Save v2 World Memory (dead enemies, looted containers, unlocked doors) */
typedef struct Fnv2WorldMemEntry {
    uint32_t ref_form_id;
    uint8_t  flags; /* bit0=dead, bit1=looted, bit2=unlocked, bit3=interacted */
    uint8_t  pad[3];
} Fnv2WorldMemEntry;

typedef struct Fnv2WorldMem {
    uint32_t          count;
    Fnv2WorldMemEntry entries[FNV2_MAX_WORLD_MEM];
} Fnv2WorldMem;

typedef struct Fnv2SaveFile {
    uint32_t           magic;        /* FNV2_MAGIC_SAV2 */
    uint32_t           crc32;        /* CRC32 over bytes from .version to end */
    uint16_t           version;      /* FNV2_FORMAT_VERSION (2) */
    uint16_t           slot_index;
    uint32_t           playtime_sec;
    uint32_t           cell_form_id;
    uint32_t           worldspace_id;
    float              player_pos[3];
    float              player_yaw;
    float              time_of_day;  /* 0.0 .. 24.0 hours */
    uint32_t           day_count;
    uint8_t            weather_kind;
    uint8_t            radio_station;
    uint8_t            ending_choice;
    uint8_t            story_flags;
    Fnv2PlayerStats    stats;
    Fnv2Inventory      inv;
    uint16_t           quest_count;
    uint16_t           notes_count;
    Fnv2QuestRuntime   quests[FNV2_MAX_QUEST_SLOTS];
    uint32_t           notes_unlocked[FNV2_MAX_NOTES_UNLOCK];
    uint8_t            markers_discovered[FNV2_MAX_MARKERS / 8u];
    Fnv2CompanionState companions[FNV2_COMP_COUNT];
    Fnv2WorldMem       world_mem;
    char               location_name[32];
} Fnv2SaveFile;

/* Pure-C inline FNV game-logic helpers (matching fnv_decomp 1.4.0.525 formulas) */
static inline int fnv2_has_perk(const Fnv2PlayerStats *ps, uint32_t perk_id) {
    if (!ps || perk_id >= FNV2_PERK_COUNT) return 0;
    return (ps->perk_mask & (1u << perk_id)) ? 1 : 0;
}

static inline int fnv2_apply_implant(Fnv2PlayerStats *ps, uint32_t implant_id) {
    if (!ps || implant_id >= FNV2_IMPLANT_COUNT) return 0;
    if (ps->implant_mask & (1u << implant_id)) return 0;
    uint8_t cap = ps->base_endurance ? ps->base_endurance : ps->special[FNV2_STAT_END];
    if (ps->implants_installed >= cap) return 0;
    ps->implant_mask |= (uint16_t)(1u << implant_id);
    ps->implants_installed++;
    if (implant_id < FNV2_STAT_COUNT && ps->special[implant_id] < 10u) {
        ps->special[implant_id]++;
    }
    return 1;
}

static inline float fnv2_calc_damage(float base_dmg, float cond_01, float target_dt,
                                     float target_dr, uint8_t ammo_sub, int is_crit,
                                     int has_better_crits) {
    if (base_dmg <= 0.0f) return 0.0f;
    if (cond_01 < 0.0f) cond_01 = 0.0f;
    if (cond_01 > 1.0f) cond_01 = 1.0f;
    float cond_mult = 0.5f + 0.5f * cond_01;
    float ammo_mult = 1.0f;
    float dt_eff = target_dt;
    if (ammo_sub == FNV2_AMMO_HP)      { ammo_mult = 1.75f; dt_eff = target_dt * 3.0f; }
    else if (ammo_sub == FNV2_AMMO_AP) { ammo_mult = 0.95f; dt_eff = target_dt - 15.0f; }
    else if (ammo_sub == FNV2_AMMO_OC) { ammo_mult = 1.25f; dt_eff = target_dt - 2.0f; }
    else if (ammo_sub == FNV2_AMMO_MC) { ammo_mult = 1.50f; dt_eff = target_dt - 5.0f; }
    if (dt_eff < 0.0f) dt_eff = 0.0f;

    float raw = base_dmg * cond_mult * ammo_mult;
    if (is_crit) raw += base_dmg * (has_better_crits ? 1.5f : 1.0f);
    if (target_dr > 85.0f) target_dr = 85.0f;
    if (target_dr < 0.0f) target_dr = 0.0f;
    float after_dr = raw * (1.0f - target_dr * 0.01f);
    float floor_20 = after_dr * 0.20f;
    float after_dt = after_dr - dt_eff;
    return (after_dt > floor_20) ? after_dt : floor_20;
}

static inline int fnv2_calc_vats_hit(int skill, float dist_m, uint8_t limb, int has_sniper) {
    float base = 42.0f + (float)skill * 0.58f - dist_m * 1.45f;
    if (limb == FNV2_LIMB_HEAD) {
        base -= 22.0f;
        if (has_sniper) base += 25.0f;
    } else if (limb == FNV2_LIMB_LARMS || limb == FNV2_LIMB_RARMS) {
        base -= 10.0f;
    } else if (limb == FNV2_LIMB_LEGS) {
        base -= 8.0f;
    }
    int pct = (int)(base + 0.5f);
    if (pct < 5) pct = 5;
    if (pct > 95) pct = 95;
    return pct;
}

#ifdef __cplusplus
}
#endif

#endif /* FNV_DECOMP_BRIDGE_H */
