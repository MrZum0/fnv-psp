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
    s->quest_count = 32;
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
    q_add_obj(&s->quests[2], "Ask Easy Pete for Dynamite (Explosives)", 1, 1);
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

    /* [5] One for My Baby (Hub 7: Novac — Authentic Detective Investigation!) */
    init_q(&s->quests[5], 0x000F0C24u, "One for My Baby",
           "1st Recon sniper Craig Boone seeks proof of who sold his wife Carla.", 7, 10, 3, 0);
    q_add_obj(&s->quests[5], "Speak with Craig Boone in Novac", 1, 0);
    q_add_obj(&s->quests[5], "Search Jeannie May's Safe (Bill of Sale)", 1, 0);
    q_add_obj(&s->quests[5], "Present proof to Boone / earn 1st Recon Beret", 1, 0);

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
           "Meet Caesar at The Fort & decide the Securitron Vault or report to Hoover Dam.", 20, 10, 3, 0);
    q_add_obj(&s->quests[11], "Meet Caesar at The Fort or Ranger Grant at Dam", 1, 0);
    q_add_obj(&s->quests[11], "Decide Securitron Vault (Upgrade OR Destroy)", 1, 0);
    q_add_obj(&s->quests[11], "Seal your Act II Mojave Faction Alliance", 1, 0);

    /* === v0.14.0 Flagship Mojave Side Quests, Vaults & Companion Quests ([12..25]) === */

    /* [12] Volare! (Hub 26: Nellis AFB — Boomers) */
    init_q(&s->quests[12], 0x000E5B69u, "Volare!",
           "Survive the artillery barrage and earn the Boomers' trust at Nellis AFB.", 26, 10, 2, 0);
    q_add_obj(&s->quests[12], "Speak with Mother Pearl at Nellis AFB", 1, 0);
    q_add_obj(&s->quests[12], "Raise the B-29 bomber from Lake Mead", 1, 0);

    /* [13] Still in the Dark (Hub 24: Hidden Valley — Brotherhood of Steel) */
    init_q(&s->quests[13], 0x000E2C6Fu, "Still in the Dark",
           "Brotherhood of Steel Elder McNamara needs Mojave recon & Power Armor training.", 24, 10, 2, 0);
    q_add_obj(&s->quests[13], "Speak with Elder McNamara in Hidden Valley", 1, 0);
    q_add_obj(&s->quests[13], "Assist the BoS bunker (Power Armor unlock)", 1, 0);

    /* [14] Beyond the Beef (Hub 14: New Vegas Strip — Ultra-Luxe) */
    init_q(&s->quests[14], 0x0010D4F4u, "Beyond the Beef",
           "Heck Gunderson's son Ted vanished inside the Ultra-Luxe White Glove Society.", 14, 10, 2, 0);
    q_add_obj(&s->quests[14], "Investigate the White Glove Society on Strip", 1, 0);
    q_add_obj(&s->quests[14], "Rescue Ted Gunderson / expose Mortimer", 1, 0);

    /* [15] G.I. Blues (Hub 13: Freeside — The King) */
    init_q(&s->quests[15], 0x00110A7Au, "G.I. Blues",
           "The King wants to resolve rising tensions between Freeside locals and NCR.", 13, 10, 2, 0);
    q_add_obj(&s->quests[15], "Talk to The King at the School of Impersonation", 1, 0);
    q_add_obj(&s->quests[15], "Broker NCR relief & peace in Freeside", 1, 0);

    /* [16] Three-Card Bounty (Hub 25: Camp McCarran — Colonel Hsu) */
    init_q(&s->quests[16], 0x000E5758u, "Three-Card Bounty",
           "Major Dhatri & Col. Hsu posted bounties on three Fiend warlords.", 25, 10, 3, 0);
    q_add_obj(&s->quests[16], "Eliminate Driver Nephi near McCarran", 1, 0);
    q_add_obj(&s->quests[16], "Eliminate Violet near El Dorado", 1, 0);
    q_add_obj(&s->quests[16], "Eliminate Cook-Cook near McCarran", 1, 0);

    /* [17] Oh My Papa (Hub 27: Red Rock Canyon & Jacobstown) */
    init_q(&s->quests[17], 0x0010E288u, "Oh My Papa",
           "Papa Khan is debating whether the Great Khans should ally with Caesar's Legion.", 27, 10, 2, 0);
    q_add_obj(&s->quests[17], "Meet Papa Khan at Red Rock Canyon", 1, 0);
    q_add_obj(&s->quests[17], "Convince Papa Khan to break Legion ties", 1, 0);

    /* [18] The Legend of the Star (Hub 12: Gun Runners / Sunset HQ) */
    init_q(&s->quests[18], 0x0012113Bu, "The Legend of the Star",
           "Search crates & Sunset bottles for Star Bottle Caps to claim Festus's prize!", 12, 10, 2, 0);
    q_add_obj(&s->quests[18], "Collect Sunset Star Bottle Caps (0/5)", 1, 0);
    q_add_obj(&s->quests[18], "Claim the Pew Pew laser pistol treasure", 0, 0);

    /* [19] Vault 3: Motor-Runner (Hub 25: Fiend Territory) */
    init_q(&s->quests[19], 0x000EE6B3u, "Vault 3: Motor-Runner",
           "Fiend leader Motor-Runner turned Vault 3 into a raider fortress west of Vegas.", 25, 10, 2, 0);
    q_add_obj(&s->quests[19], "Accept Vault 3 contract from Colonel Hsu", 1, 0);
    q_add_obj(&s->quests[19], "Defeat Motor-Runner in Vault 3 territory", 1, 0);

    /* [20] Vault 11: Sacrificial Chamber (Hub 10: El Dorado) */
    init_q(&s->quests[20], 0x0012056Eu, "Vault 11: Sacrifice",
           "Uncover the chilling Vault-Tec experiment buried beneath Vault 11.", 10, 10, 2, 0);
    q_add_obj(&s->quests[20], "Reach El Dorado / Vault 11 entrance", 1, 0);
    q_add_obj(&s->quests[20], "Discover Vault 11's secret mainframe logs", 1, 0);

    /* [21] Vault 19: Powder Gangers (Hub 15: Sloan / Quarry Rd) */
    init_q(&s->quests[21], 0x001132ACu, "Vault 19: Red vs Blue",
           "Escaped Powder Gangers split into two paranoid factions inside Vault 19.", 15, 10, 2, 0);
    q_add_obj(&s->quests[21], "Investigate Vault 19 near Sloan", 1, 0);
    q_add_obj(&s->quests[21], "Resolve the sulfur cave standoff", 1, 0);

    /* [22] Vault 22: There Stands the Grass (Hub 27: Jacobstown) */
    init_q(&s->quests[22], 0x000EE688u, "Vault 22: Green Menace",
           "Mutant flora overran Vault 22 near Jacobstown. Recover Dr. Keely's data.", 27, 10, 2, 0);
    q_add_obj(&s->quests[22], "Speak with Marcus near Jacobstown / Vault 22", 1, 0);
    q_add_obj(&s->quests[22], "Purge Vault 22 spore infestation", 1, 0);

    /* [23] Vault 34: All-American Armory (Hub 26: Nellis Sector) */
    init_q(&s->quests[23], 0x0012056Fu, "Vault 34: Armory",
           "Irradiated Vault 34 holds the legendary All-American Marksman Carbine.", 26, 10, 2, 0);
    q_add_obj(&s->quests[23], "Vent Vault 34 reactor (Science / Pearl)", 1, 0);
    q_add_obj(&s->quests[23], "Recover the All-American Rifle", 1, 0);

    /* [24] ED-E My Love (Hub 4: Primm) */
    init_q(&s->quests[24], 0x00125B41u, "ED-E My Love",
           "Repair Johnson Nash's broken Enclave Eyebot ED-E in Primm and unlock its logs.", 4, 10, 2, 0);
    q_add_obj(&s->quests[24], "Repair & recruit ED-E in Primm", 1, 0);
    q_add_obj(&s->quests[24], "Upgrade ED-E via Companion Wheel Loyalty", 1, 0);

    /* [25] I Forgot to Remember to Forget (Hub 7: Novac) */
    init_q(&s->quests[25], 0x0010A4AFu, "Remember to Forget",
           "Help Craig Boone confront Bitter Springs & Legion forces to earn his loyalty.", 7, 10, 2, 0);
    q_add_obj(&s->quests[25], "Recruit Craig Boone in Novac", 1, 0);
    q_add_obj(&s->quests[25], "Complete Boone's loyalty quest via Wheel", 1, 0);

    /* === v0.16.0 Act III Hoover Dam Finale + All 5 Major DLC Campaigns ([26..31]) === */

    /* [26] Eureka! / Second Battle of Hoover Dam (Hub 20: Hoover Dam) */
    init_q(&s->quests[26], 0x00136167u, "Second Battle of Hoover Dam",
           "The battle for New Vegas begins! Confront Legate Lanius & decide the Mojave's fate!", 20, 10, 2, 0);
    q_add_obj(&s->quests[26], "March on Hoover Dam & face Legate Lanius", 1, 0);
    q_add_obj(&s->quests[26], "Claim New Vegas (NCR/Legion/House/Yes Man)", 1, 0);

    /* [27] Dead Money: Heist of the Centuries (Sierra Madre) */
    init_q(&s->quests[27], 0x01001010u, "Dead Money: Sierra Madre",
           "Disable the Bomb Collar radio speaker, survive the Toxic Cloud & breach the Vault!", 0, 10, 3, 0);
    q_add_obj(&s->quests[27], "Disable Sierra Madre Bomb Collar Speaker", 1, 0);
    q_add_obj(&s->quests[27], "Eliminate Ghost People in Villa Piazza", 1, 0);
    q_add_obj(&s->quests[27], "Breach Sierra Madre Vault (37 Gold Bars)", 1, 0);

    /* [28] Honest Hearts: Chaos in Zion (Zion Canyon) */
    init_q(&s->quests[28], 0x02001010u, "Honest Hearts: Zion Canyon",
           "Aid Joshua Graham & the Sorrows against the White Legs amidst Zion canyon storms.", 0, 10, 2, 0);
    q_add_obj(&s->quests[28], "Speak with Joshua Graham in Sorrows Camp", 1, 0);
    q_add_obj(&s->quests[28], "Defeat White Legs & claim Survivalist Rifle", 1, 0);

    /* [29] Old World Blues: Think Tank (Big MT) */
    init_q(&s->quests[29], 0x03001010u, "Old World Blues: Big MT",
           "Activate the Sink AIs, confront Dr. Mobius's X-42 Robo-Scorpion & recover your brain!", 0, 10, 2, 0);
    q_add_obj(&s->quests[29], "Speak with Dr. Klein at The Think Tank", 1, 0);
    q_add_obj(&s->quests[29], "Defeat X-42 Robo-Scorpion & earn Stealth Suit", 1, 0);

    /* [30] Lonesome Road: The Divide (Hopeville) */
    init_q(&s->quests[30], 0x04001010u, "Lonesome Road: The Divide",
           "Detonate Divide nuclear warheads with the Laser Detonator & confront Ulysses!", 0, 10, 2, 0);
    q_add_obj(&s->quests[30], "Detonate Divide Warhead (Laser Detonator)", 1, 0);
    q_add_obj(&s->quests[30], "Confront Ulysses at Hopeville Silo", 1, 0);

    /* [31] Gun Runners' Arsenal: GRA Challenges (Hub 12: Gun Runners) */
    init_q(&s->quests[31], 0x05001010u, "GRA: Arsenal Challenges",
           "Complete 1-Star, 2-Star & 3-Star Gun Runners' Arsenal Mojave combat challenges!", 12, 10, 3, 0);
    q_add_obj(&s->quests[31], "1-Star: Eliminate 5 Mojave hostiles", 1, 0);
    q_add_obj(&s->quests[31], "2-Star: Slay a Deathclaw/Super Mutant/Boss", 1, 0);
    q_add_obj(&s->quests[31], "3-Star: Complete a DLC or Hoover Dam", 1, 0);

    quest_sync_active(s);
}

void quest_hydrate_log_entry(EngineState *s, uint32_t form_id, uint16_t is_obj, const char *text) {
    if (!s || !text || !text[0] || form_id == 0) return;
    size_t tlen = strlen(text);
    if (tlen < 8) return;
    for (int i = 0; i < s->quest_count; i++) {
        if (s->quests[i].form_id == form_id) {
            if (!is_obj && tlen >= 12) {
                snprintf(s->quests[i].journal_note, sizeof(s->quests[i].journal_note), "%.67s", text);
            } else if (is_obj && s->quests[i].obj_count > 0 && !s->quests[i].completed) {
                snprintf(s->quests[i].objectives[0].text, sizeof(s->quests[i].objectives[0].text), "%.43s", text);
                refresh_quest_headline(&s->quests[i]);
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


static void complete_side_q(EngineState *s, int qi, const char *summary, int xp, int caps, int *leveled) {
    if (qi < 0 || qi >= s->quest_count || s->quests[qi].completed) return;
    s->quests[qi].stage = 100;
    s->quests[qi].completed = 1;
    for (int k = 0; k < s->quests[qi].obj_count; k++) s->quests[qi].objectives[k].status = 2;
    snprintf(s->quests[qi].objective, sizeof(s->quests[qi].objective), "%.47s", summary);
    *leveled |= fnv_award_xp(&s->player_stats, xp);
    s->player_stats.caps += caps;
    show_quest_toast(s, "QUEST COMPLETED", s->quests[qi].title);
}

void quest_on_story2_beat(EngineState *s, uint32_t story2_bit) {
    if (!s || story2_bit == 0) return;
    int newly_set = ((s->story_mask2 & story2_bit) == 0);
    s->story_mask2 |= story2_bit;
    int leveled = 0;

    if (story2_bit == STORY2_VOLARE_DONE && newly_set) {
        complete_side_q(s, 12, "B-29 Raised! Boomers allied!", 450, 300, &leveled);
        rpg_add_faction_rep(s, FNV_FAC_BOOMERS, 60, 0);
        engine_unlock_weapon(s, 0x000E7657u, "THUMP-THUMP", "FRAG GRENADE", 68, 26, 1, 44.0f, 0.90f, 14);
    }
    if (story2_bit == STORY2_STILL_DARK_DONE && newly_set) {
        complete_side_q(s, 13, "BoS Power Armor unlocked!", 450, 250, &leveled);
        s->player_stats.owned_armor_mask |= (1u << 7); /* T-45d / BoS Power Armor! */
        s->player_stats.equipped_armor = 7;
        engine_unlock_weapon(s, 0x00004338u, "TRI-BEAM LASER", "MICROFUSION CELL", 52, 22, 24, 52.0f, 0.34f, 18);
    }
    if (story2_bit == STORY2_BEYOND_BEEF_DONE && newly_set) {
        complete_side_q(s, 14, "Ted Gunderson rescued from Ultra-Luxe!", 380, 350, &leveled);
        rpg_add_faction_rep(s, FNV_FAC_STRIP, 35, 0);
    }
    if (story2_bit == STORY2_GI_BLUES_DONE && newly_set) {
        complete_side_q(s, 15, "Freeside & NCR peace brokered!", 350, 250, &leveled);
        rpg_add_faction_rep(s, FNV_FAC_NCR, 25, 0);
        rpg_add_faction_rep(s, FNV_FAC_STRIP, 25, 0);
    }
    if ((story2_bit & (STORY2_BOUNTY_NEPHI | STORY2_BOUNTY_VIOLET | STORY2_BOUNTY_COOK)) != 0) {
        if (s->story_mask2 & STORY2_BOUNTY_NEPHI)  s->quests[16].objectives[0].status = 2;
        if (s->story_mask2 & STORY2_BOUNTY_VIOLET) s->quests[16].objectives[1].status = 2;
        if (s->story_mask2 & STORY2_BOUNTY_COOK)   s->quests[16].objectives[2].status = 2;
        uint32_t all3 = STORY2_BOUNTY_NEPHI | STORY2_BOUNTY_VIOLET | STORY2_BOUNTY_COOK;
        if ((s->story_mask2 & all3) == all3 && !s->quests[16].completed) {
            complete_side_q(s, 16, "All 3 Fiend leaders eliminated!", 500, 450, &leveled);
            rpg_add_faction_rep(s, FNV_FAC_NCR, 40, 0);
        } else if (newly_set) {
            leveled |= fnv_award_xp(&s->player_stats, 120);
            s->player_stats.caps += 100;
            show_quest_toast(s, "BOUNTY CLAIMED", "Three-Card Bounty (+100 Caps)");
        }
    }
    if (story2_bit == STORY2_OH_MY_PAPA_DONE && newly_set) {
        complete_side_q(s, 17, "Great Khans broke ties with Legion!", 400, 250, &leveled);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_KHANS, 50, 0);
    }
    if (story2_bit == STORY2_LEGEND_STAR_DONE && newly_set) {
        complete_side_q(s, 18, "Pew Pew Laser Pistol claimed!", 420, 400, &leveled);
        engine_unlock_weapon(s, 0x00103B1Du, "PEW PEW (LASER)", "MICROFUSION CELL", 64, 18, 2, 46.0f, 0.35f, 35);
    }
    if (story2_bit == STORY2_VAULT3_DONE && newly_set) {
        complete_side_q(s, 19, "Motor-Runner defeated in Vault 3!", 380, 300, &leveled);
        rpg_add_faction_rep(s, FNV_FAC_NCR, 30, 0);
    }
    if (story2_bit == STORY2_VAULT11_DONE && newly_set) {
        complete_side_q(s, 20, "Vault 11 mainframe mystery solved!", 350, 220, &leveled);
    }
    if (story2_bit == STORY2_VAULT19_DONE && newly_set) {
        complete_side_q(s, 21, "Vault 19 Powder Gangers pacified!", 340, 240, &leveled);
    }
    if (story2_bit == STORY2_VAULT22_DONE && newly_set) {
        complete_side_q(s, 22, "Vault 22 spore data recovered!", 380, 280, &leveled);
    }
    if (story2_bit == STORY2_VAULT34_DONE && newly_set) {
        complete_side_q(s, 23, "All-American Carbine recovered!", 450, 320, &leveled);
        engine_unlock_weapon(s, 0x00106FEB, "ALL-AMERICAN", "5.56MM ROUNDS", 34, 16, 24, 58.0f, 0.18f, 18);
    }
    if (story2_bit == STORY2_COMP_EDE_Q && newly_set) {
        complete_side_q(s, 24, "ED-E Enclave armor & laser upgraded!", 350, 150, &leveled);
    }
    if (story2_bit == STORY2_COMP_BOONE_Q && newly_set) {
        complete_side_q(s, 25, "Boone found peace at Bitter Springs!", 380, 200, &leveled);
    }

    quest_sync_active(s);
    check_levelup_banner(s, leveled);
    if (newly_set) save_autosave(s);
}


void ending_open(EngineState *s, uint8_t faction) {
    if (!s) return;
    EndingSlideState *e = &s->ending_ui;
    memset(e, 0, sizeof(*e));
    e->active = 1;
    e->slide_idx = 0;
    e->faction = (faction >= 1 && faction <= 4) ? faction : 4;
    s->ending_faction = e->faction;
    media_open_cutscene(s, "fnvoutro");

    /* Slide 0: War Never Changes + Chosen Mojave Faction */
    snprintf(e->titles[0], sizeof(e->titles[0]), "WAR. WAR NEVER CHANGES.");
    if (e->faction == 1) {
        snprintf(e->bodies[0], sizeof(e->bodies[0]),
                 "The New California Republic held Hoover Dam. Under the Two-Headed Bear, the Mojave entered a new era of law and expansion.");
    } else if (e->faction == 2) {
        snprintf(e->bodies[0], sizeof(e->bodies[0]),
                 "Caesar's Legion swept across Hoover Dam. The Bull claimed New Vegas as its new Rome, remaking the Mojave in iron discipline.");
    } else if (e->faction == 3) {
        snprintf(e->bodies[0], sizeof(e->bodies[0]),
                 "Mr. House's Securitron Mk II army secured Hoover Dam. High-tech autocracy rebuilt the Strip into humanity's launchpad to the stars.");
    } else {
        snprintf(e->bodies[0], sizeof(e->bodies[0]),
                 "With Yes Man and the Securitrons at your command, New Vegas stood fiercely independent - no gods, no masters over the Mojave.");
    }

    /* Slide 1: Goodsprings & Karma Epilogue */
    snprintf(e->titles[1], sizeof(e->titles[1]), "GOODSPRINGS & THE COURIER");
    if (s->player_stats.karma >= 200) {
        snprintf(e->bodies[1], sizeof(e->bodies[1]),
                 "Remembered as a Mojave legend of good karma (%d), the Courier's defense of Goodsprings made the quiet town prosper for decades.",
                 (int)s->player_stats.karma);
    } else if (s->player_stats.karma <= -200) {
        snprintf(e->bodies[1], sizeof(e->bodies[1]),
                 "Feared across every highway (%d Karma), the Courier left a trail of broken gangs and whispered warnings from Primm to the Strip.",
                 (int)s->player_stats.karma);
    } else {
        snprintf(e->bodies[1], sizeof(e->bodies[1]),
                 "Doc Mitchell's patient walked out of a shallow grave and reshaped the Mojave Wasteland on their own neutral terms.");
    }

    /* Slide 2: Mojave Factions, Nipton, Novac & Securitron Vault Epilogue */
    snprintf(e->titles[2], sizeof(e->titles[2]), "THE MOJAVE FACTIONS & VAULT");
    if (s->securitron_vault_state == 1) {
        snprintf(e->bodies[2], sizeof(e->bodies[2]),
                 "Upgrading the Fort's Securitron Mk II army reshaped the Mojave.%s%s",
                 (s->story_mask4 & STORY4_JEANNIE_EXPOSED) ? " Boone found justice in Novac." : "",
                 (s->story_mask4 & STORY4_NIPTON_VULPES_SLAIN) ? " Vulpes Inculta fell at Nipton." : " Word of Nipton spread across the wasteland.");
    } else if (s->securitron_vault_state == 2) {
        snprintf(e->bodies[2], sizeof(e->bodies[2]),
                 "With Mr. House's Fort Securitron Vault reduced to rubble, Caesar's banners dominated the eastern Colorado.%s",
                 (s->story_mask4 & STORY4_JEANNIE_EXPOSED) ? " In Novac, Jeannie May's betrayal was exposed." : "");
    } else {
        snprintf(e->bodies[2], sizeof(e->bodies[2]),
                 "From Nellis Air Force Base and Hidden Valley's Brotherhood bunker to Freeside, Nipton and Novac, every Mojave faction remembered your choices.");
    }

    /* Slide 3: Companions Epilogue */
    snprintf(e->titles[3], sizeof(e->titles[3]), "COMPANIONS OF THE ROAD");
    int loyal_cnt = 0;
    for (int ci = 0; ci < MAX_COMPANIONS; ci++) if (s->companions[ci].loyalty_stage >= 2) loyal_cnt++;
    snprintf(e->bodies[3], sizeof(e->bodies[3]),
             loyal_cnt > 0
             ? "Boone, ED-E, Veronica, Cass, Arcade, Raul, Lily and Rex forged lasting legacies (%d loyalty quests fulfilled) beside Courier Six."
             : "Through gunfire and desert nights, the allies met along I-15 and US-95 remembered the Courier who changed their fates.",
             loyal_cnt);

    /* Slide 4: 5-DLC Epilogue (Dynamic per Elijah / Zion / Mobius / Divide Missile Choices!) */
    snprintf(e->titles[4], sizeof(e->titles[4]), "BEYOND THE MOJAVE (5 DLCS)");
    const char *dm_s = (s->elijah_fate == 1) ? "Elijah trapped in Vault" :
                       ((s->elijah_fate == 2) ? "Elijah defeated" : "Sierra Madre");
    const char *hh_s = (s->zion_ending_choice == 2) ? "Sorrows evacuated w/ Daniel" :
                       ((s->zion_ending_choice == 1) ? "White Legs crushed w/ Joshua" : "Zion Canyon");
    const char *owb_s = (s->story_mask4 & STORY4_MOBIUS_SPARED) ? "Mobius spared" : "Big MT Think Tank";
    const char *lr_s = (s->divide_missile_choice == 1) ? "Divide ICBMs disarmed by ED-E" :
                       ((s->divide_missile_choice == 2) ? "Legion struck from Divide" :
                       ((s->divide_missile_choice == 3) ? "NCR struck from Divide" :
                       ((s->divide_missile_choice == 4) ? "Bear & Bull struck from Divide" : "The Divide")));
    snprintf(e->bodies[4], sizeof(e->bodies[4]),
             "%s (%d gold) | %s | %s | %s.",
             dm_s, (int)s->gold_bars_taken, hh_s, owb_s, lr_s);

    /* Slide 5: Final Title Card */
    snprintf(e->titles[5], sizeof(e->titles[5]), "AND SO THE COURIER'S ROAD ENDED...");
    snprintf(e->bodies[5], sizeof(e->bodies[5]),
             "Level %d | %d Caps | %d Kills | Day %d. Press [R] or [ACT] to continue exploring the Mojave in Free Roam!",
             (int)s->player_stats.level, (int)s->player_stats.caps, s->score_kills, (int)s->game_day);
    e->slide_count = 6;
    audio_play_sfx(SFX_LEVELUP);
}

void ending_update(EngineState *s, const InputState *in) {
    if (!s || !s->ending_ui.active) return;
    if (in->interact_pressed || in->fire_pressed || in->part_next) {
        s->ending_ui.slide_idx++;
        audio_play_sfx(SFX_UI_TICK);
        if (s->ending_ui.slide_idx >= s->ending_ui.slide_count) {
            s->ending_ui.active = 0;
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "FREE ROAM UNLOCKED — MOJAVE LEGEND!");
            s->vats.banner_timer = 2.4f;
        }
    } else if (in->part_prev && s->ending_ui.slide_idx > 0) {
        s->ending_ui.slide_idx--;
        audio_play_sfx(SFX_UI_TICK);
    } else if (in->vats_pressed || in->pause_pressed) {
        s->ending_ui.active = 0;
    }
}

void quest_on_story3_beat(EngineState *s, uint32_t story3_bit) {
    if (!s || story3_bit == 0) return;
    int newly_set = ((s->story_mask3 & story3_bit) == 0);
    s->story_mask3 |= story3_bit;
    int leveled = 0;

    /* [26] Act III: Second Battle of Hoover Dam -> Ending Slideshow! */
    if ((story3_bit & (STORY3_HOOVER_NCR | STORY3_HOOVER_LEGION | STORY3_HOOVER_HOUSE | STORY3_HOOVER_YESMAN)) != 0) {
        uint8_t fac = (story3_bit == STORY3_HOOVER_NCR) ? 1 :
                      (story3_bit == STORY3_HOOVER_LEGION) ? 2 :
                      (story3_bit == STORY3_HOOVER_HOUSE) ? 3 : 4;
        if (!s->quests[26].completed) {
            complete_side_q(s, 26, "Battle of Hoover Dam Decided!", 1000, 1000, &leveled);
        }
        s->story_mask3 |= STORY3_GRA_CHALL_3;
        if (s->quest_count > 31) s->quests[31].objectives[2].status = 2;
        ending_open(s, fac);
    }

    /* [27] Dead Money: Sierra Madre */
    if (story3_bit == STORY3_DM_SPEAKER_OFF && newly_set) {
        s->collar_timer = 0.0f;
        if (s->quest_count > 27) s->quests[27].objectives[0].status = 2;
        leveled |= fnv_award_xp(&s->player_stats, 160);
        show_quest_toast(s, "OBJECTIVE COMPLETE", "Sierra Madre Collar Speaker Disabled!");
    }
    if (story3_bit == STORY3_DM_VAULT_DONE && newly_set) {
        s->gold_bars_taken = 37;
        s->player_stats.owned_armor_mask |= (1u << 8); /* Sierra Madre Assassin Suit (DT 14) */
        complete_side_q(s, 27, "Sierra Madre Vault Breached! (+37 Gold)", 650, 1850, &leveled);
        engine_unlock_weapon(s, 0x01009901u, "HOLORIFLE (DM)", "MICROFUSION CELL", 58, 22, 4, 54.0f, 0.44f, 22);
        s->story_mask3 |= STORY3_GRA_CHALL_3;
    }

    /* [28] Honest Hearts: Zion Canyon */
    if (story3_bit == STORY3_HH_ZION_DONE && newly_set) {
        s->player_stats.owned_armor_mask |= (1u << 9); /* Joshua Graham's SLCPD Armor (DT 15) */
        complete_side_q(s, 28, "Zion Canyon Secured w/ Joshua Graham!", 600, 500, &leveled);
        engine_unlock_weapon(s, 0x02009901u, "SURVIVALIST RIFLE", "5.56MM ROUNDS", 48, 20, 10, 56.0f, 0.24f, 18);
        engine_unlock_weapon(s, 0x02009902u, "A LIGHT SHINING .45", "9MM ROUNDS", 42, 16, 6, 44.0f, 0.20f, 26);
        s->story_mask3 |= STORY3_GRA_CHALL_3;
    }

    /* [29] Old World Blues: Big MT */
    if (story3_bit == STORY3_OWB_MOBIUS_DONE && newly_set) {
        s->player_stats.owned_armor_mask |= (1u << 10); /* Big MT Stealth Suit Mk II (DT 16) */
        complete_side_q(s, 29, "Big MT Think Tank & Stealth Suit Mk II!", 650, 600, &leveled);
        engine_unlock_weapon(s, 0x03009901u, "LAER (BIG MT)", "MICROFUSION CELL", 62, 20, 20, 58.0f, 0.28f, 20);
        s->story_mask3 |= STORY3_GRA_CHALL_3;
    }

    /* [30] Lonesome Road: The Divide */
    if (story3_bit == STORY3_LR_WARHEAD_DONE) {
        s->warheads_detonated++;
        if (s->quest_count > 30) s->quests[30].objectives[0].status = 2;
        leveled |= fnv_award_xp(&s->player_stats, 180);
        s->player_stats.caps += 150;
        show_quest_toast(s, "WARHEAD DETONATED", "Divide Missile Silo Cleared (+150C)");
    }
    if (story3_bit == STORY3_LR_ULYSSES_DONE && newly_set) {
        s->player_stats.owned_armor_mask |= (1u << 11); /* Ulysses' Old World Flag Duster (DT 15) */
        complete_side_q(s, 30, "Ulysses Confronted in The Divide!", 750, 750, &leveled);
        engine_unlock_weapon(s, 0x04009901u, "RED GLARE (DIVIDE)", "FRAG GRENADE", 78, 28, 13, 62.0f, 0.42f, 15);
        s->story_mask3 |= STORY3_GRA_CHALL_3;
    }

    /* [31] Gun Runners' Arsenal 1-Star / 2-Star / 3-Star Combat Challenges */
    if (s->quest_count > 31) {
        if (s->story_mask3 & STORY3_GRA_CHALL_1) s->quests[31].objectives[0].status = 2;
        if (s->story_mask3 & STORY3_GRA_CHALL_2) s->quests[31].objectives[1].status = 2;
        if (s->story_mask3 & STORY3_GRA_CHALL_3) s->quests[31].objectives[2].status = 2;
        uint32_t all_gra = STORY3_GRA_CHALL_1 | STORY3_GRA_CHALL_2 | STORY3_GRA_CHALL_3;
        if ((s->story_mask3 & all_gra) == all_gra && !s->quests[31].completed) {
            complete_side_q(s, 31, "All 3 GRA Challenges Mastered!", 600, 800, &leveled);
            engine_unlock_weapon(s, 0x05009901u, "MEDICINE STICK (GRA)", "5.56MM ROUNDS", 74, 22, 8, 60.0f, 0.36f, 24);
        }
    }

    quest_sync_active(s);
    check_levelup_banner(s, leveled);
    if (newly_set) save_autosave(s);
}

void quest_on_story4_beat(EngineState *s, uint32_t story4_bit) {
    if (!s || story4_bit == 0) return;
    int newly_set = ((s->story_mask4 & story4_bit) == 0);
    s->story_mask4 |= story4_bit;
    int leveled = 0;

    if (story4_bit == STORY4_DOC_MED_SUPPLIES && newly_set) {
        FnvInventoryItem it;
        memset(&it, 0, sizeof(it));
        snprintf(it.name, sizeof(it.name), "STIMPAK");
        it.kind = FNV_ITEM_AID; it.quantity = 2; it.value = 75;
        fnv_inv_add(&s->inventory, &it);
        snprintf(it.name, sizeof(it.name), "DOCTOR'S BAG");
        it.kind = FNV_ITEM_AID; it.quantity = 1; it.weight = 1.0f; it.value = 55;
        fnv_inv_add(&s->inventory, &it);
        leveled |= fnv_award_xp(&s->player_stats, 60);
    }
    if (story4_bit == STORY4_NIPTON_SPOKE_OLIVER && newly_set) {
        leveled |= fnv_award_xp(&s->player_stats, 45);
        show_quest_toast(s, "NIPTON ENCOUNTER", "Oliver Swanick Won the Lottery!");
    }
    if (story4_bit == STORY4_NIPTON_VULPES_MET && newly_set) {
        story_notes_unlock(s, NOTE_NIPTON_WARNING);
        leveled |= fnv_award_xp(&s->player_stats, 90);
        show_quest_toast(s, "COLD, COLD HEART", "Report Nipton to Ranger Ghost at Outpost");
    }
    if (story4_bit == STORY4_NIPTON_REPORTED_NCR && newly_set) {
        rpg_add_faction_rep(s, FNV_FAC_NCR, 30, 0);
        s->player_stats.caps += 140;
        leveled |= fnv_award_xp(&s->player_stats, 220);
        show_quest_toast(s, "QUEST COMPLETED", "Cold, Cold Heart (+NCR Rep & 140C)");
    }
    if (story4_bit == STORY4_NIPTON_VULPES_SLAIN && newly_set) {
        rpg_add_faction_rep(s, FNV_FAC_NCR, 25, 0);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_LEGION, 0, 45);
        leveled |= fnv_award_xp(&s->player_stats, 250);
        show_quest_toast(s, "NIPTON AVENGED", "Vulpes Inculta Eliminated!");
    }
    if (story4_bit == STORY4_BEAGLE_RESCUED && newly_set) {
        story_notes_unlock(s, NOTE_BEAGLE_TAPE);
        leveled |= fnv_award_xp(&s->player_stats, 110);
        show_quest_toast(s, "PRIMM INTEL", "Deputy Beagle's Holotape Obtained");
    }
    if (story4_bit == STORY4_BOONE_BILL_OF_SALE && newly_set) {
        story_notes_unlock(s, NOTE_BILL_OF_SALE);
        if (s->quest_count > 5) s->quests[5].objectives[1].status = 2;
        leveled |= fnv_award_xp(&s->player_stats, 100);
        show_quest_toast(s, "CLUE FOUND", "Bill of Sale: Take Proof to Boone!");
    }
    if (story4_bit == STORY4_JEANNIE_EXPOSED && newly_set) {
        if (s->quest_count > 5) {
            s->quests[5].objectives[0].status = 2;
            s->quests[5].objectives[1].status = 2;
            s->quests[5].objectives[2].status = 2;
        }
        quest_on_story_beat(s, STORY_BOONE_BERET);
        show_quest_toast(s, "ONE FOR MY BABY", "Jeannie May Exposed to Craig Boone!");
    }
    if (story4_bit == STORY4_SWANK_CONVINCED && newly_set) {
        story_notes_unlock(s, NOTE_BENNY_NOTE);
        leveled |= fnv_award_xp(&s->player_stats, 140);
        show_quest_toast(s, "THE TOPS", "Swank Disarmed Benny's Bodyguards!");
    }
    if (story4_bit == STORY4_BENNY_FLED_FORT && newly_set) {
        s->story_mask4 |= STORY4_MARK_OF_CAESAR;
        story_notes_unlock(s, NOTE_MARK_OF_CAESAR);
        leveled |= fnv_award_xp(&s->player_stats, 160);
        show_quest_toast(s, "BENNY ESCAPED!", "Track Benny to Caesar's Fort (Mark of Caesar)");
    }
    if (story4_bit == STORY4_MARK_OF_CAESAR && newly_set) {
        story_notes_unlock(s, NOTE_MARK_OF_CAESAR);
        s->player_stats.factions[FNV_FAC_LEGION].infamy = 0;
        show_quest_toast(s, "MARK OF CAESAR", "Safe Passage to Caesar's Fort Granted");
    }
    if (story4_bit == STORY4_CAESAR_MET && newly_set) {
        if (s->quest_count > 11) s->quests[11].objectives[0].status = 2;
        leveled |= fnv_award_xp(&s->player_stats, 150);
    }
    if (story4_bit == STORY4_VAULT_UPGRADED && newly_set) {
        s->securitron_vault_state = 1;
        if (s->quest_count > 11) s->quests[11].objectives[1].status = 2;
        s->player_stats.caps += 400;
        leveled |= fnv_award_xp(&s->player_stats, 500);
        rpg_add_faction_rep(s, FNV_FAC_STRIP, 50, 0);
        show_quest_toast(s, "SECURITRON VAULT", "Mk II Securitron Army Activated!");
        quest_on_story_beat(s, STORY_DAM_OR_FORT);
    }
    if (story4_bit == STORY4_VAULT_DESTROYED && newly_set) {
        s->securitron_vault_state = 2;
        if (s->quest_count > 11) s->quests[11].objectives[1].status = 2;
        s->player_stats.caps += 400;
        leveled |= fnv_award_xp(&s->player_stats, 500);
        rpg_add_faction_rep(s, FNV_FAC_LEGION, 60, 0);
        show_quest_toast(s, "RENDER UNTO CAESAR", "Securitron Vault Destroyed for Caesar!");
        quest_on_story_beat(s, STORY_DAM_OR_FORT);
    }
    if (story4_bit == STORY4_CHRISTINE_MET && newly_set) {
        story_notes_unlock(s, NOTE_VERA_TAPE);
        leveled |= fnv_award_xp(&s->player_stats, 140);
        show_quest_toast(s, "SIERRA MADRE", "Christine Decoded: Trap Elijah in Vault!");
    }
    if (story4_bit == STORY4_ELIJAH_TRAPPED && newly_set) {
        s->elijah_fate = 1;
        quest_on_story3_beat(s, STORY3_DM_VAULT_DONE);
        show_quest_toast(s, "DEAD MONEY", "Father Elijah Trapped in Sierra Vault!");
    }
    if (story4_bit == STORY4_ELIJAH_DEFEATED && newly_set) {
        s->elijah_fate = 2;
        quest_on_story3_beat(s, STORY3_DM_VAULT_DONE);
        show_quest_toast(s, "DEAD MONEY", "Father Elijah Defeated at Vault!");
    }
    if (story4_bit == STORY4_ZION_CRUSH_LEGS && newly_set) {
        s->zion_ending_choice = 1;
        quest_on_story3_beat(s, STORY3_HH_ZION_DONE);
        show_quest_toast(s, "HONEST HEARTS", "Crushed White Legs w/ Joshua Graham!");
    }
    if (story4_bit == STORY4_ZION_EVAC_DANIEL && newly_set) {
        s->zion_ending_choice = 2;
        quest_on_story3_beat(s, STORY3_HH_ZION_DONE);
        show_quest_toast(s, "HONEST HEARTS", "Evacuated Sorrows Safely w/ Daniel!");
    }
    if (story4_bit == STORY4_MOBIUS_SPARED && newly_set) {
        story_notes_unlock(s, NOTE_MOBIUS_BROADCAST);
        quest_on_story3_beat(s, STORY3_OWB_MOBIUS_DONE);
        show_quest_toast(s, "OLD WORLD BLUES", "Spared Dr. Mobius & Saved the Mojave!");
    }
    if (story4_bit == STORY4_DIVIDE_DISARMED && newly_set) {
        s->divide_missile_choice = 1;
        rpg_add_faction_rep(s, FNV_FAC_NCR, 40, 0);
        rpg_add_faction_rep(s, FNV_FAC_LEGION, 40, 0);
        quest_on_story3_beat(s, STORY3_LR_ULYSSES_DONE);
        show_quest_toast(s, "LONESOME ROAD", "ED-E Disarmed the Divide ICBMs!");
    }
    if (story4_bit == STORY4_DIVIDE_STRUCK_LEG && newly_set) {
        s->divide_missile_choice = 2;
        rpg_add_faction_rep(s, FNV_FAC_NCR, 50, 0);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_LEGION, 0, 80);
        quest_on_story3_beat(s, STORY3_LR_ULYSSES_DONE);
        show_quest_toast(s, "LONESOME ROAD", "Divide Missiles Struck Caesar's Legion!");
    }
    if (story4_bit == STORY4_DIVIDE_STRUCK_NCR && newly_set) {
        s->divide_missile_choice = 3;
        rpg_add_faction_rep(s, FNV_FAC_LEGION, 50, 0);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_NCR, 0, 80);
        quest_on_story3_beat(s, STORY3_LR_ULYSSES_DONE);
        show_quest_toast(s, "LONESOME ROAD", "Divide Missiles Struck NCR Long 15!");
    }
    if (story4_bit == STORY4_DIVIDE_STRUCK_BOTH && newly_set) {
        s->divide_missile_choice = 4;
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_NCR, 0, 80);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_LEGION, 0, 80);
        quest_on_story3_beat(s, STORY3_LR_ULYSSES_DONE);
        show_quest_toast(s, "LONESOME ROAD", "Struck Both Bear & Bull from The Divide!");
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
    if (enemy_name && strstr(enemy_name, "VULPES")) {
        quest_on_story4_beat(s, STORY4_NIPTON_VULPES_SLAIN);
        return;
    }

    /* v0.14.0 Side Quest & Vault Boss Triggers */
    if (enemy_name && strstr(enemy_name, "DRIVER NEPHI")) { quest_on_story2_beat(s, STORY2_BOUNTY_NEPHI); return; }
    if (enemy_name && strstr(enemy_name, "VIOLET"))       { quest_on_story2_beat(s, STORY2_BOUNTY_VIOLET); return; }
    if (enemy_name && strstr(enemy_name, "COOK-COOK"))    { quest_on_story2_beat(s, STORY2_BOUNTY_COOK); return; }
    if (enemy_name && strstr(enemy_name, "MOTOR-RUNNER")) { quest_on_story2_beat(s, STORY2_VAULT3_DONE); return; }
    if (enemy_name && strstr(enemy_name, "SPORE"))        { quest_on_story2_beat(s, STORY2_VAULT22_DONE); return; }

    /* v0.16.0 GRA Combat Challenges + Act III & DLC Boss Triggers */
    if (s->score_kills >= 5 && !(s->story_mask3 & STORY3_GRA_CHALL_1)) {
        quest_on_story3_beat(s, STORY3_GRA_CHALL_1);
    }
    if (enemy_name && (strstr(enemy_name, "DEATHCLAW") || strstr(enemy_name, "SUPER MUTANT") ||
                       strstr(enemy_name, "LANIUS") || strstr(enemy_name, "X-42") ||
                       strstr(enemy_name, "ULYSSES"))) {
        if (!(s->story_mask3 & STORY3_GRA_CHALL_2)) quest_on_story3_beat(s, STORY3_GRA_CHALL_2);
    }
    if (enemy_name && strstr(enemy_name, "LANIUS")) {
        uint32_t win = (s->story_mask & STORY_HOUSE_CHIP) ? STORY3_HOOVER_HOUSE :
                       (s->story_mask & STORY_YESMAN_CHIP) ? STORY3_HOOVER_YESMAN : STORY3_HOOVER_NCR;
        quest_on_story3_beat(s, win);
        return;
    }
    if (enemy_name && strstr(enemy_name, "GHOST")) {
        if (s->quest_count > 27) s->quests[27].objectives[1].status = 2;
    }
    if (enemy_name && strstr(enemy_name, "X-42")) {
        quest_on_story3_beat(s, STORY3_OWB_MOBIUS_DONE);
        return;
    }
    if (enemy_name && strstr(enemy_name, "ULYSSES")) {
        quest_on_story3_beat(s, STORY3_LR_ULYSSES_DONE);
        return;
    }
    if (z == ZONE_ZION && enemy_name && strstr(enemy_name, "WHITE LEGS") && s->zone_kills[ZONE_ZION] >= 2) {
        quest_on_story3_beat(s, STORY3_HH_ZION_DONE);
        return;
    }

    if (z == ZONE_GOODSPRINGS) {
        rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 20, 0);
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_POWDERGANGERS, 0, 28);
        if (!s->quests[2].completed && !s->quests[2].failed) {
            int gk = s->zone_kills[ZONE_GOODSPRINGS];
            if (gk < 0) gk = 0;
            if (gk < 3) {
                s->quests[2].stage = (uint16_t)(25 + gk * 25);
                snprintf(s->quests[2].objectives[4].text, sizeof(s->quests[2].objectives[4].text),
                         "Defeat Joe Cobb's Powder Gangers (%u/3)", (unsigned)gk & 3u);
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
            if (pk < 0) pk = 0;
            if (pk < 3) {
                s->quests[4].stage = (uint16_t)(10 + pk * 25);
                snprintf(s->quests[4].objectives[0].text, sizeof(s->quests[4].objectives[0].text),
                         "Clear escaped Convicts in Primm (%u/3)", (unsigned)pk & 3u);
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
    s->star_caps++;
    if (s->quest_count > 18 && !s->quests[18].completed) {
        unsigned sc = (s->star_caps < 0) ? 0u : (s->star_caps > 5 ? 5u : (unsigned)s->star_caps);
        snprintf(s->quests[18].objectives[0].text, sizeof(s->quests[18].objectives[0].text),
                 "Collect Sunset Star Bottle Caps (%u/5)", sc & 7u);
        if (s->star_caps >= 5) {
            quest_on_story2_beat(s, STORY2_LEGEND_STAR_DONE);
            return;
        }
    }
    audio_play_sfx(SFX_UI_TICK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LOOTED +1 STIM +15 9MM +25C +STAR CAP(%d)", s->star_caps);
    s->vats.banner_timer = 1.5f;
}
