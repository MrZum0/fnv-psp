#include "engine_types.h"
#include <stdio.h>
#include <string.h>

void quest_sync_active(EngineState *s) {
    if (s->quest_count <= 0) return;
    if (s->active_quest_idx < 0 || s->active_quest_idx >= s->quest_count) {
        s->active_quest_idx = 0;
    }
    s->quest = s->quests[s->active_quest_idx];
}

void quest_init_defaults(EngineState *s) {
    s->quest_count = 1;
    s->active_quest_idx = 0;
    memset(&s->quests[0], 0, sizeof(s->quests[0]));
    s->quests[0].form_id = 0x00104C1Cu;
    snprintf(s->quests[0].title, sizeof(s->quests[0].title), "Ghost Town Gunfight");
    snprintf(s->quests[0].objective, sizeof(s->quests[0].objective), "Clear hostiles (0/3)");
    s->quests[0].stage = 10;
    s->quests[0].total_stages = 3;
    s->quests[0].active = 1;
    quest_sync_active(s);
}

void quest_on_enemy_killed(EngineState *s) {
    int xp_gain = 75;
    int leveled = fnv_award_xp(&s->player_stats, xp_gain);
    s->inventory.max_carry_weight = fnv_calc_carry_weight(&s->player_stats);

    if (s->quest_count > 0) {
        FnvQuestState *q = &s->quests[s->active_quest_idx];
        if (!q->completed) {
            if (s->score_kills < 3) {
                q->stage = (uint16_t)(10 + s->score_kills * 15);
                snprintf(q->objective, sizeof(q->objective), "Clear hostiles (%d/3)", s->score_kills);
            } else {
                q->stage = 100;
                q->completed = 1;
                snprintf(q->objective, sizeof(q->objective), "Goodsprings secured!");
                leveled |= fnv_award_xp(&s->player_stats, 250);
                s->player_stats.caps += 150;
            }
        }
        quest_sync_active(s);
    }

    if (leveled) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                 "LEVEL UP! LVL %d", (int)s->player_stats.level);
        s->vats.banner_timer = 2.0f;
    }
}

void quest_on_looted_crate(EngineState *s) {
    FnvInventoryItem stim;
    memset(&stim, 0, sizeof(stim));
    stim.form_id = 0x00015169u;
    snprintf(stim.name, sizeof(stim.name), "STIMPAK");
    stim.kind = FNV_ITEM_AID;
    stim.quantity = 1;
    stim.weight = 0.0f;
    stim.value = 75;
    stim.effect_power = 1;
    fnv_inv_add(&s->inventory, &stim);
    s->player_stats.caps += 25;
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LOOTED +1 STIMPAK +25 CAPS");
    s->vats.banner_timer = 1.4f;
}
