#include "engine_v2.h"

#include <stdio.h>

/* Doc Mitchell 3-page CharGen: S.P.E.C.I.A.L. -> 13 FNV Skills + HP/AP/Carry */
void gameplay_chargen_apply(EngineV2 *e) {
    if (!e) return;
    Fnv2PlayerStats *ps = &e->stats;
    for (int i = 0; i < FNV2_STAT_COUNT; i++) {
        if (ps->special[i] < 1u) ps->special[i] = 1u;
        if (ps->special[i] > 10u) ps->special[i] = 10u;
    }
    ps->base_endurance = ps->special[FNV2_STAT_END];

    static const uint8_t kGov[FNV2_SKILL_COUNT] = {
        FNV2_STAT_CHR, FNV2_STAT_PER, FNV2_STAT_PER, FNV2_STAT_AGL,
        FNV2_STAT_PER, FNV2_STAT_INT, FNV2_STAT_STR, FNV2_STAT_INT,
        FNV2_STAT_INT, FNV2_STAT_AGL, FNV2_STAT_CHR, FNV2_STAT_END,
        FNV2_STAT_END
    };
    uint8_t lck_bonus = (uint8_t)((ps->special[FNV2_STAT_LCK] + 1u) / 2u);
    uint16_t tag_bits = (uint16_t)ps->tag_mask_lo | ((uint16_t)ps->tag_mask_hi << 8);
    for (int s = 0; s < FNV2_SKILL_COUNT; s++) {
        uint8_t val = (uint8_t)(2u + ps->special[kGov[s]] * 2u + lck_bonus);
        if (tag_bits & (1u << s)) val = (uint8_t)(val + 15u);
        if (val > 100u) val = 100u;
        ps->skills[s] = val;
    }

    ps->max_hp = 95.0f + (float)ps->special[FNV2_STAT_END] * 20.0f + (float)ps->level * 5.0f;
    ps->hp = ps->max_hp;
    ps->max_ap = 65.0f + (float)ps->special[FNV2_STAT_AGL] * 3.0f +
                 (fnv2_has_perk(ps, FNV2_PERK_ACTION_BOY) ? 15.0f : 0.0f);
    ps->ap = ps->max_ap;
    e->inv.max_carry_weight = 150.0f + (float)ps->special[FNV2_STAT_STR] * 10.0f;
}

int gameplay_grant_perk(EngineV2 *e, uint32_t perk_id) {
    if (!e || perk_id >= FNV2_PERK_COUNT) return 0;
    if (e->stats.perk_mask & (1u << perk_id)) return 0;
    e->stats.perk_mask |= (1u << perk_id);
    if (perk_id == FNV2_PERK_ACTION_BOY) {
        e->stats.max_ap += 15.0f;
        e->stats.ap = e->stats.max_ap;
    }
    return 1;
}

/* New Vegas Medical Clinic (Dr. Usanagi): All 9 canonical Endurance-capped Implants */
int gameplay_install_implant(EngineV2 *e, uint32_t implant_id) {
    if (!e || implant_id >= FNV2_IMPLANT_COUNT) return 0;
    int cost = (implant_id == FNV2_IMPLANT_MONOCYTE) ? 12000 :
               ((implant_id == FNV2_IMPLANT_SUBDERM) ? 8000 : 4000);
    if (e->stats.caps < cost) return 0;
    if (!fnv2_apply_implant(&e->stats, implant_id)) return 0;
    e->stats.caps -= cost;
    engine_toast(e, "CLINIC IMPLANT INSTALLED");
    return 1;
}
