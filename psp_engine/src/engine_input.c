#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifdef TARGET_PSP
#include <pspctrl.h>
static unsigned int g_prev_buttons = 0;
#endif

void engine_input_poll_defaults(ControlConfig *cfg) {
    cfg->preset = FNVPSP_CTRL_PEACE_WALKER;
    cfg->hud_theme = FNVPSP_THEME_AMBER;
    cfg->third_person_only = 1;
    cfg->ads_enabled = 0;
    cfg->aim_assist = 65;
    cfg->camera_sens = 1.0f;
    cfg->invert_y = 0;
    cfg->target_fps = 30;
}

void engine_input_load_config(ControlConfig *cfg, const char *cfg_path) {
    FILE *f = fopen(cfg_path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line;
        char *v = eq + 1;
        size_t vl = strlen(v);
        while (vl > 0 && (v[vl - 1] == '\n' || v[vl - 1] == '\r')) v[--vl] = '\0';

        if (strcmp(k, "preset") == 0) {
            if (strcmp(v, "resistance_retribution") == 0) cfg->preset = FNVPSP_CTRL_RESISTANCE;
            else if (strcmp(v, "classic_tps") == 0) cfg->preset = FNVPSP_CTRL_CLASSIC_TPS;
            else cfg->preset = FNVPSP_CTRL_PEACE_WALKER;
        } else if (strcmp(k, "hud_theme") == 0) {
            if (strcmp(v, "vault_green") == 0) cfg->hud_theme = FNVPSP_THEME_GREEN;
            else if (strcmp(v, "high_contrast_white") == 0) cfg->hud_theme = FNVPSP_THEME_WHITE;
            else cfg->hud_theme = FNVPSP_THEME_AMBER;
        } else if (strcmp(k, "aim_assist") == 0) {
            cfg->aim_assist = atoi(v);
        } else if (strcmp(k, "camera_sensitivity") == 0) {
            cfg->camera_sens = (float)atof(v);
            if (cfg->camera_sens < 0.3f) cfg->camera_sens = 0.3f;
            if (cfg->camera_sens > 3.0f) cfg->camera_sens = 3.0f;
        } else if (strcmp(k, "invert_y") == 0) {
            cfg->invert_y = atoi(v) ? 1 : 0;
        }
    }
    fclose(f);
    /* Hard invariants: strictly third-person only, ADS disabled */
    cfg->third_person_only = 1;
    cfg->ads_enabled = 0;
}

#ifdef TARGET_PSP
static float norm_nub(unsigned char raw) {
    float v = ((float)raw - 128.0f) / 127.0f;
    if (fabsf(v) < 0.18f) return 0.0f;
    return v;
}

void engine_input_read_psp(const ControlConfig *cfg, InputState *out) {
    memset(out, 0, sizeof(*out));
    SceCtrlData pad;
    sceCtrlPeekBufferPositive(&pad, 1);

    unsigned int b = pad.Buttons;
    unsigned int pressed = b & ~g_prev_buttons;
    g_prev_buttons = b;

    /* Analog nub = Move */
    out->move_x = norm_nub(pad.Lx);
    out->move_y = -norm_nub(pad.Ly);

    /* Hardwired requested PSP triggers: R = FIRE, L = VATS (no ADS!) */
    out->fire_held = (b & PSP_CTRL_RTRIGGER) ? 1 : 0;
    out->fire_pressed = (pressed & PSP_CTRL_RTRIGGER) ? 1 : 0;
    out->vats_pressed = (pressed & PSP_CTRL_LTRIGGER) ? 1 : 0;

    out->pipboy_pressed = (pressed & PSP_CTRL_SELECT) ? 1 : 0;
    out->pause_pressed = (pressed & PSP_CTRL_START) ? 1 : 0;
    /* ReSA-PSP-DX style Performance Monitor shortcut: hold L + R and press SELECT */
    if ((b & PSP_CTRL_LTRIGGER) && (b & PSP_CTRL_RTRIGGER) && (pressed & PSP_CTRL_SELECT)) {
        out->perf_toggle_pressed = 1;
        out->pipboy_pressed = 0;
    }

    float turn_spd = 0.055f * cfg->camera_sens;
    float pitch_sign = cfg->invert_y ? -1.0f : 1.0f;

    /* V.A.T.S. navigation works consistently across all presets */
    out->part_prev   = (pressed & PSP_CTRL_UP) ? 1 : 0;
    out->part_next   = (pressed & PSP_CTRL_DOWN) ? 1 : 0;
    out->target_prev = (pressed & PSP_CTRL_LEFT) ? 1 : 0;
    out->target_next = (pressed & PSP_CTRL_RIGHT) ? 1 : 0;

    if (cfg->preset == FNVPSP_CTRL_PEACE_WALKER) {
        /* Peace Walker / Syphon Filter style: face buttons control camera */
        if (b & PSP_CTRL_SQUARE)   out->cam_yaw_delta -= turn_spd;
        if (b & PSP_CTRL_CIRCLE)   out->cam_yaw_delta += turn_spd;
        if (b & PSP_CTRL_TRIANGLE) out->cam_pitch_delta -= turn_spd * 0.55f * pitch_sign;
        if (b & PSP_CTRL_CROSS)    out->cam_pitch_delta += turn_spd * 0.55f * pitch_sign;
        if (pressed & PSP_CTRL_UP)    out->stimpak_pressed = 1;
        if (pressed & PSP_CTRL_LEFT)  out->reload_pressed = 1;
        if (pressed & PSP_CTRL_DOWN)  out->crouch_toggled = 1;
        if (pressed & PSP_CTRL_RIGHT) out->interact_pressed = 1;
    } else if (cfg->preset == FNVPSP_CTRL_RESISTANCE) {
        if (b & PSP_CTRL_LEFT)  out->cam_yaw_delta -= turn_spd;
        if (b & PSP_CTRL_RIGHT) out->cam_yaw_delta += turn_spd;
        if (pressed & PSP_CTRL_UP)       out->stimpak_pressed = 1;
        if (pressed & PSP_CTRL_SQUARE)   out->reload_pressed = 1;
        if (pressed & PSP_CTRL_CROSS)    out->interact_pressed = 1;
        if (pressed & PSP_CTRL_TRIANGLE) out->swap_weapon_pressed = 1;
        if (pressed & PSP_CTRL_CIRCLE)   out->jump_pressed = 1;
    } else {
        /* Classic TPS: D-Pad orbits camera */
        if (b & PSP_CTRL_LEFT)  out->cam_yaw_delta -= turn_spd;
        if (b & PSP_CTRL_RIGHT) out->cam_yaw_delta += turn_spd;
        if (b & PSP_CTRL_UP)    out->cam_pitch_delta -= turn_spd * 0.55f * pitch_sign;
        if (b & PSP_CTRL_DOWN)  out->cam_pitch_delta += turn_spd * 0.55f * pitch_sign;
        if (pressed & PSP_CTRL_SQUARE)   out->reload_pressed = 1;
        if (pressed & PSP_CTRL_CIRCLE)   out->crouch_toggled = 1;
        if (pressed & PSP_CTRL_TRIANGLE) out->swap_weapon_pressed = 1;
        if (pressed & PSP_CTRL_CROSS)    { out->interact_pressed = 1; out->jump_pressed = 1; }
    }
}
#endif
