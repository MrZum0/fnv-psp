#include "engine_v2.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>

extern int  audio_me_play_mp3_file(const char *path, int loop);
extern void audio_me_set_ducking(int duck);

#define MAX_MUSIC_TRACKS 64u
static char     g_tracks[MAX_MUSIC_TRACKS][128];
static uint32_t g_track_cnt = 0u;
static int      g_tracks_scanned = 0;

static void scan_music_tracks(const EngineV2 *e) {
    if (g_tracks_scanned || !e) return;
    g_tracks_scanned = 1;
    g_track_cnt = 0u;
    char dir[320];
    snprintf(dir, sizeof(dir), "%.255s/data/music", e->vfs.base_dir[0] ? e->vfs.base_dir : ".");
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && g_track_cnt < MAX_MUSIC_TRACKS) {
        if (ent->d_name[0] == '.') continue;
        if (!strstr(ent->d_name, ".mp3") && !strstr(ent->d_name, ".MP3")) continue;
        snprintf(g_tracks[g_track_cnt++], sizeof(g_tracks[0]), "%.127s", ent->d_name);
    }
    closedir(d);
}

static uint8_t resolve_context_score(const EngineV2 *e) {
    if (e->mode == MODE_TITLE)  return SCORE_TITLE;
    if (e->mode == MODE_ENDING) return SCORE_ENDING;
    for (uint32_t i = 0; i < e->actor_count; i++) {
        if (e->actors[i].active && !e->actors[i].dead && e->actors[i].hostile) return SCORE_COMBAT;
    }
    if (e->cell_hdr.flags & FNV2_CELL_INTERIOR) return SCORE_INTERIOR;
    return SCORE_MOJAVE;
}

static void start_station_track(EngineV2 *e, uint32_t idx) {
    static const char *const kRnvTitles[4] = { "BIG IRON", "BLUE MOON", "JINGLE JANGLE JINGLE", "AIN'T THAT A KICK IN THE HEAD" };
    static const char *const kMmrTitles[4] = { "JOHNNY GUITAR", "HEARTACHES BY THE NUMBER", "LONE STAR", "STARS OF THE MIDNIGHT RANGES" };
    static const char *const kScoreTitles[SCORE_COUNT] = {
        "MAIN THEME", "MOJAVE WASTELAND", "INTERIOR AMBIENT", "COMBAT DRUMS",
        "SIERRA MADRE", "ZION CANYON", "BIG MOUNTAIN", "THE DIVIDE", "WAR NEVER CHANGES"
    };

    scan_music_tracks(e);
    if (e->radio_station == RADIO_NEW_VEGAS) {
        snprintf(e->cur_radio_track, sizeof(e->cur_radio_track), "%s", kRnvTitles[idx % 4u]);
    } else if (e->radio_station == RADIO_MOJAVE_MUSIC) {
        snprintf(e->cur_radio_track, sizeof(e->cur_radio_track), "%s", kMmrTitles[idx % 4u]);
    } else if (e->radio_station == RADIO_BLACK_MTN) {
        snprintf(e->cur_radio_track, sizeof(e->cur_radio_track), "BLACK MOUNTAIN BROADCAST");
    } else if (e->radio_station == RADIO_MYSTERIOUS) {
        snprintf(e->cur_radio_track, sizeof(e->cur_radio_track), "BEGIN AGAIN JAZZ (BIG MT)");
    } else if (e->radio_station == RADIO_SIERRA_MADRE) {
        snprintf(e->cur_radio_track, sizeof(e->cur_radio_track), "VERA KEYES - BEGIN AGAIN");
    } else {
        uint8_t sc = e->music_score < SCORE_COUNT ? e->music_score : 0u;
        snprintf(e->cur_radio_track, sizeof(e->cur_radio_track), "%s", kScoreTitles[sc]);
    }

    if (g_track_cnt > 0u) {
        char full[384];
        uint32_t ti = (idx + (uint32_t)e->radio_station * 3u) % g_track_cnt;
        snprintf(full, sizeof(full), "%.240s/data/music/%.120s",
                 e->vfs.base_dir[0] ? e->vfs.base_dir : ".", g_tracks[ti]);
        audio_me_play_mp3_file(full, 1);
    }
}

void audio_set_radio_station(EngineV2 *e, uint8_t station) {
    if (!e || station >= RADIO_COUNT) return;
    e->radio_station = station;
    e->radio_dj_counter = 0u;
    e->radio_track_timer = 0.0f;
    switch (station) {
        case RADIO_NEW_VEGAS:    snprintf(e->audio_status, sizeof(e->audio_status), "RNV: MR. NEW VEGAS"); break;
        case RADIO_MOJAVE_MUSIC: snprintf(e->audio_status, sizeof(e->audio_status), "MMR: MOJAVE MUSIC"); break;
        case RADIO_BLACK_MTN:    snprintf(e->audio_status, sizeof(e->audio_status), "BMR: TABITHA"); break;
        case RADIO_MYSTERIOUS:   snprintf(e->audio_status, sizeof(e->audio_status), "OWB: MYSTERIOUS"); break;
        case RADIO_SIERRA_MADRE: snprintf(e->audio_status, sizeof(e->audio_status), "DM: SIERRA MADRE"); break;
        default:
            e->music_score = resolve_context_score(e);
            snprintf(e->audio_status, sizeof(e->audio_status), "SCORE:%u (ME HW)", (unsigned)e->music_score);
            break;
    }
    start_station_track(e, 0u);
}

void audio_step(EngineV2 *e, float dt) {
    if (!e) return;
    static float s_duck_timer = 0.0f;
    if (e->voice_ducking) {
        s_duck_timer += dt;
        if (s_duck_timer > 3.5f) {
            e->voice_ducking = 0;
            s_duck_timer = 0.0f;
            audio_me_set_ducking(0);
        }
    }
    if (e->radio_station == RADIO_OFF) {
        uint8_t want = resolve_context_score(e);
        if (want != e->music_score) {
            e->music_score = want;
            snprintf(e->audio_status, sizeof(e->audio_status), "SCORE:%u (ME HW)", (unsigned)want);
            start_station_track(e, (uint32_t)want);
        }
    } else {
        e->radio_track_timer += dt;
        if (e->radio_track_timer >= 90.0f) {
            e->radio_track_timer = 0.0f;
            e->radio_dj_counter++;
            /* Interleave Mr. New Vegas (vt=40) or Tabitha (vt=41) DJ interstitials every 2nd song! */
            if ((e->radio_station == RADIO_NEW_VEGAS || e->radio_station == RADIO_BLACK_MTN) &&
                (e->radio_dj_counter & 1u)) {
                uint8_t dj_vt = (e->radio_station == RADIO_NEW_VEGAS) ? 40u : 41u;
                (void)audio_play_voice_formid(e, 0u, dj_vt);
            }
            start_station_track(e, e->radio_dj_counter);
        }
    }
}
