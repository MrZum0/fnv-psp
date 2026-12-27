#include "engine_types.h"
#include <stdio.h>
#include <string.h>

/*
 * Authentic Fallout: New Vegas Act I -> Act II Story & Mojave Side Quest Tracker (v0.8.0):
 *  [0] Ain't That a Kick in the Head  (Doc Mitchell's House + Vigor Tester -> Goodsprings)
 *  [1] They Went That-a-Way           (Goodsprings -> Primm -> Novac -> Boulder -> The Tops / Benny)
 *  [2] Ghost Town Gunfight            (Goodsprings Powder Gangers + Chet Militia Armor)
 *  [3] My Kind of Town                (Primm Convicts / Primm Slimm Sheriff)
 *  [4] Boulder City Showdown          (NCR vs Great Khans Standoff)
 *  [5] One for My Baby                (Novac: Craig Boone 1st Recon + Nightkin/Vipers)
 *  [6] That Lucky Old Sun             (Helios One Ridge: Fantastic Solar Calibration)
 *  [7] The House Always Wins / Wild Card (Act II: Lucky 38 Penthouse — Mr. House vs Yes Man!)
 */

void quest_sync_active(EngineState *s) {
    if (s->quest_count <= 0) return;
    if (s->active_quest_idx < 0 || s->active_quest_idx >= s->quest_count) {
        s->active_quest_idx = 0;
    }
    for (int i = 0; i < s->quest_count; i++) {
        s->quests[i].active = (i == s->active_quest_idx) ? 1 : 0;
    }
    s->quest = s->quests[s->active_quest_idx];
}

static void init_q(FnvQuestState *q, uint32_t form_id, const char *title,
                   const char *obj, uint16_t stage, uint16_t total, int active) {
    memset(q, 0, sizeof(*q));
    q->form_id = form_id;
    snprintf(q->title, sizeof(q->title), "%.39s", title);
    snprintf(q->objective, sizeof(q->objective), "%.47s", obj);
    q->stage = stage;
    q->total_stages = total;
    q->active = (uint8_t)active;
}

void quest_init_defaults(EngineState *s) {
    s->quest_count = 8;
    s->active_quest_idx = 0;
    init_q(&s->quests[0], 0x0010A21Cu, "Ain't That a Kick in the Head", "Talk to Doc Mitchell, then exit",    10, 2, 1);
    init_q(&s->quests[1], 0x0010D55Eu, "They Went That-a-Way",          "Ask Victor in Goodsprings",          10, 5, 0);
    init_q(&s->quests[2], 0x00104C1Cu, "Ghost Town Gunfight",           "Clear Powder Gangers (0/3)",         10, 3, 0);
    init_q(&s->quests[3], 0x0010E196u, "My Kind of Town",               "Free Primm or fix Primm Slimm",      10, 2, 0);
    init_q(&s->quests[4], 0x000F2237u, "Boulder City Showdown",         "Resolve Khan standoff in Boulder",   10, 2, 0);
    init_q(&s->quests[5], 0x000F0C24u, "One for My Baby",               "Help Craig Boone in Novac",          10, 2, 0);
    init_q(&s->quests[6], 0x000E78C3u, "That Lucky Old Sun",            "Calibrate Helios One solar array",   10, 2, 0);
    init_q(&s->quests[7], 0x0012A032u, "The House Always Wins",         "Take Platinum Chip to Lucky 38",     10, 2, 0);
    quest_sync_active(s);
}

int quest_target_zone(const EngineState *s) {
    if (s->active_quest_idx == 0 || s->active_quest_idx == 2) return (int)ZONE_GOODSPRINGS;
    if (s->active_quest_idx == 3) return (int)ZONE_PRIMM;
    if (s->active_quest_idx == 4) return (int)ZONE_BOULDER_CITY;
    if (s->active_quest_idx == 5 || s->active_quest_idx == 6) return (int)ZONE_NOVAC;
    if (s->active_quest_idx == 7) return (int)ZONE_STRIP;
    if (s->active_quest_idx == 1) {
        if (s->story_mask & STORY_LEAD_STRIP)   return (int)ZONE_STRIP;
        if (s->story_mask & STORY_LEAD_BOULDER) return (int)ZONE_BOULDER_CITY;
        if (s->story_mask & STORY_LEAD_NOVAC)   return (int)ZONE_NOVAC;
        if (s->story_mask & STORY_LEAD_PRIMM)   return (int)ZONE_PRIMM;
        return (int)ZONE_GOODSPRINGS;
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

    if (story_bit == STORY_TALKED_DOC && s->quest_count >= 1 && !s->quests[0].completed) {
        s->quests[0].stage = 50;
        snprintf(s->quests[0].objective, sizeof(s->quests[0].objective), "Exit front door to Goodsprings");
        if (newly_set) leveled |= fnv_award_xp(&s->player_stats, 40);
    }

    if (story_bit == STORY_DOC_SPECIALTY && newly_set) {
        s->player_stats.guns_skill = (uint8_t)(s->player_stats.guns_skill + 6);
        s->player_stats.speech_skill = (uint8_t)(s->player_stats.speech_skill + 6);
        leveled |= fnv_award_xp(&s->player_stats, 35);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "VIGOR TESTER: +6 GUNS +6 SPEECH!");
        s->vats.banner_timer = 1.8f;
    }

    if (story_bit == STORY_GOODSPRINGS_ARMOR && newly_set) {
        s->player_stats.owned_armor_mask |= (1u << 1); /* Leather Armor (DT 6) */
        if (s->player_stats.equipped_armor == 0) s->player_stats.equipped_armor = 1;
        leveled |= fnv_award_xp(&s->player_stats, 60);
        rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 20, 0);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LEATHER ARMOR EQUIPPED (DT %d)!",
                 (int)fnv_calc_effective_dt(&s->player_stats));
        s->vats.banner_timer = 1.8f;
    }

    if (story_bit == STORY_LEFT_DOC && s->quest_count >= 2 && !s->quests[0].completed) {
        s->quests[0].stage = 100;
        s->quests[0].completed = 1;
        snprintf(s->quests[0].objective, sizeof(s->quests[0].objective), "Welcome to the Mojave!");
        s->active_quest_idx = 1;
        if (newly_set) leveled |= fnv_award_xp(&s->player_stats, 100);
    }

    if (story_bit == STORY_LEAD_PRIMM && s->quest_count >= 2 && !s->quests[1].completed) {
        if (s->quests[1].stage < 25) {
            s->quests[1].stage = 25;
            snprintf(s->quests[1].objective, sizeof(s->quests[1].objective), "Walk/travel South to Primm");
            if (newly_set) leveled |= fnv_award_xp(&s->player_stats, 75);
        }
    }

    if (story_bit == STORY_LEAD_NOVAC && s->quest_count >= 2 && !s->quests[1].completed) {
        if (s->quests[1].stage < 45) {
            s->quests[1].stage = 45;
            snprintf(s->quests[1].objective, sizeof(s->quests[1].objective), "Ask Manny Vargas in Novac");
            if (newly_set) leveled |= fnv_award_xp(&s->player_stats, 100);
        }
    }

    if (story_bit == STORY_LEAD_BOULDER && s->quest_count >= 2 && !s->quests[1].completed) {
        if (s->quests[1].stage < 65) {
            s->quests[1].stage = 65;
            snprintf(s->quests[1].objective, sizeof(s->quests[1].objective), "Find Jessup in Boulder City");
            if (newly_set) leveled |= fnv_award_xp(&s->player_stats, 125);
        }
    }

    if (story_bit == STORY_LEAD_STRIP && s->quest_count >= 2 && !s->quests[1].completed) {
        if (s->quests[1].stage < 85) {
            s->quests[1].stage = 85;
            snprintf(s->quests[1].objective, sizeof(s->quests[1].objective), "Confront Benny in The Tops");
            if (newly_set) leveled |= fnv_award_xp(&s->player_stats, 150);
        }
    }

    if (story_bit == STORY_PRIMM_SHERIFF && s->quest_count >= 4 && !s->quests[3].completed) {
        s->quests[3].stage = 100;
        s->quests[3].completed = 1;
        snprintf(s->quests[3].objective, sizeof(s->quests[3].objective), "Primm Slimm is Sheriff!");
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 200);
            s->player_stats.caps += 120;
            rpg_add_faction_rep(s, FNV_FAC_NCR, 25, 0);
        }
    }

    if (story_bit == STORY_BOULDER_TRUCE && s->quest_count >= 5 && !s->quests[4].completed) {
        s->quests[4].stage = 100;
        s->quests[4].completed = 1;
        snprintf(s->quests[4].objective, sizeof(s->quests[4].objective), "Peaceful NCR/Khan Truce!");
        for (int i = 0; i < s->enemy_count; i++) {
            if (strstr(s->enemies[i].name, "KHAN")) s->enemies[i].is_hostile = 0;
        }
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 250);
            s->player_stats.caps += 150;
            rpg_add_faction_rep(s, FNV_FAC_NCR, 30, 0);
            fnv_faction_add_rep(&s->player_stats, FNV_FAC_KHANS, 35, 0);
        }
    }

    if (story_bit == STORY_BOONE_BERET && s->quest_count >= 6 && !s->quests[5].completed) {
        s->quests[5].stage = 100;
        s->quests[5].completed = 1;
        snprintf(s->quests[5].objective, sizeof(s->quests[5].objective), "1st Recon Beret earned!");
        if (newly_set) {
            if (s->player_stats.special[1] < 10) s->player_stats.special[1]++;
            s->player_stats.owned_helm_mask |= (1u << 2); /* 1st Recon Red Beret */
            s->player_stats.equipped_helm = 2;
            s->weapon.crit_bonus_pct += 5;
            leveled |= fnv_award_xp(&s->player_stats, 220);
            rpg_add_faction_rep(s, FNV_FAC_NCR, 25, 0);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "1ST RECON BERET EQUIPPED (+1 PER +5%% CRIT)!");
            s->vats.banner_timer = 2.0f;
        }
    }

    if (story_bit == STORY_HELIOS_POWER && s->quest_count >= 7 && !s->quests[6].completed) {
        s->quests[6].stage = 100;
        s->quests[6].completed = 1;
        snprintf(s->quests[6].objective, sizeof(s->quests[6].objective), "Helios One grid online!");
        if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 240);
            s->player_stats.caps += 180;
            rpg_add_faction_rep(s, FNV_FAC_NCR, 30, 0);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "HELIOS ONE POWER RESTORED! +180C");
            s->vats.banner_timer = 2.0f;
        }
    }

    if (story_bit == STORY_GOT_CHIP && s->quest_count >= 2 && !s->quests[1].completed) {
        s->quests[1].stage = 100;
        s->quests[1].completed = 1;
        snprintf(s->quests[1].objective, sizeof(s->quests[1].objective), "Platinum Chip recovered!");
        grant_platinum_chip_rewards(s);
        if (s->quest_count >= 8) {
            s->active_quest_idx = 7; /* Automatically transition into Act II: Lucky 38! */
            snprintf(s->quests[7].objective, sizeof(s->quests[7].objective), "Enter Lucky 38: Mr. House / Yes Man");
        }
        if (newly_set) leveled |= fnv_award_xp(&s->player_stats, 500);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "PLATINUM CHIP RECOVERED -> LUCKY 38!");
        s->vats.banner_timer = 2.4f;
    }

    if ((story_bit == STORY_HOUSE_CHIP || story_bit == STORY_YESMAN_CHIP) &&
        s->quest_count >= 8 && !s->quests[7].completed) {
        s->quests[7].stage = 100;
        s->quests[7].completed = 1;
        if (story_bit == STORY_HOUSE_CHIP) {
            snprintf(s->quests[7].objective, sizeof(s->quests[7].objective), "Securitron Mk II Army Upgraded!");
            s->player_stats.caps += 600;
            rpg_add_faction_rep(s, FNV_FAC_STRIP, 60, 0);
            engine_unlock_weapon(s, 0x00133058u, "LUCKY 38 LASER", "5.56MM ROUNDS", 42, 20, 24, 52.0f, 0.26f, 16);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ACT II: MR. HOUSE MK II + 600 CAPS!");
        } else {
            snprintf(s->quests[7].title, sizeof(s->quests[7].title), "Wild Card: Ace in the Hole");
            snprintf(s->quests[7].objective, sizeof(s->quests[7].objective), "New Vegas is Independent!");
            s->player_stats.caps += 500;
            rpg_add_faction_rep(s, FNV_FAC_STRIP, 50, 0);
            engine_unlock_weapon(s, 0x00133058u, "LUCKY 38 LASER", "5.56MM ROUNDS", 42, 20, 24, 52.0f, 0.26f, 16);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ACT II: INDEPENDENT NEW VEGAS!");
        }
        s->vats.banner_timer = 2.6f;
        if (newly_set) leveled |= fnv_award_xp(&s->player_stats, 600);
    }

    quest_sync_active(s);
    check_levelup_banner(s, leveled);
    if (newly_set) save_autosave(s);
}

void quest_on_named_kill(EngineState *s, const char *enemy_name) {
    int leveled = fnv_award_xp(&s->player_stats, 75);
    ZoneId z = s->current_zone;
    if ((int)z >= 0 && (int)z < MAX_ZONES) s->zone_kills[z]++;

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
        if (s->quest_count >= 3 && !s->quests[2].completed) {
            int gk = s->zone_kills[ZONE_GOODSPRINGS];
            if (gk < 3) {
                s->quests[2].stage = (uint16_t)(10 + gk * 25);
                snprintf(s->quests[2].objective, sizeof(s->quests[2].objective), "Clear Powder Gangers (%d/3)", gk);
            } else {
                s->quests[2].stage = 100;
                s->quests[2].completed = 1;
                snprintf(s->quests[2].objective, sizeof(s->quests[2].objective), "Goodsprings secured!");
                leveled |= fnv_award_xp(&s->player_stats, 250);
                s->player_stats.caps += 150;
                rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 35, 0);
            }
        }
    } else if (z == ZONE_PRIMM) {
        rpg_add_faction_rep(s, FNV_FAC_NCR, 15, 0);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_POWDERGANGERS, 0, 20);
        if (s->quest_count >= 4 && !s->quests[3].completed) {
            int pk = s->zone_kills[ZONE_PRIMM];
            if (pk < 3) {
                s->quests[3].stage = (uint16_t)(10 + pk * 25);
                snprintf(s->quests[3].objective, sizeof(s->quests[3].objective), "Clear Primm Convicts (%d/3)", pk);
            } else {
                s->quests[3].stage = 100;
                s->quests[3].completed = 1;
                snprintf(s->quests[3].objective, sizeof(s->quests[3].objective), "Primm cleared of Convicts!");
                leveled |= fnv_award_xp(&s->player_stats, 200);
                s->player_stats.caps += 120;
                rpg_add_faction_rep(s, FNV_FAC_NCR, 25, 0);
            }
        }
    } else if (z == ZONE_NOVAC) {
        rpg_add_faction_rep(s, FNV_FAC_NCR, 15, 0);
        if (s->quest_count >= 6 && !s->quests[5].completed && s->zone_kills[ZONE_NOVAC] >= 2) {
            quest_on_story_beat(s, STORY_BOONE_BERET);
        }
    } else if (z == ZONE_BOULDER_CITY) {
        rpg_add_faction_rep(s, FNV_FAC_NCR, 18, 0);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_KHANS, 0, 30);
        if (s->quest_count >= 5 && !s->quests[4].completed && s->zone_kills[ZONE_BOULDER_CITY] >= 2) {
            s->quests[4].stage = 100;
            s->quests[4].completed = 1;
            snprintf(s->quests[4].objective, sizeof(s->quests[4].objective), "Boulder City ruins secured!");
            leveled |= fnv_award_xp(&s->player_stats, 250);
            s->player_stats.caps += 150;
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
