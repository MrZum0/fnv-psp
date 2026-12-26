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
        case '>': { uint8_t r[5]={8,4,2,4,8}; memcpy(out,r,5); break; }
        case '\'': { uint8_t r[5]={4,4,0,0,0}; memcpy(out,r,5); break; }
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
    return 0xFF42B6FFu;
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
    *out_x = (int)(240.0f + ((x / (z * aspect)) * fov_scale) * 240.0f);
    *out_y = (int)(136.0f - ((y / z) * fov_scale) * 136.0f);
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
    char buf[88];
    hud_rect(0, 0, 480, 272, 0x8C080604u);
    hud_rect(0, 28, 480, 2, acc);
    hud_rect(0, 238, 480, 2, acc);
    hud_brackets(28, 40, 424, 186, 16, acc);

    hud_text(74, 54, 3, acc, "FALLOUT");
    hud_text(82, 78, 2, 0xFFFFFFFFu, "NEW VEGAS");
    hud_text(82, 98, 1, 0xFF78FF4Au, "PSP-2000/3000 OPEN-WORLD PORT  V0.7.0");

    hud_rect(60, 114, 360, 44, 0xC40A0806u);
    hud_frame(60, 114, 360, 44, acc);
    snprintf(buf, sizeof(buf), "PLUG:%u CELLS:%u CHARS:%u WLD:%u",
             (unsigned)s->manifest.plugin_count, (unsigned)s->manifest.cell_count,
             (unsigned)s->manifest.char_models_loaded, (unsigned)s->manifest.world_models_loaded);
    hud_text(70, 123, 1, acc, buf);
    snprintf(buf, sizeof(buf), "PMDL:%u TRIS CLUT8:%u MIP:%u KF:%s",
             (unsigned)s->manifest.custom_pmdl_tris,
             (unsigned)s->manifest.tex_clut8_count,
             (unsigned)s->manifest.tex_mipmapped_count,
             s->manifest.panm_decoded_real_kf ? "REAL" : (s->manifest.has_baked_panm ? "BAKE" : "PROC"));
    hud_text(70, 139, 1, 0xFFD8D8D8u, buf);

    if (s->has_save_slot) {
        int y0 = 172, y1 = 190;
        if (s->title_cursor == 0) hud_rect(128, y0 - 3, 224, 14, (acc & 0x00FFFFFFu) | 0x45000000u);
        else                      hud_rect(128, y1 - 3, 224, 14, (acc & 0x00FFFFFFu) | 0x45000000u);
        hud_text(152, y0, 1, s->title_cursor == 0 ? 0xFFFFFFFFu : acc, "> CONTINUE SAVED GAME");
        hud_text(152, y1, 1, s->title_cursor == 1 ? 0xFFFFFFFFu : acc, "> NEW GAME (DOC MITCHELL)");
    } else {
        if (((int)(s->time_sec * 2.5f) & 1) == 0) {
            hud_text(132, 182, 1, 0xFFFFFFFFu, "PRESS [START] OR [R] TO PLAY");
        }
    }
    hud_text(98, 248, 1, acc, "THIRD-PERSON ONLY  R:FIRE  L:V.A.T.S.");
}

static void draw_barter_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    const BarterState *b = &s->barter;
    char buf[96];
    hud_rect(40, 38, 400, 186, 0xEE0B0907u);
    hud_brackets(40, 38, 400, 186, 10, acc);
    snprintf(buf, sizeof(buf), "BARTER: %.18s", b->vendor_name);
    hud_text(54, 48, 2, acc, buf);
    snprintf(buf, sizeof(buf), "YOUR CAPS: %d   BARTER SKILL: %u",
             (int)s->player_stats.caps, s->player_stats.barter_skill);
    hud_text(54, 68, 1, 0xFF78FF4Au, buf);
    hud_rect(52, 80, 376, 1, dim);

    for (int i = 0; i < b->stock_count; i++) {
        int iy = 88 + i * 16;
        int sel = (i == b->cursor);
        if (sel) hud_rect(50, iy - 3, 380, 13, (acc & 0x00FFFFFFu) | 0x45000000u);
        const FnvInventoryItem *it = &b->stock[i];
        int batch = (it->kind == FNV_ITEM_AMMO) ? (it->quantity >= 10 ? 10 : it->quantity) : 1;
        int price = fnv_calc_barter_buy_price(it->value * (batch > 0 ? batch : 1), &s->player_stats);
        snprintf(buf, sizeof(buf), "%c %-18s  STOCK:%2d   BUY:%3d CAPS",
                 sel ? '>' : ' ', it->name, (int)it->quantity, price);
        hud_text(54, iy, 1, it->quantity > 0 ? (sel ? 0xFFFFFFFFu : acc) : 0xFF777777u, buf);
    }
    hud_text(54, 204, 1, 0xFFD0D0D0u, "[UP/DN] PICK  [R/ACT] BUY  [L] EXIT");
}

static void draw_levelup_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    char buf[96];
    hud_rect(38, 36, 404, 190, 0xF007120Au);
    hud_brackets(38, 36, 404, 190, 10, 0xFF78FF4Au);
    snprintf(buf, sizeof(buf), "LEVEL UP!  LVL %d", (int)s->player_stats.level);
    hud_text(52, 46, 2, 0xFF78FF4Au, buf);
    hud_rect(50, 66, 380, 1, dim);

    if (s->levelup.page == 0) {
        snprintf(buf, sizeof(buf), "ASSIGN SKILL POINTS (%u REMAINING)",
                 (unsigned)s->player_stats.pending_skill_pts);
        hud_text(52, 74, 1, acc, buf);
        const char *names[6] = { "GUNS", "SPEECH", "MEDICINE", "BARTER", "SCIENCE", "REPAIR" };
        const uint8_t vals[6] = {
            s->player_stats.guns_skill, s->player_stats.speech_skill,
            s->player_stats.medicine_skill, s->player_stats.barter_skill,
            s->player_stats.science_skill, s->player_stats.repair_skill
        };
        for (int i = 0; i < 6; i++) {
            int y = 94 + i * 16;
            int sel = (i == s->levelup.cursor);
            if (sel) hud_rect(48, y - 3, 384, 13, 0x6030A040u);
            snprintf(buf, sizeof(buf), "%c %-12s   %3u / 100   [+3 PTS]",
                     sel ? '>' : ' ', names[i], vals[i]);
            hud_text(54, y, 1, sel ? 0xFFFFFFFFu : 0xFF78FF4Au, buf);
        }
        hud_text(52, 206, 1, 0xFFD0D0D0u, "[UP/DN] SKILL  [R/ACT] ASSIGN  [L] LATER");
    } else {
        snprintf(buf, sizeof(buf), "SELECT A PERK (%u PICK)", (unsigned)s->player_stats.pending_perk_picks);
        hud_text(52, 74, 1, acc, buf);
        for (int i = 0; i < FNV_PERK_COUNT; i++) {
            int y = 90 + i * 13;
            int sel = (i == s->levelup.cursor);
            int owned = fnv_has_perk(&s->player_stats, (FnvPerkId)i);
            if (sel) hud_rect(48, y - 2, 384, 11, 0x6030A040u);
            snprintf(buf, sizeof(buf), "%c %-16s %s",
                     sel ? '>' : ' ', fnv_perk_name((FnvPerkId)i), owned ? "[OWNED]" : "");
            hud_text(54, y, 1, owned ? 0xFF888888u : (sel ? 0xFFFFFFFFu : 0xFF78FF4Au), buf);
        }
        hud_text(52, 198, 1, acc, fnv_perk_desc((FnvPerkId)s->levelup.cursor));
        hud_text(52, 211, 1, 0xFFD0D0D0u, "[UP/DN] PERK  [R/ACT] CHOOSE");
    }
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

    /* Subtle red edge flash when taking enemy fire */
    if (s->player_hurt_flash > 0.0f) {
        hud_rect(0, 0, 480, 6, 0x701010FFu);
        hud_rect(0, 266, 480, 6, 0x701010FFu);
        hud_rect(0, 0, 6, 272, 0x701010FFu);
        hud_rect(474, 0, 6, 272, 0x701010FFu);
    }

    draw_fnv_compass(s, acc, dim);

    /* Top-Left: Active Cell & Objective */
    hud_rect(8, 8, 138, 22, bg);
    hud_brackets(8, 8, 138, 22, 6, acc);
    snprintf(buf, sizeof(buf), "%.20s", s->manifest.active_cell);
    hud_text(13, 12, 1, acc, buf);
    snprintf(buf, sizeof(buf), "%.22s", s->quest.completed ? "QUEST COMPLETE" : s->quest.objective);
    hud_text(13, 21, 1, 0xFFD0D0D0u, buf);

    /* Faction Reputation Toast / Level-Up Reminder */
    if (s->rep_toast_timer > 0.0f && s->rep_toast[0]) {
        hud_rect(8, 34, 152, 14, 0xD00A140Au);
        hud_frame(8, 34, 152, 14, 0xFF78FF4Au);
        hud_text(13, 39, 1, 0xFF78FF4Au, s->rep_toast);
    } else if (s->player_stats.pending_skill_pts > 0 || s->player_stats.pending_perk_picks > 0) {
        hud_rect(8, 34, 146, 14, 0xD0141006u);
        hud_frame(8, 34, 146, 14, 0xFF78FF4Au);
        hud_text(13, 39, 1, 0xFF78FF4Au, "[SELECT] LEVEL UP READY!");
    }

    /* Top-Right: Telemetry */
    hud_rect(334, 8, 138, 22, bg);
    hud_brackets(334, 8, 138, 22, 6, acc);
    snprintf(buf, sizeof(buf), "%2.0f FPS LVL %d",
             s->fps_smoothed > 1.0f ? s->fps_smoothed : 30.0f, (int)s->player_stats.level);
    hud_text(340, 12, 1, acc, buf);
    snprintf(buf, sizeof(buf), "XP:%d CAPS:%d", (int)s->player_stats.xp, (int)s->player_stats.caps);
    hud_text(340, 21, 1, 0xFFD0D0D0u, buf);

    /* Bottom-Left: Bracketed HP Bar + RAD + STIM + Crippled indicator */
    hud_rect(8, 224, 138, 40, bg);
    hud_brackets(8, 224, 138, 40, 7, acc);
    int stim_idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "STIMPAK");
    int stim_qty = (stim_idx >= 0) ? (int)s->inventory.items[stim_idx].quantity : 0;
    snprintf(buf, sizeof(buf), "HP [L]VATS STIM:%d", stim_qty);
    hud_text(14, 229, 1, acc, buf);
    hud_rect(14, 239, 124, 9, 0xAA201812u);
    int hp_w = (s->player_stats.hp_max > 0) ? (s->player_stats.hp * 124) / s->player_stats.hp_max : 0;
    if (hp_w > 0) hud_rect(14, 239, hp_w, 9, acc);
    for (int t = 1; t < 10; t++) hud_rect(14 + t * 12, 239, 1, 9, 0xAA0A0806u);
    snprintf(buf, sizeof(buf), "%d/%d DT:%d%s",
             (int)s->player_stats.hp, (int)s->player_stats.hp_max,
             (int)fnv_calc_effective_dt(&s->player_stats),
             (fnv_has_crippled_leg(&s->player_stats) || fnv_has_crippled_arm(&s->player_stats)) ? " CRIP!" : "");
    hud_text(14, 252, 1, 0xFFE8E8E8u, buf);

    /* Bottom-Right: Bracketed AP Bar + Weapon CND + Clip/Reserve Ammo */
    hud_rect(334, 224, 138, 40, bg);
    hud_brackets(334, 224, 138, 40, 7, acc);
    int reserve = fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name);
    snprintf(buf, sizeof(buf), "AP [R]FIRE %2d/%d", s->player_ammo, reserve);
    hud_text(340, 229, 1, acc, buf);
    hud_rect(340, 239, 124, 9, 0xAA201812u);
    int ap_w = (s->player_stats.ap_max > 0) ? (s->player_stats.ap * 124) / s->player_stats.ap_max : 0;
    if (ap_w > 0) hud_rect(340, 239, ap_w, 9, 0xFF78FF4Au);
    for (int t = 1; t < 10; t++) hud_rect(340 + t * 12, 239, 1, 9, 0xAA0A0806u);
    snprintf(buf, sizeof(buf), "%.12s %.0f%%",
             s->reload_timer > 0.0f ? "RELOADING" : s->weapon.name, s->weapon.condition);
    hud_text(340, 252, 1, 0xFFD0D0D0u, buf);

    if (!s->vats.active && !s->pipboy_open && !s->dialogue.active && !s->barter.active && !s->levelup.active) {
        int rx = 240, ry = 128;
        uint32_t rc = (s->hit_marker_timer > 0.0f) ? 0xFF4040FFu : acc;
        hud_rect(rx - 9, ry, 5, 1, rc); hud_rect(rx + 4, ry, 5, 1, rc);
        hud_rect(rx, ry - 8, 1, 4, rc); hud_rect(rx, ry + 4, 1, 4, rc);
    }

    if (!s->vats.active && !s->pipboy_open && !s->dialogue.active && !s->barter.active && !s->levelup.active && s->interact_prompt[0]) {
        hud_rect(136, 198, 208, 18, 0xD0081808u);
        hud_frame(136, 198, 208, 18, acc);
        snprintf(buf, sizeof(buf), "[INTERACT] %.24s", s->interact_prompt);
        hud_text(144, 204, 1, 0xFFFFFFFFu, buf);
    }

    /* 3D-Projected V.A.T.S. Overlay */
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

    if (s->dialogue.active) {
        const DialogueState *d = &s->dialogue;
        hud_rect(20, 146, 440, 114, 0xE80B0907u);
        hud_brackets(20, 146, 440, 114, 10, acc);
        hud_text(30, 153, 1, acc, d->speaker);
        int max_c = (int)d->reveal_chars; if (max_c < 1) max_c = 1;
        int slen = (int)strlen(d->subtitle); if (max_c > slen) max_c = slen;
        char l1[68], l2[68];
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

    if (s->barter.active)  draw_barter_overlay(s, acc, dim);
    if (s->levelup.active) draw_levelup_overlay(s, acc, dim);

    if (s->vats.banner_timer > 0.0f && s->vats.last_banner[0]) {
        hud_rect(108, 34, 264, 15, 0xD0081808u);
        hud_frame(108, 34, 264, 15, acc);
        hud_text(116, 39, 1, 0xFFFFFFFFu, s->vats.last_banner);
    }

    /* 5-Tab Pip-Boy 3000 ([SELECT]: STATS | ITEMS | DATA | MAP | RADIO) */
    if (s->pipboy_open) {
        hud_rect(32, 34, 416, 192, 0xEE08120Au);
        hud_brackets(32, 34, 416, 192, 10, acc);
        hud_text(44, 42, 1, acc, "PIP-BOY 3000");
        const char *tabs[5] = { "STATS", "ITEMS", "DATA", "MAP", "RADIO" };
        for (int ti = 0; ti < 5; ti++) {
            int tx = 178 + ti * 52;
            if (s->pipboy_tab == ti) hud_rect(tx - 4, 40, 44, 13, dim);
            hud_text(tx, 43, 1, s->pipboy_tab == ti ? 0xFFFFFFFFu : acc, tabs[ti]);
        }
        hud_rect(42, 56, 396, 1, dim);

        if (s->pipboy_tab == 0) {
            if (s->pipboy_subtab == 0) {
                hud_text(46, 62, 1, acc, "STATUS: CONDITION / LIMBS / RADS  [UP/DN SUBTAB]");
                snprintf(buf, sizeof(buf), "HP %d/%d   AP %d/%d   RADS %d/1000   DT %d",
                         (int)s->player_stats.hp, (int)s->player_stats.hp_max,
                         (int)s->player_stats.ap, (int)s->player_stats.ap_max,
                         (int)s->player_stats.rads, (int)fnv_calc_effective_dt(&s->player_stats));
                hud_text(46, 78, 1, 0xFFFFFFFFu, buf);
                for (int p = 0; p < FNV_PART_COUNT; p++) {
                    int lx = (p < 3) ? 46 : 230;
                    int ly = 98 + (p % 3) * 18;
                    uint8_t cnd = s->player_stats.limb_cnd[p];
                    snprintf(buf, sizeof(buf), "%-6s %3u%%", fnv_body_part_name((FnvBodyPart)p), cnd);
                    hud_text(lx, ly, 1, cnd == 0 ? 0xFF4040FFu : acc, buf);
                    hud_rect(lx + 68, ly, 76, 6, 0xAA202020u);
                    hud_rect(lx + 68, ly, (cnd * 76) / 100, 6, cnd == 0 ? 0xFF4040FFu : 0xFF78FF4Au);
                }
                hud_text(46, 162, 1, 0xFF78FF4Au, "[UP] STIMPAK   [SQ] DOCTOR'S BAG");
            } else if (s->pipboy_subtab == 1) {
                hud_text(46, 62, 1, acc, "S.P.E.C.I.A.L. & SKILLS");
                snprintf(buf, sizeof(buf), "LVL %d  XP %d/%d  CAPS %d",
                         (int)s->player_stats.level, (int)s->player_stats.xp,
                         (int)fnv_calc_xp_for_next_level(s->player_stats.level), (int)s->player_stats.caps);
                hud_text(46, 78, 1, 0xFFFFFFFFu, buf);
                snprintf(buf, sizeof(buf), "S:%u  P:%u  E:%u  C:%u  I:%u  A:%u  L:%u",
                         s->player_stats.special[0], s->player_stats.special[1], s->player_stats.special[2],
                         s->player_stats.special[3], s->player_stats.special[4], s->player_stats.special[5],
                         s->player_stats.special[6]);
                hud_text(46, 98, 1, acc, buf);
                snprintf(buf, sizeof(buf), "GUNS:%u   SPEECH:%u   MEDICINE:%u",
                         s->player_stats.guns_skill, s->player_stats.speech_skill, s->player_stats.medicine_skill);
                hud_text(46, 118, 1, 0xFFFFFFFFu, buf);
                snprintf(buf, sizeof(buf), "BARTER:%u  SCIENCE:%u  REPAIR:%u",
                         s->player_stats.barter_skill, s->player_stats.science_skill, s->player_stats.repair_skill);
                hud_text(46, 134, 1, 0xFFFFFFFFu, buf);
                snprintf(buf, sizeof(buf), "ABI: %s", fnv_bridge_backend_name());
                hud_text(46, 158, 1, 0xFFD0D0D0u, buf);
            } else {
                hud_text(46, 62, 1, acc, "FACTION REPUTATION & PERKS");
                for (int fi = 0; fi < 4; fi++) {
                    snprintf(buf, sizeof(buf), "%-16s : %s",
                             fnv_faction_name((FnvFactionId)fi),
                             fnv_faction_rep_title(&s->player_stats.factions[fi]));
                    hud_text(46, 80 + fi * 14, 1, 0xFFFFFFFFu, buf);
                }
                hud_text(46, 144, 1, 0xFF78FF4Au, "ACTIVE PERKS:");
                int px = 46, py = 158, shown = 0;
                for (int pi = 0; pi < FNV_PERK_COUNT; pi++) {
                    if (fnv_has_perk(&s->player_stats, (FnvPerkId)pi)) {
                        hud_text(px, py, 1, acc, fnv_perk_name((FnvPerkId)pi));
                        px += 112; shown++;
                        if (shown == 3) { px = 46; py += 12; }
                    }
                }
                if (shown == 0) hud_text(46, 158, 1, 0xFFAAAAAAu, "NONE YET (LEVEL UP TO PICK PERKS)");
            }
        } else if (s->pipboy_tab == 1) {
            snprintf(buf, sizeof(buf), "WG %.1f/%.0f  %s (CND %.0f%%)",
                     s->inventory.carry_weight, s->inventory.max_carry_weight,
                     s->weapon.name, s->weapon.condition);
            hud_text(46, 64, 1, acc, buf);
            int max_show = s->inventory.count < 7 ? s->inventory.count : 7;
            for (int ii = 0; ii < max_show; ii++) {
                snprintf(buf, sizeof(buf), "%-18s X%d (%.1f LB)",
                         s->inventory.items[ii].name, (int)s->inventory.items[ii].quantity,
                         s->inventory.items[ii].weight * s->inventory.items[ii].quantity);
                hud_text(46, 82 + ii * 14, 1, 0xFFFFFFFFu, buf);
            }
            hud_text(46, 186, 1, 0xFF78FF4Au, "[UP] STIM  [DN/TRI] SWAP  [RLD] REPAIR(15C)  [R] RADAWAY");
        } else if (s->pipboy_tab == 2) {
            snprintf(buf, sizeof(buf), "QUESTS  CHIP:%s  DOORS:%u",
                     s->has_platinum_chip ? "RECOVERED" : "STOLEN",
                     (unsigned)s->manifest.pref_door_count);
            hud_text(46, 63, 1, 0xFFFFFFFFu, buf);
            snprintf(buf, sizeof(buf), "ACTIVE: %.36s", s->quest.objective);
            hud_text(46, 76, 1, 0xFF78FF4Au, buf);
            int qshow = s->quest_count < 6 ? s->quest_count : 6;
            for (int qi = 0; qi < qshow; qi++) {
                int qy = 94 + qi * 14;
                int sel = (qi == s->pipboy_cursor);
                if (sel) hud_rect(42, qy - 2, 392, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
                snprintf(buf, sizeof(buf), "%c%c %-28s [%s]",
                         sel ? '>' : ' ',
                         (qi == s->active_quest_idx) ? '*' : ' ',
                         s->quests[qi].title,
                         s->quests[qi].completed ? "DONE" : "OPEN");
                hud_text(46, qy, 1, s->quests[qi].completed ? 0xFF78FF4Au : (sel ? 0xFFFFFFFFu : acc), buf);
            }
            hud_text(46, 188, 1, 0xFF78FF4Au, "[UP/DN] PICK   [R/ACT] TRACK QUEST");
        } else if (s->pipboy_tab == 3) {
            /* Interactive 2D Mojave Tactical Map (Left) + Fast Travel List (Right) */
            int mx0 = 44, my0 = 64, mw = 166, mh = 120;
            hud_rect(mx0, my0, mw, mh, 0xCC060C08u);
            hud_frame(mx0, my0, mw, mh, dim);
            hud_text(mx0 + 6, my0 + 4, 1, acc, "MOJAVE WASTELAND MAP");
            /* Tactical grid lines */
            for (int gx = 1; gx < 4; gx++) hud_rect(mx0 + (mw * gx) / 4, my0 + 14, 1, mh - 16, 0x3040A050u);
            for (int gy = 1; gy < 4; gy++) hud_rect(mx0 + 2, my0 + 14 + ((mh - 16) * gy) / 4, mw - 4, 1, 0x3040A050u);

            /* Plot Mojave Highway I-15 / US-95 route segments (including Sloan northern shortcut!) */
            const int route_pts[6][2] = { {24, 62}, {31, 86}, {81, 68}, {82, 34}, {66, 24}, {53, 14} };
            for (int r = 0; r < 5; r++) {
                int x1 = mx0 + 8 + (route_pts[r][0] * (mw - 16)) / 100;
                int y1 = my0 + 16 + (route_pts[r][1] * (mh - 24)) / 100;
                int x2 = mx0 + 8 + (route_pts[r + 1][0] * (mw - 16)) / 100;
                int y2 = my0 + 16 + (route_pts[r + 1][1] * (mh - 24)) / 100;
                for (int st = 0; st <= 12; st++) {
                    int px = x1 + ((x2 - x1) * st) / 12;
                    int py = y1 + ((y2 - y1) * st) / 12;
                    hud_rect(px, py, 2, 2, 0x8042B6FFu);
                }
            }
            /* Direct I-15 Quarry shortcut Goodsprings -> New Vegas */
            {
                int x1 = mx0 + 8 + (24 * (mw - 16)) / 100, y1 = my0 + 16 + (62 * (mh - 24)) / 100;
                int x2 = mx0 + 8 + (53 * (mw - 16)) / 100, y2 = my0 + 16 + (14 * (mh - 24)) / 100;
                for (int st = 0; st <= 12; st++) {
                    hud_rect(x1 + ((x2 - x1) * st) / 12, y1 + ((y2 - y1) * st) / 12, 1, 1, 0x705070C0u);
                }
            }
            /* Plot Mojave markers */
            int qzone = quest_target_zone(s);
            const char *short_lbl[6] = { "GS", "PRM", "NOV", "BC", "STRIP", "GRA" };
            for (int ci = 0; ci < s->travel_cell_count; ci++) {
                const FastTravelCell *tc = &s->travel_cells[ci];
                if (!tc->on_mojave) continue;
                int px = mx0 + 8 + ((int)tc->map_x * (mw - 16)) / 100;
                int py = my0 + 16 + ((int)tc->map_y * (mh - 24)) / 100;
                int is_q    = ((int)tc->zone_id == qzone);
                int is_sel  = (ci == s->pipboy_cursor);
                uint32_t mc = is_q ? 0xFF78FF4Au : acc;
                hud_rect(px - 2, py - 2, 5, 5, mc);
                if (is_sel) hud_frame(px - 5, py - 5, 11, 11, 0xFFFFFFFFu);
                if (tc->zone_id < 6) hud_text(px + 5, py - 3, 1, mc, short_lbl[tc->zone_id]);
            }
            /* Plot LIVE continuous open-world player position on the Mojave Map! */
            if (s->open_world_active) {
                int pmx = 50, pmy = 50;
                world_pos_to_map_uv(s->player_pos.x, s->player_pos.z, &pmx, &pmy);
                int px = mx0 + 8 + (pmx * (mw - 16)) / 100;
                int py = my0 + 16 + (pmy * (mh - 24)) / 100;
                hud_rect(px - 3, py - 3, 7, 7, 0xFFFFFFFFu);
                hud_rect(px - 1, py - 1, 3, 3, 0xFF4040FFu);
            }

            /* Right-side Fast Travel List (Mojave + 5 DLC Worldspaces) */
            hud_text(218, 64, 1, acc, "FAST TRAVEL (MOJAVE + DLC)");
            int start = (s->pipboy_cursor >= 7) ? (s->pipboy_cursor - 6) : 0;
            int shown = 0;
            for (int ci = start; ci < s->travel_cell_count && shown < 8; ci++, shown++) {
                int cy = 78 + shown * 13;
                int sel = (ci == s->pipboy_cursor);
                if (sel) hud_rect(216, cy - 2, 222, 11, (acc & 0x00FFFFFFu) | 0x45000000u);
                const char *tag = ((int)s->travel_cells[ci].zone_id == (int)s->current_zone) ? "[HERE]" :
                                  (((int)s->travel_cells[ci].zone_id == qzone) ? "[Q]" : "");
                snprintf(buf, sizeof(buf), "%c %-18.18s %s", sel ? '>' : ' ', s->travel_cells[ci].name, tag);
                hud_text(218, cy, 1, sel ? 0xFFFFFFFFu : acc, buf);
            }
            hud_text(46, 190, 1, 0xFF78FF4Au, "[UP/DN] PICK  [R/ACT] TRAVEL   [Q]=QUEST TARGET");
        } else {
            hud_text(46, 66, 1, acc, "PIP-BOY RADIO RECEIVER");
            const char *stations[3] = { "RADIO OFF", "RADIO NEW VEGAS (MR. NEW VEGAS)", "MOJAVE MUSIC RADIO" };
            for (int si = 0; si < 3; si++) {
                int sy = 90 + si * 18;
                int on = (s->radio_station == si);
                if (on) hud_rect(42, sy - 3, 392, 13, (acc & 0x00FFFFFFu) | 0x45000000u);
                snprintf(buf, sizeof(buf), "%c %s", on ? '*' : ' ', stations[si]);
                hud_text(46, sy, 1, on ? 0xFFFFFFFFu : acc, buf);
            }
            hud_text(46, 166, 1, 0xFFD0D0D0u, "PSPAUDIO SFX MIXER: ACTIVE (44.1 KHZ STEREO)");
            hud_text(46, 186, 1, 0xFF78FF4Au, "[R/UP] CYCLE STATION");
        }
        hud_text(46, 210, 1, 0xFFD0D0D0u, "[LEFT/RIGHT] TAB   [SELECT] CLOSE");
    }

    /* Interactive Save / Load Pause Menu */
    if (s->paused) {
        hud_rect(144, 78, 192, 108, 0xEC0E0B08u);
        hud_brackets(144, 78, 192, 108, 9, acc);
        hud_text(194, 88, 2, acc, "PAUSED");
        const char *opts[4] = { "RESUME GAME", "SAVE GAME (SLOT 0)", "LOAD GAME (SLOT 0)", "MAIN TITLE" };
        for (int i = 0; i < 4; i++) {
            int py = 114 + i * 16;
            int sel = (i == s->pause_cursor);
            if (sel) hud_rect(152, py - 3, 176, 13, (acc & 0x00FFFFFFu) | 0x45000000u);
            snprintf(buf, sizeof(buf), "%c %s", sel ? '>' : ' ', opts[i]);
            hud_text(158, py, 1, sel ? 0xFFFFFFFFu : acc, buf);
        }
    }
}

#endif /* TARGET_PSP */
