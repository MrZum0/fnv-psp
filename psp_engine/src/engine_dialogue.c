#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Interactive FNV Act I Story & Multi-Character Dialogue Engine (v0.5.0).
 * Covers the original Mojave cast (Doc Mitchell, Victor, Sunny Smiles, Chet,
 * Ringo, Trudy, Easy Pete, Johnson Nash, Lt. Hayes, Primm Slimm, Layla,
 * Manny Vargas, Craig Boone, Cliff Briscoe, Lt. Monroe, Jessup, Swank,
 * Benny, Yes Man, Vendortron + DLC icons) plus real dialogue.pdlg injection.
 */

static DlgOptionRam g_pdlg_saved[MAX_DLG_CHOICES];
static int          g_pdlg_saved_count = 0;

void dialogue_init(EngineState *s) {
    memset(&s->dialogue, 0, sizeof(s->dialogue));
    g_pdlg_saved_count = 0;
}

const char *dialogue_skill_name(uint8_t skill_id) {
    switch (skill_id) {
        case 1: return "SPEECH";
        case 2: return "GUNS";
        case 3: return "MEDICINE";
        case 4: return "BARTER";
        case 5: return "SCIENCE";
        case 6: return "REPAIR";
        default: return "";
    }
}

int dialogue_player_skill_value(const FnvActorStats *st, uint8_t skill_id) {
    switch (skill_id) {
        case 1: return st->speech_skill;
        case 2: return st->guns_skill;
        case 3: return st->medicine_skill;
        case 4: return st->barter_skill;
        case 5: return st->science_skill;
        case 6: return st->repair_skill;
        default: return 0;
    }
}

static const char *ptxt_get(const uint8_t *blob, const uint32_t *offsets,
                            uint32_t count, uint32_t blob_sz, uint32_t id) {
    if (!blob || !offsets || id >= count) return NULL;
    uint32_t off = offsets[id];
    if (off >= blob_sz) return NULL;
    return (const char *)(blob + off);
}

void dialogue_load_pdlg(EngineState *s, const char *pdlg_path,
                        const uint8_t *str_blob, const uint32_t *str_offsets,
                        uint32_t str_count, uint32_t str_blob_sz) {
    FILE *fp = fopen(pdlg_path, "rb");
    if (!fp) return;
    FnvPspPdlgHeader dh;
    if (fread(&dh, 1, sizeof(dh), fp) != sizeof(dh) ||
        dh.magic != FNVPSP_MAGIC_PDLG || dh.version != FNVPSP_FMT_VERSION) {
        fclose(fp);
        return;
    }
    s->manifest.dlg_topic_count = dh.topic_count;
    s->manifest.dlg_line_count = dh.line_count;
    s->manifest.quest_log_count = dh.quest_log_count;
    s->dialogue.loaded_topics = (int)dh.topic_count;
    s->dialogue.loaded_lines = (int)dh.line_count;
    s->dialogue.loaded_qlogs = (int)dh.quest_log_count;

    if (dh.topic_count > 0) fseek(fp, (long)(dh.topic_count * sizeof(FnvPspDlgTopic)), SEEK_CUR);

    g_pdlg_saved_count = 0;
    uint32_t scan = dh.line_count > 128u ? 128u : dh.line_count;
    for (uint32_t i = 0; i < scan && g_pdlg_saved_count < 2; i++) {
        FnvPspDlgLine ln;
        if (fread(&ln, 1, sizeof(ln), fp) != sizeof(ln)) break;
        const char *txt = ptxt_get(str_blob, str_offsets, str_count, str_blob_sz, ln.text_str_id);
        const char *prm = ptxt_get(str_blob, str_offsets, str_count, str_blob_sz, ln.prompt_str_id);
        if (txt && txt[0]) {
            DlgOptionRam *opt = &g_pdlg_saved[g_pdlg_saved_count++];
            memset(opt, 0, sizeof(*opt));
            snprintf(opt->prompt, sizeof(opt->prompt), "%.63s", (prm && prm[0]) ? prm : "Tell me about this area.");
            snprintf(opt->response, sizeof(opt->response), "%.119s", txt);
            opt->skill_id = ln.skill_id;
            opt->skill_req = ln.skill_req;
            opt->action = 3;
        }
    }
    /* Hydrate authentic retail ESM QUST NNAM/CNAM journal logs straight into active quests! */
    long qlog_off = (long)sizeof(FnvPspPdlgHeader) +
                    (long)dh.topic_count * (long)sizeof(FnvPspDlgTopic) +
                    (long)dh.line_count * (long)sizeof(FnvPspDlgLine);
    if (dh.quest_log_count > 0 && fseek(fp, qlog_off, SEEK_SET) == 0) {
        uint32_t qscan = dh.quest_log_count > 1024u ? 1024u : dh.quest_log_count;
        for (uint32_t i = 0; i < qscan; i++) {
            FnvPspQuestLogEntry ql;
            if (fread(&ql, sizeof(ql), 1, fp) != 1) break;
            const char *qt = ptxt_get(str_blob, str_offsets, str_count, str_blob_sz, ql.text_str_id);
            if (qt && qt[0]) quest_hydrate_log_entry(s, ql.quest_form_id, ql.is_objective, qt);
        }
    }
    fclose(fp);
}

static void add_opt(DialogueState *d, const char *prompt, const char *resp,
                    uint8_t skill_id, uint8_t skill_req, uint8_t closes,
                    uint8_t action, uint8_t story_beat) {
    if (d->option_count >= MAX_DLG_CHOICES) return;
    DlgOptionRam *o = &d->options[d->option_count++];
    memset(o, 0, sizeof(*o));
    snprintf(o->prompt, sizeof(o->prompt), "%.63s", prompt);
    snprintf(o->response, sizeof(o->response), "%.119s", resp);
    o->skill_id = skill_id;
    o->skill_req = skill_req;
    o->closes = closes;
    o->action = action;
    o->story_beat = story_beat;
}

void dialogue_open_for_actor(EngineState *s, int actor_idx) {
    if (actor_idx < 0 || actor_idx >= s->enemy_count) return;
    const ActorEntity *a = &s->enemies[actor_idx];
    DialogueState *d = &s->dialogue;
    d->active = 1;
    d->actor_idx = actor_idx;
    d->selected = 0;
    d->reveal_chars = 0.0f;
    d->option_count = 0;
    snprintf(d->speaker, sizeof(d->speaker), "%.27s", a->name);
    audio_play_sfx(SFX_UI_TICK);
    audio_play_voice_for_actor(d->speaker);

    /* 1. DOC MITCHELL (Authentic FNV Opening + Vigor Tester S.P.E.C.I.A.L. + Medical Care) */
    if (a->is_doctor || strstr(a->name, "DOC MITCHELL")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Whoa, easy there! You've been out cold a couple days. Pulled two slugs from your skull. Here's your Pip-Boy.");
        add_opt(d, "Who shot me? Let's get my gear and step outside.",
                "Victor dug you up! Step out the south door into Goodsprings and ask him & Sunny Smiles!", 0, 0, 0, 4, 0);
        add_opt(d, "Doc, can you patch my HP, limbs, and rads?",
                "All patched up! Health, limbs, and radiation cleared.", 0, 0, 0, 2, 0);
        add_opt(d, "Use Vit-o-Matic Vigor Tester (Full S.P.E.C.I.A.L./Traits)",
                "Step right up to the Vigor Tester, Courier. Let's check your vitals!", 0, 0, 1, 7, 10);
        add_opt(d, "Thanks Doc. I'm ready for the Mojave.", "Take care out there, Courier.", 0, 0, 1, 0, 0);
        return;
    }

    /* 1b. MR. HOUSE (Lucky 38 Penthouse — Act II Climax!) */
    if (strstr(a->name, "MR. HOUSE")) {
        if (s->has_platinum_chip) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Welcome to the Lucky 38, Courier. You have my Platinum Chip. Hand it over and witness New Vegas reborn.");
            add_opt(d, "Deliver the Platinum Chip to Mr. House (+600 Caps & Mk II)",
                    "Magnificent! Securitron Mk II OS uploaded! The Presidential Suite & Lucky 38 Laser are yours!", 0, 0, 0, 4, 14);
            add_opt(d, "I'm keeping the Chip for an Independent Vegas (Yes Man).",
                    "A grave miscalculation... Still, the Strip is yours to test, Courier.", 0, 0, 0, 4, 15);
            add_opt(d, "Let me think it over first.", "Do not keep history waiting, Courier.", 0, 0, 1, 0, 0);
        } else {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "You stand in the Lucky 38, Courier. Retrieve the Platinum Chip from Benny at The Tops and bring it to me.");
            add_opt(d, "I'm heading to The Tops to confront Benny.",
                    "Be decisive. The future of the Mojave rests on that Chip.", 0, 0, 1, 0, 0);
        }
        return;
    }

    /* 1c. FANTASTIC (Helios One Ridge — That Lucky Old Sun: Grid vs ARCHIMEDES II!) */
    if (strstr(a->name, "FANTASTIC")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hey man, when in Rome! They asked if I had a degree in theoretical physics. I said I have a theoretical degree!");
        add_opt(d, "Route balanced solar power to Mojave Grid (+NCR)",
                "Whoa, lights came on across Vegas! Take these caps - I'm taking full credit!", 5, 25, 0, 4, 13);
        add_opt(d, "Divert solar array to ARCHIMEDES II orbital weapon!",
                "WHOA! Satellite uplink locked! Take this Euclid's C-Finder targeter, man!", 5, 25, 0, 4, 22);
        add_opt(d, "Good luck with that, Fantastic.", "I push buttons, I turn dials, I read numbers!", 0, 0, 1, 0, 0);
        return;
    }

    /* 1d. AMBASSADOR CROCKER (NCR Embassy on the Strip) */
    if (strstr(a->name, "CROCKER")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Courier Six! Word of your deeds across Goodsprings, Primm, and Boulder City reached the NCR Embassy.");
        add_opt(d, "How does the NCR view Mr. House and the Strip?",
                "We want Hoover Dam and New Vegas under the Two-Headed Bear. Stay on the Republic's good side.", 1, 30, 0, 3, 0);
        add_opt(d, "I'll keep the NCR in mind.", "The Republic thanks you, Courier.", 0, 0, 1, 0, 0);
        return;
    }

    /* 1e. CHOMPS LEWIS (Sloan / Quarry Road Shortcut) */
    if (strstr(a->name, "CHOMPS")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hold up, traveler! Quarry Junction straight north is crawling with Deathclaws! Take I-15 south to Primm instead!");
        add_opt(d, "Thanks for the warning, Chomps. Any spare supplies?",
                "Take a Stimpak. If you still push north to Vegas, keep V.A.T.S. ready!", 0, 0, 0, 3, 0);
        add_opt(d, "I can handle myself.", "Don't say I didn't warn ya!", 0, 0, 1, 0, 0);
        return;
    }

    /* 2. BENNY (The Tops Casino — Act I Climax!) */
    if (strstr(a->name, "BENNY")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "What in the goddamn...?! You're that Courier I popped in Goodsprings! Easy, baby, let's talk.");
        add_opt(d, "Hand over the Platinum Chip and nobody gets hurt.",
                "Ring-a-ding, baby... You win. Take the Platinum Chip and Maria. I'm out!", 1, 35, 1, 6, 6);
        add_opt(d, "You shot me in the head. Time to settle this!",
                "Guess the game really was rigged from the start! Boys, light 'em up!", 0, 0, 1, 5, 0);
        add_opt(d, "I'll be right back, Benny.", "Don't keep the Chairmen waiting, pal.", 0, 0, 1, 0, 0);
        return;
    }

    /* 3. YES MAN (The Tops — Act II Independent Vegas Path!) */
    if (strstr(a->name, "YES MAN")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 s->has_platinum_chip
                 ? "Hi there! You got the Platinum Chip! Plug me into the Lucky 38 and New Vegas is ALL YOURS!"
                 : "Hi there! I'm Yes Man! Benny's right over on the casino floor with your Platinum Chip!");
        if (s->has_platinum_chip) {
            add_opt(d, "Install Yes Man for Independent New Vegas! (Wild Card)",
                    "OH BOY! Independent New Vegas is LIVE! Here's the Lucky 38 Laser & 500 Caps!", 0, 0, 0, 4, 15);
        }
        add_opt(d, "Tell me about Mr. House and the Lucky 38.",
                "Walk straight to the Lucky 38 tower doors on the Strip to meet Mr. House himself!", 0, 0, 0, 0, 0);
        add_opt(d, "Got it. Thanks, Yes Man.", "Always happy to help! Literally programmed to!", 0, 0, 1, 0, 0);
        return;
    }

    /* 4. JESSUP (Boulder City — Crucial Main Story Lead + Truce!) */
    if (strstr(a->name, "JESSUP")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Whoa! You're the courier from Goodsprings! Benny stiffed us and ran to The Tops on the Strip!");
        add_opt(d, "Release the NCR hostages peacefully. Walk away alive.",
                "Deal! Tell Lt. Monroe we're letting them go. Benny's at The Tops Casino on the Strip!", 1, 35, 0, 4, 8);
        add_opt(d, "Where exactly did Benny go?",
                "The Tops Casino on the New Vegas Strip! Go make him pay for double-crossing us!", 0, 0, 0, 4, 5);
        add_opt(d, "You helped Benny shoot me. Draw your weapon!",
                "Big mistake, Courier! Khans, open fire!", 0, 0, 1, 5, 0);
        add_opt(d, "I'll head to the Strip.", "Watch your back around Benny's Chairmen.", 0, 0, 1, 0, 0);
        return;
    }

    /* 5. LT. MONROE (Boulder City NCR) */
    if (strstr(a->name, "MONROE")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Great Khans are holed up with two NCR troopers. Talk Jessup down or clear the ruins.");
        add_opt(d, "I'll negotiate a peaceful truce with Jessup.",
                "If you pull that off, the NCR owes you big time, Courier.", 0, 0, 1, 0, 0);
        add_opt(d, "Any spare NCR rations?",
                "Take a Stimpak and stay behind the sandbags.", 1, 25, 0, 3, 0);
        return;
    }

    /* 6. MANNY VARGAS (Novac — Main Story Lead to Boulder City!) */
    if (strstr(a->name, "MANNY")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Looking for a guy in a checkered suit? He passed through Novac with Great Khans heading to Boulder City!");
        add_opt(d, "Boulder City? I'll track them north on Highway 95.",
                "Watch out - NCR's got the Khans pinned down at Boulder City Memorial.", 0, 0, 0, 4, 4);
        add_opt(d, "Any advice on the Mojave roads?",
                "Check Cliff Briscoe's gift shop inside Dinky - he's got a sweet 5.56 pistol.", 0, 0, 1, 0, 0);
        return;
    }

    /* 7. CRAIG BOONE (Novac 1st Recon — One for My Baby!) */
    if (strstr(a->name, "BOONE")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Keep your head down around Novac. I'm 1st Recon - watching US-95 from Dinky's mouth.");
        add_opt(d, "Prove your marksmanship to earn Boone's 1st Recon Beret.",
                "Steady trigger finger. Take my spare 1st Recon Beret (+1 PER, +5%% Crit)!", 2, 45, 0, 4, 12);
        add_opt(d, "Stay sharp, Boone.", "Always.", 0, 0, 1, 0, 0);
        return;
    }

    /* 8. JOHNSON NASH (Primm Mojave Express — Main Story Lead to Novac!) */
    if (strstr(a->name, "NASH")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Courier Six! You're alive! The checkered-suit fella who jumped you headed east toward Novac!");
        add_opt(d, "Novac it is. What was I carrying?",
                "A Platinum Chip bound for the New Vegas Strip. Follow the road east to Novac!", 0, 0, 0, 4, 3);
        add_opt(d, "What happened to Primm?",
                "Escaped Convicts took the Bison Steve. Check Vikki & Vance - maybe Primm Slimm can be Sheriff.", 0, 0, 1, 0, 0);
        return;
    }

    /* 9. PRIMM SLIMM (Vikki & Vance — Science Check for My Kind of Town!) */
    if (strstr(a->name, "SLIMM")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Howdy, partner! Welcome to the Vikki and Vance Casino! Yee-haw!");
        add_opt(d, "Reprogram Primm Slimm as Primm's new Sheriff.",
                "SHERIFF PROTOCOL LOADED! Yee-haw! Primm is back under the law, partner!", 5, 25, 0, 4, 7);
        add_opt(d, "Keep up the good work, Slimm.", "Have a rootin' tootin' day!", 0, 0, 1, 0, 0);
        return;
    }

    /* 9b. LT. HAYES (Primm NCR — Alternate NCR Martial Law Sheriff branch!) */
    if (strstr(a->name, "HAYES")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Primm's a mess. With Mojave Outpost stretched thin, we'd need real persuasion to annex the town.");
        add_opt(d, "Put Primm under NCR protection & martial law!",
                "Alright, Courier. I'll send for reinforcements - NCR will protect Primm!", 1, 30, 0, 4, 20);
        add_opt(d, "I'll look for another sheriff option.", "Stay sharp across the bridge.", 0, 0, 1, 0, 0);
        return;
    }

    /* 10. SWANK (New Vegas Strip — Tops Entrance) */
    if (strstr(a->name, "SWANK")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Welcome to The Tops, pal. Looking for Benny? He's right through those neon doors.");
        add_opt(d, "Benny double-crossed me in Goodsprings and Boulder City.",
                "Well ain't that a kick... Go right inside The Tops and handle your business!", 1, 30, 0, 3, 0);
        add_opt(d, "I'm going inside now.", "Ring-a-ding-ding.", 0, 0, 1, 0, 0);
        return;
    }

    /* 11. EASY PETE (Prospector Saloon — Ghost Town Gunfight Militia!) */
    if (strstr(a->name, "EASY PETE")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Yup. Got some old dynamite stashed away, if you actually know what you're doing.");
        add_opt(d, "I know safe priming. Lend your dynamite to Goodsprings!",
                "Alright, you know your stuff. I'll hand out the dynamite for Ringo's fight!", 6, 25, 0, 4, 17);
        add_opt(d, "Take it easy, Pete.", "Yup.", 0, 0, 1, 0, 0);
        return;
    }

    /* 12. RINGO (Goodsprings — Ghost Town Gunfight OR Betray for Run Goodsprings Run!) */
    if (strstr(a->name, "RINGO")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Joe Cobb and his Powder Gangers are hunting me down. Rally Chet, Easy Pete & Trudy, or help me fight!");
        add_opt(d, "I'll rally Goodsprings and stop Joe Cobb's crew.",
                "Thank you, Courier! Talk to Chet, Easy Pete, and Trudy in the Saloon for backup!", 0, 0, 1, 4, 24);
        add_opt(d, "[BETRAY] Side with Joe Cobb's Powder Gangers (Run GS Run)",
                "You sold out Goodsprings to the Powder Gangers?! Damn you, Courier!", 0, 0, 1, 4, 19);
        return;
    }

    /* 13. VENDORS (Chet, Trudy, Cliff Briscoe, Layla, Vendortron) */
    if (a->is_vendor) {
        if (strstr(a->name, "CLIFF")) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Welcome to Dino Bite! Got Metal Armor, NCR Helmets, and a rare 5.56 'That Gun' in the back!");
        } else if (strstr(a->name, "VENDORTRON")) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "GUN RUNNERS ARSENAL: ANTI-MATERIEL RIFLES, COMBAT ARMOR, NCR RANGER & T-45D POWER ARMOR.");
        } else if (strstr(a->name, "MICK")) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Welcome to Mick & Ralph's in Freeside! Service Rifles, Laser Rifles & Ranger Riot Helmets!");
        } else if (strstr(a->name, "LACEY")) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Mojave Outpost barracks! Stock up on NCR Trooper Armor, Service Rifles & Purified Water.");
        } else {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Need .357 Magnums, Leather Armor, Mojave Cowboy Hats, water, or ammo? Take a look.");
        }
        add_opt(d, "Show me what you have for sale. (BARTER)",
                "Take a look at my inventory.", 0, 0, 1, 1, 0);
        if (strstr(a->name, "CHET")) {
            add_opt(d, "Supply Goodsprings militia with leather armor (+3 DT)!",
                    "Alright, alright! Take this reinforced leather armor (+3 DT) for the Powder Ganger fight!", 4, 28, 0, 4, 11);
        } else if (strstr(a->name, "TRUDY")) {
            add_opt(d, "Rally the townsfolk to defend Goodsprings with Ringo!",
                    "You're right, Courier! Goodsprings won't bow to Powder Gangers. Count me in!", 1, 25, 0, 4, 18);
        } else {
            add_opt(d, "Help a Courier out with a discount/supply?",
                    "Fair point. Take a Stimpak and a few caps on the house.", 4, 25, 0, 3, 0);
        }
        add_opt(d, "Maybe later.", "Watch yourself out in the Mojave.", 0, 0, 1, 0, 0);
        return;
    }

    /* 14. SUNNY SMILES */
    if (strstr(a->name, "SUNNY")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hey Courier. Want to clear Geckos down at Goodsprings Source, or asking about Benny's trail?");
        add_opt(d, "Let's clear the Geckos at Goodsprings Source. (Back in Saddle)",
                "Head straight south down the trail to Goodsprings Source and clear those Geckos!", 0, 0, 1, 4, 25);
        add_opt(d, "Where did the men who ambushed me head?",
                "South down I-15 toward Primm. Talk to Johnson Nash at Mojave Express!", 0, 0, 0, 4, 2);
        add_opt(d, "I'll protect Goodsprings.", "Goodsprings owes you one.", 0, 0, 1, 0, 0);
        return;
    }

    /* 15. VICTOR (Goodsprings & Strip) */
    if (strstr(a->name, "VICTOR")) {
        if (s->current_zone == ZONE_STRIP) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Well howdy, partner! You made it to the New Vegas Strip! Mr. House & Benny await!");
            add_opt(d, "Time to pay Benny a visit at The Tops.",
                    "Head right through the neon Tops doors, friend!", 0, 0, 1, 4, 5);
            return;
        }
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Well howdy, partner! Pulled you out of that grave myself! Heard them fellas headed south to Primm.");
        for (int i = 0; i < g_pdlg_saved_count && d->option_count < 1; i++) {
            d->options[d->option_count++] = g_pdlg_saved[i];
        }
        add_opt(d, "Primm? I'll track the checkered-suit man south!",
                "Open your Pip-Boy [SELECT] -> MAP to head to Primm and talk to Johnson Nash!", 0, 0, 0, 4, 2);
        add_opt(d, "Got any supplies for the road?",
                "Take a Stimpak and some caps, friend. Aim sharp with that 9mm!", 4, 20, 0, 3, 0);
        add_opt(d, "See you down the road, Victor.", "Happy trails, partner!", 0, 0, 1, 0, 0);
        return;
    }

    /* 16. New In-Between Mojave Icons, DLC Icons & Generic Mojave NPCs */
    if (strstr(a->name, "RANGER GHOST")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Smoke rising over Nipton to the east. Watch the I-15 roads, Courier - Legion scouts are active.");
    } else if (strstr(a->name, "THE KING")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hey there, welcome to Freeside! Stop by Mick & Ralph's before heading through the Strip North Gate.");
    } else if (strstr(a->name, "JASON BRIGHT")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Greetings, smoothskin. The Great Journey awaits at REPCONN! Help us launch the rockets!");
        add_opt(d, "Initiate rocket launch sequence for the Bright Brotherhood!",
                "The Great Journey begins! Take this Plasma Rifle & our blessing, Courier!", 5, 25, 1, 4, 21);
        add_opt(d, "I'll be back shortly.", "May the glow guide you.", 0, 0, 1, 0, 0);
        return;
    } else if (strstr(a->name, "RANGER GRANT") || strstr(a->name, "CENTURION")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 strstr(a->name, "GRANT")
                 ? "Courier Six! Hoover Dam is on high alert. Are you ready to pledge your support to the NCR?"
                 : "Ave, Courier. Caesar watches your movements across the Mojave. Will you aid the Legion?");
        add_opt(d, "Pledge support for the Battle of Hoover Dam!",
                "Your alliance is noted! Take these war-chest caps and report when the battle begins!", 0, 0, 1, 4, 23);
        add_opt(d, "I'm still weighing my options.", "Choose wisely, Courier.", 0, 0, 1, 0, 0);
        return;
    } else if (strstr(a->name, "BARTON")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Geckos took over Goodsprings Source! Clear them out and grab the prospector stash by the spring.");
    } else if (strstr(a->name, "JOSHUA")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "I survived because the fire inside burned brighter than the fire around me. Welcome to Zion.");
    } else if (strstr(a->name, "KLEIN")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "AHA! A LOBOTOMITE WITH FUNCTIONING HAND-PENISES! WELCOME TO THE BIG EMPTY!");
    } else if (strstr(a->name, "DEAN")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Finding the Sierra Madre isn't the hard part, partner. It's letting go.");
    } else {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Patrolling the Mojave almost makes you wish for a nuclear winter.");
    }
    add_opt(d, "Share any supplies for the road?",
            "Here's a Stimpak and a few caps. Stay sharp out there.", 1, 25, 0, 3, 0);
    add_opt(d, "Farewell.", "Safe travels, Courier.", 0, 0, 1, 0, 0);
}

void dialogue_select_option(EngineState *s, int choice_idx) {
    DialogueState *d = &s->dialogue;
    if (!d->active || choice_idx < 0 || choice_idx >= d->option_count) return;
    DlgOptionRam opt = d->options[choice_idx];
    audio_play_sfx(SFX_UI_TICK);

    if (opt.action == 1) {
        d->active = 0;
        rpg_open_barter(s, d->speaker);
        return;
    }
    if (opt.action == 2) {
        s->player_stats.hp = s->player_stats.hp_max;
        s->player_stats.rads = 0;
        fnv_heal_all_limbs(&s->player_stats);
        audio_play_sfx(SFX_STIMPAK);
        quest_on_story_beat(s, STORY_TALKED_DOC);
        snprintf(d->subtitle, sizeof(d->subtitle), "%.120s", opt.response);
        d->reveal_chars = 0.0f;
        return;
    }
    if (opt.action == 7) {
        d->active = 0;
        chargen_open(s);
        return;
    }
    if (opt.action == 5) {
        /* Turn speaker (and nearby guards like Benny's Bodyguard / Khan Guards) hostile! */
        if (d->actor_idx >= 0 && d->actor_idx < s->enemy_count) {
            s->enemies[d->actor_idx].is_hostile = 1;
        }
        for (int i = 0; i < s->enemy_count; i++) {
            if (strstr(s->enemies[i].name, "BODYGUARD") || strstr(s->enemies[i].name, "KHAN")) {
                s->enemies[i].is_hostile = 1;
            }
        }
        d->active = 0;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "%s IS NOW HOSTILE!", d->speaker);
        s->vats.banner_timer = 1.6f;
        return;
    }

    int passed = 1;
    if (opt.skill_id > 0 && opt.skill_req > 0) {
        int val = dialogue_player_skill_value(&s->player_stats, opt.skill_id);
        if (val >= (int)opt.skill_req) {
            snprintf(d->subtitle, sizeof(d->subtitle), "[PASSED] %.116s", opt.response);
        } else {
            passed = 0;
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "[FAILED %s %d/%d] Afraid I can't do that right now, partner.",
                     dialogue_skill_name(opt.skill_id), val, (int)opt.skill_req);
        }
    } else {
        snprintf(d->subtitle, sizeof(d->subtitle), "%.120s", opt.response);
    }

    if (passed) {
        if (opt.action == 6) {
            /* Benny peaceful Speech surrender -> Platinum Chip + Maria! */
            quest_on_story_beat(s, STORY_GOT_CHIP);
        } else if (opt.action == 4) {
            uint32_t bit = (1u << opt.story_beat);
            quest_on_story_beat(s, bit);
            if (bit == STORY_BOULDER_TRUCE) quest_on_story_beat(s, STORY_LEAD_STRIP);
        } else if (opt.action == 3 && !d->has_spoken_intro) {
            d->has_spoken_intro = 1;
            fnv_award_xp(&s->player_stats, 40);
            s->player_stats.caps += 20;
            FnvInventoryItem stim;
            memset(&stim, 0, sizeof(stim));
            snprintf(stim.name, sizeof(stim.name), "STIMPAK");
            stim.kind = FNV_ITEM_AID; stim.quantity = 1; stim.value = 75;
            fnv_inv_add(&s->inventory, &stim);
            rpg_add_faction_rep(s, FNV_FAC_GOODSPRINGS, 15, 0);
        }
    }

    d->reveal_chars = 0.0f;
    if (opt.closes && passed) {
        d->active = 0;
        audio_stop_voice();
    } else {
        audio_play_voice_for_actor(d->speaker);
    }
}

void dialogue_update(EngineState *s, const InputState *in, float dt) {
    DialogueState *d = &s->dialogue;
    if (!d->active) return;
    d->reveal_chars += dt * 48.0f;
    if (in->part_next && d->option_count > 0) {
        d->selected = (d->selected + 1) % d->option_count;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->part_prev && d->option_count > 0) {
        d->selected = (d->selected + d->option_count - 1) % d->option_count;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->interact_pressed || in->fire_pressed) dialogue_select_option(s, d->selected);
    if (in->vats_pressed || in->pipboy_pressed) { d->active = 0; audio_stop_voice(); }
}
