#include "engine_types.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

/*
 * Persistent Memory Stick Save / Load System (v0.4.0).
 * Writes a compact little-endian snapshot to ms0:/PSP/GAME/FNVPSP/saves/slot0.fnvsav.
 */

typedef struct FnvSaveSnapshot {
    uint32_t      magic;
    uint32_t      version;
    Vec3          player_pos;
    float         player_yaw;
    float         cam_yaw;
    float         cam_pitch;
    int32_t       in_interior;
    int32_t       active_travel_idx;
    int32_t       active_weapon_idx;
    int32_t       player_ammo;
    int32_t       score_kills;
    int32_t       radio_station;
    char          active_world[40];
    char          active_cell[40];
    FnvActorStats player_stats;
    FnvInventory  inventory;
    int32_t       weapon_count;
    FnvWeaponDef  weapons[MAX_WEAPONS];
    int32_t       quest_count;
    int32_t       active_quest_idx;
    FnvQuestState quests[MAX_LOADED_QUESTS];
} FnvSaveSnapshot;

int save_slot_exists(const char *save_path) {
    if (!save_path || !*save_path) return 0;
    FILE *fp = fopen(save_path, "rb");
    if (!fp) return 0;
    uint32_t magic = 0;
    size_t n = fread(&magic, 1, sizeof(magic), fp);
    fclose(fp);
    return (n == sizeof(magic) && magic == FNVPSP_MAGIC_SAVE);
}

int save_write_slot(const EngineState *s, const char *save_path) {
    if (!s || !save_path || !*save_path) return -1;

    /* Ensure parent directory exists */
    char dir[256];
    snprintf(dir, sizeof(dir), "%s", save_path);
    char *sl = strrchr(dir, '/');
    if (sl) {
        *sl = '\0';
        mkdir(dir, 0755);
    }

    FnvSaveSnapshot snap;
    memset(&snap, 0, sizeof(snap));
    snap.magic = FNVPSP_MAGIC_SAVE;
    snap.version = 1u;
    snap.player_pos = s->player_pos;
    snap.player_yaw = s->player_yaw;
    snap.cam_yaw = s->cam_yaw;
    snap.cam_pitch = s->cam_pitch;
    snap.in_interior = s->in_interior;
    snap.active_travel_idx = s->active_travel_idx;
    snap.active_weapon_idx = s->active_weapon_idx;
    snap.player_ammo = s->player_ammo;
    snap.score_kills = s->score_kills;
    snap.radio_station = s->radio_station;
    snprintf(snap.active_world, sizeof(snap.active_world), "%s", s->manifest.active_world);
    snprintf(snap.active_cell, sizeof(snap.active_cell), "%s", s->manifest.active_cell);
    snap.player_stats = s->player_stats;
    snap.inventory = s->inventory;
    snap.weapon_count = s->weapon_count;
    memcpy(snap.weapons, s->weapons, sizeof(snap.weapons));
    snap.quest_count = s->quest_count;
    snap.active_quest_idx = s->active_quest_idx;
    memcpy(snap.quests, s->quests, sizeof(snap.quests));

    FILE *fp = fopen(save_path, "wb");
    if (!fp) return -1;
    int ok = (fwrite(&snap, 1, sizeof(snap), fp) == sizeof(snap));
    fclose(fp);
    return ok ? 0 : -1;
}

int save_read_slot(EngineState *s, const char *save_path) {
    if (!s || !save_path || !*save_path) return -1;
    FILE *fp = fopen(save_path, "rb");
    if (!fp) return -1;

    FnvSaveSnapshot snap;
    size_t got = fread(&snap, 1, sizeof(snap), fp);
    fclose(fp);
    if (got != sizeof(snap) || snap.magic != FNVPSP_MAGIC_SAVE || snap.version != 1u) {
        return -1;
    }

    s->player_pos = snap.player_pos;
    s->player_yaw = snap.player_yaw;
    s->cam_yaw = snap.cam_yaw;
    s->cam_pitch = snap.cam_pitch;
    s->in_interior = snap.in_interior;
    s->active_travel_idx = snap.active_travel_idx;
    s->score_kills = snap.score_kills;
    s->radio_station = snap.radio_station;
    snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "%s", snap.active_world);
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%s", snap.active_cell);
    s->player_stats = snap.player_stats;
    s->inventory = snap.inventory;

    if (snap.weapon_count > 0 && snap.weapon_count <= MAX_WEAPONS) {
        s->weapon_count = snap.weapon_count;
        memcpy(s->weapons, snap.weapons, sizeof(snap.weapons));
        s->active_weapon_idx = (snap.active_weapon_idx >= 0 && snap.active_weapon_idx < s->weapon_count)
                               ? snap.active_weapon_idx : 0;
        s->weapon = s->weapons[s->active_weapon_idx];
        s->player_ammo = snap.player_ammo;
    }
    if (snap.quest_count > 0 && snap.quest_count <= MAX_LOADED_QUESTS) {
        s->quest_count = snap.quest_count;
        s->active_quest_idx = (snap.active_quest_idx >= 0 && snap.active_quest_idx < s->quest_count)
                              ? snap.active_quest_idx : 0;
        memcpy(s->quests, snap.quests, sizeof(snap.quests));
        quest_sync_active(s);
    }

    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
    s->mode = MODE_PLAY;
    s->paused = 0;
    s->has_save_slot = 1;
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LOADED: %.24s", s->manifest.active_cell);
    s->vats.banner_timer = 1.5f;
    return 0;
}
