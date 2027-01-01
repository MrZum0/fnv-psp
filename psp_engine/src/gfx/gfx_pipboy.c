#include "gfx/gfx_internal.h"

#include <stdio.h>

static const Fnv2QuestRec *find_quest_db(const EngineV2 *e, uint32_t qfid) {
    for (uint32_t i = 0; i < e->quests_db_count; i++) {
        if (e->quests_db[i].form_id == qfid) return &e->quests_db[i];
    }
    return NULL;
}

static const Fnv2NoteRec *find_note_db(const EngineV2 *e, uint32_t nfid) {
    for (uint32_t i = 0; i < e->notes_db_count; i++) {
        if (e->notes_db[i].form_id == nfid) return &e->notes_db[i];
    }
    return NULL;
}

/* Authentic RobCo Industries Pip-Boy MODEL 3000 Interface (480x272) */
void gfx_pipboy_draw(const EngineV2 *e) {
    if (!e) return;
    GfxHudAudit *ha = gfx_hud_audit_mut();
    ha->pipboy_frames++;
    uint32_t acc = gfx_theme_accent(e->cfg.hud_theme);

    gfx_rect(10, 8, 460, 256, 0xF00E100Au);
    gfx_frame(10, 8, 460, 256, acc);
    gfx_text_shadow(22, 16, 1, acc, "PIP-BOY MODEL 3000");

    static const char *kTabs[3] = { "STATS", "ITEMS", "DATA" };
    for (int t = 0; t < 3; t++) {
        int tx = 210 + t * 82;
        if (e->pipboy_tab == t) gfx_rect(tx - 4, 14, 72, 13, 0x4842B6FFu);
        gfx_text(tx, 16, 1, (e->pipboy_tab == t) ? 0xFFFFFFFFu : acc, kTabs[t]);
    }
    gfx_rect(18, 30, 444, 1, acc);

    char buf[96];
    if (e->pipboy_tab == 0) {
        snprintf(buf, sizeof(buf), "LVL %u  XP:%u  HP:%d/%d  RADS:%d  CAPS:%d",
                 (unsigned)e->stats.level, (unsigned)e->stats.xp,
                 (int)e->stats.hp, (int)e->stats.max_hp, (int)e->stats.rads, (int)e->stats.caps);
        gfx_text(24, 40, 1, 0xFFFFFFFFu, buf);
        snprintf(buf, sizeof(buf), "S:%u P:%u E:%u C:%u I:%u A:%u L:%u   IMPLANTS:%u/9",
                 e->stats.special[0], e->stats.special[1], e->stats.special[2],
                 e->stats.special[3], e->stats.special[4], e->stats.special[5],
                 e->stats.special[6], (unsigned)e->stats.implants_installed);
        gfx_text(24, 58, 1, acc, buf);
        snprintf(buf, sizeof(buf), "GUNS:%u ENG:%u EXP:%u LCK:%u MED:%u REP:%u SCI:%u SPC:%u",
                 e->stats.skills[FNV2_SKILL_GUNS], e->stats.skills[FNV2_SKILL_ENERGY],
                 e->stats.skills[FNV2_SKILL_EXPLOSIVES], e->stats.skills[FNV2_SKILL_LOCKPICK],
                 e->stats.skills[FNV2_SKILL_MEDICINE], e->stats.skills[FNV2_SKILL_REPAIR],
                 e->stats.skills[FNV2_SKILL_SCIENCE], e->stats.skills[FNV2_SKILL_SPEECH]);
        gfx_text(24, 76, 1, 0xFFE2DCD0u, buf);
        snprintf(buf, sizeof(buf), "DT:%d  PERK MASK:0x%04X  HARDCORE:%s",
                 4 + ((e->stats.implant_mask & (1u << FNV2_IMPLANT_SUBDERM)) ? 4 : 0) +
                     (fnv2_has_perk(&e->stats, FNV2_PERK_TOUGHNESS) ? 3 : 0),
                 (unsigned)e->stats.perk_mask, e->stats.hardcore_mode ? "ON" : "OFF");
        gfx_text(24, 96, 1, acc, buf);
    } else if (e->pipboy_tab == 1) {
        snprintf(buf, sizeof(buf), "WG: %d/%d   ITEMS: %u   STIMPAKS: %u",
                 (int)e->inv.carry_weight, (int)e->inv.max_carry_weight,
                 (unsigned)e->inv.count, (unsigned)e->stats.stimpaks);
        gfx_text(24, 40, 1, acc, buf);
        for (uint16_t i = 0; i < e->inv.count && i < 10u; i++) {
            const Fnv2ItemRec *it = gameplay_find_item(e, e->inv.items[i].form_id);
            snprintf(buf, sizeof(buf), "%c %-26s x%u (%u%%)",
                     (e->pipboy_cursor == (int)i) ? '>' : ' ',
                     it ? it->name : "Item", (unsigned)e->inv.items[i].count,
                     (unsigned)e->inv.items[i].condition_pct);
            gfx_text(24, 58 + (int)i * 15, 1, (e->pipboy_cursor == (int)i) ? 0xFFFFFFFFu : acc, buf);
        }
    } else {
        static const char *kSubs[4] = { "QUESTS", "WORLD MAP", "NOTES", "RADIO" };
        for (int s = 0; s < 4; s++) {
            gfx_text(24 + s * 102, 38, 1, (e->pipboy_sub == s) ? 0xFFFFFFFFu : acc, kSubs[s]);
        }
        if (e->pipboy_sub == 3) {
            static const char *kRad[RADIO_COUNT] = {
                "RADIO OFF (DYNAMIC SCORE)", "RADIO NEW VEGAS (MR. NV)",
                "MOJAVE MUSIC RADIO", "BLACK MOUNTAIN RADIO (TABITHA)",
                "MYSTERIOUS BROADCAST (OWB)", "SIERRA MADRE BROADCAST (DM)"
            };
            for (int r = 0; r < RADIO_COUNT; r++) {
                snprintf(buf, sizeof(buf), "%c %s", (e->radio_station == (uint8_t)r) ? '*' : ' ', kRad[r]);
                gfx_text(28, 62 + r * 16, 1, (e->radio_station == (uint8_t)r) ? 0xFFFFFFFFu : acc, buf);
            }
        } else if (e->pipboy_sub == 1) {
            snprintf(buf, sizeof(buf), "MAP MARKERS: %u FAST TRAVEL ([CROSS] TRAVEL)", (unsigned)e->marker_count);
            gfx_text(28, 60, 1, acc, buf);
            for (uint32_t i = 0; i < e->marker_count && i < 10u; i++) {
                snprintf(buf, sizeof(buf), "%c %s", (e->pipboy_cursor == (int)i) ? '>' : ' ', e->markers[i].name);
                gfx_text(28, 76 + (int)i * 14, 1, (e->pipboy_cursor == (int)i) ? 0xFFFFFFFFu : acc, buf);
            }
        } else if (e->pipboy_sub == 2) {
            /* Live unlocked notes (#23) */
            ha->pipboy_unlocked_notes_shown = 0;
            snprintf(buf, sizeof(buf), "UNLOCKED NOTES & HOLOTAPES (%u)", (unsigned)e->notes_count);
            gfx_text(28, 60, 1, acc, buf);
            for (uint16_t i = 0; i < e->notes_count && i < 8u; i++) {
                const Fnv2NoteRec *nr = find_note_db(e, e->notes_unlocked[i]);
                snprintf(buf, sizeof(buf), "%c %s", (e->pipboy_cursor == (int)i) ? '>' : ' ',
                         nr ? nr->title : "Holotape Log");
                gfx_text(28, 76 + (int)i * 14, 1, 0xFFFFFFFFu, buf);
                ha->pipboy_unlocked_notes_shown++;
            }
        } else {
            /* Live runtime quest log (#23) */
            ha->pipboy_active_quests_shown = 0;
            snprintf(buf, sizeof(buf), "RUNTIME QUEST LOG (%u)", (unsigned)e->quest_count);
            gfx_text(28, 60, 1, acc, buf);
            for (uint16_t i = 0; i < e->quest_count && i < 8u; i++) {
                const Fnv2QuestRuntime *qr = &e->quests[i];
                const Fnv2QuestRec *qd = find_quest_db(e, qr->quest_form_id);
                snprintf(buf, sizeof(buf), "%s %-28s [STG %u]",
                         qr->completed ? "[DONE]" : "[ACT] ",
                         qd ? qd->title : "Mojave Quest", (unsigned)qr->stage);
                gfx_text(28, 76 + (int)i * 14, 1, qr->completed ? 0xFFA0A0A0u : 0xFFFFFFFFu, buf);
                ha->pipboy_active_quests_shown++;
            }
        }
    }
    gfx_text(22, 246, 1, acc, "[L/R] TAB   [D-PAD] SELECT   [CROSS] USE   [SELECT] CLOSE");
}
