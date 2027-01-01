#include "gfx/gfx_internal.h"

#include <stdio.h>
#include <string.h>

static void draw_bar(int x, int y, int w, int h, float frac, uint32_t fill, uint32_t border) {
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    gfx_rect(x, y, w, h, 0xB8080604u);
    gfx_frame(x, y, w, h, border);
    int fw = (int)((float)(w - 2) * frac + 0.5f);
    if (fw > 0) gfx_rect(x + 1, y + 1, fw, h - 2, fill);
}

static void draw_title_overlay(const EngineV2 *e, uint32_t acc) {
    gfx_rect(20, 26, 2, 60, acc);
    gfx_text_shadow(32, 34, 3, acc, "FALLOUT");
    gfx_text_shadow(36, 58, 2, 0xFFFFFFFFu, "NEW VEGAS");
    gfx_text_shadow(36, 76, 1, 0xFFD8D0C0u, "MOJAVE EDITION  PSP V2.0.0-ALPHA.1");

    int mx = 232, my = 150, mw = 228, mh = 96;
    gfx_rect(mx, my, mw, mh, 0xCC120D08u);
    gfx_frame(mx, my, mw, mh, acc);
    static const char *kItems[4] = { "NEW GAME", "CONTINUE / LOAD", "CONTROLS & CONFIG", "QUIT TO XMB" };
    for (int i = 0; i < 4; i++) {
        int sel = ((e->menu_cursor & 3) == i);
        if (sel) gfx_rect(mx + 6, my + 8 + i * 20, mw - 12, 16, 0x5542B6FFu);
        gfx_text_shadow(mx + 14, my + 12 + i * 20, 1, sel ? 0xFFFFFFFFu : acc, kItems[i]);
    }
    gfx_text(22, 254, 1, 0xFFD8CFC2u, "[CROSS] SELECT   [START] QUICK PLAY   [L+R+SEL] PERF");
}

static void draw_play_hud(const EngineV2 *e, uint32_t acc) {
    char buf[96];
    gfx_text_shadow(12, 8, 1, acc, e->cell_hdr.name[0] ? e->cell_hdr.name : "MOJAVE WASTELAND");
    if (e->quest_count > 0u && e->quests_db_count > 0u) {
        gfx_text_shadow(12, 19, 1, 0xFFE8E2D8u, e->quests_db[0].objective);
    }

    int fps_i = (int)((e->fps_smoothed > 1.0f ? e->fps_smoothed : 30.0f) + 0.5f);
    snprintf(buf, sizeof(buf), "LVL %u  CAPS %d  %2dFPS",
             (unsigned)e->stats.level, (int)e->stats.caps, fps_i);
    int tx = 468 - (int)strlen(buf) * 6;
    if (tx < 290) tx = 290;
    gfx_text_shadow(tx, 8, 1, acc, buf);

    if (e->is_self_test_fixture || e->diagnostic_room_active) {
        gfx_hud_audit_mut()->self_test_watermark_drawn = 1;
        gfx_rect(128, 30, 224, 13, 0xCC1C1006u);
        gfx_frame(128, 30, 224, 13, 0xFF40B8FFu);
        gfx_text(134, 33, 1, 0xFF80D4FFu,
                 e->diagnostic_room_active ? "DIAGNOSTIC ROOM - NO RETAIL DATA" : "SELF-TEST FIXTURE - NO RETAIL DATA");
    }

    uint32_t cc = e->interact_is_steal ? 0xFF4048FFu : acc;
    gfx_rect(238, 132, 4, 1, cc); gfx_rect(238, 140, 4, 1, cc);
    gfx_rect(234, 136, 1, 4, cc); gfx_rect(244, 136, 1, 4, cc);

    if (e->interact_prompt[0]) {
        int px = 136, py = 186, pw = 208, ph = 18;
        gfx_hud_clamp_rect(&px, &py, &pw, &ph);
        gfx_rect(px, py, pw, ph, 0xD0100C08u);
        gfx_frame(px, py, pw, ph, cc);
        gfx_text_shadow(px + 8, py + 5, 1, e->interact_is_steal ? 0xFF5560FFu : 0xFFFFFFFFu, e->interact_prompt);
    }

    if (e->player_swimming) {
        int o2 = (int)(e->player_o2 + 0.5f);
        snprintf(buf, sizeof(buf), "SWIMMING O2:%3d%%", o2);
        gfx_rect(176, 206, 128, 18, 0xCC08141Cu);
        draw_bar(182, 218, 116, 4, e->player_o2 * 0.01f, 0xFFE8C840u, 0xFFE8C840u);
        gfx_text(182, 208, 1, 0xFFFFFFFFu, buf);
    }

    snprintf(buf, sizeof(buf), "HP %d/%d  STIM:%u",
             (int)e->stats.hp, (int)e->stats.max_hp, (unsigned)e->stats.stimpaks);
    gfx_text_shadow(14, 224, 1, acc, buf);
    draw_bar(14, 234, 146, 10, (e->stats.max_hp > 0.0f) ? (e->stats.hp / e->stats.max_hp) : 1.0f, acc, acc);
    gfx_rect(14, 248, 146, 1, acc);
    gfx_text(18, 252, 1, acc, "NW    N    NE    E");

    static const char *kAmmo[FNV2_AMMO_COUNT] = { "STD", "HP", "AP", "OC", "MC" };
    snprintf(buf, sizeof(buf), "[L]VATS [R]FIRE %u/%u %s",
             (unsigned)e->weapon.mag_cur, (unsigned)e->weapon.reserve_ammo,
             kAmmo[e->weapon.ammo_subtype < FNV2_AMMO_COUNT ? e->weapon.ammo_subtype : 0u]);
    gfx_text_shadow(286, 224, 1, acc, buf);
    draw_bar(320, 234, 146, 10, (e->stats.max_ap > 0.0f) ? (e->stats.ap / e->stats.max_ap) : 1.0f, acc, acc);
    snprintf(buf, sizeof(buf), "CND:%d%%  AP:%d", (int)e->weapon.condition_pct, (int)e->stats.ap);
    gfx_text(320, 252, 1, 0xFFE8E2D8u, buf);

    if (e->perf_monitor) {
        gfx_rect(244, 44, 224, 66, 0xD80A0806u);
        gfx_frame(244, 44, 224, 66, acc);
        snprintf(buf, sizeof(buf), "%s %s", e->cfg.cpu_222 ? "222MHz" : "333MHz", edram_me_label());
        gfx_text(250, 50, 1, acc, buf);
        snprintf(buf, sizeof(buf), "EDRAM:%u/%uKB  SLOTS:%u",
                 (unsigned)(gfx_texpool_used_bytes() / 1024u),
                 (unsigned)(gfx_texpool_total_bytes() / 1024u),
                 (unsigned)gfx_texpool_slot_count());
        gfx_text(250, 62, 1, 0xFFFFFFFFu, buf);
        snprintf(buf, sizeof(buf), "REFS:%u/%u  DRAWS:%u",
                 (unsigned)e->perf_vis_refs, (unsigned)e->perf_tot_refs,
                 (unsigned)gfx_get_last_draw_audit()->draw_calls);
        gfx_text(250, 74, 1, 0xFFD8E4D8u, buf);
        snprintf(buf, sizeof(buf), "PACKS:%u  %s", (unsigned)e->vfs.pack_count, e->audio_status);
        gfx_text(250, 86, 1, acc, buf);
    }

    if (e->toast_timer > 0.0f && e->toast_msg[0]) {
        gfx_rect(90, 46, 300, 16, 0xD8141008u);
        gfx_frame(90, 46, 300, 16, acc);
        gfx_text(98, 50, 1, 0xFFFFFFFFu, e->toast_msg);
    }
}

void gfx_hud_draw(const EngineV2 *e) {
    if (!e) return;
    gfx_hud_audit_mut()->hud_frames++;
    uint32_t acc = gfx_theme_accent(e->cfg.hud_theme);
    char buf[96];

    if (e->mode == MODE_TITLE) { draw_title_overlay(e, acc); return; }

    if (e->mode == MODE_CHARGEN) {
        static const char *kSp[7] = { "STRENGTH", "PERCEPTION", "ENDURANCE", "CHARISMA", "INTELLIGENCE", "AGILITY", "LUCK" };
        gfx_rect(28, 22, 424, 228, 0xEC100C08u);
        gfx_frame(28, 22, 424, 228, acc);
        gfx_text_shadow(42, 32, 2, acc, "VIT-O-MATIC VIGOR TESTER");
        int sum = 0; for (int i = 0; i < 7; i++) sum += e->stats.special[i];
        snprintf(buf, sizeof(buf), "POINTS LEFT: %d   [L/R] ADJUST   [CROSS] CONFIRM", 40 - sum);
        gfx_text(42, 54, 1, 0xFFFFFFFFu, buf);
        for (int i = 0; i < 7; i++) {
            int sel = (e->menu_cursor % 7 == i);
            snprintf(buf, sizeof(buf), "%c %-14s  %2u", sel ? '>' : ' ', kSp[i], (unsigned)e->stats.special[i]);
            gfx_text(52, 74 + i * 20, 1, sel ? 0xFFFFFFFFu : acc, buf);
        }
        gfx_text(42, 226, 1, acc, "[UP/DN] STAT   [LEFT/RIGHT] -/+   [START/CROSS] BEGIN MOJAVE");
        return;
    }

    if (e->mode == MODE_CUTSCENE) {
        gfx_rect(0, 0, 480, 34, 0xFF000000u);
        gfx_rect(0, 224, 480, 48, 0xFF000000u);
        gfx_text_shadow(42, 118, 2, acc, "WAR. WAR NEVER CHANGES.");
        gfx_text(42, 238, 1, 0xFFFFFFFFu, "THE TRUTH IS... THE GAME WAS RIGGED FROM THE START.");
        gfx_text(320, 254, 1, acc, "[START/CROSS] SKIP");
        return;
    }

    if (e->mode == MODE_COMP_WHEEL) {
        draw_play_hud(e, acc);
        gfx_rect(96, 42, 288, 180, 0xE8100C08u);
        gfx_frame(96, 42, 288, 180, acc);
        gfx_text_shadow(112, 52, 1, acc, "COMPANION COMMAND WHEEL");
        static const char *kSl[8] = {
            "0: TOGGLE AGGRESSIVE / PASSIVE", "1: TOGGLE RANGED / MELEE",
            "2: WAIT HERE / FOLLOW ME",       "3: USE STIMPAK ON COMPANION",
            "4: TALK TO COMPANION",           "5: OPEN INVENTORY",
            "6: BACK UP / KEEP DISTANCE",     "7: CLOSE WHEEL"
        };
        for (int i = 0; i < 8; i++) {
            int sel = ((e->menu_cursor & 7) == i);
            snprintf(buf, sizeof(buf), "%c %s", sel ? '>' : ' ', kSl[i]);
            gfx_text(108, 72 + i * 16, 1, sel ? 0xFFFFFFFFu : acc, buf);
        }
        return;
    }

    if (e->mode == MODE_WAIT_MENU) {
        draw_play_hud(e, acc);
        gfx_rect(108, 76, 264, 112, 0xE8100C08u);
        gfx_frame(108, 76, 264, 112, acc);
        gfx_text_shadow(124, 88, 2, acc, "WAIT");
        int hrs = (e->wait_hours >= 1 && e->wait_hours <= 24) ? e->wait_hours : 1;
        snprintf(buf, sizeof(buf), "CURRENT: %02d:00  WAIT: %2d HOURS", (int)e->time_of_day % 24, hrs);
        gfx_text(124, 116, 1, 0xFFFFFFFFu, buf);
        draw_bar(124, 134, 232, 10, (float)hrs / 24.0f, acc, acc);
        gfx_text(124, 160, 1, acc, "[LEFT/RIGHT] HOURS  [CROSS] WAIT  [CIRCLE] BACK");
        return;
    }

    if (e->mode == MODE_DIALOGUE && e->dialogue.open) {
        gfx_rect(18, 134, 444, 126, 0xDC100C08u);
        gfx_frame(18, 134, 444, 126, acc);
        gfx_text_shadow(28, 142, 1, acc, e->dialogue.speaker_name);
        gfx_text(28, 156, 1, 0xFFFFFFFFu, e->dialogue.npc_line);
        for (int i = 0; i < e->dialogue.opt_count && i < 5; i++) {
            int sel = (i == e->dialogue.selected);
            if (sel) gfx_rect(26, 178 + i * 15, 428, 13, 0x4842B6FFu);
            gfx_text(30, 181 + i * 15, 1, sel ? 0xFFFFFFFFu : acc, e->dialogue.opts[i].text);
        }
        return;
    }

    if (e->mode == MODE_VATS && e->vats.active) {
        draw_play_hud(e, acc);
        gfx_rect(144, 54, 192, 108, 0xD80A140Au);
        gfx_frame(144, 54, 192, 108, 0xFF55FF48u);
        gfx_text_shadow(154, 62, 1, 0xFF55FF48u, "V.A.T.S. TARGETING");
        static const char *kLimbs[5] = { "HEAD", "TORSO", "L-ARM", "R-ARM", "LEGS" };
        for (int i = 0; i < 5; i++) {
            snprintf(buf, sizeof(buf), "%c %-6s %2d%%",
                     (e->vats.selected_limb == (uint8_t)i) ? '>' : ' ', kLimbs[i], e->vats.hit_chance[i]);
            gfx_text(158, 80 + i * 14, 1, 0xFFFFFFFFu, buf);
        }
        return;
    }

    if (e->mode == MODE_PAUSE) {
        draw_play_hud(e, acc);
        gfx_rect(96, 36, 288, 198, 0xEA120D08u);
        gfx_frame(96, 36, 288, 198, acc);
        gfx_text_shadow(112, 46, 2, acc, "PAUSED / CONFIG");
        static const char *kPre[3] = { "CLASSIC D-PAD", "FACE CAM", "SOUTHPAW" };
        const char *rows[7];
        char r3[48], r4[48], r5[48];
        snprintf(r3, sizeof(r3), "CONTROLS: %s", kPre[e->cfg.control_preset % 3u]);
        snprintf(r4, sizeof(r4), "CPU CLOCK: %s", e->cfg.cpu_222 ? "222 MHZ" : "333 MHZ");
        snprintf(r5, sizeof(r5), "4MB EDRAM PRX: %s", e->cfg.edram_4mb_prx ? "ON (RESTART)" : "OFF/AUTO");
        rows[0] = "RESUME GAME"; rows[1] = "SAVE GAME (SLOT 1)"; rows[2] = "LOAD GAME (SLOT 1)";
        rows[3] = r3; rows[4] = r4; rows[5] = r5; rows[6] = "RETURN TO TITLE";
        for (int i = 0; i < 7; i++) {
            int sel = ((e->menu_cursor % 7) == i);
            snprintf(buf, sizeof(buf), "%c %s", sel ? '>' : ' ', rows[i]);
            gfx_text(112, 72 + i * 20, 1, sel ? 0xFFFFFFFFu : acc, buf);
        }
        gfx_text(112, 218, 1, acc, "[UP/DN] MOVE   [CROSS] SELECT   [CIRCLE] RESUME");
        return;
    }

    if (e->mode == MODE_MINIGAME && e->minigame.active) {
        gfx_rect(64, 44, 352, 184, 0xEC100C08u);
        gfx_frame(64, 44, 352, 184, acc);
        gfx_text_shadow(80, 56, 2, acc, "MINIGAME");
        gfx_text(80, 86, 1, 0xFFFFFFFFu, e->minigame.status_msg);
        snprintf(buf, sizeof(buf), "ATTEMPTS:%d  SCORE:%d  BET:%d CAPS",
                 e->minigame.attempts_left, e->minigame.player_score, e->minigame.bet_caps);
        gfx_text(80, 114, 1, acc, buf);
        gfx_text(80, 198, 1, acc, "[LEFT/RIGHT] ADJUST  [CROSS] ACTION  [SQUARE] STAND  [CIRCLE] QUIT");
        return;
    }

    if (e->mode == MODE_ENDING) {
        gfx_rect(24, 24, 432, 224, 0xF00C0A08u);
        gfx_frame(24, 24, 432, 224, acc);
        gfx_text_shadow(44, 44, 2, acc, "WAR. WAR NEVER CHANGES.");
        gfx_text(44, 84, 1, 0xFFFFFFFFu, "THE COURIER'S CHOICES RESHAPED THE MOJAVE WASTELAND.");
        gfx_text(44, 216, 1, acc, "[CROSS] RETURN TO TITLE");
        return;
    }
    draw_play_hud(e, acc);
}
