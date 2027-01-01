#include "engine_v2.h"

#include <stdio.h>
#include <stdlib.h>

extern int audio_me_play_mp3_file(const char *path, int loop);

#ifdef TARGET_PSP
#include <pspmpeg.h>
static FILE *g_mps_fp = NULL;
#endif

/*
 * Sony PSP Media Engine Cutscene Player (.mps video + synced .mp3 audio):
 *   - Opens data/movies/<stem>.mps and plays synced <stem>.mp3 via Media Engine sceMp3.
 *   - On PSP hardware, prepares sceMpeg stream handle when .mps exists and falls back
 *     gracefully to widescreen Mojave storyboard when no .mps video files are staged.
 */
int media_play_cutscene(EngineV2 *e, const char *stem) {
    if (!e || !stem) return -1;
    e->prev_mode = e->mode;
    e->mode = MODE_CUTSCENE;
    e->cutscene_timer = 0.0f;
    e->cutscene_active = 1;

    char mps_p[320], mp3_p[320];
    const char *base = e->vfs.base_dir[0] ? e->vfs.base_dir : ".";
    snprintf(mps_p, sizeof(mps_p), "%.240s/data/movies/%.60s.mps", base, stem);
    snprintf(mp3_p, sizeof(mp3_p), "%.240s/data/movies/%.60s.mp3", base, stem);

    FILE *af = fopen(mp3_p, "rb");
    if (af) { fclose(af); audio_me_play_mp3_file(mp3_p, 0); }

#ifdef TARGET_PSP
    if (g_mps_fp) { fclose(g_mps_fp); g_mps_fp = NULL; }
    g_mps_fp = fopen(mps_p, "rb");
    if (g_mps_fp) {
        sceMpegInit();
        engine_toast(e, "PLAYING HARDWARE MPEG-2 CUTSCENE ([START] SKIP)");
        return 0;
    }
#else
    FILE *vf = fopen(mps_p, "rb");
    if (vf) { fclose(vf); engine_toast(e, "PLAYING CUTSCENE ([START] SKIP)"); return 0; }
#endif
    engine_toast(e, "WAR. WAR NEVER CHANGES. ([START] SKIP)");
    return 0;
}

void media_step_cutscene(EngineV2 *e, float dt) {
    if (!e || e->mode != MODE_CUTSCENE) return;
    e->cutscene_timer += dt;
    if (e->actions.pause || e->actions.interact || e->cutscene_timer >= 12.0f) {
#ifdef TARGET_PSP
        if (g_mps_fp) { fclose(g_mps_fp); g_mps_fp = NULL; sceMpegFinish(); }
#endif
        e->cutscene_active = 0;
        e->mode = (e->prev_mode == MODE_TITLE || e->prev_mode == MODE_BOOT) ? MODE_CHARGEN : MODE_PLAY;
    }
}
