#include "engine_v2.h"

#include <stdio.h>

/*
 * All 8 Iconic Fallout: New Vegas Companions (1 Humanoid + 1 Non-Humanoid Rule):
 *   Non-Humanoid (0..1): ED-E, Rex
 *   Humanoid     (2..7): Boone, Cass, Veronica, Arcade Gannon, Raul, Lily
 */
int gameplay_recruit_companion(EngineV2 *e, uint32_t comp_id) {
    if (!e || comp_id >= FNV2_COMP_COUNT) return 0;
    int is_non_hum = (comp_id == FNV2_COMP_EDE || comp_id == FNV2_COMP_REX) ? 1 : 0;

    if (is_non_hum) {
        if (e->active_non_comp < FNV2_COMP_COUNT) e->companions[e->active_non_comp].following = 0u;
        e->active_non_comp = (uint8_t)comp_id;
    } else {
        if (e->active_hum_comp < FNV2_COMP_COUNT) e->companions[e->active_hum_comp].following = 0u;
        e->active_hum_comp = (uint8_t)comp_id;
    }

    Fnv2CompanionState *c = &e->companions[comp_id];
    c->recruited = 1u;
    c->following = 1u;
    c->max_hp = is_non_hum ? 220.0f : 260.0f;
    c->hp = c->max_hp;
    engine_toast(e, "COMPANION JOINED YOUR PARTY");
    return 1;
}

/* 8-Slice Companion Wheel: 0=Aggressive/Passive, 1=Ranged/Melee, 2=Wait/Follow, 3=Heal, 4=Dismiss */
void gameplay_companion_wheel(EngineV2 *e, int slice) {
    if (!e) return;
    uint8_t cid = (e->active_hum_comp < FNV2_COMP_COUNT) ? e->active_hum_comp : e->active_non_comp;
    if (cid >= FNV2_COMP_COUNT) return;
    Fnv2CompanionState *c = &e->companions[cid];
    if (slice == 0)      c->aggressive ^= 1u;
    else if (slice == 1) c->ranged_pref ^= 1u;
    else if (slice == 2) c->following ^= 1u;
    else if (slice == 3 && e->stats.stimpaks > 0u) { e->stats.stimpaks--; c->hp = c->max_hp; }
    else if (slice == 4) {
        c->following = 0u;
        if (cid == e->active_hum_comp) e->active_hum_comp = 0xFFu;
        if (cid == e->active_non_comp) e->active_non_comp = 0xFFu;
    }
}
