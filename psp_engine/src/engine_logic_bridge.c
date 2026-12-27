#include "../../fnv_decomp_bridge/fnv_decomp_bridge.h"
#include <string.h>

/*
 * Portable Fallout: New Vegas game-logic bridge (v0.4.0).
 * Implements S.P.E.C.I.A.L., Perks, Faction Reputation (Fame/Infamy titles),
 * Limb Condition, Radiation, Weapon CND, Ammo pools, Barter pricing, and V.A.T.S./DT/DR.
 */

const char *fnv_bridge_backend_name(void) {
#ifdef FNVPSP_USE_UPSTREAM_DECOMP
    return "fnv_decomp (hybrid C++ linked)";
#else
    return "fnv_decomp-abi v5 (portable C)";
#endif
}

int fnv_has_perk(const FnvActorStats *actor, FnvPerkId perk) {
    if (!actor || (int)perk < 0 || (int)perk >= FNV_PERK_COUNT) return 0;
    return (actor->perk_mask & (1u << (uint32_t)perk)) ? 1 : 0;
}

int fnv_grant_perk(FnvActorStats *actor, FnvPerkId perk) {
    if (!actor || (int)perk < 0 || (int)perk >= FNV_PERK_COUNT) return 0;
    if (fnv_has_perk(actor, perk)) return 0;
    actor->perk_mask |= (1u << (uint32_t)perk);
    actor->ap_max = fnv_calc_max_ap(actor);
    if (actor->ap > actor->ap_max) actor->ap = actor->ap_max;
    return 1;
}

const char *fnv_perk_name(FnvPerkId perk) {
    switch (perk) {
        case FNV_PERK_TOUGHNESS:     return "TOUGHNESS";
        case FNV_PERK_ACTION_BOY:    return "ACTION BOY";
        case FNV_PERK_BLOODY_MESS:   return "BLOODY MESS";
        case FNV_PERK_SWIFT_LEARNER: return "SWIFT LEARNER";
        case FNV_PERK_COMMANDO:      return "COMMANDO";
        case FNV_PERK_RAPID_RELOAD:  return "RAPID RELOAD";
        case FNV_PERK_EDUCATED:      return "EDUCATED";
        case FNV_PERK_CONFIRMED:     return "CONFIRMED BACH.";
        default:                     return "PERK";
    }
}

const char *fnv_perk_desc(FnvPerkId perk) {
    switch (perk) {
        case FNV_PERK_TOUGHNESS:     return "+3 DAMAGE THRESHOLD (DT)";
        case FNV_PERK_ACTION_BOY:    return "+15 MAX ACTION POINTS";
        case FNV_PERK_BLOODY_MESS:   return "+5% BONUS DAMAGE WITH ALL WEAPONS";
        case FNV_PERK_SWIFT_LEARNER: return "+10% BONUS XP GAINED";
        case FNV_PERK_COMMANDO:      return "+20% V.A.T.S. ACCURACY";
        case FNV_PERK_RAPID_RELOAD:  return "25% FASTER WEAPON RELOAD";
        case FNV_PERK_EDUCATED:      return "+2 SKILL POINTS PER LEVEL UP";
        case FNV_PERK_CONFIRMED:     return "+10% DAMAGE IN COMBAT";
        default:                     return "";
    }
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
    if (fnv_has_perk(actor, FNV_PERK_ACTION_BOY)) ap += 15;
    return ap;
}

int32_t fnv_calc_max_hp(const FnvActorStats *actor) {
    int32_t end = actor->special[2];
    if (end < 1) end = 1;
    if (end > 10) end = 10;
    int32_t lvl = actor->level > 0 ? actor->level : 1;
    return 100 + (20 * end) + ((lvl - 1) * 5);
}

static const FnvArmorDef kFnvArmors[FNV_ARMOR_COUNT] = {
    { 0, "VAULT 21 JUMPSUIT",  2,  2.0f,  45, 0xFF8C4E22u, 0xFF6E3A18u, 0xFFE6ECF8u, "+2 SPEECH" },
    { 1, "LEATHER ARMOR",      6, 15.0f, 160, 0xFF344C6Eu, 0xFF283A52u, 0xFFD8C2A8u, "LIGHT MOJAVE" },
    { 2, "POWDER GUARD ARMOR", 6, 14.0f, 140, 0xFF564A42u, 0xFF3A342Eu, 0xFFC8C2BCu, "NCRCF SURPLUS" },
    { 3, "NCR TROOPER ARMOR", 10, 20.0f, 260, 0xFF506C78u, 0xFF3E525Cu, 0xFFD4DAC0u, "REPUBLIC ISSUE" },
    { 4, "METAL ARMOR",       12, 30.0f, 340, 0xFF7C848Cu, 0xFF525A62u, 0xFFCCD4DCu, "HEAVY PLATES" },
    { 5, "COMBAT ARMOR MK II",17, 25.0f, 580, 0xFF425E48u, 0xFF324636u, 0xFFB8D0BCu, "GUN RUNNERS" },
    { 6, "NCR RANGER ARMOR",  20, 30.0f, 950, 0xFF2E3C4Eu, 0xFF222830u, 0xFFBAA896u, "ICONIC DUSTER" },
    { 7, "T-45D POWER ARMOR", 22, 45.0f,1400, 0xFF727C84u, 0xFF5A626Au, 0xFFD8DEE4u, "+2 STR / BOS" }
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
    if (actor->owned_armor_mask != 0) {
        dt += fnv_get_armor(actor->equipped_armor)->dt;
    }
    if (actor->equipped_helm > 0) {
        dt += fnv_get_helm(actor->equipped_helm)->dt;
    }
    if (fnv_has_perk(actor, FNV_PERK_TOUGHNESS)) dt += 3;
    return dt;
}

float fnv_calc_carry_weight(const FnvActorStats *actor) {
    int32_t str = actor->special[0];
    if (str < 1) str = 1;
    if (str > 10) str = 10;
    return 150.0f + (float)(10 * str);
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
    return (int32_t)(30.0f + med * 0.6f + 0.5f);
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
    if (strstr(weapon->name, "LASER") || strstr(weapon->name, "PLASMA")) sk = attacker->energy_skill;
    else if (strstr(weapon->name, "MACHETE") || strstr(weapon->name, "BLADE")) sk = attacker->melee_skill;
    else if (strstr(weapon->name, "FIST")) sk = attacker->unarmed_skill;
    float skill_mul = 0.65f + 0.35f * ((float)sk / 100.0f);
    float dmg = (float)weapon->base_damage * cnd_mul * skill_mul;
    if (fnv_has_perk(attacker, FNV_PERK_BLOODY_MESS)) dmg *= 1.05f;
    if (fnv_has_perk(attacker, FNV_PERK_CONFIRMED))   dmg *= 1.10f;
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
    if (cost < 8) cost = 8;
    return cost;
}

int32_t fnv_calc_vats_hit_chance(const FnvActorStats *attacker,
                                 const FnvWeaponDef *weapon,
                                 float distance,
                                 FnvBodyPart part) {
    float per_bonus = (float)attacker->special[1] * 2.5f;
    float skill_bonus = (float)attacker->guns_skill * 0.65f;
    float range_ratio = distance / (weapon->range_units > 1.0f ? weapon->range_units : 30.0f);
    float dist_penalty = range_ratio * 38.0f;
    float perk_bonus = fnv_has_perk(attacker, FNV_PERK_COMMANDO) ? 18.0f : 0.0f;
    float limb_penalty = fnv_has_crippled_arm(attacker) ? 14.0f : 0.0f;
    if (attacker->limb_cnd[FNV_PART_HEAD] == 0) limb_penalty += 10.0f;

    float part_mod = 0.0f;
    switch (part) {
        case FNV_PART_TORSO: part_mod = 12.0f; break;
        case FNV_PART_HEAD:  part_mod = -26.0f; break;
        case FNV_PART_L_ARM:
        case FNV_PART_R_ARM: part_mod = -12.0f; break;
        case FNV_PART_L_LEG:
        case FNV_PART_R_LEG: part_mod = -10.0f; break;
        default: break;
    }

    int32_t chance = (int32_t)(52.0f + per_bonus + skill_bonus + perk_bonus - dist_penalty - limb_penalty + part_mod);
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
    for (int i = 0; i < inv->count; i++) {
        if (inv->items[i].quantity > 0) {
            total += inv->items[i].weight * (float)inv->items[i].quantity;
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
