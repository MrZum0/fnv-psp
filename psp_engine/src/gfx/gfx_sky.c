#include "gfx/gfx_internal.h"
#include "gfx/psp_vfpu.h"

#ifdef TARGET_PSP
#include <pspgu.h>
#include <pspgum.h>
#endif

/* 24-Hour Mojave Sky Gradient, Weather Atmosphere & Iconic Sunset Title Backdrop */
void gfx_sky_draw(const EngineV2 *e) {
    if (!e) return;
    if ((e->cell_hdr.flags & FNV2_CELL_INTERIOR) && e->mode != MODE_TITLE) return;

    float h = e->time_of_day;
    uint32_t top_col = 0xFFC29058u; /* Warm Mojave daytime sky */
    uint32_t hor_col = 0xFF8AB4D8u;
    if (e->mode == MODE_TITLE || (h >= 17.5f && h <= 20.5f) || (h >= 5.0f && h <= 7.5f)) {
        top_col = 0xFF423678u; /* Iconic Mojave crimson-amber sunset */
        hor_col = 0xFF3E84E4u;
    } else if (h < 5.0f || h > 20.5f) {
        top_col = 0xFF281610u; /* Starlit Mojave night */
        hor_col = 0xFF442A20u;
    }
    if (e->weather_kind == WEATHER_DUST) hor_col = 0xFF5690C8u;
    else if (e->weather_kind == WEATHER_ASH) { top_col = 0xFF2A1E3Cu; hor_col = 0xFF423C68u; }

#ifdef TARGET_PSP
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_TEXTURE_2D);
    gfx_rect(0, 0, SCR_WIDTH, 136, top_col);
    gfx_rect(0, 136, SCR_WIDTH, 136, hor_col);
    /* Weather dust/rain streaks */
    if (e->weather_kind != WEATHER_CLEAR && e->mode == MODE_PLAY) {
        uint32_t pcol = (e->weather_kind == WEATHER_RAIN) ? 0x60E8D4B8u : 0x4878A8D8u;
        for (int i = 0; i < 20; i++) {
            int px = (int)((e->frame_count * 7u + (uint32_t)i * 61u) % (uint32_t)SCR_WIDTH);
            int py = (int)((e->frame_count * 11u + (uint32_t)i * 37u) % (uint32_t)SCR_HEIGHT);
            gfx_rect(px, py, (e->weather_kind == WEATHER_RAIN) ? 1 : 3, 6, pcol);
        }
    }
    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_FOG);
#else
    (void)top_col; (void)hor_col;
#endif
}
