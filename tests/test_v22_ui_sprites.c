#define _POSIX_C_SOURCE 200809L
#include "../psp_engine/src/engine_types.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_test_ui_ptex(const char *path, uint16_t src_w, uint16_t src_h,
                               uint16_t tex_w, uint16_t tex_h) {
    FnvPspTexHeader th;
    memset(&th, 0, sizeof(th));
    th.magic = FNVPSP_MAGIC_PTEX;
    th.version = FNVPSP_FMT_VERSION;
    th.width = tex_w;
    th.height = tex_h;
    th.src_width = src_w;
    th.src_height = src_h;
    th.format = FNVPSP_PSM_T8;
    th.swizzled = 1;
    th.mip_levels = 1;
    th.flags = FNVPSP_PTEX_FLAG_SWIZZLED | FNVPSP_PTEX_FLAG_HAS_CLUT | FNVPSP_PTEX_FLAG_UI_SPRITE;
    th.data_size = 1024u + (uint32_t)tex_w * (uint32_t)tex_h;
    uint8_t *buf = (uint8_t *)calloc(1, th.data_size);
    assert(buf != NULL);
    /* Non-zero CLUT entry 1 */
    buf[4] = 0xFF; buf[5] = 0xB6; buf[6] = 0x42; buf[7] = 0xFF;
    buf[1024] = 1;
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(&th, 1, sizeof(th), fp) == sizeof(th));
    assert(fwrite(buf, 1, th.data_size, fp) == th.data_size);
    fclose(fp);
    free(buf);
}

int main(void) {
    /* 1. Exact non-POT texel sub-rect UV calculation (NEVER stretches black padding!) */
    int u1 = 0, v1 = 0;
    ui_calc_sprite_uv(480, 272, 512, 512, &u1, &v1);
    assert(u1 == 480 && v1 == 272);

    /* Clamping when src exceeds tex or is 0 */
    ui_calc_sprite_uv(0, 0, 256, 128, &u1, &v1);
    assert(u1 == 256 && v1 == 128);
    ui_calc_sprite_uv(640, 400, 512, 256, &u1, &v1);
    assert(u1 == 512 && v1 == 256);

    /* 2. HUD theme accent color mapping (Amber / Green / White) */
    assert(ui_theme_accent_color(FNVPSP_THEME_AMBER) == 0xFF42B6FFu);
    assert(ui_theme_accent_color(FNVPSP_THEME_GREEN) == 0xFF78FF4Au);
    assert(ui_theme_accent_color(FNVPSP_THEME_WHITE) == 0xFFFAF7F5u);

    /* 3. Empty data directory -> all UI sprite slots stay -1 and HUD draw succeeds cleanly */
    assert(system("rm -rf /tmp/fnv22_ui_empty /tmp/fnv22_ui_full && "
                  "mkdir -p /tmp/fnv22_ui_empty "
                  "/tmp/fnv22_ui_full/textures/interface/main "
                  "/tmp/fnv22_ui_full/textures/interface/loading "
                  "/tmp/fnv22_ui_full/textures/interface/pipboy3000 "
                  "/tmp/fnv22_ui_full/textures/interface/hud "
                  "/tmp/fnv22_ui_full/textures/interface/lockpicking "
                  "/tmp/fnv22_ui_full/textures/interface/terminal") == 0);

    EngineState s_empty;
    engine_init_defaults(&s_empty);
    snprintf(s_empty.data_dir, sizeof(s_empty.data_dir), "/tmp/fnv22_ui_empty");
    assets_load_ui_sprites(&s_empty);
    assert(s_empty.ui_sprites.title_bg.tex_slot == -1);
    assert(s_empty.ui_sprites.title_logo.tex_slot == -1);
    assert(s_empty.ui_sprites.pipboy_frame.tex_slot == -1);
    assert(s_empty.ui_sprites.vaultboy_limbs.tex_slot == -1);
    assert(s_empty.ui_sprites.hud_frame.tex_slot == -1);
    assert(s_empty.ui_sprites.loading_count == 0);
    /* Clean vector fallback draw with zero crash */
    engine_ui_draw_hud(&s_empty);
    s_empty.mode = MODE_PLAY;
    s_empty.pipboy_open = 1;
    engine_ui_draw_hud(&s_empty);
    engine_free_assets(&s_empty);

    /* 4. Populated retail interface fixture -> loads & populates non-POT metadata for all slots */
    write_test_ui_ptex("/tmp/fnv22_ui_full/textures/interface/main/main_background.ptex", 480, 272, 512, 512);
    write_test_ui_ptex("/tmp/fnv22_ui_full/textures/interface/main/main_title.ptex", 240, 80, 256, 128);
    write_test_ui_ptex("/tmp/fnv22_ui_full/textures/interface/loading/loading_screen01.ptex", 480, 272, 512, 512);
    write_test_ui_ptex("/tmp/fnv22_ui_full/textures/interface/pipboy3000/pipboy_bezel.ptex", 444, 232, 512, 256);
    write_test_ui_ptex("/tmp/fnv22_ui_full/textures/interface/pipboy3000/pipboy_cnd_vaultboy.ptex", 64, 96, 64, 128);
    write_test_ui_ptex("/tmp/fnv22_ui_full/textures/interface/hud/hud_main.ptex", 128, 64, 128, 64);
    write_test_ui_ptex("/tmp/fnv22_ui_full/textures/interface/hud/crosshair.ptex", 32, 32, 32, 32);
    write_test_ui_ptex("/tmp/fnv22_ui_full/textures/interface/lockpicking/lockpick_dial.ptex", 96, 96, 128, 128);
    write_test_ui_ptex("/tmp/fnv22_ui_full/textures/interface/terminal/terminal_frame.ptex", 436, 228, 512, 256);

    EngineState s_full;
    engine_init_defaults(&s_full);
    snprintf(s_full.data_dir, sizeof(s_full.data_dir), "/tmp/fnv22_ui_full");
    assets_load_ui_sprites(&s_full);
    assert(s_full.ui_sprites.title_bg.tex_slot >= 0);
    assert(s_full.ui_sprites.title_bg.src_w == 480 && s_full.ui_sprites.title_bg.src_h == 272);
    assert(s_full.ui_sprites.title_bg.tex_w == 512 && s_full.ui_sprites.title_bg.tex_h == 512);
    assert(s_full.ui_sprites.title_logo.tex_slot >= 0);
    assert(s_full.ui_sprites.loading_count >= 1);
    assert(s_full.ui_sprites.loading[0].tex_slot >= 0);
    assert(s_full.ui_sprites.pipboy_frame.tex_slot >= 0);
    assert(s_full.ui_sprites.vaultboy_limbs.tex_slot >= 0);
    assert(s_full.ui_sprites.hud_frame.tex_slot >= 0);
    assert(s_full.ui_sprites.crosshair.tex_slot >= 0);
    assert(s_full.ui_sprites.lockpick_dial.tex_slot >= 0);
    assert(s_full.ui_sprites.terminal_frame.tex_slot >= 0);

    ui_calc_sprite_uv(s_full.ui_sprites.title_bg.src_w, s_full.ui_sprites.title_bg.src_h,
                      s_full.ui_sprites.title_bg.tex_w, s_full.ui_sprites.title_bg.tex_h, &u1, &v1);
    assert(u1 == 480 && v1 == 272);

    /* Smoke-test drawing with loaded UI sprite bank */
    engine_ui_draw_hud(&s_full);
    s_full.mode = MODE_PLAY;
    engine_ui_draw_hud(&s_full);
    engine_free_assets(&s_full);

    printf("ALL V22 RETAIL UI SPRITE TESTS PASSED\n");
    return 0;
}
