#ifndef FNV2_GFX_INTERNAL_H
#define FNV2_GFX_INTERNAL_H

#include "engine_v2.h"
#include <stdint.h>

#define SCR_WIDTH     480
#define SCR_HEIGHT    272
#define BUF_WIDTH     512
#define VRAM_FB_Z_END (BUF_WIDTH * SCR_HEIGHT * 6u)

typedef struct GfxDrawAudit {
    uint32_t bound_tex_id;
    uint8_t  alpha_mode;
    uint8_t  alpha_threshold;
    uint8_t  double_sided;
    uint8_t  skinned;
    uint8_t  panm_used;
    uint8_t  pad[3];
    uint32_t draw_calls;
} GfxDrawAudit;

typedef struct GfxHudAudit {
    int self_test_watermark_drawn;
    int boot_console_frames;
    int hud_frames;
    int pipboy_frames;
    int text_draw_calls;
    int text_glyph_pixels;
    int pipboy_active_quests_shown;
    int pipboy_unlocked_notes_shown;
} GfxHudAudit;

/* Shared 2D HUD / Font primitives (`gfx_device.c`) */
uint32_t gfx_theme_accent(uint8_t theme);
int      gfx_glyph_has_pixels(char ch);
void     gfx_rect(int x, int y, int w, int h, uint32_t abgr);
void     gfx_frame(int x, int y, int w, int h, uint32_t abgr);
void     gfx_text(int x, int y, int scale, uint32_t abgr, const char *str);
void     gfx_text_shadow(int x, int y, int scale, uint32_t abgr, const char *str);
void     gfx_hud_clamp_rect(int *x, int *y, int *w, int *h);

/* Texture pool internal API (`gfx_texpool.c`) */
int      gfx_texpool_upload(const Fnv2TexHeader *hdr, const uint8_t *payload, int pinned);
void     gfx_texpool_bind(int slot, uint8_t alpha_mode, uint8_t alpha_thresh, uint8_t double_sided);

/* Audit state for deterministic host unit verification */
GfxDrawAudit       *gfx_draw_audit_mut(void);
const GfxDrawAudit *gfx_get_last_draw_audit(void);
GfxHudAudit        *gfx_hud_audit_mut(void);
const GfxHudAudit  *gfx_get_last_hud_audit(void);

#endif /* FNV2_GFX_INTERNAL_H */
