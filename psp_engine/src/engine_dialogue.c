#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*
 * Deep Fallout: New Vegas Multi-Turn Branching Story Dialogue, All 13 Skills,
 * Retail ESM Speaker-Matched `dialogue.pdlg` Injection & Pip-Boy Notes/Holotapes Codex (v0.19.0).
 */

#define MAX_PDLG_LINES 256
#define MAX_PDLG_CONDS 1024

typedef struct PdlgSpeakerLine {
    uint32_t info_form_id;
    uint32_t speaker_form_id;
    char     speaker_name[28];
    char     prompt[68];
    char     response[220];
    uint8_t  skill_id;
    uint8_t  skill_req;
    uint32_t first_cond;      /* Index into g_pdlg_conds[] */
    uint16_t cond_count;
    uint32_t disk_first_cond; /* File index during dialogue_load_pdlg() */
} PdlgSpeakerLine;

static PdlgSpeakerLine g_pdlg_lines[MAX_PDLG_LINES];
static int             g_pdlg_line_count = 0;
static FnvPspCtdaCond  g_pdlg_conds[MAX_PDLG_CONDS];
static int             g_pdlg_cond_count = 0;

static int str_contains_ci_local(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

/* ============================================================================
 * 12 CANONICAL COLLECTIBLE STORY NOTES & HOLOTAPES + RETAIL ESM NOTE/TERM LOADER
 * ============================================================================ */

typedef struct CanonicalNoteDef {
    uint32_t    form_id;
    uint8_t     is_terminal;
    const char *title;
    const char *body;
} CanonicalNoteDef;

static const CanonicalNoteDef kCanonicalNotes[NOTE_CANONICAL_COUNT] = {
    { 0x0010D55Au, 0, "Mojave Express Order #6",
      "DELIVERY ORDER #6: Carry one (1) Platinum Poker Chip from Primm directly to the North Strip Gate of New Vegas. Failure to deliver invokes punitive contract enforcement. Signed: Johnson Nash, Primm." },
    { 0x0010D55Bu, 0, "Goodsprings Grave Clue",
      "Recovered beside your shallow grave in Goodsprings Cemetery: crushed cigarette butts and a silver Tops Casino lighter dropped by a sharp-dressed man flanked by Great Khans." },
    { 0x0010E199u, 0, "Deputy Beagle's Holotape",
      "BEAGLE LOG: Caught Benny's crew passing through Primm heading east down Highway 95 toward Nipton and Novac. Khans called him 'the Chairman from The Tops.' Watch out for Convicts in the Bison Steve." },
    { 0x000F56F1u, 0, "Vulpes' Nipton Decree",
      "PROCLAMATION OF CAESAR'S LEGION: Nipton was weighed and found wanting. Tell the profligates at Mojave Outpost what you saw here - let the lesson of Nipton spread across the Mojave." },
    { 0x000F0C28u, 0, "Jeannie May's Bill of Sale",
      "LEDGER RECEIPT (LOCKED SAFE): Sold 1 adult female (Carla Boone) + unborn child to Legion slavers for 1,500 Caps. Signed: Jeannie May Crawford, Dino Dee-Lite Motel, Novac." },
    { 0x00104C22u, 0, "Benny's Tops Suite Note",
      "NOTE TO SELF: Yes Man is loaded in my Presidential Suite with Mr. House's network schematics. Once I crack the Platinum Chip into the Lucky 38, the Strip belongs to the Chairmen - ring-a-ding!" },
    { 0x00136169u, 0, "Mark of Caesar",
      "IMPERIAL SEAL OF CAESAR: By decree of the Son of Mars, all crimes against Caesar's Legion are forgiven. Present this Mark at Cottonwood Cove for safe passage to Caesar's Pavilion at The Fort." },
    { 0x0012A039u, 1, "House Securitron Dossier",
      "ROBCORPS / LUCKY 38 BRIEFING: Beneath Caesar's Fort Weather Station lies a pre-war vault housing hundreds of Securitrons. Inserting the Platinum Chip upgrades every unit to Mk II missile/laser OS." },
    { 0x01001055u, 0, "Vera Keyes' Audition Tape",
      "VERA KEYES HOLOTAPE: Sinclair built the Sierra Madre Vault as a trap, not a sanctuary. Father Elijah thinks he can claim the holograms and the gold - wait until he sees the Vault lock." },
    { 0x02001055u, 1, "Randall Clark's Survivalist Log",
      "ZION TERMINAL (JAN 2124): I watched the children arrive in the canyon. I leave them my rifle, my caches, and one rule: be gentle with each other, and fierce against anyone who brings war to Zion." },
    { 0x03001055u, 0, "Dr. Mobius's Broadcast",
      "FORBIDDEN ZONE LOG: I am not a monster. I altered the Think Tank's memories and built the X-42 Robo-Scorpion to keep Klein and the others inside Big MT so their experiments never ruin the Mojave." },
    { 0x04001055u, 0, "Ulysses' Divide Holotape",
      "HOPEVILLE LOG: You carried a package from Navarro bearing the Old World flag. You never even looked back as the Divide tore open beneath your boots. History is waiting at the Silo, Courier Six." }
};

void story_notes_init(EngineState *s) {
    if (!s) return;
    s->story_note_count = 0;
    s->notes_mask |= (1u << NOTE_MOJAVE_ORDER); /* Courier always wakes up with Mojave Express Order #6! */
    for (int i = 0; i < NOTE_CANONICAL_COUNT && s->story_note_count < MAX_STORY_NOTES; i++) {
        StoryNoteRam *n = &s->story_notes[s->story_note_count++];
        memset(n, 0, sizeof(*n));
        n->canonical_id = (uint8_t)i;
        n->is_terminal = kCanonicalNotes[i].is_terminal;
        n->is_retail_esm = 0;
        n->form_id = kCanonicalNotes[i].form_id;
        n->unlocked = (s->notes_mask & (1u << (unsigned)i)) ? 1u : 0u;
        snprintf(n->title, sizeof(n->title), "%.39s", kCanonicalNotes[i].title);
        snprintf(n->body, sizeof(n->body), "%.219s", kCanonicalNotes[i].body);
    }
}

void story_notes_unlock(EngineState *s, int canonical_id) {
    if (!s || canonical_id < 0 || canonical_id >= NOTE_CANONICAL_COUNT) return;
    uint32_t bit = (1u << (unsigned)canonical_id);
    int newly = ((s->notes_mask & bit) == 0);
    s->notes_mask |= bit;
    for (int i = 0; i < s->story_note_count; i++) {
        if (!s->story_notes[i].is_retail_esm && s->story_notes[i].canonical_id == (uint8_t)canonical_id) {
            s->story_notes[i].unlocked = 1;
            if (newly) {
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                         "NOTE ADDED: %.28s", s->story_notes[i].title);
                s->vats.banner_timer = 1.9f;
            }
            break;
        }
    }
}

int story_notes_has(const EngineState *s, int canonical_id) {
    if (!s || canonical_id < 0 || canonical_id >= NOTE_CANONICAL_COUNT) return 0;
    return (s->notes_mask & (1u << (unsigned)canonical_id)) ? 1 : 0;
}

static const char *ptxt_get(const uint8_t *blob, const uint32_t *offsets,
                            uint32_t count, uint32_t blob_sz, uint32_t id) {
    if (!blob || !offsets || id >= count) return NULL;
    uint32_t off = offsets[id];
    if (off >= blob_sz) return NULL;
    return (const char *)(blob + off);
}

void story_notes_load_pnot(EngineState *s, const char *pnot_path,
                           const uint8_t *str_blob, const uint32_t *str_offsets,
                           uint32_t str_count, uint32_t str_blob_sz) {
    if (!s || !pnot_path) return;
    FILE *fp = fopen(pnot_path, "rb");
    if (!fp) return;
    FnvPspPnotHeader nh;
    if (fread(&nh, 1, sizeof(nh), fp) != sizeof(nh) ||
        nh.magic != FNVPSP_MAGIC_PNOT || nh.version != FNVPSP_FMT_VERSION) {
        fclose(fp);
        return;
    }
    s->manifest.story_note_count = nh.note_count;
    uint32_t scan = nh.note_count > 512u ? 512u : nh.note_count;
    for (uint32_t i = 0; i < scan && s->story_note_count < MAX_STORY_NOTES; i++) {
        FnvPspStoryNoteEntry ent;
        if (fread(&ent, 1, sizeof(ent), fp) != sizeof(ent)) break;
        const char *title = ptxt_get(str_blob, str_offsets, str_count, str_blob_sz, ent.title_str_id);
        const char *body  = ptxt_get(str_blob, str_offsets, str_count, str_blob_sz, ent.body_str_id);
        if (!title || !title[0] || !body || !body[0]) continue;

        /* Avoid duplicates by title */
        int dup = 0;
        for (int k = 0; k < s->story_note_count; k++) {
            if (strcasecmp(s->story_notes[k].title, title) == 0) { dup = 1; break; }
        }
        if (dup) continue;

        StoryNoteRam *n = &s->story_notes[s->story_note_count++];
        memset(n, 0, sizeof(*n));
        n->unlocked = 1;
        n->is_terminal = ent.is_terminal ? 1u : 0u;
        n->is_retail_esm = 1;
        n->canonical_id = 255;
        n->form_id = ent.form_id;
        snprintf(n->title, sizeof(n->title), "%.39s", title);
        snprintf(n->body, sizeof(n->body), "%.219s", body);
    }
    fclose(fp);
}

/* ============================================================================
 * ALL 13 ORIGINAL FNV DIALOGUE SKILLS + RETAIL `dialogue.pdlg` SPEAKER LOADER
 * ============================================================================ */

void dialogue_init(EngineState *s) {
    memset(&s->dialogue, 0, sizeof(s->dialogue));
    g_pdlg_line_count = 0;
    g_pdlg_cond_count = 0;
    story_notes_init(s);
}

const char *dialogue_skill_name(uint8_t skill_id) {
    switch (skill_id) {
        case 1:  return "SPEECH";
        case 2:  return "GUNS";
        case 3:  return "MEDICINE";
        case 4:  return "BARTER";
        case 5:  return "SCIENCE";
        case 6:  return "REPAIR";
        case 7:  return "ENERGY";
        case 8:  return "EXPLOSIVES";
        case 9:  return "LOCKPICK";
        case 10: return "MELEE";
        case 11: return "SNEAK";
        case 12: return "SURVIVAL";
        case 13: return "UNARMED";
        default: return "";
    }
}

int dialogue_player_skill_value(const FnvActorStats *st, uint8_t skill_id) {
    if (!st) return 0;
    switch (skill_id) {
        case 1:  return st->speech_skill;
        case 2:  return st->guns_skill;
        case 3:  return st->medicine_skill;
        case 4:  return st->barter_skill;
        case 5:  return st->science_skill;
        case 6:  return st->repair_skill;
        case 7:  return st->energy_skill;
        case 8:  return st->explosives_skill;
        case 9:  return st->lockpick_skill;
        case 10: return st->melee_skill;
        case 11: return st->sneak_skill;
        case 12: return st->survival_skill;
        case 13: return st->unarmed_skill;
        default: return 0;
    }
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

    g_pdlg_line_count = 0;
    int speaker_matched = 0;
    uint32_t scan = dh.line_count > 4096u ? 4096u : dh.line_count;
    for (uint32_t i = 0; i < scan && g_pdlg_line_count < MAX_PDLG_LINES; i++) {
        FnvPspDlgLine ln;
        if (fread(&ln, 1, sizeof(ln), fp) != sizeof(ln)) break;
        const char *txt = ptxt_get(str_blob, str_offsets, str_count, str_blob_sz, ln.text_str_id);
        const char *prm = ptxt_get(str_blob, str_offsets, str_count, str_blob_sz, ln.prompt_str_id);
        if (!txt || strlen(txt) < 10) continue;

        char spk_name[28] = "";
        if (ln.speaker_form_id != 0u) {
            const AssetMapEntryRam *am = assets_lookup_form(s, ln.speaker_form_id);
            AssetMapEntryRam disk_am;
            if (!am && assets_lookup_form_disk(s, ln.speaker_form_id, &disk_am) == 0) am = &disk_am;
            if (am && am->name[0]) {
                snprintf(spk_name, sizeof(spk_name), "%.27s", am->name);
                speaker_matched++;
            }
        }
        /* Prioritize speaker-matched retail lines; keep up to 4 generic lines as fallback */
        if (!spk_name[0] && g_pdlg_line_count >= 4) continue;

        PdlgSpeakerLine *dst = &g_pdlg_lines[g_pdlg_line_count++];
        memset(dst, 0, sizeof(*dst));
        dst->info_form_id = ln.form_id;
        dst->speaker_form_id = ln.speaker_form_id;
        snprintf(dst->speaker_name, sizeof(dst->speaker_name), "%.27s", spk_name);
        snprintf(dst->prompt, sizeof(dst->prompt), "%.67s",
                 (prm && prm[0]) ? prm : "Tell me more about what's happening here.");
        snprintf(dst->response, sizeof(dst->response), "%.219s", txt);
        dst->skill_id = ln.skill_id;
        dst->skill_req = ln.skill_req;
        dst->disk_first_cond = ln.first_cond;
        dst->cond_count = ln.cond_count;
    }
    s->dialogue.loaded_speaker_lines = speaker_matched;

    /* Hydrate authentic retail ESM QUST NNAM/CNAM journal logs straight into active quests! */
    long qlog_off = (long)sizeof(FnvPspPdlgHeader) +
                    (long)dh.topic_count * (long)sizeof(FnvPspDlgTopic) +
                    (long)dh.line_count * (long)sizeof(FnvPspDlgLine);
    if (dh.quest_log_count > 0 && fseek(fp, qlog_off, SEEK_SET) == 0) {
        uint32_t qscan = dh.quest_log_count > 2048u ? 2048u : dh.quest_log_count;
        for (uint32_t i = 0; i < qscan; i++) {
            FnvPspQuestLogEntry ql;
            if (fread(&ql, sizeof(ql), 1, fp) != 1) break;
            const char *qt = ptxt_get(str_blob, str_offsets, str_count, str_blob_sz, ql.text_str_id);
            if (qt && qt[0]) quest_hydrate_log_entry(s, ql.quest_form_id, ql.is_objective, qt);
        }
    }

    /* Format v3: load trailing retail ESM CTDA conditions for kept dialogue lines */
    g_pdlg_cond_count = 0;
    long cond_off = qlog_off + (long)dh.quest_log_count * (long)sizeof(FnvPspQuestLogEntry);
    if (dh.cond_count > 0u) {
        for (int i = 0; i < g_pdlg_line_count; i++) {
            PdlgSpeakerLine *pl = &g_pdlg_lines[i];
            if (pl->cond_count == 0u || pl->disk_first_cond >= dh.cond_count) {
                pl->first_cond = 0u;
                pl->cond_count = 0u;
                continue;
            }
            uint32_t avail = dh.cond_count - pl->disk_first_cond;
            uint16_t want = pl->cond_count;
            if (want > avail) want = (uint16_t)avail;
            if (g_pdlg_cond_count + (int)want > MAX_PDLG_CONDS) {
                pl->first_cond = 0u;
                pl->cond_count = 0u;
                continue;
            }
            long entry_off = cond_off + (long)pl->disk_first_cond * (long)sizeof(FnvPspCtdaCond);
            if (fseek(fp, entry_off, SEEK_SET) == 0 &&
                fread(&g_pdlg_conds[g_pdlg_cond_count], sizeof(FnvPspCtdaCond), want, fp) == want) {
                pl->first_cond = (uint32_t)g_pdlg_cond_count;
                pl->cond_count = want;
                g_pdlg_cond_count += (int)want;
            } else {
                pl->first_cond = 0u;
                pl->cond_count = 0u;
            }
        }
    } else {
        for (int i = 0; i < g_pdlg_line_count; i++) {
            g_pdlg_lines[i].first_cond = 0u;
            g_pdlg_lines[i].cond_count = 0u;
        }
    }
    fclose(fp);
}

/* ============================================================================
 * MULTI-TURN BRANCHING DIALOGUE TREE BUILDER
 * ============================================================================ */

static void add_opt_ex(DialogueState *d, const char *prompt, const char *resp,
                       uint8_t skill_id, uint8_t skill_req, uint8_t closes,
                       uint8_t action, uint8_t story_beat, uint8_t next_node, uint8_t note_unlock) {
    if (d->option_count >= MAX_DLG_CHOICES) return;
    DlgOptionRam *o = &d->options[d->option_count++];
    memset(o, 0, sizeof(*o));
    snprintf(o->prompt, sizeof(o->prompt), "%.67s", prompt);
    snprintf(o->response, sizeof(o->response), "%.219s", resp);
    o->skill_id = skill_id;
    o->skill_req = skill_req;
    o->closes = closes;
    o->action = action;
    o->story_beat = story_beat;
    o->next_node = next_node;
    o->note_unlock = note_unlock;
}

static void add_opt(DialogueState *d, const char *prompt, const char *resp,
                    uint8_t skill_id, uint8_t skill_req, uint8_t closes,
                    uint8_t action, uint8_t story_beat) {
    add_opt_ex(d, prompt, resp, skill_id, skill_req, closes, action, story_beat, 0, 0);
}

/* Inject speaker-matched retail `dialogue.pdlg` v3 lines filtered by runtime CTDA conditions! */
static void inject_retail_speaker_line(const EngineState *s, DialogueState *d, const ActorEntity *speaker) {
    if (!s || !d || !speaker || !speaker->name[0] || d->option_count >= MAX_DLG_CHOICES) return;
    int injected = 0;
    for (int i = 0; i < g_pdlg_line_count && injected < 3 && d->option_count < MAX_DLG_CHOICES - 1; i++) {
        const PdlgSpeakerLine *pl = &g_pdlg_lines[i];
        int match = 0;
        if (pl->speaker_form_id != 0u &&
            (speaker->base_form_id == pl->speaker_form_id || speaker->ref_form_id == pl->speaker_form_id)) {
            match = 1;
        } else if (pl->speaker_name[0] &&
                   (str_contains_ci_local(speaker->name, pl->speaker_name) ||
                    str_contains_ci_local(pl->speaker_name, speaker->name))) {
            match = 1;
        }
        if (!match) continue;
        if (pl->cond_count > 0u &&
            (int)(pl->first_cond + pl->cond_count) <= g_pdlg_cond_count) {
            if (!ctda_eval_conditions(s, speaker, &g_pdlg_conds[pl->first_cond], (int)pl->cond_count)) {
                continue;
            }
        }
        /* Avoid adding duplicate prompt */
        int dup = 0;
        for (int k = 0; k < d->option_count; k++) {
            if (strcmp(d->options[k].prompt, pl->prompt) == 0) { dup = 1; break; }
        }
        if (dup) continue;
        add_opt_ex(d, pl->prompt, pl->response, pl->skill_id, pl->skill_req, 0, 3, 0, 0, 0);
        if (d->option_count > 0) {
            d->options[d->option_count - 1].info_form_id = pl->info_form_id;
        }
        injected++;
    }
}

static void populate_station_dialogue(EngineState *s, int station_kind, int node_id) {
    DialogueState *d = &s->dialogue;
    d->option_count = 0;
    d->selected = 0;
    d->node_id = node_id;

    if (station_kind == 9) {
        /* ACT II PIVOT: Securitron Vault Terminal beneath Caesar's Fort Weather Station! */
        snprintf(d->speaker, sizeof(d->speaker), "SECURITRON VAULT");
        if (s->securitron_vault_state == 1) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "ROBCORPS BUNKER STATUS: SECURITRON MK II OS ONLINE. HUNDREDS OF MISSILE-ARMED UNITS AWAIT COMMAND AT HOOVER DAM.");
            add_opt(d, "Disconnect from Securitron Vault Console.", "Returning to Caesar's Fort.", 0, 0, 1, 0, 0);
        } else if (s->securitron_vault_state == 2) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "ROBCORPS BUNKER STATUS: REACTOR MELTDOWN COMPLETE. MR. HOUSE'S UNDERGROUND SECURITRON ARMY IS DESTROYED.");
            add_opt(d, "Disconnect from Securitron Vault Console.", "Caesar will be pleased.", 0, 0, 1, 0, 0);
        } else if (node_id == 0) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "ROBCORPS WEATHER STATION SUB-LEVEL: Platinum Chip slot detected. Mr. House & Yes Man want the Securitron Army upgraded; Caesar ordered you to destroy the reactor.");
            add_opt_ex(d, "Insert Platinum Chip -> UPGRADE Securitron Mk II Army!",
                       "PLATINUM CHIP ACCEPTED! Mk II missile launchers, gatling lasers & auto-repair firmware uploaded across the entire Securitron army!",
                       0, 0, 1, 14, 1, 0, NOTE_HOUSE_DOSSIER + 1);
            add_opt_ex(d, "Overload Bunker Reactor -> DESTROY Securitron Vault (Caesar)!",
                       "REACTOR OVERLOAD INITIATED! Explosions echo beneath The Fort - Mr. House's secret army is gone! Caesar's Legion is triumphant!",
                       0, 0, 1, 14, 2, 0, 0);
            add_opt_ex(d, "Inspect bunker telemetry before deciding.",
                       "Telemetry shows 400+ dormant Securitron chassis wired straight into the Lucky 38 command network. Whoever controls this vault shapes Hoover Dam.",
                       0, 0, 0, 13, 0, 1, NOTE_HOUSE_DOSSIER + 1);
            add_opt(d, "Step back from the terminal for now.", "Console standby.", 0, 0, 1, 0, 0);
        } else {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "VAULT TELEMETRY: Upgrading empowers Mr. House OR Independent Yes Man at Hoover Dam. Destroying fulfills Caesar's direct order and secures Legion favor.");
            add_opt_ex(d, "UPGRADE Securitron Mk II Army (House / Yes Man)!",
                       "MK II UPGRADE COMPLETE! Hundreds of armored Securitrons power up in unison!", 0, 0, 1, 14, 1, 0, 0);
            add_opt_ex(d, "DESTROY the Securitron Vault (Caesar's Legion)!",
                       "VAULT REACTOR SHATTERED! Report back to Caesar in his Pavilion!", 0, 0, 1, 14, 2, 0, 0);
            add_opt_ex(d, "Back to main console.", "Returning to main terminal prompt.", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }

    if (station_kind == 10) {
        /* DEAD MONEY CLIMAX: Father Elijah Hologram & Sierra Madre Vault Lock! */
        snprintf(d->speaker, sizeof(d->speaker), "FATHER ELIJAH (HOLO)");
        if (s->elijah_fate > 0) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     s->elijah_fate == 1
                     ? "VAULT LOG: Father Elijah's frantic radio static echoes behind the sealed Sierra Madre Vault door. You walked out with the treasure."
                     : "VAULT LOG: Father Elijah's Gauss Rifle lies silent on the Vault floor. The Sierra Madre's ghost has been laid to rest.");
            add_opt(d, "Leave Vault Terminal.", "Exiting Sierra Madre terminal.", 0, 0, 1, 0, 0);
        } else {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "ELIJAH: 'You actually cracked Sinclair's Vault, Courier! Step aside - the Sierra Madre's holograms and Cloud will wipe the slate clean!'");
            add_opt_ex(d, "Lure Elijah inside & SEAL THE VAULT DOOR FOREVER!",
                       "VAULT LOCK ENGAGED! Elijah slams the glass as the Vault seals him inside forever - while you walk out with 37 Gold Bars & Holorifle!",
                       11, 30, 1, 15, 1, 0, NOTE_VERA_TAPE + 1);
            add_opt_ex(d, "Talk Elijah down into coming to the Vault alone, then trap him!",
                       "Your words draw Elijah right past the turrets! The Vault slams shut behind him - 37 Gold Bars & Assassin Suit are yours!",
                       1, 40, 1, 15, 1, 0, NOTE_VERA_TAPE + 1);
            add_opt_ex(d, "Fight Father Elijah head-on and claim the 37 Gold Bars!",
                       "You overload Elijah's Vault turrets, defeat the rogue Elder, and haul out the 37 Gold Bars + Holorifle!",
                       0, 0, 1, 15, 2, 0, NOTE_VERA_TAPE + 1);
            add_opt(d, "Step back and disable the Collar Speaker first.", "ELIJAH: 'Don't keep me waiting, Courier.'", 0, 0, 1, 0, 0);
        }
        return;
    }
}

static void populate_actor_node(EngineState *s, int actor_idx, int node_id, int keep_subtitle) {
    if (actor_idx < 0 || actor_idx >= s->enemy_count) return;
    const ActorEntity *a = &s->enemies[actor_idx];
    DialogueState *d = &s->dialogue;
    d->option_count = 0;
    d->selected = 0;
    d->node_id = node_id;

    /* 1. DOC MITCHELL (Multi-Turn Canonical Awakening + Clinic Medicine Check + Vigor Tester) */
    if ((a->is_doctor && !strstr(a->name, "USANAGI")) || strstr(a->name, "DOC MITCHELL")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Whoa, easy there! You've been out cold a couple of days. Pulled two 9mm slugs from your skull. Take your Pip-Boy 3000 and Mojave Express Order #6.");
            }
            add_opt_ex(d, "Who shot me? How did I end up here?",
                       "That robot Victor dug you right out of Goodsprings Cemetery! Talk to him and Sunny Smiles outside - they saw the checkered-suit man head south.",
                       0, 0, 0, 4, 0, 1, NOTE_MOJAVE_ORDER + 1);
            add_opt(d, "Doc, can you patch my HP, limbs, and rads?",
                    "All patched up! Health, limbs, and radiation cleared.", 0, 0, 0, 2, 0);
            add_opt(d, "Use Vit-o-Matic Vigor Tester (Full S.P.E.C.I.A.L./Traits)",
                    "Step right up to the Vigor Tester, Courier. Let's check your vitals!", 0, 0, 1, 7, 10);
            add_opt_ex(d, "Tell me about Goodsprings & any spare medical gear.",
                       "Quiet mining town - though Powder Gangers have been eyeing Prospector Saloon lately. Anything else you need before heading out?",
                       0, 0, 0, 13, 0, 2, 0);
            inject_retail_speaker_line(s, d, a);
            if (d->option_count < MAX_DLG_CHOICES) {
                add_opt(d, "Thanks Doc. I'm ready for the Mojave.", "Take care out there, Courier.", 0, 0, 1, 0, 0);
            }
        } else if (node_id == 1) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Victor brought you in barely breathing. Folks say a fella in a checkered suit and some Great Khans left you in Goodsprings Cemetery.");
            }
            add_opt_ex(d, "Check the Goodsprings Cemetery grave for clues.",
                       "Good idea - check the shallow grave up on Cemetery hill for anything those ambushers dropped!",
                       0, 0, 0, 13, 0, 0, NOTE_CEMETERY_CLUE + 1);
            add_opt(d, "I'll ask Victor and Sunny Smiles outside.",
                    "Step out the south door into Goodsprings. Sunny's usually over by Prospector Saloon.", 0, 0, 1, 4, 0);
            add_opt_ex(d, "Back to other questions.", "Sure thing, Courier. What else?", 0, 0, 0, 13, 0, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Trudy runs Prospector Saloon, Chet runs the General Store, and Easy Pete sits out front. Keep your Pip-Boy handy.");
            }
            add_opt_ex(d, "Can you spare extra Stimpaks for the road?",
                       "You know your field medicine! Here's 2 extra Stimpaks and a Doctor's Bag from my cabinet.",
                       3, 25, 0, 12, 23, 0, 0);
            add_opt_ex(d, "Back to main questions.", "Anything else on your mind, Courier?", 0, 0, 0, 13, 0, 0, 0);
            add_opt(d, "I'm heading out into Goodsprings.", "Good luck out there.", 0, 0, 1, 0, 0);
        }
        return;
    }

    /* 2. DEPUTY BEAGLE (Primm — Rescued from Bison Steve Convicts, Reveals Benny & Sheriff Arc!) */
    if (strstr(a->name, "BEAGLE")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Phew! Thanks for getting those Bison Steve Convicts off my back! I'm Deputy Beagle - I got intel on the guy in the checkered suit!");
            }
            add_opt_ex(d, "Tell me everything you saw about Benny & the Khans.",
                       "A slick Chairman from The Tops passed through with Great Khans heading east to Nipton and Novac! Take my holotape notes!",
                       0, 0, 0, 12, 4, 1, NOTE_BEAGLE_TAPE + 1);
            add_opt_ex(d, "Who can take over as Primm's new Sheriff?",
                       "You've got choices: reprogram Primm Slimm inside Vikki & Vance, or convince NCR Lt. Hayes across the bridge to impose martial law.",
                       0, 0, 0, 13, 0, 1, 0);
            add_opt(d, "Stay safe, Deputy.", "Will do, Courier! Watch the road to Nipton!", 0, 0, 1, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "My holotape is on your Pip-Boy DATA -> NOTES tab. That checkered-suit fella said he was bound for Novac, then back to The Tops on the Strip!");
            }
            add_opt_ex(d, "Got it - I'll head east through Nipton to Novac!",
                       "Follow Highway 95 east past Nipton! Watch out for Legion scouts!", 0, 0, 1, 4, 3, 0, NOTE_BEAGLE_TAPE + 1);
            add_opt_ex(d, "Back.", "Sure thing, Courier.", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }

    /* 3. OLIVER SWANICK (Nipton — Iconic Lottery Survivor!) */
    if (strstr(a->name, "OLIVER SWANICK")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "YEAH!! WHO WON THE LOTTERY?! I DID!! Smell that air! Couldn't you just drink it like booze?! HAHAHAHA!!");
            }
            add_opt_ex(d, "What lottery?! What happened to Nipton?!",
                       "THE lottery! That's what lottery! Are you stupid?! Only lottery that matters! Legion marched in and drew tickets - I won my life! Bye!",
                       0, 0, 0, 12, 0, 1, 0);
            add_opt(d, "Calm down and get off this road.", "Smell that air! I'm free!!", 0, 0, 1, 12, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Powder Gangers, townfolk, all of 'em lined up by that wolf-headed Legion officer outside Nipton Town Hall! I'm running as far as my legs go!");
            }
            add_opt(d, "I'm going to Nipton Town Hall to see who did this.",
                    "Suit yourself - that fox-head guy's name is Vulpes Inculta! Good luck!", 0, 0, 1, 12, 0);
        }
        return;
    }

    /* 4. VULPES INCULTA (Nipton Town Hall — Cold, Cold Heart + Mark of Caesar!) */
    if (strstr(a->name, "VULPES")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Don't worry, I won't have you lashed to a cross like the rest of these degenerates. I am Vulpes Inculta of Caesar's Legion. Witness Nipton's judgment.");
            }
            add_opt_ex(d, "Why did you massacre an entire town?",
                       "Nipton was a wicked place - a town of whores and traitors selling out NCR and Powder Gangers alike. We held a lottery to teach the Mojave what weakness buys.",
                       0, 0, 0, 12, 1, 1, NOTE_NIPTON_WARNING + 1);
            if (s->has_platinum_chip || (s->story_mask & STORY_LEAD_STRIP)) {
                add_opt_ex(d, "Caesar sent you with a message for me?",
                           "Indeed. Caesar has taken note of you, Courier Six. Accept the Mark of Caesar - all crimes forgiven, and safe passage to The Fort!",
                           0, 0, 0, 12, 9, 1, NOTE_MARK_OF_CAESAR + 1);
            }
            add_opt_ex(d, "I'll carry word of Nipton to the NCR at Mojave Outpost.",
                       "Good. Tell Ranger Ghost at Mojave Outpost what the Legion did here. Let fear travel ahead of our banners.",
                       0, 0, 1, 12, 1, 0, NOTE_NIPTON_WARNING + 1);
            add_opt(d, "You're a monster. Your cruelty ends right here, Vulpes!",
                    "How disappointing. Legionaries - teach this profligate respect!", 0, 0, 1, 5, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "I want you to witness the fate of Nipton, to memorize every detail, and then move on and spread word of Caesar's justice.");
            }
            add_opt_ex(d, "Give me the Mark of Caesar - I want to meet Caesar myself.",
                       "Caesar awaits across the Colorado at The Fort. Carry the Mark of Caesar cleanly.",
                       1, 35, 1, 12, 9, 0, NOTE_MARK_OF_CAESAR + 1);
            add_opt(d, "I'm done listening. Draw your weapon, Vulpes!",
                    "So be it. For Caesar!", 0, 0, 1, 5, 0);
            add_opt(d, "I'll move on down Highway 95 to Novac.",
                    "True to Caesar.", 0, 0, 1, 0, 0);
        }
        return;
    }

    /* 5. JEANNIE MAY CRAWFORD (Novac — One for My Baby Real Detective Arc!) */
    if (strstr(a->name, "JEANNIE MAY")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Welcome to the Dino Dee-Lite Motel in Novac! I'm Jeannie May Crawford. Need a room, or asking around town?");
            }
            add_opt_ex(d, "Craig Boone's wife Carla vanished. What do you know?",
                       "Oh, poor Craig... Carla never quite fit in here in Novac. If you ask me, Manny Vargas never liked her much either.",
                       0, 0, 0, 13, 0, 1, 0);
            if (story_notes_has(s, NOTE_BILL_OF_SALE)) {
                add_opt_ex(d, "[PROOF] I found the Bill of Sale in your safe! You sold Carla!",
                           "W-what?! You broke into my safe?! She was ungrateful! Don't you dare take that paper to Craig Boone!",
                           0, 0, 0, 12, 6, 1, 0);
            }
            add_opt(d, "Just passing through Novac.", "Enjoy Dinky the T-Rex, honey!", 0, 0, 1, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         story_notes_has(s, NOTE_BILL_OF_SALE)
                         ? "Keep your mouth shut about that Bill of Sale! Boone's up in Dinky's mouth with a sniper rifle!"
                         : "My lobby safe is private motel business - stay out of it! Check with Manny Vargas if you're hunting gossip.");
            }
            if (story_notes_has(s, NOTE_BILL_OF_SALE)) {
                add_opt_ex(d, "Walk out in front of Dinky the T-Rex with me, Jeannie.",
                           "Fine! Whatever gets you out of my hair... Wait, why are you putting on Boone's beret?!",
                           0, 0, 1, 12, 6, 0, 0);
            }
            add_opt_ex(d, "I'll talk to Boone myself.", "Suit yourself, traveler.", 0, 0, 1, 0, 0, 0, 0);
        }
        return;
    }

    /* 6. CRAIG BOONE (Novac — Multi-Turn One for My Baby + Bill of Sale Proof + Companion!) */
    if (strstr(a->name, "BOONE")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Craig Boone, 1st Recon. Someone in Novac sold my wife Carla to Caesar's Legion. Find hard proof, and I'll owe you my rifle.");
            }
            if (story_notes_has(s, NOTE_BILL_OF_SALE)) {
                add_opt_ex(d, "[PRESENT BILL OF SALE] Jeannie May sold Carla to the Legion!",
                           "That's her signature... Jeannie May Crawford. It's done. Take my 1st Recon Beret - and if you're hunting Legion, I'm coming with you.",
                           0, 0, 0, 12, 6, 1, 0);
            }
            add_opt(d, "Come with me, Boone! (Companion: Spotter +10%% VATS)",
                    "I've got your six, Courier. Point me at Legion scum.", 0, 0, 1, 8, COMP_BOONE);
            add_opt(d, "Prove your marksmanship to earn Boone's 1st Recon Beret.",
                    "Steady trigger finger. Take my spare 1st Recon Beret (+1 PER, +5%% Crit)!", 2, 45, 0, 4, 12);
            if (!story_notes_has(s, NOTE_BILL_OF_SALE)) {
                add_opt_ex(d, "Tell me about Carla - where should I investigate?",
                           "Talk to Jeannie May Crawford by the Motel and check her lobby safe. Bring me solid proof, not guesses.",
                           0, 0, 0, 13, 0, 1, 0);
            }
            add_opt(d, "Stay sharp, Boone.", "Always.", 0, 0, 1, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         (s->story_mask4 & STORY4_JEANNIE_EXPOSED)
                         ? "Carla's killer has answered for what she did. You have my 1st Recon Beret and my rifle whenever you say the word."
                         : "Carla didn't run away - she was taken at night. Search Jeannie May's Safe outside the Dino Dee-Lite Motel.");
            }
            add_opt(d, "Join my squad now, Boone! (Recruit Companion)",
                    "Locked and loaded. Lead the way, Courier.", 0, 0, 1, 8, COMP_BOONE);
            add_opt_ex(d, "Back.", "Keep your eyes on US-95.", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }

    /* 7. MR. HOUSE (Lucky 38 Penthouse — Multi-Turn Act II + Securitron Vault Briefing!) */
    if (strstr(a->name, "MR. HOUSE")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                if (s->securitron_vault_state == 1) {
                    snprintf(d->subtitle, sizeof(d->subtitle),
                             "Superb work beneath The Fort, Courier! The Securitron Mk II army is awake and awaiting my signal at Hoover Dam.");
                } else if (s->securitron_vault_state == 2) {
                    snprintf(d->subtitle, sizeof(d->subtitle),
                             "You destroyed my Securitron Vault beneath The Fort?! Centuries of planning - sabotaged! You have made a grave enemy.");
                } else if (s->has_platinum_chip) {
                    snprintf(d->subtitle, sizeof(d->subtitle),
                             "Welcome to the Lucky 38, Courier. You have my Platinum Chip. Deliver it and I shall unveil the true future of New Vegas.");
                } else {
                    snprintf(d->subtitle, sizeof(d->subtitle),
                             "You stand in the Lucky 38, Courier. Retrieve my Platinum Chip from Benny at The Tops and bring it back to me.");
                }
            }
            if (s->has_platinum_chip) {
                add_opt_ex(d, "Deliver the Platinum Chip to Mr. House (+600 Caps & Mk II)",
                           "Magnificent! Take the House Dossier: travel to Caesar's Fort Weather Station and upgrade my underground Securitron Army!",
                           0, 0, 0, 4, 14, 1, NOTE_HOUSE_DOSSIER + 1);
                add_opt_ex(d, "Ask about the Securitron Vault hidden beneath Caesar's Fort.",
                           "A pre-war vault sits beneath the Fort Weather Station. Use the Mark of Caesar to enter and plug the Platinum Chip into my console!",
                           0, 0, 0, 13, 0, 1, NOTE_HOUSE_DOSSIER + 1);
                add_opt(d, "I'm keeping the Chip for an Independent Vegas (Yes Man).",
                        "A grave miscalculation... Still, the Strip is yours to test, Courier.", 0, 0, 0, 4, 15);
            } else {
                add_opt_ex(d, "What IS the Platinum Chip, Mr. House?",
                           "A high-density data storage device I commissioned in 2077 - containing the Mk II OS that defends New Vegas from both NCR and Legion.",
                           0, 0, 0, 13, 0, 1, NOTE_HOUSE_DOSSIER + 1);
            }
            add_opt(d, "I'll take care of business.", "Do not keep history waiting, Courier.", 0, 0, 1, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "With the Securitron Mk II army upgraded beneath The Fort and the Boomers / Omertas handled, Hoover Dam will belong to New Vegas.");
            }
            add_opt_ex(d, "I'll travel to Caesar's Fort and activate the Vault.",
                       "Be cunning. Caesar will order you to destroy the bunker - upgrade my Securitrons instead!",
                       0, 0, 1, 12, 9, 0, NOTE_MARK_OF_CAESAR + 1);
            add_opt_ex(d, "Back to main options.", "Proceed, Courier.", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }

    /* 8. CAESAR (Caesar's Pavilion at The Fort — Hegelian Dialectics, Tumor Check, Vault Order & Benny!) */
    if (strstr(a->name, "CAESAR")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                if (s->securitron_vault_state == 2) {
                    snprintf(d->subtitle, sizeof(d->subtitle),
                             "True to Caesar! You shattered House's underground metal monsters! Now march to Hoover Dam and claim New Vegas for the Bull!");
                } else if (s->securitron_vault_state == 1) {
                    snprintf(d->subtitle, sizeof(d->subtitle),
                             "The ground shook beneath the Weather Station... Wait - you UPGRADED House's Securitrons instead of destroying them?!");
                } else {
                    snprintf(d->subtitle, sizeof(d->subtitle),
                             "Ave, Courier Six. You have come far since Goodsprings. Sit before Caesar - let us speak of Hegelian Dialectics, the Bear, and what lies beneath my Fort.");
                }
            }
            add_opt_ex(d, "Why do you fight the NCR? Explain your Legion.",
                       "Thesis and antithesis: the corrupt democracy of NCR against the iron synthesis of my Legion. When I take Hoover Dam, New Vegas becomes my Rome.",
                       0, 0, 0, 12, 10, 1, NOTE_MARK_OF_CAESAR + 1);
            add_opt_ex(d, "What do you want me to do beneath the Weather Station?",
                       "Mr. House hides a vault of machines beneath my camp. Enter the Weather Station Securitron Vault and DESTROY its reactor!",
                       0, 0, 0, 12, 10, 2, 0);
            add_opt_ex(d, "You're squinting in pain - diagnose Caesar's headaches!",
                       "Sharp eyes, Courier... An auto-doc confirmed a cerebral tumor. Keep quiet about it - here are 250 Caps and my respect.",
                       3, 40, 0, 3, 0, 1, 0);
            if ((s->story_mask4 & STORY4_BENNY_FLED_FORT) && !s->has_platinum_chip) {
                add_opt_ex(d, "My guards caught Benny fleeing The Tops! Claim Chip & Maria!",
                           "That snake in a checkered suit is yours to judge, Courier. Take back your Platinum Chip and his pistol Maria!",
                           0, 0, 0, 6, 6, 2, 0);
            }
            add_opt(d, "Ave, Caesar. I'll head to the Weather Station.", "Do not disappoint the Son of Mars.", 0, 0, 1, 0, 0);
        } else if (node_id == 1) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Every tribe I conquered was weak and divided. Under the Bull, roads are safe and raiders hang on crosses. Even the Burned Man learned the price of failure.");
            }
            add_opt_ex(d, "Tell me about the Weather Station bunker.",
                       "Step outside my Pavilion to the Securitron Vault console by the Weather Station. Destroy House's weapon, then report to me!",
                       0, 0, 0, 13, 0, 2, 0);
            add_opt_ex(d, "Back to main questions.", "Speak, Courier.", 0, 0, 0, 13, 0, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Destroy the Securitron Vault beneath the Weather Station, or march straight with my Legate Lanius to take Hoover Dam!");
            }
            add_opt(d, "I pledge New Vegas to Caesar's Legion! (Hoover Dam Finale)",
                    "VENI, VIDI, VICI! The Bull crosses Hoover Dam!", 0, 0, 1, 11, 1);
            add_opt(d, "I'll go handle the Weather Station Vault first.",
                    "Make haste, Courier. True to Caesar.", 0, 0, 1, 0, 0);
            add_opt_ex(d, "Back.", "Choose wisely.", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }

    /* 9. SWANK (The Tops Entrance — Multi-Turn Evidence Branch + Casino Games!) */
    if (strstr(a->name, "SWANK")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Welcome to The Tops, pal. I'm Swank. Benny's right inside - or try your luck at Blackjack and Roulette!");
            }
            add_opt_ex(d, "Benny ambushed me in Goodsprings and is plotting against House!",
                       "Hold the phone, pal - you've got proof? Show me what you found in Goodsprings or Primm and I'll send Benny to his suite alone!",
                       0, 0, 0, 13, 0, 1, 0);
            add_opt(d, "Play The Tops Blackjack! (High-Stakes Strip)",
                    "Ring-a-ding-ding! Take a seat at the Tops Blackjack table!", 0, 0, 1, 10, 1);
            add_opt(d, "Play The Tops Roulette!",
                    "Place your caps on red or black, baby!", 0, 0, 1, 10, 2);
            add_opt(d, "I'm heading inside The Tops now.", "Ring-a-ding-ding.", 0, 0, 1, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Benny's my boss, so I need real evidence - a lighter from Goodsprings, Beagle's tape, or silver-tongued persuasion.");
            }
            if (story_notes_has(s, NOTE_CEMETERY_CLUE) || story_notes_has(s, NOTE_BEAGLE_TAPE)) {
                add_opt_ex(d, "[SHOW EVIDENCE] Here's Benny's lighter & Beagle's holotape!",
                           "Whoa... that's Benny's engraved lighter alright! I'm calling off his Bodyguards - go confront him inside The Tops!",
                           0, 0, 1, 12, 7, 0, NOTE_BENNY_NOTE + 1);
            }
            add_opt_ex(d, "Convince Swank to disarm Benny's Bodyguards cleanly!",
                       "Alright, alright, you're square with me! I'm keeping his guards out of it - handle Benny inside!",
                       1, 30, 1, 12, 7, 0, NOTE_BENNY_NOTE + 1);
            add_opt_ex(d, "Back.", "What'll it be, pal?", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }

    /* 10. BENNY (The Tops Casino — Multi-Turn Act I Climax: Swank/Speech/Flee to Fort/Duel!) */
    if (strstr(a->name, "BENNY")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         (s->story_mask4 & STORY4_SWANK_CONVINCED)
                         ? "What in the goddamn...?! Swank sold me out and sent you up here alone?! Easy, baby, let's talk like civilized cats."
                         : "What in the goddamn...?! You're that Courier I popped in Goodsprings! Easy, baby, let's talk.");
            }
            if (s->story_mask4 & STORY4_SWANK_CONVINCED) {
                add_opt_ex(d, "[SWANK BACKUP] Your guards are gone. Hand over the Chip & Maria!",
                           "Smooth move turning Swank, baby... Take the Platinum Chip and Maria. I'm out of your hair!",
                           0, 0, 1, 6, 6, 0, NOTE_BENNY_NOTE + 1);
            } else {
                add_opt_ex(d, "Hand over the Platinum Chip and nobody gets hurt.",
                           "Ring-a-ding, baby... You win. Take the Platinum Chip and Maria. I'm out!",
                           1, 35, 1, 6, 6, 0, NOTE_BENNY_NOTE + 1);
            }
            add_opt_ex(d, "Why did you shoot me? What's your angle with the Chip?",
                       "Nothing personal, baby! House built a fortress, and I built Yes Man to hijack it. With the Platinum Chip, New Vegas belongs to the Chairmen!",
                       0, 0, 0, 13, 0, 1, NOTE_BENNY_NOTE + 1);
            add_opt_ex(d, "Let Benny bolt for Caesar's Fort (chase him across the Colorado!)",
                       "Catch ya later, baby! [Benny escapes toward Caesar's Fort - Vulpes slips you the Mark of Caesar!]",
                       0, 0, 1, 12, 8, 0, NOTE_MARK_OF_CAESAR + 1);
            add_opt(d, "You shot me in the head. Time to settle this!",
                    "Guess the game really was rigged from the start! Let's dance!", 0, 0, 1, 5, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Check out Yes Man over by the stage - I reprogrammed that Securitron to say yes to everything. Together we could run the whole Strip!");
            }
            add_opt_ex(d, "Give me the Platinum Chip right now, Benny.",
                       "Alright, alright, keep your shirt on - take the Chip and Maria!",
                       1, 30, 1, 6, 6, 0, NOTE_BENNY_NOTE + 1);
            add_opt(d, "Enough talk. Draw your gun!",
                    "Truth is... the game was rigged from the start!", 0, 0, 1, 5, 0);
            add_opt_ex(d, "Back.", "Talk fast, baby.", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }

    /* 11. CHRISTINE ROYCE (Dead Money — Silent Hand-Signals + Elijah Trap Intel!) */
    if (strstr(a->name, "CHRISTINE")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "[Christine touches her scarred throat and signs swiftly with her fingers, glancing toward the Sierra Madre Casino Vault...]");
            }
            add_opt_ex(d, "Decode her surgical scars & Brotherhood hand-signals!",
                       "[She nods with relief, tracing a vault lock and a single finger over her lips: Elijah can be TRAPPED inside Sinclair's Vault using Vera's terminal!]",
                       3, 25, 0, 12, 13, 1, NOTE_VERA_TAPE + 1);
            add_opt_ex(d, "Analyze her bomb collar frequency & hologram schematics!",
                       "[She points at the glowing Collar Speaker and sketches a circuit diagram: disable the speaker first, then seal Elijah inside the Vault!]",
                       5, 25, 0, 12, 13, 1, NOTE_VERA_TAPE + 1);
            add_opt(d, "Nod reassuringly - we'll survive the Sierra Madre together.",
                    "[Christine offers a quiet salute and keeps watch over the Villa Piazza.]", 0, 0, 1, 12, 13);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "[Christine hands you Vera Keyes' Audition Tape. Her gestures are crystal clear: let Elijah enter the Vault, then seal the door behind him.]");
            }
            add_opt(d, "I'll confront Elijah at the Vault Holo Terminal!",
                    "[Christine taps her wrist in solidarity and watches the crimson Cloud.]", 0, 0, 1, 0, 0);
        }
        return;
    }

    /* 12. JOSHUA GRAHAM & DANIEL (Honest Hearts — Iconic Crush White Legs vs. Evacuate Sorrows Choice!) */
    if (strstr(a->name, "JOSHUA")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "I survived because the fire inside burned brighter than the fire around me. The White Legs bring Caesar's cruelty into Zion.");
            }
            add_opt_ex(d, "Stand with Joshua: CRUSH the White Legs & defend Zion!",
                       "We cannot expect God to do all the work. Zion stands free! Take A Light Shining in Darkness, Survivalist Rifle & my SLCPD armor!",
                       0, 0, 1, 12, 16, 0, NOTE_SURVIVALIST_LOG + 1);
            add_opt_ex(d, "Ask Joshua about his past as the Malpais Legate & Daniel.",
                       "I helped Caesar forge the Legion, and paid for Hoover Dam in pitch and fire. Daniel wants to flee Zion; I say we stand and break the White Legs.",
                       0, 0, 0, 13, 0, 1, NOTE_SURVIVALIST_LOG + 1);
            add_opt(d, "Let me speak with Daniel first.", "Listen to him, Courier - then choose what Zion needs.", 0, 0, 1, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Daniel fears that teaching the Sorrows to fight will stain their innocence. Yet if we run, the White Legs will hunt them to the ends of Utah.");
            }
            add_opt_ex(d, "Temper Joshua's wrath with mercy while defending Zion!",
                       "Your words cut deep, Courier... We will drive out the White Legs, yet spare those who surrender. Take my .45 Auto & armor.",
                       1, 40, 1, 12, 16, 0, NOTE_SURVIVALIST_LOG + 1);
            add_opt_ex(d, "Back.", "Stay vigilant in the canyon rain.", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }
    if (strstr(a->name, "DANIEL")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Peace be with you, Courier. I'm Daniel of New Canaan. Joshua wants war with the White Legs - I beg you to help me evacuate the Sorrows instead.");
            }
            add_opt_ex(d, "Why abandon Zion instead of fighting alongside Joshua?",
                       "The Sorrows are innocent - shaped by the Father in the Caves, Randall Clark. If Joshua turns them into killers, we lose their soul even if we win the canyon.",
                       0, 0, 0, 13, 0, 1, NOTE_SURVIVALIST_LOG + 1);
            add_opt_ex(d, "Side with Daniel: EVACUATE the Sorrows safely from Zion!",
                       "Thank heaven... The Sorrows leave Zion with their peace intact. Take Randall Clark's Survivalist Rifle & our gratitude, Courier!",
                       0, 0, 1, 12, 17, 0, NOTE_SURVIVALIST_LOG + 1);
            add_opt(d, "I'll weigh both paths carefully.", "Pray we make the right choice for the Sorrows.", 0, 0, 1, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Read Randall Clark's Survivalist Terminal Log on your Pip-Boy. He protected these valleys for decades without losing his humanity.");
            }
            add_opt_ex(d, "Guide the Sorrows safely through the canyon passes!",
                       "Your desert craft saved every single tribe member! Zion's legacy lives on through them!",
                       12, 30, 1, 12, 17, 0, NOTE_SURVIVALIST_LOG + 1);
            add_opt_ex(d, "Back.", "Walk in peace, Courier.", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }

    /* 13. DR. MOBIUS (HOLOGRAM) (Old World Blues — Forbidden Zone Plot Twist & Spare vs. Destroy!) */
    if (strstr(a->name, "MOBIUS")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "BEHOLD! I AM DR. MOBIUS - wait, where did I put my Mentats? Ah! Lobotomite! Before you smash my Robo-Scorpion, hear the truth about the Think Tank!");
            }
            add_opt_ex(d, "Wait - you aren't the villain? Explain Big MT's secret!",
                       "Klein and the others would unleash nightstalkers, cazadores & cybernetics across the Mojave! I made myself their 'nemesis' to trap them safely inside Big MT!",
                       0, 0, 0, 13, 0, 1, NOTE_MOBIUS_BROADCAST + 1);
            add_opt_ex(d, "Spare Dr. Mobius & keep the Think Tank contained in Big MT!",
                       "BRILLIANT! You understand true ethics in science! Your brain is restored, and the LAER + Stealth Suit Mk II are yours! Care for a Mentat?",
                       5, 40, 1, 12, 18, 0, NOTE_MOBIUS_BROADCAST + 1);
            add_opt_ex(d, "Convince Mobius to peacefully return your brain right now!",
                       "Oh, wonderfully persuasive! Your brain actually prefers staying alert with you - take the LAER and Stealth Suit Mk II!",
                       1, 45, 1, 12, 18, 0, NOTE_MOBIUS_BROADCAST + 1);
            add_opt(d, "I'll settle this with your X-42 Robo-Scorpion instead!", "Oh dear... well, FOR SCIENCE!", 0, 0, 1, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "I edited their memory loops so they forgot the Mojave even exists. Help me protect the wasteland from Big MT - or take your brain by force.");
            }
            add_opt_ex(d, "You did the right thing, Mobius. I'll spare you & keep Big MT safe.",
                       "Splendid! You are a guardian of the Mojave, Courier! Take the LAER & Stealth Suit Mk II!",
                       0, 0, 1, 12, 18, 0, NOTE_MOBIUS_BROADCAST + 1);
            add_opt_ex(d, "Back.", "Hmm, delicious Mentats...", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }

    /* 14. ULYSSES (Lonesome Road — Multi-Turn Hopeville Backstory + Iconic 4-Way Missile Decision!) */
    if (strstr(a->name, "ULYSSES")) {
        if (node_id == 0) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Courier Six. You walked the Divide and bore the Bear and the Bull. One courier brought Hopeville to ruin - now decide what history wakes beneath this Silo.");
            }
            add_opt_ex(d, "Stand down, Ulysses. Let ED-E disarm the Divide missiles.",
                       "Maybe the Old World can stay buried... ED-E vents the launch codes. Take Red Glare & my Duster, Courier.",
                       1, 60, 1, 12, 19, 0, NOTE_ULYSSES_LOG + 1);
            add_opt_ex(d, "Why do you blame me for Hopeville and the Divide?",
                       "Years ago, you carried a detonator package from Navarro into Hopeville without even looking back. It woke the pre-war missiles underground and tore a nation apart.",
                       0, 0, 0, 13, 0, 1, NOTE_ULYSSES_LOG + 1);
            add_opt_ex(d, "Access Hopeville Silo Console (4-Way Missile Decision!)",
                       "The Silo console is live. ED-E can stop the launch - or you can rain Old World fire on the Bull, the Bear, or both. Choose, Courier.",
                       1, 50, 0, 13, 0, 2, NOTE_ULYSSES_LOG + 1);
            add_opt(d, "Then we settle this in blood beneath Hopeville Silo!",
                    "History remembers who walks away from the Divide!", 0, 0, 1, 5, 0);
            add_opt(d, "I need a moment before facing the Silo.", "The Divide waits for no one.", 0, 0, 1, 0, 0);
        } else if (node_id == 1) {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "I saw your name on the Mojave Express list in Primm and stepped aside, letting the Divide kill you - yet you walked out of Goodsprings anyway.");
            }
            add_opt_ex(d, "One mistake doesn't justify burning the Mojave. Stand down!",
                       "You finally read my logs... Maybe the Old World can stay buried after all. Step to the Silo launch console with me.",
                       1, 55, 0, 13, 0, 2, NOTE_ULYSSES_LOG + 1);
            add_opt_ex(d, "Override the Hopeville Silo targeting matrix directly!",
                       "Impressive... You locked the launch controls out of my hands. Now choose the target - or abort!",
                       5, 50, 0, 13, 0, 2, NOTE_ULYSSES_LOG + 1);
            add_opt_ex(d, "Back.", "Bear and Bull...", 0, 0, 0, 13, 0, 0, 0);
        } else {
            if (!keep_subtitle) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "HOPEVILLE LAUNCH CONSOLE ACTIVE: Choose the final fate of the Divide's nuclear missiles (earns Red Glare + Ulysses' Old World Flag Duster!):");
            }
            add_opt_ex(d, "[PEACE] Let ED-E disarm all Divide missiles (+NCR & Legion Rep)",
                       "ED-E vents the launch codes in a heroic flash - the Mojave is spared! Ulysses salutes you and gifts Red Glare & his Duster.",
                       0, 0, 1, 12, 19, 0, NOTE_ULYSSES_LOG + 1);
            add_opt_ex(d, "[BEAR] Strike Caesar's Legion supply line (Dry Wells)!",
                       "Missiles scream east over the Colorado toward Dry Wells! NCR hails you; Caesar's Legion curses your name forever!",
                       0, 0, 1, 12, 20, 0, NOTE_ULYSSES_LOG + 1);
            add_opt_ex(d, "[BULL] Strike NCR's Long 15 highway (I-15)!",
                       "Nuclear fire severs NCR's supply road on the Long 15! Caesar's Legion honors you; NCR brands you a terrorist!",
                       0, 0, 1, 12, 21, 0, NOTE_ULYSSES_LOG + 1);
            add_opt_ex(d, "[CHAOS] Strike BOTH NCR and Caesar's Legion!",
                       "Twin plumes rise on both horizons - neither Bear nor Bull survives unscathed. You walk the lonesome road alone.",
                       0, 0, 1, 12, 22, 0, NOTE_ULYSSES_LOG + 1);
        }
        return;
    }

    /* 15. EASY PETE (Fixed to REAL [EXPLOSIVES 25] skill_id=8!) */
    if (strstr(a->name, "EASY PETE")) {
        if (!keep_subtitle) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Yup. Got some old dynamite stashed away from my prospecting days - if you actually know how to handle blasting caps without blowing up Goodsprings.");
        }
        add_opt(d, "I know safe priming. Lend your dynamite to Goodsprings!",
                "Alright, you know your explosives! I'll hand out the dynamite for Ringo's fight against Joe Cobb!", 8, 25, 0, 4, 17);
        add_opt(d, "Take it easy, Pete.", "Yup.", 0, 0, 1, 0, 0);
        return;
    }

    /* 16. RANGER GHOST (Mojave Outpost — Now Reacts to Nipton's Cold, Cold Heart!) */
    if (strstr(a->name, "RANGER GHOST")) {
        if (!keep_subtitle) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     (s->story_mask4 & STORY4_NIPTON_REPORTED_NCR)
                     ? "Thank you for confirming the Legion raid on Nipton, Courier. Mojave Outpost is on high alert."
                     : "Smoke rising over Nipton to the east. Watch the I-15 roads, Courier - if you scout Nipton, report back to me.");
        }
        if ((s->story_mask4 & (STORY4_NIPTON_VULPES_MET | STORY4_NIPTON_VULPES_SLAIN | STORY4_NIPTON_SPOKE_OLIVER)) &&
            !(s->story_mask4 & STORY4_NIPTON_REPORTED_NCR)) {
            add_opt_ex(d, "[COLD, COLD HEART] Report Vulpes Inculta's Nipton massacre!",
                       "Damn that Vulpes Inculta... Thank you for bringing us word, Courier. Take these NCR caps and supplies - watch your back on US-95!",
                       0, 0, 1, 12, 2, 0, 0);
        }
        add_opt(d, "Share any spare NCR supplies for the road?",
                "Here's a Stimpak and a few caps. Stay sharp out there.", 1, 25, 0, 3, 0);
        add_opt(d, "I'll scout east toward Nipton.", "Keep your rifle ready.", 0, 0, 1, 0, 0);
        return;
    }

    /* 17. FANTASTIC, CROCKER, CHOMPS, COMPANIONS, SIDE QUESTS & REST OF CAST */
    if (strstr(a->name, "FANTASTIC")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hey man, when in Rome! They asked if I had a degree in theoretical physics. I said I have a theoretical degree!");
        add_opt(d, "Route balanced solar power to Mojave Grid (+NCR)",
                "Whoa, lights came on across Vegas! Take these caps - I'm taking full credit!", 5, 25, 0, 4, 13);
        add_opt(d, "Divert solar array to ARCHIMEDES II orbital weapon!",
                "WHOA! Satellite uplink locked! Take this Euclid's C-Finder targeter, man!", 5, 25, 0, 4, 22);
        add_opt(d, "Good luck with that, Fantastic.", "I push buttons, I turn dials, I read numbers!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "CROCKER")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Courier Six! Word of your deeds reached the Strip. We also heard Ted Gunderson vanished at the Ultra-Luxe!");
        add_opt(d, "Resolve 'Beyond the Beef' & rescue Ted Gunderson (+350C)",
                "Incredible work exposing Mortimer! The Strip and the NCR are in your debt!", 1, 35, 0, 9, 2);
        add_opt(d, "How does the NCR view Mr. House and the Strip?",
                "We want Hoover Dam and New Vegas under the Two-Headed Bear. Stay on the Republic's good side.", 1, 30, 0, 3, 0);
        add_opt(d, "I'll keep the NCR in mind.", "The Republic thanks you, Courier.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "CHOMPS")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hold up, traveler! Quarry Junction has Deathclaws, and escaped Powder Gangers holed up in Vault 19 nearby!");
        add_opt(d, "Resolve Vault 19 Powder Ganger standoff (Speech)",
                "You got the Vault 19 gang to surrender peacefully?! Take these caps, Courier!", 1, 30, 0, 9, 11);
        add_opt(d, "Thanks for the warning, Chomps. Any spare supplies?",
                "Take a Stimpak. If you still push north to Vegas, keep V.A.T.S. ready!", 0, 0, 0, 3, 0);
        add_opt(d, "I can handle myself.", "Don't say I didn't warn ya!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "ED-E")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "<BEEP-BOOP!> Enclave Eyebot ED-E diagnostic online. Optical sensors and zap laser awaiting Courier command!");
        add_opt(d, "Repair & Recruit ED-E as Companion (Enhanced Sensors!)",
                "<HAPPY CHIRP!> ED-E is now following you! Open Companion Wheel anytime!", 0, 0, 1, 8, COMP_EDE);
        add_opt(d, "Unlock Enclave armor & zap laser upgrade (ED-E My Love)",
                "<TRIUMPHANT FANFARE!> Enclave firmware unlocked! ED-E upgraded!", 5, 30, 1, 9, 15);
        add_opt(d, "Stand by, ED-E.", "<LOW HUM...>", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "VERONICA")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hey! Name's Veronica. Tired of sitting around the 188 Trading Post - got room for a Power Fist and a Scribe?");
        add_opt(d, "Come with me, Veronica! (Companion: Scribe Workbench)",
                "Awesome! Just keep me supplied with dresses and punchable targets!", 0, 0, 1, 8, COMP_VERONICA);
        add_opt(d, "Tell me about the Brotherhood bunker in Hidden Valley.",
                "Elder McNamara's got us locked down in Hidden Valley. Go talk to him!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "CASS")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Rose of Sharon Cassidy, Mojave Outpost. Lost my caravan to raiders and I'm itching to get back on the road.");
        add_opt(d, "Grab your Caravan Shotgun and join me, Cass! (Whiskey Rose)",
                "Shhh... we're hunting shitheads. Lead the way, Courier!", 0, 0, 1, 8, COMP_CASS);
        add_opt(d, "Play a friendly round of Mojave Caravan!",
                "Now you're talking! Deal 'em out!", 0, 0, 1, 10, 0);
        add_opt(d, "See you around the Outpost.", "Keep your powder dry.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "USANAGI")) {
        int inst = fnv_implant_count_installed(&s->player_stats);
        int cap_end = (int)s->player_stats.special[2] - ((s->player_stats.implant_mask & (1u << FNV_IMPLANT_END)) ? 1 : 0);
        if (cap_end < 1) cap_end = 1;
        if (node_id == 0) {
            if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                     "Welcome to the New Vegas Medical Clinic! I'm Dr. Usanagi. Your Endurance supports up to %d cybernetic implants (%d/%d installed).",
                     cap_end, inst, cap_end);
            add_opt(d, "Patch up my wounds, limbs & radiation (Free Clinic Care).",
                    "There you go - vitals stabilized and limbs mended!", 0, 0, 0, 2, 0);
            add_opt_ex(d, "Browse S.P.E.C.I.A.L. Implants (+1 Stat, 4,000 Caps each)",
                       "Each S.P.E.C.I.A.L. implant permanently raises that attribute by +1!", 0, 0, 0, 13, 0, 1, 0);
            add_opt_ex(d, "Browse Combat Implants (Sub-Dermal +4 DT / Monocyte Regen)",
                       "Sub-Dermal Armor grants +4 permanent DT (8,000 Caps); Monocyte Breeder regenerates HP (12,000 Caps).",
                       0, 0, 0, 13, 0, 2, 0);
            add_opt(d, "Maybe later, Doctor.", "Stay healthy out there in the Mojave.", 0, 0, 1, 0, 0);
        } else if (node_id == 1) {
            if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                     "S.P.E.C.I.A.L. IMPLANTS (4,000 CAPS EACH | SLOTS %d/%d):", inst, cap_end);
            add_opt(d, "Install STR Implant (+1 Strength - 4,000 Caps)",
                    "Hypertrophy Accelerator implanted! +1 permanent Strength!", 0, 0, 0, 16, FNV_IMPLANT_STR);
            add_opt(d, "Install PER Implant (+1 Perception - 4,000 Caps)",
                    "Optics Enhancer implanted! +1 permanent Perception!", 0, 0, 0, 16, FNV_IMPLANT_PER);
            add_opt(d, "Install END Implant (+1 Endurance - 4,000 Caps)",
                    "Nociception Regulator implanted! +1 permanent Endurance!", 0, 0, 0, 16, FNV_IMPLANT_END);
            add_opt_ex(d, "More S.P.E.C.I.A.L. Implants (INT / AGI / LCK / CHA) ->",
                       "Here are our cognitive, reflex and probability implants.", 0, 0, 0, 13, 0, 3, 0);
            add_opt_ex(d, "<- Back to Clinic Menu", "What else can I help you with?", 0, 0, 0, 13, 0, 0, 0);
        } else if (node_id == 2) {
            if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                     "COMBAT IMPLANTS (SLOTS %d/%d):", inst, cap_end);
            add_opt(d, "Install Sub-Dermal Armor (+4 Permanent DT - 8,000 Caps)",
                    "Sub-Dermal Armor weave installed! +4 permanent Damage Threshold!", 0, 0, 0, 16, FNV_IMPLANT_SUBDERMAL);
            add_opt(d, "Install Monocyte Breeder (Passive HP Regen - 12,000 Caps)",
                    "Monocyte Breeder online! Your tissues will now steadily regenerate HP!", 0, 0, 0, 16, FNV_IMPLANT_MONOCYTE);
            add_opt(d, "Install CHA Implant (+1 Charisma - 4,000 Caps)",
                    "Empathy Synthesizer implanted! +1 permanent Charisma!", 0, 0, 0, 16, FNV_IMPLANT_CHA);
            add_opt_ex(d, "<- Back to Clinic Menu", "Anything else, Courier?", 0, 0, 0, 13, 0, 0, 0);
        } else {
            if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                     "S.P.E.C.I.A.L. IMPLANTS PAGE 2 (4,000 CAPS EACH | SLOTS %d/%d):", inst, cap_end);
            add_opt(d, "Install INT Implant (+1 Intelligence - 4,000 Caps)",
                    "Logic Co-Processor implanted! +1 permanent Intelligence!", 0, 0, 0, 16, FNV_IMPLANT_INT);
            add_opt(d, "Install AGI Implant (+1 Agility - 4,000 Caps)",
                    "Reflex Booster implanted! +1 permanent Agility!", 0, 0, 0, 16, FNV_IMPLANT_AGI);
            add_opt(d, "Install LCK Implant (+1 Luck - 4,000 Caps)",
                    "Probability Calculator implanted! +1 permanent Luck!", 0, 0, 0, 16, FNV_IMPLANT_LCK);
            add_opt_ex(d, "<- Back to Clinic Menu", "Take care of those new implants!", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }
    if (strstr(a->name, "ARCADE")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Arcade Gannon, Followers of the Apocalypse. Freeside's short on medicine - maybe I can do more good out with you.");
        add_opt(d, "Join me, Arcade! (Companion: +20%% Healing & Plasma)",
                "Splendid. I'll keep my Plasma Defender charged and patch up your wounds.", 0, 0, 1, 8, COMP_ARCADE);
        if (!fnv_has_perk(&s->player_stats, FNV_PERK_POWER_ARMOR_TRAINING)) {
            add_opt(d, "Teach me Remnants Power Armor Training! (For Auld Lang Syne)",
                    "Alright - keep it quiet! Here's the Remnants servo calibration: Power Armor Training unlocked (+4 DT)!",
                    5, 35, 0, 17, 0);
        }
        add_opt(d, "Keep up the good work at Old Mormon Fort.", "Take care out there.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "RAUL")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Sure thing, boss. Old Raul Tejada's still handy with a wrench and a .44 Magnum if you need backup.");
        add_opt(d, "Let's get off Black Mountain! Join me, Raul! (-50%% Decay)",
                "Whatever you say, boss. My knees are already creaking, but I've got your back!", 0, 0, 1, 8, COMP_RAUL);
        add_opt(d, "Hang tight, Raul.", "I'll just sit here with my arthritis, boss.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "LILY")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hello, dearie! Grandma Lily is watching the bighorner herd. Do you need Grandma to protect you out there?");
        add_opt(d, "Come along, Grandma Lily! (Companion: Stealth Girl)",
                "Oh, wonderful! Leo says we're going to smash lots of bad people, dearie!", 0, 0, 1, 8, COMP_LILY);
        add_opt(d, "Take care of the bighorners, Lily.", "Don't forget to eat, dearie!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "REX")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "<WOOF!> Rex the Cyberdog tilts his glass brain-dome and barks eagerly, ready to track Mojave loot!");
        add_opt(d, "Good boy! Come with me, Rex! (Companion: Search & Mark)",
                "<HAPPY BARK!> Rex joins your party in the non-humanoid companion slot!", 0, 0, 1, 8, COMP_REX);
        add_opt(d, "Stay, boy.", "<SOFT WHINE>", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "PEARL")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "You survived our artillery, outsider! Help the Boomers raise our B-29 bomber and we'll fly for you!");
        add_opt(d, "Raise the Lake Mead B-29 Bomber! (Complete Volare!)",
                "The Boomers are forever in your debt! Take Thump-Thump and our airborne support!", 0, 0, 0, 9, 0);
        add_opt(d, "Vent Vault 34 reactor & claim All-American Rifle!",
                "Reactor vented! You recovered Vault 34's legendary All-American Carbine!", 5, 30, 0, 9, 13);
        add_opt(d, "See you on the flight line, Pearl.", "Stay clear of the howitzers!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "MCNAMARA")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Elder McNamara of the Brotherhood of Steel. Help secure our Hidden Valley bunker and earn Power Armor training.");
        add_opt(d, "Complete BoS Mojave recon (Still in the Dark -> Power Armor!)",
                "Outstanding service! Power Armor Training, T-45d Power Armor & Tri-Beam Laser Rifle are yours, Paladin!", 5, 25, 0, 9, 1);
        if (!fnv_has_perk(&s->player_stats, FNV_PERK_POWER_ARMOR_TRAINING)) {
            add_opt(d, "Grant Brotherhood Power Armor Training (+4 DT w/ T-45d)",
                    "Very well, Paladin. Power Armor Training is now recorded in your Pip-Boy!", 0, 0, 0, 17, 0);
        }
        add_opt(d, "Ad Victoriam, Elder.", "Keep our bunker's location secret.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "COLONEL HSU")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Colonel Hsu, Camp McCarran. Fiends Driver Nephi, Violet, Cook-Cook & Motor-Runner are terrorizing Vegas.");
        add_opt(d, "Track Three-Card Bounty & Vault 3 targets on Pip-Boy",
                "Eliminate Nephi, Cook-Cook & Motor-Runner right around McCarran, and Violet near El Dorado!", 0, 0, 1, 3, 0);
        add_opt(d, "I'll hunt those Fiends down.", "Good hunting, Courier.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "PAPA KHAN")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "I am Papa Khan of Red Rock Canyon. Caesar promises glory for the Great Khans - why shouldn't we join him?");
        add_opt(d, "Expose Caesar's betrayal & free the Khans (Oh My Papa)",
                "Damn Caesar... You speak truth. The Great Khans will forge our own destiny!", 1, 35, 0, 9, 7);
        add_opt(d, "Respect, Papa Khan.", "Walk strong, outsider.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "MARCUS")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Welcome to Jacobstown, human. Stay peaceful - and if you're brave, Vault 22's spore menace needs purging.");
        add_opt(d, "Purge Vault 22 spores & recover Dr. Keely's data!",
                "That green nightmare is finally contained! Take these caps with Jacobstown's thanks!", 5, 25, 0, 9, 12);
        add_opt(d, "Good to meet you, Marcus.", "Watch out for Nightstalkers.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "POLATLI")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Major Polatli, Camp Forlorn Hope. Our scouts also found strange Vault 11 sacrificial logs near El Dorado.");
        add_opt(d, "Decode Vault 11 Sacrificial Chamber mainframe logs!",
                "Chilling stuff... At least the Mojave knows Vault-Tec's truth. Take these NCR caps!", 5, 25, 0, 9, 10);
        add_opt(d, "Hold the line, Major.", "For the Republic.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "YES MAN")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 s->has_platinum_chip
                 ? "Hi there! You got the Platinum Chip! Plug me into the Lucky 38 and upgrade the Securitron Vault beneath The Fort - New Vegas is ALL YOURS!"
                 : "Hi there! I'm Yes Man! Benny's right over on the casino floor with your Platinum Chip!");
        if (s->has_platinum_chip) {
            add_opt_ex(d, "Install Yes Man for Independent New Vegas! (Wild Card)",
                       "OH BOY! Independent New Vegas is LIVE! Now upgrade the Securitron Vault beneath Caesar's Fort if you haven't already!",
                       0, 0, 0, 4, 15, 0, NOTE_HOUSE_DOSSIER + 1);
        }
        add_opt(d, "Tell me about Mr. House and the Lucky 38.",
                "Walk straight to the Lucky 38 tower doors on the Strip to meet Mr. House himself!", 0, 0, 0, 0, 0);
        add_opt(d, "Got it. Thanks, Yes Man.", "Always happy to help! Literally programmed to!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "JESSUP")) {
        if (node_id == 0) {
            if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                     "Whoa! You're the courier from Goodsprings! Benny stiffed us and ran back to The Tops on the Strip!");
            add_opt_ex(d, "Release the NCR hostages peacefully. Walk away alive.",
                       "Deal! Tell Lt. Monroe we're letting them go. Benny's at The Tops Casino on the Strip - go settle the score!",
                       1, 35, 0, 4, 8, 0, NOTE_BENNY_NOTE + 1);
            add_opt_ex(d, "Tell me everything about Benny's ambush in Goodsprings.",
                       "He hired us to dig a shallow grave, stole your Chip, and double-crossed us in Boulder City! Take what we know to Swank at The Tops!",
                       0, 0, 0, 4, 5, 1, NOTE_CEMETERY_CLUE + 1);
            add_opt(d, "You helped Benny shoot me. Draw your weapon!",
                    "Big mistake, Courier! Khans, open fire!", 0, 0, 1, 5, 0);
            add_opt(d, "I'll head to the Strip.", "Watch your back around Benny's Chairmen.", 0, 0, 1, 0, 0);
        } else {
            if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                     "Look, we don't want another Bitter Springs here. Talk Lt. Monroe into letting us walk out of Boulder City alive.");
            add_opt(d, "Release the hostages and I'll broker a truce with Monroe.",
                    "You got a deal, Courier! Good luck against Benny on the Strip!", 0, 0, 1, 4, 8);
            add_opt_ex(d, "Back.", "Talk fast, NCR's got rifles pointed at us.", 0, 0, 0, 13, 0, 0, 0);
        }
        return;
    }
    if (strstr(a->name, "MONROE")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Great Khans are holed up with two NCR troopers. Talk Jessup down or clear the ruins.");
        add_opt(d, "I'll negotiate a peaceful truce with Jessup.",
                "If you pull that off, the NCR owes you big time, Courier.", 0, 0, 1, 0, 0);
        add_opt(d, "Any spare NCR rations?",
                "Take a Stimpak and stay behind the sandbags.", 1, 25, 0, 3, 0);
        return;
    }
    if (strstr(a->name, "MANNY")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Looking for a guy in a checkered suit? He passed through Novac with Great Khans heading north toward Boulder City!");
        add_opt(d, "Boulder City? I'll track them north on Highway 95.",
                "Watch out - NCR's got the Khans pinned down at Boulder City Memorial.", 0, 0, 0, 4, 4);
        add_opt(d, "Tell me about Jason Bright's ghouls at REPCONN.",
                "Bunch of religious ghouls holed up at REPCONN Test Site west of here. Help 'em out and Novac will rest easier.", 0, 0, 0, 0, 0);
        add_opt(d, "See you around, Manny.", "Check Cliff Briscoe's gift shop inside Dinky too.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "NASH")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Courier Six! You're alive! The checkered-suit fella headed east toward Nipton and Novac. Also check on Deputy Beagle & ED-E!");
        add_opt(d, "Novac it is. What was I carrying?",
                "A Platinum Chip bound for the New Vegas Strip. Follow the road east through Nipton to Novac!", 0, 0, 0, 4, 3);
        add_opt(d, "Care for a game of 3-Lane Caravan?",
                "Sure thing, Courier! Ante up and let's deal Caravan!", 0, 0, 1, 10, 0);
        add_opt(d, "What happened to Primm?",
                "Escaped Convicts took the Bison Steve. Check Vikki & Vance - maybe Primm Slimm can be Sheriff.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "SLIMM")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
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
    if (strstr(a->name, "HAYES")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Primm's a mess. With Mojave Outpost stretched thin, we'd need real persuasion to annex the town.");
        add_opt(d, "Put Primm under NCR protection & martial law!",
                "Alright, Courier. I'll send for reinforcements - NCR will protect Primm!", 1, 30, 0, 4, 20);
        add_opt(d, "I'll look for another sheriff option.", "Stay sharp across the bridge.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "RINGO")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Joe Cobb's Powder Gangers are hunting me! Help me defend Goodsprings - or fancy a hand of Caravan?");
        add_opt(d, "I'll rally Goodsprings and stop Joe Cobb's crew.",
                "Thank you, Courier! Talk to Chet, Easy Pete [Explosives], and Trudy in the Saloon for backup!", 0, 0, 1, 4, 24);
        add_opt(d, "Teach me & play a hand of 3-Lane Caravan!",
                "Grab your cards, Courier! Build 2 of 3 lanes between 21 and 26!", 0, 0, 1, 10, 0);
        add_opt(d, "[BETRAY] Side with Joe Cobb's Powder Gangers (Run GS Run)",
                "You sold out Goodsprings to the Powder Gangers?! Damn you, Courier!", 0, 0, 1, 4, 19);
        return;
    }
    if (a->is_vendor) {
        if (!keep_subtitle) {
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
        inject_retail_speaker_line(s, d, a);
        if (d->option_count < MAX_DLG_CHOICES) add_opt(d, "Maybe later.", "Watch yourself out in the Mojave.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "SUNNY")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hey Courier. Want to clear Geckos down at Goodsprings Source, or asking about Benny's trail?");
        add_opt(d, "Let's clear the Geckos at Goodsprings Source. (Back in Saddle)",
                "Head straight south down the trail to Goodsprings Source and clear those Geckos!", 0, 0, 1, 4, 25);
        add_opt(d, "Where did the men who ambushed me head?",
                "South down I-15 toward Primm. Talk to Johnson Nash and Deputy Beagle there!", 0, 0, 0, 4, 2);
        add_opt(d, "I'll protect Goodsprings.", "Goodsprings owes you one.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "VICTOR")) {
        if (s->current_zone == ZONE_STRIP) {
            if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                     "Well howdy, partner! You made it to the New Vegas Strip! Mr. House awaits inside the Lucky 38, and Benny's at The Tops!");
            add_opt(d, "Time to pay Benny a visit at The Tops.",
                    "Head right through the neon Tops doors, friend!", 0, 0, 1, 4, 5);
            return;
        }
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Well howdy, partner! Pulled you out of that shallow grave myself! Heard them fellas headed south to Primm.");
        add_opt_ex(d, "Primm? I'll track the checkered-suit man south!",
                   "Open your Pip-Boy [SELECT] -> MAP to head to Primm and talk to Johnson Nash & Deputy Beagle!",
                   0, 0, 0, 4, 2, 0, NOTE_CEMETERY_CLUE + 1);
        add_opt(d, "Got any supplies for the road?",
                "Take a Stimpak and some caps, friend. Aim sharp with that 9mm!", 4, 20, 0, 3, 0);
        inject_retail_speaker_line(s, d, a);
        if (d->option_count < MAX_DLG_CHOICES) add_opt(d, "See you down the road, Victor.", "Happy trails, partner!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "THE KING")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Welcome to Freeside! Help me settle this NCR relief tension (G.I. Blues) - and say hi to my dog Rex!");
        add_opt(d, "Broker Freeside & NCR peace! (Complete G.I. Blues)",
                "Thank ya, thank ya very much! Freeside's calmer already, and Rex likes you too!", 1, 30, 0, 9, 3);
        add_opt(d, "Tell me about Mick & Ralph's and the Strip Gate.",
                "Stock up across the street before passing the Securitron gate!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "JASON BRIGHT")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Greetings, smoothskin. The Great Journey awaits at REPCONN! Help us launch the rockets!");
        add_opt(d, "Initiate rocket launch sequence for the Bright Brotherhood!",
                "The Great Journey begins! Take this Plasma Rifle & our blessing, Courier!", 5, 25, 1, 4, 21);
        add_opt(d, "I'll be back shortly.", "May the glow guide you.", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "RANGER GRANT") || strstr(a->name, "CENTURION")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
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
    }
    if (strstr(a->name, "LANIUS")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "I am Legate Lanius, Monster of the East. Speak your piece before the Dam runs red, Courier.");
        add_opt(d, "The East cannot hold the West. Retreat & spare your men!",
                "Hmph... Your words carry the weight of logistics, Courier. The Legion withdraws to the East.", 1, 75, 1, 11,
                (s->story_mask & STORY_HOUSE_CHIP) ? 2 : ((s->story_mask & STORY_YESMAN_CHIP) ? 3 : 0));
        add_opt(d, "Draw your blade, Lanius! This ends on Hoover Dam!",
                "Then witness the wrath of Mars!", 0, 0, 1, 5, 0);
        return;
    }
    if (strstr(a->name, "KLEIN") || strstr(a->name, "DR. 0") || strstr(a->name, "DR. DALA")) {
        if (!keep_subtitle) {
            if (strstr(a->name, "DR. 0")) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "IT IS ZERO - WITH A SLASH THROUGH IT! Not 'O'! Dr. Mobius's hologram is taunting us from across the dome!");
            } else if (strstr(a->name, "DR. DALA")) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Ooh, such fascinating teddy-bear breathing noises, little lobotomite! Speak with Dr. Mobius's hologram or stop his Robo-Scorpion!");
            } else {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "AHA! A LOBOTOMITE! Confront Dr. Mobius's hologram or defeat his X-42 Robo-Scorpion to reclaim your brain!");
            }
        }
        add_opt(d, "Calibrate Big MT Sink AIs & claim LAER + Stealth Suit!",
                "MAGNIFICENT SCIENCE! Your brain is restored and the LAER + Stealth Suit Mk II are yours!", 5, 40, 1, 11, 7);
        add_opt(d, "I'll talk to Dr. Mobius's hologram myself.", "BEWARE HIS MENTAT-FUELED SCHEMES!", 0, 0, 1, 0, 0);
        return;
    }
    if (strstr(a->name, "DEAN")) {
        if (!keep_subtitle) snprintf(d->subtitle, sizeof(d->subtitle),
                 "Finding the Sierra Madre isn't the hard part, partner. It's letting go. Talk to Christine, disable the Speaker, then face Elijah's Vault!");
        add_opt(d, "Disable Bomb Collar Radio Speaker (Stop Collar Beeping!)",
                "Quiet at last! Now confront Father Elijah at the Vault Holo Terminal!", 0, 0, 0, 11, 4);
        add_opt(d, "Breach Sierra Madre Vault & haul out the 37 Gold Bars!",
                "Jackpot! 37 Gold Bars, Assassin Suit & Holorifle are yours! Let's leave this Cloud!", 0, 0, 1, 11, 5);
        add_opt(d, "Watch the Toxic Cloud, Dean.", "Always do, partner.", 0, 0, 1, 0, 0);
        return;
    }

    if (!keep_subtitle) {
        if (strstr(a->name, "BARTON")) {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Geckos took over Goodsprings Source! Clear them out and grab the prospector stash by the spring.");
        } else {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "Patrolling the Mojave almost makes you wish for a nuclear winter.");
        }
    }
    inject_retail_speaker_line(s, d, a);
    add_opt(d, "Share any supplies for the road?",
            "Here's a Stimpak and a few caps. Stay sharp out there.", 1, 25, 0, 3, 0);
    add_opt(d, "Farewell.", "Safe travels, Courier.", 0, 0, 1, 0, 0);
}

void dialogue_open_for_actor(EngineState *s, int actor_idx) {
    if (actor_idx < 0 || actor_idx >= s->enemy_count) return;
    const ActorEntity *a = &s->enemies[actor_idx];
    DialogueState *d = &s->dialogue;
    d->active = 1;
    d->actor_idx = actor_idx;
    d->station_dialog = 0;
    d->node_id = 0;
    d->selected = 0;
    d->reveal_chars = 36.0f;
    d->option_count = 0;
    snprintf(d->speaker, sizeof(d->speaker), "%.27s", a->name);
    audio_play_sfx(SFX_UI_TICK);
    audio_play_voice_for_actor(d->speaker);
    populate_actor_node(s, actor_idx, 0, 0);
}

void dialogue_open_station(EngineState *s, int station_kind) {
    if (!s) return;
    DialogueState *d = &s->dialogue;
    d->active = 1;
    d->actor_idx = -1;
    d->station_dialog = station_kind;
    d->node_id = 0;
    d->selected = 0;
    d->reveal_chars = 36.0f;
    d->option_count = 0;
    audio_play_sfx(SFX_UI_TICK);
    populate_station_dialogue(s, station_kind, 0);
    if (audio_actor_to_voice_role(d->speaker) != VOX_MOJAVE_GENERIC) {
        audio_play_voice_for_actor(d->speaker);
    }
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
        chem_clear_addictions(s);
        audio_play_sfx(SFX_STIMPAK);
        quest_on_story_beat(s, STORY_TALKED_DOC);
        snprintf(d->subtitle, sizeof(d->subtitle), "%.235s", opt.response);
        d->reveal_chars = 24.0f;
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
        /* Turn speaker (and nearby guards unless Swank disarmed Benny's guards!) hostile! */
        if (d->actor_idx >= 0 && d->actor_idx < s->enemy_count) {
            s->enemies[d->actor_idx].is_hostile = 1;
        }
        int skip_tops_guard = (strstr(d->speaker, "BENNY") && (s->story_mask4 & STORY4_SWANK_CONVINCED)) ? 1 : 0;
        for (int i = 0; i < s->enemy_count; i++) {
            if (!skip_tops_guard && strstr(s->enemies[i].name, "BODYGUARD")) s->enemies[i].is_hostile = 1;
            if (strstr(s->enemies[i].name, "KHAN")) s->enemies[i].is_hostile = 1;
            if (strstr(d->speaker, "VULPES") && strstr(s->enemies[i].name, "LEGION")) s->enemies[i].is_hostile = 1;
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
            snprintf(d->subtitle, sizeof(d->subtitle), "[PASSED %s %d/%d] %.205s",
                     dialogue_skill_name(opt.skill_id), val, (int)opt.skill_req, opt.response);
        } else {
            passed = 0;
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "[FAILED %s %d/%d] Afraid I can't do that right now, partner.",
                     dialogue_skill_name(opt.skill_id), val, (int)opt.skill_req);
        }
    } else {
        snprintf(d->subtitle, sizeof(d->subtitle), "%.235s", opt.response);
    }

    if (passed) {
        if (opt.note_unlock >= 1 && opt.note_unlock <= NOTE_CANONICAL_COUNT) {
            story_notes_unlock(s, (int)opt.note_unlock - 1);
        }
        if (opt.action == 6) {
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
        } else if (opt.action == 12) {
            uint32_t bit4 = (1u << opt.story_beat);
            quest_on_story4_beat(s, bit4);
        } else if (opt.action == 14) {
            /* Securitron Vault Terminal beneath The Fort */
            if (opt.story_beat == 1) {
                s->securitron_vault_state = 1;
                quest_on_story4_beat(s, STORY4_VAULT_UPGRADED);
            } else if (opt.story_beat == 2) {
                s->securitron_vault_state = 2;
                quest_on_story4_beat(s, STORY4_VAULT_DESTROYED);
            }
        } else if (opt.action == 15) {
            /* Dead Money Father Elijah Vault Terminal */
            if (opt.story_beat == 1) {
                s->elijah_fate = 1;
                quest_on_story4_beat(s, STORY4_ELIJAH_TRAPPED);
            } else if (opt.story_beat == 2) {
                s->elijah_fate = 2;
                quest_on_story4_beat(s, STORY4_ELIJAH_DEFEATED);
            }
        } else if (opt.action == 16) {
            /* Dr. Usanagi New Vegas Medical Clinic Cybernetic Implants (v0.21.0) */
            FnvImplantId imp = (FnvImplantId)opt.story_beat;
            int32_t cost = fnv_implant_cost(imp);
            if (!fnv_can_install_implant(&s->player_stats, imp)) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "Sorry Courier - you already have that implant or reached your Endurance slot limit!");
            } else if (s->player_stats.caps < cost) {
                snprintf(d->subtitle, sizeof(d->subtitle),
                         "That procedure requires %d Caps (you currently have %d Caps).", (int)cost, (int)s->player_stats.caps);
            } else {
                s->player_stats.caps -= cost;
                fnv_install_implant(&s->player_stats, imp);
                audio_play_sfx(SFX_STIMPAK);
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "IMPLANT: %s!", fnv_implant_name(imp));
                s->vats.banner_timer = 2.0f;
            }
        } else if (opt.action == 17) {
            /* Power Armor Training (Brotherhood of Steel / Remnants) */
            fnv_grant_perk(&s->player_stats, FNV_PERK_POWER_ARMOR_TRAINING);
            audio_play_sfx(SFX_LEVELUP);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "PERK: POWER ARMOR TRAINING!");
            s->vats.banner_timer = 1.8f;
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

        /* Multi-turn node transition! */
        if (!opt.closes && (opt.action == 13 || opt.next_node > 0)) {
            int next_n = (int)opt.next_node;
            if (d->station_dialog > 0) {
                populate_station_dialogue(s, d->station_dialog, next_n);
            } else if (d->actor_idx >= 0) {
                populate_actor_node(s, d->actor_idx, next_n, 1);
            }
        }
    }

    d->reveal_chars = 36.0f;
    if (opt.closes && passed) {
        d->active = 0;
        audio_stop_voice();
    } else {
        audio_play_voice_for_info(opt.info_form_id, d->speaker);
    }
}

void dialogue_update(EngineState *s, const InputState *in, float dt) {
    DialogueState *d = &s->dialogue;
    if (!d->active) return;
    d->reveal_chars += dt * 210.0f;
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
