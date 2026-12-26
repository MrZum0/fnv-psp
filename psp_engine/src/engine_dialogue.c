#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Interactive FNV Story & Multi-Character Dialogue Engine (v0.4.0).
 * Supports real dialogue.pdlg topic/line/CTDA injection plus authentic
 * Goodsprings characters: Victor, Doc Mitchell (Doctor), Chet (Barter),
 * Trudy (Barter), and Sunny Smiles (Guns skill check).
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
            snprintf(opt->prompt, sizeof(opt->prompt), "%s", (prm && prm[0]) ? prm : "Tell me about this area.");
            snprintf(opt->response, sizeof(opt->response), "%s", txt);
            opt->skill_id = ln.skill_id;
            opt->skill_req = ln.skill_req;
            opt->action = 3;
        }
    }
    if (dh.line_count > scan) {
        fseek(fp, (long)((dh.line_count - scan) * sizeof(FnvPspDlgLine)), SEEK_CUR);
    }
    uint32_t qscan = dh.quest_log_count > 64u ? 64u : dh.quest_log_count;
    for (uint32_t i = 0; i < qscan; i++) {
        FnvPspQuestLogEntry ql;
        if (fread(&ql, 1, sizeof(ql), fp) != sizeof(ql)) break;
        if (ql.is_objective) {
            const char *ot = ptxt_get(str_blob, str_offsets, str_count, str_blob_sz, ql.text_str_id);
            if (ot && ot[0] && s->quest_count > 0) {
                snprintf(s->quests[0].objective, sizeof(s->quests[0].objective), "%.47s", ot);
                quest_sync_active(s);
                break;
            }
        }
    }
    fclose(fp);
}

static void add_opt(DialogueState *d, const char *prompt, const char *resp,
                    uint8_t skill_id, uint8_t skill_req, uint8_t closes, uint8_t action) {
    if (d->option_count >= MAX_DLG_CHOICES) return;
    DlgOptionRam *o = &d->options[d->option_count++];
    memset(o, 0, sizeof(*o));
    snprintf(o->prompt, sizeof(o->prompt), "%s", prompt);
    snprintf(o->response, sizeof(o->response), "%s", resp);
    o->skill_id = skill_id;
    o->skill_req = skill_req;
    o->closes = closes;
    o->action = action;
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
    snprintf(d->speaker, sizeof(d->speaker), "%s", a->name);
    audio_play_sfx(SFX_UI_TICK);

    if (a->is_doctor) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Whoa, easy there. You're still healing up from that Mojave sun. Need patchin' up?");
        add_opt(d, "Doc, can you patch my wounds, limbs, and rads?",
                "All patched up! Health, limbs, and radiation cleared.", 0, 0, 0, 2);
        add_opt(d, "Can you spare extra Stimpaks for the road?",
                "Good eye for field medicine. Take a Stimpak and stay safe.", 3, 30, 0, 3);
        add_opt(d, "Thanks Doc. I'll head back out.", "Take care out there, Courier.", 0, 0, 1, 0);
        return;
    }

    if (a->is_vendor) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Need ammo, Stimpaks, or RadAway? Got plenty of stock if you've got the caps.");
        add_opt(d, "Show me what you have for sale. (BARTER)",
                "Take a look at my supplies.", 0, 0, 1, 1);
        add_opt(d, "Help out Goodsprings with a few free supplies?",
                "Fair point. Here's a little extra ammo and caps for the fight.", 4, 25, 0, 3);
        add_opt(d, "Maybe later.", "Watch yourself around those Powder Gangers.", 0, 0, 1, 0);
        return;
    }

    if (strstr(a->name, "SUNNY") != NULL) {
        snprintf(d->subtitle, sizeof(d->subtitle),
                 "Hey Courier. Keep your weapon CND high and use V.A.T.S. [L] on headshots.");
        add_opt(d, "I know my way around a gun. Got spare ammo?",
                "Impressive stance. Take these extra rounds and watch the Saloon.", 2, 40, 0, 3);
        add_opt(d, "I'll help protect Goodsprings.", "Goodsprings owes you one.", 0, 0, 1, 0);
        return;
    }

    /* Victor / Generic NPC: inject real ESM PDLG options first when extracted */
    snprintf(d->subtitle, sizeof(d->subtitle),
             "Well howdy, partner! Powder Gangers are circlin' Goodsprings. Watch your back.");
    for (int i = 0; i < g_pdlg_saved_count && d->option_count < 2; i++) {
        d->options[d->option_count++] = g_pdlg_saved[i];
    }
    if (d->option_count == 0) {
        add_opt(d, "Who pulled me out of that grave?",
                "That was me, partner. Dragged you straight to Doc Mitchell inside the Saloon.", 1, 25, 0, 3);
    }
    add_opt(d, "Got any extra supplies for the fight?",
            "Take a Stimpak and some caps. Aim sharp with that 9mm, friend.", 4, 20, 0, 3);
    add_opt(d, "I'll clear out the Powder Gangers.",
            "Appreciate it! Use [L] for V.A.T.S. and [R] to fire.", 0, 0, 1, 0);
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
        snprintf(d->subtitle, sizeof(d->subtitle), "%.120s", opt.response);
        d->reveal_chars = 0.0f;
        return;
    }

    if (opt.skill_id > 0 && opt.skill_req > 0) {
        int val = dialogue_player_skill_value(&s->player_stats, opt.skill_id);
        if (val >= (int)opt.skill_req) {
            snprintf(d->subtitle, sizeof(d->subtitle), "[PASSED] %.116s", opt.response);
            if (!d->has_spoken_intro) {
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
        } else {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "[FAILED %s %d/%d] Afraid I can't spare that right now, partner.",
                     dialogue_skill_name(opt.skill_id), val, (int)opt.skill_req);
        }
    } else {
        snprintf(d->subtitle, sizeof(d->subtitle), "%.120s", opt.response);
    }

    d->reveal_chars = 0.0f;
    if (opt.closes) d->active = 0;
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
    if (in->vats_pressed || in->pipboy_pressed) d->active = 0;
}
