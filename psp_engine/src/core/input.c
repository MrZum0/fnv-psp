#include "engine_v2.h"

#include <math.h>
#include <string.h>

#ifdef TARGET_PSP
#include <pspctrl.h>
#endif

void input_poll_pad(EngineV2 *e, PadSnapshot *out) {
    if (!e || !out) return;
    memset(out, 0, sizeof(*out));
#ifdef TARGET_PSP
    SceCtrlData pad;
    sceCtrlPeekBufferPositive(&pad, 1);
    out->buttons = pad.Buttons;
    out->pressed = pad.Buttons & ~e->prev_buttons;
    e->prev_buttons = pad.Buttons;
    float lx = ((float)pad.Lx - 128.0f) / 128.0f;
    float ly = ((float)pad.Ly - 128.0f) / 128.0f;
    if (fabsf(lx) < 0.16f) lx = 0.0f;
    if (fabsf(ly) < 0.16f) ly = 0.0f;
    out->lx = lx;
    out->ly = ly;
#else
    (void)e;
#endif
}

/*
 * Strictly Third-Person Only PSP Control Mapper (3 Customizable Presets):
 *   Locked invariants across ALL presets:
 *     - R-Trigger = Fire
 *     - L-Trigger = V.A.T.S.
 *     - Analog Nub = Move
 *     - First-Person Mode = REMOVED (first_person_allowed == 0)
 *     - Aim Down Sights   = REMOVED (ads_allowed == 0)
 */
void input_map_frame(EngineV2 *e, const PadSnapshot *pad) {
    if (!e || !pad) return;
    InputActions *a = &e->actions;
    memset(a, 0, sizeof(*a));

    a->first_person_allowed = 0;
    a->ads_allowed = 0;

    a->move_x = pad->lx;
    a->move_z = -pad->ly;

    /* Locked triggers across all presets */
    a->fire         = (pad->buttons & PAD_BTN_RTRIGGER) ? 1 : 0;
    a->fire_pressed = (pad->pressed & PAD_BTN_RTRIGGER) ? 1 : 0;
    a->vats         = (pad->buttons & PAD_BTN_LTRIGGER) ? 1 : 0;
    a->vats_pressed = (pad->pressed & PAD_BTN_LTRIGGER) ? 1 : 0;

    /* Camera orbit & face actions per preset */
    if (e->cfg.control_preset == 1u) {
        /* Preset 1 (Shooter Face-Look): Face buttons orbit camera, D-Pad handles actions */
        if (pad->buttons & PAD_BTN_SQUARE)   a->cam_yaw -= 1.0f;
        if (pad->buttons & PAD_BTN_CIRCLE)   a->cam_yaw += 1.0f;
        if (pad->buttons & PAD_BTN_TRIANGLE) a->cam_pitch += 1.0f;
        if (pad->buttons & PAD_BTN_CROSS)    a->cam_pitch -= 1.0f;
        a->interact = (pad->pressed & PAD_BTN_UP)    ? 1 : 0;
        a->reload   = (pad->pressed & PAD_BTN_LEFT)  ? 1 : 0;
        a->jump     = (pad->pressed & PAD_BTN_RIGHT) ? 1 : 0;
        a->crouch   = (pad->pressed & PAD_BTN_DOWN)  ? 1 : 0;
    } else if (e->cfg.control_preset == 2u) {
        /* Preset 2 (Southpaw / Inverted Pitch): D-Pad look with inverted Y */
        if (pad->buttons & PAD_BTN_LEFT)  a->cam_yaw -= 1.0f;
        if (pad->buttons & PAD_BTN_RIGHT) a->cam_yaw += 1.0f;
        if (pad->buttons & PAD_BTN_UP)    a->cam_pitch -= 1.0f;
        if (pad->buttons & PAD_BTN_DOWN)  a->cam_pitch += 1.0f;
        a->interact = (pad->pressed & PAD_BTN_CROSS)    ? 1 : 0;
        a->reload   = (pad->pressed & PAD_BTN_SQUARE)   ? 1 : 0;
        a->jump     = (pad->pressed & PAD_BTN_TRIANGLE) ? 1 : 0;
        a->crouch   = (pad->pressed & PAD_BTN_CIRCLE)   ? 1 : 0;
    } else {
        /* Preset 0 (Mojave Classic — Default): D-Pad orbits camera, Cross=Act, Square=Reload, Tri=Jump, Circle=Crouch */
        if (pad->buttons & PAD_BTN_LEFT)  a->cam_yaw -= 1.0f;
        if (pad->buttons & PAD_BTN_RIGHT) a->cam_yaw += 1.0f;
        if (pad->buttons & PAD_BTN_UP)    a->cam_pitch += 1.0f;
        if (pad->buttons & PAD_BTN_DOWN)  a->cam_pitch -= 1.0f;
        a->interact = (pad->pressed & PAD_BTN_CROSS)    ? 1 : 0;
        a->reload   = (pad->pressed & PAD_BTN_SQUARE)   ? 1 : 0;
        a->jump     = (pad->pressed & PAD_BTN_TRIANGLE) ? 1 : 0;
        a->crouch   = (pad->pressed & PAD_BTN_CIRCLE)   ? 1 : 0;
    }

    int lr_held = ((pad->buttons & PAD_BTN_LTRIGGER) && (pad->buttons & PAD_BTN_RTRIGGER)) ? 1 : 0;
    a->perf_toggle = (lr_held && (pad->pressed & PAD_BTN_SELECT)) ? 1 : 0;
    a->wait_btn    = (!lr_held && (pad->buttons & PAD_BTN_LTRIGGER) && (pad->pressed & PAD_BTN_SELECT)) ? 1 : 0;
    a->pipboy      = (!lr_held && !(pad->buttons & PAD_BTN_LTRIGGER) && (pad->pressed & PAD_BTN_SELECT)) ? 1 : 0;
    a->pause       = (pad->pressed & PAD_BTN_START) ? 1 : 0;
}
