#ifdef TARGET_PSP

#include "engine_types.h"
#include <pspgu.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

typedef struct HudVert { uint32_t color; int16_t x, y, z; } HudVert;

static void hud_rect(int x, int y, int w, int h, uint32_t color) {
    HudVert *v = (HudVert *)sceGuGetMemory(2 * sizeof(HudVert));
    v[0].color = color; v[0].x = (int16_t)x;       v[0].y = (int16_t)y;       v[0].z = 0;
    v[1].color = color; v[1].x = (int16_t)(x + w); v[1].y = (int16_t)(y + h); v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
}

static void hud_frame(int x, int y, int w, int h, uint32_t color) {
    hud_rect(x, y, w, 1, color);
    hud_rect(x, y + h - 1, w, 1, color);
    hud_rect(x, y, 1, h, color);
    hud_rect(x + w - 1, y, 1, h, color);
}

static void hud_brackets(int x, int y, int w, int h, int len, uint32_t color) {
    hud_rect(x, y, len, 1, color); hud_rect(x, y, 1, len, color);
    hud_rect(x + w - len, y, len, 1, color); hud_rect(x + w - 1, y, 1, len, color);
    hud_rect(x, y + h - 1, len, 1, color); hud_rect(x, y + h - len, 1, len, color);
    hud_rect(x + w - len, y + h - 1, len, 1, color); hud_rect(x + w - 1, y + h - len, 1, len, color);
}

static const uint8_t *glyph_5row(char c, uint8_t out[5]) {
    c = (char)toupper((unsigned char)c);
    static const uint8_t zero[5] = {0,0,0,0,0};
    memcpy(out, zero, 5);
    switch (c) {
        case 'A': { uint8_t r[5]={6,9,15,9,9}; memcpy(out,r,5); break; }
        case 'B': { uint8_t r[5]={14,9,14,9,14}; memcpy(out,r,5); break; }
        case 'C': { uint8_t r[5]={7,8,8,8,7}; memcpy(out,r,5); break; }
        case 'D': { uint8_t r[5]={14,9,9,9,14}; memcpy(out,r,5); break; }
        case 'E': { uint8_t r[5]={15,8,14,8,15}; memcpy(out,r,5); break; }
        case 'F': { uint8_t r[5]={15,8,14,8,8}; memcpy(out,r,5); break; }
        case 'G': { uint8_t r[5]={7,8,11,9,7}; memcpy(out,r,5); break; }
        case 'H': { uint8_t r[5]={9,9,15,9,9}; memcpy(out,r,5); break; }
        case 'I': { uint8_t r[5]={14,4,4,4,14}; memcpy(out,r,5); break; }
        case 'J': { uint8_t r[5]={3,1,1,9,6}; memcpy(out,r,5); break; }
        case 'K': { uint8_t r[5]={9,10,12,10,9}; memcpy(out,r,5); break; }
        case 'L': { uint8_t r[5]={8,8,8,8,15}; memcpy(out,r,5); break; }
        case 'M': { uint8_t r[5]={9,15,15,9,9}; memcpy(out,r,5); break; }
        case 'N': { uint8_t r[5]={9,13,11,9,9}; memcpy(out,r,5); break; }
        case 'O': { uint8_t r[5]={6,9,9,9,6}; memcpy(out,r,5); break; }
        case 'P': { uint8_t r[5]={14,9,14,8,8}; memcpy(out,r,5); break; }
        case 'Q': { uint8_t r[5]={6,9,9,11,7}; memcpy(out,r,5); break; }
        case 'R': { uint8_t r[5]={14,9,14,10,9}; memcpy(out,r,5); break; }
        case 'S': { uint8_t r[5]={7,8,6,1,14}; memcpy(out,r,5); break; }
        case 'T': { uint8_t r[5]={15,4,4,4,4}; memcpy(out,r,5); break; }
        case 'U': { uint8_t r[5]={9,9,9,9,6}; memcpy(out,r,5); break; }
        case 'V': { uint8_t r[5]={9,9,9,6,4}; memcpy(out,r,5); break; }
        case 'W': { uint8_t r[5]={9,9,15,15,9}; memcpy(out,r,5); break; }
        case 'X': { uint8_t r[5]={9,9,6,9,9}; memcpy(out,r,5); break; }
        case 'Y': { uint8_t r[5]={9,9,6,4,4}; memcpy(out,r,5); break; }
        case 'Z': { uint8_t r[5]={15,1,6,8,15}; memcpy(out,r,5); break; }
        case '0': { uint8_t r[5]={6,11,13,9,6}; memcpy(out,r,5); break; }
        case '1': { uint8_t r[5]={4,12,4,4,14}; memcpy(out,r,5); break; }
        case '2': { uint8_t r[5]={14,1,6,8,15}; memcpy(out,r,5); break; }
        case '3': { uint8_t r[5]={14,1,6,1,14}; memcpy(out,r,5); break; }
        case '4': { uint8_t r[5]={9,9,15,1,1}; memcpy(out,r,5); break; }
        case '5': { uint8_t r[5]={15,8,14,1,14}; memcpy(out,r,5); break; }
        case '6': { uint8_t r[5]={7,8,14,9,6}; memcpy(out,r,5); break; }
        case '7': { uint8_t r[5]={15,1,2,4,4}; memcpy(out,r,5); break; }
        case '8': { uint8_t r[5]={6,9,6,9,6}; memcpy(out,r,5); break; }
        case '9': { uint8_t r[5]={6,9,7,1,14}; memcpy(out,r,5); break; }
        case ':': { uint8_t r[5]={0,4,0,4,0}; memcpy(out,r,5); break; }
        case '.': { uint8_t r[5]={0,0,0,0,4}; memcpy(out,r,5); break; }
        case '-': { uint8_t r[5]={0,0,14,0,0}; memcpy(out,r,5); break; }
        case '/': { uint8_t r[5]={1,2,4,8,0}; memcpy(out,r,5); break; }
        case '%': { uint8_t r[5]={9,2,4,8,9}; memcpy(out,r,5); break; }
        case '!': { uint8_t r[5]={4,4,4,0,4}; memcpy(out,r,5); break; }
        case '?': { uint8_t r[5]={14,1,6,0,4}; memcpy(out,r,5); break; }
        case '[': { uint8_t r[5]={6,4,4,4,6}; memcpy(out,r,5); break; }
        case ']': { uint8_t r[5]={6,2,2,2,6}; memcpy(out,r,5); break; }
        case '(': { uint8_t r[5]={2,4,4,4,2}; memcpy(out,r,5); break; }
        case ')': { uint8_t r[5]={4,2,2,2,4}; memcpy(out,r,5); break; }
        case '+': { uint8_t r[5]={0,4,14,4,0}; memcpy(out,r,5); break; }
        case ',': { uint8_t r[5]={0,0,0,4,8}; memcpy(out,r,5); break; }
        case '*': { uint8_t r[5]={0,10,4,10,0}; memcpy(out,r,5); break; }
        default: break;
    }
    return out;
}

static void hud_text(int x, int y, int scale, uint32_t color, const char *str) {
    int cx = x;
    while (*str) {
        if (*str != ' ') {
            uint8_t rows[5];
            glyph_5row(*str, rows);
            for (int r = 0; r < 5; r++) {
                for (int c = 0; c < 4; c++) {
                    if (rows[r] & (1 << (3 - c))) {
                        hud_rect(cx + c * scale, y + r * scale, scale, scale, color);
                    }
                }
            }
        }
        cx += 5 * scale;
        str++;
    }
}

static uint32_t accent_color(int theme) {
    if (theme == FNVPSP_THEME_GREEN) return 0xFF78FF4Au;
    if (theme == FNVPSP_THEME_WHITE) return 0xFFFAF7F5u;
    return 0xFF42B6FFu; /* Mojave Amber */
}

static int project_to_screen(const EngineState *s, Vec3 world, int *out_x, int *out_y) {
    Vec3 f = { s->cam_look.x - s->cam_eye.x, s->cam_look.y - s->cam_eye.y, s->cam_look.z - s->cam_eye.z };
    float fl = sqrtf(f.x*f.x + f.y*f.y + f.z*f.z);
    if (fl < 0.001f) return 0;
    f.x /= fl; f.y /= fl; f.z /= fl;
    Vec3 r = { -f.z, 0.0f, f.x };
    float rl = sqrtf(r.x*r.x + r.z*r.z);
    if (rl > 0.001f) { r.x /= rl; r.z /= rl; }
    Vec3 u = { r.y*f.z - r.z*f.y, r.z*f.x - r.x*f.z, r.x*f.y - r.y*f.x };
    Vec3 d = { world.x - s->cam_eye.x, world.y - s->cam_eye.y, world.z - s->cam_eye.z };
    float z = d.x*f.x + d.y*f.y + d.z*f.z;
    if (z < 0.4f) return 0;
    float x = d.x*r.x + d.y*r.y + d.z*r.z;
    float y = d.x*u.x + d.y*u.y + d.z*u.z;
    float fov_scale = 1.0f / tanf(29.0f * 0.0174533f);
    float aspect = 480.0f / 272.0f;
    float ndc_x = (x / (z * aspect)) * fov_scale;
    float ndc_y = (y / z) * fov_scale;
    *out_x = (int)(240.0f + ndc_x * 240.0f);
    *out_y = (int)(136.0f - ndc_y * 136.0f);
    return (*out_x >= 0 && *out_x <= 480 && *out_y >= 0 && *out_y <= 272);
}

static void draw_fnv_compass(const EngineState *s, uint32_t acc, uint32_t dim) {
    int cx = 152, cy = 8, cw = 176, ch = 18;
    hud_rect(cx, cy, cw, ch, 0xA80C0A08u);
    hud_frame(cx, cy, cw, ch, dim);

    const char *dirs[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    float cam_deg = s->cam_yaw * 57.2958f;
    for (int i = 0; i < 8; i++) {
        float diff = fmodf((float)i * 45.0f - cam_deg + 540.0f, 360.0f) - 180.0f;
        if (fabsf(diff) > 80.0f) continue;
        int sx = cx + cw / 2 + (int)(diff * 1.05f);
        if (sx < cx + 6 || sx > cx + cw - 10) continue;
        hud_text(sx - (strlen(dirs[i]) > 1 ? 4 : 2), cy + 5, 1, acc, dirs[i]);
        hud_rect(sx, cy + ch - 4, 1, 4, acc);
    }

    /* Hostile red threat ticks & quest marker */
    for (int i = 0; i < s->enemy_count; i++) {
        const ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying) continue;
        float bear = atan2f(e->pos.x - s->player_pos.x, -(e->pos.z - s->player_pos.z)) * 57.2958f;
        float diff = fmodf(bear - cam_deg + 540.0f, 360.0f) - 180.0f;
        if (fabsf(diff) > 80.0f) continue;
        int sx = cx + cw / 2 + (int)(diff * 1.05f);
        if (sx >= cx + 4 && sx <= cx + cw - 4) {
            hud_rect(sx - 1, cy + 2, 3, 5, e->is_hostile ? 0xFF3838FFu : 0xFF78FF4Au);
        }
    }
    hud_rect(cx + cw / 2, cy, 1, 3, 0xFFFFFFFFu);
}

static void draw_title_screen(const EngineState *s, uint32_t acc) {
    char buf[80];
    hud_rect(0, 0, 480, 272, 0x88080604u);
    /* Retro CRT scanline accent bands */
    hud_rect(0, 34, 480, 2, acc);
    hud_rect(0, 232, 480, 2, acc);
    hud_brackets(28, 48, 424, 172, 16, acc);

    hud_text(74, 68, 3, acc, "FALLOUT");
    hud_text(82, 92, 2, 0xFFFFFFFFu, "NEW VEGAS");
    hud_text(82, 114, 1, 0xFF78FF4Au, "PSP-2000/3000 HYBRID PORT  V0.3.0");

    hud_rect(64, 134, 352, 48, 0xC00A0806u);
    hud_frame(64, 134, 352, 48, acc);
    snprintf(buf, sizeof(buf), "PLUGINS:%u  CELLS:%u  QUESTS:%u  PMAP:%u",
             (unsigned)s->manifest.plugin_count, (unsigned)s->manifest.cell_count,
             (unsigned)s->manifest.quest_count, (unsigned)s->manifest.pmap_count);
    hud_text(74, 144, 1, acc, buf);
    snprintf(buf, sizeof(buf), "DLG:%u/%u  PMDL:%s  PTEX:%s  PANM:%s",
             (unsigned)s->manifest.dlg_topic_count, (unsigned)s->manifest.dlg_line_count,
             s->manifest.has_custom_pmdl ? "YES" : "DEMO",
             s->manifest.has_ground_ptex ? "VRAM" : "PROC",
             s->manifest.has_baked_panm ? "YES" : "PROC");
    hud_text(74, 160, 1, 0xFFD8D8D8u, buf);

    if (((int)(s->time_sec * 2.5f) & 1) == 0) {
        hud_text(132, 198, 1, 0xFFFFFFFFu, "PRESS [START] OR [R] TO ENTER MOJAVE");
    }
    hud_text(112, 244, 1, acc, "THIRD-PERSON ONLY  R:FIRE  L:V.A.T.S.");
}

void engine_ui_draw_hud(const EngineState *s) {
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_FOG);

    uint32_t acc = accent_color(s->cfg.hud_theme);
    uint32_t dim = (acc & 0x00FFFFFFu) | 0x70000000u;
    uint32_t bg  = 0xB40E0B08u;
    char buf[96];

    if (s->mode == MODE_TITLE) {
        draw_title_screen(s, acc);
        return;
    }

    /* Authentic FNV Top-Center Scrolling Compass */
    draw_fnv_compass(s, acc, dim);

    /* Top-Left: Active Cell & Objective */
    hud_rect(8, 8, 138, 22, bg);
    hud_brackets(8, 8, 138, 22, 6, acc);
    snprintf(buf, sizeof(buf), "%.20s", s->manifest.active_cell);
    hud_text(13, 12, 1, acc, buf);
    snprintf(buf, sizeof(buf), "%.22s", s->quest.completed ? "QUEST COMPLETE" : s->quest.objective);
    hud_text(13, 21, 1, 0xFFD0D0D0u, buf);

    /* Top-Right: Telemetry */
    hud_rect(334, 8, 138, 22, bg);
    hud_brackets(334, 8, 138, 22, 6, acc);
    snprintf(buf, sizeof(buf), "%2.0f FPS LVL %d",
             s->fps_smoothed > 1.0f ? s->fps_smoothed : 30.0f, (int)s->player_stats.level);
    hud_text(340, 12, 1, acc, buf);
    snprintf(buf, sizeof(buf), "XP:%d CAPS:%d", (int)s->player_stats.xp, (int)s->player_stats.caps);
    hud_text(340, 21, 1, 0xFFD0D0D0u, buf);

    /* Bottom-Left: FNV Bracketed HP Bar + Segmented Ticks + Stimpak */
    hud_rect(8, 226, 132, 38, bg);
    hud_brackets(8, 226, 132, 38, 7, acc);
    int stim_idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "STIMPAK");
    int stim_qty = (stim_idx >= 0) ? (int)s->inventory.items[stim_idx].quantity : 0;
    snprintf(buf, sizeof(buf), "HP  [L]VATS STIM:%d", stim_qty);
    hud_text(14, 231, 1, acc, buf);
    hud_rect(14, 241, 118, 9, 0xAA201812u);
    int hp_w = (s->player_stats.hp_max > 0) ? (s->player_stats.hp * 118) / s->player_stats.hp_max : 0;
    if (hp_w > 0) hud_rect(14, 241, hp_w, 9, acc);
    for (int t = 1; t < 10; t++) hud_rect(14 + t * 12, 241, 1, 9, 0xAA0A0806u);
    snprintf(buf, sizeof(buf), "%d/%d  DT:%d", (int)s->player_stats.hp, (int)s->player_stats.hp_max, (int)s->player_stats.dt);
    hud_text(14, 253, 1, 0xFFE8E8E8u, buf);

    /* Bottom-Right: FNV Bracketed AP Bar + CND + Large Ammo */
    hud_rect(340, 226, 132, 38, bg);
    hud_brackets(340, 226, 132, 38, 7, acc);
    snprintf(buf, sizeof(buf), "AP  [R]FIRE %2d/%d", s->player_ammo, (int)s->weapon.clip_size);
    hud_text(346, 231, 1, acc, buf);
    hud_rect(346, 241, 118, 9, 0xAA201812u);
    int ap_w = (s->player_stats.ap_max > 0) ? (s->player_stats.ap * 118) / s->player_stats.ap_max : 0;
    if (ap_w > 0) hud_rect(346, 241, ap_w, 9, 0xFF78FF4Au);
    for (int t = 1; t < 10; t++) hud_rect(346 + t * 12, 241, 1, 9, 0xAA0A0806u);
    hud_text(346, 253, 1, 0xFFD0D0D0u, s->reload_timer > 0.0f ? "RELOADING..." : s->weapon.name);

    /* Center Reticle (Third-Person Only, No ADS!) */
    if (!s->vats.active && !s->pipboy_open && !s->dialogue.active) {
        int rx = 240, ry = 128;
        uint32_t rc = (s->hit_marker_timer > 0.0f) ? 0xFF4040FFu : acc;
        hud_rect(rx - 9, ry, 5, 1, rc); hud_rect(rx + 4, ry, 5, 1, rc);
        hud_rect(rx, ry - 8, 1, 4, rc); hud_rect(rx, ry + 4, 1, 4, rc);
    }

    /* Interact Prompt */
    if (!s->vats.active && !s->pipboy_open && !s->dialogue.active && s->interact_prompt[0]) {
        hud_rect(144, 198, 192, 18, 0xD0081808u);
        hud_frame(144, 198, 192, 18, acc);
        snprintf(buf, sizeof(buf), "[INTERACT] %.22s", s->interact_prompt);
        hud_text(152, 204, 1, 0xFFFFFFFFu, buf);
    }

    /* 3D-Projected V.A.T.S. Body-Part Lock Brackets & Callout Panel */
    if (s->vats.active && s->vats.target_idx >= 0 && s->vats.target_idx < s->enemy_count) {
        const ActorEntity *t = &s->enemies[s->vats.target_idx];
        float dist = engine_dist3(s->player_pos, t->pos);
        Vec3 eye = { s->player_pos.x, s->player_pos.y + 1.35f, s->player_pos.z };
        Vec3 part_pt = { t->pos.x, t->pos.y + (s->vats.selected_part == FNV_PART_HEAD ? 1.55f : 1.05f), t->pos.z };
        int los = physics_has_los(eye, part_pt, s->props, s->prop_count);
        int sx = 260, sy = 120;
        if (project_to_screen(s, part_pt, &sx, &sy)) {
            uint32_t lc = los ? 0xFF78FF4Au : 0xFF4040FFu;
            hud_brackets(sx - 18, sy - 18, 36, 36, 8, lc);
            int hc_sel = los ? fnv_calc_vats_hit_chance(&s->player_stats, &s->weapon, dist, s->vats.selected_part) : 0;
            snprintf(buf, sizeof(buf), "%s %d%%", fnv_body_part_name(s->vats.selected_part), hc_sel);
            hud_rect(sx + 22, sy - 8, 66, 14, 0xD0061608u);
            hud_frame(sx + 22, sy - 8, 66, 14, lc);
            hud_text(sx + 26, sy - 3, 1, 0xFFFFFFFFu, buf);
        }

        uint32_t vg = 0xFF78FF4Au;
        hud_rect(12, 48, 178, 152, 0xCC061608u);
        hud_brackets(12, 48, 178, 152, 8, vg);
        hud_text(20, 55, 1, vg, los ? "V.A.T.S. TARGETING" : "V.A.T.S. (COVER!)");
        hud_text(20, 66, 1, 0xFFFFFFFFu, t->name);
        snprintf(buf, sizeof(buf), "HP %d/%d  QUEUED:%d", (int)t->stats.hp, (int)t->stats.hp_max, s->vats.queue_count);
        hud_text(20, 77, 1, vg, buf);
        for (int p = 0; p < FNV_PART_COUNT; p++) {
            int py = 93 + p * 14;
            int sel = (p == (int)s->vats.selected_part);
            if (sel) hud_rect(18, py - 2, 166, 12, 0x8030A040u);
            int hc = los ? fnv_calc_vats_hit_chance(&s->player_stats, &s->weapon, dist, (FnvBodyPart)p) : 0;
            snprintf(buf, sizeof(buf), "%-6s  %2d%% HIT", fnv_body_part_name((FnvBodyPart)p), hc);
            hud_text(22, py, 1, sel ? 0xFFFFFFFFu : vg, buf);
        }
        hud_text(20, 184, 1, vg, "[R] QUEUE/GO  [L] EXIT");
    }

    /* Authentic FNV Dialogue Box */
    if (s->dialogue.active) {
        const DialogueState *d = &s->dialogue;
        hud_rect(20, 146, 440, 114, 0xE60B0907u);
        hud_brackets(20, 146, 440, 114, 10, acc);
        hud_text(30, 153, 1, acc, d->speaker);
        /* Typewriter subtitle split across 2 lines */
        int max_c = (int)d->reveal_chars;
        if (max_c < 1) max_c = 1;
        char l1[68], l2[68];
        int slen = (int)strlen(d->subtitle);
        if (max_c > slen) max_c = slen;
        int n1 = max_c < 64 ? max_c : 64;
        memcpy(l1, d->subtitle, (size_t)n1); l1[n1] = '\0';
        hud_text(30, 166, 1, 0xFFFFFFFFu, l1);
        if (max_c > 64) {
            int n2 = max_c - 64; if (n2 > 64) n2 = 64;
            memcpy(l2, d->subtitle + 64, (size_t)n2); l2[n2] = '\0';
            hud_text(30, 177, 1, 0xFFFFFFFFu, l2);
        }
        hud_rect(28, 190, 424, 1, dim);
        for (int i = 0; i < d->option_count; i++) {
            const DlgOptionRam *opt = &d->options[i];
            int oy = 197 + i * 14;
            int sel = (i == d->selected);
            if (sel) hud_rect(28, oy - 2, 424, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
            if (opt->skill_id > 0 && opt->skill_req > 0) {
                int pv = dialogue_player_skill_value(&s->player_stats, opt->skill_id);
                snprintf(buf, sizeof(buf), "[%s %d/%d] %.46s",
                         dialogue_skill_name(opt->skill_id), pv, (int)opt->skill_req, opt->prompt);
            } else {
                snprintf(buf, sizeof(buf), "%.64s", opt->prompt);
            }
            hud_text(34, oy, 1, sel ? 0xFFFFFFFFu : acc, buf);
        }
    }

    if (s->vats.banner_timer > 0.0f && s->vats.last_banner[0]) {
        hud_rect(112, 34, 256, 15, 0xD0081808u);
        hud_frame(112, 34, 256, 15, acc);
        hud_text(120, 39, 1, 0xFFFFFFFFu, s->vats.last_banner);
    }

    /* 4-Tab Pip-Boy 3000 ([SELECT]: STATS | ITEMS | DATA | MAP) */
    if (s->pipboy_open) {
        hud_rect(36, 36, 408, 188, 0xEC08120Au);
        hud_brackets(36, 36, 408, 188, 10, acc);
        hud_text(50, 44, 2, acc, "PIP-BOY 3000");
        const char *tabs[4] = { "STATS", "ITEMS", "DATA", "MAP" };
        for (int ti = 0; ti < 4; ti++) {
            int tx = 236 + ti * 48;
            if (s->pipboy_tab == ti) hud_rect(tx - 4, 44, 42, 14, dim);
            hud_text(tx, 48, 1, s->pipboy_tab == ti ? 0xFFFFFFFFu : acc, tabs[ti]);
        }
        if (s->pipboy_tab == 0) {
            snprintf(buf, sizeof(buf), "LVL %d  XP %d/%d  CAPS %d",
                     (int)s->player_stats.level, (int)s->player_stats.xp,
                     (int)fnv_calc_xp_for_next_level(s->player_stats.level), (int)s->player_stats.caps);
            hud_text(50, 72, 1, 0xFFFFFFFFu, buf);
            snprintf(buf, sizeof(buf), "S:%u P:%u E:%u C:%u I:%u A:%u L:%u",
                     s->player_stats.special[0], s->player_stats.special[1], s->player_stats.special[2],
                     s->player_stats.special[3], s->player_stats.special[4], s->player_stats.special[5],
                     s->player_stats.special[6]);
            hud_text(50, 90, 1, acc, buf);
            snprintf(buf, sizeof(buf), "GUNS:%u  SPEECH:%u  MED:%u  BARTER:%u",
                     s->player_stats.guns_skill, s->player_stats.speech_skill,
                     s->player_stats.medicine_skill, s->player_stats.barter_skill);
            hud_text(50, 108, 1, 0xFFD0D0D0u, buf);
            snprintf(buf, sizeof(buf), "PMAP:%u  PDLG:%u/%u  PREF:%u",
                     (unsigned)s->manifest.pmap_count, (unsigned)s->manifest.dlg_topic_count,
                     (unsigned)s->manifest.dlg_line_count, (unsigned)s->manifest.pref_ref_count);
            hud_text(50, 128, 1, acc, buf);
            snprintf(buf, sizeof(buf), "PMDL:%s  PTEX:%u B  PANM:%s",
                     s->manifest.has_custom_pmdl ? "ACTIVE" : "DEMO",
                     (unsigned)s->manifest.vram_tex_used_bytes,
                     s->manifest.has_baked_panm ? "BAKED" : "PROC");
            hud_text(50, 146, 1, 0xFFD0D0D0u, buf);
            hud_text(50, 168, 1, 0xFFFFFFFFu, "CAMERA: THIRD-PERSON ONLY (NO ADS)");
        } else if (s->pipboy_tab == 1) {
            snprintf(buf, sizeof(buf), "WG %.1f/%.0f  EQ: %s",
                     s->inventory.carry_weight, s->inventory.max_carry_weight, s->weapon.name);
            hud_text(50, 72, 1, acc, buf);
            int max_show = s->inventory.count < 6 ? s->inventory.count : 6;
            for (int ii = 0; ii < max_show; ii++) {
                snprintf(buf, sizeof(buf), "%-18s X%d (%.1f)",
                         s->inventory.items[ii].name, (int)s->inventory.items[ii].quantity,
                         s->inventory.items[ii].weight * s->inventory.items[ii].quantity);
                hud_text(50, 92 + ii * 14, 1, 0xFFFFFFFFu, buf);
            }
            hud_text(50, 184, 1, 0xFF78FF4Au, "[UP] STIMPAK   [TRI] SWAP WEAPON");
        } else if (s->pipboy_tab == 2) {
            snprintf(buf, sizeof(buf), "WORLD: %.28s", s->manifest.active_world);
            hud_text(50, 72, 1, 0xFFFFFFFFu, buf);
            snprintf(buf, sizeof(buf), "CELLS:%u NPCS:%u WEAPS:%u Q:%u",
                     (unsigned)s->manifest.cell_count, (unsigned)s->manifest.npc_count,
                     (unsigned)s->manifest.weap_count, (unsigned)s->manifest.quest_count);
            hud_text(50, 90, 1, acc, buf);
            int qshow = s->quest_count < 5 ? s->quest_count : 5;
            for (int qi = 0; qi < qshow; qi++) {
                snprintf(buf, sizeof(buf), "%c %.34s (STG %u)",
                         (qi == s->active_quest_idx) ? '*' : '-', s->quests[qi].title, s->quests[qi].stage);
                hud_text(50, 110 + qi * 14, 1, s->quests[qi].completed ? 0xFF78FF4Au : 0xFFFFFFFFu, buf);
            }
        } else {
            hud_text(50, 70, 1, acc, "FAST TRAVEL (BASE + 5 DLC CELLS)");
            int mshow = s->travel_cell_count < 7 ? s->travel_cell_count : 7;
            for (int ci = 0; ci < mshow; ci++) {
                int cy = 88 + ci * 14;
                int sel = (ci == s->pipboy_cursor);
                if (sel) hud_rect(46, cy - 2, 386, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
                snprintf(buf, sizeof(buf), "%c %-20s  [%.16s]",
                         sel ? '>' : ' ', s->travel_cells[ci].name, s->travel_cells[ci].world_name);
                hud_text(50, cy, 1, sel ? 0xFFFFFFFFu : acc, buf);
            }
            hud_text(50, 190, 1, 0xFF78FF4Au, "[UP/DN] PICK   [R/ACT] FAST TRAVEL");
        }
        hud_text(50, 206, 1, 0xFFD0D0D0u, "[L/R] TAB   [SELECT] CLOSE");
    }

    if (s->paused) {
        hud_rect(155, 112, 170, 44, 0xE0100C08u);
        hud_brackets(155, 112, 170, 44, 8, acc);
        hud_text(198, 122, 2, acc, "PAUSED");
        hud_text(178, 142, 1, 0xFFFFFFFFu, "[START] TO RESUME");
    }
}

#endif /* TARGET_PSP */
