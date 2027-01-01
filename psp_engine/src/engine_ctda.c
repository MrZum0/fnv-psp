#include "engine_types.h"
#include <ctype.h>
#include <math.h>
#include <string.h>

static int ctda_str_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

/*
 * Runtime Retail Fallout: New Vegas ESM `CTDA` Condition Evaluator (v0.23.0)
 *
 * Evaluates Bethesda TES4/FNV INFO/QUST CTDA condition chains with exact:
 *   - 6 comparison operators: ==, !=, >, >=, <, <=
 *   - Bethesda OR-group precedence (`FNVPSP_CTDA_FLAG_OR` chains consecutive ORs, AND between groups)
 *   - 10 core retail FNV opcodes (14 GetActorValue, 494 GetPermActorValue, 47 GetItemCount,
 *     58 GetStage, 46 GetDead, 72 GetIsID, 449 HasPerk, 74 GetGlobalValue, 573 GetReputation,
 *     73 GetFactionRank)
 *   - Fail-open (1) on unknown opcodes so modded/partial ESMs never lock out conversations!
 */

typedef struct PerkFormMapping {
    uint32_t  form_id;
    FnvPerkId perk_id;
} PerkFormMapping;

static const PerkFormMapping kPerkFormMap[] = {
    { 0x00031DE5u, FNV_PERK_TOUGHNESS },
    { 0x00031DBAu, FNV_PERK_ACTION_BOY },
    { 0x00094EBAu, FNV_PERK_BLOODY_MESS },
    { 0x00031DD3u, FNV_PERK_SWIFT_LEARNER },
    { 0x00031DD8u, FNV_PERK_COMMANDO },
    { 0x00099832u, FNV_PERK_RAPID_RELOAD },
    { 0x00031DD6u, FNV_PERK_EDUCATED },
    { 0x001361B3u, FNV_PERK_CONFIRMED },
    { 0x0014609Bu, FNV_PERK_JURY_RIGGING },
    { 0x0009982Du, FNV_PERK_GRIM_REAPERS_SPRINT },
    { 0x00094EC8u, FNV_PERK_BETTER_CRITICALS },
    { 0x00094EC4u, FNV_PERK_ADAMANTIUM_SKELETON },
    { 0x00099834u, FNV_PERK_CHEMIST },
    { 0x00146099u, FNV_PERK_RAD_CHILD },
    { 0x00031DBBu, FNV_PERK_SILENT_RUNNING },
    { 0x00058FDFu, FNV_PERK_POWER_ARMOR_TRAINING },
    { 0x00031DD9u, FNV_PERK_SNIPER },
    { 0x00094EC1u, FNV_PERK_FINESSE },
    { 0x00094EBCu, FNV_PERK_GUNSLINGER },
    { 0x00135F18u, FNV_PERK_SHOTGUN_SURGEON },
    { 0x00138562u, FNV_PERK_COWBOY },
    { 0x00165182u, FNV_PERK_GRUNT },
    { 0x00165181u, FNV_PERK_LASER_COMMANDER },
    { 0x001651B4u, FNV_PERK_PLASMA_SPAZ },
    { 0x00031DABu, FNV_PERK_DEMOLITION_EXPERT },
    { 0x001460A2u, FNV_PERK_HIT_THE_DECK },
    { 0x0014609Fu, FNV_PERK_SUPER_SLAM },
    { 0x0014609Eu, FNV_PERK_PIERCING_STRIKE },
    { 0x001460A1u, FNV_PERK_UNSTOPPABLE_FORCE },
    { 0x001460A0u, FNV_PERK_SLAYER },
    { 0x00031DDEu, FNV_PERK_STRONG_BACK },
    { 0x00135EC4u, FNV_PERK_PACK_RAT },
    { 0x00146096u, FNV_PERK_LONG_HAUL },
    { 0x00031DAAu, FNV_PERK_SCROUNGER },
    { 0x00031DE3u, FNV_PERK_FORTUNE_FINDER },
    { 0x00044CA7u, FNV_PERK_NERD_RAGE },
    { 0x00031DB1u, FNV_PERK_LIFE_GIVER },
    { 0x00044CA8u, FNV_PERK_TOUGHNESS_2 },
    { 0x00044CA9u, FNV_PERK_ACTION_BOY_2 },
    { 0x0014609Du, FNV_PERK_MATH_WRATH },
    { 0x00044CAFu, FNV_PERK_CONCENTRATED_FIRE },
    { 0x00135F19u, FNV_PERK_CENTER_OF_MASS },
    { 0x0014609Au, FNV_PERK_MELTDOWN },
    { 0x0014609Cu, FNV_PERK_LIVING_ANATOMY },
    { 0x00031DB5u, FNV_PERK_ANIMAL_FRIEND },
    { 0x00031DC2u, FNV_PERK_ROBOTICS_EXPERT },
    { 0x001460A3u, FNV_PERK_LIGHT_TOUCH },
    { 0x00106099u, FNV_PERK_TERRIFYING_PRESENCE }
};

static int ctda_map_faction_id(int32_t param) {
    if (param >= 0 && param < FNV_FACTION_COUNT) return (int)param;
    switch ((uint32_t)param) {
        case 0x00104C22u: return (int)FNV_FAC_GOODSPRINGS;
        case 0x00104C23u: return (int)FNV_FAC_POWDERGANGERS;
        case 0x000F43DEu:
        case 0x000A46E7u: return (int)FNV_FAC_NCR;
        case 0x000F43DDu:
        case 0x000EE68Au: return (int)FNV_FAC_LEGION;
        case 0x0011E662u: return (int)FNV_FAC_STRIP;
        case 0x000FFAE8u: return (int)FNV_FAC_BOOMERS;
        case 0x0011989Bu: return (int)FNV_FAC_KHANS;
        case 0x0011E663u: return (int)FNV_FAC_BROTHERHOOD;
        case 0x00124AD1u: return (int)FNV_FAC_FOLLOWERS;
        case 0x00129A7Au: return (int)FNV_FAC_FREESIDE;
        case 0x00129A7Bu: return (int)FNV_FAC_NOVAC;
        case 0x0011E664u: return (int)FNV_FAC_WHITE_GLOVE;
        default:          return -1;
    }
}

static int ctda_eval_actor_value(const EngineState *s, int32_t av, float *out) {
    const FnvActorStats *st = &s->player_stats;
    int cstr = chem_str_bonus(s);
    int cend = chem_end_bonus(s);
    int cper = chem_per_bonus(s);
    switch (av) {
        case 5:  *out = (float)(st->special[0] + cstr); return 1; /* Strength */
        case 6:  *out = (float)(st->special[1] + cper); return 1; /* Perception */
        case 7:  *out = (float)(st->special[2] + cend); return 1; /* Endurance */
        case 8:  *out = (float)(st->special[3] + cper); return 1; /* Charisma */
        case 9:  *out = (float)(st->special[4] + cper); return 1; /* Intelligence */
        case 10: *out = (float)st->special[5]; return 1; /* Agility */
        case 11: *out = (float)st->special[6]; return 1; /* Luck */
        case 16: *out = (float)st->hp; return 1;
        case 17: *out = (float)st->ap; return 1;
        case 23: *out = (float)st->rads; return 1;
        case 32: *out = (float)st->barter_skill; return 1;
        case 34: *out = (float)st->energy_skill; return 1;
        case 35: *out = (float)st->explosives_skill; return 1;
        case 37: *out = (float)st->lockpick_skill; return 1;
        case 38: *out = (float)st->melee_skill; return 1;
        case 39: *out = (float)st->medicine_skill; return 1;
        case 41: *out = (float)st->guns_skill; return 1;
        case 42: *out = (float)st->repair_skill; return 1;
        case 43: *out = (float)st->science_skill; return 1;
        case 44: *out = (float)st->sneak_skill; return 1;
        case 45: *out = (float)st->speech_skill; return 1;
        case 46: *out = (float)st->survival_skill; return 1;
        case 47: *out = (float)st->unarmed_skill; return 1;
        case 69: *out = (float)st->karma; return 1;
        default: return 0;
    }
}

static int ctda_compare(uint8_t op, float lhs, float rhs) {
    const float eps = 1e-4f;
    switch (op & 0x0Fu) {
        case FNVPSP_CTDA_OP_EQ: return fabsf(lhs - rhs) <= eps ? 1 : 0;
        case FNVPSP_CTDA_OP_NE: return fabsf(lhs - rhs) > eps ? 1 : 0;
        case FNVPSP_CTDA_OP_GT: return (lhs > rhs + eps) ? 1 : 0;
        case FNVPSP_CTDA_OP_GE: return (lhs >= rhs - eps) ? 1 : 0;
        case FNVPSP_CTDA_OP_LT: return (lhs < rhs - eps) ? 1 : 0;
        case FNVPSP_CTDA_OP_LE: return (lhs <= rhs + eps) ? 1 : 0;
        default:                return 1;
    }
}

static int ctda_eval_single(const EngineState *s, const ActorEntity *speaker, const FnvPspCtdaCond *c) {
    if (!s || !c) return 1;
    float lhs = 0.0f;
    switch (c->func_id) {
        case 14u:  /* GetActorValue (0x000E) */
        case 494u: /* GetPermActorValue (0x01EE — canonical retail FNV opcode) */
            if (!ctda_eval_actor_value(s, c->param1, &lhs)) return 1; /* Unknown AV -> fail open */
            return ctda_compare(c->comp_op, lhs, c->comp_val);

        case 47u: { /* GetItemCount */
            uint32_t fid = (uint32_t)c->param1;
            int total = 0;
            if (fid == 0x0000000Fu) {
                total = (int)s->player_stats.caps;
            } else {
                for (int i = 0; i < s->inventory.count; i++) {
                    if (s->inventory.items[i].form_id == fid) total += (int)s->inventory.items[i].quantity;
                }
                for (int i = 0; i < s->weapon_count; i++) {
                    if (s->weapons[i].form_id == fid) total++;
                }
                if (total == 0 && fid == 0x001164FBu && s->has_platinum_chip) total = 1;
            }
            return ctda_compare(c->comp_op, (float)total, c->comp_val);
        }

        case 58u: { /* GetStage */
            uint32_t qid = (uint32_t)c->param1;
            int stg = 0;
            for (int i = 0; i < s->quest_count; i++) {
                if (s->quests[i].form_id == qid) { stg = (int)s->quests[i].stage; break; }
            }
            return ctda_compare(c->comp_op, (float)stg, c->comp_val);
        }

        case 46u: { /* GetDead */
            int dead = world_mem_is_dead(s, (uint32_t)c->param1) ? 1 : 0;
            return ctda_compare(c->comp_op, (float)dead, c->comp_val);
        }

        case 72u: { /* GetIsID */
            uint32_t tid = (uint32_t)c->param1;
            int match = 0;
            if (speaker) {
                if (speaker->ref_form_id == tid || speaker->base_form_id == tid) {
                    match = 1;
                } else if (speaker->ref_form_id == 0u && speaker->base_form_id == 0u &&
                           speaker->name[0] && tid != 0u) {
                    /* Procedural hub NPCs without ESM FormIDs resolve GetIsID via world_assets.pmap name */
                    const AssetMapEntryRam *am = assets_lookup_form(s, tid);
                    AssetMapEntryRam disk_am;
                    if (!am && assets_lookup_form_disk(s, tid, &disk_am) == 0) am = &disk_am;
                    if (am && am->name[0] &&
                        (ctda_str_contains_ci(speaker->name, am->name) ||
                         ctda_str_contains_ci(am->name, speaker->name))) {
                        match = 1;
                    }
                }
            }
            return ctda_compare(c->comp_op, (float)match, c->comp_val);
        }

        case 449u: { /* HasPerk (0x01C1 — canonical retail FNV opcode) */
            int has = 0;
            if (c->param1 >= 0 && c->param1 < FNV_PERK_COUNT) {
                has = fnv_has_perk(&s->player_stats, (FnvPerkId)c->param1);
            } else {
                uint32_t pfid = (uint32_t)c->param1;
                for (size_t i = 0; i < sizeof(kPerkFormMap) / sizeof(kPerkFormMap[0]); i++) {
                    if (kPerkFormMap[i].form_id == pfid) {
                        has = fnv_has_perk(&s->player_stats, kPerkFormMap[i].perk_id);
                        break;
                    }
                }
            }
            return ctda_compare(c->comp_op, (float)has, c->comp_val);
        }

        case 74u: { /* GetGlobalValue */
            switch ((uint32_t)c->param1) {
                case 0x00000038u: lhs = s->game_hour; break;
                case 0x00000037u: lhs = (float)s->game_day; break;
                case 0x0010D558u: lhs = (float)s->player_stats.hardcore; break;
                case 0x00104E9Fu: lhs = (float)s->star_caps; break;
                case 0x001164FBu: lhs = (float)s->has_platinum_chip; break;
                default: return 1; /* Unmapped global -> fail open */
            }
            return ctda_compare(c->comp_op, lhs, c->comp_val);
        }

        case 573u: { /* GetReputation (0x023D — canonical retail FNV opcode) */
            int fid = ctda_map_faction_id(c->param1);
            if (fid < 0) return 1;
            const FnvFactionRep *rep = &s->player_stats.factions[fid];
            lhs = (c->param2 == 1) ? (float)rep->infamy : (float)rep->fame;
            return ctda_compare(c->comp_op, lhs, c->comp_val);
        }

        case 73u: { /* GetFactionRank (0x0049 — canonical retail FNV opcode; 64 is GetIsCreature) */
            int fid = ctda_map_faction_id(c->param1);
            if (fid < 0) return 1;
            int rank = -1;
            if (crime_active_disguise_faction(s) == fid || s->player_stats.factions[fid].fame >= 45) rank = 1;
            else if (s->player_stats.factions[fid].fame >= 15) rank = 0;
            return ctda_compare(c->comp_op, (float)rank, c->comp_val);
        }

        default:
            /* Fail-open on unknown opcodes so modded/partial ESMs never lock out dialogue! */
            return 1;
    }
}

int ctda_eval_conditions(const EngineState *s, const ActorEntity *speaker,
                         const FnvPspCtdaCond *conds, int count) {
    if (!s || !conds || count <= 0) return 1;
    int group_active = 0;
    int group_ok = 0;
    for (int i = 0; i < count; i++) {
        int res = ctda_eval_single(s, speaker, &conds[i]);
        int is_or = (conds[i].comp_op & FNVPSP_CTDA_FLAG_OR) ? 1 : 0;
        if (is_or) {
            if (!group_active) {
                group_active = 1;
                group_ok = res;
            } else {
                group_ok = group_ok || res;
            }
        } else {
            int term = group_active ? (group_ok || res) : res;
            group_active = 0;
            group_ok = 0;
            if (!term) return 0;
        }
    }
    if (group_active && !group_ok) return 0;
    return 1;
}
