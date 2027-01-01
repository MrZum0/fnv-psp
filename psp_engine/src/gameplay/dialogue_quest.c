#include "engine_v2.h"

#include <stdio.h>
#include <string.h>

enum {
    DACT_CLOSE        = 0,
    DACT_NEXT_NODE    = 1,
    DACT_HEAL         = 2,
    DACT_IMPLANT_BASE = 10, /* 10..18 map 1-to-1 to FNV2_IMPLANT_STR..FNV2_IMPLANT_MONOCYTE! */
    DACT_USANAGI_PAGE = 25,
    DACT_QUEST_ADV    = 30,
    DACT_ENDING       = 40
};

#define FNV2_FORM_NPC_YES_MAN  0x00116AD6u
#define FNV2_FORM_NPC_ELIJAH   0x010012C7u
#define FNV2_FORM_NPC_GRAHAM   0x0200894Du
#define FNV2_FORM_NPC_KLEIN    0x030091E2u
#define FNV2_FORM_NPC_ULYSSES  0x040042A1u

void gameplay_set_quest_stage(EngineV2 *e, uint32_t quest_fid, uint16_t stage, int completed) {
    if (!e || quest_fid == 0u) return;
    for (uint16_t i = 0; i < e->quest_count; i++) {
        if (e->quests[i].quest_form_id == quest_fid) {
            e->quests[i].stage = stage;
            e->quests[i].completed = (uint8_t)(completed ? 1 : 0);
            return;
        }
    }
    if (e->quest_count < FNV2_MAX_QUEST_SLOTS) {
        Fnv2QuestRuntime *qr = &e->quests[e->quest_count++];
        qr->quest_form_id = quest_fid;
        qr->stage = stage; qr->active = 1u;
        qr->completed = (uint8_t)(completed ? 1 : 0);
    }
}

static void add_opt(DialogueState *d, const char *txt, uint8_t skill, uint8_t req,
                    uint16_t action, uint32_t next_node, uint32_t info_fid) {
    if (d->opt_count >= 5) return;
    DialOption *o = &d->opts[d->opt_count++];
    memset(o, 0, sizeof(*o));
    snprintf(o->text, sizeof(o->text), "%.63s", txt);
    o->skill_id = skill; o->skill_req = req;
    o->action_id = action; o->next_node = next_node; o->info_form_id = info_fid;
}

static void populate_usanagi_page(DialogueState *d, uint32_t page) {
    d->opt_count = 0;
    d->selected = 0;
    d->node_id = page;
    if (page == 0u) {
        snprintf(d->npc_line, sizeof(d->npc_line),
                 "Welcome to the New Vegas Medical Clinic. Choose from all 9 cybernetic Implants (Page 1/3):");
        add_opt(d, "Strength Implant (+1 STR, 4000 Caps)",   0xFFu, 0, DACT_IMPLANT_BASE + FNV2_IMPLANT_STR, 0, 0);
        add_opt(d, "Perception Implant (+1 PER, 4000 Caps)", 0xFFu, 0, DACT_IMPLANT_BASE + FNV2_IMPLANT_PER, 0, 0);
        add_opt(d, "Endurance Implant (+1 END, 4000 Caps)",  0xFFu, 0, DACT_IMPLANT_BASE + FNV2_IMPLANT_END, 0, 0);
        add_opt(d, "More Implants (Page 2/3) ->",            0xFFu, 0, DACT_USANAGI_PAGE, 1u, 0);
        add_opt(d, "Goodbye, Doctor.",                       0xFFu, 0, DACT_CLOSE, 0, 0);
    } else if (page == 1u) {
        snprintf(d->npc_line, sizeof(d->npc_line),
                 "New Vegas Medical Clinic — Cognitive & Reflex Implants (Page 2/3):");
        add_opt(d, "Charisma Implant (+1 CHR, 4000 Caps)",     0xFFu, 0, DACT_IMPLANT_BASE + FNV2_IMPLANT_CHR, 0, 0);
        add_opt(d, "Intelligence Implant (+1 INT, 4000 Caps)", 0xFFu, 0, DACT_IMPLANT_BASE + FNV2_IMPLANT_INT, 0, 0);
        add_opt(d, "Agility Implant (+1 AGL, 4000 Caps)",      0xFFu, 0, DACT_IMPLANT_BASE + FNV2_IMPLANT_AGL, 0, 0);
        add_opt(d, "More Implants (Page 3/3) ->",              0xFFu, 0, DACT_USANAGI_PAGE, 2u, 0);
        add_opt(d, "Back to Page 1",                           0xFFu, 0, DACT_USANAGI_PAGE, 0u, 0);
    } else {
        snprintf(d->npc_line, sizeof(d->npc_line),
                 "New Vegas Medical Clinic — Specialty Combat Implants (Page 3/3):");
        add_opt(d, "Luck Implant (+1 LCK, 4000 Caps)",             0xFFu, 0, DACT_IMPLANT_BASE + FNV2_IMPLANT_LCK, 0, 0);
        add_opt(d, "Sub-Dermal Armor (+4 DT, 8000 Caps)",          0xFFu, 0, DACT_IMPLANT_BASE + FNV2_IMPLANT_SUBDERM, 0, 0);
        add_opt(d, "Monocyte Breeder (HP Regen, 12000 Caps)",      0xFFu, 0, DACT_IMPLANT_BASE + FNV2_IMPLANT_MONOCYTE, 0, 0);
        add_opt(d, "Patch me up (Full Health)",                    0xFFu, 0, DACT_HEAL, 0, 0);
        add_opt(d, "Goodbye, Doctor.",                             0xFFu, 0, DACT_CLOSE, 0, 0);
    }
}

static void hydrate_from_psto(EngineV2 *e, DialogueState *d, uint32_t speaker_fid) {
    for (uint32_t i = 0; i < e->dials_db_count; i++) {
        const Fnv2DialRec *dr = &e->dials_db[i];
        if (dr->speaker_form_id == speaker_fid && dr->response[0]) {
            snprintf(d->npc_line, sizeof(d->npc_line), "%.179s", dr->response);
            audio_play_voice_formid(e, dr->info_form_id, dr->voice_type_id);
            break;
        }
    }
}

void gameplay_open_dialogue(EngineV2 *e, uint32_t speaker_fid, const char *name) {
    if (!e) return;
    DialogueState *d = &e->dialogue;
    memset(d, 0, sizeof(*d));
    d->open = 1; d->speaker_form_id = speaker_fid;
    snprintf(d->speaker_name, sizeof(d->speaker_name), "%.31s", (name && name[0]) ? name : "Wastelander");

    if (speaker_fid == FNV2_FORM_NPC_USANAGI) {
        populate_usanagi_page(d, 0u);
    } else if (speaker_fid == FNV2_FORM_NPC_DOC_MITCHELL) {
        snprintf(d->npc_line, sizeof(d->npc_line),
                 "Whoa. Easy there. You've been out cold a couple of days now. Name's Doc Mitchell.");
        hydrate_from_psto(e, d, speaker_fid);
        add_opt(d, "Who dug me out of that grave?", 0xFFu, 0, DACT_NEXT_NODE, 1u, 0x00104C30u);
        add_opt(d, "[Medicine 25] My head feels fine. Ready to head out.", FNV2_SKILL_MEDICINE, 25, DACT_QUEST_ADV, 0x00104C1Cu, 0);
        add_opt(d, "Thanks Doc. I'm heading into Goodsprings.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    } else if (speaker_fid == FNV2_FORM_NPC_BENNY) {
        snprintf(d->npc_line, sizeof(d->npc_line),
                 "What in the goddamn...? Ring-a-ding-ding, baby. Let's talk business about the Platinum Chip.");
        add_opt(d, "[Speech 50] Hand over the Platinum Chip peacefully.", FNV2_SKILL_SPEECH, 50, DACT_QUEST_ADV, 0x00112201u, 0);
        add_opt(d, "You shot me in the head. Time to settle this.", 0xFFu, 0, DACT_NEXT_NODE, 2u, 0);
        add_opt(d, "We're not done yet, Benny.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    } else if (speaker_fid == FNV2_FORM_NPC_CAESAR) {
        snprintf(d->npc_line, sizeof(d->npc_line),
                 "Ave. True to Caesar. Enter my tent and learn how synthesis conquers the Mojave.");
        add_opt(d, "[Medicine 40] You're suffering from a brain tumor.", FNV2_SKILL_MEDICINE, 40, DACT_QUEST_ADV, 0x00121140u, 0);
        add_opt(d, "Tell me about the Securitron Vault below Fort Hill.", 0xFFu, 0, DACT_NEXT_NODE, 3u, 0);
        add_opt(d, "March on Hoover Dam for the Legion (Ending)", 0xFFu, 0, DACT_ENDING, 1u, 0);
        add_opt(d, "I'll consider your terms.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    } else if (speaker_fid == FNV2_FORM_NPC_YES_MAN) {
        snprintf(d->npc_line, sizeof(d->npc_line),
                 "Hi there! The Securitron army is primed and ready for the Second Battle of Hoover Dam!");
        add_opt(d, "Claim Hoover Dam for an Independent New Vegas (Ending)", 0xFFu, 0, DACT_ENDING, 2u, 0);
        add_opt(d, "Tell me about the Strip's factions.", 0xFFu, 0, DACT_NEXT_NODE, 4u, 0);
        add_opt(d, "Stand by, Yes Man.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    } else if (speaker_fid == FNV2_FORM_NPC_ELIJAH) {
        snprintf(d->npc_line, sizeof(d->npc_line), "Welcome to the Sierra Madre. Finding it is not the hard part... letting go is.");
        add_opt(d, "Begin the Gala Event (Dead Money)", 0xFFu, 0, DACT_QUEST_ADV, 0x010012D0u, 0);
        add_opt(d, "Leave.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    } else if (speaker_fid == FNV2_FORM_NPC_GRAHAM) {
        snprintf(d->npc_line, sizeof(d->npc_line), "We can't expect God to do all the work. Zion needs your help.");
        add_opt(d, "Defend Zion Canyon (Honest Hearts)", 0xFFu, 0, DACT_QUEST_ADV, 0x02008950u, 0);
        add_opt(d, "Farewell, Joshua.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    } else if (speaker_fid == FNV2_FORM_NPC_KLEIN) {
        snprintf(d->npc_line, sizeof(d->npc_line), "SILENCE, LOBOTOMITE! Welcome to the Think Tank at Big Mountain.");
        add_opt(d, "Recover your brain from Dr. Mobius (Old World Blues)", 0xFFu, 0, DACT_QUEST_ADV, 0x030091F0u, 0);
        add_opt(d, "Enough chatter.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    } else if (speaker_fid == FNV2_FORM_NPC_ULYSSES) {
        snprintf(d->npc_line, sizeof(d->npc_line), "Courier Six. Walk the Divide road and answer for the symbol you carry.");
        add_opt(d, "Confront Ulysses at the Temple (Lonesome Road)", 0xFFu, 0, DACT_QUEST_ADV, 0x040042B0u, 0);
        add_opt(d, "Step back.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    } else {
        snprintf(d->npc_line, sizeof(d->npc_line), "Patrolling the Mojave almost makes you wish for a nuclear winter.");
        hydrate_from_psto(e, d, speaker_fid);
        add_opt(d, "Tell me about the road to New Vegas.", 0xFFu, 0, DACT_NEXT_NODE, 5u, 0);
        add_opt(d, "See you around.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    }
    e->mode = MODE_DIALOGUE;
}

void gameplay_dialogue_choose(EngineV2 *e, int opt_idx) {
    if (!e || !e->dialogue.open || opt_idx < 0 || opt_idx >= e->dialogue.opt_count) return;
    DialogueState *d = &e->dialogue;
    DialOption chosen = d->opts[opt_idx];

    if (chosen.skill_id < FNV2_SKILL_COUNT && e->stats.skills[chosen.skill_id] < chosen.skill_req) {
        snprintf(d->npc_line, sizeof(d->npc_line), "[SKILL CHECK FAILED] You'll need more experience for that.");
        return;
    }
    if (chosen.action_id == DACT_USANAGI_PAGE) {
        populate_usanagi_page(d, chosen.next_node);
        return;
    }
    if (chosen.action_id >= DACT_IMPLANT_BASE && chosen.action_id < DACT_IMPLANT_BASE + FNV2_IMPLANT_COUNT) {
        uint32_t imp_id = (uint32_t)(chosen.action_id - DACT_IMPLANT_BASE);
        gameplay_install_implant(e, imp_id);
        d->open = 0; e->mode = MODE_PLAY;
        return;
    }
    if (chosen.action_id == DACT_HEAL) {
        e->stats.hp = e->stats.max_hp;
        engine_toast(e, "HEALTH RESTORED");
        d->open = 0; e->mode = MODE_PLAY;
    } else if (chosen.action_id == DACT_QUEST_ADV) {
        uint32_t qid = chosen.next_node ? chosen.next_node : 0x00104C1Cu;
        e->stats.xp += 50u;
        gameplay_set_quest_stage(e, qid, 50u, 0);
        engine_toast(e, "QUEST UPDATED (+50 XP)");
        d->open = 0; e->mode = MODE_PLAY;
    } else if (chosen.action_id == DACT_NEXT_NODE) {
        d->node_id = chosen.next_node;
        d->opt_count = 0; d->selected = 0;
        if (chosen.next_node == 1u) {
            snprintf(d->npc_line, sizeof(d->npc_line),
                     "A robot named Victor pulled you out of Goodsprings Cemetery. Follow Benny's trail south through Primm.");
        } else if (chosen.next_node == 2u) {
            snprintf(d->npc_line, sizeof(d->npc_line),
                     "Relax, baby. House wants that Chip, I want the Strip. Take it up with my Chairmen if you're feeling lucky.");
        } else if (chosen.next_node == 3u) {
            snprintf(d->npc_line, sizeof(d->npc_line),
                     "Beneath this hill sleeps House's underground Securitron bunker. Descend and destroy what lies inside.");
        } else if (chosen.next_node == 4u) {
            snprintf(d->npc_line, sizeof(d->npc_line),
                     "The Boomers, Great Khans, Brotherhood, and Omertas can all tip the balance at Hoover Dam!");
        } else {
            snprintf(d->npc_line, sizeof(d->npc_line),
                     "Head south past Primm and Nipton, then north through Novac and Boulder City to reach Vegas.");
        }
        add_opt(d, "Understood.", 0xFFu, 0, DACT_CLOSE, 0, 0);
    } else if (chosen.action_id == DACT_ENDING) {
        e->ending_choice = (uint8_t)chosen.next_node;
        gameplay_set_quest_stage(e, 0x00133F84u, 100u, 1);
        d->open = 0;
        e->mode = MODE_ENDING;
    } else {
        d->open = 0;
        e->mode = MODE_PLAY;
    }
}
