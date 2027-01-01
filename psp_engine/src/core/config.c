#include "engine_v2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void config_defaults(EngineCfg *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->fog_near = 30.0f;
    cfg->fog_far = 86.0f;
    cfg->fov = 65.0f;
    cfg->preset = 1u;
    cfg->hud_theme = 0u;
    cfg->control_preset = 0u;
    cfg->cpu_222 = 0u;
    cfg->edram_4mb_prx = 0u; /* CFW-safe default OFF */
    cfg->me_mist = 0u;
    cfg->radio_vol = 85u;
    cfg->voice_vol = 100u;
    cfg->sfx_vol = 90u;
    cfg->music_vol = 70u;
}

int config_load(EngineCfg *cfg, const char *path) {
    if (!cfg || !path) return -1;
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    char line[128];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line;
        const char *v = eq + 1;
        if (strcmp(k, "fog_near") == 0)       cfg->fog_near = (float)atof(v);
        else if (strcmp(k, "fog_far") == 0)   cfg->fog_far  = (float)atof(v);
        else if (strcmp(k, "fov") == 0)       cfg->fov      = (float)atof(v);
        else if (strcmp(k, "preset") == 0)    cfg->preset   = (uint8_t)atoi(v);
        else if (strcmp(k, "hud_theme") == 0) cfg->hud_theme = (uint8_t)(atoi(v) & 3);
        else if (strcmp(k, "control_preset") == 0) cfg->control_preset = (uint8_t)(atoi(v) % 3);
        else if (strcmp(k, "cpu_222") == 0)   cfg->cpu_222  = (uint8_t)(atoi(v) != 0);
        else if (strcmp(k, "edram_4mb_prx") == 0) cfg->edram_4mb_prx = (uint8_t)(atoi(v) != 0);
        else if (strcmp(k, "me_mist") == 0)   cfg->me_mist  = (uint8_t)(atoi(v) != 0);
        else if (strcmp(k, "radio_vol") == 0) cfg->radio_vol = (uint8_t)atoi(v);
        else if (strcmp(k, "voice_vol") == 0) cfg->voice_vol = (uint8_t)atoi(v);
        else if (strcmp(k, "sfx_vol") == 0)   cfg->sfx_vol   = (uint8_t)atoi(v);
        else if (strcmp(k, "music_vol") == 0) cfg->music_vol = (uint8_t)atoi(v);
    }
    fclose(fp);
    if (cfg->fog_near < 12.0f) cfg->fog_near = 12.0f;
    if (cfg->fog_far < cfg->fog_near + 16.0f) cfg->fog_far = cfg->fog_near + 16.0f;
    if (cfg->fov < 50.0f || cfg->fov > 85.0f) cfg->fov = 65.0f;
    return 0;
}

int config_save(const EngineCfg *cfg, const char *path) {
    if (!cfg || !path) return -1;
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    fprintf(fp,
            "# Fallout: New Vegas PSP v2 Runtime Configuration\n"
            "fog_near=%d\nfog_far=%d\nfov=%d\npreset=%u\nhud_theme=%u\n"
            "control_preset=%u\ncpu_222=%u\nedram_4mb_prx=%u\nme_mist=%u\n"
            "radio_vol=%u\nvoice_vol=%u\nsfx_vol=%u\nmusic_vol=%u\n",
            (int)(cfg->fog_near + 0.5f), (int)(cfg->fog_far + 0.5f), (int)(cfg->fov + 0.5f),
            (unsigned)cfg->preset, (unsigned)cfg->hud_theme, (unsigned)cfg->control_preset,
            (unsigned)cfg->cpu_222, (unsigned)cfg->edram_4mb_prx, (unsigned)cfg->me_mist,
            (unsigned)cfg->radio_vol, (unsigned)cfg->voice_vol,
            (unsigned)cfg->sfx_vol, (unsigned)cfg->music_vol);
    fclose(fp);
    return 0;
}

void engine_toast(EngineV2 *e, const char *msg) {
    if (!e || !msg) return;
    snprintf(e->toast_msg, sizeof(e->toast_msg), "%.79s", msg);
    e->toast_timer = 3.2f;
}
