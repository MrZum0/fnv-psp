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
    snprintf(s->quests[0].objective, sizeof(s->quests[0].objective), "Clear Powder Gangers (0/3)");
    s->quests[0].stage = 10;
    s->quests[0].total_stages = 3;
    s->quests[0].active = 1;
    quest_sync_active(s);
}

void quest_on_enemy_killed(EngineState *s) {
    int leveled = fnv_award_xp(&s->player_stats, 75);
    s->inventory.max_carry_weight = fnv_calc_carry_weight(&s->player_stats);

    /* Authentic New Vegas faction reputation shifts */
    rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 20, 0);
    fnv_faction_add_rep(&s->player_stats, FNV_FAC_POWDERGANGERS, 0, 28);

    if (s->quest_count > 0) {
        FnvQuestState *q = &s->quests[s->active_quest_idx];
        if (!q->completed) {
            if (s->score_kills < 3) {
                q->stage = (uint16_t)(10 + s->score_kills * 15);
                snprintf(q->objective, sizeof(q->objective), "Clear Powder Gangers (%d/3)", s->score_kills);
            } else {
                q->stage = 100;
                q->completed = 1;
                snprintf(q->objective, sizeof(q->objective), "Goodsprings secured!");
                leveled |= fnv_award_xp(&s->player_stats, 250);
                s->player_stats.caps += 150;
                rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 35, 0);
            }
        }
        quest_sync_active(s);
    }

    if (leveled) {
        audio_play_sfx(SFX_LEVELUP);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                 "LEVEL UP! LVL %d (+%u SKILL PTS)",
                 (int)s->player_stats.level, (unsigned)s->player_stats.pending_skill_pts);
        s->vats.banner_timer = 2.4f;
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
    fnv_inv_add(&s->inventory, &stim);

    FnvInventoryItem ammo;
    memset(&ammo, 0, sizeof(ammo));
    snprintf(ammo.name, sizeof(ammo.name), "9MM ROUNDS");
    ammo.kind = FNV_ITEM_AMMO;
    ammo.quantity = 15;
    ammo.weight = 0.02f;
    ammo.value = 2;
    fnv_inv_add(&s->inventory, &ammo);

    s->player_stats.caps += 25;
    audio_play_sfx(SFX_UI_TICK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LOOTED +1 STIM +15 9MM +25 CAPS");
    s->vats.banner_timer = 1.5f;
}
