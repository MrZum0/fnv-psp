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
    d->reveal_chars = 28.0f;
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

    /* 1d. AMBASSADOR CROCKER (NCR Embassy on the Strip + Beyond the Beef!) */
    if (strstr(a->name, "CROCKER")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Courier Six! Word of your deeds reached the Strip. We also heard Ted Gunderson vanished at the Ultra-Luxe!");
        add_opt(d, "Resolve 'Beyond the Beef' & rescue Ted Gunderson (+350C)",
                "Incredible work exposing Mortimer! The Strip and the NCR are in your debt!", 1, 35, 0, 9, 2);
        add_opt(d, "How does the NCR view Mr. House and the Strip?",
                "We want Hoover Dam and New Vegas under the Two-Headed Bear. Stay on the Republic's good side.", 1, 30, 0, 3, 0);
        add_opt(d, "I'll keep the NCR in mind.", "The Republic thanks you, Courier.", 0, 0, 1, 0, 0);
        return;
    }

    /* 1e. CHOMPS LEWIS (Sloan / Quarry Road + Vault 19 Powder Gangers!) */
    if (strstr(a->name, "CHOMPS")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hold up, traveler! Quarry Junction has Deathclaws, and escaped Powder Gangers holed up in Vault 19 nearby!");
        add_opt(d, "Resolve Vault 19 Powder Ganger standoff (Speech/Repair)",
                "You got the Vault 19 gang to surrender peacefully?! Take these caps, Courier!", 1, 30, 0, 9, 11);
        add_opt(d, "Thanks for the warning, Chomps. Any spare supplies?",
                "Take a Stimpak. If you still push north to Vegas, keep V.A.T.S. ready!", 0, 0, 0, 3, 0);
        add_opt(d, "I can handle myself.", "Don't say I didn't warn ya!", 0, 0, 1, 0, 0);
        return;
    }

    /* 1f. ALL 7 ADDITIONAL ICONIC COMPANIONS (ED-E, Veronica, Cass, Arcade, Raul, Lily, Rex) */
    if (strstr(a->name, "ED-E")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "<BEEP-BOOP!> Enclave Eyebot ED-E diagnostic online. Optical sensors and zap laser awaiting Courier command!");
        add_opt(d, "Repair & Recruit ED-E as Companion (Enhanced Sensors!)",
                "<HAPPY CHIRP!> ED-E is now following you! Open Companion Wheel anytime!", 0, 0, 1, 8, COMP_EDE);
        add_opt(d, "Unlock Enclave armor & zap laser upgrade (ED-E My Love)",
                "<TRIUMPHANT FANFARE!> Enclave firmware unlocked! ED-E upgraded!", 5, 30, 1, 9, 15);
        add_opt(d, "Stand by, ED-E.", "<LOW HUM...>", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "VERONICA")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hey! Name's Veronica. Tired of sitting around the 188 Trading Post - got room for a Power Fist and a Scribe?");
        add_opt(d, "Come with me, Veronica! (Companion: Scribe Workbench)",
                "Awesome! Just keep me supplied with dresses and punchable targets!", 0, 0, 1, 8, COMP_VERONICA);
        add_opt(d, "Tell me about the Brotherhood bunker in Hidden Valley.",
                "Elder McNamara's got us locked down in Hidden Valley. Go talk to him!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "CASS")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Rose of Sharon Cassidy, Mojave Outpost. Lost my caravan to raiders and I'm itching to get back on the road.");
        add_opt(d, "Grab your Caravan Shotgun and join me, Cass! (Whiskey Rose)",
                "Shhh... we're hunting shitheads. Lead the way, Courier!", 0, 0, 1, 8, COMP_CASS);
        add_opt(d, "Play a friendly round of Mojave Caravan!",
                "Now you're talking! Deal 'em out!", 0, 0, 1, 10, 0);
        add_opt(d, "See you around the Outpost.", "Keep your powder dry.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "ARCADE")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Arcade Gannon, Followers of the Apocalypse. Freeside's short on medicine - maybe I can do more good out with you.");
        add_opt(d, "Join me, Arcade! (Companion: +20%% Healing & Plasma)",
                "Splendid. I'll keep my Plasma Defender charged and patch up your wounds.", 0, 0, 1, 8, COMP_ARCADE);
        add_opt(d, "Keep up the good work at Old Mormon Fort.", "Take care out there.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "RAUL")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Sure thing, boss. Old Raul Tejada's still handy with a wrench and a .44 Magnum if you need backup.");
        add_opt(d, "Let's get off Black Mountain! Join me, Raul! (-50%% Decay)",
                "Whatever you say, boss. My knees are already creaking, but I've got your back!", 0, 0, 1, 8, COMP_RAUL);
        add_opt(d, "Hang tight, Raul.", "I'll just sit here with my arthritis, boss.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "LILY")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hello, dearie! Grandma Lily is watching the bighorner herd. Do you need Grandma to protect you out there?");
        add_opt(d, "Come along, Grandma Lily! (Companion: Stealth Girl)",
                "Oh, wonderful! Leo says we're going to smash lots of bad people, dearie!", 0, 0, 1, 8, COMP_LILY);
        add_opt(d, "Take care of the bighorners, Lily.", "Don't forget to eat, dearie!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "REX")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "<WOOF!> Rex the Cyberdog tilts his glass brain-dome and barks eagerly, ready to track Mojave loot!");
        add_opt(d, "Good boy! Come with me, Rex! (Companion: Search & Mark)",
                "<HAPPY BARK!> Rex joins your party in the non-humanoid companion slot!", 0, 0, 1, 8, COMP_REX);
        add_opt(d, "Stay, boy.", "<SOFT WHINE>", 0, 0, 1, 0, 0);
        return;
    }

    /* 1g. FLAGSHIP SIDE QUEST & VAULT GIVERS (Pearl, McNamara, Hsu, Papa Khan, Marcus, Polatli) */
    if (strstr(a->name, "PEARL")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "You survived our artillery, outsider! Help the Boomers raise our B-29 bomber and we'll fly for you!");
        add_opt(d, "Raise the Lake Mead B-29 Bomber! (Complete Volare!)",
                "The Boomers are forever in your debt! Take Thump-Thump and our airborne support!", 0, 0, 0, 9, 0);
        add_opt(d, "Vent Vault 34 reactor & claim All-American Rifle!",
                "Reactor vented! You recovered Vault 34's legendary All-American Carbine!", 5, 30, 0, 9, 13);
        add_opt(d, "See you on the flight line, Pearl.", "Stay clear of the howitzers!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "MCNAMARA")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Elder McNamara of the Brotherhood of Steel. Help secure our Hidden Valley bunker and earn Power Armor training.");
        add_opt(d, "Complete BoS Mojave recon (Still in the Dark -> Power Armor!)",
                "Outstanding service! T-45d Power Armor & Tri-Beam Laser Rifle are yours, Paladin!", 5, 25, 0, 9, 1);
        add_opt(d, "Ad Victoriam, Elder.", "Keep our bunker's location secret.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "COLONEL HSU")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Colonel Hsu, Camp McCarran. Fiends Driver Nephi, Violet, Cook-Cook & Motor-Runner are terrorizing Vegas.");
        add_opt(d, "Track Three-Card Bounty & Vault 3 targets on Pip-Boy",
                "Eliminate Nephi, Cook-Cook & Motor-Runner right around McCarran, and Violet near El Dorado!", 0, 0, 1, 3, 0);
        add_opt(d, "I'll hunt those Fiends down.", "Good hunting, Courier.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "PAPA KHAN")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "I am Papa Khan of Red Rock Canyon. Caesar promises glory for the Great Khans - why shouldn't we join him?");
        add_opt(d, "Expose Caesar's betrayal & free the Khans (Oh My Papa)",
                "Damn Caesar... You speak truth. The Great Khans will forge our own destiny!", 1, 35, 0, 9, 7);
        add_opt(d, "Respect, Papa Khan.", "Walk strong, outsider.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "MARCUS")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Welcome to Jacobstown, human. Stay peaceful - and if you're brave, Vault 22's spore menace needs purging.");
        add_opt(d, "Purge Vault 22 spores & recover Dr. Keely's data!",
                "That green nightmare is finally contained! Take these caps with Jacobstown's thanks!", 5, 25, 0, 9, 12);
        add_opt(d, "Good to meet you, Marcus.", "Watch out for Nightstalkers.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "POLATLI")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Major Polatli, Camp Forlorn Hope. Our scouts also found strange Vault 11 sacrificial logs near El Dorado.");
        add_opt(d, "Decode Vault 11 Sacrificial Chamber mainframe logs!",
                "Chilling stuff... At least the Mojave knows Vault-Tec's truth. Take these NCR caps!", 5, 25, 0, 9, 10);
        add_opt(d, "Hold the line, Major.", "For the Republic.", 0, 0, 1, 0, 0);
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

    /* 7. CRAIG BOONE (Novac 1st Recon — One for My Baby + Recruitable Companion!) */
    if (strstr(a->name, "BOONE")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Keep your head down around Novac. I'm 1st Recon - watching US-95 from Dinky's mouth. Need a sniper?");
        add_opt(d, "Come with me, Boone! (Companion: Spotter +10%% VATS)",
                "I've got your six, Courier. Point me at Legion scum.", 0, 0, 1, 8, COMP_BOONE);
        add_opt(d, "Prove your marksmanship to earn Boone's 1st Recon Beret.",
                "Steady trigger finger. Take my spare 1st Recon Beret (+1 PER, +5%% Crit)!", 2, 45, 0, 4, 12);
        add_opt(d, "Stay sharp, Boone.", "Always.", 0, 0, 1, 0, 0);
        return;
    }

    /* 8. JOHNSON NASH (Primm Mojave Express — Main Story Lead + Caravan!) */
    if (strstr(a->name, "NASH")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Courier Six! You're alive! The checkered-suit fella headed east to Novac. Also got ED-E & a Caravan deck!");
        add_opt(d, "Novac it is. What was I carrying?",
                "A Platinum Chip bound for the New Vegas Strip. Follow the road east to Novac!", 0, 0, 0, 4, 3);
        add_opt(d, "Care for a game of 3-Lane Caravan?",
                "Sure thing, Courier! Ante up and let's deal Caravan!", 0, 0, 1, 10, 0);
        add_opt(d, "What happened to Primm?",
                "Escaped Convicts took the Bison Steve. Check Vikki & Vance - maybe Primm Slimm can be Sheriff.", 0, 0, 1, 0, 0);
        return;
    }

    /* 9. PRIMM SLIMM (Vikki & Vance — Sheriff + Playable Blackjack & Roulette!) */
    if (strstr(a->name, "SLIMM")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Howdy, partner! Welcome to the Vikki and Vance Casino! Yee-haw! Ready to try your luck?");
        add_opt(d, "Reprogram Primm Slimm as Primm's new Sheriff.",
                "SHERIFF PROTOCOL LOADED! Yee-haw! Primm is back under the law, partner!", 5, 25, 0, 4, 7);
        add_opt(d, "Play Vikki & Vance Blackjack!",
                "Step right up to the felt table, partner!", 0, 0, 1, 10, 1);
        add_opt(d, "Play Vikki & Vance Roulette!",
                "Spin that Mojave wheel, yee-haw!", 0, 0, 1, 10, 2);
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

    /* 10. SWANK (New Vegas Strip — Tops Entrance + Casino Games!) */
    if (strstr(a->name, "SWANK")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Welcome to The Tops, pal. Benny's right inside, or try our Blackjack and Roulette tables!");
        add_opt(d, "Play The Tops Blackjack! (High-Stakes Strip)",
                "Ring-a-ding-ding! Take a seat at the Tops Blackjack table!", 0, 0, 1, 10, 1);
        add_opt(d, "Play The Tops Roulette!",
                "Place your caps on red or black, baby!", 0, 0, 1, 10, 2);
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

    /* 12. RINGO (Goodsprings — Ghost Town Gunfight + Caravan Card Game!) */
    if (strstr(a->name, "RINGO")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Joe Cobb's Powder Gangers are hunting me! Help me defend Goodsprings - or fancy a hand of Caravan?");
        add_opt(d, "I'll rally Goodsprings and stop Joe Cobb's crew.",
                "Thank you, Courier! Talk to Chet, Easy Pete, and Trudy in the Saloon for backup!", 0, 0, 1, 4, 24);
        add_opt(d, "Teach me & play a hand of 3-Lane Caravan!",
                "Grab your cards, Courier! Build 2 of 3 lanes between 21 and 26!", 0, 0, 1, 10, 0);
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
                 "Welcome to Freeside! Help me settle this NCR relief tension (G.I. Blues) - and say hi to my dog Rex!");
        add_opt(d, "Broker Freeside & NCR peace! (Complete G.I. Blues)",
                "Thank ya, thank ya very much! Freeside's calmer already, and Rex likes you too!", 1, 30, 0, 9, 3);
        add_opt(d, "Tell me about Mick & Ralph's and the Strip Gate.",
                "Stock up across the street before passing the Securitron gate!", 0, 0, 1, 0, 0);
        return;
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
                 ? "Courier Six! Legate Lanius is massing across Hoover Dam. Ready to decide the fate of New Vegas?"
                 : "Ave, Courier. Caesar commands the final assault on Hoover Dam. Will you claim Vegas for the Legion?");
        add_opt(d, "Launch Act III: Second Battle of Hoover Dam! (NCR / House)",
                "All units to the Dam Crest! History is written today, Courier!", 0, 0, 1, 11,
                (s->story_mask & STORY_HOUSE_CHIP) ? 2 : ((s->story_mask & STORY_YESMAN_CHIP) ? 3 : 0));
        add_opt(d, "Claim Hoover Dam for Caesar's Legion! (Veni, Vidi, Vici)",
                "True to Caesar! The Bull marches across Hoover Dam!", 0, 0, 1, 11, 1);
        add_opt(d, "Pledge Act II war-chest alliance first.",
                "Your alliance is noted! Take these war-chest caps and stand ready!", 0, 0, 1, 4, 23);
        add_opt(d, "I'm still weighing my options.", "Choose wisely, Courier.", 0, 0, 1, 0, 0);
        return;
    } else if (strstr(a->name, "LANIUS")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "I am Legate Lanius, Monster of the East. Speak your piece before the Dam runs red, Courier.");
        add_opt(d, "[SPEECH 75] The East cannot hold the West. Retreat & spare your men!",
                "Hmph... Your words carry the weight of logistics, Courier. The Legion withdraws to the East.", 1, 75, 1, 11,
                (s->story_mask & STORY_HOUSE_CHIP) ? 2 : ((s->story_mask & STORY_YESMAN_CHIP) ? 3 : 0));
        add_opt(d, "Draw your blade, Lanius! This ends on Hoover Dam!",
                "Then witness the wrath of Mars!", 0, 0, 1, 5, 0);
        return;
    } else if (strstr(a->name, "BARTON")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Geckos took over Goodsprings Source! Clear them out and grab the prospector stash by the spring.");
    } else if (strstr(a->name, "JOSHUA")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "I survived because the fire inside burned brighter than the fire around me. Help us stop the White Legs in Zion.");
        add_opt(d, "Drive back the White Legs & claim Joshua's Armor + .45 Auto!",
                "May Zion know peace under these canyon rains. Take A Light Shining in Darkness & my armor!", 0, 0, 1, 11, 6);
        add_opt(d, "Stay vigilant, Joshua.", "We cannot expect God to do all the work.", 0, 0, 1, 0, 0);
        return;
    } else if (strstr(a->name, "KLEIN") || strstr(a->name, "DR. 0") || strstr(a->name, "DR. DALA")) {
        if (strstr(a->name, "DR. 0")) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "IT IS ZERO - WITH A SLASH THROUGH IT! Not 'O'! Dr. Klein wants you to calibrate the Sink AIs!");
        } else if (strstr(a->name, "DR. DALA")) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Ooh, such fascinating teddy-bear breathing noises, little lobotomite! Help the Think Tank defeat Mobius!");
        } else {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "AHA! A LOBOTOMITE! Defeat Dr. Mobius's X-42 Robo-Scorpion or calibrate the Sink AIs to reclaim your brain!");
        }
        add_opt(d, "[SCIENCE 40] Calibrate Big MT Sink AIs & claim LAER + Stealth Suit!",
                "MAGNIFICENT SCIENCE! Your brain is restored and the LAER + Stealth Suit Mk II are yours!", 5, 40, 1, 11, 7);
        add_opt(d, "I'll dismantle that Robo-Scorpion myself.", "FOR SCIENCE!", 0, 0, 1, 0, 0);
        return;
    } else if (strstr(a->name, "DEAN")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Finding the Sierra Madre isn't the hard part, partner. It's letting go. Disable the Collar Speaker first!");
        add_opt(d, "Disable Bomb Collar Radio Speaker (Stop Collar Beeping!)",
                "Quiet at last! Now breach the Sierra Madre Vault with me, partner!", 0, 0, 0, 11, 4);
        add_opt(d, "Breach Sierra Madre Vault & haul out the 37 Gold Bars!",
                "Jackpot! 37 Gold Bars, Assassin Suit & Holorifle are yours! Let's leave this Cloud!", 0, 0, 1, 11, 5);
        add_opt(d, "Watch the Toxic Cloud, Dean.", "Always do, partner.", 0, 0, 1, 0, 0);
        return;
    } else if (strstr(a->name, "ULYSSES")) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Courier Six. You walked the Divide and bore the Bear and Bull. Speak before the missiles wake.");
        add_opt(d, "[SPEECH 60] Stand down, Ulysses. Let ED-E disarm the Divide missiles.",
                "Maybe the Old World can stay buried... Take Red Glare & my Duster, Courier.", 1, 60, 1, 11, 9);
        add_opt(d, "Then we fight beneath the Silo, Ulysses!",
                "History remembers who walks away from the Divide!", 0, 0, 1, 5, 0);
        return;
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
    if (opt.action == 8) {
        d->active = 0;
        companion_recruit(s, (int)opt.story_beat);
        return;
    }
    if (opt.action == 10) {
        d->active = 0;
        int cid = (s->current_zone == ZONE_STRIP || s->current_interior == INT_THE_TOPS) ? 2 :
                  (s->current_zone == ZONE_PRIMM || s->current_interior == INT_VIKKI_VANCE) ? 0 : 1;
        const char *venue = (cid == 2) ? "THE TOPS CASINO" : (cid == 0 ? "VIKKI & VANCE" : "MOJAVE CARAVAN");
        CasinoGameKind k = (opt.story_beat == 1) ? CASINO_BLACKJACK :
                           (opt.story_beat == 2) ? CASINO_ROULETTE :
                           (opt.story_beat == 3) ? CASINO_SLOTS : CASINO_CARAVAN;
        casino_open(s, k, cid, venue);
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
        } else if (opt.action == 9) {
            uint32_t bit2 = (1u << opt.story_beat);
            quest_on_story2_beat(s, bit2);
        } else if (opt.action == 11) {
            uint32_t bit3 = (1u << opt.story_beat);
            quest_on_story3_beat(s, bit3);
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

    d->reveal_chars = 28.0f;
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
    d->reveal_chars += dt * 180.0f;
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
