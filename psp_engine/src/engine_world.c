#include "engine_types.h"
#include "psp_vfpu_math.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifndef _WIN32
#include <dirent.h>
#endif

float engine_dist3(Vec3 a, Vec3 b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

float engine_wrap_angle(float a) {
    const float pi = 3.14159265f;
    while (a > pi) a -= 2.0f * pi;
    while (a < -pi) a += 2.0f * pi;
    return a;
}

/* ============================================================================
 * VAST 2,400m x 2,400m OPEN-WORLD MOJAVE WASTELAND (32 HUBS, RUST-ACCELERATED)
 * Coordinates, terrain & ReSA-PSP-DX multi-ring streaming live in `psp_rust_core`.
 * ============================================================================ */

#define MOJAVE_HUB_COUNT FNV_RS_MOJAVE_HUB_COUNT

static const char *const kMojaveHubNames[MOJAVE_HUB_COUNT] = {
    "Goodsprings",          "Goodsprings Source",   "Jean Sky Diving",
    "Mojave Outpost (NCR)", "Primm (I-15)",         "Nipton Hwy 95",
    "Wolfhorn Ranch",       "Novac (Dinky)",        "REPCONN Test Site",
    "HELIOS One",           "El Dorado Substation", "Boulder City",
    "Gun Runners Kiosk",    "Freeside East Gate",   "New Vegas Strip",
    "Sloan / Quarry Rd",    "Camp Searchlight",     "Cottonwood Cove",
    "Nelson (Legion)",      "Camp Forlorn Hope",    "Hoover Dam",
    "The Fort (Caesar)",    "Camp Golf (Rangers)",  "Black Mountain Radio",
    "Hidden Valley (BoS)",  "Camp McCarran (NCR)",  "Nellis AFB (Boomers)",
    "Red Rock & Jacobstown","Goodsprings Cemetery", "Primm Pass",
    "Gibson Scrap Yard",    "188 Trading Post"
};

/* ============================================================================
 * v0.15.0 24-HOUR MOJAVE DAY/NIGHT CLOCK, WAIT MENU & PERSISTENT WORLD MEMORY
 * ============================================================================ */

static int g_build_loc_id    = 0;
static int g_build_actor_ord = 0;
static int g_build_prop_ord  = 0;

float world_total_hours(const EngineState *s) {
    if (!s) return 9.5f;
    int day = (s->game_day >= 1) ? (int)s->game_day : 1;
    return (float)(day - 1) * 24.0f + s->game_hour;
}

void engine_format_clock(const EngineState *s, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    float h = s ? s->game_hour : 9.5f;
    while (h < 0.0f) h += 24.0f;
    while (h >= 24.0f) h -= 24.0f;
    int hr24 = (int)h;
    int mins = (int)((h - (float)hr24) * 60.0f);
    if (mins < 0) mins = 0;
    if (mins > 59) mins = 59;
    const char *ampm = (hr24 >= 12) ? "PM" : "AM";
    int hr12 = hr24 % 12;
    if (hr12 == 0) hr12 = 12;
    int day = (s && s->game_day >= 1) ? (int)s->game_day : 1;
    snprintf(out, out_sz, "DAY %d %02d:%02d %s", day, hr12, mins, ampm);
}

uint32_t world_entity_key(int loc_id, const char *label, int ordinal) {
    uint32_t h = 2166136261u;
    uint32_t lv = (uint32_t)(loc_id + 1024);
    h = (h ^ (lv & 0xFFu)) * 16777619u;
    h = (h ^ ((lv >> 8) & 0xFFu)) * 16777619u;
    if (label) {
        for (const char *p = label; *p; p++) {
            uint8_t c = (uint8_t)*p;
            if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 32);
            h = (h ^ c) * 16777619u;
        }
    }
    h = (h ^ (uint32_t)(ordinal & 0xFF)) * 16777619u;
    return h ? h : 1u;
}

int world_actor_is_named_permanent(const char *name) {
    if (!name || !name[0]) return 0;
    return (strstr(name, "JOE COBB") || strstr(name, "BENNY") ||
            strstr(name, "DRIVER NEPHI") || strstr(name, "VIOLET") ||
            strstr(name, "COOK-COOK") || strstr(name, "MOTOR-RUNNER") ||
            strstr(name, "DEAD SEA") || strstr(name, "CENTURION SILUS") ||
            strstr(name, "CONVICT LEADER") || strstr(name, "VIPER LEADER") ||
            strstr(name, "BLIND DEATHCLAW") || strstr(name, "YOUNG DEATHCLAW") ||
            strstr(name, "GLOWING ONE") || strstr(name, "NIGHTKIN MASTER")) ? 1 : 0;
}

void world_mem_mark_dead(EngineState *s, uint32_t key, const char *name) {
    if (!s || key == 0) return;
    WorldMemory *wm = &s->world_mem;
    float now_h = world_total_hours(s);
    uint8_t perm = (uint8_t)(world_actor_is_named_permanent(name) ? 1 : 0);

    for (int32_t i = 0; i < wm->dead_count; i++) {
        if (wm->dead_keys[i] == key) {
            wm->dead_hours[i] = now_h;
            wm->dead_perm[i] = perm;
            goto flush_check;
        }
    }
    if (wm->dead_count < MAX_PERSIST_DEAD) {
        int32_t idx = wm->dead_count++;
        wm->dead_keys[idx] = key;
        wm->dead_hours[idx] = now_h;
        wm->dead_perm[idx] = perm;
    } else {
        /* RAM budget juggling: evict oldest non-permanent generic kill first so named kills stay forever! */
        int32_t evict = 0;
        float oldest = 1e30f;
        int found_nonperm = 0;
        for (int32_t i = 0; i < MAX_PERSIST_DEAD; i++) {
            if (!wm->dead_perm[i] && wm->dead_hours[i] < oldest) {
                oldest = wm->dead_hours[i];
                evict = i;
                found_nonperm = 1;
            }
        }
        (void)found_nonperm;
        wm->dead_keys[evict] = key;
        wm->dead_hours[evict] = now_h;
        wm->dead_perm[evict] = perm;
    }

flush_check:
    wm->dirty_ops++;
    if (perm || wm->dirty_ops >= 3) {
        wm->dirty_ops = 0;
        save_autosave(s);
    }
}

int world_mem_is_dead(const EngineState *s, uint32_t key) {
    if (!s || key == 0) return 0;
    const WorldMemory *wm = &s->world_mem;
    float now_h = world_total_hours(s);
    for (int32_t i = 0; i < wm->dead_count; i++) {
        if (wm->dead_keys[i] == key) {
            if (wm->dead_perm[i]) return 1;
            /* Authentic Fallout: New Vegas 72-hour (3-day) generic cell respawn timer! */
            return ((now_h - wm->dead_hours[i]) < 72.0f) ? 1 : 0;
        }
    }
    return 0;
}

void world_mem_mark_looted(EngineState *s, uint32_t key) {
    if (!s || key == 0) return;
    WorldMemory *wm = &s->world_mem;
    for (int32_t i = 0; i < wm->looted_count; i++) {
        if (wm->looted_keys[i] == key) return;
    }
    if (wm->looted_count < MAX_PERSIST_PROPS) {
        wm->looted_keys[wm->looted_count++] = key;
    } else {
        memmove(&wm->looted_keys[0], &wm->looted_keys[1], (MAX_PERSIST_PROPS - 1) * sizeof(uint32_t));
        wm->looted_keys[MAX_PERSIST_PROPS - 1] = key;
    }
    wm->dirty_ops++;
    if (wm->dirty_ops >= 3) {
        wm->dirty_ops = 0;
        save_autosave(s);
    }
}

int world_mem_is_looted(const EngineState *s, uint32_t key) {
    if (!s || key == 0) return 0;
    const WorldMemory *wm = &s->world_mem;
    for (int32_t i = 0; i < wm->looted_count; i++) {
        if (wm->looted_keys[i] == key) return 1;
    }
    return 0;
}

void world_mem_mark_unlocked(EngineState *s, uint32_t key) {
    if (!s || key == 0) return;
    WorldMemory *wm = &s->world_mem;
    for (int32_t i = 0; i < wm->unlocked_count; i++) {
        if (wm->unlocked_keys[i] == key) return;
    }
    if (wm->unlocked_count < MAX_PERSIST_UNLOCKS) {
        wm->unlocked_keys[wm->unlocked_count++] = key;
    } else {
        memmove(&wm->unlocked_keys[0], &wm->unlocked_keys[1], (MAX_PERSIST_UNLOCKS - 1) * sizeof(uint32_t));
        wm->unlocked_keys[MAX_PERSIST_UNLOCKS - 1] = key;
    }
    wm->dirty_ops++;
    if (wm->dirty_ops >= 3) {
        wm->dirty_ops = 0;
        save_autosave(s);
    }
}

int world_mem_is_unlocked(const EngineState *s, uint32_t key) {
    if (!s || key == 0) return 0;
    const WorldMemory *wm = &s->world_mem;
    for (int32_t i = 0; i < wm->unlocked_count; i++) {
        if (wm->unlocked_keys[i] == key) return 1;
    }
    return 0;
}

static int hostiles_nearby_for_wait(const EngineState *s) {
    for (int i = 0; i < s->enemy_count; i++) {
        const ActorEntity *e = &s->enemies[i];
        if (e->active && !e->dying && e->is_hostile && e->stats.hp > 0) {
            if (engine_dist3(s->player_pos, e->pos) < 20.0f) return 1;
        }
    }
    return 0;
}

void wait_open(EngineState *s) {
    if (!s) return;
    if (hostiles_nearby_for_wait(s)) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "CANNOT WAIT WHEN ENEMIES ARE NEARBY!");
        s->vats.banner_timer = 1.8f;
        audio_play_sfx(SFX_HIT);
        return;
    }
    s->wait_ui.active = 1;
    s->wait_ui.hours = 6;
    snprintf(s->wait_ui.msg, sizeof(s->wait_ui.msg), "HOW LONG WOULD YOU LIKE TO WAIT?");
    audio_play_sfx(SFX_UI_TICK);
}

int wait_execute(EngineState *s, int hours) {
    if (!s) return -1;
    if (hostiles_nearby_for_wait(s)) {
        s->wait_ui.active = 0;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "CANNOT WAIT WHEN ENEMIES ARE NEARBY!");
        s->vats.banner_timer = 1.8f;
        return -1;
    }
    if (hours < 1) hours = 1;
    if (hours > 24) hours = 24;

    s->game_hour += (float)hours;
    while (s->game_hour >= 24.0f) {
        s->game_hour -= 24.0f;
        s->game_day++;
    }

    /* Authentic FNV Wait effects: restore AP, heal HP outside Hardcore, advance Hardcore H2O/FOD */
    s->player_stats.ap = s->player_stats.ap_max;
    if (!s->player_stats.hardcore) {
        s->player_stats.hp += hours * 15;
        if (s->player_stats.hp > s->player_stats.hp_max) s->player_stats.hp = s->player_stats.hp_max;
    } else {
        s->player_stats.dehydration += hours * 28;
        s->player_stats.starvation  += hours * 18;
        if (s->player_stats.dehydration > 900) s->player_stats.dehydration = 900;
        if (s->player_stats.starvation  > 900) s->player_stats.starvation  = 900;
        /* Waiting / resting relieves Hardcore SLP sleep deprivation! */
        s->sleep_deprivation -= hours * 75;
        if (s->sleep_deprivation < 0) s->sleep_deprivation = 0;
    }
    for (int ci = 0; ci < MAX_COMPANIONS; ci++) {
        if (s->companions[ci].recruited) s->companions[ci].hp = s->companions[ci].hp_max;
    }

    s->wait_ui.active = 0;
    /* Re-stream sector if outdoors so 72-hour generic enemy respawns take immediate effect! */
    if (!s->in_interior && s->open_world_active) {
        world_stream_mojave_if_needed(s, 1);
    }
    save_autosave(s);
    audio_play_sfx(SFX_UI_TICK);
    char clk[32];
    engine_format_clock(s, clk, sizeof(clk));
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "WAITED %d HR -> %s", hours, clk);
    s->vats.banner_timer = 2.0f;
    return 0;
}

void wait_update(EngineState *s, const InputState *in) {
    if (!s || !s->wait_ui.active) return;
    if (in->target_next || in->part_next) {
        s->wait_ui.hours++;
        if (s->wait_ui.hours > 24) s->wait_ui.hours = 1;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->target_prev || in->part_prev) {
        s->wait_ui.hours--;
        if (s->wait_ui.hours < 1) s->wait_ui.hours = 24;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->fire_pressed || in->interact_pressed) {
        wait_execute(s, s->wait_ui.hours);
        return;
    }
    if (in->vats_pressed || in->pause_pressed || in->pipboy_pressed) {
        s->wait_ui.active = 0;
        audio_play_sfx(SFX_UI_TICK);
    }
}

/* ============================================================================
 * v0.16.0 DYNAMIC MOJAVE & DLC WEATHER, RADIATION ZONES & DLC HAZARDS
 * ============================================================================ */

const char *world_weather_name(WeatherKind w) {
    switch (w) {
        case WEATHER_DUST_STORM:   return "DUST STORM";
        case WEATHER_ZION_RAIN:    return "ZION RAIN";
        case WEATHER_SIERRA_CLOUD: return "TOXIC CLOUD";
        default:                   return "CLEAR";
    }
}

void world_cycle_weather(EngineState *s) {
    if (!s) return;
    s->weather = (WeatherKind)(((int)s->weather + 1) % 4);
    s->weather_timer = 120.0f;
    s->weather_intensity = (s->weather == WEATHER_CLEAR) ? 0.0f : 1.0f;
    audio_play_sfx(SFX_UI_TICK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "WEATHER: %s", world_weather_name(s->weather));
    s->vats.banner_timer = 1.4f;
}

void world_update_weather_and_hazards(EngineState *s, float dt) {
    if (!s || s->in_interior) {
        if (s) s->collar_timer = 0.0f;
        return;
    }

    /* Smooth weather intensity transition + natural Mojave storm cycles */
    float target_int = (s->weather == WEATHER_CLEAR) ? 0.0f : 1.0f;
    s->weather_intensity += (target_int - s->weather_intensity) * fminf(1.0f, dt * 1.4f);
    s->weather_timer -= dt;
    if (s->weather_timer <= 0.0f) {
        if (s->current_zone == ZONE_SIERRA_MADRE) {
            s->weather = WEATHER_SIERRA_CLOUD;
            s->weather_timer = 180.0f;
        } else if (s->current_zone == ZONE_ZION) {
            s->weather = (s->weather == WEATHER_ZION_RAIN) ? WEATHER_CLEAR : WEATHER_ZION_RAIN;
            s->weather_timer = 95.0f;
        } else if (s->open_world_active) {
            s->weather = (s->weather == WEATHER_DUST_STORM) ? WEATHER_CLEAR : WEATHER_DUST_STORM;
            s->weather_timer = (s->weather == WEATHER_DUST_STORM) ? 55.0f : 140.0f;
        } else {
            s->weather_timer = 120.0f;
        }
    }

    /* Dead Money Bomb Collar Speaker proximity hazard + Toxic Cloud chip damage */
    if (s->current_zone == ZONE_SIERRA_MADRE) {
        int near_speaker = 0;
        if (!(s->story_mask3 & STORY3_DM_SPEAKER_OFF)) {
            for (int i = 0; i < s->prop_count; i++) {
                if (s->props[i].station_kind == 6 && engine_dist3(s->player_pos, s->props[i].pos) <= 9.5f) {
                    near_speaker = 1;
                    break;
                }
            }
        }
        if (near_speaker) {
            float prev = s->collar_timer;
            s->collar_timer += dt;
            if ((int)(prev * 2.0f) != (int)(s->collar_timer * 2.0f)) {
                audio_play_sfx(SFX_UI_TICK);
            }
            if (s->collar_timer >= 10.0f) {
                s->collar_timer = 6.5f;
                rpg_damage_player(s, 35, FNV_PART_HEAD);
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "COLLAR SURGE! DISABLE SPEAKER!");
                s->vats.banner_timer = 1.6f;
            }
        } else if (s->collar_timer > 0.0f) {
            s->collar_timer -= dt * 2.0f;
            if (s->collar_timer < 0.0f) s->collar_timer = 0.0f;
        }
        if (s->weather == WEATHER_SIERRA_CLOUD && fmodf(s->time_sec, 3.0f) < dt && s->player_stats.hp > 18) {
            s->player_stats.hp -= 1;
        }
    } else {
        s->collar_timer = 0.0f;
    }

    /* Radiation Zones: Camp Searchlight (hub 16) & The Divide (ZONE_DIVIDE) */
    if ((s->open_world_active && s->active_hub_idx == 16) || s->current_zone == ZONE_DIVIDE) {
        if (fmodf(s->time_sec, 2.5f) < dt && s->player_stats.rads < 950) {
            s->player_stats.rads += 6;
        }
    }
}

/* ============================================================================
 * v0.21.0 1:1 RETAIL SWIMMING & O2 BREATH + 24-HOUR RADIANT AI NPC SCHEDULES
 * ============================================================================ */

void world_update_swimming(EngineState *s, float dt) {
    if (!s) return;
    int in_water = 0;
    if (!s->in_interior) {
        for (int i = 0; i < s->prop_count; i++) {
            const WorldProp *p = &s->props[i];
            if (p->style != 31) continue; /* Shimmering water plane (Source/Virgin River/Lake Mead/Colorado) */
            float hx = p->scale.x * 0.5f;
            float hz = p->scale.z * 0.5f;
            if (fabsf(s->player_pos.x - p->pos.x) <= hx &&
                fabsf(s->player_pos.z - p->pos.z) <= hz) {
                in_water = 1;
                break;
            }
        }
    }
    s->player_swimming = in_water;
    if (in_water) {
        /* Crouching in water dives underwater (drains O2); surface swimming recovers O2! */
        if (s->player_crouching) {
            s->player_o2 -= dt * 12.0f;
            if (s->player_o2 < 0.0f) {
                s->player_o2 = 0.0f;
                if (fmodf(s->time_sec, 1.5f) < dt && s->player_stats.hp > 5) {
                    s->player_stats.hp -= 4;
                }
            }
        } else {
            s->player_o2 += dt * 35.0f;
            if (s->player_o2 > 100.0f) s->player_o2 = 100.0f;
        }
    } else {
        s->player_o2 += dt * 45.0f;
        if (s->player_o2 > 100.0f) s->player_o2 = 100.0f;
    }
}

void world_update_radiant_ai(EngineState *s, float dt) {
    if (!s || s->in_interior) return;
    int is_night = (s->game_hour >= 20.0f || s->game_hour < 6.0f) ? 1 : 0;
    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying || e->is_hostile) continue;
        /* Pause schedule when Courier 6 approaches within conversation range! */
        if (engine_dist3(e->pos, s->player_pos) <= 3.6f) continue;

        int is_guard = (strstr(e->name, "NCR") || strstr(e->name, "RANGER") ||
                        strstr(e->name, "SECURITRON") || strstr(e->name, "VICTOR") ||
                        strstr(e->name, "PALADIN") || strstr(e->name, "GUARD") ||
                        strstr(e->name, "CENTURION") || strstr(e->name, "PRAETORIAN")) ? 1 : 0;
        /* Daytime: gentle town/vendor stroll; Nighttime: guards patrol wider, townsfolk settle near porches */
        float rad = is_night ? (is_guard ? 2.4f : 0.65f) : (e->is_vendor ? 0.55f : 1.75f);
        float off_x = is_night && !is_guard ? -0.9f : 0.0f;
        float off_z = is_night && !is_guard ? -0.9f : 0.0f;
        float tx = e->home_x + off_x + sinf(e->patrol_angle + (float)i * 1.3f) * rad;
        float tz = e->home_z + off_z + cosf(e->patrol_angle * 0.8f + (float)i * 0.9f) * (rad * 0.7f);
        float dx = tx - e->pos.x;
        float dz = tz - e->pos.z;
        float d2 = dx * dx + dz * dz;
        if (d2 > 0.04f) {
            float spd = is_guard ? 1.45f : (is_night ? 0.85f : 1.15f);
            float inv = 1.0f / sqrtf(d2);
            e->pos.x += dx * inv * spd * dt;
            e->pos.z += dz * inv * spd * dt;
            e->pos.y = world_terrain_height(s, e->pos.x, e->pos.z);
            physics_resolve_actor_props(&e->pos, 0.45f, s->props, s->prop_count);
            e->yaw = atan2f(dx, -dz);
            e->walk_phase += dt * 4.2f;
            anim_eval_pose(&e->pose, ANIM_WALK, e->walk_phase, 0.0f, 0.0f, 0.0f, s->time_sec);
        }
    }
}

int world_is_mojave_zone(ZoneId zone) {
    return (zone == ZONE_GOODSPRINGS || zone == ZONE_PRIMM || zone == ZONE_NOVAC ||
            zone == ZONE_BOULDER_CITY || zone == ZONE_STRIP || zone == ZONE_GUN_RUNNERS);
}

void world_mojave_zone_anchor(ZoneId zone, float *out_x, float *out_z) {
    uint32_t hub = 0;
    switch (zone) {
        case ZONE_GOODSPRINGS:  hub = 0;  break;
        case ZONE_PRIMM:        hub = 4;  break;
        case ZONE_NOVAC:        hub = 7;  break;
        case ZONE_BOULDER_CITY: hub = 11; break;
        case ZONE_GUN_RUNNERS:  hub = 12; break;
        case ZONE_STRIP:        hub = 14; break;
        default:
            if (out_x) *out_x = 0.0f;
            if (out_z) *out_z = 0.0f;
            return;
    }
    RsHubMeta hm;
    if (fnv_rs_get_hub_meta(hub, &hm) == 0) {
        if (out_x) *out_x = hm.ax;
        if (out_z) *out_z = hm.az;
    }
}

/* 0 = desert, 1 = paved asphalt highway shoulder/lane, 2 = amber centerline (compiled Rust!) */
int world_road_proximity(float x, float z) {
    return fnv_rs_road_proximity(x, z);
}

/*
 * Bilinear sampler over retail FalloutNV.esm + 5 DLC LAND->VHGT 9x9 elevation tiles (`mojave_land.plnd`).
 * When world_form_id != 0, samples true Gamebryo metric coordinates (CELL_SIZE_M = 4096/70 = 58.514286m)
 * strictly matching lc->world_form_id! When world_form_id == 0 (no-data synthetic fallback), preserves
 * legacy hub mapping.
 */
int world_sample_plnd_height_for_world(const EngineState *s, uint32_t world_form_id,
                                       float x, float z, float *out_h) {
    if (!s || !s->land_cells || s->land_cell_count == 0 || !out_h) return 0;
    float fx, fy;
    if (world_form_id != 0u) {
        fx =  x / FNV_GB_CELL_M;
        fy = -z / FNV_GB_CELL_M;
    } else {
        const float cell_m = 64.0f;
        fx = (x + 440.0f) / cell_m - 16.0f;
        fy = -(z - 240.0f) / cell_m - 6.0f;
    }
    int gx = (int)floorf(fx);
    int gy = (int)floorf(fy);

    const FnvPspLandCell *hit = NULL;
    for (uint32_t i = 0; i < s->land_cell_count; i++) {
        if (world_form_id != 0u && s->land_cells[i].world_form_id != world_form_id) continue;
        if ((int)s->land_cells[i].grid_x == gx && (int)s->land_cells[i].grid_y == gy) {
            hit = &s->land_cells[i];
            break;
        }
    }
    if (!hit) return 0;

    float u = (fx - (float)gx) * 8.0f;
    float v = (fy - (float)gy) * 8.0f;
    if (u < 0.0f) u = 0.0f;
    if (u > 8.0f) u = 8.0f;
    if (v < 0.0f) v = 0.0f;
    if (v > 8.0f) v = 8.0f;
    int ix = (int)u; if (ix > 7) ix = 7;
    int iy = (int)v; if (iy > 7) iy = 7;
    float tx = u - (float)ix;
    float ty = v - (float)iy;

    float h00 = (float)hit->heights[iy][ix];
    float h10 = (float)hit->heights[iy][ix + 1];
    float h01 = (float)hit->heights[iy + 1][ix];
    float h11 = (float)hit->heights[iy + 1][ix + 1];
    float h0  = h00 + (h10 - h00) * tx;
    float h1  = h01 + (h11 - h01) * tx;
    if (world_form_id != 0u) {
        *out_h = hit->base_height_m + (h0 + (h1 - h0) * ty) * hit->scale_m;
    } else {
        float rel_m = (h0 + (h1 - h0) * ty) * hit->scale_m * 0.18f;
        if (rel_m < -4.5f) rel_m = -4.5f;
        if (rel_m > 11.5f) rel_m = 11.5f;
        *out_h = rel_m;
    }
    return 1;
}

int world_sample_plnd_height(const EngineState *s, float x, float z, float *out_h) {
    if (!s) return 0;
    return world_sample_plnd_height_for_world(s, s->active_world_form_id, x, z, out_h);
}

/* 4-Layer Mojave Terrain Splatting Classifier: 0=Sand, 1=Scrub Dirt/Wash, 2=Canyon Rock, 3=Asphalt Road */
uint8_t world_terrain_splat_layer(const EngineState *s, float x, float z, float y, float slope, uint8_t road) {
    (void)s;
    if (road > 0) return 3u;
    if (slope > 0.20f || y > 2.4f) return 2u; /* Steep Mojave canyon sandstone */
    float scrub = sinf(x * 0.065f) * cosf(z * 0.065f) + 0.5f * sinf((x - z) * 0.038f);
    if (y < -0.45f || scrub > 0.36f) return 1u; /* Scrub dirt / gravel wash */
    return 0u; /* Sunlit Mojave golden sand */
}

/* Smooth rolling desert hills/valleys + live FalloutNV.esm LAND elevation! */
float world_terrain_height(const EngineState *s, float x, float z) {
    if (!s) return 0.0f;
    if (s->in_interior) return s->interior_floor_y;
    if (s->active_world_form_id != 0u && s->land_cells && s->land_cell_count > 0) {
        float plnd_h = 0.0f;
        if (world_sample_plnd_height_for_world(s, s->active_world_form_id, x, z, &plnd_h)) {
            return plnd_h;
        }
        return fnv_rs_terrain_height(2, x, z); /* Retail LAND mode: no synthetic hub pad flattening */
    }
    float base_h = fnv_rs_terrain_height(s->open_world_active ? 1 : 0, x, z);
    if (s->open_world_active && s->land_cells && s->land_cell_count > 0 && fabsf(base_h) > 0.001f) {
        float plnd_h = 0.0f;
        if (world_sample_plnd_height_for_world(s, 0u, x, z, &plnd_h)) {
            float w = fabsf(base_h) * 0.55f;
            if (w > 1.0f) w = 1.0f;
            return base_h * 0.45f + plnd_h * w * 0.55f;
        }
    }
    return base_h;
}

/* Convert continuous 1,400m x 1,400m Mojave world (x, z) to 0..100 Pip-Boy tactical map coordinates */
void world_pos_to_map_uv(float x, float z, int *out_mx, int *out_my) {
    int32_t mx = 50, my = 50;
    fnv_rs_world_to_map_uv(x, z, &mx, &my);
    if (out_mx) *out_mx = (int)mx;
    if (out_my) *out_my = (int)my;
}

static void add_prop_styled(EngineState *s, float ax, float az,
                            float lx, float ly, float lz,
                            float sx, float sy, float sz, float yaw,
                            uint32_t abgr, int kind, uint8_t style, InteriorId iid, const char *label) {
    if (s->prop_count >= MAX_PROPS) return;
    WorldProp *p = &s->props[s->prop_count++];
    memset(p, 0, sizeof(*p));
    float wx = ax + lx;
    float wz = az + lz;
    p->pos.x = wx;
    p->pos.y = world_terrain_height(s, wx, wz) + ly;
    p->pos.z = wz;
    p->scale.x = sx; p->scale.y = sy; p->scale.z = sz;
    p->yaw = yaw;
    p->color = abgr;
    p->kind = kind;
    p->style = style;
    p->interior_id = (uint8_t)iid;
    p->model_idx = -1;
    p->txst_tex_slot = -1;
    p->raw_scale = 1.0f;
    p->persist_key = world_entity_key(g_build_loc_id, label ? label : "prop", g_build_prop_ord++);
    if (label) snprintf(p->label, sizeof(p->label), "%.31s", label);
    if (world_mem_is_looted(s, p->persist_key)) p->looted = 1;
}

static void add_prop_ex(EngineState *s, float ax, float az,
                        float lx, float ly, float lz,
                        float sx, float sy, float sz, float yaw,
                        uint32_t abgr, int kind, InteriorId iid, const char *label) {
    add_prop_styled(s, ax, az, lx, ly, lz, sx, sy, sz, yaw, abgr, kind, 0, iid, label);
}

static void add_prop(EngineState *s, float ax, float az,
                     float lx, float ly, float lz,
                     float sx, float sy, float sz, float yaw,
                     uint32_t abgr, int kind, const char *label) {
    add_prop_ex(s, ax, az, lx, ly, lz, sx, sy, sz, yaw, abgr, kind, INT_NONE, label);
}

static void add_actor(EngineState *s, float ax, float az,
                      const char *name, int hostile, int vendor, int doctor,
                      float lx, float lz, int hp, int dt, float dr, int level) {
    uint32_t pkey = world_entity_key(g_build_loc_id, name, g_build_actor_ord++);
    if (world_mem_is_dead(s, pkey)) return; /* Remembered dead in RAM / Save v7! */
    if (s->enemy_count >= MAX_ENEMIES) return;
    ActorEntity *e = &s->enemies[s->enemy_count++];
    memset(e, 0, sizeof(*e));
    float wx = ax + lx;
    float wz = az + lz;
    e->active = 1;
    e->is_hostile = hostile;
    e->is_vendor = vendor;
    e->is_doctor = doctor;
    e->persist_key = pkey;
    snprintf(e->name, sizeof(e->name), "%.23s", name);
    e->faction_id = -1;
    if (strstr(name, "POWDER") || strstr(name, "JOE COBB") || strstr(name, "CONVICT")) e->faction_id = (int8_t)FNV_FAC_POWDERGANGERS;
    else if (strstr(name, "NCR") || strstr(name, "BOONE") || strstr(name, "RANGER") ||
             strstr(name, "HAYES") || strstr(name, "MONROE") || strstr(name, "GRANT") ||
             strstr(name, "CROCKER") || strstr(name, "HSU") || strstr(name, "HANLON")) e->faction_id = (int8_t)FNV_FAC_NCR;
    else if (strstr(name, "LEGION") || strstr(name, "CAESAR") || strstr(name, "CENTURION") ||
             strstr(name, "PRAETORIAN") || strstr(name, "DEAD SEA") || strstr(name, "LUCULLUS")) e->faction_id = (int8_t)FNV_FAC_LEGION;
    e->pos.x = wx;
    e->pos.y = world_terrain_height(s, wx, wz);
    e->pos.z = wz;
    e->home_x = wx;
    e->home_z = wz;
    e->patrol_angle = (float)s->enemy_count * 1.1f;
    e->attack_cooldown = 1.6f + (float)s->enemy_count * 0.4f;
    e->stats.hp = hp;
    e->stats.hp_max = hp;
    e->stats.dt = dt;
    e->stats.dr = dr;
    e->stats.level = level;
    fnv_limbs_init(&e->stats);
    e->model_idx = -1;
    e->head_model_idx = -1;
    e->hair_model_idx = -1;
    e->hat_model_idx = -1;
    e->weap_model_idx = -1;
    e->txst_tex_slot = -1;
    e->face_tex_slot = -1;
    fnv_limbs_init(&e->stats);
}

static void add_weapon_ex(EngineState *s, uint32_t form_id, const char *name, const char *ammo_name,
                          int dmg, int ap, int clip, float range, float interval, int crit, FnvWeaponClass wclass) {
    if (s->weapon_count >= MAX_WEAPONS) return;
    FnvWeaponDef *w = &s->weapons[s->weapon_count++];
    memset(w, 0, sizeof(*w));
    w->form_id = form_id;
    snprintf(w->name, sizeof(w->name), "%.31s", name);
    snprintf(w->ammo_name, sizeof(w->ammo_name), "%.23s", ammo_name);
    w->base_damage = dmg;
    w->ap_cost = ap;
    w->clip_size = clip;
    w->range_units = range;
    w->fire_interval_sec = interval;
    w->spread_deg = 2.0f;
    w->crit_bonus_pct = crit;
    w->condition = 92.0f;
    w->weapon_class = (uint8_t)wclass;
}

static void add_weapon(EngineState *s, uint32_t form_id, const char *name, const char *ammo_name,
                       int dmg, int ap, int clip, float range, float interval, int crit) {
    FnvWeaponClass wc = FNV_WCLASS_GUN;
    if (name && (strstr(name, "LASER") || strstr(name, "PLASMA"))) wc = FNV_WCLASS_ENERGY;
    else if (name && (strstr(name, "KNIFE") || strstr(name, "MACHETE") || strstr(name, "SLEDGE"))) wc = FNV_WCLASS_MELEE;
    else if (name && strstr(name, "FIST")) wc = FNV_WCLASS_UNARMED;
    else if (name && (strstr(name, "GRENADE") || strstr(name, "DYNAMITE"))) wc = FNV_WCLASS_EXPLOSIVE;
    add_weapon_ex(s, form_id, name, ammo_name, dmg, ap, clip, range, interval, crit, wc);
}

void engine_unlock_weapon_ex(EngineState *s, uint32_t form_id, const char *name, const char *ammo_name,
                             int dmg, int ap, int clip, float range, float interval, int crit, FnvWeaponClass wclass) {
    for (int i = 0; i < s->weapon_count; i++) {
        if (strcasecmp(s->weapons[i].name, name) == 0) return;
    }
    add_weapon_ex(s, form_id, name, ammo_name, dmg, ap, clip, range, interval, crit, wclass);
}

void engine_unlock_weapon(EngineState *s, uint32_t form_id, const char *name, const char *ammo_name,
                          int dmg, int ap, int clip, float range, float interval, int crit) {
    for (int i = 0; i < s->weapon_count; i++) {
        if (strcasecmp(s->weapons[i].name, name) == 0) return;
    }
    add_weapon(s, form_id, name, ammo_name, dmg, ap, clip, range, interval, crit);
}

static void tag_last_prop(EngineState *s, uint8_t lock_level, uint8_t is_owned, uint8_t station_kind) {
    if (s->prop_count <= 0) return;
    WorldProp *p = &s->props[s->prop_count - 1];
    p->lock_level = world_mem_is_unlocked(s, p->persist_key) ? 0 : lock_level;
    p->is_owned = is_owned;
    p->station_kind = station_kind;
}

/* ============================================================================
 * 10 CONNECTED MOJAVE OPEN-WORLD HUBS + 4 DLC WORLDSPACES
 * ============================================================================ */

static void build_goodsprings_exterior(EngineState *s, float ax, float az) {
    /* Doc Mitchell's House (West hill) + Flush Door built directly into its East facade */
    add_prop(s, ax, az, -13.2f, 0.0f,  7.5f, 5.4f, 3.2f, 4.8f, 1.57f, 0xFF607B94u, 0, "DOC MITCHELL HOUSE");
    add_prop_ex(s, ax, az, -10.75f, 0.0f, 7.5f, 1.25f, 2.25f, 0.32f, 1.57f, 0xFF2C486Cu, 6, INT_DOC_MITCHELL, "DOC MITCHELL HOUSE");

    /* Prospector Saloon + Flush Front Door dead-center on facade */
    add_prop(s, ax, az, -9.5f, 0.0f, -9.0f,  7.2f, 3.8f, 5.2f, 0.0f, 0xFF4C729Eu, 0, "PROSPECTOR SALOON");
    add_prop_ex(s, ax, az, -9.5f, 0.0f, -6.32f, 1.35f, 2.3f, 0.32f, 0.0f, 0xFF2B4A72u, 6, INT_SALOON, "PROSPECTOR SALOON");

    /* General Store, 4-Legged Water Tower, Boulders, Saguaro Cacti, Highway Signs & Crates */
    add_prop(s, ax, az,  9.5f, 0.0f, -10.5f, 6.4f, 3.3f, 4.8f, 0.0f,  0xFF567492u, 0, "GENERAL STORE");
    add_prop(s, ax, az,  0.0f, 0.0f, -18.5f, 2.8f, 7.2f, 2.8f, 0.0f,  0xFF5C6C7Eu, 1, "WATER TOWER");
    add_prop(s, ax, az, -18.5f, 0.0f, -2.5f, 2.4f, 1.3f, 2.2f, 0.4f,  0xFF6A84A2u, 2, NULL);
    add_prop(s, ax, az,  18.0f, 0.0f,  5.5f, 2.6f, 1.4f, 2.2f,-0.3f,  0xFF6E88A6u, 2, NULL);
    add_prop(s, ax, az, -5.0f,  0.0f,  1.5f, 0.45f, 2.4f, 0.45f, 0.0f, 0xFF3E7245u, 3, NULL);
    add_prop(s, ax, az,  6.2f,  0.0f, -2.5f, 0.45f, 2.2f, 0.45f, 0.4f, 0xFF3B6E42u, 3, NULL);
    add_prop(s, ax, az,  5.5f,  0.0f, 16.5f, 3.8f, 2.4f, 0.28f,  0.25f, 0xFF425468u, 4, "I-15 SOUTH: PRIMM");
    add_prop(s, ax, az,  5.2f,  0.0f,-15.0f, 3.6f, 2.2f, 0.28f, -0.25f, 0xFF425468u, 4, "NORTH: SLOAN / VEGAS");
    add_prop(s, ax, az, -2.5f,  0.0f, -4.5f, 1.1f, 0.85f, 1.1f,  0.1f,  0xFF3E6082u, 5, "SUPPLY CRATE");
    add_prop(s, ax, az,  2.8f,  0.0f, -6.2f, 1.1f, 0.85f, 1.1f, -0.2f,  0xFF3E6082u, 5, "CHET'S LOCKBOX");
    tag_last_prop(s, 2, 1, 0); /* Easy(25) Owned Safe! */
    /* Authentic Goodsprings Workbench, Reloading Bench & Campfire stations! */
    add_prop_styled(s, ax, az,  5.5f, 0.0f, -7.6f, 1.6f, 1.1f, 0.85f, 0.0f, 0xFF566A7Au, 7, 19, INT_NONE, "WORKBENCH");
    tag_last_prop(s, 0, 0, 4);
    add_prop_styled(s, ax, az, 12.6f, 0.0f, -7.2f, 1.4f, 1.1f, 0.85f, 0.0f, 0xFF665848u, 7, 20, INT_NONE, "RELOADING BENCH");
    tag_last_prop(s, 0, 0, 5);
    add_prop_styled(s, ax, az, -6.5f, 0.0f,  4.2f, 1.2f, 0.45f, 1.2f, 0.0f, 0xFF38528Eu, 7, 18, INT_NONE, "CAMPFIRE");
    tag_last_prop(s, 0, 0, 3);

    add_actor(s, ax, az, "JOE COBB",      1, 0, 0, -3.8f, -8.5f,  75, 3, 0.06f, 3);
    add_actor(s, ax, az, "POWDER GANGER", 1, 0, 0,  3.8f, -9.2f,  60, 2, 0.05f, 2);
    add_actor(s, ax, az, "POWDER SCOUT",  1, 0, 0,  0.5f, -13.5f, 65, 2, 0.06f, 2);
    add_actor(s, ax, az, "VICTOR",        0, 0, 0, -2.8f,  4.8f, 240, 12, 0.20f, 5);
    add_actor(s, ax, az, "SUNNY SMILES",  0, 0, 0, -5.8f, -2.5f, 140, 4, 0.10f, 4);
    add_actor(s, ax, az, "CHET (STORE)",  0, 1, 0,  6.2f, -5.2f, 110, 2, 0.05f, 3);
    add_actor(s, ax, az, "RINGO",         0, 0, 0,  8.0f,  2.5f, 115, 2, 0.05f, 3);
}

static void build_jean_roadside(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -9.5f, 0.0f, -3.0f, 6.2f, 3.0f, 4.8f, 0.15f, 0xFF4D6478u, 0, "JEAN SKY DIVING");
    add_prop(s, ax, az,  8.5f, 0.0f,  4.0f, 4.4f, 2.4f, 0.30f,-0.2f, 0xFF3E5874u, 4, "I-15 PRIMM 1 MI");
    add_prop(s, ax, az, -6.5f, 0.0f,  9.0f, 3.2f, 1.5f, 2.8f,  0.5f, 0xFF56687Cu, 2, NULL);
    add_prop(s, ax, az,  9.0f, 0.0f, -8.0f, 3.6f, 1.8f, 3.0f, -0.3f, 0xFF526274u, 2, NULL);
    add_prop(s, ax, az, -12.0f,0.0f,  2.0f, 0.5f, 2.4f, 0.5f,  0.0f, 0xFF3D6E44u, 3, NULL);
    add_prop(s, ax, az,  11.0f,0.0f, -1.0f, 0.5f, 2.1f, 0.5f,  0.3f, 0xFF3A6940u, 3, NULL);
    add_prop(s, ax, az, -3.0f, 0.0f,  1.5f, 1.2f, 0.9f, 1.2f,  0.2f, 0xFF3C5C7Du, 5, "HIGHWAY FOOTLOCKER");
    add_actor(s, ax, az, "POWDER GANGER", 1, 0, 0, -4.5f,  3.5f, 65, 2, 0.05f, 3);
    add_actor(s, ax, az, "HIGHWAY RAIDER",1, 0, 0,  5.0f, -2.5f, 70, 3, 0.06f, 3);
}

static void build_primm_exterior(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -11.0f, 0.0f, -11.0f, 8.2f, 5.4f, 6.2f, 0.04f, 0xFF425A88u, 0, "BISON STEVE HOTEL");
    add_prop(s, ax, az, -15.5f, 0.0f, -4.5f,  0.7f, 6.5f, 0.7f, 0.0f,  0xFF607080u, 1, "COASTER PYLON");
    add_prop(s, ax, az, -13.0f, 5.2f, -6.5f,  0.8f, 0.4f, 9.5f, 0.15f, 0xFF4278A8u, 7, "COASTER TRACK");
    add_prop(s, ax, az, -10.5f, 0.0f, -1.0f,  0.7f, 5.5f, 0.7f, 0.0f,  0xFF607080u, 1, "COASTER PYLON");

    add_prop(s, ax, az,  10.0f, 0.0f, -8.5f,  7.4f, 4.0f, 5.6f, 0.0f, 0xFF425282u, 0, "VIKKI AND VANCE");
    add_prop_ex(s, ax, az, 10.0f, 0.0f, -5.62f, 1.35f, 2.3f, 0.32f, 0.0f, 0xFF2E5490u, 6, INT_VIKKI_VANCE, "VIKKI AND VANCE");

    add_prop(s, ax, az,  9.5f, 0.0f,  3.5f,   5.2f, 2.9f, 4.2f, -0.10f, 0xFF566E84u, 0, "MOJAVE EXPRESS");
    add_prop(s, ax, az,  0.0f, 0.0f,  1.2f,   6.0f, 1.1f, 0.9f,  0.0f,  0xFF4A5866u, 2, "NCR BARRICADE");
    add_prop(s, ax, az, -1.5f, 0.0f, -15.5f,  5.0f, 2.5f, 0.35f, 0.0f,  0xFF3864A8u, 7, "PRIMM CASINO SIGN");
    add_prop(s, ax, az, 15.0f, 0.0f,  0.0f,   4.0f, 2.2f, 0.28f, 1.4f,  0xFF425468u, 4, "EAST: NIPTON / NOVAC");
    add_prop(s, ax, az, -3.5f, 0.0f, -3.5f,   1.1f, 0.9f, 1.1f,  0.1f,  0xFF3C5C7Du, 5, "NCR SUPPLY CRATE");
    add_prop(s, ax, az,  4.2f, 0.0f, -11.0f,  1.1f, 0.9f, 1.1f, -0.2f,  0xFF3C5C7Du, 5, "CONVICT STASH");

    add_actor(s, ax, az, "CONVICT LEADER",  1, 0, 0, -5.0f, -9.0f,  85, 4, 0.08f, 4);
    add_actor(s, ax, az, "ESCAPED CONVICT", 1, 0, 0, -1.0f, -12.5f, 68, 2, 0.05f, 3);
    add_actor(s, ax, az, "BISON RAIDER",    1, 0, 0,  3.0f, -10.0f, 70, 3, 0.06f, 3);
    add_actor(s, ax, az, "JOHNSON NASH",    0, 0, 0,  5.5f,  3.2f, 120, 2, 0.05f, 3);
    add_actor(s, ax, az, "DEPUTY BEAGLE",   0, 0, 0, -5.5f, -3.5f, 130, 4, 0.08f, 4);
    add_actor(s, ax, az, "ED-E (EYEBOT)",   0, 0, 0,  7.5f,  4.2f, 185, 16, 0.22f, 5);
    add_actor(s, ax, az, "LT. HAYES (NCR)", 0, 0, 0, -3.2f,  4.0f, 160, 6, 0.12f, 5);
}

static void build_nipton_roadside(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -8.0f, 0.0f, -8.5f, 6.8f, 3.4f, 5.0f, 0.08f, 0xFF3A4452u, 0, "NIPTON TOWN HALL");
    add_prop(s, ax, az,  9.5f, 0.0f, -4.0f, 4.4f, 2.4f, 0.30f,-0.4f, 0xFF3E4C5Eu, 4, "US-95 NORTH: NOVAC");
    add_prop(s, ax, az, -11.0f,0.0f,  6.0f, 3.8f, 2.0f, 3.2f,  0.3f, 0xFF546476u, 2, NULL);
    add_prop(s, ax, az,  10.0f,0.0f,  8.0f, 3.2f, 1.6f, 2.8f, -0.5f, 0xFF505E70u, 2, NULL);
    add_prop(s, ax, az,   0.0f,0.0f,  4.0f, 1.2f, 0.9f, 1.2f,  0.1f, 0xFF3C5C7Du, 5, "CARAVAN CRATE");
    add_actor(s, ax, az, "OLIVER SWANICK",  0, 0, 0,  1.8f,  6.2f,  85, 1, 0.02f, 2);
    add_actor(s, ax, az, "VULPES INCULTA",  0, 0, 0, -5.2f, -4.2f, 165, 10, 0.14f, 7);
    add_actor(s, ax, az, "VIPER GUNSLINGER",1, 0, 0,  7.0f, -6.5f,  80, 4, 0.08f, 4);
    add_actor(s, ax, az, "MOJAVE GECKO",    1, 0, 0,  6.0f,  9.5f,  58, 1, 0.04f, 3);
}

static void build_novac_exterior(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -1.5f, 0.0f, -13.5f,  1.6f, 3.8f, 1.8f, 0.0f, 0xFF327834u, 0, "DINKY LEG L");
    add_prop(s, ax, az,  1.5f, 0.0f, -13.5f,  1.6f, 3.8f, 1.8f, 0.0f, 0xFF327834u, 0, "DINKY LEG R");
    add_prop(s, ax, az,  0.0f, 3.6f, -13.0f,  4.2f, 3.6f, 5.2f, 0.0f, 0xFF3A883Cu, 0, "DINKY THE T-REX");
    add_prop(s, ax, az,  0.0f, 7.0f, -11.2f,  2.4f, 3.8f, 2.4f, 0.0f, 0xFF429644u, 0, "DINKY NECK");
    add_prop(s, ax, az,  0.0f, 9.6f, -9.6f,   3.0f, 2.2f, 4.0f, 0.0f, 0xFF4AA44Cu, 7, "DINKY MOUTH");
    add_prop(s, ax, az,  0.0f, 2.2f, -17.2f,  1.8f, 1.8f, 5.0f, 0.0f, 0xFF307232u, 0, "DINKY TAIL");

    add_prop(s, ax, az, -11.5f, 0.0f, -4.0f,  4.6f, 3.2f, 13.0f, 0.0f, 0xFF567494u, 0, "DINO DEE-LITE MOTEL");
    add_prop(s, ax, az,  11.5f, 0.0f, -6.5f,  5.2f, 2.8f, 4.8f, -0.1f, 0xFF4A6882u, 0, "DINO BITE GIFT SHOP");
    add_prop(s, ax, az,  11.5f, 3.0f, -6.5f,  4.4f, 0.9f, 0.4f, -0.1f, 0xFF40C0FFu, 7, "NO VACANCY SIGN");
    add_prop(s, ax, az,  -8.2f, 0.0f, -1.6f,  1.0f, 0.85f, 1.0f, 0.1f, 0xFF3E6082u, 5, "JEANNIE MAY'S SAFE");
    tag_last_prop(s, 1, 0, 0); /* Very Easy (0) Safe holding Jeannie May's Bill of Sale! */
    add_prop(s, ax, az,  -4.0f, 0.0f,  2.5f,  1.1f, 0.9f, 1.1f,  0.2f, 0xFF3C5C7Du, 5, "MOTEL LOCKBOX");
    add_prop(s, ax, az,   7.5f, 0.0f, -12.0f, 1.1f, 0.9f, 1.1f, -0.1f, 0xFF3C5C7Du, 5, "RECON AMMO CRATE");

    add_actor(s, ax, az, "MANNY VARGAS",       0, 0, 0, -5.5f,  2.8f, 150, 6, 0.12f, 5);
    add_actor(s, ax, az, "JEANNIE MAY CRAWFORD",0, 0, 0, -7.4f, -6.4f, 110, 2, 0.04f, 3);
    add_actor(s, ax, az, "CRAIG BOONE",        0, 0, 0, -2.5f, -5.0f, 180, 8, 0.15f, 6);
    add_actor(s, ax, az, "CLIFF BRISCOE",      0, 1, 0,  6.5f, -3.2f, 110, 2, 0.05f, 3);
    add_actor(s, ax, az, "VIPER GUNSLINGER",   1, 0, 0,  8.5f, -14.0f, 80, 4, 0.08f, 4);
    add_actor(s, ax, az, "NIGHTKIN STALKER",   1, 0, 0, -8.5f, -15.5f, 105, 6, 0.10f, 5);
    add_actor(s, ax, az, "MOJAVE GECKO",       1, 0, 0,  3.5f, -17.0f, 55, 1, 0.04f, 3);
}

static void build_helios_roadside(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -11.0f, 0.0f, -4.0f, 3.6f, 12.5f, 3.6f, 0.0f, 0xFF6A7A88u, 1, "HELIOS SOLAR TOWER");
    add_prop(s, ax, az, -11.0f, 11.2f,-4.0f, 5.2f,  1.2f, 5.2f, 0.0f, 0xFF55E0FFu, 7, "HELIOS COLLECTOR");
    add_prop(s, ax, az,  -4.0f, 0.0f, -9.0f, 3.2f,  1.4f, 1.8f, 0.3f, 0xFF7090B0u, 0, "SOLAR MIRROR");
    add_prop(s, ax, az,   4.5f, 0.0f, -9.0f, 3.2f,  1.4f, 1.8f,-0.3f, 0xFF7090B0u, 0, "SOLAR MIRROR");
    add_prop(s, ax, az,   9.0f, 0.0f,  5.0f, 4.0f,  2.2f, 0.3f, 0.1f, 0xFF425468u, 4, "NORTH: BOULDER CITY");
    add_prop(s, ax, az,   3.0f, 0.0f,  2.0f, 1.2f,  0.9f, 1.2f, 0.0f, 0xFF3C5C7Du, 5, "NCR SOLAR CRATE");
    add_actor(s, ax, az, "FANTASTIC (HELIOS)", 0, 0, 0, -3.0f,  4.5f, 125, 3, 0.05f, 4);
    add_actor(s, ax, az, "RADSCORPION",        1, 0, 0,  6.5f, -4.0f,  95, 6, 0.12f, 5);
    add_actor(s, ax, az, "MOJAVE GECKO",       1, 0, 0, -5.0f,  9.0f,  60, 2, 0.05f, 4);
}

static void build_boulder_city_exterior(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f,  1.5f,   2.2f, 4.6f, 2.2f, 0.0f,  0xFF687480u, 1, "BOULDER MEMORIAL");
    add_prop(s, ax, az, -9.5f, 0.0f, -10.5f,  7.5f, 3.6f, 5.0f, 0.12f, 0xFF505A66u, 0, "KHAN RUIN NORTH");
    add_prop(s, ax, az,  9.5f, 0.0f, -10.0f,  6.8f, 3.2f, 5.2f, -0.1f, 0xFF4A5460u, 0, "KHAN RUIN EAST");
    add_prop(s, ax, az, -5.0f, 0.0f, -2.5f,   5.2f, 1.2f, 0.9f, 0.08f, 0xFF4B6070u, 2, "NCR SANDBAGS");
    add_prop(s, ax, az,  5.0f, 0.0f, -2.5f,   5.2f, 1.2f, 0.9f, -0.08f,0xFF4B6070u, 2, "NCR SANDBAGS");
    add_prop(s, ax, az,  0.0f, 0.0f, -16.5f,  9.0f, 2.8f, 1.2f, 0.0f,  0xFF464E58u, 0, "SHATTERED WALL");
    add_prop(s, ax, az, -2.0f, 0.0f, -6.5f,   1.1f, 0.9f, 1.1f, 0.1f,  0xFF3C5C7Du, 5, "NCR AMMO CRATE");
    add_prop(s, ax, az,  3.5f, 0.0f, -13.0f,  1.1f, 0.9f, 1.1f, -0.2f, 0xFF3C5C7Du, 5, "KHAN FOOTLOCKER");

    int khans_hostile = (s->story_mask & STORY_BOULDER_TRUCE) ? 0 : 1;
    add_actor(s, ax, az, "LT. MONROE (NCR)", 0, 0, 0, -3.5f,  4.2f, 165, 6, 0.12f, 5);
    add_actor(s, ax, az, "VERONICA",         0, 0, 0,  4.8f,  4.5f, 225, 14, 0.16f, 6);
    add_actor(s, ax, az, "JESSUP (KHANS)",   0, 0, 0,  0.5f, -7.2f, 145, 5, 0.10f, 5);
    add_actor(s, ax, az, "KHAN GUARD",       khans_hostile, 0, 0, -5.5f, -11.5f, 85, 4, 0.08f, 4);
    add_actor(s, ax, az, "KHAN RIFLEMAN",    khans_hostile, 0, 0,  6.0f, -11.0f, 90, 5, 0.08f, 5);
}

static void build_sloan_quarry(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -9.2f, 0.0f, -4.0f, 6.4f, 3.2f, 4.8f, 0.1f,  0xFF565E68u, 0, "SLOAN MINING SHACK");
    add_prop(s, ax, az,  8.2f, 0.0f, -8.5f, 5.8f, 4.4f, 5.0f,-0.25f, 0xFF8A9AB0u, 2, "QUARRY CLIFF");
    add_prop(s, ax, az, 12.0f, 0.0f, -2.5f, 4.2f, 2.8f, 3.6f, 0.4f,  0xFF8292A8u, 2, "QUARRY BOULDER");
    add_prop(s, ax, az, -6.2f, 0.0f,  8.5f, 4.2f, 2.4f, 0.3f, 0.3f,  0xFF425468u, 4, "DANGER: QUARRY ROAD");
    add_prop(s, ax, az, -13.5f,0.0f,  4.0f, 1.4f, 7.6f, 1.4f, 0.0f,  0xFF5E6A74u, 1, "POWER PYLON");
    add_prop_styled(s, ax, az, 8.8f, 0.0f, 7.2f, 3.8f, 1.4f, 1.7f, -0.5f, 0xFF6E7A84u, 4, 21, INT_NONE, "RUSTED CORVEGA");
    add_prop(s, ax, az,  4.5f, 0.0f,  2.5f, 1.2f, 0.9f, 1.2f, 0.0f,  0xFF3C5C7Du, 5, "MINER TOOLBOX");
    add_prop(s, ax, az, -14.0f,0.0f, -10.0f, 0.45f, 2.5f, 0.45f, 0.2f, 0xFF3E7245u, 3, NULL);
    add_actor(s, ax, az, "CHOMPS LEWIS",    0, 0, 0, -3.5f,  3.0f, 130, 3, 0.06f, 4);
    add_actor(s, ax, az, "YOUNG DEATHCLAW", 1, 0, 0,  6.5f, -9.5f, 155, 8, 0.15f, 7);
    add_actor(s, ax, az, "QUARRY RAIDER",   1, 0, 0, -1.5f, -12.0f, 85, 4, 0.08f, 5);
}

static void build_strip_exterior(EngineState *s, float ax, float az) {
    /* Towering LUCKY 38 Needle + Glowing Crown + Enterable Penthouse Door! */
    add_prop(s, ax, az,  0.0f,  0.0f, -19.5f, 4.6f, 15.5f, 4.6f, 0.0f, 0xFF666A78u, 1, "LUCKY 38 TOWER");
    add_prop(s, ax, az,  0.0f, 12.2f, -19.5f, 9.2f,  1.8f, 9.2f, 0.0f, 0xFF42B6FFu, 7, "LUCKY 38 CROWN");
    add_prop_ex(s, ax, az, 0.0f, 0.0f, -17.1f, 1.65f, 2.55f, 0.35f, 0.0f, 0xFF48A868u, 6, INT_LUCKY_38, "LUCKY 38 PENTHOUSE");

    /* THE TOPS CASINO + Flush Neon Entrance Door */
    add_prop(s, ax, az, -11.0f, 0.0f, -8.5f,  8.0f, 6.2f, 6.4f, 0.0f, 0xFF564838u, 0, "THE TOPS CASINO");
    add_prop(s, ax, az, -11.0f, 4.2f, -5.2f,  4.8f, 1.4f, 0.5f, 0.0f, 0xFF40D8FFu, 7, "THE TOPS NEON");
    add_prop_ex(s, ax, az, -11.0f, 0.0f, -5.22f, 1.6f, 2.5f, 0.35f, 0.0f, 0xFF42B6FFu, 6, INT_THE_TOPS, "THE TOPS CASINO");

    add_prop(s, ax, az,  11.0f, 0.0f, -8.5f,  8.0f, 5.8f, 6.2f, 0.0f, 0xFF3E2656u, 0, "GOMORRAH CASINO");
    add_prop(s, ax, az,  11.0f, 3.8f, -5.2f,  4.4f, 1.3f, 0.5f, 0.0f, 0xFF5050FFu, 7, "GOMORRAH NEON");
    add_prop(s, ax, az,  -5.5f, 0.0f,  3.5f,  0.4f, 4.2f, 0.4f, 0.0f, 0xFF60E0FFu, 7, "STRIP LAMP");
    add_prop(s, ax, az,   5.5f, 0.0f,  3.5f,  0.4f, 4.2f, 0.4f, 0.0f, 0xFF60E0FFu, 7, "STRIP LAMP");
    add_prop(s, ax, az,  -6.4f, 0.0f, -1.5f,  0.5f, 4.8f, 0.5f, 0.0f, 0xFF3A7E44u, 3, "STRIP PALM");
    add_prop(s, ax, az,   6.4f, 0.0f, -1.5f,  0.5f, 4.8f, 0.5f, 0.6f, 0xFF3A7E44u, 3, "STRIP PALM");
    add_prop(s, ax, az,   2.8f, 0.0f, -11.5f, 1.1f, 0.9f, 1.1f, 0.0f, 0xFF3C5C7Du, 5, "STRIP SUPPLY CASE");

    add_actor(s, ax, az, "VICTOR (STRIP)",     0, 0, 0,  0.0f,  3.2f, 260, 14, 0.20f, 7);
    add_actor(s, ax, az, "SWANK (TOPS)",       0, 0, 0, -7.2f, -2.5f, 140, 4, 0.08f, 5);
    add_actor(s, ax, az, "AMB. CROCKER (NCR)", 0, 0, 0,  5.2f, -2.5f, 150, 5, 0.10f, 6);
    add_actor(s, ax, az, "SECURITRON MK I",    0, 0, 0,  3.8f, -14.5f, 240, 14, 0.22f, 7);
    add_actor(s, ax, az, "CHAIRMEN THUG",      1, 0, 0,  5.5f, -11.5f, 95, 5, 0.08f, 5);
}

#ifndef TARGET_PSP
void engine_apply_cpu_clock(int mhz_222) { (void)mhz_222; }
#endif

static void build_gun_runners(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -8.5f,  5.0f, 3.4f, 4.5f, 0.0f, 0xFF485A68u, 0, "GUN RUNNERS KIOSK");
    add_prop(s, ax, az,  0.0f, 3.4f, -6.2f,  4.2f, 1.0f, 0.35f,0.0f, 0xFF40C0FFu, 7, "GUN RUNNERS SIGN");
    add_prop(s, ax, az, -9.5f, 0.0f, -12.0f, 7.0f, 4.0f, 5.5f, 0.0f, 0xFF404850u, 0, "FACTORY WALL");
    add_prop(s, ax, az,  3.5f, 0.0f, -4.5f,  1.2f, 0.9f, 1.2f, 0.1f, 0xFF3C5C7Du, 5, "ARSENAL CRATE");
    /* New Vegas Medical Clinic (Dr. Usanagi's 9 Cybernetic Implants — right east of Gun Runners!) */
    add_prop(s, ax, az, 12.5f, 0.0f, -9.0f,  7.6f, 4.2f, 5.6f, 0.0f, 0xFF98A6AAu, 0, "NEW VEGAS CLINIC");
    add_prop_styled(s, ax, az, 10.5f, 0.0f, -4.6f, 1.2f, 0.72f, 2.0f, 0.0f, 0xFF687A5Cu, 7, 1, INT_NONE, "SURGICAL BED");
    add_actor(s, ax, az, "VENDORTRON",    0, 1, 0,  0.0f, -5.2f, 300, 15, 0.25f, 8);
    add_actor(s, ax, az, "DR. USANAGI",   0, 0, 1,  9.2f, -3.5f, 160,  6, 0.10f, 6);
    add_actor(s, ax, az, "FIEND RAIDER",  1, 0, 0, -8.0f, -5.0f, 90, 4, 0.08f, 5);
}

static void build_dlc_zone(EngineState *s, ZoneId zone) {
    float ax = 0.0f, az = 0.0f;
    if (zone == ZONE_SIERRA_MADRE) {
        s->weather = WEATHER_SIERRA_CLOUD;
        s->weather_timer = 180.0f;
        s->weather_intensity = 1.0f;
        /* Authentic Dead Money Spanish Villa Piazza + Tiered Fountain + Bell Tower + Looming Casino Spire! */
        add_prop(s, ax, az,  0.0f, 0.0f, -9.0f,  4.0f, 2.2f, 4.0f, 0.0f, 0xFF52445Au, 0, "VILLA FOUNTAIN");
        add_prop(s, ax, az, -10.5f, 0.0f, -13.5f, 4.8f, 10.5f, 4.8f, 0.0f, 0xFF42364Eu, 0, "SIERRA BELL TOWER");
        add_prop(s, ax, az,  10.5f, 0.0f, -10.0f, 6.8f, 4.8f, 5.2f, 0.0f, 0xFF48384Cu, 0, "VILLA ARCADE");
        add_prop(s, ax, az,   0.0f, 0.0f, -24.0f, 9.5f, 13.5f, 6.5f, 0.0f, 0xFF3E2A4Cu, 0, "SIERRA MADRE CASINO");
        add_prop_styled(s, ax, az, -5.2f, 0.0f, -4.5f, 0.85f, 2.1f, 0.85f, 0.0f, 0xFF3838D8u, 7, 24, INT_NONE, "COLLAR SPEAKER");
        tag_last_prop(s, 0, 0, 6); /* station_kind=6: Dead Money Wall-Mounted Bomb Collar Speaker! */
        add_prop_styled(s, ax, az,  6.5f, 0.0f, -6.0f, 1.7f, 1.25f, 1.25f, 0.0f, 0xFF44D4FFu, 7, 25, INT_NONE, "SIERRA VAULT GOLD");
        tag_last_prop(s, 0, 0, 7); /* station_kind=7: 37 Gold Bars Vault Pedestal! */
        add_prop_styled(s, ax, az,  4.2f, 0.0f, -6.2f, 0.90f, 1.55f, 0.80f, 0.0f, 0xFF386058u, 7, 17, INT_NONE, "ELIJAH HOLO TERMINAL");
        tag_last_prop(s, 0, 0, 10); /* station_kind=10: Dead Money Elijah Vault Climax! */
        add_prop(s, ax, az,  2.5f, 0.0f, -5.0f,  1.1f, 0.9f, 1.1f, 0.0f, 0xFF3C5C7Du, 5, "DEAN STASH");
        add_actor(s, ax, az, "GHOST HARVESTER", 1, 0, 0, -4.0f, -11.0f, 110, 5, 0.10f, 6);
        add_actor(s, ax, az, "GHOST TRAPPER",   1, 0, 0,  5.5f, -12.0f, 100, 4, 0.08f, 6);
        add_actor(s, ax, az, "DEAN DOMINO",     0, 0, 0, -3.5f,  3.0f,  150, 5, 0.10f, 6);
        add_actor(s, ax, az, "CHRISTINE ROYCE", 0, 0, 0,  3.2f,  3.2f,  160, 6, 0.10f, 7);
    } else if (zone == ZONE_ZION) {
        s->weather = WEATHER_ZION_RAIN;
        s->weather_timer = 110.0f;
        s->weather_intensity = 1.0f;
        /* Authentic Honest Hearts Zion Canyon: Red Navajo Sandstone Cliffs, Virgin River, Footbridge, Pines & Sorrows Camp! */
        add_prop(s, ax, az, -12.5f, 0.0f, -10.5f, 7.2f, 10.5f, 7.8f,  0.18f, 0xFF3A5288u, 2, "ZION RED BUTTE");
        add_prop(s, ax, az,  12.8f, 0.0f, -11.5f, 7.4f,  9.8f, 7.2f, -0.18f, 0xFF3A5288u, 2, "CANYON CLIFF");
        add_prop(s, ax, az, -15.5f, 0.0f,   2.5f, 5.8f,  7.5f, 6.2f,  0.30f, 0xFF3E568Cu, 2, "ZION RED BUTTE");
        add_prop(s, ax, az,  15.5f, 0.0f,   2.0f, 5.8f,  7.2f, 6.0f, -0.30f, 0xFF3E568Cu, 2, "CANYON CLIFF");
        add_prop_styled(s, ax, az, 0.0f, 0.0f, -3.5f, 24.0f, 0.16f, 4.4f, 0.0f, 0xFFD2A438u, 8, 31, INT_NONE, "VIRGIN RIVER");
        add_prop_styled(s, ax, az, 0.0f, 0.0f, -3.5f,  2.8f, 0.45f, 5.4f, 0.0f, 0xFF687E94u, 7, 32, INT_NONE, "ZION FOOTBRIDGE");
        add_prop(s, ax, az,   0.0f, 0.0f, -13.5f, 5.4f, 3.6f, 4.8f, 0.0f, 0xFF5C6B74u, 0, "SORROWS CAMP");
        add_prop(s, ax, az,  -6.8f, 0.0f,  -8.2f, 0.65f, 4.4f, 0.65f, 0.0f, 0xFF326E3Eu, 3, "ZION PINE");
        add_prop(s, ax, az,   7.2f, 0.0f,  -8.8f, 0.65f, 4.8f, 0.65f, 0.5f, 0xFF326E3Eu, 3, "ZION PINE");
        add_prop(s, ax, az,  -7.5f, 0.0f,   3.5f, 0.65f, 4.0f, 0.65f, 0.3f, 0xFF326E3Eu, 3, "ZION PINE");
        add_prop(s, ax, az,   7.8f, 0.0f,   4.0f, 0.65f, 4.2f, 0.65f,-0.4f, 0xFF326E3Eu, 3, "ZION PINE");
        add_prop(s, ax, az,   3.4f, 0.0f,   1.8f, 1.1f, 0.9f, 1.1f, 0.0f, 0xFF3C5C7Du, 5, "SURVIVALIST CACHE");
        add_prop_styled(s, ax, az, 5.2f, 0.0f, 1.6f, 0.85f, 1.45f, 0.75f, -0.3f, 0xFF385242u, 7, 17, INT_NONE, "SURVIVALIST TERMINAL");
        tag_last_prop(s, 0, 0, 11); /* station_kind=11: Randall Clark's Survivalist Terminal Log! */
        add_actor(s, ax, az, "JOSHUA GRAHAM",     0, 0, 0, -2.8f,  2.8f, 250, 12, 0.20f, 9);
        add_actor(s, ax, az, "DANIEL (NEW CANAAN)",0, 0, 0, 2.2f,  3.8f, 170,  6, 0.10f, 7);
        add_actor(s, ax, az, "WHITE LEGS SCOUT",  1, 0, 0, -4.5f, -10.5f, 95, 4, 0.08f, 6);
        add_actor(s, ax, az, "WHITE LEGS HUNTER", 1, 0, 0,  5.0f, -11.5f, 105, 5, 0.10f, 6);
    } else if (zone == ZONE_BIG_MT) {
        s->weather = WEATHER_CLEAR;
        s->weather_timer = 160.0f;
        /* Authentic Old World Blues Big MT: Geodesic Think Tank Dome, Tesla Coil Pylons, Atomic Mainframes & Think Tank Trio! */
        add_prop(s, ax, az,  0.0f, 0.0f, -15.5f, 10.5f, 7.6f, 8.8f, 0.0f, 0xFF988878u, 0, "THE THINK TANK DOME");
        add_prop_styled(s, ax, az, -10.0f, 0.0f, -7.5f, 2.0f, 8.2f, 2.0f, 0.0f, 0xFFB08458u, 7, 26, INT_NONE, "TESLA PYLON");
        add_prop_styled(s, ax, az,  10.0f, 0.0f, -7.5f, 2.0f, 8.2f, 2.0f, 0.0f, 0xFFB08458u, 7, 26, INT_NONE, "TESLA PYLON");
        add_prop_styled(s, ax, az,  -6.2f, 0.0f, -2.8f, 2.2f, 2.2f, 1.1f, 0.35f, 0xFF887C68u, 7, 27, INT_NONE, "BIG MT MAINFRAME");
        add_prop_styled(s, ax, az,   6.4f, 0.0f, -2.8f, 2.2f, 2.2f, 1.1f,-0.35f, 0xFF887C68u, 7, 27, INT_NONE, "BIG MT MAINFRAME");
        add_prop(s, ax, az,  3.2f, 0.0f,  1.2f,   1.1f, 0.9f, 1.1f, 0.0f, 0xFF3C5C7Du, 5, "BIG MT FOOTLOCKER");
        add_actor(s, ax, az, "DR. KLEIN",      0, 0, 0,  0.0f,  2.2f, 200, 10, 0.18f, 8);
        add_actor(s, ax, az, "DR. 0",          0, 0, 0, -3.2f,  1.4f, 180,  9, 0.16f, 8);
        add_actor(s, ax, az, "DR. DALA",       0, 0, 0,  3.2f,  1.4f, 180,  9, 0.16f, 8);
        add_actor(s, ax, az, "DR. MOBIUS (HOLO)",0, 0, 0, 0.0f, -4.2f, 240, 12, 0.20f, 9);
        add_actor(s, ax, az, "LOBOTOMITE",     1, 0, 0, -4.5f, -9.5f, 105, 5, 0.10f, 6);
        add_actor(s, ax, az, "X-42 ROBOSCORP", 1, 0, 0,  5.2f, -10.5f, 180, 12, 0.18f, 9);
    } else {
        s->weather = WEATHER_DUST_STORM;
        s->weather_timer = 140.0f;
        s->weather_intensity = 1.0f;
        /* Authentic Lonesome Road The Divide: Corrugated Hopeville Silo w/ Cyan Strip Lights, Collapsed I-15 Overpass & ICBM Warhead! */
        add_prop(s, ax, az,  0.0f, 0.0f, -15.5f,  6.2f, 11.5f, 6.2f, 0.0f, 0xFF4C545Eu, 1, "HOPEVILLE SILO");
        add_prop(s, ax, az, -9.5f, 0.0f, -8.5f,   7.2f, 3.8f, 5.2f, 0.18f, 0xFF424852u, 2, "COLLAPSED OVERPASS");
        add_prop(s, ax, az,  9.5f, 0.0f, -9.0f,   6.4f, 4.2f, 5.0f,-0.18f, 0xFF424852u, 2, "RUINED BUNKER");
        add_prop_styled(s, ax, az, 4.2f, 0.0f, -5.5f, 1.35f, 3.2f, 1.35f, 0.0f, 0xFF3850B8u, 7, 28, INT_NONE, "DIVIDE WARHEAD");
        tag_last_prop(s, 0, 0, 8); /* station_kind=8: Half-buried Lonesome Road ICBM Nuclear Warhead! */
        add_prop(s, ax, az, -2.8f, 0.0f, -5.0f,   1.1f, 0.9f, 1.1f, 0.0f,  0xFF3C5C7Du, 5, "COMMISSARY CACHE");
        add_actor(s, ax, az, "ED-E (DIVIDE)",   0, 0, 0, -2.2f,  3.5f, 190, 10, 0.15f, 7);
        add_actor(s, ax, az, "ULYSSES",         0, 0, 0,  0.5f, -9.0f, 260, 16, 0.22f, 10);
        add_actor(s, ax, az, "MARKED TROOPER",  1, 0, 0, -5.2f, -10.5f, 120, 7, 0.12f, 7);
        add_actor(s, ax, az, "MARKED SCOUT",    1, 0, 0,  6.0f, -11.5f, 110, 6, 0.10f, 7);
    }
}

static void build_goodsprings_source(EngineState *s, float ax, float az) {
    add_prop_styled(s, ax, az, 0.0f, 0.0f, -4.0f, 7.2f, 0.16f, 5.8f, 0.0f, 0xFFC2983Cu, 8, 31, INT_NONE, "SPRING WATERHOLE");
    add_prop(s, ax, az, -8.5f, 0.0f, -5.0f, 4.8f, 2.8f, 3.8f, 0.15f, 0xFF56708Cu, 0, "PUMP TRAILER");
    add_prop(s, ax, az,  8.5f, 0.0f,  2.0f, 3.2f, 1.5f, 2.8f,-0.25f, 0xFF6A84A2u, 2, NULL);
    add_prop(s, ax, az, -5.0f, 0.0f,  6.5f, 0.45f, 2.3f, 0.45f, 0.0f, 0xFF3E7245u, 3, NULL);
    add_prop(s, ax, az,  4.0f, 0.0f, -1.5f, 1.1f, 0.85f, 1.1f, 0.2f, 0xFF3E6082u, 5, "PROSPECTOR STASH");
    add_prop_styled(s, ax, az, -4.5f, 0.0f, -0.5f, 1.2f, 0.45f, 1.2f, 0.0f, 0xFF38528Eu, 7, 18, INT_NONE, "SOURCE CAMPFIRE");
    tag_last_prop(s, 0, 0, 3);
    add_actor(s, ax, az, "BARTON THORN",  0, 0, 0, -4.2f,  3.5f, 115, 3, 0.05f, 3);
    add_actor(s, ax, az, "MOJAVE GECKO",  1, 0, 0,  3.5f, -7.5f,  68, 1, 0.04f, 3);
    add_actor(s, ax, az, "GOLDEN GECKO",  1, 0, 0, -2.5f, -9.0f,  85, 2, 0.06f, 4);
}

static void build_mojave_outpost(EngineState *s, float ax, float az) {
    /* Giant Iconic Ranger Unification Statue + NCR Headquarters & Barracks! */
    add_prop(s, ax, az, -2.6f, 0.0f, -14.0f, 2.6f, 12.5f, 2.6f, 0.0f, 0xFF6A747Eu, 1, "RANGER STATUE W");
    add_prop(s, ax, az,  2.6f, 0.0f, -14.0f, 2.6f, 12.5f, 2.6f, 0.0f, 0xFF6A747Eu, 1, "RANGER STATUE E");
    add_prop(s, ax, az,  0.0f, 7.0f, -14.0f, 6.2f,  1.2f, 1.6f, 0.0f, 0xFF7A848Eu, 7, "UNIFICATION HANDSHAKE");
    add_prop(s, ax, az, -11.0f,0.0f,  -4.0f, 7.0f,  3.8f, 5.2f, 0.1f, 0xFF566B7Cu, 0, "NCR HEADQUARTERS");
    add_prop(s, ax, az,  10.5f,0.0f,  -3.5f, 6.8f,  3.5f, 5.0f,-0.1f, 0xFF526674u, 0, "MOJAVE BARRACKS");
    add_prop(s, ax, az,   0.0f,0.0f,   4.5f, 1.2f,  0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "NCR ARMORY CRATE");
    add_actor(s, ax, az, "RANGER GHOST",  0, 0, 0, -5.5f,  2.0f, 190, 12, 0.18f, 7);
    add_actor(s, ax, az, "CASS",          0, 0, 0, -1.5f,  3.8f, 200, 8,  0.12f, 5);
    add_actor(s, ax, az, "LACEY (NCR)",   0, 1, 0,  6.0f,  2.2f, 130, 4,  0.08f, 4);
    add_actor(s, ax, az, "ANT RAIDER",    1, 0, 0,  2.0f,  11.0f, 88, 4,  0.08f, 4);
}

static void build_wolfhorn_ranch(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -7.5f, 0.0f, -6.5f, 6.4f, 3.2f, 4.8f, 0.08f, 0xFF546C84u, 0, "WOLFHORN FARMHOUSE");
    add_prop(s, ax, az,  7.5f, 0.0f, -4.0f, 2.8f, 6.5f, 2.8f, 0.0f,  0xFF5C6C7Eu, 1, "WATER TOWER");
    add_prop(s, ax, az, -9.5f, 0.0f,  4.0f, 3.2f, 1.5f, 2.8f, 0.3f,  0xFF6A84A2u, 2, NULL);
    add_prop(s, ax, az,  0.5f, 0.0f, -2.5f, 1.2f, 0.9f, 1.2f, 0.1f,  0xFF3E6082u, 5, "ULYSSES FOOTLOCKER");
    add_actor(s, ax, az, "VIPER LEADER",    1, 0, 0, -3.5f, -1.0f,  98, 5, 0.09f, 5);
    add_actor(s, ax, az, "VIPER GUNSLINGER",1, 0, 0,  5.0f, -5.5f,  84, 4, 0.08f, 4);
    add_actor(s, ax, az, "RADSCORPION",     1, 0, 0,  1.5f,  7.5f,  96, 6, 0.12f, 5);
}

static void build_repconn_test_site(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -14.5f, 8.6f, 7.2f, 7.6f, 0.0f, 0xFF626C78u, 0, "REPCONN LAUNCH DOME");
    add_prop(s, ax, az, -9.5f, 0.0f,  -8.0f, 3.4f, 10.5f,3.4f, 0.0f, 0xFF727C88u, 1, "ROCKET GANTRY W");
    add_prop(s, ax, az,  9.5f, 0.0f,  -8.0f, 3.4f, 10.5f,3.4f, 0.0f, 0xFF727C88u, 1, "ROCKET GANTRY E");
    add_prop(s, ax, az,  0.0f, 0.0f,  -4.0f, 1.2f, 0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "REPCONN TECH CASE");
    add_actor(s, ax, az, "JASON BRIGHT",    0, 0, 0, -4.0f,  3.0f, 145, 5, 0.10f, 5);
    add_actor(s, ax, az, "NIGHTKIN STALKER",1, 0, 0,  4.5f, -7.5f, 130, 8, 0.14f, 6);
    add_actor(s, ax, az, "FERAL GHOUL",     1, 0, 0, -5.5f, -8.5f,  85, 2, 0.05f, 5);
}

static void build_eldorado_substation(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -8.0f, 0.0f, -8.0f, 2.2f, 9.5f, 2.2f, 0.0f, 0xFF5C6874u, 1, "POWER PYLON W");
    add_prop(s, ax, az,  8.0f, 0.0f, -8.0f, 2.2f, 9.5f, 2.2f, 0.0f, 0xFF5C6874u, 1, "POWER PYLON E");
    add_prop(s, ax, az,  0.0f, 0.0f, -11.0f,7.2f, 3.8f, 5.2f, 0.0f, 0xFF4C5A68u, 0, "EL DORADO RELAY");
    add_prop(s, ax, az,  3.0f, 0.0f,  -3.5f,1.2f, 0.9f, 1.2f, 0.2f, 0xFF3E6082u, 5, "SUBSTATION TOOLBOX");
    add_actor(s, ax, az, "VIOLET (FIEND)",  1, 0, 0, -4.0f, -4.0f, 128, 6, 0.10f, 6);
    add_actor(s, ax, az, "FIEND FLAMER",    1, 0, 0,  5.0f, -5.0f, 118, 6, 0.10f, 6);
    add_actor(s, ax, az, "RADSCORPION",     1, 0, 0,  0.0f,  6.5f, 100, 7, 0.12f, 5);
}

static void build_freeside_gate(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -10.0f, 0.0f, -8.5f, 7.6f, 4.4f, 5.4f, 0.0f, 0xFF4E5C6Au, 0, "MICK AND RALPH'S");
    add_prop(s, ax, az,  10.0f, 0.0f, -8.5f, 7.6f, 4.8f, 5.4f, 0.0f, 0xFF584C42u, 0, "KING'S SCHOOL");
    add_prop(s, ax, az,   0.0f, 0.0f,-15.5f, 9.5f, 4.6f, 1.4f, 0.0f, 0xFF484E58u, 0, "STRIP NORTH GATE");
    add_prop(s, ax, az,   0.0f, 4.6f,-14.8f, 6.2f, 1.2f, 0.4f, 0.0f, 0xFF40D8FFu, 7, "NEW VEGAS STRIP");
    add_prop(s, ax, az,  -2.5f, 0.0f, -4.5f, 1.2f, 0.9f, 1.2f, 0.1f, 0xFF3E6082u, 5, "FREESIDE STASH");
    add_actor(s, ax, az, "THE KING",        0, 0, 0,  6.0f, -2.0f, 185, 8, 0.14f, 7);
    add_actor(s, ax, az, "REX (CYBERDOG)",  0, 0, 0,  8.0f, -1.2f, 230, 12, 0.16f, 6);
    add_actor(s, ax, az, "ARCADE GANNON",   0, 0, 0, -1.5f,  2.8f, 195, 10, 0.14f, 6);
    add_actor(s, ax, az, "MICK & RALPH",    0, 1, 0, -6.0f, -2.0f, 135, 4, 0.08f, 5);
    add_actor(s, ax, az, "FREESIDE THUG",   1, 0, 0,  2.5f, -9.5f,  98, 5, 0.08f, 6);
    add_actor(s, ax, az, "FREESIDE RAIDER", 1, 0, 0, -4.5f,-10.5f, 105, 5, 0.09f, 6);
}

static void build_camp_searchlight(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -8.5f, 0.0f, -8.0f, 7.2f, 4.0f, 5.2f, 0.0f, 0xFF4C6848u, 0, "SEARCHLIGHT FIRE STA");
    add_prop(s, ax, az,  8.5f, 0.0f, -7.5f, 6.2f, 3.6f, 4.8f, 0.1f, 0xFF54684Cu, 0, "NCR POLICE STATION");
    add_prop(s, ax, az,  0.0f, 0.0f, -4.5f, 1.2f, 0.9f, 1.2f, 0.0f, 0xFF56CC64u, 5, "RADIATION CACHE");
    add_actor(s, ax, az, "FERAL GHOUL TROOPER", 1, 0, 0, -3.5f, -2.5f, 108, 4, 0.08f, 6);
    add_actor(s, ax, az, "GLOWING ONE",         1, 0, 0,  4.5f, -3.5f, 155, 6, 0.12f, 8);
}

static void build_cottonwood_cove(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -9.0f, 0.0f, -8.0f, 7.2f, 3.8f, 5.0f, 0.0f, 0xFF3E346Eu, 0, "LEGION HEADQUARTERS");
    add_prop_styled(s, ax, az, 12.5f, 0.0f, -5.0f, 10.5f, 0.16f, 22.0f, 0.0f, 0xFFC2983Cu, 8, 31, INT_NONE, "COLORADO RIVER");
    add_prop(s, ax, az,  9.5f, 0.0f, -5.0f, 5.8f, 1.2f, 9.0f, 0.0f, 0xFF5E748Cu, 4, "COLORADO FERRY PIER");
    add_prop(s, ax, az,  0.0f, 0.0f, -4.0f, 1.2f, 0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "LEGION SUPPLY CHEST");
    add_actor(s, ax, az, "CURSOR LUCULLUS",   0, 0, 0,  4.0f,  1.5f, 175, 10, 0.14f, 8);
    add_actor(s, ax, az, "LEGION DECURION",   1, 0, 0, -4.0f, -3.0f, 138, 10, 0.15f, 7);
    add_actor(s, ax, az, "LEGION RECRUIT",    1, 0, 0,  2.0f, -7.0f, 105,  6, 0.10f, 6);
}

static void build_nelson_outpost(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -8.0f, 0.0f, -8.0f, 6.8f, 3.6f, 5.0f, 0.0f, 0xFF42386Au, 0, "NELSON BARRACKS");
    add_prop(s, ax, az,  7.5f, 0.0f, -6.5f, 5.6f, 3.2f, 4.4f, 0.1f, 0xFF4A3C60u, 0, "LEGION COMMAND");
    add_prop(s, ax, az,  0.0f, 0.0f, -3.5f, 1.2f, 0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "NELSON ARMORY");
    add_actor(s, ax, az, "DEAD SEA (LEGION)", 1, 0, 0, -2.5f, -3.0f, 165, 12, 0.16f, 8);
    add_actor(s, ax, az, "LEGION VEXILLARIUS",1, 0, 0,  4.5f, -4.5f, 140, 10, 0.14f, 7);
}

static void build_forlorn_hope(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -9.5f, 0.0f, -7.5f, 7.6f, 3.6f, 5.4f, 0.0f, 0xFF4E6254u, 0, "NCR COMMAND TENT");
    add_prop(s, ax, az,  9.5f, 0.0f, -7.5f, 7.2f, 3.6f, 5.2f, 0.0f, 0xFF566858u, 0, "FIELD MEDICAL TENT");
    add_prop(s, ax, az,  0.0f, 0.0f,  5.0f, 1.2f, 0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "NCR SUPPLY CRATE");
    add_actor(s, ax, az, "MAJOR POLATLI",    0, 0, 0, -4.5f,  1.5f, 175, 10, 0.14f, 7);
    add_actor(s, ax, az, "DR. RICHARDS",     0, 0, 1,  5.0f,  1.5f, 125,  4, 0.08f, 5);
    add_actor(s, ax, az, "NCR TROOPER",      0, 0, 0,  0.0f, -5.0f, 140, 10, 0.14f, 6);
}

static void build_hoover_dam(EngineState *s, float ax, float az) {
    add_prop_styled(s, ax, az, 0.0f, 0.0f, -22.5f, 30.0f, 0.18f, 12.0f, 0.0f, 0xFFD0A038u, 8, 31, INT_NONE, "LAKE MEAD RESERVOIR");
    add_prop(s, ax, az,  0.0f, 0.0f, -15.5f, 22.0f, 11.0f, 4.2f, 0.0f, 0xFF9EA6AAu, 0, "HOOVER DAM CREST");
    add_prop(s, ax, az, -8.5f, 0.0f, -12.5f,  3.2f, 14.5f, 3.2f, 0.0f, 0xFF88949Cu, 1, "INTAKE TOWER W");
    add_prop(s, ax, az,  8.5f, 0.0f, -12.5f,  3.2f, 14.5f, 3.2f, 0.0f, 0xFF88949Cu, 1, "INTAKE TOWER E");
    add_prop(s, ax, az,  0.0f, 0.0f,  -4.5f,  1.2f,  0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "DAM SECURITY LOCKER");
    add_actor(s, ax, az, "RANGER GRANT",       0, 0, 0, -5.0f,  1.5f, 210, 16, 0.20f, 9);
    add_actor(s, ax, az, "LEGATE LANIUS",      0, 0, 0,  0.0f, -9.2f, 360, 22, 0.26f, 12);
    add_actor(s, ax, az, "NCR HEAVY TROOPER",  0, 0, 0,  5.5f,  1.0f, 220, 20, 0.22f, 9);
    add_actor(s, ax, az, "LEGION ASSASSIN",    1, 0, 0,  3.5f, -7.5f, 175, 14, 0.18f, 9);
}

static void build_the_fort(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -13.5f, 10.5f, 5.2f, 7.2f, 0.0f, 0xFF34287Cu, 0, "CAESAR'S PAVILION");
    add_prop(s, ax, az, -11.0f,0.0f,  -6.0f,  5.6f, 4.2f, 5.2f, 0.0f, 0xFF3E2E68u, 0, "WEATHER STATION");
    add_prop_styled(s, ax, az, -7.2f, 0.0f, -3.2f, 0.90f, 1.55f, 0.80f, 0.45f, 0xFF385A4Cu, 7, 17, INT_NONE, "SECURITRON VAULT");
    tag_last_prop(s, 0, 0, 9); /* station_kind=9: Act II Securitron Mk II Upgrade vs. Destroy! */
    add_prop(s, ax, az,  10.5f,0.0f,  -5.5f,  6.4f, 3.2f, 6.4f, 0.0f, 0xFF60544Cu, 4, "FORT ARENA PIT");
    add_prop(s, ax, az,  0.0f, 0.0f,  -3.5f,  1.2f, 0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "PRAETORIAN CHEST");
    int guards_hostile = (s->player_stats.factions[FNV_FAC_LEGION].infamy >= 45 &&
                          !(s->story_mask4 & STORY4_MARK_OF_CAESAR)) ? 1 : 0;
    add_actor(s, ax, az, "CAESAR",            0, 0, 0,  0.0f, -7.5f, 260, 14, 0.20f, 10);
    add_actor(s, ax, az, "CENTURION SILUS",   guards_hostile, 0, 0, -4.0f, -3.5f, 195, 16, 0.20f, 10);
    add_actor(s, ax, az, "PRAETORIAN GUARD",  guards_hostile, 0, 0,  4.5f, -4.5f, 210, 18, 0.20f, 10);
}

static void build_camp_golf(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -12.5f, 11.5f, 5.4f, 7.0f, 0.0f, 0xFF9EAAB8u, 0, "HOUSE RESORT HQ");
    add_prop(s, ax, az, -10.5f,0.0f,  -3.0f,  6.0f, 3.2f, 4.8f, 0.1f, 0xFF546858u, 0, "RANGER BARRACKS");
    add_prop(s, ax, az,  4.0f, 0.0f,  -3.5f,  1.2f, 0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "RANGER GEAR CRATE");
    add_actor(s, ax, az, "CHIEF HANLON",      0, 0, 0, -3.0f,  1.5f, 180, 14, 0.16f, 8);
    add_actor(s, ax, az, "NCR VETERAN RANGER",0, 0, 0,  5.0f,  0.5f, 230, 20, 0.22f, 10);
}

static void build_black_mountain(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -12.0f,  2.4f, 18.0f, 2.4f, 0.0f, 0xFF6A727Au, 1, "BLACK MTN TOWER");
    add_prop(s, ax, az, -8.5f, 0.0f,  -8.0f,  6.8f,  3.8f, 5.0f, 0.0f, 0xFF56626Cu, 0, "BROADCAST BLDG");
    add_prop(s, ax, az,  4.0f, 0.0f,  -4.0f,  1.2f,  0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "MUTANT FOOTLOCKER");
    add_actor(s, ax, az, "RAUL TEJADA",       0, 0, 0, -5.5f,  3.2f, 205, 10, 0.14f, 7);
    add_actor(s, ax, az, "SUPER MUTANT BRUTE",1, 0, 0, -3.5f, -3.0f, 215, 14, 0.18f, 9);
    add_actor(s, ax, az, "NIGHTKIN MASTER",   1, 0, 0,  5.0f, -5.5f, 230, 16, 0.18f, 10);
}

static void build_hidden_valley(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -11.5f,  8.4f,  3.4f, 6.2f, 0.0f, 0xFF626C76u, 0, "BOS BUNKER HATCH");
    add_prop(s, ax, az, -9.5f, 0.0f,  -5.5f,  4.2f,  2.2f, 3.8f, 0.2f, 0xFF6C84A0u, 2, NULL);
    add_prop(s, ax, az,  9.5f, 0.0f,  -5.5f,  4.2f,  2.2f, 3.8f,-0.2f, 0xFF6C84A0u, 2, NULL);
    add_prop(s, ax, az,  2.5f, 0.0f,  -3.5f,  1.2f,  0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "BOS ENERGY CRATE");
    add_actor(s, ax, az, "ELDER MCNAMARA",    0, 0, 0, -3.5f,  1.5f, 195, 22, 0.24f, 9);
    add_actor(s, ax, az, "BOS PALADIN",       0, 0, 0,  4.5f,  0.5f, 240, 22, 0.25f, 10);
}

static void build_camp_mccarran(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -14.5f, 16.0f,  6.4f, 7.6f, 0.0f, 0xFF7C8A94u, 0, "MCCARRAN TERMINAL");
    add_prop(s, ax, az, -12.0f,0.0f,  -4.0f,  6.2f,  3.4f, 4.8f, 0.0f, 0xFF566858u, 0, "NCR CONCOURSE");
    add_prop(s, ax, az,  5.0f, 0.0f,  -4.0f,  1.2f,  0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "QUARTERMASTER BOX");
    add_actor(s, ax, az, "COLONEL HSU",       0, 0, 0, -4.0f,  1.5f, 175, 10, 0.14f, 8);
    add_actor(s, ax, az, "DRIVER NEPHI",      1, 0, 0,  6.5f,  8.5f, 145,  7, 0.12f, 7);
    add_actor(s, ax, az, "COOK-COOK",         1, 0, 0, -8.5f,  9.5f, 150,  7, 0.12f, 7);
    add_actor(s, ax, az, "MOTOR-RUNNER",      1, 0, 0,  1.0f, 13.5f, 165,  9, 0.14f, 8);
}

static void build_nellis_afb(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -13.5f, 14.0f,  6.2f, 8.2f, 0.0f, 0xFF6E7A82u, 0, "NELLIS HANGAR");
    add_prop(s, ax, az, -10.5f,0.0f,  -5.5f,  6.2f,  3.6f, 4.8f, 0.0f, 0xFF586670u, 0, "BOOMER MESS HALL");
    add_prop(s, ax, az,  3.5f, 0.0f,  -3.5f,  1.2f,  0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "BOOMER MUNITIONS");
    add_actor(s, ax, az, "PEARL (BOOMERS)",   0, 0, 0, -3.5f,  1.5f, 165,  8, 0.12f, 7);
    add_actor(s, ax, az, "BOOMER GUARD",      0, 0, 0,  5.0f,  0.5f, 185, 14, 0.16f, 8);
}

static void build_jacobstown(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -13.0f, 11.0f,  5.2f, 7.2f, 0.0f, 0xFF645A4Eu, 0, "JACOBSTOWN LODGE");
    add_prop(s, ax, az, -10.0f,0.0f,  -4.5f,  5.8f,  3.6f, 4.6f, 0.1f, 0xFF5C5248u, 0, "RED ROCK CAMP");
    add_prop(s, ax, az,  3.0f, 0.0f,  -3.5f,  1.2f,  0.9f, 1.2f, 0.0f, 0xFF3E6082u, 5, "LODGE FOOTLOCKER");
    add_actor(s, ax, az, "MARCUS (MUTANT)",   0, 0, 0, -3.5f,  1.5f, 260, 16, 0.20f, 10);
    add_actor(s, ax, az, "LILY BOWEN",        0, 0, 0,  3.8f,  2.5f, 320, 15, 0.20f, 9);
    add_actor(s, ax, az, "PAPA KHAN",         0, 0, 0, -7.8f,  0.5f, 195, 10, 0.14f, 8);
    add_actor(s, ax, az, "SPORE CARRIER",     1, 0, 0,  6.5f,  7.0f, 145,  7, 0.12f, 8);
}

static void build_goodsprings_cemetery(EngineState *s, float ax, float az) {
    add_prop(s, ax, az,  0.0f, 0.0f, -11.5f, 2.8f, 6.8f, 2.8f, 0.0f, 0xFF5C6C7Eu, 1, "WATER TOWER");
    add_prop(s, ax, az, -5.0f, 0.0f,  -4.0f, 0.85f, 1.55f, 0.25f, 0.12f, 0xFF6A7A88u, 4, "GRAVE MARKER");
    add_prop(s, ax, az,  5.0f, 0.0f,  -4.5f, 0.85f, 1.55f, 0.25f,-0.10f, 0xFF6A7A88u, 4, "GRAVE MARKER");
    add_prop(s, ax, az, -2.8f, 0.0f,  -7.2f, 0.85f, 1.45f, 0.25f, 0.06f, 0xFF6A7A88u, 4, "GRAVE MARKER");
    add_prop(s, ax, az,  3.2f, 0.0f,  -7.6f, 0.85f, 1.50f, 0.25f,-0.08f, 0xFF6A7A88u, 4, "GRAVE MARKER");
    add_prop(s, ax, az,  0.0f, 0.0f,  -3.0f, 2.1f, 0.42f, 2.8f, 0.0f, 0xFF6A8098u, 2, "SHALLOW GRAVE");
    add_prop(s, ax, az,  3.5f, 0.0f,  -2.5f, 1.1f, 0.85f, 1.1f, 0.2f, 0xFF3E6082u, 5, "GRAVE STASH");
    add_prop(s, ax, az, -9.0f, 0.0f,   2.0f, 0.45f, 2.4f, 0.45f, 0.0f, 0xFF3E7245u, 3, NULL);
    add_prop(s, ax, az,  9.5f, 0.0f,   3.0f, 0.45f, 2.6f, 0.45f, 0.5f, 0xFF3E7245u, 3, NULL);
    add_actor(s, ax, az, "BARK SCORPION",   1, 0, 0, -4.5f, -7.5f,  72, 3, 0.06f, 3);
    add_actor(s, ax, az, "RADSCORPION",     1, 0, 0,  5.5f, -8.0f,  95, 6, 0.10f, 4);
}

static void build_primm_pass(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -11.5f, 0.0f, -5.0f, 6.2f, 5.2f, 6.0f, 0.2f,  0xFF6A84A2u, 2, "CANYON WALL W");
    add_prop(s, ax, az,  11.5f, 0.0f, -5.0f, 6.2f, 5.2f, 6.0f,-0.2f,  0xFF6A84A2u, 2, "CANYON WALL E");
    add_prop(s, ax, az,  -2.5f, 0.0f, -8.5f, 4.4f, 1.8f, 2.4f, 0.35f, 0xFF4E6278u, 4, "WRECKED CARAVAN");
    add_prop(s, ax, az,   3.0f, 0.0f, -6.0f, 1.2f, 0.9f, 1.2f, 0.0f,  0xFF3E6082u, 5, "CARAVAN STRONGBOX");
    tag_last_prop(s, 3, 0, 0); /* Average(50) Lockbox */
    add_actor(s, ax, az, "BLIND DEATHCLAW", 1, 0, 0,  0.0f, -12.5f, 235, 14, 0.20f, 9);
    add_actor(s, ax, az, "VIPER SCOUT",     1, 0, 0, -4.0f,   5.0f,  80,  4, 0.08f, 4);
}

static void build_gibson_scrap_yard(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -8.0f, 0.0f, -8.0f, 6.4f, 3.2f, 4.8f, 0.08f, 0xFF566E88u, 0, "GIBSON SHACK");
    add_prop_styled(s, ax, az, 6.5f, 0.0f, -6.5f, 3.8f, 1.4f, 1.8f, 0.4f, 0xFF6A7880u, 4, 21, INT_NONE, "SCRAP SEDAN");
    add_prop_styled(s, ax, az, 4.2f, 0.0f, -2.5f, 1.6f, 1.1f, 0.85f, 0.0f, 0xFF566A7Au, 7, 19, INT_NONE, "SCRAP WORKBENCH");
    tag_last_prop(s, 0, 0, 4);
    add_prop(s, ax, az, -2.0f, 0.0f, -4.0f, 1.1f, 0.9f, 1.1f, 0.1f, 0xFF3E6082u, 5, "SCRAP PARTS CRATE");
    add_actor(s, ax, az, "OLD LADY GIBSON", 0, 1, 0, -4.5f, -2.0f, 130, 4, 0.08f, 5);
    add_actor(s, ax, az, "VIPER GUNSLINGER",1, 0, 0,  8.5f,  4.5f,  85, 4, 0.08f, 5);
}

static void build_188_trading_post(EngineState *s, float ax, float az) {
    add_prop(s, ax, az, -9.0f, 0.0f, -10.0f, 2.2f, 8.0f, 2.2f, 0.0f, 0xFF6A727Au, 1, "I-95 OVERPASS W");
    add_prop(s, ax, az,  9.0f, 0.0f, -10.0f, 2.2f, 8.0f, 2.2f, 0.0f, 0xFF6A727Au, 1, "I-95 OVERPASS E");
    add_prop(s, ax, az, -8.5f, 0.0f,  -4.0f, 6.0f, 3.2f, 4.6f, 0.0f, 0xFF4E6884u, 0, "188 ARMS STALL");
    add_prop(s, ax, az,  8.5f, 0.0f,  -4.0f, 5.8f, 3.2f, 4.4f, 0.0f, 0xFF566B7Cu, 0, "NCR TRADING TENT");
    add_prop_styled(s, ax, az, 0.0f, 0.0f, -7.2f, 1.6f, 1.1f, 0.85f, 0.0f, 0xFF566A7Au, 7, 19, INT_NONE, "188 WORKBENCH");
    tag_last_prop(s, 0, 0, 4);
    add_prop(s, ax, az,  3.2f, 0.0f,  -4.5f, 1.1f, 0.9f, 1.1f, 0.0f, 0xFF3E6082u, 5, "TRADER FOOTLOCKER");
    add_actor(s, ax, az, "VERONICA",        0, 0, 0,  2.5f,  1.5f, 225, 14, 0.16f, 6);
    add_actor(s, ax, az, "ARMS MERCHANT",   0, 1, 0, -5.0f,  0.5f, 140,  5, 0.08f, 5);
    add_actor(s, ax, az, "FORECASTER",      0, 0, 0,  6.0f,  2.5f, 110,  2, 0.05f, 4);
}

static void populate_mojave_hub(EngineState *s, int hub_idx) {
    RsHubMeta hm;
    if (fnv_rs_get_hub_meta((uint32_t)hub_idx, &hm) != 0) return;
    g_build_loc_id = hub_idx;
    g_build_actor_ord = 0;
    g_build_prop_ord = 0;
    float ax = hm.ax, az = hm.az;
    switch (hub_idx) {
        case 0:  build_goodsprings_exterior(s, ax, az); break;
        case 1:  build_goodsprings_source(s, ax, az); break;
        case 2:  build_jean_roadside(s, ax, az); break;
        case 3:  build_mojave_outpost(s, ax, az); break;
        case 4:  build_primm_exterior(s, ax, az); break;
        case 5:  build_nipton_roadside(s, ax, az); break;
        case 6:  build_wolfhorn_ranch(s, ax, az); break;
        case 7:  build_novac_exterior(s, ax, az); break;
        case 8:  build_repconn_test_site(s, ax, az); break;
        case 9:  build_helios_roadside(s, ax, az); break;
        case 10: build_eldorado_substation(s, ax, az); break;
        case 11: build_boulder_city_exterior(s, ax, az); break;
        case 12: build_gun_runners(s, ax, az); break;
        case 13: build_freeside_gate(s, ax, az); break;
        case 14: build_strip_exterior(s, ax, az); break;
        case 15: build_sloan_quarry(s, ax, az); break;
        case 16: build_camp_searchlight(s, ax, az); break;
        case 17: build_cottonwood_cove(s, ax, az); break;
        case 18: build_nelson_outpost(s, ax, az); break;
        case 19: build_forlorn_hope(s, ax, az); break;
        case 20: build_hoover_dam(s, ax, az); break;
        case 21: build_the_fort(s, ax, az); break;
        case 22: build_camp_golf(s, ax, az); break;
        case 23: build_black_mountain(s, ax, az); break;
        case 24: build_hidden_valley(s, ax, az); break;
        case 25: build_camp_mccarran(s, ax, az); break;
        case 26: build_nellis_afb(s, ax, az); break;
        case 27: build_jacobstown(s, ax, az); break;
        case 28: build_goodsprings_cemetery(s, ax, az); break;
        case 29: build_primm_pass(s, ax, az); break;
        case 30: build_gibson_scrap_yard(s, ax, az); break;
        case 31: build_188_trading_post(s, ax, az); break;
        default: break;
    }
}

static void scatter_desert_perimeter(EngineState *s, float cx, float cz) {
    int no_cactus = (s->current_zone == ZONE_SIERRA_MADRE || s->current_zone == ZONE_BIG_MT ||
                     s->current_zone == ZONE_DIVIDE);
    for (int i = 0; i < 10 && s->prop_count < MAX_PROPS; i++) {
        float ang = (float)i * 0.628318f + 0.35f;
        float rad = 26.0f + (float)((i * 7) % 14);
        float px = cx + cosf(ang) * rad;
        float pz = cz + sinf(ang) * rad;
        if (s->open_world_active && world_road_proximity(px, pz) != 0) continue;
        if (no_cactus || (i & 1)) {
            add_prop(s, px, pz, 0.0f, 0.0f, 0.0f, 2.8f, 1.5f, 2.4f, ang, 0xFF54687Au, 2, NULL);
        } else {
            add_prop(s, px, pz, 0.0f, 0.0f, 0.0f, 0.48f, (s->current_zone == ZONE_ZION) ? 4.2f : 2.3f,
                     0.48f, ang, 0xFF3C6E42u, 3, (s->current_zone == ZONE_ZION) ? "ZION PINE" : NULL);
        }
    }
}

static void scatter_mojave_roadside_details(EngineState *s, float cx, float cz) {
    static const float offsets[8][2] = {
        {-16.0f, -14.0f}, { 16.0f, -18.0f}, {-20.0f, 12.0f}, { 20.0f,  10.0f},
        { -9.0f, -29.0f}, { 11.0f,  26.0f}, {-26.0f, -2.0f}, { 25.0f,  -4.0f}
    };
    for (int i = 0; i < 8 && s->prop_count < MAX_PROPS - 4; i++) {
        float wx = cx + offsets[i][0];
        float wz = cz + offsets[i][1];
        if (world_road_proximity(wx, wz) > 0) wx += (offsets[i][0] >= 0.0f ? 8.5f : -8.5f);
        if ((i % 4) == 0) {
            add_prop(s, wx, wz, 0.0f, 0.0f, 0.0f, 1.2f, 7.6f, 1.2f, 0.0f, 0xFF5E6A74u, 1, "POWER PYLON");
        } else if ((i % 4) == 1) {
            /* v0.17.0: Style 21 rusted desert wrecked Corvega directly on sand (NO purple casino carpet!) */
            add_prop_styled(s, wx, wz, 0.0f, 0.0f, 0.0f, 3.8f, 1.4f, 1.7f, 0.45f * (float)i, 0xFF6A7880u, 4, 21, INT_NONE, "RUSTED CORVEGA");
        } else if ((i % 4) == 2) {
            add_prop(s, wx, wz, 0.0f, 0.0f, 0.0f, 0.45f, 2.7f, 0.45f, 0.4f * (float)i, 0xFF3E6E44u, 3, NULL);
        } else {
            add_prop(s, wx, wz, 0.0f, 0.0f, 0.0f, 3.1f, 1.7f, 2.5f, 0.6f * (float)i, 0xFF72869Cu, 2, NULL);
        }
    }
}

/*
 * ReSA-PSP-DX Multi-Ring Open-World Streamer (2,400m x 2,400m, 32 Mojave Hubs):
 *  - Driven by compiled Rust `fnv_rs_plan_stream()` (O(1) sector + 2 neighbors + 8 skyline LODs!)
 *  - Rebuilds sector cleanly on hub change OR 65m wilderness scroll (ZERO disk I/O while walking!)
 */
void world_stream_mojave_if_needed(EngineState *s, int force) {
    if (!s || s->in_interior || !s->open_world_active) return;

    RsStreamPlan plan;
    fnv_rs_plan_stream(s->player_pos.x, s->player_pos.z, 230.0f, 920.0f, &plan);
    s->stream_plan = plan;

    int best = plan.primary_hub;
    if (best < 0 || best >= MOJAVE_HUB_COUNT) best = 0;

    float dxs = s->player_pos.x - s->last_stream_pos.x;
    float dzs = s->player_pos.z - s->last_stream_pos.z;
    int far_wilderness_scroll = (plan.primary_dist > 48.0f && (dxs * dxs + dzs * dzs) > 4225.0f);

    if (!force && best == s->active_hub_idx && !far_wilderness_scroll) return;

    int changed_hub = (best != s->active_hub_idx);
    s->active_hub_idx = best;
    s->last_stream_pos = s->player_pos;

    RsHubMeta hm;
    fnv_rs_get_hub_meta((uint32_t)best, &hm);
    ZoneId new_zone = (ZoneId)hm.zone_id;
    int first_discover = (hm.is_settlement &&
                          ((s->discovered_mask & (1u << (unsigned)new_zone)) == 0));

    s->current_zone = new_zone;
    s->discovered_mask |= (1u << (unsigned)new_zone);
    snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "Mojave Wasteland");
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%s", kMojaveHubNames[best]);

    s->prop_count = 0;
    s->enemy_count = 0;
    populate_mojave_hub(s, best);
    if (plan.neighbor_a >= 0 && plan.neighbor_a < MOJAVE_HUB_COUNT) {
        populate_mojave_hub(s, plan.neighbor_a);
    }
    if (plan.neighbor_b >= 0 && plan.neighbor_b < MOJAVE_HUB_COUNT) {
        populate_mojave_hub(s, plan.neighbor_b);
    }
    if (plan.primary_dist > 34.0f) {
        scatter_mojave_roadside_details(s, s->player_pos.x, s->player_pos.z);
    }
    scatter_desert_perimeter(s, hm.ax, hm.az);

    if (force) {
        uint32_t match_cell = 0;
        for (int ti = 0; ti < s->travel_cell_count; ti++) {
            if (s->travel_cells[ti].zone_id == (uint8_t)new_zone && s->travel_cells[ti].form_id != 0) {
                match_cell = s->travel_cells[ti].form_id;
                break;
            }
        }
        if (match_cell != 0) assets_populate_cell_from_pref(s, match_cell);
    }

    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
    assets_bind_character_models(s);
    assets_bind_world_models(s);

    if (first_discover && !force) {
        int lv = fnv_award_xp(&s->player_stats, 25);
        (void)lv;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "DISCOVERED: %.22s +25XP", kMojaveHubNames[best]);
        s->vats.banner_timer = 2.0f;
        audio_play_sfx(SFX_LEVELUP);
    } else if (changed_hub && !force) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ENTERING: %.24s", kMojaveHubNames[best]);
        s->vats.banner_timer = 1.5f;
    }
}

static void load_retail_interior_contents(EngineState *s, uint32_t cell_form_id,
                                          Vec3 dst_pos, float dst_yaw, const char *label);

static uint32_t world_form_id_for_zone(const EngineState *s, ZoneId zone) {
    if (s && (int)zone >= 0 && (int)zone < MAX_ZONES && s->zone_world_form_ids[zone] != 0u) {
        return s->zone_world_form_ids[zone];
    }
    if (world_is_mojave_zone(zone)) return 0x000DA726u; /* WastelandNV */
    if (s) {
        for (int i = 0; i < s->travel_cell_count; i++) {
            if (s->travel_cells[i].zone_id == (uint8_t)zone &&
                !s->travel_cells[i].is_interior && s->travel_cells[i].world_form_id != 0u) {
                return s->travel_cells[i].world_form_id;
            }
        }
    }
    return 0u;
}

static uint32_t flagship_cell_form_id(const EngineState *s, InteriorId id) {
    if (!s || !s->data_dir[0]) return 0u;
    uint32_t canonical = 0u;
    const char *needle = NULL;
    switch (id) {
        case INT_DOC_MITCHELL: canonical = 0x00104C1Cu; needle = "Doc Mitchell"; break;
        case INT_SALOON:       canonical = 0x00104C1Du; needle = "Saloon"; break;
        case INT_VIKKI_VANCE:  canonical = 0x000E3F0Du; needle = "Vikki"; break;
        case INT_THE_TOPS:     canonical = 0x0010F98Eu; needle = "Tops"; break;
        case INT_LUCKY_38:     canonical = 0x0010A47Fu; needle = "Lucky 38"; break;
        default: return 0u;
    }
    FnvPspCellSpan sp;
    if (canonical != 0u && assets_find_cell_span_disk(s, canonical, &sp) == 0 && sp.ref_count > 0u) {
        return canonical;
    }
    if (needle) {
        for (int i = 0; i < s->travel_cell_count; i++) {
            if (s->travel_cells[i].is_interior && s->travel_cells[i].form_id != 0u &&
                strstr(s->travel_cells[i].name, needle) != NULL) {
                if (assets_find_cell_span_disk(s, s->travel_cells[i].form_id, &sp) == 0 && sp.ref_count > 0u) {
                    return s->travel_cells[i].form_id;
                }
            }
        }
    }
    return 0u;
}

void engine_load_zone(EngineState *s, ZoneId zone) {
    int first_visit = ((s->discovered_mask & (1u << (unsigned)zone)) == 0u);
    s->in_interior = 0;
    s->current_interior = INT_NONE;
    s->retail_interior_loaded = 0;
    s->current_zone = zone;
    s->discovered_mask |= (1u << (unsigned)zone);

    if (world_is_mojave_zone(zone)) {
        s->open_world_active = 1;
        s->active_world_form_id = s->has_retail_cell_spans ? world_form_id_for_zone(s, zone) : 0u;
        float ax = 0.0f, az = 0.0f;
        world_mojave_zone_anchor(zone, &ax, &az);
        s->player_pos.x = ax;
        s->player_pos.z = az + 8.5f;
        s->player_pos.y = world_terrain_height(s, s->player_pos.x, s->player_pos.z);
        s->cam_inited = 0;
        s->active_hub_idx = -1;
        if (s->active_world_form_id != 0u) {
            world_stream_exterior_ring(s, 1);
        } else {
            world_stream_mojave_if_needed(s, 1);
        }
        return;
    }

    /* Trigger paired DLC intro cutscene on first entry to each story DLC worldspace */
    if (first_visit && s->data_dir[0]) {
        if (zone == ZONE_SIERRA_MADRE) media_open_cutscene(s, "deadmoneyintro");
        else if (zone == ZONE_ZION)    media_open_cutscene(s, "honestheartsintro");
        else if (zone == ZONE_BIG_MT)  media_open_cutscene(s, "oldworldbluesintro");
        else if (zone == ZONE_DIVIDE)  media_open_cutscene(s, "lonesomeroadintro");
    }

    /* Separate off-map DLC Worldspaces (retail streaming if DLC spans exist, else arena!) */
    s->active_world_form_id = s->has_retail_cell_spans ? world_form_id_for_zone(s, zone) : 0u;
    s->open_world_active = (s->active_world_form_id != 0u) ? 1 : 0;
    s->active_hub_idx = -1;
    s->prop_count = 0;
    s->enemy_count = 0;

    switch (zone) {
        case ZONE_SIERRA_MADRE:
            snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "Sierra Madre");
            snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "Villa Piazza");
            break;
        case ZONE_ZION:
            snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "Zion Canyon");
            snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "Sorrows Camp");
            break;
        case ZONE_BIG_MT:
            snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "Big MT");
            snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "The Think Tank");
            break;
        default:
            snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "The Divide");
            snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "Hopeville Silo");
            break;
    }
    s->player_pos.x = 0.0f;
    s->player_pos.z = 8.0f;
    s->player_pos.y = world_terrain_height(s, 0.0f, 8.0f);
    s->cam_inited = 0;
    if (s->active_world_form_id != 0u) {
        world_stream_exterior_ring(s, 1);
        if (s->prop_count > 0 || s->enemy_count > 0) {
            companion_teleport_near_player(s);
            return;
        }
    }
    g_build_loc_id = 100 + (int)zone;
    g_build_actor_ord = 0;
    g_build_prop_ord = 0;
    build_dlc_zone(s, zone);
    scatter_desert_perimeter(s, 0.0f, 0.0f);
    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
    assets_bind_character_models(s);
    assets_bind_world_models(s);
    companion_teleport_near_player(s);
}

/* ============================================================================
 * 5 DISTINCT, FULLY ENCLOSED & FURNISHED ENTERABLE INTERIORS
 * (Retail cell_refs.pref kit first; falls back to enclosed rooms when absent)
 * ============================================================================ */

static void build_interior_room(EngineState *s, InteriorId id, const char *interior_name) {
    if (!s->in_interior) {
        s->ext_return_pos = s->player_pos;
        s->ext_return_yaw = s->cam_yaw;
    }
    /* v0.22.0 Retail-First Flagship Interior Loader: load authentic ESM cell_refs.pref when present! */
    uint32_t retail_cid = flagship_cell_form_id(s, id);
    if (retail_cid != 0u) {
        Vec3 spawn = { 0.0f, 0.0f, 0.0f };
        float yaw = 0.0f;
        int found_door = 0;
        for (int di = 0; di < s->retail_door_ram_count; di++) {
            if (s->retail_doors[di].dst_cell_form_id == retail_cid) {
                spawn.x =  s->retail_doors[di].dst_pos[0] * FNV_GB_UNIT_SCALE;
                spawn.y =  s->retail_doors[di].dst_pos[2] * FNV_GB_UNIT_SCALE;
                spawn.z = -s->retail_doors[di].dst_pos[1] * FNV_GB_UNIT_SCALE;
                yaw     = -s->retail_doors[di].dst_yaw;
                found_door = 1;
                break;
            }
        }
        if (!found_door) {
            RetailDoorRam disk_d;
            if (assets_find_door_to_cell_disk(s, retail_cid, &disk_d) == 0) {
                spawn.x =  disk_d.dst_pos[0] * FNV_GB_UNIT_SCALE;
                spawn.y =  disk_d.dst_pos[2] * FNV_GB_UNIT_SCALE;
                spawn.z = -disk_d.dst_pos[1] * FNV_GB_UNIT_SCALE;
                yaw     = -disk_d.dst_yaw;
            }
        }
        load_retail_interior_contents(s, retail_cid, spawn, yaw, interior_name);
        s->current_interior = id;
        return;
    }

    s->prop_count = 0;
    s->enemy_count = 0;
    s->in_interior = 1;
    s->open_world_active = 0;
    s->retail_interior_loaded = 0;
    s->retail_interior_missing_arch = 0;
    s->interior_floor_y = 0.0f;
    s->interior_shell_origin = (Vec3){ 0.0f, 0.0f, 0.0f };
    s->active_cell_form_id = 0u;
    s->current_interior = id;
    s->cam_inited = 0;
    g_build_loc_id = 200 + (int)id;
    g_build_actor_ord = 0;
    g_build_prop_ord = 0;

    if (id == INT_DOC_MITCHELL) {
        snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "Doc Mitchell's House");
        /* Cozy Authentic FNV Doc Mitchell Clinic: Exam Bed + IV Stand, Vigor Tester, Desk+Terminal,
         * Couch, Medicine Shelf, 1950s Kitchen Counter/Stove, Southwestern Rug & Medical Safe */
        add_prop_styled(s, 0.0f, 0.0f, -5.0f, 0.0f, -6.5f, 2.5f, 0.9f, 1.4f, 0.0f,  0xFF566E84u, 7, 1, INT_NONE, "EXAM BED");
        add_prop_styled(s, 0.0f, 0.0f, -3.2f, 0.0f, -7.8f, 0.9f, 2.1f, 0.6f, 0.0f,  0xFF8C9AA4u, 7, 22, INT_NONE, "IV STAND & CABINET");
        add_prop_styled(s, 0.0f, 0.0f,  5.6f, 0.0f, -5.6f, 0.95f, 2.1f, 0.75f, -0.55f, 0xFF324B3Au, 7, 2, INT_NONE, "VIGOR TESTER");
        tag_last_prop(s, 0, 0, 1); /* Opens full 3-page CharGen! */
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f, -7.4f, 2.0f, 0.9f, 1.1f, 0.0f,  0xFF3A5474u, 7, 3, INT_NONE, "DOC DESK");
        add_prop_styled(s, 0.0f, 0.0f,  3.2f, 0.0f, -7.4f, 0.85f, 1.45f, 0.75f, 0.0f, 0xFF385242u, 7, 17, INT_NONE, "CLINIC TERMINAL");
        tag_last_prop(s, 1, 0, 2); /* Very Easy(0) RobCo Terminal Hacking! */
        add_prop_styled(s, 0.0f, 0.0f, -6.0f, 0.0f, -0.8f, 2.1f, 0.9f, 1.0f, 1.57f, 0xFF385068u, 7, 4, INT_NONE, "CLINIC COUCH");
        add_prop_styled(s, 0.0f, 0.0f, -5.6f, 0.0f,  3.6f, 2.6f, 1.1f, 0.85f, 3.14f, 0xFFA2AEBAu, 7, 23, INT_NONE, "CLINIC KITCHEN");
        add_prop_styled(s, 0.0f, 0.0f,  6.8f, 0.0f, -1.2f, 1.6f, 2.0f, 0.6f, -1.57f,0xFF32465Cu, 7, 5, INT_NONE, "MEDICINE SHELF");
        add_prop_styled(s, 0.0f, 0.0f,  5.6f, 0.0f,  3.4f, 1.6f, 0.9f, 1.6f, 0.0f,  0xFF385272u, 7, 7, INT_NONE, "DINING TABLE");
        add_prop_styled(s, 0.0f, 0.0f, -0.55f, 0.86f, -7.25f, 0.46f, 0.34f, 0.28f, 0.15f, 0xFF425468u, 7, 29, INT_NONE, "RADIATION KING RADIO");
        add_prop_styled(s, 0.0f, 0.0f, -7.82f, 1.15f,  2.8f, 0.22f, 0.95f, 0.78f, 1.57f, 0xFF3038B8u, 7, 30, INT_NONE, "FIRE HOSE CABINET");
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f, -1.8f, 4.8f, 0.04f, 3.8f, 0.0f, 0xFF324A6Eu, 8, 13, INT_NONE, "CLINIC RUG");
        add_prop(s, 0.0f, 0.0f,  5.8f, 0.0f, -8.2f, 1.0f, 0.8f, 1.0f, 0.0f, 0xFF3E6082u, 5, "MEDICAL SAFE [EASY]");
        tag_last_prop(s, 2, 0, 0); /* Easy(25) Lockpicking Safe! */
        add_prop_ex(s, 0.0f, 0.0f, 0.0f, 0.0f, 5.42f, 1.45f, 2.35f, 0.28f, 0.0f, 0xFF2E4D72u, 6, INT_NONE, "GOODSPRINGS");
        add_actor(s, 0.0f, 0.0f, "DOC MITCHELL", 0, 0, 1, 0.0f, -4.6f, 160, 4, 0.05f, 6);
        s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 0.2f;
        s->cam_yaw = 0.0f;
    } else if (id == INT_VIKKI_VANCE) {
        snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "Vikki & Vance Casino");
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f, -2.6f, 4.4f, 1.5f, 2.3f, 0.12f, 0xFF303878u, 7, 9, INT_NONE, "VIKKI & VANCE CAR");
        add_prop_styled(s, 0.0f, 0.0f, -6.2f, 0.0f, -5.4f, 1.1f, 1.8f, 3.4f, 0.0f,  0xFF425264u, 7, 10, INT_NONE, "SLOT MACHINES");
        add_prop_styled(s, 0.0f, 0.0f,  6.2f, 0.0f, -5.4f, 1.1f, 1.8f, 3.4f, 0.0f,  0xFF425264u, 7, 10, INT_NONE, "SLOT MACHINES");
        add_prop_styled(s, 0.0f, 0.0f, -3.8f, 0.0f,  0.8f, 1.8f, 0.95f, 1.6f, 0.0f, 0xFF2A583Cu, 7,  7, INT_NONE, "BLACKJACK TABLE");
        add_prop_styled(s, 0.0f, 0.0f,  3.8f, 0.0f,  0.8f, 1.8f, 0.95f, 1.6f, 0.0f, 0xFF324C6Au, 7, 14, INT_NONE, "ROULETTE TABLE");
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f,  2.2f, 3.6f, 0.04f, 5.2f, 0.0f, 0xFF28205Eu, 8, 13, INT_NONE, "CASINO RUNNER");
        add_prop(s, 0.0f, 0.0f,  5.8f, 0.0f,  0.8f, 1.0f, 0.85f, 1.0f, 0.0f, 0xFF3E6082u, 5, "CASINO SAFE");
        add_prop_ex(s, 0.0f, 0.0f, 0.0f, 0.0f, 5.42f, 1.45f, 2.35f, 0.28f, 0.0f, 0xFF2E5490u, 6, INT_NONE, "PRIMM (I-15)");
        add_actor(s, 0.0f, 0.0f, "PRIMM SLIMM",   0, 0, 0, -2.5f, -6.5f, 220, 10, 0.20f, 5);
        add_actor(s, 0.0f, 0.0f, "LAYLA (BARTER)",0, 1, 0,  3.2f, -6.2f, 120, 3, 0.05f, 4);
        s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 3.2f;
        s->cam_yaw = 0.0f;
    } else if (id == INT_THE_TOPS) {
        snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "The Tops Casino");
        add_prop_styled(s, 0.0f, 0.0f, -4.6f, 0.0f, -3.5f, 1.1f, 3.7f, 1.1f, 0.0f, 0xFF4298D8u, 7, 16, INT_NONE, "TOPS PILLAR L");
        add_prop_styled(s, 0.0f, 0.0f,  4.6f, 0.0f, -3.5f, 1.1f, 3.7f, 1.1f, 0.0f, 0xFF4298D8u, 7, 16, INT_NONE, "TOPS PILLAR R");
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f, -7.8f, 8.8f, 0.6f, 2.6f, 0.0f, 0xFF4A3868u, 7, 15, INT_NONE, "THE ACES STAGE");
        add_prop_styled(s, 0.0f, 0.0f, -6.4f, 0.0f,  0.2f, 1.1f, 1.8f, 3.4f, 0.0f, 0xFF425264u, 7, 10, INT_NONE, "TOPS SLOTS");
        add_prop_styled(s, 0.0f, 0.0f,  4.4f, 0.0f,  0.6f, 1.8f, 0.95f, 1.6f, 0.0f, 0xFF286042u, 7,  7, INT_NONE, "TOPS BLACKJACK");
        add_prop_styled(s, 0.0f, 0.0f, -3.8f, 0.0f,  1.8f, 1.8f, 0.95f, 1.6f, 0.0f, 0xFF324C6Au, 7, 14, INT_NONE, "TOPS ROULETTE");
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f, -0.5f, 3.4f, 0.04f, 8.5f, 0.0f, 0xFF3A4E2Cu, 8, 13, INT_NONE, "TOPS RUNNER");
        add_prop(s, 0.0f, 0.0f,  5.8f, 0.0f, -1.0f, 1.0f, 0.85f, 1.0f, 0.0f, 0xFF3E6082u, 5, "BENNY SUITE CASE");
        add_prop_ex(s, 0.0f, 0.0f, 0.0f, 0.0f, 5.42f, 1.6f, 2.4f, 0.28f, 0.0f, 0xFF42B6FFu, 6, INT_NONE, "NEW VEGAS STRIP");
        int benny_dead = (s->story_mask & STORY_BENNY_DEFEATED) ? 1 : 0;
        if (!benny_dead) {
            add_actor(s, 0.0f, 0.0f, "BENNY",          0, 0, 0,  0.0f, -5.0f, 135, 6, 0.12f, 7);
            add_actor(s, 0.0f, 0.0f, "TOPS BODYGUARD", 0, 0, 0, -3.2f, -6.0f, 110, 5, 0.10f, 6);
        }
        add_actor(s, 0.0f, 0.0f, "YES MAN", 0, 0, 0, 4.2f, -6.2f, 260, 14, 0.22f, 8);
        s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 3.2f;
        s->cam_yaw = 0.0f;
    } else if (id == INT_LUCKY_38) {
        snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "Lucky 38 Penthouse");
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f, -7.4f, 3.8f, 3.4f, 2.2f, 0.0f, 0xFF36464Eu, 7, 11, INT_NONE, "MR. HOUSE MAINFRAME");
        add_prop_styled(s, 0.0f, 0.0f, -5.0f, 0.0f, -3.6f, 1.1f, 3.7f, 1.1f, 0.0f, 0xFF366E4Au, 7, 16, INT_NONE, "LUCKY 38 PILLAR");
        add_prop_styled(s, 0.0f, 0.0f,  5.0f, 0.0f, -3.6f, 1.1f, 3.7f, 1.1f, 0.0f, 0xFF366E4Au, 7, 16, INT_NONE, "LUCKY 38 PILLAR");
        add_prop_styled(s, 0.0f, 0.0f, -5.2f, 0.0f,  1.2f, 2.1f, 0.9f, 1.0f, 1.57f, 0xFF2A443Au, 7, 4, INT_NONE, "PENTHOUSE LOUNGE");
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f, -1.0f, 3.8f, 0.04f, 8.8f, 0.0f, 0xFF224634u, 8, 13, INT_NONE, "PENTHOUSE CARPET");
        add_prop(s, 0.0f, 0.0f,  5.8f, 0.0f, -7.2f, 1.1f, 0.85f, 1.1f, 0.0f, 0xFF3E6082u, 5, "HOUSE VAULT CACHE");
        add_prop_ex(s, 0.0f, 0.0f, 0.0f, 0.0f, 5.42f, 1.6f, 2.4f, 0.28f, 0.0f, 0xFF48A868u, 6, INT_NONE, "NEW VEGAS STRIP");
        add_actor(s, 0.0f, 0.0f, "MR. HOUSE (CRT)",  0, 0, 0,  0.0f, -5.0f, 500, 20, 0.30f, 10);
        add_actor(s, 0.0f, 0.0f, "JANE (SECURITRON)",0, 0, 0, -3.4f, -6.2f, 260, 14, 0.22f, 8);
        add_actor(s, 0.0f, 0.0f, "VICTOR (LUCKY 38)",0, 0, 0,  3.4f, -6.2f, 260, 14, 0.22f, 8);
        s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 3.2f;
        s->cam_yaw = 0.0f;
    } else {
        snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%s",
                 (interior_name && interior_name[0]) ? interior_name : "Prospector Saloon");
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f, -5.8f, 6.8f, 1.1f, 1.0f, 0.0f,  0xFF2B4668u, 7, 6, INT_NONE, "SALOON BAR");
        add_prop_styled(s, 0.0f, 0.0f, -4.2f, 0.0f, -1.5f, 1.6f, 0.9f, 1.6f, 0.0f,  0xFF385272u, 7, 7, INT_NONE, "POKER TABLE");
        add_prop_styled(s, 0.0f, 0.0f,  4.2f, 0.0f, -1.5f, 1.6f, 0.9f, 1.6f, 0.0f,  0xFF385272u, 7, 7, INT_NONE, "POKER TABLE");
        add_prop_styled(s, 0.0f, 0.0f,  6.5f, 0.0f, -5.2f, 1.1f, 1.8f, 0.8f, -1.57f,0xFF2A3E5Eu, 7, 8, INT_NONE, "SALOON JUKEBOX");
        add_prop_styled(s, 0.0f, 0.0f,  0.0f, 0.0f, -1.5f, 4.2f, 0.04f, 4.6f, 0.0f, 0xFF384864u, 8, 13, INT_NONE, "SALOON RUG");
        add_prop(s, 0.0f, 0.0f,  5.8f, 0.0f, -7.8f, 1.0f, 0.85f, 1.0f, 0.1f, 0xFF3E6082u, 5, "SALOON SAFE [AVG]");
        tag_last_prop(s, 3, 1, 0); /* Average(50) Owned Safe */
        add_prop_styled(s, 0.0f, 0.0f, -6.2f, 0.0f, -5.2f, 0.85f, 1.45f, 0.75f, 1.57f, 0xFF385242u, 7, 17, INT_NONE, "SALOON TERMINAL");
        tag_last_prop(s, 2, 0, 2); /* Easy(25) RobCo Terminal */
        add_prop_ex(s, 0.0f, 0.0f, 0.0f, 0.0f, 5.42f, 1.45f, 2.35f, 0.28f, 0.0f, 0xFF2E4D72u, 6, INT_NONE, "GOODSPRINGS");
        add_actor(s, 0.0f, 0.0f, "TRUDY (BAR)",  0, 1, 0,  0.0f, -7.2f, 130, 3, 0.05f, 4);
        add_actor(s, 0.0f, 0.0f, "EASY PETE",    0, 0, 0, -4.5f, -4.6f, 125, 3, 0.05f, 4);
        s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 3.2f;
        s->cam_yaw = 0.0f;
    }

    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
    assets_bind_character_models(s);
    assets_bind_interior_models(s);
    companion_teleport_near_player(s);
}

static uint8_t xloc_to_lock_tier(uint8_t raw_lock) {
    if (raw_lock == 0u) return 0u;
    if (raw_lock < 25u) return 1u;
    if (raw_lock < 50u) return 2u;
    if (raw_lock < 75u) return 3u;
    if (raw_lock < 100u) return 4u;
    return 5u;
}

static int retail_ref_priority(uint8_t kind) {
    switch (kind) {
        case FNVPSP_REF_KIND_ARCH_KIT: return 0;
        case FNVPSP_REF_KIND_DOOR:     return 1;
        case FNVPSP_REF_KIND_CONT:     return 2;
        case FNVPSP_REF_KIND_ACTI:
        case FNVPSP_REF_KIND_TERM:     return 3;
        case FNVPSP_REF_KIND_FURN:     return 4;
        case FNVPSP_REF_KIND_NPC:
        case FNVPSP_REF_KIND_CREA:     return 5;
        case FNVPSP_REF_KIND_STATIC:
        case FNVPSP_REF_KIND_FLORA:    return 6;
        default:                       return 7;
    }
}

static int spawn_retail_cell_ref(EngineState *s, const FnvPspCellRef *r, int is_interior) {
    if (!s || !r) return 0;
    AssetMapEntryRam am;
    int has_am = (assets_lookup_form_disk(s, r->base_form_id, &am) == 0);
    const char *lbl = (has_am && am.name[0]) ? am.name : "MOJAVE PROP";

    /* True Gamebryo metric conversion (1/70 m/unit): Z-up (X,Y,Z) -> PSP Y-up (X, Z, -Y) */
    float wx =  r->pos[0] * FNV_GB_UNIT_SCALE;
    float wy =  r->pos[2] * FNV_GB_UNIT_SCALE;
    float wz = -r->pos[1] * FNV_GB_UNIT_SCALE;
    float rsc = (r->scale > 0.05f && r->scale < 20.0f) ? r->scale : 1.0f;

    if (r->kind == FNVPSP_REF_KIND_NPC || r->kind == FNVPSP_REF_KIND_CREA) {
        if (s->enemy_count >= MAX_ENEMIES) return 0;
        if (r->ref_form_id != 0u && world_mem_is_dead(s, r->ref_form_id)) return 0;

        ActorEntity *e = &s->enemies[s->enemy_count++];
        memset(e, 0, sizeof(*e));
        e->active = 1;
        e->is_hostile = (r->kind == FNVPSP_REF_KIND_CREA) ? 1 : 0;
        e->ref_form_id = r->ref_form_id;
        e->base_form_id = r->base_form_id;
        e->persist_key = r->ref_form_id ? r->ref_form_id : world_entity_key(g_build_loc_id, lbl, g_build_actor_ord++);
        snprintf(e->name, sizeof(e->name), "%.23s", lbl);
        e->pos.x = wx; e->pos.y = wy; e->pos.z = wz;
        e->home_x = wx; e->home_z = wz;
        e->yaw = -r->rot[2];
        e->stats.hp = (r->kind == FNVPSP_REF_KIND_CREA) ? 95 : 130;
        e->stats.hp_max = e->stats.hp;
        e->stats.dt = (r->kind == FNVPSP_REF_KIND_CREA) ? 2 : 4;
        e->stats.level = (has_am && am.stat_a > 0) ? am.stat_a : 3;
        fnv_limbs_init(&e->stats);
        e->faction_id = -1;
        e->model_idx = -1;
        e->head_model_idx = -1;
        e->hair_model_idx = -1;
        e->hat_model_idx = -1;
        e->weap_model_idx = -1;
        e->txst_tex_slot = -1;
        e->face_tex_slot = -1;

        if (has_am) {
            if (am.model_path[0]) {
                e->model_idx = assets_load_pmdl_cached(s, am.model_path);
            }
            if (am.armor_form_id != 0u) {
                AssetMapEntryRam ar;
                if (assets_lookup_form_disk(s, am.armor_form_id, &ar) == 0) {
                    if (ar.model_path[0]) {
                        int aslot = assets_load_pmdl_cached(s, ar.model_path);
                        if (aslot >= 0) e->model_idx = aslot;
                    }
                    if (ar.txst_diffuse_path[0]) {
                        e->txst_tex_slot = assets_load_ptex_cached(s, ar.txst_diffuse_path);
                        e->txst_submesh_slot = ar.txst_submesh_slot;
                    }
                }
            }
            if (am.weapon_form_id != 0u) {
                AssetMapEntryRam wp;
                if (assets_lookup_form_disk(s, am.weapon_form_id, &wp) == 0 && wp.model_path[0]) {
                    e->weap_model_idx = assets_load_pmdl_cached(s, wp.model_path);
                }
            }
            if (am.head_path[0]) e->head_model_idx = assets_load_pmdl_cached(s, am.head_path);
            if (am.hair_path[0]) e->hair_model_idx = assets_load_pmdl_cached(s, am.hair_path);
            if (am.hat_path[0])  e->hat_model_idx  = assets_load_pmdl_cached(s, am.hat_path);
        }
        return 1;
    }

    if (s->prop_count >= MAX_PROPS) return 0;
    int mslot = (has_am && am.model_path[0]) ? assets_load_pmdl_cached(s, am.model_path) : -1;

    WorldProp *p = &s->props[s->prop_count++];
    memset(p, 0, sizeof(*p));
    p->pos.x = wx; p->pos.y = wy; p->pos.z = wz;
    /* Gamebryo Z-up clockwise Euler -> PSP right-handed Y-up (x, z, -y) */
    p->yaw = -r->rot[2];
    p->rot_x = -r->rot[0];
    p->rot_z =  r->rot[1];
    p->raw_scale = rsc;
    p->use_raw_scale = 1u;
    p->base_form_id = r->base_form_id;
    p->model_idx = mslot;
    p->txst_tex_slot = -1;
    p->ref_form_id = r->ref_form_id;
    p->persist_key = r->ref_form_id ? r->ref_form_id : world_entity_key(g_build_loc_id, lbl, g_build_prop_ord++);
    p->color = 0xFFFFFFFFu;
    snprintf(p->label, sizeof(p->label), "%.31s", lbl);

    if (has_am && am.txst_diffuse_path[0]) {
        p->txst_tex_slot = assets_load_ptex_cached(s, am.txst_diffuse_path);
        p->txst_submesh_slot = am.txst_submesh_slot;
    }

    /* True metric collider extents + local center offset from Havok bounds (preferred) or vertex AABB */
    if (mslot >= 0) {
        const LoadedModel *m = &s->models[mslot];
        const float *mn = m->has_havok ? m->havok_min : m->bounds_min;
        const float *mx = m->has_havok ? m->havok_max : m->bounds_max;
        p->scale.x = fabsf(mx[0] - mn[0]) * FNV_GB_UNIT_SCALE * rsc;
        p->scale.y = fabsf(mx[1] - mn[1]) * FNV_GB_UNIT_SCALE * rsc;
        p->scale.z = fabsf(mx[2] - mn[2]) * FNV_GB_UNIT_SCALE * rsc;
        p->col_offset.x = 0.5f * (mn[0] + mx[0]) * FNV_GB_UNIT_SCALE * rsc;
        p->col_offset.y = mn[1] * FNV_GB_UNIT_SCALE * rsc;
        p->col_offset.z = 0.5f * (mn[2] + mx[2]) * FNV_GB_UNIT_SCALE * rsc;
        if (m->is_interior_shell) p->is_interior_shell = 1u;
    } else {
        p->scale.x = 1.1f * rsc;
        p->scale.y = 1.0f * rsc;
        p->scale.z = 1.1f * rsc;
    }

    if (r->kind == FNVPSP_REF_KIND_ARCH_KIT) {
        p->kind = 0;
        if (is_interior) p->is_interior_shell = 1u;
    } else if (r->kind == FNVPSP_REF_KIND_DOOR) {
        p->kind = 6;
        p->interior_id = INT_RETAIL_CELL;
        p->dest_cell_id = r->dest_form_id;
        p->dest_is_interior = 1u;
        p->dest_world_id = 0u;
        RetailDoorRam matched_door;
        int got_door = 0;
        /* Exact src_ref_form_id match first (RAM -> on-disk O(log N) binary search across ALL 32K doors!) */
        if (r->ref_form_id != 0u) {
            for (int di = 0; di < s->retail_door_ram_count; di++) {
                if (s->retail_doors[di].src_ref_form_id == r->ref_form_id) {
                    matched_door = s->retail_doors[di];
                    got_door = 1;
                    break;
                }
            }
            if (!got_door && assets_lookup_door_disk(s, r->ref_form_id, &matched_door) == 0) {
                got_door = 1;
            }
        }
        /* Legacy fallback by (src_cell_form_id, dst_cell_form_id) only if src_ref_form_id wasn't found */
        if (!got_door) {
            for (int di = 0; di < s->retail_door_ram_count; di++) {
                if (s->retail_doors[di].src_cell_form_id == r->cell_form_id &&
                    s->retail_doors[di].dst_cell_form_id == r->dest_form_id) {
                    matched_door = s->retail_doors[di];
                    got_door = 1;
                    break;
                }
            }
        }
        if (got_door) {
            p->dest_cell_id = matched_door.dst_cell_form_id;
            p->dest_world_id = matched_door.dst_world_form_id;
            p->dest_pos.x =  matched_door.dst_pos[0] * FNV_GB_UNIT_SCALE;
            p->dest_pos.y =  matched_door.dst_pos[2] * FNV_GB_UNIT_SCALE;
            p->dest_pos.z = -matched_door.dst_pos[1] * FNV_GB_UNIT_SCALE;
            p->dest_yaw   = -matched_door.dst_yaw;
            p->dest_is_interior = matched_door.dst_is_interior;
            if (matched_door.dst_name[0]) {
                char dname[32];
                memcpy(dname, matched_door.dst_name, sizeof(dname));
                dname[sizeof(dname) - 1] = '\0';
                snprintf(p->label, sizeof(p->label), "%.31s", dname);
            }
        }
    } else if (r->kind == FNVPSP_REF_KIND_CONT) {
        p->kind = 5;
        p->is_owned = r->owned;
        p->lock_level = world_mem_is_unlocked(s, p->persist_key) ? 0u : xloc_to_lock_tier(r->lock_level);
        p->looted = world_mem_is_looted(s, p->persist_key) ? 1 : 0;
    } else if (r->kind == FNVPSP_REF_KIND_TERM) {
        p->kind = 7;
        p->style = 17;
        p->station_kind = 2;
        p->lock_level = xloc_to_lock_tier(r->lock_level);
        p->looted = world_mem_is_looted(s, p->persist_key) ? 1 : 0;
    } else if (r->kind == FNVPSP_REF_KIND_ACTI) {
        p->kind = 7;
        if (strstr(lbl, "Vigor") || strstr(lbl, "VIGOR")) p->station_kind = 1;
        else if (strstr(lbl, "Campfire") || strstr(lbl, "CAMPFIRE")) p->station_kind = 3;
        else if (strstr(lbl, "Workbench") || strstr(lbl, "WORKBENCH")) p->station_kind = 4;
        else if (strstr(lbl, "Reload") || strstr(lbl, "RELOAD")) p->station_kind = 5;
    } else if (r->kind == FNVPSP_REF_KIND_FURN) {
        p->kind = 7;
    } else if (r->kind == FNVPSP_REF_KIND_FLORA) {
        p->kind = 3;
        p->is_interior_shell = 1u; /* Walkable foliage/brush */
    } else if (r->kind == FNVPSP_REF_KIND_CLUTTER) {
        p->kind = 8; /* Small non-blocking clutter */
    } else {
        p->kind = 2;
    }
    return 1;
}

static void load_retail_interior_contents(EngineState *s, uint32_t cell_form_id,
                                          Vec3 dst_pos, float dst_yaw, const char *label) {
    s->in_interior = 1;
    s->open_world_active = 0;
    s->current_interior = INT_RETAIL_CELL;
    s->active_retail_cell_id = cell_form_id;
    s->active_cell_form_id = cell_form_id;
    s->active_world_form_id = 0u;
    s->retail_interior_loaded = 0;
    s->retail_interior_missing_arch = 0;
    s->interior_floor_y = dst_pos.y;
    s->interior_shell_origin = (Vec3){ 0.0f, 0.0f, 0.0f };
    s->prop_count = 0;
    s->enemy_count = 0;
    s->player_vy = 0.0f;
    s->player_grounded = 1;
    s->player_swimming = 0;
    g_build_loc_id = (int)(cell_form_id & 0xFFFFu);
    g_build_actor_ord = 0;
    g_build_prop_ord = 0;
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%.39s",
             (label && label[0]) ? label : "Mojave Interior");

    FnvPspCellSpan span;
    int spawned = 0;
    if (assets_find_cell_span_disk(s, cell_form_id, &span) == 0 && span.ref_count > 0u) {
        /* Read up to 4096 cell refs BEFORE priority ordering so ARCH_KIT/DOOR/FURN/NPC
         * are NEVER truncated behind >512 clutter refs in large retail interiors! */
        int cap = (span.ref_count > 4096u) ? 4096 : (int)span.ref_count;
        FnvPspCellRef *refs = (FnvPspCellRef *)malloc((size_t)cap * sizeof(FnvPspCellRef));
        if (refs) {
            int got = assets_read_cell_span_refs(s, &span, refs, cap);
            for (int prio = 0; prio <= 7; prio++) {
                for (int i = 0; i < got; i++) {
                    if (retail_ref_priority(refs[i].kind) != prio) continue;
                    spawned += spawn_retail_cell_ref(s, &refs[i], 1);
                }
            }
            free(refs);
        }
    }

    int loaded_pmdl_props = 0;
    if (spawned > 0) {
        s->retail_interior_loaded = 1;
        for (int i = 0; i < s->prop_count; i++) {
            int mi = s->props[i].model_idx;
            if (mi >= 0 && mi < s->model_count && s->models[mi].loaded && !s->models[mi].is_sliver) {
                loaded_pmdl_props++;
            }
        }
        /* Never leave the player floating in empty brown void if 0 retail room .pmdl files exist! */
        if (loaded_pmdl_props == 0) {
            s->retail_interior_missing_arch = 1;
        }
    } else {
        /* Safe fallback if fixture has no refs for this cell */
        add_prop_ex(s, 0.0f, 0.0f, 0.0f, 0.0f, 5.42f, 1.45f, 2.35f, 0.28f, 0.0f, 0xFF2E4D72u, 6, INT_NONE, "EXIT");
    }

    /* Validate spawn position against actual spawned retail geometry: if door wasn't found (0,0,0)
     * or dst_pos sits far outside all spawned interior geometry, derive a guaranteed inside-room
     * spawn & floor Y from interior exit door -> spawned NPC -> largest ARCH_KIT/FURN room bounds! */
    if (spawned > 0 && (s->prop_count > 0 || s->enemy_count > 0)) {
        int near_any = 0;
        for (int i = 0; i < s->prop_count; i++) {
            Aabb3 b = physics_prop_aabb(&s->props[i]);
            float cx = 0.5f * (b.min.x + b.max.x);
            float cz = 0.5f * (b.min.z + b.max.z);
            float hx = 0.5f * (b.max.x - b.min.x) + 12.0f;
            float hz = 0.5f * (b.max.z - b.min.z) + 12.0f;
            if (fabsf(dst_pos.x - cx) <= hx && fabsf(dst_pos.z - cz) <= hz &&
                dst_pos.y >= b.min.y - 6.0f && dst_pos.y <= b.max.y + 6.0f) {
                near_any = 1;
                break;
            }
        }
        if (!near_any) {
            for (int i = 0; i < s->enemy_count; i++) {
                if (engine_dist3(dst_pos, s->enemies[i].pos) <= 12.0f) {
                    near_any = 1;
                    break;
                }
            }
        }
        if (!near_any) {
            int picked = 0;
            for (int i = 0; i < s->prop_count; i++) {
                if (s->props[i].kind == 6) {
                    dst_pos = s->props[i].pos;
                    picked = 1;
                    break;
                }
            }
            if (!picked && s->enemy_count > 0) {
                dst_pos = s->enemies[0].pos;
                dst_pos.z += 2.0f;
                picked = 1;
            }
            if (!picked) {
                int best_i = -1;
                float best_area = -1.0f;
                for (int i = 0; i < s->prop_count; i++) {
                    const WorldProp *p = &s->props[i];
                    if (p->kind != 0 && !p->is_interior_shell && p->kind != 7) continue;
                    float area = p->scale.x * p->scale.z;
                    if (area > best_area) { best_area = area; best_i = i; }
                }
                if (best_i < 0) best_i = 0;
                Aabb3 b = physics_prop_aabb(&s->props[best_i]);
                dst_pos.x = 0.5f * (b.min.x + b.max.x);
                dst_pos.y = b.min.y;
                dst_pos.z = 0.5f * (b.min.z + b.max.z);
            }
        }
    }

    s->interior_floor_y = dst_pos.y;
    if (s->retail_interior_missing_arch) {
        s->interior_shell_origin = dst_pos;
    }

    /* Flagship interior hook guarantee: Doc Mitchell's House (0x00104C1C) */
    if (cell_form_id == 0x00104C1Cu) {
        int has_doc = 0, has_vigor = 0;
        for (int i = 0; i < s->enemy_count; i++) {
            if (strstr(s->enemies[i].name, "MITCHELL") || strstr(s->enemies[i].name, "Mitchell")) has_doc = 1;
        }
        for (int i = 0; i < s->prop_count; i++) {
            if (s->props[i].station_kind == 1) has_vigor = 1;
        }
        if (!has_doc && s->enemy_count < MAX_ENEMIES) {
            add_actor(s, 0.0f, 0.0f, "DOC MITCHELL", 0, 0, 1, dst_pos.x, dst_pos.z - 2.5f, 160, 4, 0.05f, 6);
        }
        if (!has_vigor && s->prop_count < MAX_PROPS) {
            add_prop_styled(s, 0.0f, 0.0f, dst_pos.x + 2.5f, 0.0f, dst_pos.z - 2.5f,
                            0.95f, 2.1f, 0.75f, -0.55f, 0xFF324B3Au, 7, 2, INT_NONE, "VIGOR TESTER");
            tag_last_prop(s, 0, 0, 1);
        }
    }

    s->player_pos = dst_pos;
    s->cam_yaw = dst_yaw;
    s->player_yaw = dst_yaw;
    s->cam_inited = 0;
    s->lod_chunk_count = 0;
    assets_load_cell_lights_disk(s, 0u, cell_form_id);
    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
    assets_bind_character_models(s);
    companion_teleport_near_player(s);
}

void world_stream_exterior_ring(EngineState *s, int force) {
    if (!s || s->in_interior) return;
    if (s->active_world_form_id == 0u) {
        world_stream_mojave_if_needed(s, force);
        return;
    }
    int gx = (int)floorf(s->player_pos.x / FNV_GB_CELL_M);
    int gy = (int)floorf(-s->player_pos.z / FNV_GB_CELL_M);
    if (!force && gx == s->streamed_cell_gx && gy == s->streamed_cell_gy &&
        s->active_world_form_id == s->streamed_world_form_id) {
        return;
    }
    s->streamed_cell_gx = gx;
    s->streamed_cell_gy = gy;
    s->streamed_world_form_id = s->active_world_form_id;
    s->last_stream_pos = s->player_pos;
    s->prop_count = 0;
    s->enemy_count = 0;

    /* Concentric priority: player cell (0,0) FIRST, then cardinals, then diagonals! */
    static const int kRingOrder[9][2] = {
        {  0,  0 },
        {  1,  0 }, { -1,  0 }, {  0,  1 }, {  0, -1 },
        {  1,  1 }, { -1,  1 }, {  1, -1 }, { -1, -1 }
    };
    int found_retail = 0;
    for (int oi = 0; oi < 9; oi++) {
        int dx = kRingOrder[oi][0];
        int dy = kRingOrder[oi][1];
        int slot_i = (dy + 1) * 3 + (dx + 1);
        int cx = gx + dx;
        int cy = gy + dy;
        char tpath[512];
        if (assets_resolve_land_tile_path(s, s->active_world_form_id, cx, cy, tpath, sizeof(tpath)) == 0) {
            char rel[128];
            snprintf(rel, sizeof(rel), "land_tiles/land_%08x_%d_%d.ptex", (unsigned)s->active_world_form_id, cx, cy);
            s->land_tile_slots[slot_i] = assets_load_ptex_cached(s, rel);
            if (s->land_tile_slots[slot_i] >= 0) found_retail = 1;
        } else {
            s->land_tile_slots[slot_i] = -1;
        }
        FnvPspCellSpan span;
        if (assets_find_exterior_cell_span(s, s->active_world_form_id, cx, cy, &span) == 0 && span.ref_count > 0u) {
            found_retail = 1;
            int cap = (span.ref_count > MAX_PROPS) ? MAX_PROPS : (int)span.ref_count;
            FnvPspCellRef *refs = (FnvPspCellRef *)malloc((size_t)cap * sizeof(FnvPspCellRef));
            if (refs) {
                int got = assets_read_cell_span_refs(s, &span, refs, cap);
                for (int prio = 0; prio <= 7 && s->prop_count < MAX_PROPS; prio++) {
                    for (int i = 0; i < got && s->prop_count < MAX_PROPS; i++) {
                        if (retail_ref_priority(refs[i].kind) != prio) continue;
                        spawn_retail_cell_ref(s, &refs[i], 0);
                    }
                }
                free(refs);
            }
        }
    }
    if (!found_retail && world_is_mojave_zone(s->current_zone)) {
        world_stream_mojave_if_needed(s, force);
        return;
    }
    assets_load_exterior_lights_disk(s, s->active_world_form_id, gx, gy);
    assets_load_lod_entries_disk(s, s->active_world_form_id);
    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
    assets_bind_character_models(s);
}

void world_enter_cell_xtel(EngineState *s, uint32_t dst_cell_id, uint32_t dst_world_id,
                           Vec3 dst_pos, float dst_yaw, int dst_is_interior, const char *label) {
    if (!s) return;
    audio_play_sfx(SFX_DOOR);
    engine_gfx_draw_loading_frame(s, (label && label[0]) ? label : "ENTERING AREA...", 40);

    if (s->cell_stack_depth < MAX_CELL_STACK) {
        CellStackFrame *fr = &s->cell_stack[s->cell_stack_depth++];
        memset(fr, 0, sizeof(*fr));
        fr->cell_form_id = s->active_cell_form_id;
        fr->world_form_id = s->active_world_form_id;
        fr->return_pos = s->player_pos;
        fr->return_yaw = s->cam_yaw;
        fr->was_interior = s->in_interior ? 1u : 0u;
        fr->zone_id = (uint8_t)s->current_zone;
        fr->interior_id = (uint8_t)s->current_interior;
        snprintf(fr->cell_name, sizeof(fr->cell_name), "%.39s", s->manifest.active_cell);
    }

    if (!dst_is_interior) {
        s->in_interior = 0;
        s->current_interior = INT_NONE;
        s->retail_interior_loaded = 0;
        s->active_cell_form_id = dst_cell_id;
        s->active_world_form_id = dst_world_id;
        s->open_world_active = 1;
        s->player_pos = dst_pos;
        s->cam_yaw = dst_yaw;
        s->player_yaw = dst_yaw;
        s->cam_inited = 0;
        if (label && label[0]) snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%.39s", label);
        world_stream_exterior_ring(s, 1);
        companion_teleport_near_player(s);
        return;
    }

    load_retail_interior_contents(s, dst_cell_id, dst_pos, dst_yaw, label);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ENTERED: %.24s", s->manifest.active_cell);
    s->vats.banner_timer = 1.4f;
}

int world_pop_cell_stack(EngineState *s) {
    if (!s) return 0;
    if (s->cell_stack_depth <= 0) {
        engine_exit_to_exterior(s);
        return 0;
    }
    CellStackFrame f = s->cell_stack[--s->cell_stack_depth];
    audio_play_sfx(SFX_DOOR);
    engine_gfx_draw_loading_frame(s, f.cell_name[0] ? f.cell_name : "RETURNING...", 50);

    if (f.was_interior) {
        if (f.interior_id == INT_RETAIL_CELL && f.cell_form_id != 0u) {
            load_retail_interior_contents(s, f.cell_form_id, f.return_pos, f.return_yaw, f.cell_name);
        } else {
            build_interior_room(s, (InteriorId)f.interior_id, f.cell_name);
            s->player_pos = f.return_pos;
            s->cam_yaw = f.return_yaw;
            s->player_yaw = f.return_yaw;
        }
    } else {
        s->in_interior = 0;
        s->current_interior = INT_NONE;
        s->retail_interior_loaded = 0;
        s->active_retail_cell_id = 0u;
        s->active_cell_form_id = f.cell_form_id;
        s->active_world_form_id = f.world_form_id;
        s->current_zone = (f.zone_id < MAX_ZONES) ? (ZoneId)f.zone_id : ZONE_GOODSPRINGS;
        s->open_world_active = world_is_mojave_zone(s->current_zone) || (f.world_form_id != 0u);
        s->player_pos = f.return_pos;
        s->cam_yaw = f.return_yaw;
        s->player_yaw = f.return_yaw;
        s->cam_inited = 0;
        if (f.cell_name[0]) snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%.39s", f.cell_name);
        if (s->active_world_form_id != 0u) {
            world_stream_exterior_ring(s, 1);
        } else if (s->open_world_active) {
            s->active_hub_idx = -1;
            world_stream_mojave_if_needed(s, 1);
        } else {
            engine_load_zone(s, s->current_zone);
            s->player_pos = f.return_pos;
            s->cam_yaw = f.return_yaw;
        }
        companion_teleport_near_player(s);
    }
    return 1;
}

void engine_enter_retail_interior(EngineState *s, uint32_t cell_form_id, const char *interior_name) {
    if (!s) return;
    Vec3 spawn = { 0.0f, 0.0f, 0.0f };
    float yaw = 0.0f;
    int found_door = 0;
    for (int i = 0; i < s->retail_door_ram_count; i++) {
        if (s->retail_doors[i].dst_cell_form_id == cell_form_id) {
            spawn.x =  s->retail_doors[i].dst_pos[0] * FNV_GB_UNIT_SCALE;
            spawn.y =  s->retail_doors[i].dst_pos[2] * FNV_GB_UNIT_SCALE;
            spawn.z = -s->retail_doors[i].dst_pos[1] * FNV_GB_UNIT_SCALE;
            yaw     = -s->retail_doors[i].dst_yaw;
            found_door = 1;
            break;
        }
    }
    if (!found_door) {
        RetailDoorRam disk_d;
        if (assets_find_door_to_cell_disk(s, cell_form_id, &disk_d) == 0) {
            spawn.x =  disk_d.dst_pos[0] * FNV_GB_UNIT_SCALE;
            spawn.y =  disk_d.dst_pos[2] * FNV_GB_UNIT_SCALE;
            spawn.z = -disk_d.dst_pos[1] * FNV_GB_UNIT_SCALE;
            yaw     = -disk_d.dst_yaw;
        }
    }
    world_enter_cell_xtel(s, cell_form_id, 0u, spawn, yaw, 1, interior_name);
    save_autosave(s);
}

void engine_enter_interior_id(EngineState *s, InteriorId id, const char *interior_name) {
    audio_play_sfx(SFX_DOOR);
    build_interior_room(s, id, interior_name);
    save_autosave(s);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ENTERED: %.24s", s->manifest.active_cell);
    s->vats.banner_timer = 1.4f;
}

void engine_enter_interior(EngineState *s, const char *interior_name) {
    InteriorId id = INT_SALOON;
    if (interior_name) {
        if (strstr(interior_name, "DOC")) id = INT_DOC_MITCHELL;
        else if (strstr(interior_name, "VIKKI")) id = INT_VIKKI_VANCE;
        else if (strstr(interior_name, "TOPS")) id = INT_THE_TOPS;
        else if (strstr(interior_name, "LUCKY")) id = INT_LUCKY_38;
    }
    engine_enter_interior_id(s, id, interior_name);
}

void engine_exit_to_exterior(EngineState *s) {
    InteriorId prev_int = s->current_interior;
    ZoneId z = s->current_zone;
    float ax = 0.0f, az = 0.0f;
    world_mojave_zone_anchor(z, &ax, &az);

    audio_play_sfx(SFX_DOOR);
    s->in_interior = 0;
    s->current_interior = INT_NONE;
    s->retail_interior_loaded = 0;
    s->open_world_active = world_is_mojave_zone(z);
    s->active_world_form_id = s->has_retail_cell_spans ? world_form_id_for_zone(s, z) : 0u;

    if (prev_int == INT_DOC_MITCHELL) {
        s->player_pos.x = ax - 8.2f; s->player_pos.z = az + 7.5f;
        s->cam_yaw = 1.35f;
        quest_on_story_beat(s, STORY_LEFT_DOC);
    } else if (prev_int == INT_VIKKI_VANCE) {
        s->player_pos.x = ax + 10.0f; s->player_pos.z = az - 3.0f;
        s->cam_yaw = 3.14f;
    } else if (prev_int == INT_THE_TOPS) {
        s->player_pos.x = ax - 11.0f; s->player_pos.z = az - 2.6f;
        s->cam_yaw = 3.14f;
    } else if (prev_int == INT_LUCKY_38) {
        s->player_pos.x = ax + 0.0f; s->player_pos.z = az - 14.5f;
        s->cam_yaw = 3.14f;
    } else if (prev_int == INT_RETAIL_CELL) {
        s->player_pos = s->ext_return_pos;
        s->cam_yaw = s->ext_return_yaw;
        s->active_retail_cell_id = 0;
    } else {
        s->player_pos.x = ax - 9.5f; s->player_pos.z = az - 3.6f;
        s->cam_yaw = 3.14f;
    }
    s->player_pos.y = world_terrain_height(s, s->player_pos.x, s->player_pos.z);
    s->cam_inited = 0;

    if (s->active_world_form_id != 0u) {
        s->active_hub_idx = -1;
        world_stream_exterior_ring(s, 1);
    } else if (s->open_world_active) {
        s->active_hub_idx = -1;
        world_stream_mojave_if_needed(s, 1);
    } else {
        engine_load_zone(s, z);
    }
    companion_teleport_near_player(s);

    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "EXITED TO %.22s", s->manifest.active_cell);
    s->vats.banner_timer = 1.4f;
    save_autosave(s);
}

void engine_init_defaults(EngineState *s) {
    memset(s, 0, sizeof(*s));
    s->running = 1;
    s->mode = MODE_TITLE;
    s->sim_time_scale = 1.0f;
    s->player_grounded = 1;
    s->enemy_prompt_idx = -1;
    s->player_model_idx = -1;
    s->player_txst_tex_slot = -1;
    s->player_txst_submesh_slot = 0u;
    s->head_model_idx = -1;
    s->head_old_tex_slot = -1;
    s->world_tex_slot = -1;
    s->plaster_tex_slot = -1;
    s->floor_tex_slot = -1;
    s->roof_tex_slot = -1;
    s->rock_tex_slot = -1;
    s->fabric_tex_slot = -1;
    s->metal_tex_slot = -1;
    s->road_tex_slot = -1;
    s->cactus_tex_slot = -1;
    for (int i = 0; i < 6; i++) s->npc_tex_slots[i] = -1;
    s->char_tex_slot = -1;
    s->ground_tex_slot = -1;
    s->dirt_tex_slot = -1;
    s->cached_courier_slot = -1;
    s->cached_doctor_slot = -1;
    s->cached_settler_slot = -1;
    s->cached_ncr_slot = -1;
    s->cached_raider_slot = -1;
    s->cached_benny_slot = -1;
    s->cached_sec_slot = -1;
    s->cached_crea_slot = -1;
    s->cached_gecko_slot = -1;
    s->cached_deathclaw_slot = -1;
    s->cached_scorp_slot = -1;
    s->cached_mutant_slot = -1;
    s->cached_ghoul_slot = -1;
    s->cached_joshua_slot = -1;
    s->cached_ulysses_slot = -1;
    s->cached_ghost_slot = -1;
    s->cached_thinktank_slot = -1;
    s->cached_eyebot_slot = -1;
    s->cached_cyberdog_slot = -1;
    for (int i = 0; i < 8; i++) s->cached_weap_slots[i] = -1;
    for (int i = 0; i < 4; i++) s->cached_flora_slots[i] = -1;
    for (int i = 0; i < 6; i++) s->cached_furn_slots[i] = -1;
    s->ui_sprites.title_logo.tex_slot = -1;
    s->ui_sprites.title_bg.tex_slot = -1;
    for (int i = 0; i < MAX_UI_LOADING_SCREENS; i++) s->ui_sprites.loading[i].tex_slot = -1;
    s->ui_sprites.loading_count = 0;
    s->ui_sprites.pipboy_frame.tex_slot = -1;
    s->ui_sprites.vaultboy_limbs.tex_slot = -1;
    s->ui_sprites.hud_frame.tex_slot = -1;
    s->ui_sprites.crosshair.tex_slot = -1;
    s->ui_sprites.lockpick_dial.tex_slot = -1;
    s->ui_sprites.terminal_frame.tex_slot = -1;
    s->aim_target_idx = -1;
    s->active_hub_idx = -1;
    s->streamed_cell_gx = 32767;
    s->streamed_cell_gy = 32767;
    for (int i = 0; i < 9; i++) s->land_tile_slots[i] = -1;
    snprintf(s->save_path, sizeof(s->save_path), "ms0:/PSP/SAVEDATA/FNVPSP000/slot0.fnvsav");
    engine_input_poll_defaults(&s->cfg);

    s->player_stats.special[0] = 6;
    s->player_stats.special[1] = 7;
    s->player_stats.special[2] = 6;
    s->player_stats.special[3] = 5;
    s->player_stats.special[4] = 6;
    s->player_stats.special[5] = 7;
    s->player_stats.special[6] = 6;
    s->player_stats.guns_skill = 42;
    s->player_stats.medicine_skill = 32;
    s->player_stats.speech_skill = 34;
    s->player_stats.barter_skill = 28;
    s->player_stats.science_skill = 25;
    s->player_stats.repair_skill = 30;
    s->player_stats.energy_skill = 28;
    s->player_stats.explosives_skill = 22;
    s->player_stats.lockpick_skill = 30;
    s->player_stats.melee_skill = 26;
    s->player_stats.sneak_skill = 32;
    s->player_stats.survival_skill = 28;
    s->player_stats.unarmed_skill = 24;
    s->player_stats.level = 1;
    s->player_stats.xp = 0;
    s->player_stats.caps = 120;
    s->player_stats.rads = 0;
    s->player_stats.dehydration = 0;
    s->player_stats.starvation = 0;
    s->player_stats.dt = 2; /* +2 base + Vault 21 Jumpsuit (DT 2) = 4 DT starting */
    s->player_stats.dr = 0.08f;
    s->player_stats.difficulty = 0;
    s->player_stats.hardcore = 0;
    s->player_stats.equipped_armor = 0;
    s->player_stats.owned_armor_mask = 1u; /* Starts wearing Vault 21 Jumpsuit */
    s->player_stats.equipped_helm = 0;
    s->player_stats.owned_helm_mask = 1u;
    fnv_limbs_init(&s->player_stats);
    s->player_stats.hp_max = fnv_calc_max_hp(&s->player_stats);
    s->player_stats.hp = s->player_stats.hp_max;
    s->player_stats.ap_max = fnv_calc_max_ap(&s->player_stats);
    s->player_stats.ap = s->player_stats.ap_max;

    fnv_inv_init(&s->inventory, &s->player_stats);
    FnvInventoryItem item;
    memset(&item, 0, sizeof(item));
    item.form_id = 0x00015169u; snprintf(item.name, sizeof(item.name), "STIMPAK");
    item.kind = FNV_ITEM_AID; item.quantity = 3; item.weight = 0.0f; item.value = 50;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "PURIFIED WATER");
    item.kind = FNV_ITEM_AID; item.quantity = 2; item.weight = 1.0f; item.value = 20;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "GECKO STEAK");
    item.kind = FNV_ITEM_AID; item.quantity = 2; item.weight = 1.0f; item.value = 24;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "SUNSET SARSAPARILLA");
    item.kind = FNV_ITEM_AID; item.quantity = 2; item.weight = 0.5f; item.value = 15;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "RADAWAY");
    item.kind = FNV_ITEM_AID; item.quantity = 2; item.weight = 0.5f; item.value = 40;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "DOCTOR'S BAG");
    item.kind = FNV_ITEM_AID; item.quantity = 1; item.weight = 1.0f; item.value = 65;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "9MM ROUNDS");
    item.kind = FNV_ITEM_AMMO; item.quantity = 60; item.weight = 0.02f; item.value = 2;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "5.56MM ROUNDS");
    item.kind = FNV_ITEM_AMMO; item.quantity = 24; item.weight = 0.03f; item.value = 3;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "20 GAUGE SHELL");
    item.kind = FNV_ITEM_AMMO; item.quantity = 12; item.weight = 0.05f; item.value = 3;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "MICROFUSION CELL");
    item.kind = FNV_ITEM_AMMO; item.quantity = 24; item.weight = 0.04f; item.value = 4;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "FRAG GRENADE");
    item.kind = FNV_ITEM_AMMO; item.quantity = 3; item.weight = 0.5f; item.value = 40;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "BOBBY PIN");
    item.kind = FNV_ITEM_MISC; item.quantity = 6; item.weight = 0.0f; item.value = 5;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "SCRAP METAL");
    item.kind = FNV_ITEM_MISC; item.quantity = 3; item.weight = 1.0f; item.value = 12;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "EMPTY CASING");
    item.kind = FNV_ITEM_MISC; item.quantity = 4; item.weight = 0.02f; item.value = 2;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "GECKO MEAT");
    item.kind = FNV_ITEM_MISC; item.quantity = 2; item.weight = 0.8f; item.value = 10;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "BROC FLOWER");
    item.kind = FNV_ITEM_MISC; item.quantity = 2; item.weight = 0.2f; item.value = 8;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "XANDER ROOT");
    item.kind = FNV_ITEM_MISC; item.quantity = 2; item.weight = 0.2f; item.value = 8;
    fnv_inv_add(&s->inventory, &item);
    snprintf(item.name, sizeof(item.name), "DUCT TAPE");
    item.kind = FNV_ITEM_MISC; item.quantity = 2; item.weight = 0.5f; item.value = 10;
    fnv_inv_add(&s->inventory, &item);

    add_weapon_ex(s, 0x000E3778u, "9MM PISTOL",      "9MM ROUNDS",     18, 17, 13, 34.0f, 0.22f,  8, FNV_WCLASS_GUN);
    add_weapon_ex(s, 0x0000434Du, "VARMINT RIFLE",   "5.56MM ROUNDS",  24, 22,  5, 48.0f, 0.48f, 12, FNV_WCLASS_GUN);
    add_weapon_ex(s, 0x00004322u, "CARAVAN SHOTGUN", "20 GAUGE SHELL", 38, 28,  2, 18.0f, 0.36f,  6, FNV_WCLASS_GUN);
    add_weapon_ex(s, 0x00004326u, "COMBAT KNIFE",    "MELEE",          24, 15,  1,  3.2f, 0.34f, 18, FNV_WCLASS_MELEE);
    add_weapon_ex(s, 0x00004330u, "FRAG GRENADE",    "FRAG GRENADE",   72, 24,  1, 22.0f, 0.85f, 10, FNV_WCLASS_EXPLOSIVE);
    s->active_weapon_idx = 0;
    s->weapon = s->weapons[0];
    s->player_ammo = fnv_calc_weapon_eff_clip(&s->weapon);

    s->cam_pitch = 0.12f;
    s->cam_dist = 3.65f;
    s->cfg_fov = 62.0f;
    s->cfg_detail_dist = 1; /* NORMAL detailGroup culling */
    s->cfg_clock_222 = 0;   /* 333 MHz max by default (toggleable to 222 MHz in Pause Menu!) */
    s->player_o2 = 100.0f;
    s->game_hour = 9.5f;   /* 09:30 AM Mojave morning */
    s->game_day = 1;
    s->flashlight_on = 0;
    s->weather = WEATHER_CLEAR;
    s->weather_timer = 140.0f;
    s->gfx_preset = 1;     /* BALANCED (82m atmospheric fog + 920m Skyline LODs) */
    s->perf_monitor = 0;
    s->ammo_subtype = FNV_AMMO_STD;
    cfg_load_runtime(s);

    snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "Mojave Wasteland");
    s->current_zone = ZONE_GOODSPRINGS;
    s->discovered_mask = (1u << ZONE_GOODSPRINGS);
    quest_init_defaults(s);
    companions_init(s);
    dialogue_init(s);
    assets_populate_travel_defaults(s);

    build_interior_room(s, INT_DOC_MITCHELL, "Doc Mitchell's House");
    save_refresh_metas(s);
}

void engine_swap_weapon(EngineState *s) {
    if (s->weapon_count <= 1) return;
    s->weapons[s->active_weapon_idx] = s->weapon;
    s->active_weapon_idx = (s->active_weapon_idx + 1) % s->weapon_count;
    s->weapon = s->weapons[s->active_weapon_idx];
    if (s->weapon.weapon_class == FNV_WCLASS_MELEE || s->weapon.weapon_class == FNV_WCLASS_UNARMED) {
        s->player_ammo = 1;
    } else if (s->weapon.weapon_class == FNV_WCLASS_EXPLOSIVE) {
        s->player_ammo = fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name);
    } else {
        int eff_clip = fnv_calc_weapon_eff_clip(&s->weapon);
        int avail = fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name);
        s->player_ammo = (avail >= eff_clip) ? eff_clip : avail;
        if (s->player_ammo == 0) s->player_ammo = eff_clip;
    }
    s->reload_timer = 0.0f;
    audio_play_sfx(SFX_UI_TICK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "EQUIPPED: %s", s->weapon.name);
    s->vats.banner_timer = 0.9f;
}

int engine_cycle_ammo_subtype(EngineState *s) {
    int is_energy = (strstr(s->weapon.name, "LASER") || strstr(s->weapon.name, "PLASMA")) ? 1 : 0;
    if (is_energy) {
        if (s->ammo_subtype == FNV_AMMO_STD) s->ammo_subtype = FNV_AMMO_OC;
        else if (s->ammo_subtype == FNV_AMMO_OC) s->ammo_subtype = FNV_AMMO_MC;
        else s->ammo_subtype = FNV_AMMO_STD;
    } else {
        if (s->ammo_subtype == FNV_AMMO_STD) s->ammo_subtype = FNV_AMMO_HP;
        else if (s->ammo_subtype == FNV_AMMO_HP) s->ammo_subtype = FNV_AMMO_AP;
        else s->ammo_subtype = FNV_AMMO_STD;
    }
    audio_play_sfx(SFX_RELOAD);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "AMMO LOADED: %s", fnv_rs_ammo_name(s->ammo_subtype));
    s->vats.banner_timer = 1.2f;
    return 1;
}

int engine_cycle_armor(EngineState *s) {
    for (int step = 1; step <= FNV_ARMOR_COUNT; step++) {
        uint8_t cand = (uint8_t)((s->player_stats.equipped_armor + step) % FNV_ARMOR_COUNT);
        if (s->player_stats.owned_armor_mask & (1u << cand)) {
            s->player_stats.equipped_armor = cand;
            audio_play_sfx(SFX_UI_TICK);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ARMOR: %s (DT %d)",
                     fnv_get_armor(cand)->name, (int)fnv_calc_effective_dt(&s->player_stats));
            s->vats.banner_timer = 1.2f;
            return 1;
        }
    }
    return 0;
}

int engine_cycle_helm(EngineState *s) {
    for (int step = 1; step <= FNV_HELM_COUNT; step++) {
        uint8_t cand = (uint8_t)((s->player_stats.equipped_helm + step) % FNV_HELM_COUNT);
        if (cand == 0 || (s->player_stats.owned_helm_mask & (1u << cand))) {
            s->player_stats.equipped_helm = cand;
            audio_play_sfx(SFX_UI_TICK);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "HELM: %s (DT %d)",
                     fnv_get_helm(cand)->name, (int)fnv_calc_effective_dt(&s->player_stats));
            s->vats.banner_timer = 1.2f;
            return 1;
        }
    }
    return 0;
}

int engine_consume_food_water(EngineState *s) {
    int surv_bonus = s->player_stats.survival_skill / 4;
    if (s->player_stats.dehydration >= s->player_stats.starvation && s->player_stats.dehydration > 0) {
        int idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "PURIFIED WATER");
        if (idx < 0) idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "SARSAPARILLA");
        if (idx >= 0) {
            fnv_inv_consume(&s->inventory, idx, 1);
            s->player_stats.dehydration -= 320;
            if (s->player_stats.dehydration < 0) s->player_stats.dehydration = 0;
            s->player_stats.hp += 16 + surv_bonus;
            if (s->player_stats.hp > s->player_stats.hp_max) s->player_stats.hp = s->player_stats.hp_max;
            audio_play_sfx(SFX_STIMPAK);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "DRANK WATER (-320 H2O +%d HP)", 16 + surv_bonus);
            s->vats.banner_timer = 1.1f;
            return 1;
        }
    }
    int fidx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "GECKO STEAK");
    if (fidx >= 0) {
        fnv_inv_consume(&s->inventory, fidx, 1);
        s->player_stats.starvation -= 350;
        if (s->player_stats.starvation < 0) s->player_stats.starvation = 0;
        s->player_stats.hp += 22 + surv_bonus;
        if (s->player_stats.hp > s->player_stats.hp_max) s->player_stats.hp = s->player_stats.hp_max;
        audio_play_sfx(SFX_STIMPAK);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ATE GECKO STEAK (-350 FOD +%d HP)", 22 + surv_bonus);
        s->vats.banner_timer = 1.1f;
        return 1;
    }
    return engine_use_radaway(s);
}

int engine_use_stimpak(EngineState *s) {
    if (s->player_stats.hp >= s->player_stats.hp_max) return 0;
    int idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "STIMPAK");
    if (idx < 0) {
        idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "SUNSET SARSAPARILLA");
        if (idx < 0) {
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "NO STIMPAKS LEFT");
            s->vats.banner_timer = 0.9f;
            return 0;
        }
        fnv_inv_consume(&s->inventory, idx, 1);
        s->player_stats.hp += 25;
        if (s->player_stats.hp > s->player_stats.hp_max) s->player_stats.hp = s->player_stats.hp_max;
        s->player_stats.caps += 1;
        audio_play_sfx(SFX_STIMPAK);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "SARSAPARILLA +25 HP +1 CAP");
        s->vats.banner_timer = 1.0f;
        return 1;
    }
    fnv_inv_consume(&s->inventory, idx, 1);
    int heal = fnv_calc_stimpak_heal(&s->player_stats);
    if (companion_has_perk(s, COMP_ARCADE)) heal = (heal * 120) / 100; /* Arcade Gannon Better Healing! */
    s->stimpaks_used++;
    audio_play_sfx(SFX_STIMPAK);
    if (s->player_stats.hardcore) {
        /* Authentic Fallout: New Vegas Hardcore Mode: Stimpaks heal over time instead of instantly! */
        s->stimpak_hot_rem += (float)heal;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "STIMPAK +%d HP OVER TIME (HC)", heal);
    } else {
        s->player_stats.hp += heal;
        if (s->player_stats.hp > s->player_stats.hp_max) s->player_stats.hp = s->player_stats.hp_max;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "STIMPAK +%d HP", heal);
    }
    s->vats.banner_timer = 1.0f;
    return 1;
}

int engine_use_radaway(EngineState *s) {
    if (s->player_stats.rads <= 0) return 0;
    int idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "RADAWAY");
    if (idx < 0) return 0;
    fnv_inv_consume(&s->inventory, idx, 1);
    int clean = fnv_calc_radaway_cleanse(&s->player_stats);
    s->player_stats.rads -= clean;
    if (s->player_stats.rads < 0) s->player_stats.rads = 0;
    audio_play_sfx(SFX_STIMPAK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "RADAWAY -%d RAD", clean);
    s->vats.banner_timer = 1.1f;
    return 1;
}

int engine_use_doctors_bag(EngineState *s) {
    int idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AID, "DOCTOR'S BAG");
    if (idx < 0) return 0;
    fnv_inv_consume(&s->inventory, idx, 1);
    fnv_heal_all_limbs(&s->player_stats);
    audio_play_sfx(SFX_STIMPAK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "ALL LIMBS RESTORED (100%%)");
    s->vats.banner_timer = 1.2f;
    return 1;
}

int engine_repair_active_weapon(EngineState *s) {
    if (s->weapon.condition >= 99.5f) return 0;
    int kit = fnv_inv_find_kind(&s->inventory, FNV_ITEM_MISC, "WEAPON REPAIR KIT");
    if (kit >= 0) {
        fnv_inv_consume(&s->inventory, kit, 1);
        float gain = 45.0f + (float)s->player_stats.repair_skill * 0.35f;
        s->weapon.condition += gain;
        if (s->weapon.condition > 100.0f) s->weapon.condition = 100.0f;
        s->weapons[s->active_weapon_idx].condition = s->weapon.condition;
        audio_play_sfx(SFX_RELOAD);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "REPAIR KIT USED -> %d%% CND!", (int)(s->weapon.condition + 0.5f));
        s->vats.banner_timer = 1.2f;
        return 1;
    }
    int cost = fnv_has_perk(&s->player_stats, FNV_PERK_JURY_RIGGING) ? 7 : 15;
    if (s->player_stats.caps < cost) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "REPAIR NEEDS %d CAPS", cost);
        s->vats.banner_timer = 1.0f;
        return 0;
    }
    s->player_stats.caps -= cost;
    float gain = 18.0f + (float)s->player_stats.repair_skill * 0.45f;
    if (fnv_has_perk(&s->player_stats, FNV_PERK_JURY_RIGGING)) gain += 35.0f;
    s->weapon.condition += gain;
    if (s->weapon.condition > 100.0f) s->weapon.condition = 100.0f;
    s->weapons[s->active_weapon_idx].condition = s->weapon.condition;
    audio_play_sfx(SFX_RELOAD);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "REPAIRED %s (%d%%)", s->weapon.name, (int)(s->weapon.condition + 0.5f));
    s->vats.banner_timer = 1.1f;
    return 1;
}

int engine_try_interact(EngineState *s) {
    /* 1. Enter/Exit Doors (including dynamic retail FalloutNV.esm XTEL interiors!) */
    for (int i = 0; i < s->prop_count; i++) {
        WorldProp *p = &s->props[i];
        if (p->kind != 6) continue;
        if (engine_dist3(s->player_pos, p->pos) <= 2.8f) {
            if (s->in_interior) {
                int leaving_doc = (s->current_interior == INT_DOC_MITCHELL || s->active_cell_form_id == 0x00104C1Cu);
                if (p->interior_id == INT_RETAIL_CELL && p->dest_cell_id != 0u &&
                    p->dest_cell_id != s->active_cell_form_id) {
                    /* Check if destination matches parent on cell_stack (return door!) */
                    if (s->cell_stack_depth > 0 &&
                        s->cell_stack[s->cell_stack_depth - 1].cell_form_id == p->dest_cell_id) {
                        world_pop_cell_stack(s);
                    } else {
                        uint32_t dst_w = p->dest_is_interior ? 0u :
                                         (p->dest_world_id ? p->dest_world_id : world_form_id_for_zone(s, s->current_zone));
                        world_enter_cell_xtel(s, p->dest_cell_id, dst_w,
                                              p->dest_pos, p->dest_yaw, p->dest_is_interior ? 1 : 0, p->label);
                    }
                    if (!s->in_interior && leaving_doc) quest_on_story_beat(s, STORY_LEFT_DOC);
                } else if (s->cell_stack_depth > 0) {
                    world_pop_cell_stack(s);
                    if (!s->in_interior && leaving_doc) quest_on_story_beat(s, STORY_LEFT_DOC);
                } else {
                    engine_exit_to_exterior(s);
                }
            } else if (p->interior_id == INT_RETAIL_CELL && p->dest_cell_id != 0u) {
                int dst_int = p->dest_is_interior ? 1 : 0;
                uint32_t dst_w = dst_int ? 0u :
                                 (p->dest_world_id ? p->dest_world_id :
                                  (s->active_world_form_id ? s->active_world_form_id : 0x000DA726u));
                world_enter_cell_xtel(s, p->dest_cell_id, dst_w,
                                      p->dest_pos, p->dest_yaw, dst_int, p->label);
            } else if (p->interior_id != INT_NONE) {
                engine_enter_interior_id(s, (InteriorId)p->interior_id, p->label);
            } else {
                engine_enter_interior(s, p->label);
            }
            return 1;
        }
    }
    /* 2. Interactive Stations: Vigor Tester (CharGen), RobCo Terminal (Hack), Campfire/Workbench/Reloading Bench! */
    for (int i = 0; i < s->prop_count; i++) {
        WorldProp *p = &s->props[i];
        if (p->station_kind == 0) continue;
        if (engine_dist3(s->player_pos, p->pos) <= 2.8f) {
            if (p->station_kind == 1) { chargen_open(s); return 1; }
            if (p->station_kind == 2) {
                if (p->looted) {
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "TERMINAL ALREADY HACKED");
                    s->vats.banner_timer = 1.0f;
                    return 1;
                }
                return hack_open(s, i);
            }
            if (p->station_kind >= 3 && p->station_kind <= 5) {
                craft_open(s, (int)p->station_kind);
                return 1;
            }
            if (p->station_kind == 6) {
                /* Dead Money: Disable Bomb Collar Radio Speaker! */
                p->looted = 1;
                quest_on_story3_beat(s, STORY3_DM_SPEAKER_OFF);
                audio_play_sfx(SFX_HIT);
                return 1;
            }
            if (p->station_kind == 7) {
                /* Dead Money: Breach Sierra Madre Vault & haul 37 Gold Bars! */
                p->looted = 1;
                quest_on_story3_beat(s, STORY3_DM_VAULT_DONE);
                audio_play_sfx(SFX_LEVELUP);
                return 1;
            }
            if (p->station_kind == 8 && !p->looted) {
                /* Lonesome Road: Laser Detonator -> Detonate Divide Nuclear Warhead! */
                p->looted = 1;
                p->scale.y = 0.35f;
                p->color = 0xFF282828u;
                quest_on_story3_beat(s, STORY3_LR_WARHEAD_DONE);
                audio_play_sfx(SFX_GUNSHOT);
                return 1;
            }
            if (p->station_kind == 9 || p->station_kind == 10) {
                /* Act II Securitron Vault Terminal OR Dead Money Elijah Holo Terminal! */
                dialogue_open_station(s, (int)p->station_kind);
                return 1;
            }
            if (p->station_kind == 11) {
                /* Honest Hearts: Randall Clark's Survivalist Terminal Log! */
                p->looted = 1;
                story_notes_unlock(s, NOTE_SURVIVALIST_LOG);
                fnv_award_xp(&s->player_stats, 100);
                audio_play_sfx(SFX_UI_TICK);
                return 1;
            }
        }
    }
    /* 2b. Casino Tables (Blackjack, Roulette, Slots) & Saloon Caravan Poker Tables! */
    for (int i = 0; i < s->prop_count; i++) {
        WorldProp *p = &s->props[i];
        if (p->kind != 7) continue;
        if (engine_dist3(s->player_pos, p->pos) > 2.8f) continue;
        int cid = (s->current_interior == INT_THE_TOPS || s->current_zone == ZONE_STRIP) ? 2 :
                  (s->current_interior == INT_VIKKI_VANCE || s->current_zone == ZONE_PRIMM) ? 0 : 1;
        const char *venue = (cid == 2) ? "THE TOPS CASINO" : (cid == 0 ? "VIKKI & VANCE" : "PROSPECTOR SALOON");
        if (p->style == 10) { casino_open(s, CASINO_SLOTS, cid, venue); return 1; }
        if (p->style == 14) { casino_open(s, CASINO_ROULETTE, cid, venue); return 1; }
        if (p->style == 7)  {
            CasinoGameKind ck = (s->current_interior == INT_SALOON) ? CASINO_CARAVAN : CASINO_BLACKJACK;
            casino_open(s, ck, cid, venue);
            return 1;
        }
    }
    /* 2c. Active Recruited Companion -> 8-Slice PSP Companion Wheel! */
    for (int ci = 0; ci < MAX_COMPANIONS; ci++) {
        if (!s->companions[ci].recruited) continue;
        if (engine_dist3(s->player_pos, s->companions[ci].pos) <= 2.8f) {
            companion_wheel_open(s, ci);
            return 1;
        }
    }
    /* 3. Talk to NPC OR Pickpocket while crouched! */
    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active || e->is_hostile || e->dying) continue;
        if (engine_dist3(s->player_pos, e->pos) <= 3.2f) {
            if (s->player_crouching) pickpocket_open(s, i);
            else dialogue_open_for_actor(s, i);
            return 1;
        }
    }
    /* 3b. Crouch-disarm nearby placed proximity landmine */
    if (s->player_crouching && mine_try_disarm(s)) {
        return 1;
    }
    /* 4. Locked Safes (Lockpick minigame!), Owned Containers ([STEAL] Karma loss) & Crates */
    for (int i = 0; i < s->prop_count; i++) {
        WorldProp *p = &s->props[i];
        if (p->kind != 5 || p->looted) continue;
        if (engine_dist3(s->player_pos, p->pos) <= 2.6f) {
            if (p->lock_level > 0) {
                return lockpick_open(s, i);
            }
            p->looted = 1;
            world_mem_mark_looted(s, p->persist_key);
            if (p->is_owned) crime_apply_karma(s, -15, "STOLEN ITEM");
            if (strstr(p->label, "JEANNIE MAY")) {
                quest_on_story4_beat(s, STORY4_BOONE_BILL_OF_SALE);
            } else if (strstr(p->label, "GRAVE STASH")) {
                story_notes_unlock(s, NOTE_CEMETERY_CLUE);
            }
            char lsum[96] = "";
            if (p->base_form_id != 0u &&
                loot_resolve_container_disk(s, p->base_form_id, p->persist_key, lsum, sizeof(lsum)) > 0) {
                audio_play_sfx(SFX_UI_TICK);
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LOOTED: %.42s", lsum);
                s->vats.banner_timer = 1.6f;
            } else {
                quest_on_looted_crate(s);
            }
            return 1;
        }
    }
    /* 5. Loot fallen enemies */
    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->dying || e->looted) continue;
        if (engine_dist3(s->player_pos, e->pos) <= 2.6f) {
            e->looted = 1;
            s->player_stats.caps += 22;
            FnvInventoryItem ammo;
            memset(&ammo, 0, sizeof(ammo));
            snprintf(ammo.name, sizeof(ammo.name), "9MM ROUNDS");
            ammo.kind = FNV_ITEM_AMMO; ammo.quantity = 12; ammo.weight = 0.02f; ammo.value = 2;
            fnv_inv_add(&s->inventory, &ammo);
            if (strstr(e->name, "GECKO")) {
                snprintf(ammo.name, sizeof(ammo.name), "GECKO MEAT");
                ammo.kind = FNV_ITEM_MISC; ammo.quantity = 1; ammo.weight = 0.8f; ammo.value = 10;
                fnv_inv_add(&s->inventory, &ammo);
            } else {
                snprintf(ammo.name, sizeof(ammo.name), "EMPTY CASING");
                ammo.kind = FNV_ITEM_MISC; ammo.quantity = 2; ammo.weight = 0.02f; ammo.value = 2;
                fnv_inv_add(&s->inventory, &ammo);
            }
            audio_play_sfx(SFX_UI_TICK);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LOOTED +12 9MM +22 CAPS +PARTS");
            s->vats.banner_timer = 1.2f;
            return 1;
        }
    }
    return 0;
}

int engine_can_fast_travel(const EngineState *s) {
    if (!s) return 0;
    if (fnv_has_perk(&s->player_stats, FNV_PERK_LONG_HAUL)) return 1;
    float eff_max = s->inventory.max_carry_weight + chem_carry_bonus(s);
    return (s->inventory.carry_weight <= eff_max) ? 1 : 0;
}

int world_is_animal_calm(const EngineState *s, const ActorEntity *e) {
    if (!s || !e || !fnv_has_perk(&s->player_stats, FNV_PERK_ANIMAL_FRIEND)) return 0;
    if (e->hit_flash_timer > 0.0f || e->stats.hp < e->stats.hp_max) return 0;
    return (fnv_str_contains_ci(e->name, "GECKO") || fnv_str_contains_ci(e->name, "BIGHORNER") ||
            fnv_str_contains_ci(e->name, "COYOTE") || fnv_str_contains_ci(e->name, "NIGHTSTALKER")) ? 1 : 0;
}

int world_actor_is_robot(const ActorEntity *e) {
    if (!e || !e->name[0]) return 0;
    return (fnv_str_contains_ci(e->name, "SECURITRON") || fnv_str_contains_ci(e->name, "VICTOR") ||
            fnv_str_contains_ci(e->name, "ROBOT") || fnv_str_contains_ci(e->name, "SENTRY") ||
            fnv_str_contains_ci(e->name, "PROTECTRON") || fnv_str_contains_ci(e->name, "GUTSY") ||
            fnv_str_contains_ci(e->name, "TURRET") || fnv_str_contains_ci(e->name, "EYEBOT") ||
            fnv_str_contains_ci(e->name, "ROBO-SCORP")) ? 1 : 0;
}

int engine_travel_to_cell(EngineState *s, int travel_idx) {
    if (travel_idx < 0 || travel_idx >= s->travel_cell_count) return -1;
    s->active_travel_idx = travel_idx;
    FastTravelCell *tc = &s->travel_cells[travel_idx];
    s->active_cell_id = tc->form_id;
    engine_gfx_draw_loading_frame(s, tc->name[0] ? tc->name : "FAST TRAVEL...", 50);

    ZoneId z = (tc->zone_id < MAX_ZONES) ? (ZoneId)tc->zone_id : ZONE_GOODSPRINGS;
    engine_load_zone(s, z);
    if (s->open_world_active) {
        int matched_hub = 0;
        for (int hi = 0; hi < MOJAVE_HUB_COUNT; hi++) {
            if (strcasecmp(kMojaveHubNames[hi], tc->name) == 0) {
                RsHubMeta hm;
                if (fnv_rs_get_hub_meta((uint32_t)hi, &hm) == 0) {
                    s->player_pos.x = hm.ax;
                    s->player_pos.z = hm.az + 5.5f;
                    s->player_pos.y = world_terrain_height(s, s->player_pos.x, s->player_pos.z);
                    s->cam_inited = 0;
                    world_stream_mojave_if_needed(s, 1);
                }
                matched_hub = 1;
                break;
            }
        }
        if (!matched_hub && tc->is_retail_marker) {
            s->player_pos.x = tc->world_x;
            s->player_pos.z = tc->world_z;
            s->player_pos.y = world_terrain_height(s, s->player_pos.x, s->player_pos.z);
            s->cam_inited = 0;
            world_stream_mojave_if_needed(s, 1);
        }
    }
    /* If retail ESM XTEL interior doors were loaded, expose nearby interior door prop so player can enter! */
    if (!s->in_interior && s->retail_door_ram_count > 0 && s->prop_count < MAX_PROPS) {
        const RetailDoorRam *rd = &s->retail_doors[travel_idx % s->retail_door_ram_count];
        if (rd->dst_cell_form_id != 0u && rd->dst_is_interior) {
            add_prop_ex(s, s->player_pos.x, s->player_pos.z, 3.2f, 0.0f, -4.5f,
                        1.45f, 2.35f, 0.28f, 0.0f, 0xFF3E6288u, 6, INT_RETAIL_CELL, rd->dst_name);
            if (s->prop_count > 0) {
                WorldProp *dp = &s->props[s->prop_count - 1];
                dp->dest_cell_id = rd->dst_cell_form_id;
                dp->dest_is_interior = rd->dst_is_interior;
                dp->dest_pos.x =  rd->dst_pos[0] * FNV_GB_UNIT_SCALE;
                dp->dest_pos.y =  rd->dst_pos[2] * FNV_GB_UNIT_SCALE;
                dp->dest_pos.z = -rd->dst_pos[1] * FNV_GB_UNIT_SCALE;
                dp->dest_yaw   = -rd->dst_yaw;
            }
        }
    }
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%s", tc->name);
    snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "%s", tc->world_name);
    if (tc->form_id != 0) {
        assets_populate_cell_from_pref(s, tc->form_id);
        assets_bind_character_models(s);
        assets_bind_world_models(s);
    }
    assets_apply_cell_atmosphere(s, tc->world_name, tc->name);
    companion_teleport_near_player(s);

    s->cam_yaw = 0.0f;
    s->cam_inited = 0;
    s->pipboy_open = 0;
    audio_play_sfx(SFX_DOOR);
    save_autosave(s);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "FAST TRAVELED: %.22s", tc->name);
    s->vats.banner_timer = 1.6f;
    return 0;
}

static const char *read_ptxt_string(const uint8_t *blob, const uint32_t *offsets,
                                    uint32_t count, uint32_t blob_size, uint32_t id) {
    if (!blob || !offsets || id >= count) return NULL;
    uint32_t off = offsets[id];
    if (off >= blob_size) return NULL;
    return (const char *)(blob + off);
}

static ZoneId classify_zone_name(const char *name) {
    if (!name) return ZONE_GOODSPRINGS;
    if (strstr(name, "Primm") || strstr(name, "Vikki") || strstr(name, "Bison")) return ZONE_PRIMM;
    if (strstr(name, "Novac") || strstr(name, "Dinky")) return ZONE_NOVAC;
    if (strstr(name, "Boulder")) return ZONE_BOULDER_CITY;
    if (strstr(name, "Strip") || strstr(name, "Vegas") || strstr(name, "Tops") || strstr(name, "Lucky")) return ZONE_STRIP;
    if (strstr(name, "Sierra") || strstr(name, "Villa")) return ZONE_SIERRA_MADRE;
    if (strstr(name, "Zion") || strstr(name, "Sorrows")) return ZONE_ZION;
    if (strstr(name, "Big MT") || strstr(name, "Think Tank")) return ZONE_BIG_MT;
    if (strstr(name, "Divide") || strstr(name, "Hopeville")) return ZONE_DIVIDE;
    if (strstr(name, "Gun Runners") || strstr(name, "Arsenal")) return ZONE_GUN_RUNNERS;
    return ZONE_GOODSPRINGS;
}

static void (*g_boot_hook_fn)(int stage) = NULL;

void engine_set_boot_hook(void (*fn)(int stage)) {
    g_boot_hook_fn = fn;
}

int engine_derive_boot_data_dir(const char *argv0, char *out_dir, size_t out_sz) {
    if (out_dir && out_sz > 0) out_dir[0] = '\0';
    if (!argv0 || !argv0[0] || !out_dir || out_sz < 16) return -1;
    /* Require a PSP device prefix (ms0:/, disc0:/, ef0:/, host0:/) so child threads NEVER hit NOCWD! */
    const char *colon = strchr(argv0, ':');
    if (!colon) return -1;
    const char *last_sep = strrchr(argv0, '/');
    const char *last_bs = strrchr(argv0, '\\');
    if (last_bs && (!last_sep || last_bs > last_sep)) last_sep = last_bs;
    if (!last_sep || last_sep <= colon) return -1;
    size_t dir_len = (size_t)(last_sep - argv0);
    if (dir_len + 6u >= out_sz) return -1;
    memcpy(out_dir, argv0, dir_len);
    memcpy(out_dir + dir_len, "/data", 6u);
    return 0;
}

void engine_set_boot_argv0(EngineState *s, const char *argv0) {
    if (!s) return;
    engine_derive_boot_data_dir(argv0, s->boot_dir, sizeof(s->boot_dir));
}

void engine_boot_sequence(EngineState *s, const char *override_data_dir) {
    if (!s) return;
#ifdef TARGET_PSP
    engine_gfx_init();
#endif
    if (g_boot_hook_fn) g_boot_hook_fn(BOOT_STAGE_GFX_INIT);

    engine_gfx_draw_boot_frame("INITIALIZING MOJAVE...", 5);
    if (g_boot_hook_fn) g_boot_hook_fn(BOOT_STAGE_FRAME0);

    if (g_boot_hook_fn) g_boot_hook_fn(BOOT_STAGE_ASSETS);
    if (override_data_dir && override_data_dir[0]) {
        engine_load_data_assets(s, override_data_dir);
    } else {
        engine_resolve_and_load_assets(s);
    }
    engine_gfx_draw_boot_frame("ENTERING MOJAVE WASTELAND...", 100);
}

static int dir_exists_probe(const char *path) {
    if (!path || !path[0]) return 0;
#ifndef _WIN32
    DIR *dp = opendir(path);
    if (dp) { closedir(dp); return 1; }
    return 0;
#else
    return 1;
#endif
}

int engine_resolve_and_load_assets(EngineState *s) {
    /* Absolute PSP device roots FIRST (boot_dir -> disc0:/ -> ms0:/) before relative "data"
     * so PSP child Media Engine audio threads (fnv_me_mp3 / fnv_me_vox) NEVER fail with NOCWD! */
    const char *roots[4] = {
        (s && s->boot_dir[0]) ? s->boot_dir : NULL,
        "disc0:/PSP_GAME/SYSDIR/data",
        "ms0:/PSP/GAME/FNVPSP/data",
        "data"
    };
    for (int i = 0; i < 4; i++) {
        if (!roots[i] || !roots[i][0]) continue;
        char probe[300];
        snprintf(probe, sizeof(probe), "%s/world_index.pidx", roots[i]);
        FILE *fp = fopen(probe, "rb");
        if (fp) {
            fclose(fp);
            if (strncmp(roots[i], "disc0:", 6) == 0 && !s->sidecar_dir[0] &&
                dir_exists_probe("ms0:/PSP/GAME/FNVPSP/data")) {
                snprintf(s->sidecar_dir, sizeof(s->sidecar_dir), "ms0:/PSP/GAME/FNVPSP/data");
            }
            return engine_load_data_assets(s, roots[i]);
        }
    }
    return engine_load_data_assets(s, (s && s->boot_dir[0]) ? s->boot_dir : "ms0:/PSP/GAME/FNVPSP/data");
}

int engine_load_data_assets(EngineState *s, const char *data_dir) {
    assets_close_disk_handles();
    free(s->pmap_table);
    s->pmap_table = NULL;
    s->pmap_table_count = 0u;
    snprintf(s->data_dir, sizeof(s->data_dir), "%.255s", data_dir);
    if (!s->sidecar_dir[0] && strncmp(data_dir, "disc0:", 6) == 0 &&
        dir_exists_probe("ms0:/PSP/GAME/FNVPSP/data")) {
        snprintf(s->sidecar_dir, sizeof(s->sidecar_dir), "ms0:/PSP/GAME/FNVPSP/data");
    }
    audio_set_sidecar_dir(s->sidecar_dir);
    media_set_sidecar_dir(s->sidecar_dir);
    s->stale_v1_detected = 0;

    char path[512];
    if (assets_resolve_file_path(s, "psp_controls.cfg", path, sizeof(path)) == 0) {
        engine_input_load_config(&s->cfg, path);
    }

    /* Pre-check world_index.pidx version so stale v0.21 (v1) data is rejected cleanly! */
    if (assets_resolve_file_path(s, "world_index.pidx", path, sizeof(path)) == 0) {
        FILE *chk = fopen(path, "rb");
        if (chk) {
            FnvPspPidxHeader ch;
            if (fread(&ch, 1, sizeof(ch), chk) == sizeof(ch) &&
                ch.magic == FNVPSP_MAGIC_PIDX && ch.version != FNVPSP_FMT_VERSION) {
                s->stale_v1_detected = 1;
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                         "STALE V%u DATA - REBUILD WITH v0.23.2", (unsigned)ch.version);
                s->vats.banner_timer = 8.0f;
                fclose(chk);
                return -1;
            }
            fclose(chk);
        }
    }

    /* Load retail model & texture catalogs, UI sprite bank, Media Engine audio catalog & video catalog */
    assets_load_catalogs(s);
    assets_load_ui_sprites(s);
    engine_gfx_draw_boot_frame("LOADING AUDIO & MEDIA...", 18);
    audio_load_catalog(data_dir);
    media_init(data_dir);

    uint32_t str_count = 0, str_blob_sz = 0;
    uint32_t *str_offsets = NULL;
    uint8_t *str_blob = NULL;

    snprintf(path, sizeof(path), "%s/strings.ptxt", data_dir);
    FILE *ft = fopen(path, "rb");
    if (ft) {
        FnvPspPtxtHeader th;
        if (fread(&th, 1, sizeof(th), ft) == sizeof(th) &&
            th.magic == FNVPSP_MAGIC_PTXT && th.version == FNVPSP_FMT_VERSION &&
            th.string_count <= 500000u && th.blob_size <= 24u * 1024u * 1024u) {
            str_count = th.string_count;
            str_blob_sz = th.blob_size;
            if (str_count > 0) {
                str_offsets = (uint32_t *)malloc(str_count * sizeof(uint32_t));
                if (str_offsets && fread(str_offsets, sizeof(uint32_t), str_count, ft) != str_count) {
                    free(str_offsets); str_offsets = NULL;
                }
            }
            if (str_blob_sz > 0) {
                str_blob = (uint8_t *)malloc(str_blob_sz + 1);
                if (str_blob) {
                    size_t got = fread(str_blob, 1, str_blob_sz, ft);
                    str_blob[got] = '\0';
                }
            }
            s->manifest.string_count = str_count;
            if (str_offsets && str_blob) {
                assets_set_boot_ptxt_cache(str_blob, str_offsets, str_count, str_blob_sz);
            }
        }
        fclose(ft);
    }
    engine_gfx_draw_boot_frame("INDEXING MOJAVE WORLD...", 34);

    snprintf(path, sizeof(path), "%s/world_index.pidx", data_dir);
    FILE *fi = fopen(path, "rb");
    if (fi) {
        FnvPspPidxHeader h;
        if (fread(&h, 1, sizeof(h), fi) == sizeof(h) &&
            h.magic == FNVPSP_MAGIC_PIDX && h.version == FNVPSP_FMT_VERSION) {
            s->manifest.loaded_from_disk = 1;
            s->manifest.dlc_mask = h.dlc_mask;
            s->manifest.plugin_count = h.plugin_count;
            s->manifest.cell_count = h.cell_count;
            s->manifest.npc_count = h.npc_count;
            s->manifest.weap_count = h.weap_count;
            s->manifest.quest_count = h.quest_count;

            if (h.plugin_count > 0) fseek(fi, (long)(h.plugin_count * sizeof(FnvPspPidxPlugin)), SEEK_CUR);

            if (h.cell_count > 0) {
                for (uint32_t ci = 0; ci < h.cell_count; ci++) {
                    FnvPspPidxCell c;
                    if (fread(&c, 1, sizeof(c), fi) != sizeof(c)) break;
                    const char *cn = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, c.name_str_id);
                    if (ci == 0) s->active_cell_id = c.form_id;
                    if (!cn || !cn[0]) continue;
                    ZoneId cz = classify_zone_name(cn);
                    int matched = 0;
                    for (int ti = 0; ti < s->travel_cell_count; ti++) {
                        if (s->travel_cells[ti].zone_id == (uint8_t)cz &&
                            (strstr(s->travel_cells[ti].name, cn) || strstr(cn, "Goodsprings") || strstr(cn, "Primm") ||
                             strstr(cn, "Novac") || strstr(cn, "Boulder") || strstr(cn, "Strip") ||
                             strstr(cn, "Villa") || strstr(cn, "Sorrows") || strstr(cn, "Think Tank") ||
                             strstr(cn, "Hopeville") || strstr(cn, "Gun Runners"))) {
                            s->travel_cells[ti].form_id = c.form_id;
                            s->travel_cells[ti].world_form_id = c.world_form_id;
                            s->travel_cells[ti].refr_count = c.refr_count;
                            matched = 1;
                            break;
                        }
                    }
                if (!matched && s->travel_cell_count < MAX_FAST_CELLS) {
                    FastTravelCell *tc = &s->travel_cells[s->travel_cell_count++];
                    memset(tc, 0, sizeof(*tc));
                    tc->form_id = c.form_id;
                    tc->world_form_id = c.world_form_id;
                    snprintf(tc->name, sizeof(tc->name), "%.35s", cn);
                    snprintf(tc->world_name, sizeof(tc->world_name), "Mojave / DLC");
                    tc->grid_x = c.grid_x;
                    tc->grid_y = c.grid_y;
                    tc->refr_count = c.refr_count;
                    tc->zone_id = (uint8_t)cz;
                    tc->is_interior = (c.flags & FNVPSP_CELL_FLAG_INTERIOR) ? 1 : 0;
                }
                if (!(c.flags & FNVPSP_CELL_FLAG_INTERIOR) && c.world_form_id != 0u &&
                    (int)cz >= 0 && (int)cz < MAX_ZONES && s->zone_world_form_ids[cz] == 0u) {
                    s->zone_world_form_ids[cz] = c.world_form_id;
                }
            }
        }

        uint32_t to_read = (h.entity_count > 256u) ? 256u : h.entity_count;
        for (uint32_t i = 0; i < to_read; i++) {
            FnvPspPidxEntity e;
            if (fread(&e, 1, sizeof(e), fi) != sizeof(e)) break;
            const char *en = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, e.name_str_id);
            if (memcmp(e.rec_type, "WRLD", 4) == 0 && e.form_id != 0u) {
                const char *wn = (en && en[0]) ? en : read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, e.edid_str_id);
                if (wn && wn[0]) {
                    ZoneId wz = classify_zone_name(wn);
                    if (world_is_mojave_zone(wz)) {
                        for (int zi = 0; zi < MAX_ZONES; zi++) {
                            if (world_is_mojave_zone((ZoneId)zi) && s->zone_world_form_ids[zi] == 0u) {
                                s->zone_world_form_ids[zi] = e.form_id;
                            }
                        }
                    } else if ((int)wz >= 0 && (int)wz < MAX_ZONES && s->zone_world_form_ids[wz] == 0u) {
                        s->zone_world_form_ids[wz] = e.form_id;
                    }
                }
            } else if (memcmp(e.rec_type, "QUST", 4) == 0 && en && en[0]) {
                    if (s->manifest.quest_title_count < MAX_LOADED_QUESTS) {
                        snprintf(s->manifest.quest_titles[s->manifest.quest_title_count++], 40, "%.39s", en);
                    }
                    int exists = 0;
                    for (int qi = 0; qi < s->quest_count; qi++) {
                        if (strcasecmp(s->quests[qi].title, en) == 0) {
                            s->quests[qi].form_id = e.form_id;
                            exists = 1;
                            break;
                        }
                    }
                    if (!exists && s->quest_count < MAX_LOADED_QUESTS) {
                        FnvQuestState *q = &s->quests[s->quest_count++];
                        memset(q, 0, sizeof(*q));
                        q->form_id = e.form_id;
                        snprintf(q->title, sizeof(q->title), "%.39s", en);
                        snprintf(q->objective, sizeof(q->objective), "Explore the Mojave Wasteland");
                        q->stage = 10;
                        q->total_stages = (uint16_t)(e.metric_a > 0 ? e.metric_a : 2);
                    }
                } else if (memcmp(e.rec_type, "WEAP", 4) == 0 && en && en[0] && e.metric_a > 0) {
                    engine_unlock_weapon(s, e.form_id, en, "9MM ROUNDS", e.metric_a, 18, 12, 34.0f, 0.28f, 8);
                }
            }
            quest_sync_active(s);
        }
        fclose(fi);
    }

    snprintf(path, sizeof(path), "%s/world_assets.pmap", data_dir);
    FILE *fm = fopen(path, "rb");
    if (fm) {
        FnvPspPmapHeader mh;
        if (fread(&mh, 1, sizeof(mh), fm) == sizeof(mh) &&
            mh.magic == FNVPSP_MAGIC_PMAP && mh.version == FNVPSP_FMT_VERSION) {
            s->manifest.pmap_count = mh.entry_count;
            /* Bulk-read full sorted world_assets.pmap in ONE fread() into 64MB PSP RAM (eliminates 4,000+ boot fopen stalls!) */
            uint32_t bulk_n = mh.entry_count > 131072u ? 131072u : mh.entry_count;
            if (bulk_n > 0u) {
                FnvPspAssetMapEntry *tbl = (FnvPspAssetMapEntry *)malloc((size_t)bulk_n * sizeof(FnvPspAssetMapEntry));
                if (tbl) {
                    uint32_t got = (uint32_t)fread(tbl, sizeof(FnvPspAssetMapEntry), bulk_n, fm);
                    if (got > 0u) {
                        s->pmap_table = tbl;
                        s->pmap_table_count = got;
                    } else {
                        free(tbl);
                    }
                }
            }
            uint32_t load_m = mh.entry_count > MAX_ASSET_MAP ? MAX_ASSET_MAP : mh.entry_count;
            s->asset_map_count = 0;
            for (uint32_t i = 0; i < load_m; i++) {
                FnvPspAssetMapEntry ent;
                if (s->pmap_table && i < s->pmap_table_count) {
                    ent = s->pmap_table[i];
                } else if (fread(&ent, 1, sizeof(ent), fm) != sizeof(ent)) {
                    break;
                }
                AssetMapEntryRam *dst = &s->asset_map[s->asset_map_count++];
                memset(dst, 0, sizeof(*dst));
                dst->form_id = ent.form_id;
                memcpy(dst->rec_type, ent.rec_type, 4);
                dst->stat_a = ent.stat_a;
                dst->txst_submesh_slot = ent.txst_submesh_slot;
                dst->armor_form_id = ent.armor_form_id;
                dst->weapon_form_id = ent.weapon_form_id;
                dst->race_form_id = ent.race_form_id;
                dst->voice_type_id = ent.voice_type_id;
                dst->flags = ent.flags;
                const char *nm = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, ent.name_str_id);
                const char *mp = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, ent.model_str_id);
                const char *tx = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, ent.txst_diffuse_str_id);
                const char *hd = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, ent.head_str_id);
                const char *hr = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, ent.hair_str_id);
                const char *ht = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, ent.hat_str_id);
                if (nm) snprintf(dst->name, sizeof(dst->name), "%.35s", nm);
                if (mp) snprintf(dst->model_path, sizeof(dst->model_path), "%.95s", mp);
                if (tx) snprintf(dst->txst_diffuse_path, sizeof(dst->txst_diffuse_path), "%.95s", tx);
                if (hd) snprintf(dst->head_path, sizeof(dst->head_path), "%.95s", hd);
                if (hr) snprintf(dst->hair_path, sizeof(dst->hair_path), "%.95s", hr);
                if (ht) snprintf(dst->hat_path, sizeof(dst->hat_path), "%.95s", ht);
            }
        }
        fclose(fm);
    }

    snprintf(path, sizeof(path), "%s/cell_refs.pref", data_dir);
    FILE *fr = fopen(path, "rb");
    if (fr) {
        FnvPspPrefHeader rh;
        if (fread(&rh, 1, sizeof(rh), fr) == sizeof(rh) &&
            rh.magic == FNVPSP_MAGIC_PREF && rh.version == FNVPSP_FMT_VERSION) {
            s->manifest.pref_ref_count = rh.ref_count;
            s->manifest.pref_door_count = rh.door_count;
            s->has_retail_cell_spans = (rh.span_count > 0u) ? 1 : 0;
            uint32_t load_n = rh.ref_count > MAX_CELL_REFS ? MAX_CELL_REFS : rh.ref_count;
            if (load_n > 0 && fseek(fr, (long)rh.refs_offset, SEEK_SET) == 0) {
                s->cell_ref_count = (int)fread(s->cell_refs, sizeof(FnvPspCellRef), load_n, fr);
            }
        }
        fclose(fr);
    }
    engine_gfx_draw_boot_frame("LOADING DIALOGUE & QUESTS...", 50);

    snprintf(path, sizeof(path), "%s/dialogue.pdlg", data_dir);
    dialogue_load_pdlg(s, path, str_blob, str_offsets, str_count, str_blob_sz);

    snprintf(path, sizeof(path), "%s/story_notes.pnot", data_dir);
    story_notes_load_pnot(s, path, str_blob, str_offsets, str_count, str_blob_sz);

    /* v0.21.0: Load ALL ~187 retail ESM XMRK Map Markers (`world_markers.pmrk`) into Pip-Boy MAP! */
    snprintf(path, sizeof(path), "%s/world_markers.pmrk", data_dir);
    FILE *fmk = fopen(path, "rb");
    if (fmk) {
        FnvPspPmrkHeader mh;
        if (fread(&mh, sizeof(mh), 1, fmk) == 1 &&
            mh.magic == FNVPSP_MAGIC_PMRK && mh.version == FNVPSP_FMT_VERSION) {
            s->retail_marker_count = mh.marker_count;
            uint32_t scan = mh.marker_count > 1024u ? 1024u : mh.marker_count;
            for (uint32_t i = 0; i < scan && s->travel_cell_count < MAX_FAST_CELLS; i++) {
                FnvPspMapMarker mk;
                if (fread(&mk, sizeof(mk), 1, fmk) != 1) break;
                const char *mn = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, mk.name_str_id);
                if (!mn || strlen(mn) < 3) continue;
                int dup = 0;
                for (int k = 0; k < s->travel_cell_count; k++) {
                    if (strcasecmp(s->travel_cells[k].name, mn) == 0) { dup = 1; break; }
                }
                if (dup) continue;
                FastTravelCell *tc = &s->travel_cells[s->travel_cell_count++];
                memset(tc, 0, sizeof(*tc));
                tc->form_id = mk.ref_form_id;
                tc->world_form_id = mk.world_form_id;
                snprintf(tc->name, sizeof(tc->name), "%.35s", mn);
                snprintf(tc->world_name, sizeof(tc->world_name), "Mojave Wasteland");
                tc->grid_x = mk.grid_x;
                tc->grid_y = mk.grid_y;
                tc->zone_id = ZONE_GOODSPRINGS;
                tc->on_mojave = 1;
                tc->is_retail_marker = 1;
                /* True Gamebryo metric world projection (1/70 m/unit) clamped to MOJAVE_WORLD_LIMIT */
                float wx = (fabsf(mk.pos[0]) > 1.0f || fabsf(mk.pos[1]) > 1.0f)
                           ? ( mk.pos[0] * FNV_GB_UNIT_SCALE)
                           : ((float)mk.grid_x * FNV_GB_CELL_M);
                float wz = (fabsf(mk.pos[0]) > 1.0f || fabsf(mk.pos[1]) > 1.0f)
                           ? (-mk.pos[1] * FNV_GB_UNIT_SCALE)
                           : (-(float)mk.grid_y * FNV_GB_CELL_M);
                if (wx < -MOJAVE_WORLD_LIMIT) wx = -MOJAVE_WORLD_LIMIT;
                if (wx >  MOJAVE_WORLD_LIMIT) wx =  MOJAVE_WORLD_LIMIT;
                if (wz < -MOJAVE_WORLD_LIMIT) wz = -MOJAVE_WORLD_LIMIT;
                if (wz >  MOJAVE_WORLD_LIMIT) wz =  MOJAVE_WORLD_LIMIT;
                tc->world_x = wx;
                tc->world_z = wz;
                int mx = 50, my = 50;
                world_pos_to_map_uv(wx, wz, &mx, &my);
                tc->map_x = (uint8_t)mx;
                tc->map_y = (uint8_t)my;
            }
        }
        fclose(fmk);
    }

    /* v0.22.0: Load retail ESM XTEL teleport doors (BOTH interior AND exterior return doors!) */
    snprintf(path, sizeof(path), "%s/world_doors.pdr", data_dir);
    FILE *fdr = fopen(path, "rb");
    if (fdr) {
        FnvPspPdrHeader dh;
        if (fread(&dh, sizeof(dh), 1, fdr) == 1 &&
            dh.magic == FNVPSP_MAGIC_PDR && dh.version == FNVPSP_FMT_VERSION) {
            s->retail_door_count = dh.door_count;
            s->retail_door_ram_count = 0;
            uint32_t scan = dh.door_count > 4096u ? 4096u : dh.door_count;
            for (uint32_t i = 0; i < scan && s->retail_door_ram_count < MAX_RETAIL_DOORS; i++) {
                FnvPspTeleportDoor dr;
                if (fread(&dr, sizeof(dr), 1, fdr) != 1) break;
                if (dr.dst_cell_form_id == 0u) continue;
                const char *dn = read_ptxt_string(str_blob, str_offsets, str_count, str_blob_sz, dr.dst_name_str_id);
                RetailDoorRam *rd = &s->retail_doors[s->retail_door_ram_count++];
                memset(rd, 0, sizeof(*rd));
                rd->src_ref_form_id = dr.src_ref_form_id;
                rd->src_cell_form_id = dr.src_cell_form_id;
                rd->dst_cell_form_id = dr.dst_cell_form_id;
                rd->dst_world_form_id = dr.dst_world_form_id;
                rd->src_pos[0] = dr.src_pos[0]; rd->src_pos[1] = dr.src_pos[1]; rd->src_pos[2] = dr.src_pos[2];
                rd->dst_pos[0] = dr.dst_pos[0]; rd->dst_pos[1] = dr.dst_pos[1]; rd->dst_pos[2] = dr.dst_pos[2];
                rd->dst_yaw = dr.dst_yaw;
                rd->dst_is_interior = dr.dst_is_interior ? 1u : 0u;
                snprintf(rd->dst_name, sizeof(rd->dst_name), "%.35s",
                         (dn && dn[0]) ? dn : (rd->dst_is_interior ? "Mojave Interior" : "Mojave Wasteland"));
            }
        }
        fclose(fdr);
    }

    /* Load optional retail ESM LAND heightmap archive (mojave_land.plnd — Base + all 5 DLCs up to 16384 cells!) */
    snprintf(path, sizeof(path), "%s/mojave_land.plnd", data_dir);
    FILE *flnd = fopen(path, "rb");
    if (flnd) {
        FnvPspPlndHeader lh;
        if (fread(&lh, 1, sizeof(lh), flnd) == sizeof(lh) &&
            lh.magic == FNVPSP_MAGIC_PLND && lh.version == FNVPSP_FMT_VERSION &&
            lh.cell_count > 0 && lh.cell_count <= 16384u) {
            s->land_cells = (FnvPspLandCell *)malloc((size_t)lh.cell_count * sizeof(FnvPspLandCell));
            if (s->land_cells) {
                s->land_cell_count = (uint32_t)fread(s->land_cells, sizeof(FnvPspLandCell), lh.cell_count, flnd);
            }
        }
        fclose(flnd);
    }

    /* Preload verified character, head & world .pmdl meshes + VRAM textures ONCE at boot (ZERO mid-walk I/O!) */
    engine_gfx_draw_boot_frame("PRELOADING 3D MODELS...", 66);
    assets_load_pmdl_cached(s, "meshes/architecture/goodsprings_saloon.pmdl");
    assets_preload_core_models(s);
    assets_bind_character_models(s);
    assets_bind_world_models(s);

    /* Upgrade starting flagship Doc Mitchell's House to authentic retail cell_refs.pref kit if present! */
    engine_gfx_draw_boot_frame("PREPARING GOODSPRINGS...", 82);
    if (s->has_retail_cell_spans && s->in_interior &&
        s->current_interior == INT_DOC_MITCHELL && !s->retail_interior_loaded) {
        build_interior_room(s, INT_DOC_MITCHELL, "Doc Mitchell's House");
    }

    /* Load all available baked .kf/.panm state clips (walk, idle, attack, crouch)! */
    engine_gfx_draw_boot_frame("LOADING ANIMATIONS...", 92);
    anim_load_state_clips(s, data_dir);

    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
    s->has_save_slot = save_slot_exists(s->save_path);
    assets_set_boot_ptxt_cache(NULL, NULL, 0u, 0u);
    free(str_offsets);
    free(str_blob);
    return s->manifest.loaded_from_disk ? 0 : 1;
}

void engine_free_assets(EngineState *s) {
    assets_close_disk_handles();
    free(s->pmap_table);
    s->pmap_table = NULL;
    s->pmap_table_count = 0u;
    for (int i = 0; i < MAX_LOADED_MODELS; i++) {
        free(s->models[i].verts);
        free(s->models[i].rest_verts);
        free(s->models[i].flat_verts);
        free(s->models[i].skin_weights);
        free(s->models[i].hw_skin_verts);
        free(s->models[i].indices);
        s->models[i].verts = NULL;
        s->models[i].rest_verts = NULL;
        s->models[i].flat_verts = NULL;
        s->models[i].flat_vert_count = 0;
        s->models[i].skin_weights = NULL;
        s->models[i].hw_skin_verts = NULL;
        s->models[i].indices = NULL;
        s->models[i].loaded = 0;
    }
    free(s->ground_tex_data);
    s->ground_tex_data = NULL;
    free(s->land_cells);
    s->land_cells = NULL;
    s->land_cell_count = 0;
    anim_free_clip(&s->walk_clip);
    anim_free_clip(&s->idle_clip);
    anim_free_clip(&s->attack_clip);
    anim_free_clip(&s->crouch_clip);
}

static void start_reload(EngineState *s) {
    if (s->reload_timer > 0.0f) return;
    if (s->weapon.weapon_class == FNV_WCLASS_MELEE || s->weapon.weapon_class == FNV_WCLASS_UNARMED ||
        s->weapon.weapon_class == FNV_WCLASS_EXPLOSIVE) {
        return;
    }
    int eff_clip = fnv_calc_weapon_eff_clip(&s->weapon);
    if (s->player_ammo >= eff_clip) {
        engine_cycle_ammo_subtype(s);
        return;
    }
    if (fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name) <= 0) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "OUT OF %s!", s->weapon.ammo_name);
        s->vats.banner_timer = 1.0f;
        return;
    }
    float dur = fnv_has_perk(&s->player_stats, FNV_PERK_RAPID_RELOAD) ? 0.62f : 0.85f;
    s->reload_timer = dur;
    audio_play_sfx(SFX_RELOAD);
}

static void fire_hipfire_shot(EngineState *s) {
    if (s->reload_timer > 0.0f) return;

    /* Thrown Explosives (Frag Grenade / Dynamite): parabolic arc + AoE blast! */
    if (s->weapon.weapon_class == FNV_WCLASS_EXPLOSIVE) {
        if (engine_launch_grenade(s)) {
            s->player_ammo = fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name);
        }
        return;
    }

    /* Melee / Unarmed close-quarters strike! */
    if (s->weapon.weapon_class == FNV_WCLASS_MELEE || s->weapon.weapon_class == FNV_WCLASS_UNARMED) {
        s->fire_cooldown = fnv_calc_weapon_eff_interval(&s->weapon, &s->player_stats);
        s->player_recoil = 1.0f;
        audio_play_sfx(SFX_UI_TICK);
        float fwd_x = sinf(s->cam_yaw), fwd_z = -cosf(s->cam_yaw);
        int hit_i = -1;
        float best_d = 3.4f;
        for (int i = 0; i < s->enemy_count; i++) {
            ActorEntity *e = &s->enemies[i];
            if (!e->active || e->dying || e->stats.hp <= 0) continue;
            float dx = e->pos.x - s->player_pos.x, dz = e->pos.z - s->player_pos.z;
            float d = sqrtf(dx * dx + dz * dz);
            if (d < best_d && (d < 1.0f || (dx * fwd_x + dz * fwd_z) / d > 0.35f)) {
                best_d = d; hit_i = i;
            }
        }
        if (hit_i >= 0) {
            ActorEntity *e = &s->enemies[hit_i];
            int is_sneak = (s->player_crouching && s->stealth_state == 0) ? 1 : 0;
            int raw = fnv_calc_weapon_eff_damage(&s->weapon, &s->player_stats);
            if (is_sneak) raw *= 2;
            int dmg = fnv_calc_damage_after_dt_dr(raw, &e->stats, FNV_PART_TORSO, is_sneak);
            e->stats.hp -= dmg;
            e->hit_flash_timer = 0.20f;
            e->stagger_timer = 0.45f;
            e->is_hostile = 1;
            s->hit_marker_timer = 0.18f;
            audio_play_sfx(SFX_HIT);
            if (e->stats.hp <= 0) {
                e->stats.hp = 0; e->dying = 1; e->death_timer = 0.0f;
                s->score_kills++;
                world_mem_mark_dead(s, e->persist_key, e->name);
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "%s SLAIN +75XP", e->name);
                s->vats.banner_timer = 1.2f;
                quest_on_named_kill(s, e->name);
            } else if (is_sneak) {
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "SNEAK MELEE CRIT! -%d HP", dmg);
                s->vats.banner_timer = 1.1f;
            }
        }
        return;
    }

    if (s->player_ammo <= 0) { start_reload(s); return; }
    s->player_ammo--;
    s->fire_cooldown = fnv_calc_weapon_eff_interval(&s->weapon, &s->player_stats);
    s->player_recoil = 1.0f;
    s->muzzle_flash_timer = 0.08f;
    float wear = fnv_has_trait(&s->player_stats, FNV_TRAIT_BUILT_TO_DESTROY) ? 0.52f : 0.45f;
    if (companion_has_perk(s, COMP_RAUL)) wear *= 0.50f; /* Raul Tejada Regular Maintenance! */
    if (s->weapon.condition > 2.0f) {
        s->weapon.condition -= wear;
        s->weapons[s->active_weapon_idx].condition = s->weapon.condition;
    }
    audio_play_sfx(SFX_GUNSHOT);

    Vec3 muzzle = { s->player_pos.x, s->player_pos.y + 1.25f, s->player_pos.z };
    Vec3 dir = { sinf(s->cam_yaw), -sinf(s->cam_pitch) * 0.5f, -cosf(s->cam_yaw) };

    int hit_idx = -1;
    float best_t = fnv_calc_weapon_eff_range(&s->weapon);
    float assist_cos = 0.992f - ((float)s->cfg.aim_assist * 0.00045f);
    if (fnv_has_crippled_arm(&s->player_stats)) assist_cos += 0.008f;

    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying || !e->is_hostile || e->stats.hp <= 0) continue;
        float vx = e->pos.x - muzzle.x, vz = e->pos.z - muzzle.z;
        float dist = sqrtf(vx * vx + vz * vz);
        if (dist < 0.5f || dist > best_t) continue;
        if ((vx * dir.x + vz * dir.z) / dist >= assist_cos) {
            Vec3 chest = { e->pos.x, e->pos.y + 1.15f, e->pos.z };
            if (physics_has_los(muzzle, chest, s->props, s->prop_count)) {
                best_t = dist;
                hit_idx = i;
            }
        }
    }

    Vec3 end = { muzzle.x + dir.x * best_t, muzzle.y + dir.y * best_t, muzzle.z + dir.z * best_t };
    if (hit_idx >= 0) {
        ActorEntity *e = &s->enemies[hit_idx];
        int is_sneak_crit = (s->player_crouching && s->stealth_state == 0) ? 1 : 0;
        uint8_t sk = s->player_stats.guns_skill;
        int is_energy = (s->weapon.weapon_class == FNV_WCLASS_ENERGY ||
                         fnv_str_contains_ci(s->weapon.name, "LASER") ||
                         fnv_str_contains_ci(s->weapon.name, "PLASMA")) ? 1 : 0;
        if (is_energy) sk = s->player_stats.energy_skill;
        RsCombatInput ci;
        memset(&ci, 0, sizeof(ci));
        ci.weapon_base_dmg = (float)s->weapon.base_damage *
                             ((s->weapon.mod_mask & FNV_WMOD_BARREL) ? 1.20f : 1.0f) *
                             chem_damage_multiplier(s);
        ci.weapon_cnd = s->weapon.condition;
        ci.attacker_skill = sk;
        int crit_luck = fnv_calc_crit_chance(&s->player_stats, &s->weapon) +
                        (companion_has_perk(s, COMP_BOONE) ? 5 : 0) +
                        (companion_has_perk(s, COMP_LILY) ? 4 : 0);
        ci.attacker_luck = (uint8_t)(crit_luck > 95 ? 95 : crit_luck);
        ci.ammo_subtype = s->ammo_subtype;
        ci.body_part = (uint8_t)FNV_PART_TORSO;
        ci.is_sneak_crit = (uint8_t)is_sneak_crit;
        ci.is_vats = 0;
        ci.has_better_crits = (fnv_has_perk(&s->player_stats, FNV_PERK_BETTER_CRITICALS) ||
                               fnv_has_perk(&s->player_stats, FNV_PERK_CONFIRMED)) ? 1 : 0;
        ci.has_bloody_mess = fnv_has_perk(&s->player_stats, FNV_PERK_BLOODY_MESS) ? 1 : 0;
        ci.target_dt = (float)fnv_calc_effective_dt(&e->stats);
        if (fnv_has_perk(&s->player_stats, FNV_PERK_SHOTGUN_SURGEON) &&
            fnv_str_contains_ci(s->weapon.name, "SHOTGUN")) {
            ci.target_dt = (ci.target_dt > 10.0f) ? (ci.target_dt - 10.0f) : 0.0f;
        }
        ci.target_dr = e->stats.dr;
        ci.crit_roll_0_99 = (uint8_t)((s->frame_count * 37 + hit_idx * 13) % 100);
        RsCombatResult cr;
        fnv_rs_calc_combat_damage(&ci, &cr);
        int dmg = cr.final_damage;
        if (world_actor_is_robot(e) && fnv_has_perk(&s->player_stats, FNV_PERK_ROBOTICS_EXPERT)) {
            dmg = (dmg * 125 + 50) / 100;
        }
        if (e->stats.limb_cnd[FNV_PART_HEAD] == 0) dmg = (dmg * 135 + 50) / 100;
        fnv_apply_limb_damage(&e->stats, FNV_PART_TORSO, dmg / 2);
        if (cr.armor_blocked) s->armor_blocked_timer = 0.85f;
        e->stats.hp -= dmg;
        e->hit_flash_timer = 0.14f;
        e->stagger_timer = 0.25f;
        s->hit_marker_timer = 0.16f;
        audio_play_sfx(SFX_HIT);
        end.x = e->pos.x; end.y = e->pos.y + 1.15f; end.z = e->pos.z;
        if (is_sneak_crit && e->stats.hp > 0) {
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "SNEAK ATTACK CRITICAL! -%d HP", dmg);
            s->vats.banner_timer = 1.1f;
        }
        if (e->stats.hp <= 0) {
            e->stats.hp = 0;
            e->dying = 1;
            e->death_timer = 0.0f;
            s->score_kills++;
            if (is_energy && fnv_has_perk(&s->player_stats, FNV_PERK_MELTDOWN)) {
                s->blast_flash_timer = 0.22f;
                s->blast_flash_pos = e->pos;
                for (int oi = 0; oi < s->enemy_count; oi++) {
                    ActorEntity *oe = &s->enemies[oi];
                    if (oi == hit_idx || !oe->active || oe->dying || oe->stats.hp <= 0) continue;
                    if (engine_dist3(e->pos, oe->pos) <= 3.5f) {
                        oe->stats.hp -= 35;
                        oe->hit_flash_timer = 0.20f;
                        if (oe->stats.hp <= 0) { oe->stats.hp = 0; oe->dying = 1; oe->death_timer = 0.0f; }
                    }
                }
            }
            world_mem_mark_dead(s, e->persist_key, e->name);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "%s ELIMINATED +75XP", e->name);
            s->vats.banner_timer = 1.2f;
            quest_on_named_kill(s, e->name);
        }
    }

    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!s->tracers[i].active) {
            s->tracers[i].active = 1;
            s->tracers[i].a = muzzle;
            s->tracers[i].b = end;
            s->tracers[i].ttl = 0.11f;
            s->tracers[i].is_crit = 0;
            s->tracers[i].from_enemy = 0;
            break;
        }
    }
}

static void enemy_fire_at_player(EngineState *s, ActorEntity *e) {
    Vec3 from = { e->pos.x, e->pos.y + 1.25f, e->pos.z };
    Vec3 to = { s->player_pos.x, s->player_pos.y + 1.15f, s->player_pos.z };
    if (!physics_has_los(from, to, s->props, s->prop_count)) return;

    audio_play_sfx(SFX_GUNSHOT);
    /* Higher difficulty & enemy level make Mojave gunfights genuinely tactical & dangerous! */
    int hit_mod = (s->player_stats.difficulty >= 1) ? 2 : 3;
    if (fnv_has_crippled_arm(&e->stats)) hit_mod *= 2; /* Crippled enemy arm halves weapon accuracy! */
    int hit = (((s->frame_count + e->stats.level) % hit_mod) == 0);
    if (!hit) { to.x += 0.75f; to.y += 0.22f; }
    else {
        FnvBodyPart part = (FnvBodyPart)((s->frame_count / 3) % FNV_PART_COUNT);
        rpg_damage_player(s, 11 + e->stats.level * 3, part);
    }

    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!s->tracers[i].active) {
            s->tracers[i].active = 1;
            s->tracers[i].a = from;
            s->tracers[i].b = to;
            s->tracers[i].ttl = 0.14f;
            s->tracers[i].is_crit = 0;
            s->tracers[i].from_enemy = 1;
            break;
        }
    }
}

/*
 * v0.23.0 True Light/Noise Stealth Evaluator:
 * Factors solar hour, active nearby retail ESM LIGH illumination, Pip-Boy flashlight,
 * movement noise (zeroed by Silent Running), silencer barrel mod, Sneak skill,
 * Stealth Boy cloak (+75), and hostile distance + facing cone!
 */
int world_eval_stealth_state(const EngineState *s, float move_mag) {
    if (!s) return 0;
    float light_score = 0.0f;
    if (s->in_interior) {
        light_score = 22.0f;
    } else if (s->game_hour >= 8.0f && s->game_hour <= 18.0f) {
        light_score = 44.0f;
    } else if ((s->game_hour >= 6.0f && s->game_hour < 8.0f) ||
               (s->game_hour > 18.0f && s->game_hour <= 20.5f)) {
        light_score = 22.0f;
    } else {
        light_score = 4.0f; /* Night darkness */
    }

    int nl = s->cell_light_count;
    if (nl > MAX_CELL_LIGHTS) nl = MAX_CELL_LIGHTS;
    for (int i = 0; i < nl; i++) {
        const FnvPspPointLight *pl = &s->cell_lights[i];
        if ((pl->flags & FNVPSP_LIGHT_NEGATIVE) != 0u || pl->radius_m < 1.0f) continue;
        float dx = pl->pos[0] - s->player_pos.x;
        float dy = pl->pos[1] - (s->player_pos.y + 1.0f);
        float dz = pl->pos[2] - s->player_pos.z;
        float d = fnv_vfpu_sqrtf(dx * dx + dy * dy + dz * dz);
        if (d < pl->radius_m) {
            float fade = (pl->fade_q8 > 0u) ? ((float)pl->fade_q8 / 256.0f) : 1.0f;
            light_score += (1.0f - d / pl->radius_m) * fade * 55.0f;
        }
    }
    if (s->flashlight_on) light_score += 42.0f;

    float noise_score = 0.0f;
    if (move_mag > 0.05f) {
        if (s->player_crouching) {
            noise_score += fnv_has_perk(&s->player_stats, FNV_PERK_SILENT_RUNNING) ? 0.0f : (move_mag * 16.0f);
        } else {
            noise_score += move_mag * 36.0f;
        }
    }
    if (s->muzzle_flash_timer > 0.0f && (s->weapon.mod_mask & FNV_WMOD_BARREL) == 0u) {
        noise_score += 32.0f;
    }

    float conceal = s->player_crouching
        ? (22.0f + (float)s->player_stats.sneak_skill * 0.58f)
        : ((float)s->player_stats.sneak_skill * 0.15f);
    int cloak = chem_is_active(s, CHEM_STEALTH_BOY);
    if (cloak) conceal += 75.0f;

    int best_state = 0;
    for (int i = 0; i < s->enemy_count; i++) {
        const ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying || !e->is_hostile || e->stats.hp <= 0) continue;
        float dx = s->player_pos.x - e->pos.x;
        float dz = s->player_pos.z - e->pos.z;
        float d = fnv_vfpu_sqrtf(dx * dx + dz * dz);
        if (d > 34.0f) continue;

        float facing_mod = 0.0f;
        if (d > 0.1f) {
            float es = 0.0f, ec = 1.0f;
            fnv_vfpu_sincosf(e->yaw, &es, &ec);
            float dot = (es * dx + (-ec) * dz) / d;
            if (dot > 0.25f) facing_mod = 16.0f;
            else if (dot < -0.25f) facing_mod = -14.0f;
        }

        float detect = light_score + noise_score + facing_mod + (26.0f - d) * 2.1f - conceal;
        if ((d < 2.8f && !cloak) || detect >= 48.0f) {
            return 2; /* DANGER */
        }
        if (detect >= 16.0f && best_state < 1) {
            best_state = 1; /* CAUTION */
        }
    }
    return best_state;
}

void engine_step_simulation(EngineState *s, const InputState *in, float dt) {
    if (dt > 0.1f) dt = 0.1f;

    if (s->rep_toast_timer > 0.0f) s->rep_toast_timer -= dt;
    if (s->player_hurt_flash > 0.0f) s->player_hurt_flash -= dt;
    if (s->autosave_toast_timer > 0.0f) s->autosave_toast_timer -= dt;

    if (s->mode == MODE_TITLE) {
        audio_set_music_context(MUS_CTX_TITLE);
        s->time_sec += dt;
        s->cam_yaw = sinf(s->time_sec * 0.22f) * 0.35f;
        int opt_count = s->has_save_slot ? 2 : 1;
        if (opt_count > 1) {
            if (in->part_next) { s->title_cursor = (s->title_cursor + 1) % opt_count; audio_play_sfx(SFX_UI_TICK); }
            if (in->part_prev) { s->title_cursor = (s->title_cursor + opt_count - 1) % opt_count; audio_play_sfx(SFX_UI_TICK); }
        }
        if (in->pause_pressed || in->fire_pressed || in->interact_pressed) {
            audio_play_sfx(SFX_UI_TICK);
            if (s->has_save_slot && s->title_cursor == 0) {
                if (save_load_latest(s) != 0) {
                    s->mode = MODE_INTRO; s->intro_timer = 0.0f; s->intro_shot_fired = 0;
                    if (media_open_cutscene(s, "fnvintro") != 0) media_open_cutscene(s, "falloutintro");
                }
            } else {
                s->mode = MODE_INTRO;
                s->intro_timer = 0.0f;
                s->intro_shot_fired = 0;
                if (media_open_cutscene(s, "fnvintro") != 0) media_open_cutscene(s, "falloutintro");
            }
        }
        goto update_camera;
    }

    if (s->mode == MODE_INTRO) {
        s->intro_timer += dt;
        if (s->intro_timer >= 19.6f && !s->intro_shot_fired) {
            s->intro_shot_fired = 1;
            audio_play_sfx(SFX_GUNSHOT);
        }
        if (s->intro_timer >= 21.5f || in->pause_pressed || in->fire_pressed || in->interact_pressed) {
            media_stop_intro();
            s->mode = MODE_PLAY;
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "DOC MITCHELL: WHOA, EASY THERE...");
            s->vats.banner_timer = 2.4f;
        }
        return;
    }

    if (s->ending_ui.active)  { audio_set_music_context(MUS_CTX_ENDING); ending_update(s, in); return; }
    if (s->chargen.active)    { chargen_update(s, in);      goto update_camera; }
    if (s->lockpick.active)   { lockpick_update(s, in, dt); goto update_camera; }
    if (s->hack.active)       { hack_update(s, in);         goto update_camera; }
    if (s->craft.active)      { craft_update(s, in);        goto update_camera; }
    if (s->pickpocket.active) { pickpocket_update(s, in);   goto update_camera; }
    if (s->wait_ui.active)    { wait_update(s, in);         goto update_camera; }
    if (s->comp_wheel.active) { companion_wheel_update(s, in); goto update_camera; }
    if (s->casino.active)     { casino_update(s, in);       goto update_camera; }
    if (s->levelup.active)    { rpg_levelup_update(s, in);  goto update_camera; }
    if (s->barter.active)     { rpg_barter_update(s, in);   goto update_camera; }
    if (s->dialogue.active)   { dialogue_update(s, in, dt); goto update_camera; }

    if (in->pause_pressed) {
        s->paused = !s->paused;
        s->pause_cursor = 0;
        s->pause_submode = 0;
        if (s->paused) save_refresh_metas(s);
        audio_play_sfx(SFX_UI_TICK);
        return;
    }
    if (s->paused) {
        if (s->pause_submode == 1 || s->pause_submode == 2) {
            /* 4-Slot Save / Load Picker (Slot 0=AutoSave, 1..3=Manual Slots) */
            if (in->part_next) { s->save_slot_cursor = (s->save_slot_cursor + 1) % SAVE_SLOT_COUNT; audio_play_sfx(SFX_UI_TICK); }
            if (in->part_prev) { s->save_slot_cursor = (s->save_slot_cursor + SAVE_SLOT_COUNT - 1) % SAVE_SLOT_COUNT; audio_play_sfx(SFX_UI_TICK); }
            if (in->vats_pressed || in->pipboy_pressed) { s->pause_submode = 0; audio_play_sfx(SFX_UI_TICK); return; }
            if (in->fire_pressed || in->interact_pressed) {
                if (s->pause_submode == 1) {
                    int target = (s->save_slot_cursor == 0) ? 1 : s->save_slot_cursor;
                    if (save_write_index(s, target) == 0) {
                        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "SAVED TO SLOT %d!", target);
                    } else {
                        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "SAVE FAILED");
                    }
                    s->vats.banner_timer = 1.5f;
                    s->pause_submode = 0;
                    s->paused = 0;
                } else {
                    if (save_read_index(s, s->save_slot_cursor) != 0) {
                        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "SLOT IS EMPTY");
                        s->vats.banner_timer = 1.1f;
                    }
                }
            }
            return;
        }

        if (in->part_next) { s->pause_cursor = (s->pause_cursor + 1) % 15; audio_play_sfx(SFX_UI_TICK); }
        if (in->part_prev) { s->pause_cursor = (s->pause_cursor + 14) % 15; audio_play_sfx(SFX_UI_TICK); }
        if (in->fire_pressed || in->interact_pressed) {
            if (s->pause_cursor == 0) {
                s->paused = 0;
            } else if (s->pause_cursor == 1) {
                s->paused = 0;
                wait_open(s);
            } else if (s->pause_cursor == 2) {
                s->flashlight_on = !s->flashlight_on;
                audio_play_sfx(SFX_UI_TICK);
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "PIP-BOY LIGHT: %s",
                         s->flashlight_on ? "ON" : "OFF");
                s->vats.banner_timer = 1.2f;
            } else if (s->pause_cursor == 3) {
                s->paused = 0;
                companion_wheel_open_active(s);
            } else if (s->pause_cursor == 4) {
                save_refresh_metas(s);
                s->pause_submode = 1;
                s->save_slot_cursor = 1;
            } else if (s->pause_cursor == 5) {
                save_refresh_metas(s);
                s->pause_submode = 2;
                s->save_slot_cursor = 0;
            } else if (s->pause_cursor == 6) {
                s->gfx_preset = (uint8_t)((s->gfx_preset + 1) % 4);
                cfg_save_runtime(s);
                audio_play_sfx(SFX_UI_TICK);
            } else if (s->pause_cursor == 7) {
                s->cfg_detail_dist = (uint8_t)((s->cfg_detail_dist + 1) % 3);
                cfg_save_runtime(s);
                audio_play_sfx(SFX_UI_TICK);
            } else if (s->pause_cursor == 8) {
                s->cfg_fov = (s->cfg_fov < 60.0f) ? 62.0f : ((s->cfg_fov < 68.0f) ? 70.0f : ((s->cfg_fov < 76.0f) ? 78.0f : 56.0f));
                cfg_save_runtime(s);
                audio_play_sfx(SFX_UI_TICK);
            } else if (s->pause_cursor == 9) {
                world_cycle_weather(s);
            } else if (s->pause_cursor == 10) {
                s->perf_monitor = (uint8_t)(1 - s->perf_monitor);
                cfg_save_runtime(s);
                audio_play_sfx(SFX_UI_TICK);
            } else if (s->pause_cursor == 11) {
                s->cfg_clock_222 = (uint8_t)(1 - s->cfg_clock_222);
                engine_apply_cpu_clock(s->cfg_clock_222);
                cfg_save_runtime(s);
                audio_play_sfx(SFX_UI_TICK);
            } else if (s->pause_cursor == 12) {
                s->player_stats.difficulty = (uint8_t)((s->player_stats.difficulty + 1) % 3);
                cfg_save_runtime(s);
                audio_play_sfx(SFX_UI_TICK);
            } else if (s->pause_cursor == 13) {
                s->player_stats.hardcore = (uint8_t)(1 - s->player_stats.hardcore);
                cfg_save_runtime(s);
                audio_play_sfx(SFX_UI_TICK);
            } else {
                save_autosave(s);
                cfg_save_runtime(s);
                s->paused = 0;
                s->mode = MODE_TITLE;
            }
        }
        return;
    }

    if (in->perf_toggle_pressed) {
        s->perf_monitor = (uint8_t)(1 - s->perf_monitor);
        audio_play_sfx(SFX_UI_TICK);
    }

    if (in->pipboy_pressed && !s->vats.active) {
        if (!s->pipboy_open && (s->player_stats.pending_skill_pts > 0 || s->player_stats.pending_perk_picks > 0)) {
            rpg_open_levelup(s);
            return;
        }
        s->pipboy_open = !s->pipboy_open;
        s->pipboy_cursor = 0;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (s->pipboy_open) {
        if (in->target_next) { s->pipboy_tab = (s->pipboy_tab + 1) % 5; s->pipboy_cursor = 0; audio_play_sfx(SFX_UI_TICK); }
        if (in->target_prev) { s->pipboy_tab = (s->pipboy_tab + 4) % 5; s->pipboy_cursor = 0; audio_play_sfx(SFX_UI_TICK); }
        if (s->pipboy_tab == 0) {
            if (in->part_next) { s->pipboy_subtab = (s->pipboy_subtab + 1) % 3; audio_play_sfx(SFX_UI_TICK); }
            if (in->part_prev) { s->pipboy_subtab = (s->pipboy_subtab + 2) % 3; audio_play_sfx(SFX_UI_TICK); }
            if (in->stimpak_pressed) engine_use_stimpak(s);
            if (in->reload_pressed) engine_use_doctors_bag(s);
            if (in->vats_pressed) {
                s->flashlight_on = !s->flashlight_on;
                audio_play_sfx(SFX_UI_TICK);
            }
            if (in->interact_pressed || in->fire_pressed) {
                s->pipboy_open = 0;
                wait_open(s);
            }
            if (in->swap_weapon_pressed) { s->pipboy_open = 0; companion_wheel_open_active(s); }
        } else if (s->pipboy_tab == 1) {
            if (in->stimpak_pressed) engine_use_stimpak(s);
            if (in->part_next && s->inventory.count > 0) {
                s->pipboy_cursor = (s->pipboy_cursor + 1) % s->inventory.count;
                audio_play_sfx(SFX_UI_TICK);
            }
            if (in->part_prev && s->inventory.count > 0) {
                s->pipboy_cursor = (s->pipboy_cursor + s->inventory.count - 1) % s->inventory.count;
                audio_play_sfx(SFX_UI_TICK);
            }
            if (in->swap_weapon_pressed) engine_attach_next_weapon_mod(s);
            if (in->vats_pressed) engine_cycle_armor(s);
            if (in->crouch_toggled) engine_cycle_helm(s);
            if (in->reload_pressed) engine_repair_active_weapon(s);
            if (in->interact_pressed || in->fire_pressed) {
                if (!rpg_use_or_equip_inventory_item(s, s->pipboy_cursor)) {
                    engine_consume_food_water(s);
                }
            }
        } else if (s->pipboy_tab == 2) {
            if (in->vats_pressed || in->swap_weapon_pressed) {
                s->pipboy_data_subtab = 1 - s->pipboy_data_subtab;
                s->pipboy_cursor = 0;
                audio_play_sfx(SFX_UI_TICK);
            } else if (s->pipboy_data_subtab == 0) {
                if (in->part_next && s->quest_count > 0) { s->pipboy_cursor = (s->pipboy_cursor + 1) % s->quest_count; audio_play_sfx(SFX_UI_TICK); }
                if (in->part_prev && s->quest_count > 0) { s->pipboy_cursor = (s->pipboy_cursor + s->quest_count - 1) % s->quest_count; audio_play_sfx(SFX_UI_TICK); }
                if ((in->interact_pressed || in->fire_pressed) && s->pipboy_cursor < s->quest_count) {
                    s->active_quest_idx = s->pipboy_cursor;
                    quest_sync_active(s);
                    audio_play_sfx(SFX_UI_TICK);
                }
            } else {
                if (in->part_next && s->story_note_count > 0) { s->pipboy_cursor = (s->pipboy_cursor + 1) % s->story_note_count; audio_play_sfx(SFX_UI_TICK); }
                if (in->part_prev && s->story_note_count > 0) { s->pipboy_cursor = (s->pipboy_cursor + s->story_note_count - 1) % s->story_note_count; audio_play_sfx(SFX_UI_TICK); }
            }
        } else if (s->pipboy_tab == 3) {
            if (in->part_next && s->travel_cell_count > 0) { s->pipboy_cursor = (s->pipboy_cursor + 1) % s->travel_cell_count; audio_play_sfx(SFX_UI_TICK); }
            if (in->part_prev && s->travel_cell_count > 0) { s->pipboy_cursor = (s->pipboy_cursor + s->travel_cell_count - 1) % s->travel_cell_count; audio_play_sfx(SFX_UI_TICK); }
            if (in->interact_pressed || in->fire_pressed) {
                if (!engine_can_fast_travel(s)) {
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                             "OVERENCUMBERED (NEED LONG HAUL PERK)");
                    s->vats.banner_timer = 1.6f;
                } else {
                    engine_travel_to_cell(s, s->pipboy_cursor);
                }
            }
        } else if (s->pipboy_tab == 4) {
            if (in->part_next || in->fire_pressed || in->interact_pressed) {
                s->radio_station = (s->radio_station + 1) % 6;
                audio_set_radio_station(s->radio_station, s->data_dir);
                audio_play_sfx(SFX_UI_TICK);
            } else if (in->part_prev) {
                s->radio_station = (s->radio_station + 5) % 6;
                audio_set_radio_station(s->radio_station, s->data_dir);
                audio_play_sfx(SFX_UI_TICK);
            } else if (in->swap_weapon_pressed) {
                audio_skip_track();
                audio_play_sfx(SFX_UI_TICK);
            }
        }
        return;
    }

    /* v0.20.0 Dynamic Base + 4 Story DLC Music Score Switching (Combat / Interior / DLC / Mojave) */
    {
        MusicContext mctx = MUS_CTX_MOJAVE;
        int in_combat = 0;
        for (int ei = 0; ei < s->enemy_count; ei++) {
            const ActorEntity *en = &s->enemies[ei];
            if (en->active && en->stats.hp > 0 && en->is_hostile) {
                float dx = en->pos.x - s->player_pos.x;
                float dz = en->pos.z - s->player_pos.z;
                if (dx * dx + dz * dz < 22.0f * 22.0f) { in_combat = 1; break; }
            }
        }
        if (in_combat) {
            mctx = MUS_CTX_COMBAT;
        } else if (s->in_interior) {
            mctx = MUS_CTX_INTERIOR;
        } else if (s->current_zone == ZONE_SIERRA_MADRE) {
            mctx = MUS_CTX_DEAD_MONEY;
        } else if (s->current_zone == ZONE_ZION) {
            mctx = MUS_CTX_HONEST_HEARTS;
        } else if (s->current_zone == ZONE_BIG_MT) {
            mctx = MUS_CTX_OWB;
        } else if (s->current_zone == ZONE_DIVIDE) {
            mctx = MUS_CTX_LONESOME_ROAD;
        }
        audio_set_music_context(mctx);
    }

    s->time_sec += dt;
    s->playtime_sec += dt;
    /* Retail Fallout: New Vegas 24-hour Day/Night Cycle (TimeScale = 30: 1 real min = 30 Mojave mins) */
    s->game_hour += dt * (30.0f / 3600.0f);
    while (s->game_hour >= 24.0f) {
        s->game_hour -= 24.0f;
        s->game_day++;
    }

    /* Hardcore Mode H2O Dehydration, FOD Starvation, SLP Sleep Deprivation & Stimpak HoT */
    if (s->stimpak_hot_rem > 0.0f) {
        float heal_step = dt * 14.0f;
        if (heal_step > s->stimpak_hot_rem) heal_step = s->stimpak_hot_rem;
        s->stimpak_hot_rem -= heal_step;
        s->stimpak_hot_acc += heal_step;
        if (s->stimpak_hot_acc >= 1.0f) {
            int add = (int)s->stimpak_hot_acc;
            s->stimpak_hot_acc -= (float)add;
            s->player_stats.hp += add;
            if (s->player_stats.hp > s->player_stats.hp_max) s->player_stats.hp = s->player_stats.hp_max;
        }
    }
    if (s->player_stats.hardcore) {
        s->hardcore_tick_acc += dt;
        if (s->hardcore_tick_acc >= 2.0f) {
            s->hardcore_tick_acc -= 2.0f;
            if (s->player_stats.dehydration < 1000) s->player_stats.dehydration += 6;
            if (s->player_stats.starvation < 1000)  s->player_stats.starvation += 4;
            if (s->sleep_deprivation < 1000)        s->sleep_deprivation += 3;
            if (s->player_stats.dehydration >= 850 || s->player_stats.starvation >= 850 ||
                s->sleep_deprivation >= 900) {
                if (s->player_stats.hp > 10) s->player_stats.hp -= 2;
            }
        }
    }
    world_update_weather_and_hazards(s, dt);
    world_update_swimming(s, dt);

    /* Monocyte Breeder Implant & Rad Child Perk Passive HP Regeneration (v0.21.0) */
    {
        float regen_rate = 0.0f;
        if (s->player_stats.implant_mask & (1u << FNV_IMPLANT_MONOCYTE)) regen_rate += 1.2f;
        if (fnv_has_perk(&s->player_stats, FNV_PERK_RAD_CHILD) && s->player_stats.rads >= 200) {
            regen_rate += (s->player_stats.rads >= 600) ? 4.0f : 2.0f;
        }
        if (regen_rate > 0.0f && s->player_stats.hp < s->player_stats.hp_max) {
            s->mon_regen_acc += dt * regen_rate;
            if (s->mon_regen_acc >= 1.0f) {
                int add = (int)s->mon_regen_acc;
                s->mon_regen_acc -= (float)add;
                s->player_stats.hp += add;
                if (s->player_stats.hp > s->player_stats.hp_max) s->player_stats.hp = s->player_stats.hp_max;
            }
        }
    }

    if (in->vats_pressed) engine_vats_toggle(s);

    if (s->vats.active) {
        if (in->target_next) engine_vats_cycle_target(s, 1);
        if (in->target_prev) engine_vats_cycle_target(s, -1);
        if (in->part_next) engine_vats_cycle_part(s, 1);
        if (in->part_prev) engine_vats_cycle_part(s, -1);
        if (in->fire_pressed) engine_vats_queue_or_execute(s);
        if (s->vats.target_idx >= 0 && s->vats.target_idx < s->enemy_count) {
            ActorEntity *t = &s->enemies[s->vats.target_idx];
            s->cam_yaw = atan2f(t->pos.x - s->player_pos.x, -(t->pos.z - s->player_pos.z));
            s->player_yaw = s->cam_yaw;
        }
        goto update_camera;
    }

    engine_vats_update(s, dt);
    /* v0.23.0: Tick chems at REAL unscaled dt; scale combat projectiles/mines/AI by sim_time_scale! */
    chem_step(s, dt);
    float combat_dt = dt * ((s->sim_time_scale >= 0.1f && s->sim_time_scale <= 2.0f) ? s->sim_time_scale : 1.0f);
    engine_update_grenades(s, combat_dt);
    mine_update(s, combat_dt);
    companion_update_ai(s, dt);

    int interacted = 0;
    if (in->swap_weapon_pressed) engine_swap_weapon(s);
    if (in->stimpak_pressed) engine_use_stimpak(s);
    if (in->interact_pressed) interacted = engine_try_interact(s);

    s->cam_yaw = engine_wrap_angle(s->cam_yaw + in->cam_yaw_delta);
    s->cam_pitch += in->cam_pitch_delta;
    if (s->cam_pitch < -0.18f) s->cam_pitch = -0.18f;
    if (s->cam_pitch > 0.55f) s->cam_pitch = 0.55f;

    if (in->fire_held || in->fire_pressed || s->player_recoil > 0.05f ||
        s->player_crouching || s->vats.active || s->vats.executing) {
        s->player_aim_timer = 0.85f;
    } else if (s->player_aim_timer > 0.0f) {
        s->player_aim_timer -= dt;
        if (s->player_aim_timer < 0.0f) s->player_aim_timer = 0.0f;
    }

    float speed = (s->player_crouching && !fnv_has_perk(&s->player_stats, FNV_PERK_SILENT_RUNNING)) ? 3.5f : 7.2f;
    if (s->player_swimming) speed *= 0.62f;
    if (fnv_has_crippled_leg(&s->player_stats)) speed *= 0.62f;
    float cy_s = 0.0f, cy_c = 1.0f;
    fnv_vfpu_sincosf(s->cam_yaw, &cy_s, &cy_c);
    float fwd_x = cy_s, fwd_z = -cy_c;
    float rgt_x = cy_c, rgt_z = cy_s;
    float mx = rgt_x * in->move_x + fwd_x * in->move_y;
    float mz = rgt_z * in->move_x + fwd_z * in->move_y;
    float mag = fnv_vfpu_sqrtf(mx * mx + mz * mz);
    if (mag > 0.05f) {
        if (mag > 1.0f) { mx /= mag; mz /= mag; }
        s->player_pos.x += mx * speed * dt;
        s->player_pos.z += mz * speed * dt;
        s->player_walk_phase += dt * (s->player_crouching ? 6.0f : 10.5f) * mag;
        /* Modern FNV 3rd-person locomotion: 360-deg walk facing when exploring, instant aim-lock when firing/crouching! */
        float desired_yaw = (s->player_aim_timer > 0.0f) ? s->cam_yaw : atan2f(mx, -mz);
        float dyaw = engine_wrap_angle(desired_yaw - s->player_yaw);
        float turn_k = fminf(1.0f, dt * ((s->player_aim_timer > 0.0f) ? 18.0f : 11.5f));
        s->player_yaw = engine_wrap_angle(s->player_yaw + dyaw * turn_k);
    } else if (s->player_aim_timer > 0.0f) {
        float dyaw = engine_wrap_angle(s->cam_yaw - s->player_yaw);
        float turn_k = fminf(1.0f, dt * 18.0f);
        s->player_yaw = engine_wrap_angle(s->player_yaw + dyaw * turn_k);
    }

    float ground_y = world_terrain_height(s, s->player_pos.x, s->player_pos.z);
    physics_step_vertical_on_terrain(&s->player_pos.y, &s->player_vy, &s->player_grounded,
                                     interacted ? 0 : in->jump_pressed, ground_y, dt);
    physics_resolve_actor_props(&s->player_pos, 0.48f, s->props, s->prop_count);

    /* Only apply procedural room bounds clamp when NOT inside a full-size retail ESM interior! */
    if (s->in_interior && !s->retail_interior_loaded) {
        if (s->player_pos.x < -7.2f) s->player_pos.x = -7.2f;
        if (s->player_pos.x >  7.2f) s->player_pos.x =  7.2f;
        if (s->player_pos.z < -8.6f) s->player_pos.z = -8.6f;
        if (s->player_pos.z >  4.9f) s->player_pos.z =  4.9f;
    } else if (!s->in_interior && s->open_world_active) {
        if (s->player_pos.x < -MOJAVE_WORLD_LIMIT) s->player_pos.x = -MOJAVE_WORLD_LIMIT;
        if (s->player_pos.x >  MOJAVE_WORLD_LIMIT) s->player_pos.x =  MOJAVE_WORLD_LIMIT;
        if (s->player_pos.z < -MOJAVE_WORLD_LIMIT) s->player_pos.z = -MOJAVE_WORLD_LIMIT;
        if (s->player_pos.z >  MOJAVE_WORLD_LIMIT) s->player_pos.z =  MOJAVE_WORLD_LIMIT;
        if (s->active_world_form_id != 0u) world_stream_exterior_ring(s, 0);
        else world_stream_mojave_if_needed(s, 0);
    } else if (!s->in_interior) {
        /* DLC exterior arena: generous 150m x 150m */
        if (s->player_pos.x < -75.0f) s->player_pos.x = -75.0f;
        if (s->player_pos.x >  75.0f) s->player_pos.x =  75.0f;
        if (s->player_pos.z < -75.0f) s->player_pos.z = -75.0f;
        if (s->player_pos.z >  75.0f) s->player_pos.z =  75.0f;
    }

    if (in->crouch_toggled) s->player_crouching = !s->player_crouching;
    if (in->reload_pressed) start_reload(s);
    if (s->reload_timer > 0.0f) {
        s->reload_timer -= dt;
        if (s->reload_timer <= 0.0f) {
            int eff_clip = fnv_calc_weapon_eff_clip(&s->weapon);
            int need = eff_clip - s->player_ammo;
            int loaded = fnv_inv_take_ammo(&s->inventory, s->weapon.ammo_name, need);
            s->player_ammo += loaded;
        }
    }

    if (s->fire_cooldown > 0.0f) s->fire_cooldown -= dt;
    if (s->muzzle_flash_timer > 0.0f) { s->muzzle_flash_timer -= dt; if (s->muzzle_flash_timer < 0.0f) s->muzzle_flash_timer = 0.0f; }
    if (s->blast_flash_timer > 0.0f) { s->blast_flash_timer -= dt; if (s->blast_flash_timer < 0.0f) s->blast_flash_timer = 0.0f; }
    if (s->player_recoil > 0.0f) s->player_recoil -= dt * 5.0f;
    if (s->player_recoil < 0.0f) s->player_recoil = 0.0f;
    if (s->hit_marker_timer > 0.0f) s->hit_marker_timer -= dt;
    if (s->armor_blocked_timer > 0.0f) s->armor_blocked_timer -= dt;
    if (s->quest_toast_timer > 0.0f) s->quest_toast_timer -= dt;

    if (!s->vats.executing && in->fire_held && s->fire_cooldown <= 0.0f) {
        fire_hipfire_shot(s);
    }

    /* Multi-clip .kf / .panm Animation State Machine with smooth pose cross-fading! */
    {
        int is_melee_w = (s->weapon.weapon_class == FNV_WCLASS_MELEE || s->weapon.weapon_class == FNV_WCLASS_UNARMED);
        AnimState target_st = ANIM_IDLE;
        if (s->reload_timer > 0.0f) target_st = ANIM_RELOAD;
        else if (is_melee_w && s->player_recoil > 0.08f) target_st = ANIM_MELEE;
        else if (s->player_recoil > 0.08f) target_st = ANIM_AIM_FIRE;
        else if (s->player_crouching) target_st = ANIM_CROUCH;
        else if (mag > 0.08f) target_st = ANIM_WALK;

        if (target_st != s->player_anim_state) {
            s->player_prev_pose = s->player_pose;
            s->player_anim_state = target_st;
            s->player_anim_blend = 0.0f;
        }
        s->player_anim_blend += dt * 9.0f;
        if (s->player_anim_blend > 1.0f) s->player_anim_blend = 1.0f;

        ActorPose target_pose;
        if (target_st == ANIM_WALK && s->walk_clip.loaded) {
            anim_sample_clip(&target_pose, &s->walk_clip, s->player_walk_phase, s->player_recoil);
        } else if (target_st == ANIM_CROUCH && s->crouch_clip.loaded && mag > 0.08f) {
            anim_sample_clip(&target_pose, &s->crouch_clip, s->player_walk_phase, s->player_recoil);
            target_pose.pelvis_y -= 0.26f;
        } else if (target_st == ANIM_IDLE && s->idle_clip.loaded) {
            anim_sample_clip(&target_pose, &s->idle_clip, s->time_sec * 1.4f, s->player_recoil);
        } else {
            /* Use crisp anatomical procedural poses for AIM_FIRE / RELOAD / MELEE
             * so raw 1st-person/2ha .kf clips never flip arms overhead or drop pelvis! */
            anim_eval_pose(&target_pose, target_st, s->player_walk_phase, s->player_recoil, 0.0f, 0.0f, s->time_sec);
        }
        anim_blend_pose(&s->player_pose, &s->player_prev_pose, &target_pose, s->player_anim_blend);
    }

    if (!s->vats.executing && s->player_stats.ap < s->player_stats.ap_max) {
        s->ap_regen_acc += dt * 7.5f;
        if (s->ap_regen_acc >= 1.0f) {
            int add = (int)s->ap_regen_acc;
            s->ap_regen_acc -= (float)add;
            s->player_stats.ap += add;
            if (s->player_stats.ap > s->player_stats.ap_max) s->player_stats.ap = s->player_stats.ap_max;
        }
    }

    s->interact_prompt[0] = '\0';
    for (int i = 0; i < s->prop_count; i++) {
        if (s->props[i].kind == 6 && engine_dist3(s->player_pos, s->props[i].pos) <= 2.8f) {
            snprintf(s->interact_prompt, sizeof(s->interact_prompt), "%s %.22s",
                     s->in_interior ? "EXIT:" : "ENTER:", s->props[i].label);
            break;
        }
    }
    if (!s->interact_prompt[0] && s->player_crouching) {
        for (int mi = 0; mi < MAX_MINES; mi++) {
            if (s->mines[mi].active && engine_dist3(s->player_pos, s->mines[mi].pos) <= 2.6f) {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt), "DISARM %s",
                         mine_name((FnvMineKind)s->mines[mi].kind));
                break;
            }
        }
    }
    if (!s->interact_prompt[0]) {
        for (int i = 0; i < s->prop_count; i++) {
            const WorldProp *p = &s->props[i];
            if (p->station_kind == 0 || engine_dist3(s->player_pos, p->pos) > 2.8f) continue;
            if (p->station_kind == 1) snprintf(s->interact_prompt, sizeof(s->interact_prompt), "USE: VIGOR TESTER (CHARGEN)");
            else if (p->station_kind == 2) snprintf(s->interact_prompt, sizeof(s->interact_prompt), p->looted ? "HACKED: %.18s" : "HACK: %.20s", p->label);
            else if (p->station_kind == 6) snprintf(s->interact_prompt, sizeof(s->interact_prompt), p->looted ? "SPEAKER DISABLED" : "DISABLE: COLLAR SPEAKER");
            else if (p->station_kind == 7) snprintf(s->interact_prompt, sizeof(s->interact_prompt), "CLAIM: SIERRA VAULT GOLD");
            else if (p->station_kind == 8) snprintf(s->interact_prompt, sizeof(s->interact_prompt), p->looted ? "WARHEAD DETONATED" : "DETONATE: DIVIDE WARHEAD");
            else if (p->station_kind == 9) snprintf(s->interact_prompt, sizeof(s->interact_prompt), "ACCESS: SECURITRON VAULT");
            else if (p->station_kind == 10) snprintf(s->interact_prompt, sizeof(s->interact_prompt), "CONFRONT: FATHER ELIJAH");
            else if (p->station_kind == 11) snprintf(s->interact_prompt, sizeof(s->interact_prompt), "READ: SURVIVALIST LOG");
            else snprintf(s->interact_prompt, sizeof(s->interact_prompt), "CRAFT: %.20s", p->label);
            break;
        }
    }
    if (!s->interact_prompt[0] && s->player_crouching) {
        for (int mi = 0; mi < MAX_MINES; mi++) {
            if (s->mines[mi].active && engine_dist3(s->player_pos, s->mines[mi].pos) <= 2.6f) {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt), "DISARM %s",
                         mine_name((FnvMineKind)s->mines[mi].kind));
                break;
            }
        }
    }
    if (!s->interact_prompt[0]) {
        for (int i = 0; i < s->prop_count; i++) {
            const WorldProp *p = &s->props[i];
            if (p->kind != 7 || engine_dist3(s->player_pos, p->pos) > 2.8f) continue;
            if (p->style == 10) { snprintf(s->interact_prompt, sizeof(s->interact_prompt), "PLAY SLOTS: %.18s", p->label); break; }
            if (p->style == 14) { snprintf(s->interact_prompt, sizeof(s->interact_prompt), "PLAY ROULETTE: %.16s", p->label); break; }
            if (p->style == 7)  {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt),
                         s->current_interior == INT_SALOON ? "PLAY CARAVAN: %.16s" : "PLAY BLACKJACK: %.14s", p->label);
                break;
            }
        }
    }
    if (!s->interact_prompt[0]) {
        for (int ci = 0; ci < MAX_COMPANIONS; ci++) {
            if (s->companions[ci].recruited && engine_dist3(s->player_pos, s->companions[ci].pos) <= 2.8f) {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt), "WHEEL: %s", companion_name(ci));
                break;
            }
        }
    }
    if (!s->interact_prompt[0]) {
        for (int i = 0; i < s->enemy_count; i++) {
            ActorEntity *e = &s->enemies[i];
            if (e->active && !e->is_hostile && !e->dying && engine_dist3(s->player_pos, e->pos) <= 3.2f) {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt),
                         s->player_crouching ? "PICKPOCKET: %s" : "TALK: %s", e->name);
                break;
            }
        }
    }
    if (!s->interact_prompt[0] && s->player_crouching) {
        for (int mi = 0; mi < MAX_MINES; mi++) {
            if (s->mines[mi].active && engine_dist3(s->player_pos, s->mines[mi].pos) <= 2.6f) {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt), "DISARM %s",
                         mine_name((FnvMineKind)s->mines[mi].kind));
                break;
            }
        }
    }
    if (!s->interact_prompt[0]) {
        for (int i = 0; i < s->prop_count; i++) {
            const WorldProp *p = &s->props[i];
            if (p->kind == 5 && !p->looted && engine_dist3(s->player_pos, p->pos) <= 2.6f) {
                if (p->lock_level > 0) {
                    snprintf(s->interact_prompt, sizeof(s->interact_prompt), "PICK LOCK: %.18s", p->label);
                } else if (p->is_owned) {
                    snprintf(s->interact_prompt, sizeof(s->interact_prompt), "[STEAL] %.20s", p->label);
                } else {
                    snprintf(s->interact_prompt, sizeof(s->interact_prompt), "SEARCH %.20s",
                             p->label[0] ? p->label : "CRATE");
                }
                break;
            }
        }
    }

    /* Update reticle target & v0.23.0 True Light/Noise Stealth Evaluator ([HIDDEN]/[CAUTION]/[DANGER]) */
    s->aim_target_idx = -1;
    s->stealth_state = world_eval_stealth_state(s, mag);
    {
        float best_dot = 0.94f;
        for (int i = 0; i < s->enemy_count; i++) {
            const ActorEntity *e = &s->enemies[i];
            if (!e->active || e->dying) continue;
            float dx = e->pos.x - s->player_pos.x, dz = e->pos.z - s->player_pos.z;
            float dist = fnv_vfpu_sqrtf(dx * dx + dz * dz);
            if (dist > 0.5f && dist < 34.0f) {
                float dot = (dx * fwd_x + dz * fwd_z) / dist;
                if (dot > best_dot) {
                    best_dot = dot;
                    s->aim_target_idx = i;
                }
            }
        }
    }

    /* Update NPCs & Active Enemy Combat AI */
    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active) continue;
        if (e->hit_flash_timer > 0.0f) e->hit_flash_timer -= dt;
        if (e->stagger_timer > 0.0f) e->stagger_timer -= dt;

        if (e->dying) {
            e->death_timer += dt * 2.2f;
            if (e->death_timer > 1.0f) e->death_timer = 1.0f;
            anim_eval_pose(&e->pose, ANIM_DEAD, 0.0f, 0.0f, 0.0f, e->death_timer, s->time_sec);
            if (!e->looted && engine_dist3(s->player_pos, e->pos) <= 2.6f && !s->interact_prompt[0]) {
                snprintf(s->interact_prompt, sizeof(s->interact_prompt), "LOOT %s", e->name);
            }
            continue;
        }

        e->patrol_angle += combat_dt * (e->is_hostile ? 1.1f : 0.35f);
        int disguise_fac = crime_active_disguise_faction(s);
        int disguised_calm = (e->is_hostile && disguise_fac >= 0 && (int)e->faction_id == disguise_fac &&
                              engine_dist3(e->pos, s->player_pos) > 4.2f && e->hit_flash_timer <= 0.0f &&
                              e->stats.hp == e->stats.hp_max);
        int animal_calm = world_is_animal_calm(s, e);
        if (e->is_hostile && !disguised_calm && !animal_calm) {
            float d_player = engine_dist3(e->pos, s->player_pos);
            int is_melee = (strstr(e->name, "GECKO") || strstr(e->name, "SCORP") ||
                            strstr(e->name, "DEATHCLAW") || strstr(e->name, "GHOUL") ||
                            strstr(e->name, "NIGHTKIN") || strstr(e->name, "ANT")) ? 1 : 0;
            float dxp = s->player_pos.x - e->pos.x;
            float dzp = s->player_pos.z - e->pos.z;
            if (d_player < 28.0f && d_player > 0.2f) {
                float inv = 1.0f / d_player;
                float leg_mult = fnv_has_crippled_leg(&e->stats) ? 0.50f : 1.0f;
                if (is_melee) {
                    /* Aggressive Mojave creatures actively sprint & lunge at Courier 6! */
                    float chase_spd = (strstr(e->name, "DEATHCLAW") ? 6.2f : 4.4f) * leg_mult;
                    if (d_player > 1.7f) {
                        e->pos.x += dxp * inv * chase_spd * combat_dt;
                        e->pos.z += dzp * inv * chase_spd * combat_dt;
                    }
                    if (d_player < 2.3f && !s->vats.executing) {
                        e->attack_cooldown -= combat_dt;
                        if (e->attack_cooldown <= 0.0f) {
                            e->attack_cooldown = 1.15f;
                            audio_play_sfx(SFX_HIT);
                            int mdmg = strstr(e->name, "DEATHCLAW") ? 36 : (12 + e->stats.level * 3);
                            rpg_damage_player(s, mdmg, FNV_PART_TORSO);
                        }
                    }
                } else {
                    /* Armed raiders/convicts/khans flank-strafe & close to optimal firing range! */
                    float strafe = sinf(e->patrol_angle * 1.4f);
                    float adv = ((d_player > 13.0f) ? 2.4f : ((d_player < 6.0f) ? -1.4f : 0.0f)) * leg_mult;
                    e->pos.x += (dxp * inv * adv - dzp * inv * strafe * 1.9f * leg_mult) * combat_dt;
                    e->pos.z += (dzp * inv * adv + dxp * inv * strafe * 1.9f * leg_mult) * combat_dt;
                    if (d_player < 25.0f && !s->vats.executing) {
                        e->attack_cooldown -= combat_dt;
                        if (e->attack_cooldown <= 0.0f) {
                            float base_cd = (s->player_stats.difficulty >= 1) ? 1.45f : 1.85f;
                            e->attack_cooldown = base_cd + (float)(i % 3) * 0.35f;
                            enemy_fire_at_player(s, e);
                        }
                    }
                }
            } else {
                float tx = e->home_x + sinf(e->patrol_angle) * 2.6f;
                float tz = e->home_z + cosf(e->patrol_angle * 0.7f) * 1.6f;
                e->pos.x += (tx - e->pos.x) * dt * 1.4f;
                e->pos.z += (tz - e->pos.z) * dt * 1.4f;
            }
            e->pos.y = world_terrain_height(s, e->pos.x, e->pos.z);
            physics_resolve_actor_props(&e->pos, 0.45f, s->props, s->prop_count);
            e->walk_phase += dt * (is_melee ? 7.2f : 5.4f);
            e->yaw = atan2f(dxp, -dzp);

            if (e->stagger_timer > 0.0f) {
                anim_eval_pose(&e->pose, ANIM_STAGGER, 0.0f, 0.0f, e->stagger_timer * 2.8f, 0.0f, s->time_sec);
            } else if (s->walk_clip.loaded) {
                anim_sample_clip(&e->pose, &s->walk_clip, e->walk_phase, 0.0f);
            } else {
                anim_eval_pose(&e->pose, ANIM_WALK, e->walk_phase, 0.0f, 0.0f, 0.0f, s->time_sec);
            }
        } else {
            e->pos.y = world_terrain_height(s, e->pos.x, e->pos.z);
            e->yaw = atan2f(s->player_pos.x - e->pos.x, -(s->player_pos.z - e->pos.z));
            anim_eval_pose(&e->pose, ANIM_IDLE, 0.0f, 0.0f, 0.0f, 0.0f, s->time_sec);
        }
    }
    world_update_radiant_ai(s, dt);

    for (int i = 0; i < MAX_TRACERS; i++) {
        if (s->tracers[i].active) {
            s->tracers[i].ttl -= dt;
            if (s->tracers[i].ttl <= 0.0f) s->tracers[i].active = 0;
        }
    }

update_camera: {
        /* Overhauled Modern Over-the-Right-Shoulder 3rd-Person Camera + Authentic FNV Dialogue Face-Zoom! */
        float dt_cam = (dt > 0.001f) ? dt : 0.033f;

        if (s->mode == MODE_PLAY && s->dialogue.active &&
            s->dialogue.actor_idx >= 0 && s->dialogue.actor_idx < s->enemy_count) {
            ActorEntity *spk = &s->enemies[s->dialogue.actor_idx];
            float dx = s->player_pos.x - spk->pos.x;
            float dz = s->player_pos.z - spk->pos.z;
            float d = sqrtf(dx * dx + dz * dz);
            if (d < 0.1f) { dx = 0.0f; dz = 1.0f; d = 1.0f; }
            float nx = dx / d, nz = dz / d;
            spk->yaw = atan2f(dx, -dz);
            s->player_yaw = atan2f(-dx, dz);
            s->cam_yaw = s->player_yaw;

            /* Authentic Fallout: New Vegas Conversation Camera: centered on speaker's upper chest/face! */
            Vec3 dlg_look = { spk->pos.x, spk->pos.y + 1.42f, spk->pos.z };
            Vec3 dlg_eye  = {
                spk->pos.x + nx * 1.95f - nz * 0.24f,
                spk->pos.y + 1.54f,
                spk->pos.z + nz * 1.95f + nx * 0.24f
            };
            if (s->in_interior && !s->retail_interior_loaded) {
                if (dlg_eye.x < -7.45f) dlg_eye.x = -7.45f;
                if (dlg_eye.x >  7.45f) dlg_eye.x =  7.45f;
                if (dlg_eye.z < -8.95f) dlg_eye.z = -8.95f;
                if (dlg_eye.z >  5.05f) dlg_eye.z =  5.05f;
            }
            if (!s->cam_inited) {
                s->cam_smooth_eye = dlg_eye;
                s->cam_smooth_look = dlg_look;
                s->cam_inited = 1;
            } else {
                float a_d = 1.0f - expf(-10.0f * dt_cam);
                s->cam_smooth_eye.x  += (dlg_eye.x  - s->cam_smooth_eye.x)  * a_d;
                s->cam_smooth_eye.y  += (dlg_eye.y  - s->cam_smooth_eye.y)  * a_d;
                s->cam_smooth_eye.z  += (dlg_eye.z  - s->cam_smooth_eye.z)  * a_d;
                s->cam_smooth_look.x += (dlg_look.x - s->cam_smooth_look.x) * a_d;
                s->cam_smooth_look.y += (dlg_look.y - s->cam_smooth_look.y) * a_d;
                s->cam_smooth_look.z += (dlg_look.z - s->cam_smooth_look.z) * a_d;
            }
            s->cam_eye = s->cam_smooth_eye;
            s->cam_look = s->cam_smooth_look;
            return;
        }

        float target_zoom = (s->mode == MODE_PLAY && (in->fire_held || s->player_recoil > 0.08f)) ? 0.42f : 0.0f;
        s->cam_fire_zoom += (target_zoom - s->cam_fire_zoom) * fminf(1.0f, dt_cam * 11.0f);

        float cp = cosf(s->cam_pitch), sp = sinf(s->cam_pitch);
        float cy = sinf(s->cam_yaw), cz = -cosf(s->cam_yaw);
        float rgt_x = cosf(s->cam_yaw), rgt_z = sinf(s->cam_yaw);

        float shoulder = (s->mode == MODE_TITLE) ? 0.0f : (s->in_interior ? 0.48f : 0.62f);
        float base_dist = (s->mode == MODE_TITLE) ? 7.8f :
                          (s->in_interior ? 2.85f : (s->vats.active ? 2.75f : s->cam_dist));
        float dist = base_dist - s->cam_fire_zoom;
        if (dist < 1.35f) dist = 1.35f;

        Vec3 pivot = {
            s->player_pos.x + rgt_x * shoulder,
            s->player_pos.y + ((s->mode == MODE_TITLE) ? 1.85f : (s->player_crouching ? 1.24f : 1.56f)),
            s->player_pos.z + rgt_z * shoulder
        };
        Vec3 desired_eye = {
            pivot.x - cy * cp * dist,
            pivot.y + ((s->mode == MODE_TITLE) ? 0.85f : 0.14f) + sp * dist * 0.72f,
            pivot.z - cz * cp * dist
        };

        /* Pull camera cleanly inside procedural room walls ONLY when NOT in a full-size retail ESM interior! */
        int pulled_in = 0;
        if (s->in_interior && !s->retail_interior_loaded && s->mode == MODE_PLAY) {
            float dx = desired_eye.x - pivot.x;
            float dy = desired_eye.y - pivot.y;
            float dz = desired_eye.z - pivot.z;
            float t_max = 1.0f;
            if (desired_eye.x < -7.55f && dx < -1e-4f) { float t = (-7.55f - pivot.x) / dx; if (t < t_max) t_max = t; }
            if (desired_eye.x >  7.55f && dx >  1e-4f) { float t = ( 7.55f - pivot.x) / dx; if (t < t_max) t_max = t; }
            if (desired_eye.z < -9.05f && dz < -1e-4f) { float t = (-9.05f - pivot.z) / dz; if (t < t_max) t_max = t; }
            if (desired_eye.z >  5.15f && dz >  1e-4f) { float t = ( 5.15f - pivot.z) / dz; if (t < t_max) t_max = t; }
            if (desired_eye.y >  3.35f && dy >  1e-4f) { float t = ( 3.35f - pivot.y) / dy; if (t < t_max) t_max = t; }
            if (t_max < 0.0f) t_max = 0.0f;
            if (t_max < 0.995f) {
                desired_eye.x = pivot.x + dx * t_max;
                desired_eye.y = pivot.y + dy * t_max;
                desired_eye.z = pivot.z + dz * t_max;
                pulled_in = 1;
            }
            if (desired_eye.x < -7.55f) desired_eye.x = -7.55f;
            if (desired_eye.x >  7.55f) desired_eye.x =  7.55f;
            if (desired_eye.z < -9.05f) desired_eye.z = -9.05f;
            if (desired_eye.z >  5.15f) desired_eye.z =  5.15f;
            if (desired_eye.y <  0.45f) desired_eye.y =  0.45f;
        }

        /* Raycast camera against solid buildings, pillars & boulders -> smooth collision pull-in! */
        if (s->mode == MODE_PLAY) {
            Vec3 ray = { desired_eye.x - pivot.x, desired_eye.y - pivot.y, desired_eye.z - pivot.z };
            float rlen = sqrtf(ray.x * ray.x + ray.y * ray.y + ray.z * ray.z);
            if (rlen > 0.25f) {
                Vec3 rdir = { ray.x / rlen, ray.y / rlen, ray.z / rlen };
                float best_t = rlen;
                for (int i = 0; i < s->prop_count; i++) {
                    const WorldProp *p = &s->props[i];
                    if (p->is_interior_shell) continue;
                    if (p->kind != 0 && p->kind != 1 && p->kind != 2 && p->kind != 4) continue;
                    Aabb3 box = physics_prop_aabb(p);
                    float ht = 0.0f;
                    if (physics_ray_hits_aabb(pivot, rdir, best_t, &box, &ht) && ht > 0.05f && ht < best_t) {
                        best_t = ht;
                    }
                }
                if (best_t < rlen - 0.02f) {
                    float safe_t = best_t - 0.35f;
                    if (safe_t < 0.85f) safe_t = 0.85f;
                    desired_eye.x = pivot.x + rdir.x * safe_t;
                    desired_eye.y = pivot.y + rdir.y * safe_t;
                    desired_eye.z = pivot.z + rdir.z * safe_t;
                    pulled_in = 1;
                }
            }
        }

        /* Keep exterior camera smoothly above Mojave terrain dunes */
        if (!s->in_interior) {
            float cam_gy = world_terrain_height(s, desired_eye.x, desired_eye.z) + 0.55f;
            if (desired_eye.y < cam_gy) desired_eye.y = cam_gy;
        }

        Vec3 desired_look = {
            pivot.x + cy * 10.0f,
            pivot.y - 0.06f - sp * 2.2f,
            pivot.z + cz * 10.0f
        };

        if (!s->cam_inited || engine_dist3(s->cam_smooth_eye, desired_eye) > 6.5f) {
            s->cam_smooth_eye = desired_eye;
            s->cam_smooth_look = desired_look;
            s->cam_inited = 1;
        } else {
            float a_eye = pulled_in ? fminf(1.0f, dt_cam * 28.0f) : (1.0f - expf(-14.0f * dt_cam));
            float a_look = 1.0f - expf(-18.0f * dt_cam);
            s->cam_smooth_eye.x  += (desired_eye.x  - s->cam_smooth_eye.x)  * a_eye;
            s->cam_smooth_eye.y  += (desired_eye.y  - s->cam_smooth_eye.y)  * a_eye;
            s->cam_smooth_eye.z  += (desired_eye.z  - s->cam_smooth_eye.z)  * a_eye;
            s->cam_smooth_look.x += (desired_look.x - s->cam_smooth_look.x) * a_look;
            s->cam_smooth_look.y += (desired_look.y - s->cam_smooth_look.y) * a_look;
            s->cam_smooth_look.z += (desired_look.z - s->cam_smooth_look.z) * a_look;
        }

        s->cam_eye = s->cam_smooth_eye;
        s->cam_look = s->cam_smooth_look;
    }
}
