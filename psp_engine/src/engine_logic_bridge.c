#include "../../fnv_decomp_bridge/fnv_decomp_bridge.h"
#include "../../psp_rust_core/include/fnv_psp_rs.h"
#include <ctype.h>
#include <string.h>

int fnv_str_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

int32_t fnv_calc_crit_chance(const FnvActorStats *attacker, const FnvWeaponDef *weapon) {
    if (!attacker) return 0;
    int32_t c = attacker->special[6]; /* 1% per Luck */
    if (fnv_has_trait(attacker, FNV_TRAIT_BUILT_TO_DESTROY)) c += 3;
    if (fnv_has_perk(attacker, FNV_PERK_FINESSE)) c += 5;
    const FnvArmorDef *ar = fnv_get_armor(attacker->equipped_armor);
    if (fnv_has_perk(attacker, FNV_PERK_LIGHT_TOUCH) && ar && ar->weight <= 15.0f) c += 5;
    if (weapon && fnv_has_perk(attacker, FNV_PERK_LASER_COMMANDER) &&
        (fnv_str_contains_ci(weapon->name, "LASER") || fnv_str_contains_ci(weapon->name, "TRI-BEAM") ||
         fnv_str_contains_ci(weapon->name, "GATLING"))) {
        c += 10;
    }
    if (c < 0) c = 0;
    if (c > 95) c = 95;
    return c;
}

/*
 * Portable Fallout: New Vegas game-logic bridge (v0.11.0).
 * Delegates hot ballistics, V.A.T.S., culling, terrain & streaming math to
 * compiled no_std Rust (`psp_rust_core/libfnv_psp_rs.a`).
 */

const char *fnv_bridge_backend_name(void) {
    return fnv_rs_backend_name();
}

int fnv_has_perk(const FnvActorStats *actor, FnvPerkId perk) {
    if (!actor || (int)perk < 0 || (int)perk >= FNV_PERK_COUNT) return 0;
    return (actor->perk_mask & (1ULL << (unsigned)perk)) ? 1 : 0;
}

int fnv_grant_perk(FnvActorStats *actor, FnvPerkId perk) {
    if (!actor || (int)perk < 0 || (int)perk >= FNV_PERK_COUNT) return 0;
    if (fnv_has_perk(actor, perk)) return 0;
    actor->perk_mask |= (1ULL << (unsigned)perk);
    int32_t old_hp_max = actor->hp_max;
    actor->hp_max = fnv_calc_max_hp(actor);
    if (actor->hp_max > old_hp_max) actor->hp += (actor->hp_max - old_hp_max);
    if (actor->hp > actor->hp_max) actor->hp = actor->hp_max;
    actor->ap_max = fnv_calc_max_ap(actor);
    if (actor->ap > actor->ap_max) actor->ap = actor->ap_max;
    return 1;
}

const char *fnv_perk_name(FnvPerkId perk) {
    switch (perk) {
        case FNV_PERK_TOUGHNESS:            return "TOUGHNESS";
        case FNV_PERK_ACTION_BOY:           return "ACTION BOY";
        case FNV_PERK_BLOODY_MESS:          return "BLOODY MESS";
        case FNV_PERK_SWIFT_LEARNER:        return "SWIFT LEARNER";
        case FNV_PERK_COMMANDO:             return "COMMANDO";
        case FNV_PERK_RAPID_RELOAD:         return "RAPID RELOAD";
        case FNV_PERK_EDUCATED:             return "EDUCATED";
        case FNV_PERK_CONFIRMED:            return "CONFIRMED BACH.";
        case FNV_PERK_JURY_RIGGING:         return "JURY RIGGING";
        case FNV_PERK_GRIM_REAPERS_SPRINT:  return "GRIM REAPER";
        case FNV_PERK_BETTER_CRITICALS:     return "BETTER CRITS";
        case FNV_PERK_ADAMANTIUM_SKELETON:  return "ADAMANTIUM SKEL";
        case FNV_PERK_CHEMIST:              return "CHEMIST";
        case FNV_PERK_RAD_CHILD:            return "RAD CHILD";
        case FNV_PERK_SILENT_RUNNING:       return "SILENT RUNNING";
        case FNV_PERK_POWER_ARMOR_TRAINING: return "POWER ARMOR TRN";
        case FNV_PERK_SNIPER:               return "SNIPER";
        case FNV_PERK_FINESSE:              return "FINESSE";
        case FNV_PERK_GUNSLINGER:           return "GUNSLINGER";
        case FNV_PERK_SHOTGUN_SURGEON:      return "SHOTGUN SURGEON";
        case FNV_PERK_COWBOY:               return "COWBOY";
        case FNV_PERK_GRUNT:                return "GRUNT";
        case FNV_PERK_LASER_COMMANDER:      return "LASER COMMANDER";
        case FNV_PERK_PLASMA_SPAZ:          return "PLASMA SPAZ";
        case FNV_PERK_DEMOLITION_EXPERT:    return "DEMOLITION EXP.";
        case FNV_PERK_HIT_THE_DECK:         return "HIT THE DECK!";
        case FNV_PERK_SUPER_SLAM:           return "SUPER SLAM!";
        case FNV_PERK_PIERCING_STRIKE:      return "PIERCING STRIKE";
        case FNV_PERK_UNSTOPPABLE_FORCE:    return "UNSTOPPABLE FRC";
        case FNV_PERK_SLAYER:               return "SLAYER";
        case FNV_PERK_STRONG_BACK:          return "STRONG BACK";
        case FNV_PERK_PACK_RAT:             return "PACK RAT";
        case FNV_PERK_LONG_HAUL:            return "LONG HAUL";
        case FNV_PERK_SCROUNGER:            return "SCROUNGER";
        case FNV_PERK_FORTUNE_FINDER:       return "FORTUNE FINDER";
        case FNV_PERK_NERD_RAGE:            return "NERD RAGE!";
        case FNV_PERK_LIFE_GIVER:           return "LIFE GIVER";
        case FNV_PERK_TOUGHNESS_2:          return "TOUGHNESS RK 2";
        case FNV_PERK_ACTION_BOY_2:         return "ACTION BOY RK 2";
        case FNV_PERK_MATH_WRATH:           return "MATH WRATH";
        case FNV_PERK_CONCENTRATED_FIRE:    return "CONCENTRATED FR";
        case FNV_PERK_CENTER_OF_MASS:       return "CENTER OF MASS";
        case FNV_PERK_MELTDOWN:             return "MELTDOWN";
        case FNV_PERK_LIVING_ANATOMY:       return "LIVING ANATOMY";
        case FNV_PERK_ANIMAL_FRIEND:        return "ANIMAL FRIEND";
        case FNV_PERK_ROBOTICS_EXPERT:      return "ROBOTICS EXPERT";
        case FNV_PERK_LIGHT_TOUCH:          return "LIGHT TOUCH";
        case FNV_PERK_TERRIFYING_PRESENCE:  return "TERRIFYING PRES";
        default:                            return "PERK";
    }
}

const char *fnv_perk_desc(FnvPerkId perk) {
    switch (perk) {
        case FNV_PERK_TOUGHNESS:            return "+3 DAMAGE THRESHOLD (DT)";
        case FNV_PERK_ACTION_BOY:           return "+15 MAX ACTION POINTS";
        case FNV_PERK_BLOODY_MESS:          return "+5% BONUS DAMAGE WITH ALL WEAPONS";
        case FNV_PERK_SWIFT_LEARNER:        return "+10% BONUS XP GAINED";
        case FNV_PERK_COMMANDO:             return "+20% V.A.T.S. ACCURACY";
        case FNV_PERK_RAPID_RELOAD:         return "25% FASTER WEAPON RELOAD";
        case FNV_PERK_EDUCATED:             return "+2 SKILL POINTS PER LEVEL UP";
        case FNV_PERK_CONFIRMED:            return "+10% DAMAGE IN COMBAT";
        case FNV_PERK_JURY_RIGGING:         return "HALF REPAIR COST + +35% CND RESTORED";
        case FNV_PERK_GRIM_REAPERS_SPRINT:  return "+20 AP RESTORED ON EVERY V.A.T.S. KILL";
        case FNV_PERK_BETTER_CRITICALS:     return "+50% CRITICAL HIT DAMAGE";
        case FNV_PERK_ADAMANTIUM_SKELETON:  return "-50% INCOMING LIMB DAMAGE";
        case FNV_PERK_CHEMIST:              return "2X CHEM DURATION & STIMPAK HEALING";
        case FNV_PERK_RAD_CHILD:            return "PASSIVE HP REGEN WHEN IRRADIATED";
        case FNV_PERK_SILENT_RUNNING:       return "FULL MOVE SPEED WHILE CROUCH-SNEAKING";
        case FNV_PERK_POWER_ARMOR_TRAINING: return "UNLOCKS FULL T-45D/T-51B POWER ARMOR (+4 DT)";
        case FNV_PERK_SNIPER:               return "+25% V.A.T.S. HEADSHOT ACCURACY";
        case FNV_PERK_FINESSE:              return "+5% CRITICAL HIT CHANCE";
        case FNV_PERK_GUNSLINGER:           return "+25% V.A.T.S. ACCURACY WITH PISTOLS";
        case FNV_PERK_SHOTGUN_SURGEON:      return "SHOTGUNS IGNORE 10 DT & DEAL +15% DMG";
        case FNV_PERK_COWBOY:               return "+25% DMG W/ REVOLVERS, LEVER-ACTIONS & KNIVES";
        case FNV_PERK_GRUNT:                return "+25% DMG W/ MILITARY RIFLES, 9MM & FRAGS";
        case FNV_PERK_LASER_COMMANDER:      return "+15% DMG & +10% CRIT WITH LASER WEAPONS";
        case FNV_PERK_PLASMA_SPAZ:          return "-20% V.A.T.S. AP COST WITH PLASMA WEAPONS";
        case FNV_PERK_DEMOLITION_EXPERT:    return "+20% DAMAGE WITH EXPLOSIVES & LANDMINES";
        case FNV_PERK_HIT_THE_DECK:         return "+25 DT AGAINST EXPLOSIVE BLASTS";
        case FNV_PERK_SUPER_SLAM:           return "MELEE & UNARMED ATTACKS KNOCK BACK FOES";
        case FNV_PERK_PIERCING_STRIKE:      return "MELEE & UNARMED NEGATES 15 DT (+15% DMG)";
        case FNV_PERK_UNSTOPPABLE_FORCE:    return "+20% MELEE & UNARMED DAMAGE";
        case FNV_PERK_SLAYER:               return "+30% FASTER MELEE & UNARMED SWINGS";
        case FNV_PERK_STRONG_BACK:          return "+50 LB MAXIMUM CARRY WEIGHT";
        case FNV_PERK_PACK_RAT:             return "ITEMS <= 2 LB WEIGH HALF AS MUCH";
        case FNV_PERK_LONG_HAUL:            return "FAST TRAVEL EVEN WHILE OVERENCUMBERED";
        case FNV_PERK_SCROUNGER:            return "FIND EXTRA AMMUNITION IN CONTAINERS";
        case FNV_PERK_FORTUNE_FINDER:       return "FIND EXTRA BOTTLE CAPS IN CONTAINERS";
        case FNV_PERK_NERD_RAGE:            return "+15 DT & +20% DMG WHEN HP <= 20%";
        case FNV_PERK_LIFE_GIVER:           return "+30 PERMANENT MAX HIT POINTS";
        case FNV_PERK_TOUGHNESS_2:          return "+3 ADDITIONAL DAMAGE THRESHOLD (DT)";
        case FNV_PERK_ACTION_BOY_2:         return "+15 ADDITIONAL MAX ACTION POINTS";
        case FNV_PERK_MATH_WRATH:           return "-10% V.A.T.S. ACTION POINT COST";
        case FNV_PERK_CONCENTRATED_FIRE:    return "+5% V.A.T.S. ACCURACY ON FOLLOW-UP SHOTS";
        case FNV_PERK_CENTER_OF_MASS:       return "+15% V.A.T.S. TORSO & LIMB DAMAGE";
        case FNV_PERK_MELTDOWN:             return "ENERGY KILLS TRIGGER CORONA PLASMA BLAST";
        case FNV_PERK_LIVING_ANATOMY:       return "+5% ALL WEAPON DAMAGE & REVEALS TARGET DT";
        case FNV_PERK_ANIMAL_FRIEND:        return "WASTELAND ANIMALS IGNORE THE COURIER";
        case FNV_PERK_ROBOTICS_EXPERT:      return "+25% DAMAGE AGAINST ROBOTS & SECURITRONS";
        case FNV_PERK_LIGHT_TOUCH:          return "+5% CRIT & +2 DT IN LIGHT ARMOR";
        case FNV_PERK_TERRIFYING_PRESENCE:  return "UNLOCKS INTIMIDATING DIALOGUE CHECKS";
        default:                            return "";
    }
}

const char *fnv_implant_name(FnvImplantId imp) {
    switch (imp) {
        case FNV_IMPLANT_STR:       return "STR IMPLANT (+1 STR)";
        case FNV_IMPLANT_PER:       return "PER IMPLANT (+1 PER)";
        case FNV_IMPLANT_END:       return "END IMPLANT (+1 END)";
        case FNV_IMPLANT_CHA:       return "CHA IMPLANT (+1 CHA)";
        case FNV_IMPLANT_INT:       return "INT IMPLANT (+1 INT)";
        case FNV_IMPLANT_AGI:       return "AGI IMPLANT (+1 AGI)";
        case FNV_IMPLANT_LCK:       return "LCK IMPLANT (+1 LCK)";
        case FNV_IMPLANT_SUBDERMAL: return "SUB-DERMAL ARMOR (+4 DT)";
        case FNV_IMPLANT_MONOCYTE:  return "MONOCYTE BREEDER (HP REGEN)";
        default:                    return "CLINIC IMPLANT";
    }
}

int32_t fnv_implant_cost(FnvImplantId imp) {
    if (imp == FNV_IMPLANT_SUBDERMAL) return 8000;
    if (imp == FNV_IMPLANT_MONOCYTE)  return 12000;
    return 4000;
}

int fnv_implant_count_installed(const FnvActorStats *actor) {
    if (!actor) return 0;
    int cnt = 0;
    for (int i = 0; i < FNV_IMPLANT_COUNT; i++) {
        if (actor->implant_mask & (1u << (unsigned)i)) cnt++;
    }
    return cnt;
}

int fnv_can_install_implant(const FnvActorStats *actor, FnvImplantId imp) {
    if (!actor || (int)imp < 0 || (int)imp >= FNV_IMPLANT_COUNT) return 0;
    if (actor->implant_mask & (1u << (unsigned)imp)) return 0;
    /* Retail FNV rule: max clinic implants equals base Endurance (excl. Endurance implant itself)! */
    int base_end = (int)actor->special[2] - ((actor->implant_mask & (1u << FNV_IMPLANT_END)) ? 1 : 0);
    if (base_end < 1) base_end = 1;
    return (fnv_implant_count_installed(actor) < base_end) ? 1 : 0;
}

int fnv_install_implant(FnvActorStats *actor, FnvImplantId imp) {
    if (!fnv_can_install_implant(actor, imp)) return 0;
    actor->implant_mask |= (uint16_t)(1u << (unsigned)imp);
    if ((int)imp >= 0 && (int)imp < 7) {
        if (actor->special[imp] < 10) actor->special[imp]++;
    }
    actor->hp_max = fnv_calc_max_hp(actor);
    if (actor->hp > actor->hp_max) actor->hp = actor->hp_max;
    actor->ap_max = fnv_calc_max_ap(actor);
    if (actor->ap > actor->ap_max) actor->ap = actor->ap_max;
    return 1;
}

const char *fnv_faction_name(FnvFactionId fac) {
    switch (fac) {
        case FNV_FAC_GOODSPRINGS:   return "GOODSPRINGS";
        case FNV_FAC_POWDERGANGERS: return "POWDER GANGERS";
        case FNV_FAC_NCR:           return "NCR";
        case FNV_FAC_LEGION:        return "CAESAR'S LEGION";
        case FNV_FAC_STRIP:         return "NEW VEGAS STRIP";
        case FNV_FAC_BOOMERS:       return "BOOMERS";
        case FNV_FAC_KHANS:         return "GREAT KHANS";
        case FNV_FAC_BROTHERHOOD:   return "BROTHERHOOD";
        case FNV_FAC_FOLLOWERS:     return "FOLLOWERS";
        case FNV_FAC_FREESIDE:      return "FREESIDE";
        case FNV_FAC_NOVAC:         return "NOVAC";
        case FNV_FAC_WHITE_GLOVE:   return "WHITE GLOVE";
        default:                    return "MOJAVE";
    }
}

const char *fnv_faction_rep_title(const FnvFactionRep *rep) {
    int f = rep ? rep->fame : 0;
    int inf = rep ? rep->infamy : 0;
    if (f < 15 && inf < 15) return "NEUTRAL";
    if (f >= 75 && inf < 15) return "IDOLIZED";
    if (f >= 45 && inf < 15) return "LIKED";
    if (f >= 15 && inf < 15) return "ACCEPTED";
    if (inf >= 75 && f < 15) return "VILIFIED";
    if (inf >= 45 && f < 15) return "HATED";
    if (inf >= 15 && f < 15) return "SHUNNED";
    if (f >= 45 && inf >= 45) return "WILD CHILD";
    if (f > inf) return "SOFT-HEARTED DEVIL";
    return "MERCIFUL THUG";
}

void fnv_faction_add_rep(FnvActorStats *actor, FnvFactionId fac, int fame_delta, int infamy_delta) {
    if (!actor || (int)fac < 0 || (int)fac >= FNV_FACTION_COUNT) return;
    int f = (int)actor->factions[fac].fame + fame_delta;
    int inf = (int)actor->factions[fac].infamy + infamy_delta;
    if (f < 0) f = 0;
    if (f > 100) f = 100;
    if (inf < 0) inf = 0;
    if (inf > 100) inf = 100;
    actor->factions[fac].fame = (uint8_t)f;
    actor->factions[fac].infamy = (uint8_t)inf;
}

int32_t fnv_calc_max_ap(const FnvActorStats *actor) {
    int32_t agi = actor->special[5];
    if (agi < 1) agi = 1;
    if (agi > 10) agi = 10;
    int32_t ap = 65 + (3 * agi);
    if (fnv_has_perk(actor, FNV_PERK_ACTION_BOY))   ap += 15;
    if (fnv_has_perk(actor, FNV_PERK_ACTION_BOY_2)) ap += 15;
    if (fnv_has_trait(actor, FNV_TRAIT_KAMIKAZE))   ap += 10;
    return ap;
}

int fnv_has_trait(const FnvActorStats *actor, FnvTraitId trait) {
    if (!actor || (int)trait < 0 || (int)trait >= FNV_TRAIT_COUNT) return 0;
    return (actor->trait_mask & (1u << (uint32_t)trait)) ? 1 : 0;
}

const char *fnv_trait_name(FnvTraitId trait) {
    switch (trait) {
        case FNV_TRAIT_WILD_WASTELAND:   return "WILD WASTELAND";
        case FNV_TRAIT_BUILT_TO_DESTROY: return "BUILT TO DESTROY";
        case FNV_TRAIT_TRIGGER_DISC:     return "TRIGGER DISCIPLINE";
        case FNV_TRAIT_FAST_SHOT:        return "FAST SHOT";
        case FNV_TRAIT_GOOD_NATURED:     return "GOOD NATURED";
        case FNV_TRAIT_FOUR_EYES:        return "FOUR EYES";
        case FNV_TRAIT_KAMIKAZE:         return "KAMIKAZE";
        case FNV_TRAIT_SKILLED:          return "SKILLED";
        default:                         return "TRAIT";
    }
}

const char *fnv_trait_desc(FnvTraitId trait) {
    switch (trait) {
        case FNV_TRAIT_WILD_WASTELAND:   return "UNLOCKS QUIRKY MOJAVE ENCOUNTERS & EVENTS";
        case FNV_TRAIT_BUILT_TO_DESTROY: return "+3% CRIT CHANCE, +15% FASTER WEAPON WEAR";
        case FNV_TRAIT_TRIGGER_DISC:     return "+20% V.A.T.S. ACCURACY, -20% FIRE RATE";
        case FNV_TRAIT_FAST_SHOT:        return "+20% FIRE RATE, -20% V.A.T.S. ACCURACY";
        case FNV_TRAIT_GOOD_NATURED:     return "+5 SPEECH/MED/REP/SCI/BAR, -5 COMBAT";
        case FNV_TRAIT_FOUR_EYES:        return "+2 PER WITH HEADGEAR, -1 PER WITHOUT";
        case FNV_TRAIT_KAMIKAZE:         return "+10 MAX ACTION POINTS, -2 DAMAGE THRESHOLD";
        case FNV_TRAIT_SKILLED:          return "+5 TO ALL 13 SKILLS, -10% XP GAIN";
        default:                         return "";
    }
}

const char *fnv_karma_title(int32_t karma) {
    if (karma >= 750)  return "MESSIAH";
    if (karma >= 450)  return "SENTINEL";
    if (karma >= 200)  return "WASTELAND SAVIOR";
    if (karma > -200)  return "NEUTRAL";
    if (karma > -450)  return "SCOUNDREL";
    if (karma > -750)  return "DEFILER";
    return "DEVIL";
}

int fnv_armor_disguise_faction(uint8_t armor_id) {
    if (armor_id == 2) return (int)FNV_FAC_POWDERGANGERS;
    if (armor_id == 3 || armor_id == 6 || armor_id == 14) return (int)FNV_FAC_NCR;
    if (armor_id == 15) return (int)FNV_FAC_LEGION;
    if (armor_id == 16) return (int)FNV_FAC_KHANS;
    if (armor_id == 18) return (int)FNV_FAC_BROTHERHOOD;
    return -1;
}

const char *fnv_weapon_mod_name(uint8_t mod_bit) {
    if (mod_bit == FNV_WMOD_SCOPE)  return "OPTICS / SCOPE (+25% RNG +6% CRIT)";
    if (mod_bit == FNV_WMOD_EXTMAG) return "EXTENDED MAG (+50% CLIP CAPACITY)";
    if (mod_bit == FNV_WMOD_BARREL) return "SILENCER / RIFLED (+20% DMG +SILENT)";
    return "WEAPON MOD";
}

int32_t fnv_calc_weapon_eff_clip(const FnvWeaponDef *weapon) {
    if (!weapon) return 1;
    int32_t c = weapon->clip_size;
    if (weapon->mod_mask & FNV_WMOD_EXTMAG) {
        c = (c * 3 + 1) / 2;
    }
    return c < 1 ? 1 : c;
}

float fnv_calc_weapon_eff_range(const FnvWeaponDef *weapon) {
    if (!weapon) return 20.0f;
    float r = weapon->range_units;
    if (weapon->mod_mask & FNV_WMOD_SCOPE) r *= 1.25f;
    return r;
}

float fnv_calc_weapon_eff_interval(const FnvWeaponDef *weapon, const FnvActorStats *attacker) {
    if (!weapon) return 0.30f;
    float iv = weapon->fire_interval_sec;
    if (attacker) {
        if (fnv_has_trait(attacker, FNV_TRAIT_FAST_SHOT))    iv *= 0.80f;
        if (fnv_has_trait(attacker, FNV_TRAIT_TRIGGER_DISC)) iv *= 1.20f;
        if ((weapon->weapon_class == FNV_WCLASS_MELEE || weapon->weapon_class == FNV_WCLASS_UNARMED) &&
            fnv_has_perk(attacker, FNV_PERK_SLAYER)) {
            iv *= 0.70f;
        }
    }
    return iv < 0.10f ? 0.10f : iv;
}

int32_t fnv_calc_max_hp(const FnvActorStats *actor) {
    int32_t end = actor->special[2];
    if (end < 1) end = 1;
    if (end > 10) end = 10;
    int32_t lvl = actor->level > 0 ? actor->level : 1;
    int32_t hp = 100 + (20 * end) + ((lvl - 1) * 5);
    if (fnv_has_perk(actor, FNV_PERK_LIFE_GIVER)) hp += 30;
    return hp;
}

static const FnvArmorDef kFnvArmors[FNV_ARMOR_COUNT] = {
    { 0, "VAULT 21 JUMPSUIT",   2,  2.0f,   45, 0xFF8C4E22u, 0xFF6E3A18u, 0xFFE6ECF8u, "+2 SPEECH" },
    { 1, "LEATHER ARMOR",       6, 15.0f,  160, 0xFF344C6Eu, 0xFF283A52u, 0xFFD8C2A8u, "LIGHT MOJAVE" },
    { 2, "POWDER GUARD ARMOR",  6, 14.0f,  140, 0xFF564A42u, 0xFF3A342Eu, 0xFFC8C2BCu, "NCRCF SURPLUS" },
    { 3, "NCR TROOPER ARMOR",  10, 20.0f,  260, 0xFF506C78u, 0xFF3E525Cu, 0xFFD4DAC0u, "REPUBLIC ISSUE" },
    { 4, "METAL ARMOR",        12, 30.0f,  340, 0xFF7C848Cu, 0xFF525A62u, 0xFFCCD4DCu, "HEAVY PLATES" },
    { 5, "COMBAT ARMOR MK II", 17, 25.0f,  580, 0xFF425E48u, 0xFF324636u, 0xFFB8D0BCu, "GUN RUNNERS" },
    { 6, "NCR RANGER ARMOR",   20, 30.0f,  950, 0xFF2E3C4Eu, 0xFF222830u, 0xFFBAA896u, "ICONIC DUSTER" },
    { 7, "T-45D POWER ARMOR",  22, 45.0f, 1400, 0xFF727C84u, 0xFF5A626Au, 0xFFD8DEE4u, "+2 STR / BOS" },
    { 8, "ASSASSIN SUIT (DM)", 14, 15.0f,  880, 0xFF22242Au, 0xFF1A1C22u, 0xFF9EA2ACu, "+10 SNEAK (DM)" },
    { 9, "JOSHUA GRAHAM ARMOR",15,  8.0f,  920, 0xFF322824u, 0xFF2A2C34u, 0xFFC2C6CEu, "+3 CRIT SLCPD" },
    {10, "STEALTH SUIT MK II", 16, 25.0f, 1150, 0xFF3E2E24u, 0xFF2C221Cu, 0xFFACC0D8u, "BIG MT AUTO-MED" },
    {11, "ULYSSES' DUSTER",    15,  3.0f, 1050, 0xFF2E343Cu, 0xFF22262Cu, 0xFFB4BAC2u, "+5 CRIT OLD WLD" },
    /* v0.23.0: 16 Iconic Mojave & 5-DLC Armors (total 28) */
    {12, "VAULT 34 SECURITY",  16, 15.0f,  520, 0xFF784C28u, 0xFF4C321Cu, 0xFFD4DCE8u, "VAULT ARMORY" },
    {13, "T-51B POWER ARMOR",  25, 40.0f, 2200, 0xFF687A6Cu, 0xFF4A584Eu, 0xFFD4E0D8u, "+1 STR / +25 RAD" },
    {14, "NCR RANGER PATROL",  15, 22.0f,  680, 0xFF465E68u, 0xFF32444Cu, 0xFFD0D6C4u, "RECON PATROL" },
    {15, "LEGION CENTURION",   18, 30.0f,  840, 0xFF28287Au, 0xFF1E1E54u, 0xFFD8B8B0u, "CAESAR ELITE" },
    {16, "GREAT KHAN ARMOR",    8, 12.0f,  220, 0xFF3E4A5Cu, 0xFF2C3440u, 0xFFC8BCA8u, "RED ROCK" },
    {17, "VAN GRAFF COMBAT",   16, 25.0f,  620, 0xFF2C2E34u, 0xFF1E2024u, 0xFFB0B8C4u, "SILVER RUSH" },
    {18, "BROTHERHOOD T-45D",  22, 45.0f, 1450, 0xFF6C7680u, 0xFF525A62u, 0xFFD0D8E2u, "HIDDEN VALLEY" },
    {19, "SIERRA MADRE SEC.",  16, 15.0f,  780, 0xFF302438u, 0xFF201826u, 0xFFC8B0CCu, "VILLA GUARD" },
    {20, "WHITE LEGS OUTFIT",   7,  8.0f,  190, 0xFF485A6Eu, 0xFF364250u, 0xFFD6C8B4u, "ZION TRIBAL" },
    {21, "MARKED MEN ARMOR",   14, 24.0f,  660, 0xFF30384Au, 0xFF222834u, 0xFFC4B6A8u, "DIVIDE SCRAP" },
    {22, "RIOT GEAR (LR)",     20, 23.0f, 1250, 0xFF323A44u, 0xFF242A32u, 0xFFC4CCD6u, "+10 GUNS (LR)" },
    {23, "ELITE RIOT GEAR",    22, 23.0f, 1850, 0xFF2A323Cu, 0xFF1E242Cu, 0xFFCCD4E0u, "+5 CRIT / +1 CHA" },
    {24, "MERC GRUNT OUTFIT",   5,  8.0f,  135, 0xFF405044u, 0xFF2E3A32u, 0xFFC8D0C4u, "+2 GUNS / MELEE" },
    {25, "WASTELAND DOCTOR",    3,  2.0f,   95, 0xFF6A7076u, 0xFF4A5056u, 0xFFE0E6ECu, "+5 MEDICINE" },
    {26, "BENNY'S SUIT",        3,  2.0f,  350, 0xFF8C8C92u, 0xFF66666Cu, 0xFFE8E8EEu, "+5 SPEECH / BAR" },
    {27, "VERA'S OUTFIT",       4,  2.0f,  420, 0xFF442E6Cu, 0xFF30204Eu, 0xFFE0C8E8u, "+1 CHA / +5 BAR" }
};

static const FnvHelmDef kFnvHelms[FNV_HELM_COUNT] = {
    { 0, "NO HEADGEAR",      0, 0,   0, 0x00000000u, 0 },
    { 1, "MOJAVE COWBOY HAT",1, 0,  60, 0xFF304B6Eu, 0 },
    { 2, "1ST RECON BERET",  1, 5, 180, 0xFF22229Au, 0 },
    { 3, "NCR TROOPER HELM", 2, 0, 120, 0xFF425E74u, 0 },
    { 4, "RANGER RIOT HELM", 4, 2, 420, 0xFF2A2E34u, 1 }
};

const FnvArmorDef *fnv_get_armor(uint8_t armor_id) {
    if (armor_id >= FNV_ARMOR_COUNT) armor_id = 0;
    return &kFnvArmors[armor_id];
}

const FnvHelmDef *fnv_get_helm(uint8_t helm_id) {
    if (helm_id >= FNV_HELM_COUNT) helm_id = 0;
    return &kFnvHelms[helm_id];
}

const char *fnv_difficulty_name(uint8_t diff) {
    switch (diff) {
        case 1: return "HARD";
        case 2: return "VERY HARD";
        default: return "NORMAL";
    }
}

const char *fnv_skill_name(int skill_idx) {
    static const char *const kNames[FNV_SKILL_COUNT] = {
        "GUNS", "SPEECH", "MEDICINE", "BARTER", "SCIENCE", "REPAIR",
        "ENERGY WPN", "EXPLOSIVES", "LOCKPICK", "MELEE WPN",
        "SNEAK", "SURVIVAL", "UNARMED"
    };
    if (skill_idx < 0 || skill_idx >= FNV_SKILL_COUNT) return "SKILL";
    return kNames[skill_idx];
}

uint8_t *fnv_skill_ptr(FnvActorStats *actor, int skill_idx) {
    if (!actor) return NULL;
    switch (skill_idx) {
        case 0:  return &actor->guns_skill;
        case 1:  return &actor->speech_skill;
        case 2:  return &actor->medicine_skill;
        case 3:  return &actor->barter_skill;
        case 4:  return &actor->science_skill;
        case 5:  return &actor->repair_skill;
        case 6:  return &actor->energy_skill;
        case 7:  return &actor->explosives_skill;
        case 8:  return &actor->lockpick_skill;
        case 9:  return &actor->melee_skill;
        case 10: return &actor->sneak_skill;
        case 11: return &actor->survival_skill;
        case 12: return &actor->unarmed_skill;
        default: return NULL;
    }
}

int32_t fnv_calc_effective_dt(const FnvActorStats *actor) {
    int32_t dt = actor->dt;
    const FnvArmorDef *ar = fnv_get_armor(actor->equipped_armor);
    if (actor->owned_armor_mask != 0) {
        dt += ar->dt;
    }
    if (actor->equipped_helm > 0) {
        dt += fnv_get_helm(actor->equipped_helm)->dt;
    }
    if (fnv_has_perk(actor, FNV_PERK_TOUGHNESS))   dt += 3;
    if (fnv_has_perk(actor, FNV_PERK_TOUGHNESS_2)) dt += 3;
    if (actor->implant_mask & (1u << FNV_IMPLANT_SUBDERMAL)) dt += 4;
    if ((actor->equipped_armor == 7 || actor->equipped_armor == 13 || actor->equipped_armor == 18) &&
        fnv_has_perk(actor, FNV_PERK_POWER_ARMOR_TRAINING)) {
        dt += 4;
    }
    if (fnv_has_perk(actor, FNV_PERK_LIGHT_TOUCH) && ar->weight <= 15.0f) dt += 2;
    if (fnv_has_perk(actor, FNV_PERK_NERD_RAGE) && actor->hp_max > 0 &&
        actor->hp * 5 <= actor->hp_max) {
        dt += 15;
    }
    if (fnv_has_trait(actor, FNV_TRAIT_KAMIKAZE)) dt -= 2;
    return dt < 0 ? 0 : dt;
}

float fnv_calc_carry_weight(const FnvActorStats *actor) {
    int32_t str = actor->special[0];
    if (str < 1) str = 1;
    if (str > 10) str = 10;
    float cw = 150.0f + (float)(10 * str);
    if (fnv_has_perk(actor, FNV_PERK_STRONG_BACK)) cw += 50.0f;
    return cw;
}

int32_t fnv_calc_xp_for_next_level(int32_t level) {
    if (level < 1) level = 1;
    return 200 + (level - 1) * 150;
}

int32_t fnv_award_xp(FnvActorStats *actor, int32_t amount) {
    if (amount <= 0) return 0;
    if (fnv_has_perk(actor, FNV_PERK_SWIFT_LEARNER)) {
        amount = (amount * 110 + 50) / 100;
    }
    if (fnv_has_trait(actor, FNV_TRAIT_SKILLED)) {
        amount = (amount * 90 + 50) / 100;
        if (amount < 1) amount = 1;
    }
    actor->xp += amount;
    int leveled = 0;
    while (actor->level < 50 && actor->xp >= fnv_calc_xp_for_next_level(actor->level)) {
        actor->xp -= fnv_calc_xp_for_next_level(actor->level);
        actor->level++;
        int32_t new_max = fnv_calc_max_hp(actor);
        int32_t gain = new_max - actor->hp_max;
        actor->hp_max = new_max;
        actor->hp += (gain > 0 ? gain : 5);
        if (actor->hp > actor->hp_max) actor->hp = actor->hp_max;
        actor->ap_max = fnv_calc_max_ap(actor);
        actor->ap = actor->ap_max;
        /* FNV skill points: 10 + INT/2 (+2 with Educated) */
        int pts = 10 + (actor->special[4] / 2) + (fnv_has_perk(actor, FNV_PERK_EDUCATED) ? 2 : 0);
        actor->pending_skill_pts = (uint16_t)(actor->pending_skill_pts + pts);
        if ((actor->level % 2) == 0) {
            actor->pending_perk_picks++;
        }
        leveled = 1;
    }
    return leveled;
}

int32_t fnv_calc_stimpak_heal(const FnvActorStats *actor) {
    float med = (float)actor->medicine_skill;
    float base = 30.0f + med * 0.6f;
    if (fnv_has_perk(actor, FNV_PERK_CHEMIST)) base *= 1.5f;
    return (int32_t)(base + 0.5f);
}

int32_t fnv_calc_radaway_cleanse(const FnvActorStats *actor) {
    float med = (float)actor->medicine_skill;
    return (int32_t)(50.0f + med * 1.1f + 0.5f);
}

int32_t fnv_calc_weapon_eff_damage(const FnvWeaponDef *weapon, const FnvActorStats *attacker) {
    /* FNV weapon condition scales damage from 50% at 0 CND to 100% at >=75% CND */
    float cnd = weapon->condition;
    if (cnd < 0.0f) cnd = 0.0f;
    if (cnd > 100.0f) cnd = 100.0f;
    float cnd_mul = (cnd >= 75.0f) ? 1.0f : (0.5f + 0.5f * (cnd / 75.0f));
    uint8_t sk = attacker->guns_skill;
    if (weapon->weapon_class == FNV_WCLASS_ENERGY || fnv_str_contains_ci(weapon->name, "LASER") || fnv_str_contains_ci(weapon->name, "PLASMA")) sk = attacker->energy_skill;
    else if (weapon->weapon_class == FNV_WCLASS_MELEE || fnv_str_contains_ci(weapon->name, "MACHETE") || fnv_str_contains_ci(weapon->name, "KNIFE")) sk = attacker->melee_skill;
    else if (weapon->weapon_class == FNV_WCLASS_UNARMED || fnv_str_contains_ci(weapon->name, "FIST")) sk = attacker->unarmed_skill;
    else if (weapon->weapon_class == FNV_WCLASS_EXPLOSIVE || fnv_str_contains_ci(weapon->name, "GRENADE") || fnv_str_contains_ci(weapon->name, "DYNAMITE")) sk = attacker->explosives_skill;
    float skill_mul = 0.65f + 0.35f * ((float)sk / 100.0f);
    float dmg = (float)weapon->base_damage * cnd_mul * skill_mul;
    if (weapon->mod_mask & FNV_WMOD_BARREL) dmg *= 1.20f;
    if (fnv_has_perk(attacker, FNV_PERK_BLOODY_MESS))     dmg *= 1.05f;
    if (fnv_has_perk(attacker, FNV_PERK_CONFIRMED))       dmg *= 1.10f;
    if (fnv_has_perk(attacker, FNV_PERK_LIVING_ANATOMY))  dmg *= 1.05f;
    if (fnv_has_perk(attacker, FNV_PERK_NERD_RAGE) && attacker->hp_max > 0 &&
        attacker->hp * 5 <= attacker->hp_max) {
        dmg *= 1.20f;
    }
    if (fnv_has_perk(attacker, FNV_PERK_COWBOY) &&
        (fnv_str_contains_ci(weapon->name, "REVOLVER") || fnv_str_contains_ci(weapon->name, "MAGNUM") ||
         fnv_str_contains_ci(weapon->name, "COWBOY") || fnv_str_contains_ci(weapon->name, "BRUSH") ||
         fnv_str_contains_ci(weapon->name, "TRAIL") || fnv_str_contains_ci(weapon->name, "DYNAMITE") ||
         fnv_str_contains_ci(weapon->name, "KNIFE") || fnv_str_contains_ci(weapon->name, "HATCHET"))) {
        dmg *= 1.25f;
    }
    if (fnv_has_perk(attacker, FNV_PERK_GRUNT) &&
        (fnv_str_contains_ci(weapon->name, "9MM") || fnv_str_contains_ci(weapon->name, ".45") ||
         fnv_str_contains_ci(weapon->name, "SERVICE") || fnv_str_contains_ci(weapon->name, "CARBINE") ||
         fnv_str_contains_ci(weapon->name, "MARKSMAN") || fnv_str_contains_ci(weapon->name, "FRAG") ||
         fnv_str_contains_ci(weapon->name, "COMBAT KNIFE"))) {
        dmg *= 1.25f;
    }
    if (fnv_has_perk(attacker, FNV_PERK_LASER_COMMANDER) &&
        (fnv_str_contains_ci(weapon->name, "LASER") || fnv_str_contains_ci(weapon->name, "TRI-BEAM") ||
         fnv_str_contains_ci(weapon->name, "GATLING"))) {
        dmg *= 1.15f;
    }
    if (fnv_has_perk(attacker, FNV_PERK_SHOTGUN_SURGEON) &&
        fnv_str_contains_ci(weapon->name, "SHOTGUN")) {
        dmg *= 1.15f;
    }
    if (fnv_has_perk(attacker, FNV_PERK_DEMOLITION_EXPERT) &&
        (weapon->weapon_class == FNV_WCLASS_EXPLOSIVE ||
         fnv_str_contains_ci(weapon->name, "GRENADE") || fnv_str_contains_ci(weapon->name, "MINE") ||
         fnv_str_contains_ci(weapon->name, "MISSILE") || fnv_str_contains_ci(weapon->name, "FAT MAN"))) {
        dmg *= 1.20f;
    }
    if (weapon->weapon_class == FNV_WCLASS_MELEE || weapon->weapon_class == FNV_WCLASS_UNARMED) {
        if (fnv_has_perk(attacker, FNV_PERK_PIERCING_STRIKE))   dmg *= 1.15f;
        if (fnv_has_perk(attacker, FNV_PERK_UNSTOPPABLE_FORCE)) dmg *= 1.20f;
    }
    int32_t res = (int32_t)(dmg + 0.5f);
    return res < 1 ? 1 : res;
}

int32_t fnv_calc_barter_buy_price(int32_t base_value, const FnvActorStats *buyer) {
    /* High Barter drops buy price from 145% down toward 105% */
    float b = (float)(buyer ? buyer->barter_skill : 25);
    if (b > 100.0f) b = 100.0f;
    float mul = 1.45f - (b / 100.0f) * 0.40f;
    int32_t p = (int32_t)((float)base_value * mul + 0.5f);
    return p < 1 ? 1 : p;
}

int32_t fnv_calc_barter_sell_price(int32_t base_value, const FnvActorStats *seller) {
    /* High Barter raises sell payout from 45% up toward 90% */
    float b = (float)(seller ? seller->barter_skill : 25);
    if (b > 100.0f) b = 100.0f;
    float mul = 0.45f + (b / 100.0f) * 0.45f;
    int32_t p = (int32_t)((float)base_value * mul + 0.5f);
    return p < 1 ? 1 : p;
}

int32_t fnv_calc_vats_ap_cost(const FnvWeaponDef *weapon, const FnvActorStats *attacker) {
    int32_t cost = weapon->ap_cost;
    if (attacker->special[5] >= 8 && cost > 12) cost -= 2;
    if (fnv_has_perk(attacker, FNV_PERK_PLASMA_SPAZ) && fnv_str_contains_ci(weapon->name, "PLASMA")) {
        cost = (cost * 80 + 50) / 100;
    }
    if (fnv_has_perk(attacker, FNV_PERK_MATH_WRATH)) {
        cost = (cost * 90 + 50) / 100;
    }
    if (cost < 8) cost = 8;
    return cost;
}

int32_t fnv_calc_vats_hit_chance(const FnvActorStats *attacker,
                                 const FnvWeaponDef *weapon,
                                 float distance,
                                 FnvBodyPart part) {
    uint8_t sk = attacker->guns_skill;
    if (weapon->weapon_class == FNV_WCLASS_ENERGY || fnv_str_contains_ci(weapon->name, "LASER") || fnv_str_contains_ci(weapon->name, "PLASMA")) sk = attacker->energy_skill;
    else if (weapon->weapon_class == FNV_WCLASS_MELEE || fnv_str_contains_ci(weapon->name, "KNIFE") || fnv_str_contains_ci(weapon->name, "MACHETE")) sk = attacker->melee_skill;
    else if (weapon->weapon_class == FNV_WCLASS_UNARMED || fnv_str_contains_ci(weapon->name, "FIST")) sk = attacker->unarmed_skill;
    else if (weapon->weapon_class == FNV_WCLASS_EXPLOSIVE || fnv_str_contains_ci(weapon->name, "GRENADE") || fnv_str_contains_ci(weapon->name, "DYNAMITE")) sk = attacker->explosives_skill;

    int eff_per = (int)attacker->special[1];
    if (fnv_has_trait(attacker, FNV_TRAIT_FOUR_EYES)) {
        eff_per += (attacker->equipped_helm > 0) ? 2 : -1;
        if (eff_per < 1) eff_per = 1;
        if (eff_per > 10) eff_per = 10;
    }
    if (weapon->weapon_class == FNV_WCLASS_MELEE || weapon->weapon_class == FNV_WCLASS_UNARMED) {
        return (distance <= 4.5f) ? 95 : 15;
    }
    float eff_rng = fnv_calc_weapon_eff_range(weapon);
    int32_t chance = fnv_rs_calc_vats_hit(
        sk, (uint8_t)eff_per, 1.2f,
        eff_rng > 1.0f ? eff_rng : 30.0f,
        distance, (uint8_t)part,
        fnv_has_perk(attacker, FNV_PERK_COMMANDO) ? 1 : 0);
    if (fnv_has_trait(attacker, FNV_TRAIT_TRIGGER_DISC)) chance += 12;
    if (fnv_has_trait(attacker, FNV_TRAIT_FAST_SHOT))    chance -= 12;
    if (part == FNV_PART_HEAD && fnv_has_perk(attacker, FNV_PERK_SNIPER)) chance += 20;
    if (fnv_has_perk(attacker, FNV_PERK_GUNSLINGER) &&
        (fnv_str_contains_ci(weapon->name, "PISTOL") || fnv_str_contains_ci(weapon->name, "REVOLVER") ||
         fnv_str_contains_ci(weapon->name, "MAGNUM") || fnv_str_contains_ci(weapon->name, "SMG"))) {
        chance += 15;
    }
    if (fnv_has_perk(attacker, FNV_PERK_CONCENTRATED_FIRE)) chance += 5;
    if (weapon->mod_mask & FNV_WMOD_SCOPE)               chance += 8;
    if (fnv_has_crippled_arm(attacker)) chance -= 14;
    if (attacker->limb_cnd[FNV_PART_HEAD] == 0) chance -= 10;
    if (chance < 5) chance = 5;
    if (chance > 95) chance = 95;
    return chance;
}

int32_t fnv_calc_damage_after_dt_dr(int32_t raw_damage,
                                    const FnvActorStats *target,
                                    FnvBodyPart part,
                                    int is_crit) {
    float dmg = (float)raw_damage;
    if (part == FNV_PART_HEAD) dmg *= 2.0f;
    else if (part == FNV_PART_L_ARM || part == FNV_PART_R_ARM ||
             part == FNV_PART_L_LEG || part == FNV_PART_R_LEG) dmg *= 0.85f;
    if (is_crit) dmg *= 1.65f;

    float dr = target->dr;
    if (dr < 0.0f) dr = 0.0f;
    if (dr > 0.85f) dr = 0.85f;

    float after_dr = dmg * (1.0f - dr);
    float after_dt = after_dr - (float)fnv_calc_effective_dt(target);
    float floor_20 = after_dr * 0.20f; /* Fallout: New Vegas 20% minimum damage floor */
    float final_d = (after_dt > floor_20) ? after_dt : floor_20;
    int32_t res = (int32_t)(final_d + 0.5f);
    return (res < 1) ? 1 : res;
}

const char *fnv_body_part_name(FnvBodyPart part) {
    switch (part) {
        case FNV_PART_TORSO: return "TORSO";
        case FNV_PART_HEAD:  return "HEAD";
        case FNV_PART_L_ARM: return "L.ARM";
        case FNV_PART_R_ARM: return "R.ARM";
        case FNV_PART_L_LEG: return "L.LEG";
        case FNV_PART_R_LEG: return "R.LEG";
        default:             return "TORSO";
    }
}

void fnv_limbs_init(FnvActorStats *actor) {
    for (int i = 0; i < FNV_PART_COUNT; i++) actor->limb_cnd[i] = 100;
}

int fnv_apply_limb_damage(FnvActorStats *actor, FnvBodyPart part, int amount) {
    if (!actor || (int)part < 0 || (int)part >= FNV_PART_COUNT || amount <= 0) return 0;
    int prev = actor->limb_cnd[part];
    int next = prev - amount;
    if (next < 0) next = 0;
    actor->limb_cnd[part] = (uint8_t)next;
    return (prev > 0 && next == 0) ? 1 : 0;
}

int fnv_has_crippled_leg(const FnvActorStats *actor) {
    return (actor->limb_cnd[FNV_PART_L_LEG] == 0 || actor->limb_cnd[FNV_PART_R_LEG] == 0);
}

int fnv_has_crippled_arm(const FnvActorStats *actor) {
    return (actor->limb_cnd[FNV_PART_L_ARM] == 0 || actor->limb_cnd[FNV_PART_R_ARM] == 0);
}

void fnv_heal_all_limbs(FnvActorStats *actor) {
    for (int i = 0; i < FNV_PART_COUNT; i++) actor->limb_cnd[i] = 100;
}

void fnv_inv_init(FnvInventory *inv, const FnvActorStats *actor) {
    memset(inv, 0, sizeof(*inv));
    inv->max_carry_weight = fnv_calc_carry_weight(actor);
}

void fnv_inv_recalc_weight(FnvInventory *inv, const FnvActorStats *actor) {
    float total = 0.0f;
    int pack_rat = (actor && fnv_has_perk(actor, FNV_PERK_PACK_RAT)) ? 1 : 0;
    for (int i = 0; i < inv->count; i++) {
        if (inv->items[i].quantity > 0) {
            float uw = inv->items[i].weight;
            if (pack_rat && uw <= 2.0f) uw *= 0.5f;
            total += uw * (float)inv->items[i].quantity;
        }
    }
    inv->carry_weight = total;
    if (actor) inv->max_carry_weight = fnv_calc_carry_weight(actor);
}

int fnv_inv_add(FnvInventory *inv, const FnvInventoryItem *item) {
    if (!item || item->quantity <= 0) return -1;
    for (int i = 0; i < inv->count; i++) {
        if (inv->items[i].kind == item->kind &&
            strncmp(inv->items[i].name, item->name, sizeof(inv->items[i].name)) == 0) {
            inv->items[i].quantity += item->quantity;
            inv->carry_weight += item->weight * (float)item->quantity;
            return i;
        }
    }
    if (inv->count >= FNV_MAX_INVENTORY) return -1;
    int idx = inv->count++;
    inv->items[idx] = *item;
    inv->carry_weight += item->weight * (float)item->quantity;
    return idx;
}

int fnv_inv_find_kind(const FnvInventory *inv, FnvItemKind kind, const char *name_substr) {
    for (int i = 0; i < inv->count; i++) {
        if (inv->items[i].kind != kind || inv->items[i].quantity <= 0) continue;
        if (!name_substr || !*name_substr || strstr(inv->items[i].name, name_substr) != NULL) {
            return i;
        }
    }
    return -1;
}

int fnv_inv_count_ammo(const FnvInventory *inv, const char *ammo_name) {
    int idx = fnv_inv_find_kind(inv, FNV_ITEM_AMMO, ammo_name);
    return (idx >= 0) ? inv->items[idx].quantity : 0;
}

int fnv_inv_take_ammo(FnvInventory *inv, const char *ammo_name, int max_take) {
    if (max_take <= 0) return 0;
    int idx = fnv_inv_find_kind(inv, FNV_ITEM_AMMO, ammo_name);
    if (idx < 0) return 0;
    int avail = inv->items[idx].quantity;
    int take = (avail < max_take) ? avail : max_take;
    if (take > 0) fnv_inv_consume(inv, idx, take);
    return take;
}

int fnv_inv_consume(FnvInventory *inv, int idx, int qty) {
    if (idx < 0 || idx >= inv->count || qty <= 0) return 0;
    if (inv->items[idx].quantity < qty) return 0;
    inv->items[idx].quantity -= qty;
    inv->carry_weight -= inv->items[idx].weight * (float)qty;
    if (inv->carry_weight < 0.0f) inv->carry_weight = 0.0f;
    if (inv->items[idx].quantity == 0) {
        for (int j = idx; j + 1 < inv->count; j++) inv->items[j] = inv->items[j + 1];
        inv->count--;
    }
    return 1;
}
