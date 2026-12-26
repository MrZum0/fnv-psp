#include "../../fnv_decomp_bridge/fnv_decomp_bridge.h"
#include <string.h>

/*
 * Portable game-logic bridge implementation (v0.2.0).
 * When FNVPSP_USE_UPSTREAM_DECOMP is not enabled, provides MIPS-safe clean-room
 * equivalents matching Fallout: New Vegas core formulas so EBOOT.PBP compiles
 * and runs standalone on PSP-2000/3000 hardware.
 */

const char *fnv_bridge_backend_name(void) {
#ifdef FNVPSP_USE_UPSTREAM_DECOMP
    return "fnv_decomp (hybrid C++ linked)";
#else
    return "fnv_decomp-abi v2 (portable C)";
#endif
}

int32_t fnv_calc_max_ap(const FnvActorStats *actor) {
    /* FNV formula: 65 + (3 * Agility) */
    int32_t agi = actor->special[5];
    if (agi < 1) agi = 1;
    if (agi > 10) agi = 10;
    return 65 + (3 * agi);
}

int32_t fnv_calc_max_hp(const FnvActorStats *actor) {
    /* FNV formula: 100 + (20 * Endurance) + ((Level - 1) * 5) */
    int32_t end = actor->special[2];
    if (end < 1) end = 1;
    if (end > 10) end = 10;
    int32_t lvl = actor->level > 0 ? actor->level : 1;
    return 100 + (20 * end) + ((lvl - 1) * 5);
}

float fnv_calc_carry_weight(const FnvActorStats *actor) {
    /* FNV formula: 150 + (10 * Strength) */
    int32_t str = actor->special[0];
    if (str < 1) str = 1;
    if (str > 10) str = 10;
    return 150.0f + (float)(10 * str);
}

int32_t fnv_calc_xp_for_next_level(int32_t level) {
    /* Approximates FNV cumulative XP threshold delta */
    if (level < 1) level = 1;
    return 200 + (level - 1) * 150;
}

int32_t fnv_award_xp(FnvActorStats *actor, int32_t amount) {
    if (amount <= 0) return 0;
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
        leveled = 1;
    }
    return leveled;
}

int32_t fnv_calc_stimpak_heal(const FnvActorStats *actor) {
    /* FNV base Stimpak scales with Medicine skill */
    float med = (float)actor->medicine_skill;
    return (int32_t)(30.0f + med * 0.6f + 0.5f);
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

    int32_t chance = (int32_t)(52.0f + per_bonus + skill_bonus - dist_penalty + part_mod);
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
    float after_dt = after_dr - (float)target->dt;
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
