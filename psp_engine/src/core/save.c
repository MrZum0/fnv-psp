#include "engine_v2.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#ifdef TARGET_PSP
#include <pspkernel.h>
#endif

void world_mem_set_flag(Fnv2WorldMem *wm, uint32_t ref_fid, uint8_t flag_bit) {
    if (!wm || ref_fid == 0u) return;
    for (uint32_t i = 0; i < wm->count; i++) {
        if (wm->entries[i].ref_form_id == ref_fid) {
            wm->entries[i].flags |= flag_bit;
            return;
        }
    }
    if (wm->count < FNV2_MAX_WORLD_MEM) {
        wm->entries[wm->count].ref_form_id = ref_fid;
        wm->entries[wm->count].flags = flag_bit;
        wm->count++;
    }
}

uint8_t world_mem_get_flag(const Fnv2WorldMem *wm, uint32_t ref_fid) {
    if (!wm || ref_fid == 0u) return 0u;
    for (uint32_t i = 0; i < wm->count; i++) {
        if (wm->entries[i].ref_form_id == ref_fid) return wm->entries[i].flags;
    }
    return 0u;
}

static void save_slot_path(const EngineV2 *e, int slot, char *out, size_t out_sz) {
    const char *dir = e->save_dir[0] ? e->save_dir : ".";
    if (slot == 0) snprintf(out, out_sz, "%s/autosave.sav2", dir);
    else           snprintf(out, out_sz, "%s/save_slot_%d.sav2", dir, slot);
}

int save_v2_write(const EngineV2 *e, int slot) {
    if (!e || slot < 0 || slot > 4) return -1;
#ifdef TARGET_PSP
    sceIoMkdir("ms0:/PSP/SAVEDATA", 0777);
    sceIoMkdir(e->save_dir, 0777);
#else
    mkdir(e->save_dir, 0755);
#endif
    Fnv2SaveFile sv;
    memset(&sv, 0, sizeof(sv));
    sv.magic = FNV2_MAGIC_SAV2;
    sv.version = FNV2_FORMAT_VERSION;
    sv.slot_index = (uint16_t)slot;
    sv.playtime_sec = e->frame_count / 30u;
    sv.cell_form_id = e->current_cell_id;
    sv.worldspace_id = e->current_world_id;
    memcpy(sv.player_pos, e->player_pos, sizeof(sv.player_pos));
    sv.player_yaw = e->player_yaw;
    sv.time_of_day = e->time_of_day;
    sv.day_count = e->day_count;
    sv.weather_kind = e->weather_kind;
    sv.radio_station = e->radio_station;
    sv.ending_choice = e->ending_choice;
    sv.story_flags = e->story_flags;
    sv.stats = e->stats;
    sv.inv = e->inv;
    sv.quest_count = e->quest_count < FNV2_MAX_QUEST_SLOTS ? e->quest_count : FNV2_MAX_QUEST_SLOTS;
    memcpy(sv.quests, e->quests, (size_t)sv.quest_count * sizeof(Fnv2QuestRuntime));
    sv.notes_count = e->notes_count < FNV2_MAX_NOTES_UNLOCK ? e->notes_count : FNV2_MAX_NOTES_UNLOCK;
    memcpy(sv.notes_unlocked, e->notes_unlocked, (size_t)sv.notes_count * sizeof(uint32_t));
    memcpy(sv.markers_discovered, e->markers_discovered, sizeof(sv.markers_discovered));
    memcpy(sv.companions, e->companions, sizeof(sv.companions));
    sv.world_mem = e->world_mem;
    snprintf(sv.location_name, sizeof(sv.location_name), "%.31s",
             e->cell_hdr.name[0] ? e->cell_hdr.name : "Mojave Wasteland");

    sv.crc32 = fnv2_crc32(&sv.version, sizeof(sv) - offsetof(Fnv2SaveFile, version));

    char path[320];
    save_slot_path(e, slot, path, sizeof(path));
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    int ok = (fwrite(&sv, 1, sizeof(sv), fp) == sizeof(sv));
    if (fclose(fp) != 0) ok = 0;
    return ok ? 0 : -1;
}

int save_v2_read(EngineV2 *e, int slot) {
    if (!e || slot < 0 || slot > 4) return -1;
    char path[320];
    save_slot_path(e, slot, path, sizeof(path));
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    Fnv2SaveFile sv;
    int ok = (fread(&sv, 1, sizeof(sv), fp) == sizeof(sv));
    fclose(fp);
    if (!ok) return -1;
    if (sv.magic != FNV2_MAGIC_SAV2 || sv.version != FNV2_FORMAT_VERSION) return -1;
    uint32_t expected = fnv2_crc32(&sv.version, sizeof(sv) - offsetof(Fnv2SaveFile, version));
    if (expected != sv.crc32) return -1;

    e->current_cell_id = sv.cell_form_id;
    e->current_world_id = sv.worldspace_id;
    memcpy(e->player_pos, sv.player_pos, sizeof(e->player_pos));
    e->player_yaw = sv.player_yaw;
    e->time_of_day = sv.time_of_day;
    e->day_count = sv.day_count;
    e->weather_kind = sv.weather_kind;
    e->radio_station = sv.radio_station;
    e->ending_choice = sv.ending_choice;
    e->story_flags = sv.story_flags;
    e->stats = sv.stats;
    e->inv = sv.inv;
    /* Strict bounds clamping for untrusted/corrupted save counts (#18) */
    if (e->inv.count > FNV2_MAX_INV_SLOTS) e->inv.count = FNV2_MAX_INV_SLOTS;
    e->quest_count = sv.quest_count < FNV2_MAX_QUEST_SLOTS ? sv.quest_count : FNV2_MAX_QUEST_SLOTS;
    memcpy(e->quests, sv.quests, (size_t)e->quest_count * sizeof(Fnv2QuestRuntime));
    e->notes_count = sv.notes_count < FNV2_MAX_NOTES_UNLOCK ? sv.notes_count : FNV2_MAX_NOTES_UNLOCK;
    memcpy(e->notes_unlocked, sv.notes_unlocked, (size_t)e->notes_count * sizeof(uint32_t));
    memcpy(e->markers_discovered, sv.markers_discovered, sizeof(sv.markers_discovered));
    memcpy(e->companions, sv.companions, sizeof(sv.companions));
    e->world_mem = sv.world_mem;
    if (e->world_mem.count > FNV2_MAX_WORLD_MEM) e->world_mem.count = FNV2_MAX_WORLD_MEM;

    /* Restore weapon runtime state from equipped FormID (#18) */
    e->weapon.form_id = e->stats.equipped_weapon_form_id ? e->stats.equipped_weapon_form_id : FNV2_FORM_9MM_PISTOL;
    const Fnv2ItemRec *wp = gameplay_find_item(e, e->weapon.form_id);
    e->weapon.damage = (wp && wp->damage_or_dt > 0.0f) ? wp->damage_or_dt : 16.0f;
    e->weapon.mag_max = 13u;
    e->weapon.mag_cur = 13u;
    e->weapon.reserve_ammo = 60u;
    e->weapon.ammo_subtype = e->stats.ammo_subtype < FNV2_AMMO_COUNT ? e->stats.ammo_subtype : FNV2_AMMO_STD;
    e->weapon.condition_pct = 92.0f;
    e->weapon.fire_cooldown = 0.0f;
    e->weapon.reload_timer = 0.0f;
    return 0;
}
