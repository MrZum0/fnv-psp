#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Interactive FNV Story & Dialogue Engine (v0.3.0).
 * Reads real DIAL/INFO/CTDA/QUST records packed in dialogue.pdlg when present,
 * with an authentic Goodsprings opening conversation fallback for Victor so the
 * full branching dialogue & skill-check UI is immediately playable.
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

    /* Skip topics array for now and sample first rich INFO lines with prompts/skill checks */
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
            opt->grants_xp = 1;
        }
    }
    /* Skip remaining lines and read first QUST objective/log into active quest */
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

void dialogue_open_for_actor(EngineState *s, int actor_idx) {
    if (actor_idx < 0 || actor_idx >= s->enemy_count) return;
    DialogueState *d = &s->dialogue;
    d->active = 1;
    d->selected = 0;
    d->reveal_chars = 0.0f;
    snprintf(d->speaker, sizeof(d->speaker), "%s", s->enemies[actor_idx].name);
    snprintf(d->subtitle, sizeof(d->subtitle),
             "Well howdy, partner! Powder Gangers are circlin' Goodsprings. Watch your back.");
    d->option_count = 0;

    /* Inject real ESM dialogue options when extracted via dialogue.pdlg */
    for (int i = 0; i < g_pdlg_saved_count && d->option_count < 2; i++) {
        d->options[d->option_count++] = g_pdlg_saved[i];
    }

    if (d->option_count == 0) {
        DlgOptionRam *o0 = &d->options[d->option_count++];
        memset(o0, 0, sizeof(*o0));
        snprintf(o0->prompt, sizeof(o0->prompt), "Who pulled me out of that grave?");
        snprintf(o0->response, sizeof(o0->response),
                 "That was me, partner. Found you up by the cemetery and dragged you to Doc Mitchell.");
        o0->skill_id = 1; o0->skill_req = 25; o0->grants_xp = 1;
    }

    if (d->option_count < MAX_DLG_CHOICES) {
        DlgOptionRam *o = &d->options[d->option_count++];
        memset(o, 0, sizeof(*o));
        snprintf(o->prompt, sizeof(o->prompt), "Got any extra supplies for the fight?");
        snprintf(o->response, sizeof(o->response),
                 "Take a Stimpak and some caps. Aim sharp with that 9mm, friend.");
        o->skill_id = 4; o->skill_req = 20; o->grants_xp = 1;
    }
    if (d->option_count < MAX_DLG_CHOICES) {
        DlgOptionRam *o = &d->options[d->option_count++];
        memset(o, 0, sizeof(*o));
        snprintf(o->prompt, sizeof(o->prompt), "I'll clear out the Powder Gangers.");
        snprintf(o->response, sizeof(o->response),
                 "Appreciate it! Use [L] for V.A.T.S. and [R] to fire. Good luck out there.");
        o->closes = 1;
    }
}

void dialogue_select_option(EngineState *s, int choice_idx) {
    DialogueState *d = &s->dialogue;
    if (!d->active || choice_idx < 0 || choice_idx >= d->option_count) return;
    DlgOptionRam opt = d->options[choice_idx];

    if (opt.skill_id > 0 && opt.skill_req > 0) {
        int val = dialogue_player_skill_value(&s->player_stats, opt.skill_id);
        if (val >= (int)opt.skill_req) {
            snprintf(d->subtitle, sizeof(d->subtitle), "[PASSED] %.118s", opt.response);
            if (!d->has_spoken_intro) {
                d->has_spoken_intro = 1;
                fnv_award_xp(&s->player_stats, 40);
                s->player_stats.caps += 20;
                FnvInventoryItem stim;
                memset(&stim, 0, sizeof(stim));
                snprintf(stim.name, sizeof(stim.name), "STIMPAK");
                stim.kind = FNV_ITEM_AID; stim.quantity = 1; stim.value = 75;
                fnv_inv_add(&s->inventory, &stim);
            }
        } else {
            snprintf(d->subtitle, sizeof(d->subtitle),
                     "[FAILED %s %d/%d] Afraid I can't spare that right now, partner.",
                     dialogue_skill_name(opt.skill_id), val, (int)opt.skill_req);
        }
    } else {
        snprintf(d->subtitle, sizeof(d->subtitle), "%s", opt.response);
    }

    d->reveal_chars = 0.0f;
    if (opt.closes) {
        d->active = 0;
    }
}

void dialogue_update(EngineState *s, const InputState *in, float dt) {
    DialogueState *d = &s->dialogue;
    if (!d->active) return;
    d->reveal_chars += dt * 42.0f;
    if (in->part_next && d->option_count > 0) d->selected = (d->selected + 1) % d->option_count;
    if (in->part_prev && d->option_count > 0) d->selected = (d->selected + d->option_count - 1) % d->option_count;
    if (in->interact_pressed || in->fire_pressed) dialogue_select_option(s, d->selected);
    if (in->vats_pressed || in->pipboy_pressed) d->active = 0;
}
