#include "engine_types.h"
#include <stdio.h>
#include <string.h>

/*
 * Authentic Fallout: New Vegas 12-Quest Multi-Objective & Branching Quest System (v0.12.0):
 *  [0]  Ain't That a Kick in the Head    (0x0010A21C) — Doc Mitchell, Vigor Tester (OPT), Exit
 *  [1]  Back in the Saddle               (0x0010A21D) — Sunny Smiles & Goodsprings Source Geckos
 *  [2]  Ghost Town Gunfight / Run GS Run (0x00104C1C) — Ringo + Optional Militia (Chet/Pete/Trudy) OR Joe Cobb betrayal!
 *  [3]  They Went That-a-Way             (0x0010D55E) — Victor -> Primm Nash -> Novac Manny -> Boulder Jessup -> Strip
 *  [4]  My Kind of Town                  (0x0010E196) — Primm Convicts + Primm Slimm (Science) OR NCR Law (Lt. Hayes)
 *  [5]  One for My Baby                  (0x000F0C24) — Craig Boone in Novac + 1st Recon Beret
 *  [6]  Come Fly With Me                 (0x000E78B9) — Jason Bright & REPCONN Test Site rocket launch
 *  [7]  That Lucky Old Sun               (0x000E78C3) — HELIOS One: Mojave Grid OR ARCHIMEDES II orbital laser
 *  [8]  Boulder City Showdown            (0x000F2237) — Lt. Monroe & Jessup: Peaceful Truce OR Storm Ruins
 *  [9]  Ring-a-Ding-Ding!                (0x00104C1B) — Confront Benny in The Tops & recover Platinum Chip + Maria
 *  [10] The House Always Wins / Wild Card(0x0012A032) — Lucky 38: Mr. House Mk II OR Independent Vegas (Yes Man)
 *  [11] For the Republic / Caesar's Favor(0x00136166) — Act II: Report to Ranger Grant (Hoover Dam) or Centurion (The Fort)
 *
 * Also hydrates authentic ESM QUST NNAM/CNAM journal entries directly from `dialogue.pdlg`!
 */

static void show_quest_toast(EngineState *s, const char *kind, const char *title) {
    if (!s || !kind || !title) return;
    snprintf(s->quest_toast_kind, sizeof(s->quest_toast_kind), "%.23s", kind);
    snprintf(s->quest_toast_title, sizeof(s->quest_toast_title), "%.47s", title);
    s->quest_toast_timer = 2.8f;
}

static void refresh_quest_headline(FnvQuestState *q) {
    if (!q) return;
    if (q->failed) {
        snprintf(q->objective, sizeof(q->objective), "QUEST FAILED");
        return;
    }
    if (q->completed) {
        return;
    }
    /* Show the first active required objective, falling back to first active optional objective */
    for (int i = 0; i < q->obj_count; i++) {
        if (q->objectives[i].status == 1 && !q->objectives[i].optional) {
            snprintf(q->objective, sizeof(q->objective), "%.47s", q->objectives[i].text);
            return;
        }
    }
    for (int i = 0; i < q->obj_count; i++) {
        if (q->objectives[i].status == 1) {
            snprintf(q->objective, sizeof(q->objective), "%.47s", q->objectives[i].text);
            return;
        }
    }
}

void quest_sync_active(EngineState *s) {
    if (s->quest_count <= 0) return;
    if (s->active_quest_idx < 0 || s->active_quest_idx >= s->quest_count) {
        s->active_quest_idx = 0;
    }
    for (int i = 0; i < s->quest_count; i++) {
        refresh_quest_headline(&s->quests[i]);
        s->quests[i].active = (i == s->active_quest_idx) ? 1 : 0;
    }
    s->quest = s->quests[s->active_quest_idx];
}

static void q_add_obj(FnvQuestState *q, const char *txt, uint8_t status, uint8_t optional) {
    if (q->obj_count >= FNV_MAX_QUEST_OBJS) return;
    FnvQuestObjective *o = &q->objectives[q->obj_count++];
    memset(o, 0, sizeof(*o));
    snprintf(o->text, sizeof(o->text), "%.43s", txt);
    o->status = status;
    o->optional = optional;
}

static void init_q(FnvQuestState *q, uint32_t form_id, const char *title,
                   const char *journal, uint8_t target_hub, uint16_t stage, uint16_t total, int active) {
    memset(q, 0, sizeof(*q));
    q->form_id = form_id;
    snprintf(q->title, sizeof(q->title), "%.39s", title);
    snprintf(q->journal_note, sizeof(q->journal_note), "%.67s", journal);
    q->target_hub = target_hub;
    q->stage = stage;
    q->total_stages = total;
    q->active = (uint8_t)active;
}

void quest_init_defaults(EngineState *s) {
    s->quest_count = 12;
    s->active_quest_idx = 0;

    /* [0] Ain't That a Kick in the Head (Hub 0: Goodsprings) */
    init_q(&s->quests[0], 0x0010A21Cu, "Ain't That a Kick in the Head",
           "Doc Mitchell pulled two 9mm slugs from your head in Goodsprings.", 0, 10, 3, 1);
    q_add_obj(&s->quests[0], "Talk to Doc Mitchell inside his house", 1, 0);
    q_add_obj(&s->quests[0], "Use Vit-o-matic Vigor Tester (+6 Skills)", 1, 1);
    q_add_obj(&s->quests[0], "Exit front door into Goodsprings", 0, 0);

    /* [1] Back in the Saddle (Hub 1: Goodsprings Source) */
    init_q(&s->quests[1], 0x0010A21Du, "Back in the Saddle",
           "Sunny Smiles offered to help you shake off the rust near the wells.", 0, 10, 2, 0);
    q_add_obj(&s->quests[1], "Meet Sunny Smiles outside Prospector Saloon", 1, 0);
    q_add_obj(&s->quests[1], "Clear Geckos at Goodsprings Source", 0, 0);

    /* [2] Ghost Town Gunfight (Hub 0: Goodsprings — Branching!) */
    init_q(&s->quests[2], 0x00104C1Cu, "Ghost Town Gunfight",
           "Ringo is hiding from Joe Cobb's Powder Gangers in Goodsprings.", 0, 10, 5, 0);
    q_add_obj(&s->quests[2], "Talk to Ringo in Goodsprings", 1, 0);
    q_add_obj(&s->quests[2], "Convince Chet for Militia Armor (Barter)", 1, 1);
    q_add_obj(&s->quests[2], "Ask Easy Pete for Dynamite (Repair)", 1, 1);
    q_add_obj(&s->quests[2], "Recruit Trudy at Prospector Saloon", 1, 1);
    q_add_obj(&s->quests[2], "Defeat Joe Cobb's Powder Gangers (0/3)", 1, 0);

    /* [3] They Went That-a-Way (Dynamic Hub: 0 -> 4 -> 7 -> 11 -> 14) */
    init_q(&s->quests[3], 0x0010D55Eu, "They Went That-a-Way",
           "Track down the checkered-suit man who stole the Platinum Chip.", 0, 10, 5, 0);
    q_add_obj(&s->quests[3], "Ask Victor or Sunny about the ambushers", 1, 0);
    q_add_obj(&s->quests[3], "Follow the trail south to Nash in Primm", 0, 0);
    q_add_obj(&s->quests[3], "Question Manny Vargas in Novac", 0, 0);
    q_add_obj(&s->quests[3], "Track the Khans to Jessup in Boulder City", 0, 0);
    q_add_obj(&s->quests[3], "Find Benny on the New Vegas Strip", 0, 0);

    /* [4] My Kind of Town (Hub 4: Primm — Branching Sheriff!) */
    init_q(&s->quests[4], 0x0010E196u, "My Kind of Town",
           "Escaped NCRCF convicts overran Primm. The town needs a new Sheriff.", 4, 10, 3, 0);
    q_add_obj(&s->quests[4], "Clear escaped Convicts in Primm (0/3)", 1, 0);
    q_add_obj(&s->quests[4], "Reprogram Primm Slimm (Science) OR...", 1, 0);
    q_add_obj(&s->quests[4], "Convince Lt. Hayes for NCR Martial Law", 1, 1);

    /* [5] One for My Baby (Hub 7: Novac) */
    init_q(&s->quests[5], 0x000F0C24u, "One for My Baby",
           "1st Recon sniper Craig Boone stands watch inside Dinky the T-Rex.", 7, 10, 2, 0);
    q_add_obj(&s->quests[5], "Speak with Craig Boone in Novac", 1, 0);
    q_add_obj(&s->quests[5], "Earn Boone's trust / clear Novac threats", 1, 0);

    /* [6] Come Fly With Me (Hub 8: REPCONN Test Site) */
    init_q(&s->quests[6], 0x000E78B9u, "Come Fly With Me",
           "Jason Bright's followers at REPCONN seek passage on the Great Journey.", 8, 10, 2, 0);
    q_add_obj(&s->quests[6], "Meet Jason Bright at REPCONN Test Site", 1, 0);
    q_add_obj(&s->quests[6], "Launch the Bright Brotherhood rockets", 0, 0);

    /* [7] That Lucky Old Sun (Hub 9: HELIOS One — Branching Power!) */
    init_q(&s->quests[7], 0x000E78C3u, "That Lucky Old Sun",
           "NCR's Fantastic has no clue how to route power from HELIOS One.", 9, 10, 2, 0);
    q_add_obj(&s->quests[7], "Speak with Fantastic at HELIOS One", 1, 0);
    q_add_obj(&s->quests[7], "Route Mojave Power OR Arm ARCHIMEDES II", 1, 0);

    /* [8] Boulder City Showdown (Hub 11: Boulder City — Branching!) */
    init_q(&s->quests[8], 0x000F2237u, "Boulder City Showdown",
           "NCR troops pinned Jessup's Great Khans inside Boulder City Memorial.", 11, 10, 2, 0);
    q_add_obj(&s->quests[8], "Talk to Lt. Monroe or Jessup in Boulder", 1, 0);
    q_add_obj(&s->quests[8], "Broker peaceful truce OR clear the ruins", 1, 0);

    /* [9] Ring-a-Ding-Ding! (Hub 14: New Vegas Strip -> The Tops) */
    init_q(&s->quests[9], 0x00104C1Bu, "Ring-a-Ding-Ding!",
           "Benny is holed up inside The Tops Casino with your Platinum Chip.", 14, 10, 2, 0);
    q_add_obj(&s->quests[9], "Enter The Tops Casino on the Strip", 1, 0);
    q_add_obj(&s->quests[9], "Confront Benny & recover the Platinum Chip", 1, 0);

    /* [10] The House Always Wins / Wild Card (Hub 14: Lucky 38) */
    init_q(&s->quests[10], 0x0012A032u, "The House Always Wins",
           "Mr. House and Yes Man both seek the Platinum Chip inside Lucky 38.", 14, 10, 2, 0);
    q_add_obj(&s->quests[10], "Enter the Lucky 38 Penthouse on the Strip", 1, 0);
    q_add_obj(&s->quests[10], "Deliver Chip to Mr. House OR Yes Man", 1, 0);

    /* [11] For the Republic / Render Unto Caesar (Hub 20: Hoover Dam / Hub 21: The Fort) */
    init_q(&s->quests[11], 0x00136166u, "For the Republic / Caesar",
           "Major powers gather at Hoover Dam and The Fort for New Vegas.", 20, 10, 2, 0);
    q_add_obj(&s->quests[11], "Travel to Hoover Dam or Caesar's Fort", 1, 0);
    q_add_obj(&s->quests[11], "Report to Ranger Grant or Centurion", 1, 0);

    quest_sync_active(s);
}

void quest_hydrate_log_entry(EngineState *s, uint32_t form_id, uint16_t is_obj, const char *text) {
    if (!s || !text || !text[0] || form_id == 0) return;
    for (int i = 0; i < s->quest_count; i++) {
        if (s->quests[i].form_id == form_id) {
            if (!is_obj && strlen(text) >= 12) {
                snprintf(s->quests[i].journal_note, sizeof(s->quests[i].journal_note), "%.67s", text);
            }
            return;
        }
    }
}

int quest_target_hub(const EngineState *s) {
    if (!s || s->active_quest_idx < 0 || s->active_quest_idx >= s->quest_count) return 0;
    if (s->active_quest_idx == 3) {
        /* They Went That-a-Way advances hub-by-hub along the Mojave loop! */
        if (s->story_mask & STORY_LEAD_STRIP)   return 14; /* New Vegas Strip */
        if (s->story_mask & STORY_LEAD_BOULDER) return 11; /* Boulder City */
        if (s->story_mask & STORY_LEAD_NOVAC)   return 7;  /* Novac */
        if (s->story_mask & STORY_LEAD_PRIMM)   return 4;  /* Primm */
        return 0; /* Goodsprings */
    }
    return (int)s->quests[s->active_quest_idx].target_hub;
}

int quest_target_zone(const EngineState *s) {
    int hub = quest_target_hub(s);
    RsHubMeta hm;
    if (fnv_rs_get_hub_meta((uint32_t)hub, &hm) == 0) {
        return (int)hm.zone_id;
    }
    return (int)s->current_zone;
}

static void check_levelup_banner(EngineState *s, int leveled) {
    s->inventory.max_carry_weight = fnv_calc_carry_weight(&s->player_stats);
    if (leveled) {
        audio_play_sfx(SFX_LEVELUP);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                 "LEVEL UP! LVL %d (+%u SKILL PTS)",
                 (int)s->player_stats.level, (unsigned)s->player_stats.pending_skill_pts);
        s->vats.banner_timer = 2.4f;
    }
}

static void grant_platinum_chip_rewards(EngineState *s) {
    if (s->has_platinum_chip) return;
    s->has_platinum_chip = 1;
    FnvInventoryItem chip;
    memset(&chip, 0, sizeof(chip));
    chip.form_id = 0x001164FB;
    snprintf(chip.name, sizeof(chip.name), "PLATINUM CHIP");
    chip.kind = FNV_ITEM_MISC;
    chip.quantity = 1;
    chip.weight = 0.0f;
    chip.value = 1000;
    fnv_inv_add(&s->inventory, &chip);

    engine_unlock_weapon(s, 0x000E7655u, "MARIA (9MM)", "9MM ROUNDS", 26, 15, 13, 38.0f, 0.20f, 18);
    s->player_stats.caps += 300;
    rpg_add_faction_rep(s, FNV_FAC_STRIP, 45, 0);
}

void quest_on_story_beat(EngineState *s, uint32_t story_bit) {
    int newly_set = ((s->story_mask & story_bit) == 0);
    s->story_mask |= story_bit;
    int leveled = 0;

    /* [0] Ain't That a Kick in the Head */
    if (story_bit == STORY_TALKED_DOC && !s->quests[0].completed) {
        s->quests[0].stage = 50;
        s->quests[0].objectives[0].status = 2;
        s->quests[0].objectives[2].status = 1;
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 40);
            show_quest_toast(s, "OBJECTIVE COMPLETED", "Talk to Doc Mitchell");
        }
    }
    if (story_bit == STORY_DOC_SPECIALTY && newly_set) {
        s->player_stats.guns_skill = (uint8_t)(s->player_stats.guns_skill + 6);
        s->player_stats.speech_skill = (uint8_t)(s->player_stats.speech_skill + 6);
        s->quests[0].objectives[1].status = 2;
        leveled |= fnv_award_xp(&s->player_stats, 35);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "VIGOR TESTER: +6 GUNS +6 SPEECH!");
        s->vats.banner_timer = 1.8f;
    }
    if (story_bit == STORY_LEFT_DOC && !s->quests[0].completed) {
        s->quests[0].stage = 100;
        s->quests[0].completed = 1;
        s->quests[0].objectives[0].status = 2;
        s->quests[0].objectives[2].status = 2;
        snprintf(s->quests[0].objective, sizeof(s->quests[0].objective), "Welcome to the Mojave!");
        s->active_quest_idx = 3; /* Track They Went That-a-Way automatically! */
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 100);
            show_quest_toast(s, "QUEST COMPLETED", "Ain't That a Kick in the Head");
        }
    }

    /* [1] Back in the Saddle (Sunny Smiles -> Goodsprings Source) */
    if (story_bit == STORY_SPOKE_SUNNY && !s->quests[1].completed) {
        s->quests[1].objectives[0].status = 2;
        s->quests[1].objectives[1].status = 1;
        s->quests[1].target_hub = 1; /* Goodsprings Source! */
        s->quests[1].stage = 50;
        if (newly_set) show_quest_toast(s, "QUEST STARTED", "Back in the Saddle");
    }
    if (story_bit == STORY_BACK_SADDLE_DONE && !s->quests[1].completed) {
        s->quests[1].stage = 100;
        s->quests[1].completed = 1;
        s->quests[1].objectives[0].status = 2;
        s->quests[1].objectives[1].status = 2;
        snprintf(s->quests[1].objective, sizeof(s->quests[1].objective), "Goodsprings Source cleared!");
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 150);
            s->player_stats.caps += 75;
            rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 20, 0);
            show_quest_toast(s, "QUEST COMPLETED", "Back in the Saddle");
        }
    }

    /* [2] Ghost Town Gunfight vs Run Goodsprings Run! */
    if (story_bit == STORY_SPOKE_RINGO && !s->quests[2].completed && !s->quests[2].failed) {
        s->quests[2].objectives[0].status = 2;
        s->quests[2].stage = 25;
        if (newly_set) show_quest_toast(s, "QUEST STARTED", "Ghost Town Gunfight");
    }
    if (story_bit == STORY_GOODSPRINGS_ARMOR && newly_set) {
        s->player_stats.owned_armor_mask |= (1u << 1); /* Leather Armor (DT 6) */
        if (s->player_stats.equipped_armor == 0) s->player_stats.equipped_armor = 1;
        s->quests[2].objectives[1].status = 2;
        leveled |= fnv_award_xp(&s->player_stats, 60);
        rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 20, 0);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LEATHER ARMOR EQUIPPED (DT %d)!",
                 (int)fnv_calc_effective_dt(&s->player_stats));
        s->vats.banner_timer = 1.8f;
    }
    if (story_bit == STORY_RECRUIT_EASY_PETE && newly_set) {
        s->quests[2].objectives[2].status = 2;
        leveled |= fnv_award_xp(&s->player_stats, 60);
        s->player_stats.caps += 50;
        rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 15, 0);
        show_quest_toast(s, "OBJECTIVE COMPLETED", "Easy Pete joins defense (+50C)");
    }
    if (story_bit == STORY_RECRUIT_TRUDY && newly_set) {
        s->quests[2].objectives[3].status = 2;
        leveled |= fnv_award_xp(&s->player_stats, 60);
        rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 20, 0);
        show_quest_toast(s, "OBJECTIVE COMPLETED", "Trudy rallies Goodsprings");
    }
    if (story_bit == STORY_RUN_GOODSPRINGS && !s->quests[2].completed && !s->quests[2].failed) {
        /* Authentic evil Powder Ganger branch: Run Goodsprings Run! */
        s->quests[2].failed = 1;
        for (int i = 0; i < s->quests[2].obj_count; i++) {
            if (s->quests[2].objectives[i].status == 1) s->quests[2].objectives[i].status = 3;
        }
        snprintf(s->quests[2].title, sizeof(s->quests[2].title), "Run Goodsprings Run");
        snprintf(s->quests[2].journal_note, sizeof(s->quests[2].journal_note),
                 "You sided with Joe Cobb's Powder Gangers to take over Goodsprings.");
        s->quests[2].failed = 0;
        s->quests[2].completed = 1;
        s->quests[2].stage = 100;
        snprintf(s->quests[2].objective, sizeof(s->quests[2].objective), "Powder Gangers took Goodsprings!");
        if (newly_set) {
            s->player_stats.caps += 200;
            s->player_stats.karma -= 150;
            s->player_stats.owned_armor_mask |= (1u << 2); /* Powder Guard Armor */
            rpg_add_faction_rep(s, FNV_FAC_POWDERGANGERS, 45, 0);
            fnv_faction_add_rep(&s->player_stats, FNV_FAC_GOODSPRINGS, 0, 50);
            for (int i = 0; i < s->enemy_count; i++) {
                if (strstr(s->enemies[i].name, "COBB") || strstr(s->enemies[i].name, "POWDER")) {
                    s->enemies[i].is_hostile = 0;
                }
            }
            leveled |= fnv_award_xp(&s->player_stats, 250);
            show_quest_toast(s, "QUEST COMPLETED", "Run Goodsprings Run");
        }
    }

    /* [3] They Went That-a-Way multi-stage Mojave trail */
    if (story_bit == STORY_LEAD_PRIMM && !s->quests[3].completed) {
        s->quests[3].objectives[0].status = 2;
        s->quests[3].objectives[1].status = 1;
        if (s->quests[3].stage < 25) {
            s->quests[3].stage = 25;
            if (newly_set) {
                leveled |= fnv_award_xp(&s->player_stats, 75);
                show_quest_toast(s, "OBJECTIVE COMPLETED", "Lead points south to Primm");
            }
        }
    }
    if (story_bit == STORY_LEAD_NOVAC && !s->quests[3].completed) {
        s->quests[3].objectives[0].status = 2;
        s->quests[3].objectives[1].status = 2;
        s->quests[3].objectives[2].status = 1;
        if (s->quests[3].stage < 45) {
            s->quests[3].stage = 45;
            if (newly_set) {
                leveled |= fnv_award_xp(&s->player_stats, 100);
                show_quest_toast(s, "OBJECTIVE COMPLETED", "Benny headed east to Novac");
            }
        }
    }
    if (story_bit == STORY_LEAD_BOULDER && !s->quests[3].completed) {
        s->quests[3].objectives[0].status = 2;
        s->quests[3].objectives[1].status = 2;
        s->quests[3].objectives[2].status = 2;
        s->quests[3].objectives[3].status = 1;
        if (s->quests[3].stage < 65) {
            s->quests[3].stage = 65;
            if (newly_set) {
                leveled |= fnv_award_xp(&s->player_stats, 125);
                show_quest_toast(s, "OBJECTIVE COMPLETED", "Track Khans to Boulder City");
            }
        }
    }
    if (story_bit == STORY_LEAD_STRIP && !s->quests[3].completed) {
        for (int k = 0; k < 4; k++) s->quests[3].objectives[k].status = 2;
        s->quests[3].objectives[4].status = 1;
        if (s->quests[3].stage < 85) {
            s->quests[3].stage = 85;
            if (newly_set) {
                leveled |= fnv_award_xp(&s->player_stats, 150);
                show_quest_toast(s, "QUEST STARTED", "Ring-a-Ding-Ding! (The Tops)");
            }
        }
    }

    /* [4] My Kind of Town (Primm Sheriff — Slimm OR NCR Martial Law!) */
    if ((story_bit == STORY_PRIMM_SHERIFF || story_bit == STORY_PRIMM_NCR_LAW) && !s->quests[4].completed) {
        s->quests[4].stage = 100;
        s->quests[4].completed = 1;
        s->quests[4].objectives[0].status = 2;
        if (story_bit == STORY_PRIMM_SHERIFF) {
            s->quests[4].objectives[1].status = 2;
            s->quests[4].objectives[2].status = 3;
            snprintf(s->quests[4].objective, sizeof(s->quests[4].objective), "Primm Slimm is Sheriff!");
        } else {
            s->quests[4].objectives[1].status = 3;
            s->quests[4].objectives[2].status = 2;
            snprintf(s->quests[4].objective, sizeof(s->quests[4].objective), "NCR Martial Law protects Primm!");
        }
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 200);
            s->player_stats.caps += 120;
            rpg_add_faction_rep(s, FNV_FAC_NCR, (story_bit == STORY_PRIMM_NCR_LAW) ? 40 : 25, 0);
            show_quest_toast(s, "QUEST COMPLETED", "My Kind of Town");
        }
    }

    /* [5] One for My Baby (Novac — Craig Boone) */
    if (story_bit == STORY_BOONE_BERET && !s->quests[5].completed) {
        s->quests[5].stage = 100;
        s->quests[5].completed = 1;
        s->quests[5].objectives[0].status = 2;
        s->quests[5].objectives[1].status = 2;
        snprintf(s->quests[5].objective, sizeof(s->quests[5].objective), "1st Recon Beret earned!");
        if (newly_set) {
            if (s->player_stats.special[1] < 10) s->player_stats.special[1]++;
            s->player_stats.owned_helm_mask |= (1u << 2); /* 1st Recon Red Beret */
            s->player_stats.equipped_helm = 2;
            s->weapon.crit_bonus_pct += 5;
            leveled |= fnv_award_xp(&s->player_stats, 220);
            rpg_add_faction_rep(s, FNV_FAC_NCR, 25, 0);
            show_quest_toast(s, "QUEST COMPLETED", "One for My Baby");
        }
    }

    /* [6] Come Fly With Me (REPCONN Test Site — Jason Bright) */
    if (story_bit == STORY_REPCONN_LAUNCH && !s->quests[6].completed) {
        s->quests[6].stage = 100;
        s->quests[6].completed = 1;
        s->quests[6].objectives[0].status = 2;
        s->quests[6].objectives[1].status = 2;
        snprintf(s->quests[6].objective, sizeof(s->quests[6].objective), "Bright Brotherhood launched!");
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 280);
            s->player_stats.caps += 200;
            engine_unlock_weapon(s, 0x00004336u, "PLASMA RIFLE", "MICROFUSION CELL", 44, 24, 12, 46.0f, 0.42f, 16);
            show_quest_toast(s, "QUEST COMPLETED", "Come Fly With Me");
        }
    }

    /* [7] That Lucky Old Sun (HELIOS One — Grid OR ARCHIMEDES II!) */
    if ((story_bit == STORY_HELIOS_POWER || story_bit == STORY_HELIOS_ARCHIMEDES) && !s->quests[7].completed) {
        s->quests[7].stage = 100;
        s->quests[7].completed = 1;
        s->quests[7].objectives[0].status = 2;
        s->quests[7].objectives[1].status = 2;
        if (story_bit == STORY_HELIOS_ARCHIMEDES) {
            snprintf(s->quests[7].objective, sizeof(s->quests[7].objective), "ARCHIMEDES II armed!");
            if (newly_set) {
                engine_unlock_weapon(s, 0x00133059u, "EUCLID'S C-FINDER", "MICROFUSION CELL", 75, 35, 1, 65.0f, 1.2f, 25);
                rpg_add_faction_rep(s, FNV_FAC_NCR, 0, 20);
            }
        } else {
            snprintf(s->quests[7].objective, sizeof(s->quests[7].objective), "Mojave power grid restored!");
            if (newly_set) rpg_add_faction_rep(s, FNV_FAC_NCR, 30, 0);
        }
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 240);
            s->player_stats.caps += 180;
            show_quest_toast(s, "QUEST COMPLETED", "That Lucky Old Sun");
        }
    }

    /* [8] Boulder City Showdown */
    if (story_bit == STORY_BOULDER_TRUCE && !s->quests[8].completed) {
        s->quests[8].stage = 100;
        s->quests[8].completed = 1;
        s->quests[8].objectives[0].status = 2;
        s->quests[8].objectives[1].status = 2;
        snprintf(s->quests[8].objective, sizeof(s->quests[8].objective), "Peaceful NCR/Khan Truce!");
        for (int i = 0; i < s->enemy_count; i++) {
            if (strstr(s->enemies[i].name, "KHAN")) s->enemies[i].is_hostile = 0;
        }
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 250);
            s->player_stats.caps += 150;
            rpg_add_faction_rep(s, FNV_FAC_NCR, 30, 0);
            fnv_faction_add_rep(&s->player_stats, FNV_FAC_KHANS, 35, 0);
            show_quest_toast(s, "QUEST COMPLETED", "Boulder City Showdown");
        }
    }

    /* [9] Ring-a-Ding-Ding! + [3] They Went That-a-Way completion */
    if (story_bit == STORY_GOT_CHIP && !s->quests[9].completed) {
        s->quests[3].stage = 100;
        s->quests[3].completed = 1;
        for (int k = 0; k < 5; k++) s->quests[3].objectives[k].status = 2;
        snprintf(s->quests[3].objective, sizeof(s->quests[3].objective), "Tracked Benny to New Vegas!");

        s->quests[9].stage = 100;
        s->quests[9].completed = 1;
        s->quests[9].objectives[0].status = 2;
        s->quests[9].objectives[1].status = 2;
        snprintf(s->quests[9].objective, sizeof(s->quests[9].objective), "Platinum Chip recovered!");
        grant_platinum_chip_rewards(s);
        s->active_quest_idx = 10; /* Advance directly to Act II: Lucky 38! */
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 500);
            show_quest_toast(s, "QUEST COMPLETED", "Ring-a-Ding-Ding!");
        }
    }

    /* [10] The House Always Wins / Wild Card: Ace in the Hole */
    if ((story_bit == STORY_HOUSE_CHIP || story_bit == STORY_YESMAN_CHIP) && !s->quests[10].completed) {
        s->quests[10].stage = 100;
        s->quests[10].completed = 1;
        s->quests[10].objectives[0].status = 2;
        s->quests[10].objectives[1].status = 2;
        if (story_bit == STORY_HOUSE_CHIP) {
            snprintf(s->quests[10].objective, sizeof(s->quests[10].objective), "Securitron Mk II Army Upgraded!");
            s->player_stats.caps += 600;
            rpg_add_faction_rep(s, FNV_FAC_STRIP, 60, 0);
            engine_unlock_weapon(s, 0x00133058u, "LUCKY 38 LASER", "MICROFUSION CELL", 42, 20, 24, 52.0f, 0.26f, 16);
            show_quest_toast(s, "QUEST COMPLETED", "The House Always Wins");
        } else {
            snprintf(s->quests[10].title, sizeof(s->quests[10].title), "Wild Card: Ace in the Hole");
            snprintf(s->quests[10].objective, sizeof(s->quests[10].objective), "New Vegas is Independent!");
            s->player_stats.caps += 500;
            rpg_add_faction_rep(s, FNV_FAC_STRIP, 50, 0);
            engine_unlock_weapon(s, 0x00133058u, "LUCKY 38 LASER", "MICROFUSION CELL", 42, 20, 24, 52.0f, 0.26f, 16);
            show_quest_toast(s, "QUEST COMPLETED", "Wild Card: Ace in the Hole");
        }
        s->active_quest_idx = 11;
        if (newly_set) leveled |= fnv_award_xp(&s->player_stats, 600);
    }

    /* [11] For the Republic / Render Unto Caesar (Hoover Dam / The Fort) */
    if (story_bit == STORY_DAM_OR_FORT && !s->quests[11].completed) {
        s->quests[11].stage = 100;
        s->quests[11].completed = 1;
        s->quests[11].objectives[0].status = 2;
        s->quests[11].objectives[1].status = 2;
        snprintf(s->quests[11].objective, sizeof(s->quests[11].objective), "Mojave Faction Alliance Ready!");
        if (newly_set) {
            s->player_stats.caps += 350;
            leveled |= fnv_award_xp(&s->player_stats, 400);
            show_quest_toast(s, "QUEST COMPLETED", "For the Republic / Caesar");
        }
    }

    quest_sync_active(s);
    check_levelup_banner(s, leveled);
    if (newly_set) save_autosave(s);
}

void quest_on_named_kill(EngineState *s, const char *enemy_name) {
    int leveled = fnv_award_xp(&s->player_stats, 75);
    ZoneId z = s->current_zone;
    if ((int)z >= 0 && (int)z < MAX_ZONES) s->zone_kills[z]++;

    if (enemy_name && strstr(enemy_name, "GECKO") && s->active_hub_idx == 1 && !s->quests[1].completed) {
        quest_on_story_beat(s, STORY_BACK_SADDLE_DONE);
        return;
    }

    if (enemy_name && strstr(enemy_name, "JOE COBB")) {
        s->player_stats.owned_armor_mask |= (1u << 2); /* Powder Guard Armor (DT 6) */
        if (s->player_stats.equipped_armor == 0) s->player_stats.equipped_armor = 2;
    }

    if (enemy_name && strstr(enemy_name, "BENNY")) {
        s->story_mask |= STORY_BENNY_DEFEATED;
        quest_on_story_beat(s, STORY_GOT_CHIP);
        return;
    }

    if (z == ZONE_GOODSPRINGS) {
        rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 20, 0);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_POWDERGANGERS, 0, 28);
        if (!s->quests[2].completed && !s->quests[2].failed) {
            int gk = s->zone_kills[ZONE_GOODSPRINGS];
            if (gk < 3) {
                s->quests[2].stage = (uint16_t)(25 + gk * 25);
                snprintf(s->quests[2].objectives[4].text, sizeof(s->quests[2].objectives[4].text),
                         "Defeat Joe Cobb's Powder Gangers (%d/3)", gk);
            } else {
                s->quests[2].stage = 100;
                s->quests[2].completed = 1;
                s->quests[2].objectives[0].status = 2;
                s->quests[2].objectives[4].status = 2;
                snprintf(s->quests[2].objective, sizeof(s->quests[2].objective), "Goodsprings defended!");
                leveled |= fnv_award_xp(&s->player_stats, 250);
                s->player_stats.caps += 150;
                rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 35, 0);
                show_quest_toast(s, "QUEST COMPLETED", "Ghost Town Gunfight");
            }
        }
    } else if (z == ZONE_PRIMM) {
        rpg_add_faction_rep(s, FNV_FAC_NCR, 15, 0);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_POWDERGANGERS, 0, 20);
        if (!s->quests[4].completed) {
            int pk = s->zone_kills[ZONE_PRIMM];
            if (pk < 3) {
                s->quests[4].stage = (uint16_t)(10 + pk * 25);
                snprintf(s->quests[4].objectives[0].text, sizeof(s->quests[4].objectives[0].text),
                         "Clear escaped Convicts in Primm (%d/3)", pk);
            } else {
                s->quests[4].objectives[0].status = 2;
                s->quests[4].stage = 75;
                show_quest_toast(s, "OBJECTIVE COMPLETED", "Primm Convicts cleared — pick Sheriff!");
            }
        }
    } else if (z == ZONE_NOVAC) {
        rpg_add_faction_rep(s, FNV_FAC_NCR, 15, 0);
        if (s->active_hub_idx == 8 && !s->quests[6].completed) {
            quest_on_story_beat(s, STORY_REPCONN_LAUNCH);
            return;
        }
        if (!s->quests[5].completed && s->zone_kills[ZONE_NOVAC] >= 2) {
            quest_on_story_beat(s, STORY_BOONE_BERET);
        }
    } else if (z == ZONE_BOULDER_CITY) {
        rpg_add_faction_rep(s, FNV_FAC_NCR, 18, 0);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_KHANS, 0, 30);
        if (!s->quests[8].completed && s->zone_kills[ZONE_BOULDER_CITY] >= 2) {
            s->quests[8].stage = 100;
            s->quests[8].completed = 1;
            s->quests[8].objectives[0].status = 2;
            s->quests[8].objectives[1].status = 2;
            snprintf(s->quests[8].objective, sizeof(s->quests[8].objective), "Boulder City ruins secured!");
            leveled |= fnv_award_xp(&s->player_stats, 250);
            s->player_stats.caps += 150;
            show_quest_toast(s, "QUEST COMPLETED", "Boulder City Showdown");
            quest_on_story_beat(s, STORY_LEAD_STRIP);
        }
    } else {
        rpg_add_faction_rep(s, FNV_FAC_NCR, 10, 0);
    }

    quest_sync_active(s);
    check_levelup_banner(s, leveled);
}

void quest_on_enemy_killed(EngineState *s) {
    quest_on_named_kill(s, NULL);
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
