#include "engine_types.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

/*
 * Portable Non-POT UI Sprite UV & Theme Helpers (v0.22.0):
 * Compiled on BOTH host and Sony PSP so tests verify the exact sub-rect math!
 */
void ui_calc_sprite_uv(uint16_t src_w, uint16_t src_h, uint16_t tex_w, uint16_t tex_h,
                       int *out_u1, int *out_v1) {
    int u = (src_w > 0u) ? (int)src_w : (int)tex_w;
    int v = (src_h > 0u) ? (int)src_h : (int)tex_h;
    if (tex_w > 0u && u > (int)tex_w) u = (int)tex_w;
    if (tex_h > 0u && v > (int)tex_h) v = (int)tex_h;
    if (u < 0) u = 0;
    if (v < 0) v = 0;
    if (out_u1) *out_u1 = u;
    if (out_v1) *out_v1 = v;
}

uint32_t ui_theme_accent_color(int theme) {
    if (theme == FNVPSP_THEME_GREEN) return 0xFF78FF4Au;
    if (theme == FNVPSP_THEME_WHITE) return 0xFFFAF7F5u;
    return 0xFF42B6FFu; /* Authentic Fallout: New Vegas Mojave Amber (#FFB642 in ABGR) */
}

/* Only draw hud_frame in 142x36 bottom corners if it is a dedicated horizontal panel/bracket sprite,
 * never distorting a full-screen/square retail hud_main.dds atlas into both corners! */
int ui_slot_fits_hud_corner(const UiSpriteSlot *sp) {
    if (!sp || sp->tex_slot < 0) return 0;
    uint16_t w = sp->src_w ? sp->src_w : sp->tex_w;
    uint16_t h = sp->src_h ? sp->src_h : sp->tex_h;
    if (w == 0u || h == 0u) return 0;
    return (w >= (uint16_t)(h * 2u) && h <= 96u) ? 1 : 0;
}

#ifdef TARGET_PSP

#include <pspgu.h>

typedef struct HudVert { uint32_t color; int16_t x, y, z; } HudVert;
typedef struct HudTexVert { int16_t u, v; uint32_t color; int16_t x, y, z; } HudTexVert;

void ui_draw_sprite(int tex_slot, int x, int y, int w, int h, int u1, int v1, uint32_t tint_abgr) {
    if (tex_slot < 0 || w <= 0 || h <= 0 || u1 <= 0 || v1 <= 0) return;
    if (engine_gfx_bind_tex_slot_ui(tex_slot) != 0) return;
    HudTexVert *v = (HudTexVert *)sceGuGetMemory(2 * sizeof(HudTexVert));
    v[0].u = 0;          v[0].v = 0;          v[0].color = tint_abgr; v[0].x = (int16_t)x;       v[0].y = (int16_t)y;       v[0].z = 0;
    v[1].u = (int16_t)u1; v[1].v = (int16_t)v1; v[1].color = tint_abgr; v[1].x = (int16_t)(x + w); v[1].y = (int16_t)(y + h); v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
    sceGuDisable(GU_TEXTURE_2D);
}

static int ui_draw_slot(const UiSpriteSlot *sp, int x, int y, int w, int h, uint32_t tint_abgr) {
    if (!sp || sp->tex_slot < 0) return 0;
    int u1 = 0, v1 = 0;
    ui_calc_sprite_uv(sp->src_w, sp->src_h, sp->tex_w, sp->tex_h, &u1, &v1);
    if (u1 <= 0 || v1 <= 0) return 0;
    ui_draw_sprite(sp->tex_slot, x, y, w, h, u1, v1, tint_abgr);
    return 1;
}

static void hud_rect(int x, int y, int w, int h, uint32_t color) {
    if (w <= 0 || h <= 0) return;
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
        case '<': { uint8_t r[5]={2,4,8,4,2}; memcpy(out,r,5); break; }
        case '^': { uint8_t r[5]={4,10,0,0,0}; memcpy(out,r,5); break; }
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

/* Crisp shadowed Fallout HUD text readable over bright Mojave sand without heavy dark boxes */
static void hud_text_shadow(int x, int y, int scale, uint32_t color, const char *str) {
    hud_text(x + 1, y + 1, scale, 0xC0080604u, str);
    hud_text(x, y, scale, color, str);
}

static uint32_t accent_color(int theme) {
    return ui_theme_accent_color(theme);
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
    float fov_deg = (s->cfg_fov >= 50.0f && s->cfg_fov <= 85.0f) ? s->cfg_fov : 62.0f;
    float fov_scale = 1.0f / tanf((fov_deg * 0.5f) * 0.0174533f);
    float aspect = 480.0f / 272.0f;
    *out_x = (int)(240.0f + ((x / (z * aspect)) * fov_scale) * 240.0f);
    *out_y = (int)(136.0f - ((y / z) * fov_scale) * 136.0f);
    return (*out_x >= 0 && *out_x <= 480 && *out_y >= 0 && *out_y <= 272);
}

/*
 * Authentic Fallout: New Vegas Segmented Fine-Tick Meter (used for HP, AP & Enemy Health)
 */
static void draw_fnv_tick_bar(int x, int y, int ticks, int filled, int blink_from,
                              uint32_t acc, uint32_t dim, float time_sec) {
    int blink_on = (((int)(time_sec * 6.0f)) & 1);
    for (int t = 0; t < ticks; t++) {
        int tx = x + t * 5;
        uint32_t c = dim;
        if (t < filled) {
            if (blink_from >= 0 && t >= blink_from && blink_on) c = 0xFFFFFFFFu;
            else c = acc;
        }
        hud_rect(tx, y, 4, 7, c);
    }
}

/*
 * Authentic Fallout: New Vegas Bottom-Left HP + Integrated Compass Bracket!
 * Open hairline amber L-frame (no heavy black box blocking the viewport).
 */
static void draw_fnv_bottom_left_hud(const EngineState *s, uint32_t acc, uint32_t dim) {
    char buf[64];
    int x0 = 14, y_hp = 230, y_cmp = 247, w = 134;

    /* Subtle translucent Mojave tint strictly behind ticks & compass (or dedicated corner bracket sprite!) */
    if (!ui_slot_fits_hud_corner(&s->ui_sprites.hud_frame) ||
        !ui_draw_slot(&s->ui_sprites.hud_frame, x0 - 4, y_hp - 4, w + 8, 36, (acc & 0x00FFFFFFu) | 0xA0000000u)) {
        hud_rect(x0 - 2, y_hp - 3, w + 4, 34, 0x580B0805u);
    }

    /* Iconic FNV Open Left Hairline Bracket (left vertical stem + horizontal divider + end ticks) */
    hud_rect(x0 - 4, y_hp - 4, 2, 36, acc);
    hud_rect(x0 - 4, y_hp - 4, 14, 1, acc);
    hud_rect(x0 - 4, y_cmp - 3, w + 8, 1, acc);
    hud_rect(x0 + w + 3, y_cmp - 6, 1, 7, acc);

    /* HP Label + 22 Fine Vertical Amber Ticks */
    hud_text_shadow(x0 + 1, y_hp + 1, 1, acc, "HP");
    int ticks = 22;
    int hp_fill = (s->player_stats.hp_max > 0) ? ((s->player_stats.hp * ticks + s->player_stats.hp_max - 1) / s->player_stats.hp_max) : 0;
    if (hp_fill > ticks) hp_fill = ticks;
    uint32_t hp_col = (s->player_stats.hp * 4 < s->player_stats.hp_max) ? 0xFF3A3AFFu : acc;
    draw_fnv_tick_bar(x0 + 16, y_hp, ticks, hp_fill, -1, hp_col, 0x45282018u, s->time_sec);

    /* Numeric HP / Stimpaks / Crippled indicator tucked cleanly above bracket */
    int stim_idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "STIMPAK");
    int stim_qty = (stim_idx >= 0) ? (int)s->inventory.items[stim_idx].quantity : 0;
    snprintf(buf, sizeof(buf), "%d/%d  STIM:%d%s",
             (int)s->player_stats.hp, (int)s->player_stats.hp_max, stim_qty,
             (fnv_has_crippled_leg(&s->player_stats) || fnv_has_crippled_arm(&s->player_stats)) ? " CRIP" : "");
    hud_text_shadow(x0 + 14, y_hp - 10, 1, acc, buf);

    /* Integrated Bottom-Left FNV Compass Strip */
    int cx = x0 + 2, cw = w - 4;
    const char *dirs[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    float cam_deg = s->cam_yaw * 57.2958f;
    for (int i = 0; i < 8; i++) {
        float diff = fmodf((float)i * 45.0f - cam_deg + 540.0f, 360.0f) - 180.0f;
        if (fabsf(diff) > 78.0f) continue;
        int sx = cx + cw / 2 + (int)(diff * 0.78f);
        if (sx < cx + 4 || sx > cx + cw - 10) continue;
        hud_text_shadow(sx - (strlen(dirs[i]) > 1 ? 4 : 2), y_cmp + 4, 1, acc, dirs[i]);
        hud_rect(sx, y_cmp, 1, 3, dim);
    }

    /* Quest Objective Direction Arrow on Compass (points to EXACT Mojave hub 0..27!) */
    if (!s->in_interior && s->open_world_active) {
        int qhub = quest_target_hub(s);
        RsHubMeta qhm;
        float qx = 0.0f, qz_pos = 0.0f;
        if (fnv_rs_get_hub_meta((uint32_t)qhub, &qhm) == 0) {
            qx = qhm.ax; qz_pos = qhm.az;
        }
        float bear = atan2f(qx - s->player_pos.x, -(qz_pos - s->player_pos.z)) * 57.2958f;
        float diff = fmodf(bear - cam_deg + 540.0f, 360.0f) - 180.0f;
        int sx = cx + cw / 2 + (int)(diff * 0.78f);
        if (sx < cx + 3) sx = cx + 3;
        if (sx > cx + cw - 5) sx = cx + cw - 5;
        hud_rect(sx - 2, y_cmp + 11, 5, 3, acc);
        hud_rect(sx - 1, y_cmp + 10, 3, 1, 0xFFFFFFFFu);
    }

    /* Hostile & Friendly Actor Ticks on Compass */
    for (int i = 0; i < s->enemy_count; i++) {
        const ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying) continue;
        float bear = atan2f(e->pos.x - s->player_pos.x, -(e->pos.z - s->player_pos.z)) * 57.2958f;
        float diff = fmodf(bear - cam_deg + 540.0f, 360.0f) - 180.0f;
        if (fabsf(diff) > 78.0f) continue;
        int sx = cx + cw / 2 + (int)(diff * 0.78f);
        if (sx >= cx + 2 && sx <= cx + cw - 3) {
            hud_rect(sx - 1, y_cmp + 1, 3, 4, e->is_hostile ? 0xFF3838FFu : acc);
        }
    }
    hud_rect(cx + cw / 2, y_cmp - 2, 1, 4, 0xFFFFFFFFu);
}

/*
 * Authentic Fallout: New Vegas Bottom-Right AP + CND + Ammo Bracket (Unified Mojave Amber!)
 */
static void draw_fnv_bottom_right_hud(const EngineState *s, uint32_t acc) {
    char buf[64];
    int x0 = 332, y_ap = 230, y_info = 247, w = 134;

    if (!ui_slot_fits_hud_corner(&s->ui_sprites.hud_frame) ||
        !ui_draw_slot(&s->ui_sprites.hud_frame, x0 - 4, y_ap - 4, w + 8, 36, (acc & 0x00FFFFFFu) | 0xA0000000u)) {
        hud_rect(x0 - 2, y_ap - 3, w + 4, 34, 0x580B0805u);
    }

    /* Iconic FNV Open Right Hairline Bracket */
    hud_rect(x0 + w + 2, y_ap - 4, 2, 36, acc);
    hud_rect(x0 + w - 10, y_ap - 4, 14, 1, acc);
    hud_rect(x0 - 4, y_info - 3, w + 8, 1, acc);
    hud_rect(x0 - 4, y_info - 6, 1, 7, acc);

    /* AP Label + 22 Unified Amber Ticks (with V.A.T.S. queued cost preview!) */
    int ticks = 22;
    int ap_fill = (s->player_stats.ap_max > 0) ? ((s->player_stats.ap * ticks + s->player_stats.ap_max - 1) / s->player_stats.ap_max) : 0;
    if (ap_fill > ticks) ap_fill = ticks;
    int blink_from = -1;
    if (s->vats.active && s->vats.queue_count > 0 && s->player_stats.ap_max > 0) {
        int q_ap = 0;
        for (int q = 0; q < s->vats.queue_count; q++) q_ap += s->vats.queue[q].ap_cost;
        int rem_ap = s->player_stats.ap - q_ap;
        if (rem_ap < 0) rem_ap = 0;
        blink_from = (rem_ap * ticks) / s->player_stats.ap_max;
    }
    draw_fnv_tick_bar(x0 + 4, y_ap, ticks, ap_fill, blink_from, acc, 0x45282018u, s->time_sec);
    hud_text_shadow(x0 + 118, y_ap + 1, 1, acc, "AP");

    /* Crisp Weapon CND mini-bar + Large Clip / Reserve Ammo readout */
    int reserve = fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name);
    hud_text_shadow(x0 + 2, y_info + 3, 1, acc, "CND");
    hud_rect(x0 + 20, y_info + 4, 34, 4, 0x55201812u);
    hud_rect(x0 + 20, y_info + 4, (int)(s->weapon.condition * 0.34f), 4, acc);

    const char *atag = (s->ammo_subtype == FNV_AMMO_HP) ? "HP" :
                       ((s->ammo_subtype == FNV_AMMO_AP) ? "AP" :
                       ((s->ammo_subtype == FNV_AMMO_OC) ? "OC" :
                       ((s->ammo_subtype == FNV_AMMO_MC) ? "MC" : "STD")));
    snprintf(buf, sizeof(buf), "%2d/%d [%s]", s->player_ammo, reserve, atag);
    hud_text_shadow(x0 + 58, y_info + 1, 1, 0xFFFFFFFFu, buf);

    /* Weapon Name + [L] VATS / [R] FIRE subtle key hints above bracket */
    snprintf(buf, sizeof(buf), "%.14s  [L]VATS [R]FIRE",
             s->reload_timer > 0.0f ? "RELOADING..." : s->weapon.name);
    hud_text_shadow(x0 - 20, y_ap - 10, 1, acc, buf);
    if (s->armor_blocked_timer > 0.0f) {
        hud_text_shadow(x0 + 4, y_ap - 20, 1, 0xFF4242FFu, "[DT SHIELDED - USE AP!]");
    }
}

static void draw_vault_boy_limbs(const EngineState *s, int cx, int y0, uint32_t acc) {
    /* Retail Pip-Boy Vault-Boy condition sprite if extracted, else stylized vector Vault-Boy! */
    if (ui_draw_slot(&s->ui_sprites.vaultboy_limbs, cx - 26, y0 - 2, 52, 70, acc)) {
        return;
    }
    /* Stylized Pip-Boy Vault-Boy limb health silhouette */
    uint32_t ch = (s->player_stats.limb_cnd[FNV_PART_HEAD]  == 0) ? 0xFF4040FFu : acc;
    uint32_t ct = (s->player_stats.limb_cnd[FNV_PART_TORSO] == 0) ? 0xFF4040FFu : acc;
    uint32_t cla= (s->player_stats.limb_cnd[FNV_PART_L_ARM] == 0) ? 0xFF4040FFu : acc;
    uint32_t cra= (s->player_stats.limb_cnd[FNV_PART_R_ARM] == 0) ? 0xFF4040FFu : acc;
    uint32_t cll= (s->player_stats.limb_cnd[FNV_PART_L_LEG] == 0) ? 0xFF4040FFu : acc;
    uint32_t crl= (s->player_stats.limb_cnd[FNV_PART_R_LEG] == 0) ? 0xFF4040FFu : acc;
    /* Head + smiling face */
    hud_frame(cx - 8, y0, 16, 15, ch);
    hud_rect(cx - 4, y0 + 5, 2, 2, ch); hud_rect(cx + 2, y0 + 5, 2, 2, ch);
    hud_rect(cx - 4, y0 + 10, 8, 1, ch);
    /* Torso */
    hud_frame(cx - 10, y0 + 17, 20, 24, ct);
    hud_text(cx - 5, y0 + 25, 1, ct, "21");
    /* Arms */
    hud_frame(cx - 22, y0 + 18, 10, 20, cla);
    hud_frame(cx + 12, y0 + 18, 10, 20, cra);
    /* Legs */
    hud_frame(cx - 9, y0 + 43, 8, 22, cll);
    hud_frame(cx + 1, y0 + 43, 8, 22, crl);
}

static void draw_intro_overlay(const EngineState *s, uint32_t acc) {
    float t = s->intro_timer;
    /* Widescreen 2.35:1 cinema letterbox bars */
    hud_rect(0, 0, 480, 34, 0xFF040302u);
    hud_rect(0, 212, 480, 60, 0xFF040302u);
    hud_rect(0, 34, 480, 1, (acc & 0x00FFFFFFu) | 0x60000000u);
    hud_rect(0, 212, 480, 1, (acc & 0x00FFFFFFu) | 0x60000000u);

    hud_text(16, 12, 1, acc, "FALLOUT: NEW VEGAS   OPENING SEQUENCE");
    hud_text(334, 12, 1, 0xFFD0D0D0u, "[START / R] SKIP INTRO");

    const char *speaker = "NARRATOR";
    const char *l1 = "";
    const char *l2 = "";
    if (t < 5.8f) {
        speaker = "NARRATOR";
        l1 = "WAR. WAR NEVER CHANGES.";
        l2 = "EVEN AFTER THE NUCLEAR FIRE, NEW VEGAS SHINES IN THE MOJAVE.";
    } else if (t < 11.4f) {
        speaker = "NARRATOR";
        l1 = "THE NCR AND CAESAR'S LEGION CLASH OVER HOOVER DAM.";
        l2 = "YOU ARE COURIER SIX, HIRED TO DELIVER A MYSTERIOUS PLATINUM CHIP.";
    } else if (t < 15.8f) {
        speaker = "BENNY (GOODSPRINGS CEMETERY)";
        l1 = "YOU'VE MADE YOUR LAST DELIVERY, KID. SORRY YOU GOT TWISTED UP";
        l2 = "IN THIS SCENE. FROM WHERE YOU'RE KNEELING IT LOOKS LIKE BAD LUCK.";
    } else if (t < 19.6f) {
        speaker = "BENNY (AIMS MARIA)";
        l1 = "TRUTH IS... THE GAME WAS RIGGED FROM THE START.";
        l2 = "";
    } else {
        /* Muzzle-flash whiteout fading softly into Doc Mitchell's ceiling */
        float frac = (t - 19.6f) / 1.9f;
        if (frac > 1.0f) frac = 1.0f;
        uint32_t alpha = (uint32_t)((1.0f - frac * 0.35f) * 235.0f);
        hud_rect(0, 0, 480, 272, (alpha << 24) | 0x00F4F4FFu);
        hud_text_shadow(136, 128, 2, 0xFF181410u, "FALLOUT: NEW VEGAS");
        return;
    }

    hud_text(24, 222, 1, acc, speaker);
    hud_text(24, 236, 1, 0xFFFFFFFFu, l1);
    if (l2[0]) hud_text(24, 249, 1, 0xFFE2DCD4u, l2);
}

static void draw_title_screen(const EngineState *s, uint32_t acc) {
    char buf[88];
    /* Retail Fallout: New Vegas Title Backdrop & Logo GU_SPRITES when present (clean fallback to 3D Vista!) */
    ui_draw_slot(&s->ui_sprites.title_bg, 0, 0, 480, 272, 0xFFFFFFFFu);

    /* Authentic Fallout: New Vegas Title Screen over live 3D Mojave Sunset + NCR Ranger Vista! */
    hud_rect(0, 0, 480, 20, 0xCC060402u);
    hud_rect(0, 250, 480, 22, 0xCC060402u);
    hud_rect(0, 20, 480, 1, (acc & 0x00FFFFFFu) | 0x80000000u);
    hud_rect(0, 250, 480, 1, (acc & 0x00FFFFFFu) | 0x80000000u);

    /* Retail FNV Title Logo sprite or subtle dark emblem card */
    if (!ui_draw_slot(&s->ui_sprites.title_logo, 22, 30, 218, 68, 0xFFFFFFFFu)) {
        hud_rect(22, 34, 214, 62, 0x72080604u);
        hud_rect(22, 34, 2, 62, acc);
        hud_text_shadow(34, 42, 3, acc, "FALLOUT");
        hud_text_shadow(38, 66, 2, 0xFFFFFFFFu, "NEW VEGAS");
        snprintf(buf, sizeof(buf), "MOJAVE EDITION   PSP V%d.%d.%d",
                 FNVPSP_VERSION_MAJOR, FNVPSP_VERSION_MINOR, FNVPSP_VERSION_PATCH);
        hud_text_shadow(38, 84, 1, 0xFFD8D0C0u, buf);
    }

    /* Iconic Bottom-Right Fallout: New Vegas Menu Column */
    int mx = 236, my = 158, mw = 224, mh = 76;
    hud_rect(mx, my, mw, mh, 0xB80A0805u);
    hud_brackets(mx, my, mw, mh, 10, acc);

    if (s->has_save_slot) {
        int best = -1;
        for (int i = 0; i < SAVE_SLOT_COUNT; i++) {
            if (s->save_metas[i].occupied) { best = i; break; }
        }
        int y0 = my + 16, y1 = my + 42;
        if (s->title_cursor == 0) hud_rect(mx + 8, y0 - 4, mw - 16, 18, (acc & 0x00FFFFFFu) | 0x48000000u);
        else                      hud_rect(mx + 8, y1 - 4, mw - 16, 18, (acc & 0x00FFFFFFu) | 0x48000000u);
        if (best >= 0) {
            snprintf(buf, sizeof(buf), "%c CONTINUE (L%d %.12s)",
                     s->title_cursor == 0 ? '>' : ' ', (int)s->save_metas[best].level, s->save_metas[best].cell);
        } else {
            snprintf(buf, sizeof(buf), "%c CONTINUE SAVED GAME", s->title_cursor == 0 ? '>' : ' ');
        }
        hud_text_shadow(mx + 14, y0, 1, s->title_cursor == 0 ? 0xFFFFFFFFu : acc, buf);
        snprintf(buf, sizeof(buf), "%c NEW GAME", s->title_cursor == 1 ? '>' : ' ');
        hud_text_shadow(mx + 14, y1, 1, s->title_cursor == 1 ? 0xFFFFFFFFu : acc, buf);
        hud_text(mx + 14, my + 62, 1, 0xFFD0C8BEu, "[UP/DN] SELECT   [START / R] CONFIRM");
    } else {
        hud_rect(mx + 8, my + 18, mw - 16, 20, (acc & 0x00FFFFFFu) | 0x45000000u);
        if (((int)(s->time_sec * 2.5f) & 1) == 0) {
            hud_text_shadow(mx + 18, my + 24, 1, 0xFFFFFFFFu, "> PRESS [START] OR [R] TO PLAY");
        } else {
            hud_text_shadow(mx + 18, my + 24, 1, acc, "> NEW GAME (OPENING SEQUENCE)");
        }
        hud_text(mx + 14, my + 54, 1, 0xFFD0C8BEu, "32-HUB MOJAVE + ALL 5 DLCS");
    }
    hud_text(18, 7, 1, acc, "OBS / BETHESDA TRIBUTE   OPEN-SOURCE PSP PORT");
    hud_text(388, 7, 1, 0xFFD0C8BEu, "30 FPS LOCKED");
    hud_text(74, 258, 1, acc, "THIRD-PERSON ONLY  R:FIRE  L:V.A.T.S.  SELECT:PIP-BOY");
}

static void draw_chargen_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    const CharGenState *cg = &s->chargen;
    char buf[96];
    hud_rect(26, 26, 428, 220, 0xF40B0906u);
    hud_brackets(26, 26, 428, 220, 10, acc);
    if (cg->page == 0) {
        static const char *const kSp[7] = { "STRENGTH", "PERCEPTION", "ENDURANCE", "CHARISMA", "INTELLIGENCE", "AGILITY", "LUCK" };
        hud_text(38, 34, 1, acc, "VIT-O-MATIC VIGOR TESTER (1/3): S.P.E.C.I.A.L.");
        snprintf(buf, sizeof(buf), "POINTS REMAINING: %d / 40 TOTAL", cg->points_left);
        hud_text(38, 46, 1, 0xFFFFFFFFu, buf);
        hud_rect(36, 57, 408, 1, dim);
        for (int i = 0; i < 7; i++) {
            int y = 64 + i * 19;
            int sel = (i == cg->cursor);
            if (sel) hud_rect(36, y - 3, 408, 15, (acc & 0x00FFFFFFu) | 0x45000000u);
            snprintf(buf, sizeof(buf), "%c %-13s  [ %2u / 10 ]", sel ? '>' : ' ', kSp[i], (unsigned)cg->temp_special[i]);
            hud_text(42, y, 1, sel ? 0xFFFFFFFFu : acc, buf);
            hud_rect(236, y + 1, 120, 6, 0x55201812u);
            hud_rect(236, y + 1, (int)cg->temp_special[i] * 12, 6, sel ? 0xFFFFFFFFu : acc);
        }
        hud_text(38, 204, 1, 0xFFD8D2C8u, "[L/R] ADJUST STAT   [UP/DN] SELECT STAT");
        hud_text(38, 222, 1, acc, cg->points_left == 0 ? "[R/ACT] NEXT: TAG SKILLS   [L] CANCEL" : "[R/ACT] +1 POINT   [L] CANCEL");
    } else if (cg->page == 1) {
        int tagged = 0;
        for (int i = 0; i < FNV_SKILL_COUNT; i++) if (cg->temp_tag_mask & (1u << (unsigned)i)) tagged++;
        hud_text(38, 34, 1, acc, "DOC MITCHELL RORSCHACH (2/3): PICK 3 TAG SKILLS");
        snprintf(buf, sizeof(buf), "TAGGED: %d / 3   (EACH TAG GRANTS +15 SKILL!)", tagged);
        hud_text(38, 46, 1, 0xFFFFFFFFu, buf);
        hud_rect(36, 57, 408, 1, dim);
        int start = (cg->cursor >= 8) ? (cg->cursor - 7) : 0;
        for (int row = 0; row < 8 && (start + row) < FNV_SKILL_COUNT; row++) {
            int i = start + row;
            int y = 64 + row * 16;
            int sel = (i == cg->cursor);
            int is_t = (cg->temp_tag_mask & (1u << (unsigned)i)) ? 1 : 0;
            if (sel) hud_rect(36, y - 3, 408, 13, (acc & 0x00FFFFFFu) | 0x45000000u);
            snprintf(buf, sizeof(buf), "%c [%c] %-15s   %s", sel ? '>' : ' ', is_t ? 'X' : ' ', fnv_skill_name(i), is_t ? "+15 TAGGED" : "");
            hud_text(42, y, 1, sel ? 0xFFFFFFFFu : (is_t ? acc : 0xFFD0C8BEu), buf);
        }
        hud_text(38, 204, 1, 0xFFD8D2C8u, "[ACT/L-R] TOGGLE TAG   [L] BACK TO SPECIAL");
        hud_text(38, 222, 1, acc, tagged == 3 ? "[R] NEXT: SELECT TRAITS!" : "SELECT EXACTLY 3 TAG SKILLS TO CONTINUE");
    } else {
        int picked = 0;
        for (int i = 0; i < FNV_TRAIT_COUNT; i++) if (cg->temp_trait_mask & (1u << (unsigned)i)) picked++;
        hud_text(38, 34, 1, acc, "COURIER RECORDS (3/3): CHOOSE UP TO 2 TRAITS");
        snprintf(buf, sizeof(buf), "TRAITS SELECTED: %d / 2  (OPTIONAL)", picked);
        hud_text(38, 46, 1, 0xFFFFFFFFu, buf);
        hud_rect(36, 57, 408, 1, dim);
        for (int i = 0; i < FNV_TRAIT_COUNT; i++) {
            int y = 64 + i * 15;
            int sel = (i == cg->cursor);
            int is_t = (cg->temp_trait_mask & (1u << (unsigned)i)) ? 1 : 0;
            if (sel) hud_rect(36, y - 2, 408, 13, (acc & 0x00FFFFFFu) | 0x45000000u);
            snprintf(buf, sizeof(buf), "%c [%c] %-20s", sel ? '>' : ' ', is_t ? 'X' : ' ', fnv_trait_name((FnvTraitId)i));
            hud_text(42, y, 1, sel ? 0xFFFFFFFFu : (is_t ? acc : 0xFFD0C8BEu), buf);
        }
        hud_text(38, 194, 1, 0xFFFFFFFFu, fnv_trait_desc((FnvTraitId)cg->cursor));
        hud_text(38, 222, 1, acc, "[ACT] TOGGLE TRAIT   [R/START] FINISH   [L] BACK");
    }
}

static void draw_lockpick_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    const LockpickState *lp = &s->lockpick;
    char buf[80];
    int shake = (lp->shake_timer > 0.0f) ? (((int)(s->time_sec * 48.0f) & 1) ? 3 : -3) : 0;
    hud_rect(76, 36, 328, 198, 0xF00B0906u);
    hud_brackets(76, 36, 328, 198, 10, acc);
    snprintf(buf, sizeof(buf), "LOCKPICKING (REQ %d / YOU %u)", lp->skill_req, (unsigned)s->player_stats.lockpick_skill);
    hud_text(90, 44, 1, acc, buf);
    int pins = 0;
    int pi = fnv_inv_find_kind(&s->inventory, FNV_ITEM_MISC, "BOBBY PIN");
    if (pi >= 0) pins = s->inventory.items[pi].quantity;
    snprintf(buf, sizeof(buf), "BOBBY PINS: %d   PIN HEALTH: %d%%", pins, (int)(lp->pin_hp * 100.0f));
    hud_text(90, 56, 1, 0xFFFFFFFFu, buf);

    /* Drawn Brass Lock Cylinder (retail sprite if present!) & Rotating Bobby Pin + Tension Wrench */
    int cx = 240 + shake, cy = 128;
    if (!ui_draw_slot(&s->ui_sprites.lockpick_dial, cx - 44, cy - 44, 88, 88, 0xFFFFFFFFu)) {
        hud_frame(cx - 44, cy - 44, 88, 88, acc);
        hud_frame(cx - 32, cy - 32, 64, 64, dim);
    }
    /* Keyhole rotating with turn_progress (0..90 deg) */
    float turn_a = lp->turn_progress * 1.5708f;
    for (int k = -16; k <= 16; k += 2) {
        int kx = cx + (int)(sinf(turn_a) * (float)k);
        int ky = cy - (int)(cosf(turn_a) * (float)k);
        hud_rect(kx - 2, ky - 2, 5, 5, 0xFF1A1610u);
    }
    /* Bobby Pin extending at pin_angle (-90..+90 deg) */
    float pa = lp->pin_angle * 0.0174533f;
    for (int k = 4; k <= 40; k += 2) {
        int px = cx + (int)(sinf(pa) * (float)k);
        int py = cy - (int)(cosf(pa) * (float)k);
        hud_rect(px - 1, py - 1, 3, 3, (lp->shake_timer > 0.0f) ? 0xFF4242FFu : 0xFFFFFFFFu);
    }
    /* Cylinder Turn Progress Bar */
    hud_text(92, 182, 1, acc, "UNLOCK PROGRESS:");
    hud_rect(210, 182, 176, 8, 0x55201812u);
    hud_rect(210, 182, (int)(lp->turn_progress * 176.0f), 8, (lp->turn_progress > 0.85f) ? 0xFF60FF68u : acc);
    hud_text(90, 198, 1, 0xFFFFFFFFu, lp->status_msg);
    hud_text(90, 214, 1, acc, "[NUB/L-R] ANGLE   [HOLD R] TURN   [L] EXIT");
}

static void draw_hack_overlay(const EngineState *s) {
    const HackState *h = &s->hack;
    uint32_t grn = 0xFF68FF5Au;
    uint32_t gdim = 0x9044AA3Au;
    char buf[88];
    hud_rect(22, 22, 436, 228, 0xF6061208u);
    if (!ui_draw_slot(&s->ui_sprites.terminal_frame, 22, 22, 436, 228, grn)) {
        hud_frame(22, 22, 436, 228, grn);
    }
    hud_text(32, 30, 1, grn, "ROBCO INDUSTRIES (TM) TERMLINK PROTOCOL");
    snprintf(buf, sizeof(buf), "ATTEMPTS LEFT: %d   ", h->tries_left);
    hud_text(32, 42, 1, 0xFFFFFFFFu, buf);
    for (int i = 0; i < h->tries_left; i++) hud_rect(142 + i * 10, 42, 7, 7, grn);
    hud_rect(30, 53, 420, 1, gdim);

    /* Left Pane: Hex Memory Dump + 8 Candidate Words + 3 Bracket Tricks */
    for (int i = 0; i < 8; i++) {
        int col = i / 4, row = i % 4;
        int x = 32 + col * 114, y = 62 + row * 18;
        int sel = (h->cursor == i);
        if (sel) hud_rect(x - 2, y - 2, 108, 13, 0x4550FF50u);
        snprintf(buf, sizeof(buf), "0xF9%02X %s", (unsigned)(0xA0 + i * 12), h->removed[i] ? "......" : h->words[i]);
        hud_text(x, y, 1, h->removed[i] ? gdim : (sel ? 0xFFFFFFFFu : grn), buf);
    }
    hud_text(32, 140, 1, gdim, "BRACKET TRICKS (REMOVE DUD / RESET TRIES):");
    for (int b = 0; b < 3; b++) {
        int x = 34 + b * 76, y = 154;
        int sel = (h->cursor == 8 + b);
        if (sel) hud_rect(x - 3, y - 2, 62, 13, 0x4550FF50u);
        hud_text(x, y, 1, h->bracket_used[b] ? gdim : (sel ? 0xFFFFFFFFu : grn), h->bracket_used[b] ? "....." : h->brackets[b]);
    }

    /* Right Pane: Termlink Output Log */
    hud_rect(266, 56, 1, 142, gdim);
    hud_text(274, 62, 1, grn, "TERMLINK OUTPUT:");
    for (int l = 0; l < h->log_count; l++) {
        hud_text(274, 78 + l * 16, 1, 0xFFE2FFE0u, h->log_lines[l]);
    }
    hud_text(32, 224, 1, grn, "[UP/DN/L/R] SELECT   [R/ACT] ENTER   [L] LOG OFF");
}

static void draw_craft_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    const CraftState *c = &s->craft;
    char buf[96], rname[40], rreq[44];
    hud_rect(34, 34, 412, 198, 0xF20B0906u);
    hud_brackets(34, 34, 412, 198, 10, acc);
    const char *title = (c->station_kind == 3) ? "CAMPFIRE (SURVIVAL CRAFTING)" :
                        ((c->station_kind == 5) ? "RELOADING BENCH (AMMO CRAFTING)" : "WORKBENCH (GEAR & MOD CRAFTING)");
    hud_text(48, 44, 1, acc, title);
    hud_rect(46, 56, 388, 1, dim);

    int n = craft_recipe_count(c->station_kind);
    for (int i = 0; i < n; i++) {
        int y = 66 + i * 22;
        int sel = (i == c->cursor);
        int sid = 0, sreq = 0;
        craft_recipe_info(c->station_kind, i, rname, sizeof(rname), rreq, sizeof(rreq), &sid, &sreq);
        if (sel) hud_rect(44, y - 3, 392, 19, (acc & 0x00FFFFFFu) | 0x45000000u);
        snprintf(buf, sizeof(buf), "%c %-24.24s", sel ? '>' : ' ', rname);
        hud_text(48, y, 1, sel ? 0xFFFFFFFFu : acc, buf);
        hud_text(204, y + 1, 1, 0xFFD0C8BEu, rreq);
    }
    hud_text(48, 190, 1, 0xFFFFFFFFu, c->status_msg);
    hud_text(48, 210, 1, acc, "[UP/DN] RECIPE   [R/ACT] CRAFT   [L] EXIT");
}

static void draw_pickpocket_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    const PickpocketState *pp = &s->pickpocket;
    char buf[96];
    const char *nm = (pp->actor_idx >= 0 && pp->actor_idx < s->enemy_count) ? s->enemies[pp->actor_idx].name : "NPC";
    hud_rect(54, 46, 372, 168, 0xF2120806u);
    hud_brackets(54, 46, 372, 168, 10, 0xFF4242FFu);
    snprintf(buf, sizeof(buf), "PICKPOCKET: %.20s (%d%%)", nm, pp->chance_pct);
    hud_text(68, 56, 1, 0xFF4242FFu, buf);
    hud_rect(66, 68, 348, 1, dim);
    const char *opts[4] = {
        "[STEAL] BOTTLE CAPS (+32 CAPS)",
        "[STEAL] STIMPAK (1X)",
        "[STEAL] 9MM AMMUNITION (14X)",
        "[REVERSE-PICKPOCKET] PLANT LIVE GRENADE! (BOOM)"
    };
    for (int i = 0; i < 4; i++) {
        int y = 80 + i * 22;
        int sel = (i == pp->cursor);
        if (sel) hud_rect(64, y - 3, 352, 16, 0x554242FFu);
        snprintf(buf, sizeof(buf), "%c %s", sel ? '>' : ' ', opts[i]);
        hud_text(70, y, 1, sel ? 0xFFFFFFFFu : (i == 3 ? 0xFF55C4FFu : acc), buf);
    }
    hud_text(68, 178, 1, 0xFFFFFFFFu, pp->status_msg);
    hud_text(68, 196, 1, acc, "[UP/DN] PICK   [R/ACT] ATTEMPT   [L] BACK OFF");
}

static void draw_wait_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    char buf[96], now_clk[32], end_clk[32];
    engine_format_clock(s, now_clk, sizeof(now_clk));
    EngineState preview = *s;
    preview.game_hour += (float)s->wait_ui.hours;
    while (preview.game_hour >= 24.0f) {
        preview.game_hour -= 24.0f;
        preview.game_day++;
    }
    engine_format_clock(&preview, end_clk, sizeof(end_clk));

    hud_rect(64, 58, 352, 148, 0xF20B0906u);
    hud_brackets(64, 58, 352, 148, 10, acc);
    hud_text(78, 68, 2, acc, "WAIT (PASS TIME)");
    hud_rect(76, 88, 328, 1, dim);

    hud_text(78, 96, 1, 0xFFE2DCD0u, s->wait_ui.msg[0] ? s->wait_ui.msg : "HOW LONG WOULD YOU LIKE TO WAIT?");
    snprintf(buf, sizeof(buf), "WAIT DURATION:   <  %2d HOUR%s  >", s->wait_ui.hours, s->wait_ui.hours == 1 ? "" : "S");
    hud_text(78, 114, 1, 0xFFFFFFFFu, buf);

    /* 24-hour amber progress slider bar */
    hud_rect(78, 128, 312, 10, 0x66201812u);
    hud_frame(78, 128, 312, 10, dim);
    hud_rect(79, 129, (s->wait_ui.hours * 310) / 24, 8, acc);

    snprintf(buf, sizeof(buf), "NOW: %-16s  ->  UNTIL: %s", now_clk, end_clk);
    hud_text(78, 148, 1, acc, buf);
    hud_text(78, 164, 1, 0xFFD0C8BEu,
             s->player_stats.hardcore ? "HARDCORE: AP REFILLS, H2O & FOD INCREASE" : "RESTORES HP, AP & COMPANION HEALTH + AUTOSAVES");
    hud_text(78, 186, 1, acc, "[L/R OR UP/DN] HOURS   [R/ACT] WAIT   [L] CANCEL");
}

static void draw_companion_wheel_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    const CompanionWheelState *w = &s->comp_wheel;
    int id = (w->comp_id >= 0 && w->comp_id < MAX_COMPANIONS) ? w->comp_id : 0;
    const CompanionMember *c = &s->companions[id];
    char buf[96];

    hud_rect(26, 22, 428, 228, 0xF20B0906u);
    hud_brackets(26, 22, 428, 228, 10, acc);
    snprintf(buf, sizeof(buf), "COMPANION WHEEL: %s  (HP %d/%d)",
             companion_name(id), (int)c->hp, (int)c->hp_max);
    hud_text(38, 30, 1, acc, buf);
    snprintf(buf, sizeof(buf), "PERK: %.24s  DT:%d DMG:%d",
             companion_perk_name(id), (int)c->dt, (int)c->base_dmg);
    hud_text(38, 41, 1, 0xFFE2DCD0u, buf);
    hud_rect(36, 52, 408, 1, dim);

    if (w->trade_mode) {
        /* [L] Trade Gear split-pane: Courier Inventory <-> Companion Pack */
        hud_text(40, 58, 1, w->trade_side == 0 ? 0xFFFFFFFFu : dim, "COURIER PACK (GIVE ->)");
        hud_text(252, 58, 1, w->trade_side == 1 ? 0xFFFFFFFFu : dim, "COMPANION GEAR (<- TAKE)");
        hud_rect(244, 56, 1, 144, dim);

        int c_start = (w->trade_side == 0 && w->trade_cursor >= 7) ? (w->trade_cursor - 6) : 0;
        for (int row = 0; row < 8 && (c_start + row) < s->inventory.count; row++) {
            int idx = c_start + row;
            int y = 72 + row * 15;
            int sel = (w->trade_side == 0 && w->trade_cursor == idx);
            if (sel) hud_rect(38, y - 2, 200, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
            snprintf(buf, sizeof(buf), "%c %.18s x%d", sel ? '>' : ' ',
                     s->inventory.items[idx].name, (int)s->inventory.items[idx].quantity);
            hud_text(40, y, 1, sel ? 0xFFFFFFFFu : acc, buf);
        }
        int g_start = (w->trade_side == 1 && w->trade_cursor >= 7) ? (w->trade_cursor - 6) : 0;
        for (int row = 0; row < 8 && (g_start + row) < c->gear_count; row++) {
            int idx = g_start + row;
            int y = 72 + row * 15;
            int sel = (w->trade_side == 1 && w->trade_cursor == idx);
            if (sel) hud_rect(250, y - 2, 194, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
            snprintf(buf, sizeof(buf), "%c %.18s x%d", sel ? '>' : ' ',
                     c->gear[idx].name, (int)c->gear[idx].quantity);
            hud_text(252, y, 1, sel ? 0xFFFFFFFFu : 0xFFE2DCD0u, buf);
        }
        if (c->gear_count == 0) hud_text(252, 74, 1, dim, "(EMPTY - GIVE ARMOR/WEAPONS)");
        hud_text(38, 208, 1, 0xFFFFFFFFu, w->status_msg);
        hud_text(38, 224, 1, acc, "[L/R] SIDE  [UP/DN] ITEM  [ACT/R] TRANSFER  [L] WHEEL");
        return;
    }

    const char *labels[8] = {
        c->waiting ? "FOLLOW ME" : "WAIT HERE",
        c->aggressive ? "BE PASSIVE" : "BE AGGRESSIVE",
        c->use_melee ? "USE RANGED" : "USE MELEE",
        c->keep_distance ? "STAY CLOSE" : "KEEP DISTANCE",
        "HEAL (STIMPAK)",
        "SPECIALTY",
        c->loyalty_stage >= 2 ? "LOYALTY DONE" : "LOYALTY QUEST",
        "DISMISS"
    };
    /* 8-Slice Radial Layout around Central Emblem */
    static const int kPos[8][2] = {
        {178,  60}, /* 0: Top */
        {304,  76}, /* 1: Top-Right */
        {322, 118}, /* 2: Right */
        {304, 160}, /* 3: Bottom-Right */
        {178, 176}, /* 4: Bottom */
        { 46, 160}, /* 5: Bottom-Left */
        { 36, 118}, /* 6: Left */
        { 46,  76}  /* 7: Top-Left */
    };
    /* Center Ring */
    hud_frame(198, 102, 84, 48, acc);
    hud_text(210, 114, 1, acc, "COMPANION");
    hud_text(218, 128, 1, 0xFFFFFFFFu, c->is_nonhuman ? "ROBOT/DOG" : "HUMANOID");

    for (int i = 0; i < 8; i++) {
        int sel = (i == w->slice);
        int bx = kPos[i][0], by = kPos[i][1];
        hud_rect(bx, by, 122, 20, sel ? ((acc & 0x00FFFFFFu) | 0x55000000u) : 0xCC16120Cu);
        hud_frame(bx, by, 122, 20, sel ? 0xFFFFFFFFu : dim);
        snprintf(buf, sizeof(buf), "%c %s", sel ? '>' : ' ', labels[i]);
        hud_text(bx + 6, by + 7, 1, sel ? 0xFFFFFFFFu : acc, buf);
    }

    hud_text(38, 208, 1, 0xFFFFFFFFu, w->status_msg);
    hud_text(38, 224, 1, acc, "[UP/DN] SLICE  [ACT] EXEC  [L] TRADE  [TRI] PARTNER  [RLD] EXIT");
}

static const char *card_rank_str(uint8_t r) {
    static const char *const kR[14] = { "?", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K" };
    return (r <= 13) ? kR[r] : "?";
}

static void draw_casino_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    const CasinoState *cs = &s->casino;
    char buf[96];
    uint32_t felt = 0xF20A1E14u;
    hud_rect(22, 22, 436, 228, felt);
    hud_brackets(22, 22, 436, 228, 10, acc);

    const char *gname = (cs->kind == CASINO_BLACKJACK) ? "BLACKJACK" :
                        ((cs->kind == CASINO_ROULETTE) ? "ROULETTE" :
                        ((cs->kind == CASINO_SLOTS)    ? "SLOTS" : "CARAVAN (3-LANE)"));
    snprintf(buf, sizeof(buf), "%s -- %s", cs->venue_name, gname);
    hud_text(34, 30, 1, acc, buf);
    snprintf(buf, sizeof(buf), "CAPS: %d   BET: %d   LUCK: %u",
             (int)s->player_stats.caps, cs->bet, (unsigned)s->player_stats.special[6]);
    hud_text(34, 42, 1, 0xFFFFFFFFu, buf);
    hud_rect(32, 53, 416, 1, dim);

    if (cs->kind == CASINO_BLACKJACK) {
        int dv = (cs->phase == 1 && cs->d_cnt > 0) ? casino_bj_hand_value(cs->d_cards, 1) : casino_bj_hand_value(cs->d_cards, cs->d_cnt);
        int pv = casino_bj_hand_value(cs->p_cards, cs->p_cnt);
        snprintf(buf, sizeof(buf), "DEALER HAND (%d%s):", dv, (cs->phase == 1) ? "+?" : "");
        hud_text(40, 64, 1, acc, buf);
        for (int i = 0; i < cs->d_cnt; i++) {
            int cx = 42 + i * 44, cy = 78;
            hud_rect(cx, cy, 34, 44, (cs->phase == 1 && i == 1) ? 0xFF303854u : 0xFFF2ECE0u);
            hud_frame(cx, cy, 34, 44, acc);
            hud_text(cx + 10, cy + 16, 2, (cs->phase == 1 && i == 1) ? acc : 0xFF141414u,
                     (cs->phase == 1 && i == 1) ? "?" : card_rank_str(cs->d_cards[i]));
        }
        snprintf(buf, sizeof(buf), "YOUR HAND (%d):", pv);
        hud_text(40, 134, 1, 0xFFFFFFFFu, buf);
        for (int i = 0; i < cs->p_cnt; i++) {
            int cx = 42 + i * 44, cy = 148;
            hud_rect(cx, cy, 34, 44, 0xFFF8F4ECu);
            hud_frame(cx, cy, 34, 44, 0xFFFFFFFFu);
            hud_text(cx + 10, cy + 16, 2, 0xFF101010u, card_rank_str(cs->p_cards[i]));
        }
        hud_text(34, 224, 1, acc, "[UP/DN] BET  [ACT] DEAL/HIT  [TRI] STAND  [JMP] DOUBLE  [RLD] EXIT");
    } else if (cs->kind == CASINO_ROULETTE) {
        static const char *const kTypes[6] = { "RED (1:1)", "BLACK (1:1)", "EVEN (1:1)", "ODD (1:1)", "1-12 (2:1)", "SINGLE # (35:1)" };
        snprintf(buf, sizeof(buf), "BET TYPE: < %s >", kTypes[cs->roulette_bet_type % 6]);
        hud_text(48, 76, 1, 0xFFFFFFFFu, buf);
        if (cs->roulette_bet_type == 5) {
            snprintf(buf, sizeof(buf), "PICKED NUMBER: %d  ([UP/DN] CHANGE 0..36)", cs->roulette_pick_num);
            hud_text(48, 94, 1, acc, buf);
        }
        hud_rect(176, 114, 128, 62, 0xFF121010u);
        hud_frame(176, 114, 128, 62, acc);
        snprintf(buf, sizeof(buf), "%2d", cs->roulette_result);
        hud_text(220, 132, 3, 0xFFFFFFFFu, buf);
        hud_text(34, 224, 1, acc, "[L/R] BET TYPE  [UP/DN] BET/NUM  [ACT] SPIN  [RLD] EXIT");
    } else if (cs->kind == CASINO_SLOTS) {
        static const char *const kSym[6] = { "CHR", "ORG", "BEL", "CAP", "BAR", "777" };
        for (int r = 0; r < 3; r++) {
            int rx = 92 + r * 108, ry = 88;
            hud_rect(rx, ry, 84, 78, 0xFFF2ECE0u);
            hud_frame(rx, ry, 84, 78, acc);
            hud_text(rx + 22, ry + 30, 2, (cs->reels[r] == 5) ? 0xFF3030DDu : 0xFF181410u, kSym[cs->reels[r] % 6]);
        }
        hud_text(34, 224, 1, acc, "[UP/DN] BET   [ACT] PULL HANDLE   [RLD] LEAVE SLOTS");
    } else {
        /* Playable 3-Lane Caravan Card Game! */
        for (int l = 0; l < 3; l++) {
            int lx = 40 + l * 136, ly = 64;
            int sel = (l == cs->p_lane_sel);
            int pv = cs->p_lane_val[l], av = cs->ai_lane_val[l];
            hud_rect(lx, ly, 126, 78, sel ? 0x5542B6FFu : 0xAA0C140Eu);
            hud_frame(lx, ly, 126, 78, sel ? 0xFFFFFFFFu : dim);
            snprintf(buf, sizeof(buf), "LANE %d %s", l + 1,
                     cs->p_lane_dir[l] > 0 ? "(ASC)" : (cs->p_lane_dir[l] < 0 ? "(DSC)" : "(ANY)"));
            hud_text(lx + 8, ly + 8, 1, sel ? 0xFFFFFFFFu : acc, buf);
            snprintf(buf, sizeof(buf), "YOU: %2d  %s", pv, (pv >= 21 && pv <= 26) ? "SOLD!" : (pv > 26 ? "BUST!" : ""));
            hud_text(lx + 8, ly + 28, 1, (pv >= 21 && pv <= 26) ? 0xFF60FF68u : (pv > 26 ? 0xFF4242FFu : 0xFFFFFFFFu), buf);
            snprintf(buf, sizeof(buf), "OPP: %2d  %s", av, (av >= 21 && av <= 26) ? "SOLD!" : "");
            hud_text(lx + 8, ly + 46, 1, 0xFFD8D0C4u, buf);
            snprintf(buf, sizeof(buf), "LAST: %d", cs->p_lane_last[l]);
            hud_text(lx + 8, ly + 62, 1, dim, buf);
        }
        hud_text(40, 150, 1, acc, "YOUR HAND (J=SABOTAGE, Q=REVERSE, K=DOUBLE):");
        for (int i = 0; i < cs->p_hand_cnt; i++) {
            int cx = 42 + i * 52, cy = 164;
            int sel = (i == cs->p_cursor);
            hud_rect(cx, cy, 42, 34, sel ? 0xFFFFFFFFu : 0xFFE6E0D4u);
            hud_frame(cx, cy, 42, 34, sel ? acc : 0xFF333333u);
            hud_text(cx + 12, cy + 10, 2, 0xFF141414u, card_rank_str(cs->p_hand[i]));
        }
        hud_text(34, 224, 1, acc, "[L/R]CARD [U/D]LANE [ACT]PLAY [TRI]DISCARD [RLD]EXIT");
    }
    hud_text(34, 206, 1, 0xFFFFFFFFu, cs->banner);
}

static void draw_barter_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    const BarterState *b = &s->barter;
    char buf[96];
    hud_rect(36, 34, 408, 196, 0xEE0B0907u);
    hud_brackets(36, 34, 408, 196, 10, acc);
    snprintf(buf, sizeof(buf), "BARTER: %.20s", b->vendor_name);
    hud_text(50, 44, 2, acc, buf);
    snprintf(buf, sizeof(buf), "YOUR CAPS: %d   BARTER: %u   (%d/%d)",
             (int)s->player_stats.caps, s->player_stats.barter_skill,
             b->cursor + 1, b->stock_count > 0 ? b->stock_count : 1);
    hud_text(50, 64, 1, 0xFFFFFFFFu, buf);
    hud_rect(48, 76, 384, 1, dim);

    int start = (b->cursor >= 7) ? (b->cursor - 6) : 0;
    int shown = 0;
    for (int i = start; i < b->stock_count && shown < 7; i++, shown++) {
        int iy = 84 + shown * 16;
        int sel = (i == b->cursor);
        if (sel) hud_rect(46, iy - 3, 388, 13, (acc & 0x00FFFFFFu) | 0x45000000u);
        const FnvInventoryItem *it = &b->stock[i];
        int batch = (it->kind == FNV_ITEM_AMMO) ? (it->quantity >= 10 ? 10 : it->quantity) : 1;
        int price = fnv_calc_barter_buy_price(it->value * (batch > 0 ? batch : 1), &s->player_stats);
        snprintf(buf, sizeof(buf), "%c %-20.20s QTY:%2d  BUY:%3d C",
                 sel ? '>' : ' ', it->name, (int)it->quantity, price);
        hud_text(50, iy, 1, it->quantity > 0 ? (sel ? 0xFFFFFFFFu : acc) : 0xFF777777u, buf);
    }
    hud_text(50, 212, 1, acc, "[UP/DN] SCROLL   [R/ACT] BUY   [L] EXIT");
}

static void draw_levelup_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    char buf[96];
    hud_rect(36, 34, 408, 198, 0xF00B0907u);
    hud_brackets(36, 34, 408, 198, 10, acc);
    snprintf(buf, sizeof(buf), "LEVEL UP!  LEVEL %d", (int)s->player_stats.level);
    hud_text(50, 44, 2, acc, buf);
    hud_rect(48, 64, 384, 1, dim);

    if (s->levelup.page == 0) {
        snprintf(buf, sizeof(buf), "ASSIGN SKILL POINTS (%u LEFT)  [ALL 13 FNV SKILLS]",
                 (unsigned)s->player_stats.pending_skill_pts);
        hud_text(50, 72, 1, 0xFFFFFFFFu, buf);
        int start = (s->levelup.cursor >= 7) ? (s->levelup.cursor - 6) : 0;
        int shown = 0;
        for (int i = start; i < FNV_SKILL_COUNT && shown < 7; i++, shown++) {
            int y = 90 + shown * 15;
            int sel = (i == s->levelup.cursor);
            if (sel) hud_rect(46, y - 3, 388, 13, (acc & 0x00FFFFFFu) | 0x45000000u);
            const uint8_t *sp = fnv_skill_ptr((FnvActorStats *)&s->player_stats, i);
            unsigned val = sp ? (unsigned)(*sp) : 0u;
            snprintf(buf, sizeof(buf), "%c %-15s   %3u / 100   [+3 PTS]",
                     sel ? '>' : ' ', fnv_skill_name(i), val);
            hud_text(52, y, 1, sel ? 0xFFFFFFFFu : acc, buf);
        }
        hud_text(50, 214, 1, acc, "[UP/DN] SKILL (13)   [R/ACT] ASSIGN   [L] LATER");
    } else {
        snprintf(buf, sizeof(buf), "CHOOSE A PERK (%u PICK) [%d/%d]",
                 (unsigned)s->player_stats.pending_perk_picks, s->levelup.cursor + 1, FNV_PERK_COUNT);
        hud_text(50, 72, 1, 0xFFFFFFFFu, buf);
        int start_p = (s->levelup.cursor >= 7) ? (s->levelup.cursor - 6) : 0;
        for (int row = 0; row < 8 && (start_p + row) < FNV_PERK_COUNT; row++) {
            int i = start_p + row;
            int y = 88 + row * 13;
            int sel = (i == s->levelup.cursor);
            int owned = fnv_has_perk(&s->player_stats, (FnvPerkId)i);
            if (sel) hud_rect(46, y - 2, 388, 11, (acc & 0x00FFFFFFu) | 0x45000000u);
            snprintf(buf, sizeof(buf), "%c %-16s %s",
                     sel ? '>' : ' ', fnv_perk_name((FnvPerkId)i), owned ? "[OWNED]" : "");
            hud_text(52, y, 1, owned ? 0xFF888888u : (sel ? 0xFFFFFFFFu : acc), buf);
        }
        hud_text(50, 200, 1, 0xFFFFFFFFu, fnv_perk_desc((FnvPerkId)s->levelup.cursor));
        hud_text(50, 214, 1, acc, "[UP/DN] PERK (48)   [R/ACT] SELECT");
    }
}

static void draw_ending_slideshow_overlay(const EngineState *s, uint32_t acc, uint32_t dim) {
    const EndingSlideState *es = &s->ending_ui;
    int idx = es->slide_idx;
    if (idx < 0) idx = 0;
    if (idx >= es->slide_count && es->slide_count > 0) idx = es->slide_count - 1;
    char buf[96];

    /* Fullscreen Mojave Cinema Ending Slideshow Frame */
    hud_rect(0, 0, 480, 272, 0xFA060504u);
    hud_rect(0, 26, 480, 2, acc);
    hud_rect(0, 240, 480, 2, acc);
    hud_brackets(24, 38, 432, 190, 14, acc);

    const char *fac_lbl = (es->faction == 1) ? "NCR VICTORY" :
                          ((es->faction == 2) ? "CAESAR'S LEGION VICTORY" :
                          ((es->faction == 3) ? "MR. HOUSE VICTORY" : "INDEPENDENT NEW VEGAS"));
    snprintf(buf, sizeof(buf), "FALLOUT: NEW VEGAS -- %s", fac_lbl);
    hud_text(18, 10, 1, acc, buf);
    snprintf(buf, sizeof(buf), "SLIDE %d / %d", idx + 1, es->slide_count > 0 ? es->slide_count : 1);
    hud_text(404, 10, 1, 0xFFFFFFFFu, buf);

    /* Decorative Desert Horizon Vignette inside Slide */
    hud_rect(36, 52, 408, 68, 0xFF14100Au);
    hud_frame(36, 52, 408, 68, dim);
    hud_rect(37, 94, 406, 25, 0xFF221A10u);
    hud_text_shadow(50, 68, 2, acc, es->titles[idx]);
    hud_text(50, 100, 1, 0xFFE2D8C8u, "WAR. WAR NEVER CHANGES.");

    /* Word-wrapped Ending Narration (up to 3 clean lines) */
    const char *body = es->bodies[idx];
    int blen = (int)strlen(body);
    int pos = 0;
    for (int line = 0; line < 3 && pos < blen; line++) {
        int take = blen - pos;
        if (take > 72) {
            take = 72;
            while (take > 20 && body[pos + take] != ' ') take--;
        }
        char lbuf[80];
        if (take > 76) take = 76;
        memcpy(lbuf, body + pos, (size_t)take);
        lbuf[take] = '\0';
        hud_text(40, 136 + line * 18, 1, 0xFFFFFFFFu, lbuf);
        pos += take;
        while (pos < blen && body[pos] == ' ') pos++;
    }

    hud_text(40, 206, 1, dim, "YOUR CHOICES ACROSS THE MOJAVE AND ALL 5 DLCS SHAPED THIS EPILOGUE.");
    hud_text(68, 250, 1, acc, "[R / ACT] NEXT SLIDE     [L / START] RETURN TO MOJAVE");
}

void engine_ui_draw_hud(const EngineState *s) {
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_FOG);

    uint32_t acc = accent_color(s->cfg.hud_theme);
    uint32_t dim = (acc & 0x00FFFFFFu) | 0x70000000u;
    char buf[96];

    if (s->mode == MODE_TITLE) {
        draw_title_screen(s, acc);
        return;
    }
    if (s->mode == MODE_INTRO) {
        draw_intro_overlay(s, acc);
        return;
    }
    if (s->ending_ui.active) {
        draw_ending_slideshow_overlay(s, acc, dim);
        return;
    }

    /* Subtle crimson damage vignette on enemy hit */
    if (s->player_hurt_flash > 0.0f) {
        hud_rect(0, 0, 480, 5, 0x751414FFu);
        hud_rect(0, 267, 480, 5, 0x751414FFu);
        hud_rect(0, 0, 5, 272, 0x751414FFu);
        hud_rect(475, 0, 5, 272, 0x751414FFu);
    }

    int modal_open = (s->pipboy_open || s->dialogue.active || s->barter.active || s->levelup.active ||
                      s->chargen.active || s->lockpick.active || s->hack.active || s->craft.active ||
                      s->pickpocket.active || s->wait_ui.active || s->comp_wheel.active ||
                      s->casino.active || s->paused) ? 1 : 0;
    int top_banner_active = ((s->quest_toast_timer > 0.0f && s->quest_toast_title[0]) ||
                             (s->vats.banner_timer > 0.0f && s->vats.last_banner[0]) ||
                             (s->collar_timer > 0.1f)) ? 1 : 0;

    /* 1. Clean Borderless Top-Left Location & Objective (capped at 29 chars so it NEVER touches Enemy HP bar!) */
    if (!modal_open) {
        snprintf(buf, sizeof(buf), "%.28s", s->manifest.active_cell);
        hud_text_shadow(12, 8, 1, acc, buf);
        snprintf(buf, sizeof(buf), "%.29s", s->quest.completed ? "QUEST COMPLETE" : s->quest.objective);
        hud_text_shadow(12, 18, 1, 0xFFE8E2D8u, buf);

        /* Subtle Top-Right Level / Caps / FPS + Live Mojave Day/Night Clock & Light/Hardcore/AutoSave */
        int fps_int = (int)((s->fps_smoothed > 1.0f ? s->fps_smoothed : 30.0f) + 0.5f);
        snprintf(buf, sizeof(buf), "LVL %d  CAPS %d  %2dFPS",
                 (int)s->player_stats.level, (int)s->player_stats.caps, fps_int);
        int tr_x = 468 - (int)strlen(buf) * 5;
        if (tr_x < 312) tr_x = 312;
        hud_text_shadow(tr_x, 8, 1, acc, buf);
        {
            char clk[32];
            engine_format_clock(s, clk, sizeof(clk));
            const char *wtag = (s->weather == WEATHER_DUST_STORM) ? " DUST" :
                               ((s->weather == WEATHER_ZION_RAIN) ? " RAIN" :
                               ((s->weather == WEATHER_SIERRA_CLOUD) ? " CLOUD" : ""));
            if (s->autosave_toast_timer > 0.0f) {
                snprintf(buf, sizeof(buf), "AUTOSAVING...");
                hud_text_shadow(468 - (int)strlen(buf) * 5, 18, 1, 0xFFFFFFFFu, buf);
            } else if (s->player_stats.hardcore) {
                snprintf(buf, sizeof(buf), "H:%d F:%d S:%d%s",
                         (int)s->player_stats.dehydration, (int)s->player_stats.starvation,
                         (int)s->sleep_deprivation, (s->stimpak_hot_rem > 0.5f) ? " +HOT" : "");
                uint32_t hc_col = (s->player_stats.dehydration >= 600 || s->player_stats.starvation >= 600 ||
                                   s->sleep_deprivation >= 600) ? 0xFF4242FFu : acc;
                hud_text_shadow(468 - (int)strlen(buf) * 5, 18, 1, hc_col, buf);
            } else {
                snprintf(buf, sizeof(buf), "%s%s%s", clk, wtag, s->flashlight_on ? " [LIT]" : "");
                hud_text_shadow(468 - (int)strlen(buf) * 5, 18, 1, 0xFFE8E2D8u, buf);
            }
        }
    }

    /* Dead Money Bomb Collar Speaker Warning Alert */
    if (s->collar_timer > 0.1f && !modal_open) {
        int pulse = (((int)(s->time_sec * 8.0f)) & 1);
        uint32_t ccol = pulse ? 0xFF3838FFu : 0xFF2888FFu;
        hud_rect(108, 28, 264, 22, 0xDC1C0606u);
        hud_frame(108, 28, 264, 22, ccol);
        int rem_d = (int)((10.0f - s->collar_timer) * 10.0f + 0.5f);
        if (rem_d < 0) rem_d = 0;
        snprintf(buf, sizeof(buf), "! BOMB COLLAR BEEP: %d.%dS !", rem_d / 10, rem_d % 10);
        hud_text_shadow(156, 32, 1, 0xFFFFFFFFu, buf);
        int bw = (int)((s->collar_timer / 10.0f) * 244.0f);
        if (bw > 244) bw = 244;
        hud_rect(118, 43, 244, 4, 0x60200808u);
        hud_rect(118, 43, bw, 4, ccol);
    }

    /* v0.21.0 Swimming & Underwater Oxygen (O2) HUD Gauge! */
    if (s->player_swimming && !modal_open) {
        int o2_pct = (int)(s->player_o2 + 0.5f);
        if (o2_pct < 0) o2_pct = 0;
        if (o2_pct > 100) o2_pct = 100;
        uint32_t o2_c = (o2_pct < 25) ? 0xFF4048FFu : 0xFFE8C840u;
        hud_rect(180, 206, 120, 18, 0xC808141Cu);
        hud_frame(180, 206, 120, 18, o2_c);
        snprintf(buf, sizeof(buf), "SWIMMING   O2:%3d%%", o2_pct);
        hud_text(186, 209, 1, 0xFFFFFFFFu, buf);
        hud_rect(186, 218, (o2_pct * 108) / 100, 3, o2_c);
    }

    /* ReSA-PSP-DX / FNV-NX / PSP Survival Guide 3-Pipeline Hardware Telemetry (L+R+SELECT) */
    if (s->perf_monitor && !modal_open) {
        char ast[64];
        audio_get_status(ast, sizeof(ast));
        unsigned edram_used_kb  = (unsigned)(engine_gfx_get_vram_used_bytes() / 1024u);
        unsigned edram_total_kb = (unsigned)(engine_gfx_get_vram_total_bytes() / 1024u);
        hud_rect(236, 32, 234, 108, 0xD40A0805u);
        hud_frame(236, 32, 234, 108, acc);
        snprintf(buf, sizeof(buf), "%s %s", s->cfg_clock_222 ? "222MHz" : "333MHz", me_get_mode_label());
        hud_text(242, 37, 1, acc, buf);
        unsigned cur_d = (unsigned)((s->perf_frame_us_cur + 50u) / 100u);
        unsigned max_d = (unsigned)((s->perf_frame_us_max + 50u) / 100u);
        unsigned cpu_d = (unsigned)((s->perf_cpu_us + 50u) / 100u);
        snprintf(buf, sizeof(buf), "FRM:%u.%u/%u.%uMS CPU:%u.%uMS",
                 cur_d / 10u, cur_d % 10u, max_d / 10u, max_d % 10u,
                 cpu_d / 10u, cpu_d % 10u);
        hud_text(242, 48, 1, (s->perf_frame_us_cur > 33333u) ? 0xFF5566FFu : 0xFFFFFFFFu, buf);
        snprintf(buf, sizeof(buf), "6-PL:%u/%u DROP:%u HUB:%d/32",
                 (unsigned)s->perf_props_visible, (unsigned)s->perf_props_total,
                 (unsigned)s->perf_culled_props, (int)s->stream_plan.primary_hub + 1);
        hud_text(242, 59, 1, 0xFFD8E4D8u, buf);
        snprintf(buf, sizeof(buf), "HW-SKIN:%u LIGH:%d LOD:%d VFPU4-7",
                 (unsigned)s->perf_hw_skinned_draws, s->cell_light_count, s->lod_chunk_count);
        hud_text(242, 70, 1, 0xFF88FFCCu, buf);
        snprintf(buf, sizeof(buf), "EDRAM:%u/%uKB  DBL-BUF", edram_used_kb, edram_total_kb);
        hud_text(242, 81, 1, (edram_total_kb >= 4000u) ? 0xFF55FF88u : 0xFFE2D8C8u, buf);
        snprintf(buf, sizeof(buf), "%.38s", ast);
        hud_text(242, 92, 1, acc, buf);
        snprintf(buf, sizeof(buf), "MRK:%u DRS:%u ME-JOBS:%u",
                 (unsigned)s->retail_marker_count, (unsigned)s->retail_door_count,
                 (unsigned)me_get_jobs_completed());
        hud_text(242, 103, 1, 0xFFD8D8D8u, buf);
        hud_text(242, 115, 1, dim, "[L+R+SELECT] HIDE PERF MONITOR");
    }

    /* Right-aligned Faction Disguise Badge (NEVER clips past x=480!) + Active Chem Timer Strip */
    if (!modal_open) {
        if (!s->perf_monitor) {
            char cstrip[96] = "";
            for (int ci = 0; ci < CHEM_COUNT; ci++) {
                if (s->active_chems[ci].active && s->active_chems[ci].remaining_sec > 0.0f) {
                    char tag[24];
                    snprintf(tag, sizeof(tag), "%s:%dS ", chem_name((FnvChemId)ci),
                             (int)(s->active_chems[ci].remaining_sec + 0.5f));
                    if (strlen(cstrip) + strlen(tag) < sizeof(cstrip) - 1u) strcat(cstrip, tag);
                }
            }
            if (s->chem_addiction_mask && s->fixer_timer <= 0.0f && strlen(cstrip) + 12u < sizeof(cstrip)) {
                strcat(cstrip, "[ADDICTED]");
            }
            if (cstrip[0]) {
                hud_text_shadow(12, 42, 1, 0xFF66EEFFu, cstrip);
            }
        }
        int dis_fac = crime_active_disguise_faction(s);
        if (dis_fac >= 0 && !s->perf_monitor) {
            snprintf(buf, sizeof(buf), "[DISGUISED: %.15s]", fnv_faction_name((FnvFactionId)dis_fac));
            int dx = 468 - (int)strlen(buf) * 5;
            if (dx < 306) dx = 306;
            hud_text_shadow(dx, 29, 1, 0xFF55E0FFu, buf);
        }
        if (!top_banner_active) {
            char party[64] = "";
            for (int ci = 0; ci < MAX_COMPANIONS; ci++) {
                if (!s->companions[ci].recruited) continue;
                if (party[0]) strncat(party, " + ", sizeof(party) - strlen(party) - 1);
                strncat(party, companion_name(ci), sizeof(party) - strlen(party) - 1);
            }
            if (s->rep_toast_timer > 0.0f && s->rep_toast[0]) {
                hud_rect(12, 29, 176, 12, 0x980A0805u);
                hud_rect(12, 29, 2, 12, acc);
                snprintf(buf, sizeof(buf), "%.32s", s->rep_toast);
                hud_text(18, 33, 1, acc, buf);
            } else if (s->player_stats.pending_skill_pts > 0 || s->player_stats.pending_perk_picks > 0) {
                hud_rect(12, 29, 146, 12, 0x980A0805u);
                hud_rect(12, 29, 2, 12, acc);
                hud_text(18, 33, 1, 0xFFFFFFFFu, "[SELECT] LEVEL UP READY!");
            } else if (party[0]) {
                snprintf(buf, sizeof(buf), "PARTY: %.24s", party);
                hud_text_shadow(12, 29, 1, 0xFF78FF9Au, buf);
            }
        }
    }

    /* 2. Authentic FNV Top-Center Target Actor Health Bar (strictly hidden under modals & banners!) */
    if (!modal_open && !s->vats.active && !top_banner_active &&
        s->aim_target_idx >= 0 && s->aim_target_idx < s->enemy_count) {
        const ActorEntity *t = &s->enemies[s->aim_target_idx];
        if (t->active && !t->dying) {
            uint32_t tc = t->is_hostile ? 0xFF4242FFu : acc;
            int bx = 184, by = 8, bw = 112;
            snprintf(buf, sizeof(buf), "%.22s", t->name);
            hud_text_shadow(bx + 2, by, 1, tc, buf);
            hud_rect(bx, by + 9, bw, 5, 0x80100C08u);
            int hw = (t->stats.hp_max > 0) ? (t->stats.hp * bw) / t->stats.hp_max : 0;
            if (hw > 0) hud_rect(bx, by + 9, hw, 5, tc);
            hud_rect(bx, by + 15, bw, 1, tc);
        }
    }

    /* 3. Authentic FNV Open-Bracket Bottom-Left (HP + Compass) & Bottom-Right (AP + Ammo + CND)
     *    Strictly hidden while Dialogue, Pip-Boy, Barter, Casino, CharGen or Wait overlays are open! */
    if (!modal_open) {
        draw_fnv_bottom_left_hud(s, acc, dim);
        draw_fnv_bottom_right_hud(s, acc);
    }

    /* 4. Dynamic FNV Crosshair (turns red on [STEAL] / PICKPOCKET just like retail FNV!) + Stealth Indicator */
    int is_steal_prompt = (s->interact_prompt[0] &&
                           (strncmp(s->interact_prompt, "[STEAL]", 7) == 0 ||
                            strncmp(s->interact_prompt, "PICKPOCKET", 10) == 0)) ? 1 : 0;
    if (!modal_open && !s->vats.active) {
        int rx = 240, ry = 128;
        int gap = 4 + (int)(s->player_recoil * 5.0f);
        uint32_t rc = (s->hit_marker_timer > 0.0f || is_steal_prompt) ? 0xFF4040FFu : acc;
        if (!ui_draw_slot(&s->ui_sprites.crosshair, rx - 8 - gap / 2, ry - 8 - gap / 2, 16 + gap, 16 + gap, rc)) {
            hud_rect(rx - gap - 5, ry, 5, 1, rc); hud_rect(rx + gap, ry, 5, 1, rc);
            hud_rect(rx, ry - gap - 4, 1, 4, rc); hud_rect(rx, ry + gap, 1, 4, rc);
            hud_rect(rx, ry, 1, 1, is_steal_prompt ? 0xFF4040FFu : 0xFFFFFFFFu);
        }

        if (s->player_crouching) {
            const char *st_lbl = (s->stealth_state == 2) ? "[ DANGER ]" :
                                 ((s->stealth_state == 1) ? "[ CAUTION ]" : "[ HIDDEN ]");
            uint32_t st_col = (s->stealth_state == 2) ? 0xFF4242FFu : acc;
            hud_text_shadow(212, ry - 20, 1, st_col, st_lbl);
        }
    }

    /* 5. Clean Authentic FNV Context Interact Prompt (Crimson + WG/VAL tooltip on [STEAL], Amber otherwise!) */
    if (!modal_open && !s->vats.active && s->interact_prompt[0]) {
        uint32_t pcol = is_steal_prompt ? 0xFF4242FFu : acc;
        int pw = 204;
        int px = 240 - pw / 2;
        int ph = is_steal_prompt ? 24 : 15;
        hud_rect(px, 192, pw, ph, is_steal_prompt ? 0xB8180606u : 0x980C0906u);
        hud_rect(px, 192, 2, ph, pcol);
        hud_rect(px + pw - 2, 192, 2, ph, pcol);
        snprintf(buf, sizeof(buf), "[ACT] %.28s", s->interact_prompt);
        hud_text_shadow(px + 8, 196, 1, is_steal_prompt ? 0xFF6868FFu : 0xFFFFFFFFu, buf);
        if (is_steal_prompt) {
            hud_text_shadow(px + 8, 206, 1, 0xFF5252FFu, "WG 1.0   VAL 50   [KARMA -15]");
        }
    }

    /* 6. Authentic V.A.T.S. Tactical Overlay */
    if (s->vats.active && s->vats.target_idx >= 0 && s->vats.target_idx < s->enemy_count) {
        const ActorEntity *t = &s->enemies[s->vats.target_idx];
        float dist = engine_dist3(s->player_pos, t->pos);
        Vec3 eye = { s->player_pos.x, s->player_pos.y + 1.35f, s->player_pos.z };
        Vec3 part_pt = { t->pos.x, t->pos.y + (s->vats.selected_part == FNV_PART_HEAD ? 1.55f : 1.05f), t->pos.z };
        int los = physics_has_los(eye, part_pt, s->props, s->prop_count);
        int sx = 260, sy = 120;
        if (project_to_screen(s, part_pt, &sx, &sy)) {
            uint32_t lc = los ? acc : 0xFF4040FFu;
            hud_brackets(sx - 18, sy - 18, 36, 36, 8, lc);
            int hc_sel = los ? fnv_calc_vats_hit_chance(&s->player_stats, &s->weapon, dist, s->vats.selected_part) : 0;
            snprintf(buf, sizeof(buf), "%s %d%%", fnv_body_part_name(s->vats.selected_part), hc_sel);
            hud_rect(sx + 22, sy - 8, 68, 14, 0xC80B0906u);
            hud_frame(sx + 22, sy - 8, 68, 14, lc);
            hud_text(sx + 26, sy - 3, 1, 0xFFFFFFFFu, buf);
        }
        hud_rect(12, 46, 182, 154, 0xCC0A0805u);
        hud_brackets(12, 46, 182, 154, 8, acc);
        hud_text(20, 53, 1, acc,
                 (s->weapon.weapon_class == FNV_WCLASS_MELEE || s->weapon.weapon_class == FNV_WCLASS_UNARMED)
                 ? vats_melee_special_name(&s->weapon, (int)s->vats.selected_part)
                 : (los ? "V.A.T.S. TARGETING" : "V.A.T.S. (OBSTRUCTED)"));
        hud_text(20, 64, 1, 0xFFFFFFFFu, t->name);
        snprintf(buf, sizeof(buf), "HP %d/%d  QUEUED:%d", (int)t->stats.hp, (int)t->stats.hp_max, s->vats.queue_count);
        hud_text(20, 75, 1, acc, buf);
        for (int p = 0; p < FNV_PART_COUNT; p++) {
            int py = 91 + p * 14;
            int sel = (p == (int)s->vats.selected_part);
            if (sel) hud_rect(18, py - 2, 170, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
            int hc = los ? fnv_calc_vats_hit_chance(&s->player_stats, &s->weapon, dist, (FnvBodyPart)p) : 0;
            snprintf(buf, sizeof(buf), "%-6s  %2d%%", fnv_body_part_name((FnvBodyPart)p), hc);
            hud_text(22, py, 1, sel ? 0xFFFFFFFFu : acc, buf);
            hud_rect(108, py + 1, 70, 5, 0x55201812u);
            hud_rect(108, py + 1, (hc * 70) / 100, 5, sel ? 0xFFFFFFFFu : acc);
        }
        hud_text(20, 183, 1, acc, "[R] QUEUE / EXECUTE   [L] EXIT");
    }

    /* 7. Authentic FNV Multi-Line Word-Wrapped Dialogue Panel + Top-Right Speaker Nameplate! */
    if (s->dialogue.active) {
        const DialogueState *d = &s->dialogue;
        /* Retail FNV Top-Right Framed Amber NPC Speaker Badge (visible while camera focuses on NPC!) */
        {
            int sl = (int)strlen(d->speaker);
            int bw = sl * 5 + 16;
            if (bw < 84) bw = 84;
            if (bw > 180) bw = 180;
            int bx = 466 - bw;
            hud_rect(bx, 18, bw, 16, 0xB80A0805u);
            hud_rect(bx, 18, bw, 1, acc);
            hud_rect(bx + bw - 2, 18, 2, 16, acc);
            hud_text_shadow(bx + 8, 23, 1, acc, d->speaker);
        }
        hud_rect(14, 114, 452, 150, 0xEC0A0806u);
        hud_brackets(14, 114, 452, 150, 10, acc);
        hud_text_shadow(24, 120, 1, acc, d->speaker);
        hud_text(330, 120, 1, dim, "[UP/DN] PICK  [R/ACT] SAY");

        /* Clean word-wrapped subtitle across up to 4 lines (max 82 chars/line, never splits words!) */
        int max_c = (int)d->reveal_chars;
        if (max_c < 1) max_c = 1;
        int slen = (int)strlen(d->subtitle);
        if (max_c > slen) max_c = slen;
        int pos = 0;
        for (int line = 0; line < 4 && pos < max_c; line++) {
            int rem = max_c - pos;
            int take = rem;
            if (take > 82) {
                take = 82;
                int sp = take;
                while (sp > 20 && d->subtitle[pos + sp] != ' ') sp--;
                if (sp > 20) take = sp;
            } else if (pos + take < slen && d->subtitle[pos + take] != ' ') {
                /* Wait cleanly at space boundary while streaming instead of showing cut-off word stub */
                int sp = take;
                while (sp > 0 && d->subtitle[pos + sp] != ' ') sp--;
                if (sp > 0) take = sp;
            }
            if (take > 84) take = 84;
            char lbuf[88];
            memcpy(lbuf, d->subtitle + pos, (size_t)take);
            lbuf[take] = '\0';
            hud_text(24, 132 + line * 10, 1, 0xFFFFFFFFu, lbuf);
            pos += take;
            while (pos < max_c && d->subtitle[pos] == ' ') pos++;
        }

        hud_rect(22, 175, 436, 1, dim);
        int d_start = (d->selected >= 5) ? (d->selected - 4) : 0;
        for (int row = 0; row < 5 && (d_start + row) < d->option_count; row++) {
            int i = d_start + row;
            const DlgOptionRam *opt = &d->options[i];
            int oy = 181 + row * 16;
            int sel = (i == d->selected);
            if (sel) hud_rect(22, oy - 3, 436, 13, (acc & 0x00FFFFFFu) | 0x45000000u);
            if (opt->skill_id > 0 && opt->skill_req > 0) {
                int pv = dialogue_player_skill_value(&s->player_stats, opt->skill_id);
                snprintf(buf, sizeof(buf), "%c [%s %d/%d] %.58s",
                         sel ? '>' : ' ', dialogue_skill_name(opt->skill_id), pv, (int)opt->skill_req, opt->prompt);
            } else {
                snprintf(buf, sizeof(buf), "%c %.76s", sel ? '>' : ' ', opt->prompt);
            }
            if (strlen(buf) > 82) { buf[80] = '.'; buf[81] = '.'; buf[82] = '\0'; }
            hud_text(26, oy, 1, sel ? 0xFFFFFFFFu : acc, buf);
        }
    }

    if (s->chargen.active)    draw_chargen_overlay(s, acc, dim);
    if (s->lockpick.active)   draw_lockpick_overlay(s, acc, dim);
    if (s->hack.active)       draw_hack_overlay(s);
    if (s->craft.active)      draw_craft_overlay(s, acc, dim);
    if (s->pickpocket.active) draw_pickpocket_overlay(s, acc, dim);
    if (s->wait_ui.active)    draw_wait_overlay(s, acc, dim);
    if (s->comp_wheel.active) draw_companion_wheel_overlay(s, acc, dim);
    if (s->casino.active)     draw_casino_overlay(s, acc, dim);
    if (s->barter.active)     draw_barter_overlay(s, acc, dim);
    if (s->levelup.active)    draw_levelup_overlay(s, acc, dim);

    /* Authentic Fallout: New Vegas Quest Started / Objective Completed / Quest Completed Banner! */
    if (s->quest_toast_timer > 0.0f && s->quest_toast_title[0]) {
        hud_rect(96, 30, 288, 26, 0xDC0B0905u);
        hud_rect(96, 30, 288, 1, acc);
        hud_rect(96, 55, 288, 1, acc);
        hud_rect(96, 30, 3, 26, acc);
        hud_rect(381, 30, 3, 26, acc);
        hud_text_shadow(108, 34, 1, acc, s->quest_toast_kind);
        hud_text_shadow(108, 45, 1, 0xFFFFFFFFu, s->quest_toast_title);
    } else if (s->vats.banner_timer > 0.0f && s->vats.last_banner[0]) {
        hud_rect(98, 34, 284, 15, 0xC80C0906u);
        hud_rect(98, 34, 284, 1, acc);
        hud_rect(98, 48, 284, 1, acc);
        hud_text_shadow(108, 39, 1, 0xFFFFFFFFu, s->vats.last_banner);
    }

    /* 8. Authentic RobCo Pip-Boy 3000 Model 3000 CRT Interface ([SELECT]) */
    if (s->pipboy_open) {
        /* Outer retail Pip-Boy bezel sprite if extracted, else dark olive-gunmetal RobCo bezel! */
        if (!ui_draw_slot(&s->ui_sprites.pipboy_frame, 18, 18, 444, 232, 0xFFFFFFFFu)) {
            hud_rect(18, 18, 444, 232, 0xF61B1A16u);
            hud_frame(18, 18, 444, 232, 0xFF565248u);
            hud_rect(22, 22, 436, 224, 0xF4141310u);
            hud_frame(22, 22, 436, 224, 0xFF3E3B34u);
            hud_text(384, 22, 1, 0xFF7A7464u, "MODEL 3000");
            hud_rect(24, 24, 6, 4, 0xFF425444u); /* Subtle Pip-Boy power bolt rivet */
        }
        hud_rect(30, 30, 420, 192, 0xEE0B0905u);
        hud_brackets(30, 30, 420, 192, 10, acc);

        /* Top Pip-Boy Status Header Bar */
        hud_text(42, 37, 1, acc, "PIP-BOY 3000");
        snprintf(buf, sizeof(buf), "LVL %d   HP %d/%d   AP %d/%d   CAPS %d",
                 (int)s->player_stats.level, (int)s->player_stats.hp, (int)s->player_stats.hp_max,
                 (int)s->player_stats.ap, (int)s->player_stats.ap_max, (int)s->player_stats.caps);
        hud_text(182, 37, 1, acc, buf);
        hud_rect(40, 48, 400, 1, acc);

        if (s->pipboy_tab == 0) {
            if (s->pipboy_subtab == 0) {
                hud_text(44, 56, 1, acc, "STATUS: LIMBS / DT / HARDCORE  [UP/DN SUBTAB]");
                draw_vault_boy_limbs(s, 92, 74, acc);
                snprintf(buf, sizeof(buf), "RAD:%d DT:%d%s",
                         (int)s->player_stats.rads, (int)fnv_calc_effective_dt(&s->player_stats),
                         s->player_stats.hardcore ? " [HC]" : "");
                hud_text(44, 146, 1, 0xFFFFFFFFu, buf);
                if (s->player_stats.hardcore) {
                    snprintf(buf, sizeof(buf), "H2O:%d FOD:%d SLP:%d%s",
                             (int)s->player_stats.dehydration, (int)s->player_stats.starvation,
                             (int)s->sleep_deprivation, (s->stimpak_hot_rem > 0.5f) ? " +HOT" : "");
                    hud_text(44, 158, 1, acc, buf);
                } else {
                    const FnvArmorDef *ar = fnv_get_armor(s->player_stats.equipped_armor);
                    snprintf(buf, sizeof(buf), "ARMOR: %.14s  WTH: %.11s", ar->name, world_weather_name(s->weather));
                    hud_text(44, 158, 1, acc, buf);
                }
                for (int p = 0; p < FNV_PART_COUNT; p++) {
                    int ly = 74 + p * 14;
                    uint8_t cnd = s->player_stats.limb_cnd[p];
                    snprintf(buf, sizeof(buf), "%-6s %3u%%", fnv_body_part_name((FnvBodyPart)p), cnd);
                    hud_text(168, ly, 1, cnd == 0 ? 0xFF4040FFu : acc, buf);
                    hud_rect(240, ly, 120, 6, 0xAA201812u);
                    hud_rect(240, ly, (cnd * 120) / 100, 6, cnd == 0 ? 0xFF4040FFu : acc);
                }
                snprintf(buf, sizeof(buf), "KARMA: %s (%d)", fnv_karma_title(s->player_stats.karma), (int)s->player_stats.karma);
                hud_text(44, 170, 1, acc, buf);
                hud_text(44, 184, 1, 0xFFFFFFFFu, "[UP]STIM [ACT]WAIT [L]LIGHT [TRI]COMPANION");
            } else if (s->pipboy_subtab == 1) {
                hud_text(44, 54, 1, acc, "S.P.E.C.I.A.L. & ALL 13 ORIGINAL FNV SKILLS");
                snprintf(buf, sizeof(buf), "XP %d/%d  S:%u P:%u E:%u C:%u I:%u A:%u L:%u",
                         (int)s->player_stats.xp, (int)fnv_calc_xp_for_next_level(s->player_stats.level),
                         s->player_stats.special[0], s->player_stats.special[1], s->player_stats.special[2],
                         s->player_stats.special[3], s->player_stats.special[4], s->player_stats.special[5],
                         s->player_stats.special[6]);
                hud_text(44, 67, 1, 0xFFFFFFFFu, buf);
                for (int i = 0; i < FNV_SKILL_COUNT; i++) {
                    int col = (i >= 7) ? 1 : 0;
                    int row = (i >= 7) ? (i - 7) : i;
                    int sx = 44 + col * 196;
                    int sy = 82 + row * 14;
                    const uint8_t *sp = fnv_skill_ptr((FnvActorStats *)&s->player_stats, i);
                    snprintf(buf, sizeof(buf), "%-14s : %3u", fnv_skill_name(i), sp ? (unsigned)(*sp) : 0u);
                    hud_text(sx, sy, 1, acc, buf);
                }
            } else {
                hud_text(44, 56, 1, acc, "MOJAVE FACTION REPUTATION & PERKS");
                for (int fi = 0; fi < 4; fi++) {
                    snprintf(buf, sizeof(buf), "%-16s : %s",
                             fnv_faction_name((FnvFactionId)fi),
                             fnv_faction_rep_title(&s->player_stats.factions[fi]));
                    hud_text(44, 74 + fi * 14, 1, 0xFFFFFFFFu, buf);
                }
                hud_text(44, 138, 1, acc, "ACTIVE PERKS:");
                int px = 44, py = 152, shown = 0;
                for (int pi = 0; pi < FNV_PERK_COUNT && shown < 9; pi++) {
                    if (fnv_has_perk(&s->player_stats, (FnvPerkId)pi)) {
                        hud_text(px, py, 1, 0xFFFFFFFFu, fnv_perk_name((FnvPerkId)pi));
                        px += 126; shown++;
                        if ((shown % 3) == 0) { px = 44; py += 11; }
                    }
                }
                if (shown == 0) hud_text(44, 152, 1, dim, "NONE YET (LEVEL UP TO SELECT PERKS)");
            }
        } else if (s->pipboy_tab == 1) {
            const FnvArmorDef *ar = fnv_get_armor(s->player_stats.equipped_armor);
            const FnvHelmDef  *hl = fnv_get_helm(s->player_stats.equipped_helm);
            snprintf(buf, sizeof(buf), "WPN: %.14s (%d%%) MOD:%c%c%c WG:%d/%d",
                     s->weapon.name, (int)(s->weapon.condition + 0.5f),
                     (s->weapon.mod_mask & FNV_WMOD_SCOPE) ? 'S' : '-',
                     (s->weapon.mod_mask & FNV_WMOD_EXTMAG) ? 'E' : '-',
                     (s->weapon.mod_mask & FNV_WMOD_BARREL) ? 'B' : '-',
                     (int)(s->inventory.carry_weight + 0.5f),
                     (int)(s->inventory.max_carry_weight + 0.5f));
            hud_text(44, 54, 1, acc, buf);
            snprintf(buf, sizeof(buf), "ARM:%.14s(DT+%d) HLM:%.10s [%d/96]",
                     ar->name, (int)ar->dt, hl->name, (int)s->inventory.count);
            hud_text(44, 67, 1, 0xFFFFFFFFu, buf);
            hud_rect(42, 78, 396, 1, dim);
            int cur_i = (s->pipboy_cursor >= 0 && s->pipboy_cursor < s->inventory.count) ? s->pipboy_cursor : 0;
            int start_i = (cur_i >= 6) ? (cur_i - 5) : 0;
            for (int row = 0; row < 7 && (start_i + row) < s->inventory.count; row++) {
                int ii = start_i + row;
                int y = 84 + row * 13;
                int sel = (ii == cur_i);
                if (sel) hud_rect(42, y - 2, 396, 11, (acc & 0x00FFFFFFu) | 0x45000000u);
                int w10 = (int)(s->inventory.items[ii].weight * (float)s->inventory.items[ii].quantity * 10.0f + 0.5f);
                if (w10 < 0) w10 = 0;
                snprintf(buf, sizeof(buf), "%c %-22.22s X%2d  (%d.%d LB)",
                         sel ? '>' : ' ', s->inventory.items[ii].name, (int)s->inventory.items[ii].quantity,
                         w10 / 10, w10 % 10);
                hud_text(44, y, 1, sel ? 0xFFFFFFFFu : 0xFFE8E2D8u, buf);
            }
            hud_text(42, 180, 1, acc, "[UP/DN]SEL [ACT]USE/EQP [L]ARM [TRI]MOD [RLD]REP");
        } else if (s->pipboy_tab == 2) {
            if (s->pipboy_data_subtab == 0) {
                /* Authentic Fallout: New Vegas Split-Pane Multi-Objective Quest Log! */
                int sel_q = (s->pipboy_cursor >= 0 && s->pipboy_cursor < s->quest_count) ? s->pipboy_cursor : s->active_quest_idx;
                const FnvQuestState *sq = &s->quests[sel_q];
                snprintf(buf, sizeof(buf), "QUESTS(%d) [L]NOTES STAR:%d",
                         s->quest_count, s->star_caps);
                hud_text(42, 54, 1, 0xFFFFFFFFu, buf);
                hud_rect(210, 52, 1, 132, dim);

                int start = (sel_q >= 7) ? (sel_q - 6) : 0;
                int shown = 0;
                for (int qi = start; qi < s->quest_count && shown < 8; qi++, shown++) {
                    int qy = 68 + shown * 14;
                    int sel = (qi == sel_q);
                    if (sel) hud_rect(38, qy - 2, 168, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
                    const char *st_ch = s->quests[qi].failed ? "!" : (s->quests[qi].completed ? "X" : (qi == s->active_quest_idx ? "*" : " "));
                    snprintf(buf, sizeof(buf), "[%s] %.21s", st_ch, s->quests[qi].title);
                    hud_text(40, qy, 1, s->quests[qi].completed ? dim : (sel ? 0xFFFFFFFFu : acc), buf);
                }

                snprintf(buf, sizeof(buf), "%.28s", sq->title);
                hud_text(216, 54, 1, acc, buf);
                snprintf(buf, sizeof(buf), "ID:%08X  STAGE:%u", (unsigned)sq->form_id, (unsigned)sq->stage);
                hud_text(216, 65, 1, dim, buf);
                snprintf(buf, sizeof(buf), "%.36s", sq->journal_note);
                hud_text(216, 77, 1, 0xFFE2DCD0u, buf);
                hud_rect(216, 87, 224, 1, dim);

                int oy = 92;
                for (int oi = 0; oi < sq->obj_count && oy < 178; oi++) {
                    const FnvQuestObjective *ob = &sq->objectives[oi];
                    if (ob->status == 0) continue;
                    const char *mk = (ob->status == 2) ? "[X]" : ((ob->status == 3) ? "[-]" : "[ ]");
                    snprintf(buf, sizeof(buf), "%s %s%.28s", mk, ob->optional ? "(OPT) " : "", ob->text);
                    uint32_t oc = (ob->status == 2) ? dim : ((ob->status == 3) ? 0xFF4848FFu : 0xFFFFFFFFu);
                    hud_text(216, oy, 1, oc, buf);
                    oy += 13;
                }
                hud_text(42, 188, 1, acc, "[UP/DN] QUEST   [R/ACT] TRACK   [L/TRI] NOTES & HOLOTAPES");
            } else {
                /* v0.19.0 Pip-Boy DATA -> NOTES & HOLOTAPES Story Codex Reader! */
                int ncnt = s->story_note_count;
                int sel_n = (ncnt > 0 && s->pipboy_cursor >= 0 && s->pipboy_cursor < ncnt) ? s->pipboy_cursor : 0;
                int unlocked_cnt = 0;
                for (int ni = 0; ni < ncnt; ni++) if (s->story_notes[ni].unlocked) unlocked_cnt++;
                snprintf(buf, sizeof(buf), "NOTES(%d/%d) [L]QUESTS", unlocked_cnt, ncnt);
                hud_text(42, 54, 1, 0xFFFFFFFFu, buf);
                hud_rect(206, 52, 1, 132, dim);

                int start = (sel_n >= 7) ? (sel_n - 6) : 0;
                int shown = 0;
                for (int ni = start; ni < ncnt && shown < 8; ni++, shown++) {
                    const StoryNoteRam *nt = &s->story_notes[ni];
                    int ny = 68 + shown * 14;
                    int sel = (ni == sel_n);
                    if (sel) hud_rect(38, ny - 2, 164, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
                    const char *tag = nt->is_retail_esm ? "E" : (nt->is_terminal ? "T" : (nt->unlocked ? "*" : "?"));
                    snprintf(buf, sizeof(buf), "[%s] %.21s", tag, nt->unlocked ? nt->title : "UNDISCOVERED CLUE");
                    hud_text(40, ny, 1, !nt->unlocked ? dim : (sel ? 0xFFFFFFFFu : acc), buf);
                }

                if (ncnt > 0) {
                    const StoryNoteRam *sn = &s->story_notes[sel_n];
                    snprintf(buf, sizeof(buf), "%.30s", sn->unlocked ? sn->title : "LOCKED STORY NOTE");
                    hud_text(212, 54, 1, acc, buf);
                    snprintf(buf, sizeof(buf), "%s  ID:%08X",
                             sn->is_retail_esm ? "RETAIL ESM" : (sn->is_terminal ? "TERMINAL LOG" : "HOLOTAPE / NOTE"),
                             (unsigned)sn->form_id);
                    hud_text(212, 65, 1, dim, buf);
                    hud_rect(212, 76, 228, 1, dim);

                    const char *body = sn->unlocked ? sn->body
                                                    : "Explore Goodsprings, Primm, Nipton, Novac, The Tops, The Fort & DLC zones to uncover this story note.";
                    int blen = (int)strlen(body);
                    int bp = 0;
                    for (int ln = 0; ln < 8 && bp < blen; ln++) {
                        int take = blen - bp;
                        if (take > 42) {
                            take = 42;
                            int sp = take;
                            while (sp > 14 && body[bp + sp] != ' ') sp--;
                            if (sp > 14) take = sp;
                        }
                        char lbuf[48];
                        if (take > 44) take = 44;
                        memcpy(lbuf, body + bp, (size_t)take);
                        lbuf[take] = '\0';
                        hud_text(212, 82 + ln * 12, 1, sn->unlocked ? 0xFFFFFFFFu : dim, lbuf);
                        bp += take;
                        while (bp < blen && body[bp] == ' ') bp++;
                    }
                }
                hud_text(42, 188, 1, acc, "[UP/DN] READ NOTE/HOLOTAPE    [L/TRI] BACK TO QUESTS");
            }
        } else if (s->pipboy_tab == 3) {
            int mx0 = 42, my0 = 56, mw = 168, mh = 122;
            hud_rect(mx0, my0, mw, mh, 0xCC060805u);
            hud_frame(mx0, my0, mw, mh, dim);
            hud_text(mx0 + 6, my0 + 4, 1, acc, "MOJAVE WORLD MAP");
            for (int gx = 1; gx < 4; gx++) hud_rect(mx0 + (mw * gx) / 4, my0 + 14, 1, mh - 16, 0x3042B6FFu);
            for (int gy = 1; gy < 4; gy++) hud_rect(mx0 + 2, my0 + 14 + ((mh - 16) * gy) / 4, mw - 4, 1, 0x3042B6FFu);

            const int route_pts[10][2] = {
                {22, 62}, {22, 68}, {28, 84}, {44, 83}, {57, 76},
                {68, 66}, {67, 45}, {71, 35}, {58, 28}, {48, 19}
            };
            for (int r = 0; r < 9; r++) {
                int x1 = mx0 + 8 + (route_pts[r][0] * (mw - 16)) / 100;
                int y1 = my0 + 16 + (route_pts[r][1] * (mh - 24)) / 100;
                int x2 = mx0 + 8 + (route_pts[r + 1][0] * (mw - 16)) / 100;
                int y2 = my0 + 16 + (route_pts[r + 1][1] * (mh - 24)) / 100;
                for (int st = 0; st <= 10; st++) {
                    hud_rect(x1 + ((x2 - x1) * st) / 10, y1 + ((y2 - y1) * st) / 10, 2, 2, 0x8042B6FFu);
                }
            }
            int qhub = quest_target_hub(s);
            int qzone = quest_target_zone(s);
            for (int ci = 0; ci < s->travel_cell_count; ci++) {
                const FastTravelCell *tc = &s->travel_cells[ci];
                if (!tc->on_mojave) continue;
                int px = mx0 + 8 + ((int)tc->map_x * (mw - 16)) / 100;
                int py = my0 + 16 + ((int)tc->map_y * (mh - 24)) / 100;
                int is_q = (ci == qhub);
                int is_sel = (ci == s->pipboy_cursor);
                uint32_t mc = is_q ? 0xFFFFFFFFu : acc;
                hud_rect(px - 1, py - 1, 3, 3, mc);
                if (is_sel) hud_frame(px - 4, py - 4, 9, 9, 0xFFFFFFFFu);
                if (strstr(tc->name, "Goodsprings") && !strstr(tc->name, "Source")) hud_text(px + 3, py - 3, 1, mc, "GS");
                else if (strstr(tc->name, "Primm")) hud_text(px + 3, py - 3, 1, mc, "PRM");
                else if (strstr(tc->name, "Novac")) hud_text(px + 3, py - 3, 1, mc, "NOV");
                else if (strstr(tc->name, "Hoover")) hud_text(px - 12, py - 7, 1, mc, "DAM");
                else if (strstr(tc->name, "Strip")) hud_text(px + 3, py - 3, 1, mc, "NV");
                else if (strstr(tc->name, "Nellis")) hud_text(px + 3, py - 2, 1, mc, "AFB");
                else if (strstr(tc->name, "Jacobstown")) hud_text(px + 3, py - 2, 1, mc, "JT");
            }
            if (s->open_world_active) {
                int pmx = 50, pmy = 50;
                world_pos_to_map_uv(s->player_pos.x, s->player_pos.z, &pmx, &pmy);
                int px = mx0 + 8 + (pmx * (mw - 16)) / 100;
                int py = my0 + 16 + (pmy * (mh - 24)) / 100;
                hud_rect(px - 3, py - 3, 7, 7, 0xFFFFFFFFu);
                hud_rect(px - 1, py - 1, 3, 3, 0xFF4040FFu);
            }

            hud_text(218, 56, 1, acc, "FAST TRAVEL (OR WALK FREELY)");
            int start = (s->pipboy_cursor >= 7) ? (s->pipboy_cursor - 6) : 0;
            int shown = 0;
            for (int ci = start; ci < s->travel_cell_count && shown < 8; ci++, shown++) {
                int cy = 70 + shown * 13;
                int sel = (ci == s->pipboy_cursor);
                if (sel) hud_rect(216, cy - 2, 224, 11, (acc & 0x00FFFFFFu) | 0x45000000u);
                const char *tag = ((int)s->travel_cells[ci].zone_id == (int)s->current_zone) ? "[HERE]" :
                                  (((int)s->travel_cells[ci].zone_id == qzone) ? "[Q]" : "");
                snprintf(buf, sizeof(buf), "%c %-18.18s %s", sel ? '>' : ' ', s->travel_cells[ci].name, tag);
                hud_text(218, cy, 1, sel ? 0xFFFFFFFFu : acc, buf);
            }
            hud_text(44, 184, 1, acc, "[UP/DN] PICK   [R/ACT] FAST TRAVEL   [Q]=QUEST");
        } else {
            char astat[84];
            audio_get_status(astat, sizeof(astat));
            hud_text(44, 54, 1, acc, "PIP-BOY RADIO RECEIVER (6 STATIONS / ME HW)");
            const char *stations[6] = {
                "RADIO OFF (DYNAMIC BASE+5 DLC SCORE)",
                "RADIO NEW VEGAS (+ MR. NEW VEGAS DJ)",
                "MOJAVE MUSIC RADIO",
                "BLACK MOUNTAIN RADIO (+ TABITHA DJ)",
                "MYSTERIOUS BROADCAST (OWB JAZZ)",
                "SIERRA MADRE BROADCAST (DEAD MONEY)"
            };
            for (int si = 0; si < 6; si++) {
                int sy = 68 + si * 14;
                int on = (s->radio_station == si);
                int cnt = audio_get_station_track_count(si);
                if (on) hud_rect(40, sy - 2, 398, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
                snprintf(buf, sizeof(buf), "%c %-36.36s [%3d]", on ? '*' : ' ', stations[si], cnt);
                hud_text(44, sy, 1, on ? 0xFFFFFFFFu : acc, buf);
            }
            snprintf(buf, sizeof(buf), "NOW PLAYING: %.36s", audio_get_now_playing());
            hud_text(44, 156, 1, 0xFFFFFFFFu, buf);
            hud_text(44, 170, 1, acc, astat);
            hud_text(44, 186, 1, dim, "[UP/DN/R] STATION   [TRI] NEXT TRACK   (44K ME HW)");
        }

        /* Authentic RobCo Pip-Boy 3000 Bottom Hardware Tab Strip */
        const char *tabs[5] = { "STATS", "ITEMS", "DATA", "MAP", "RADIO" };
        for (int ti = 0; ti < 5; ti++) {
            int tx = 44 + ti * 80;
            int active = (s->pipboy_tab == ti);
            hud_rect(tx, 226, 68, 15, active ? ((acc & 0x00FFFFFFu) | 0x50000000u) : 0xFF100E0Cu);
            hud_frame(tx, 226, 68, 15, active ? acc : 0xFF3E3832u);
            hud_rect(tx + 4, 231, 4, 4, active ? acc : 0xFF302A24u); /* Indicator LED */
            hud_text(tx + 14, 231, 1, active ? 0xFFFFFFFFu : acc, tabs[ti]);
        }
    }

    /* 9. Clean FNV Pause, 4-Slot Save/Load Picker & Difficulty/Hardcore Menu */
    if (s->paused) {
        if (s->pause_submode == 1 || s->pause_submode == 2) {
            hud_rect(54, 48, 372, 168, 0xF20B0906u);
            hud_brackets(54, 48, 372, 168, 10, acc);
            hud_text(68, 58, 2, acc, s->pause_submode == 1 ? "SAVE GAME (4 SLOTS)" : "LOAD GAME (4 SLOTS)");
            hud_rect(66, 78, 348, 1, dim);

            for (int i = 0; i < SAVE_SLOT_COUNT; i++) {
                int sy = 88 + i * 24;
                int sel = (i == s->save_slot_cursor);
                const SaveSlotMeta *m = &s->save_metas[i];
                if (sel) hud_rect(64, sy - 3, 352, 20, (acc & 0x00FFFFFFu) | 0x45000000u);
                const char *sname = (i == 0) ? "AUTOSAVE" : (i == 1 ? "SLOT 1  " : (i == 2 ? "SLOT 2  " : "SLOT 3  "));
                if (m->occupied) {
                    int mins = (int)(m->playtime_sec / 60u);
                    snprintf(buf, sizeof(buf), "%c %s LVL%2d %4dC %.15s %02dM%s",
                             sel ? '>' : ' ', sname, (int)m->level, (int)m->caps,
                             m->cell, mins, m->hardcore ? " HC" : "");
                } else {
                    snprintf(buf, sizeof(buf), "%c %s  [ EMPTY SLOT ]", sel ? '>' : ' ', sname);
                }
                hud_text(68, sy + 2, 1, m->occupied ? (sel ? 0xFFFFFFFFu : acc) : (sel ? 0xFFFFFFFFu : 0xFF777777u), buf);
            }
            hud_text(68, 198, 1, acc, "[UP/DN] PICK SLOT   [R/ACT] CONFIRM   [L] BACK");
        } else {
            const char *gfx_s = (s->gfx_preset == 0) ? "LOW (56M)" :
                                ((s->gfx_preset == 2) ? "HIGH (115M)" :
                                ((s->gfx_preset == 3) ? "HORIZON (158M)" : "BALANCED (82M)"));
            const char *det_s = (s->cfg_detail_dist == 0) ? "SHORT" :
                                ((s->cfg_detail_dist == 2) ? "FAR" : "NORMAL");
            const char *diff_s = (s->player_stats.difficulty == 2) ? "VERY HARD" :
                                 (s->player_stats.difficulty == 1 ? "HARD" : "NORMAL");
            hud_rect(86, 8, 308, 256, 0xF00B0906u);
            hud_brackets(86, 8, 308, 256, 10, acc);
            hud_text(154, 14, 1, acc, "PAUSED  (FNV_PSP.CFG)");
            char opt2[48], opt6[48], opt7[48], opt8[48], opt9[48], opt10[48], opt11[48], opt12[48], opt13[48];
            snprintf(opt2,  sizeof(opt2),  "PIP-BOY LIGHT: %s", s->flashlight_on ? "ON" : "OFF");
            snprintf(opt6,  sizeof(opt6),  "GRAPHICS: %s", gfx_s);
            snprintf(opt7,  sizeof(opt7),  "DETAIL DIST: %s", det_s);
            snprintf(opt8,  sizeof(opt8),  "CAMERA FOV: %d DEG", (int)(s->cfg_fov + 0.5f));
            snprintf(opt9,  sizeof(opt9),  "WEATHER: %s", world_weather_name(s->weather));
            snprintf(opt10, sizeof(opt10), "PERF MONITOR: %s", s->perf_monitor ? "ON" : "OFF");
            snprintf(opt11, sizeof(opt11), "CPU CLOCK: %s", s->cfg_clock_222 ? "222 MHZ (TEST)" : "333 MHZ (MAX)");
            snprintf(opt12, sizeof(opt12), "DIFFICULTY: %s", diff_s);
            snprintf(opt13, sizeof(opt13), "HARDCORE MODE: %s", s->player_stats.hardcore ? "ON" : "OFF");
            const char *opts[15] = {
                "RESUME GAME", "WAIT (PASS TIME)", opt2, "COMPANION WHEEL",
                "SAVE GAME (4 SLOTS)", "LOAD GAME (4 SLOTS)",
                opt6, opt7, opt8, opt9, opt10, opt11, opt12, opt13, "SAVE & MAIN TITLE"
            };
            for (int i = 0; i < 15; i++) {
                int py = 28 + i * 15;
                int sel = (i == s->pause_cursor);
                if (sel) hud_rect(94, py - 2, 292, 12, (acc & 0x00FFFFFFu) | 0x45000000u);
                snprintf(buf, sizeof(buf), "%c %s", sel ? '>' : ' ', opts[i]);
                hud_text(100, py, 1, sel ? 0xFFFFFFFFu : acc, buf);
            }
        }
    }
}

#else /* Host build stubs so host unit tests exercise HUD/sprite fallback paths cleanly */

void ui_draw_sprite(int tex_slot, int x, int y, int w, int h, int u1, int v1, uint32_t tint_abgr) {
    (void)tex_slot; (void)x; (void)y; (void)w; (void)h; (void)u1; (void)v1; (void)tint_abgr;
}

void engine_ui_draw_hud(const EngineState *s) {
    if (!s) return;
    uint32_t acc = ui_theme_accent_color(s->cfg.hud_theme);
    int u1 = 0, v1 = 0;
    if (s->mode == MODE_TITLE && s->ui_sprites.title_bg.tex_slot >= 0) {
        ui_calc_sprite_uv(s->ui_sprites.title_bg.src_w, s->ui_sprites.title_bg.src_h,
                          s->ui_sprites.title_bg.tex_w, s->ui_sprites.title_bg.tex_h, &u1, &v1);
        ui_draw_sprite(s->ui_sprites.title_bg.tex_slot, 0, 0, 480, 272, u1, v1, 0xFFFFFFFFu);
    }
    if (s->pipboy_open && s->ui_sprites.pipboy_frame.tex_slot >= 0) {
        ui_calc_sprite_uv(s->ui_sprites.pipboy_frame.src_w, s->ui_sprites.pipboy_frame.src_h,
                          s->ui_sprites.pipboy_frame.tex_w, s->ui_sprites.pipboy_frame.tex_h, &u1, &v1);
        ui_draw_sprite(s->ui_sprites.pipboy_frame.tex_slot, 18, 18, 444, 232, u1, v1, acc);
    }
}

#endif /* TARGET_PSP */
