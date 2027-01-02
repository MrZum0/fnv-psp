#include "engine_types.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

/*
 * Persistent 4-Slot Memory Stick Save / Load & Auto-Save Manager (v0.10.0).
 *  - Slot 0: autosave.fnvsav (automatic on doors, fast travel, quest complete, level-up)
 *  - Slots 1..3: slot1.fnvsav, slot2.fnvsav, slot3.fnvsav (manual user slots)
 *  - Persists full v3 state: all 13 skills, equipped armor & helmet, owned gear masks,
 *    all 12 weapons, inventory, difficulty, Hardcore H2O/FOD, playtime, quests & world coords.
 *  - Works identically from Folder, .ISO, .CSO, and .ZSO boots!
 */

#define FNV_SAVE_VERSION 12u

typedef struct FnvSaveHeader {
    uint32_t magic;
    uint32_t version;
    int32_t  level;
    int32_t  caps;
    uint32_t playtime_sec;
    uint8_t  difficulty;
    uint8_t  hardcore;
    uint16_t reserved;
    char     active_cell[40];
} FnvSaveHeader;

typedef struct FnvSaveSnapshot {
    FnvSaveHeader hdr;
    Vec3          player_pos;
    float         player_yaw;
    float         cam_yaw;
    float         cam_pitch;
    int32_t       in_interior;
    int32_t       current_zone;
    int32_t       current_interior;
    uint32_t      active_world_form_id;
    uint32_t      active_cell_form_id;
    int32_t       retail_interior_loaded;
    int32_t       cell_stack_depth;
    CellStackFrame cell_stack[MAX_CELL_STACK];
    int32_t       active_travel_idx;
    int32_t       active_weapon_idx;
    int32_t       player_ammo;
    int32_t       score_kills;
    int32_t       radio_station;
    uint32_t        story_mask;
    uint32_t        story_mask2;
    uint32_t        story_mask3;
    uint32_t        story_mask4;
    uint32_t        notes_mask;
    uint8_t         securitron_vault_state;
    uint8_t         zion_ending_choice;
    uint8_t         elijah_fate;
    uint8_t         divide_missile_choice;
    uint32_t        discovered_mask;
    int32_t         has_platinum_chip;
    int32_t         star_caps;
    int32_t         caravan_wins;
    int32_t         casino_winnings[MAX_CASINOS];
    uint8_t         casino_banned[MAX_CASINOS];
    CompanionMember companions[MAX_COMPANIONS];
    int32_t         zone_kills[MAX_ZONES];
    float           game_hour;
    int32_t         game_day;
    int32_t         flashlight_on;
    int32_t         weather;
    int32_t         sleep_deprivation;
    float           stimpak_hot_rem;
    int32_t         warheads_detonated;
    int32_t         gold_bars_taken;
    uint8_t         ending_faction;
    uint8_t         cfg_detail_dist;
    uint8_t         cfg_clock_222;
    uint8_t         pad_v10;
    float           cfg_fov;
    float           player_o2;
    ActiveChemEffect active_chems[CHEM_COUNT];
    uint32_t        chem_addiction_mask;
    float           fixer_timer;
    float           sim_time_scale;
    PlacedMine      mines[MAX_MINES];
    WorldMemory     world_mem;
    char          active_world[40];
    FnvActorStats player_stats;
    FnvInventory  inventory;
    int32_t       weapon_count;
    FnvWeaponDef  weapons[MAX_WEAPONS];
    int32_t       quest_count;
    int32_t       active_quest_idx;
    FnvQuestState quests[MAX_LOADED_QUESTS];
} FnvSaveSnapshot;

static void mkdir_p_parent(const char *file_path) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", file_path);
    char *last = strrchr(buf, '/');
    if (!last) return;
    *last = '\0';

    char *p = buf;
    char *colon = strstr(p, ":/");
    if (colon) p = colon + 2;
    else if (*p == '/') p++;

    for (; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(buf, 0755);
            *p = '/';
        }
    }
    mkdir(buf, 0755);
}

void save_slot_path(const EngineState *s, int slot_idx, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    if (slot_idx < 0 || slot_idx >= SAVE_SLOT_COUNT) slot_idx = 0;

    /* Derive directory from s->save_path so host tests (/tmp/...) & PSP (ms0:/PSP/SAVEDATA/FNVPSP000/) both work! */
    char dir[256];
    snprintf(dir, sizeof(dir), "%s", (s && s->save_path[0]) ? s->save_path : "ms0:/PSP/SAVEDATA/FNVPSP000/slot0.fnvsav");
    char *slash = strrchr(dir, '/');
    if (slash) *slash = '\0';
    else snprintf(dir, sizeof(dir), ".");

    if (slot_idx == 0) snprintf(out, out_sz, "%s/autosave.fnvsav", dir);
    else               snprintf(out, out_sz, "%s/slot%d.fnvsav", dir, slot_idx);
}

int save_slot_exists(const char *save_path) {
    if (!save_path || !*save_path) return 0;
    FILE *fp = fopen(save_path, "rb");
    if (!fp) return 0;
    FnvSaveHeader hdr;
    size_t n = fread(&hdr, 1, sizeof(hdr), fp);
    fclose(fp);
    return (n == sizeof(hdr) && hdr.magic == FNVPSP_MAGIC_SAVE && hdr.version == FNV_SAVE_VERSION);
}

static int read_slot_meta(const char *path, SaveSlotMeta *out) {
    memset(out, 0, sizeof(*out));
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    FnvSaveHeader hdr;
    size_t n = fread(&hdr, 1, sizeof(hdr), fp);
    fclose(fp);
    if (n != sizeof(hdr) || hdr.magic != FNVPSP_MAGIC_SAVE || hdr.version != FNV_SAVE_VERSION) {
        return 0;
    }
    out->occupied = 1;
    out->level = hdr.level;
    out->caps = hdr.caps;
    out->playtime_sec = hdr.playtime_sec;
    out->difficulty = hdr.difficulty;
    out->hardcore = hdr.hardcore;
    snprintf(out->cell, sizeof(out->cell), "%.39s", hdr.active_cell);
    return 1;
}

void save_refresh_metas(EngineState *s) {
    if (!s) return;
    int any = 0;
    for (int i = 0; i < SAVE_SLOT_COUNT; i++) {
        char p[300];
        save_slot_path(s, i, p, sizeof(p));
        if (read_slot_meta(p, &s->save_metas[i])) any = 1;
    }
    if (!any && save_slot_exists(s->save_path)) any = 1;
    s->has_save_slot = any;
}

int save_write_slot(const EngineState *s, const char *save_path) {
    if (!s || !save_path || !*save_path) return -1;
    mkdir_p_parent(save_path);

    FnvSaveSnapshot snap;
    memset(&snap, 0, sizeof(snap));
    snap.hdr.magic = FNVPSP_MAGIC_SAVE;
    snap.hdr.version = FNV_SAVE_VERSION;
    snap.hdr.level = s->player_stats.level;
    snap.hdr.caps = s->player_stats.caps;
    snap.hdr.playtime_sec = (uint32_t)s->playtime_sec;
    snap.hdr.difficulty = s->player_stats.difficulty;
    snap.hdr.hardcore = s->player_stats.hardcore;
    snprintf(snap.hdr.active_cell, sizeof(snap.hdr.active_cell), "%.39s", s->manifest.active_cell);

    snap.player_pos = s->player_pos;
    snap.player_yaw = s->player_yaw;
    snap.cam_yaw = s->cam_yaw;
    snap.cam_pitch = s->cam_pitch;
    snap.in_interior = s->in_interior;
    snap.current_zone = (int32_t)s->current_zone;
    snap.current_interior = (int32_t)s->current_interior;
    snap.active_world_form_id = s->active_world_form_id;
    snap.active_cell_form_id = s->active_cell_form_id;
    snap.retail_interior_loaded = s->retail_interior_loaded;
    snap.cell_stack_depth = s->cell_stack_depth;
    memcpy(snap.cell_stack, s->cell_stack, sizeof(snap.cell_stack));
    snap.active_travel_idx = s->active_travel_idx;
    snap.active_weapon_idx = s->active_weapon_idx;
    snap.player_ammo = s->player_ammo;
    snap.score_kills = s->score_kills;
    snap.radio_station = s->radio_station;
    snap.story_mask = s->story_mask;
    snap.story_mask2 = s->story_mask2;
    snap.story_mask3 = s->story_mask3;
    snap.story_mask4 = s->story_mask4;
    snap.notes_mask = s->notes_mask;
    snap.securitron_vault_state = s->securitron_vault_state;
    snap.zion_ending_choice = s->zion_ending_choice;
    snap.elijah_fate = s->elijah_fate;
    snap.divide_missile_choice = s->divide_missile_choice;
    snap.discovered_mask = s->discovered_mask;
    snap.has_platinum_chip = s->has_platinum_chip;
    snap.star_caps = s->star_caps;
    snap.caravan_wins = s->caravan_wins;
    memcpy(snap.casino_winnings, s->casino_winnings, sizeof(snap.casino_winnings));
    memcpy(snap.casino_banned, s->casino_banned, sizeof(snap.casino_banned));
    memcpy(snap.companions, s->companions, sizeof(snap.companions));
    memcpy(snap.zone_kills, s->zone_kills, sizeof(snap.zone_kills));
    snap.game_hour = s->game_hour;
    snap.game_day = s->game_day;
    snap.flashlight_on = s->flashlight_on;
    snap.weather = (int32_t)s->weather;
    snap.sleep_deprivation = s->sleep_deprivation;
    snap.stimpak_hot_rem = s->stimpak_hot_rem;
    snap.warheads_detonated = s->warheads_detonated;
    snap.gold_bars_taken = s->gold_bars_taken;
    snap.ending_faction = s->ending_faction;
    snap.cfg_detail_dist = s->cfg_detail_dist;
    snap.cfg_clock_222 = s->cfg_clock_222;
    snap.cfg_fov = s->cfg_fov;
    snap.player_o2 = s->player_o2;
    memcpy(snap.active_chems, s->active_chems, sizeof(snap.active_chems));
    snap.chem_addiction_mask = s->chem_addiction_mask;
    snap.fixer_timer = s->fixer_timer;
    snap.sim_time_scale = (s->sim_time_scale > 0.05f && s->sim_time_scale <= 2.0f) ? s->sim_time_scale : 1.0f;
    memcpy(snap.mines, s->mines, sizeof(snap.mines));
    snap.world_mem = s->world_mem;
    snprintf(snap.active_world, sizeof(snap.active_world), "%.39s", s->manifest.active_world);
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
    memset(&snap, 0, sizeof(snap));
    size_t got = fread(&snap, 1, sizeof(snap), fp);
    fclose(fp);
    if (got >= sizeof(FnvSaveHeader) && snap.hdr.magic == FNVPSP_MAGIC_SAVE &&
        snap.hdr.version != FNV_SAVE_VERSION) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                 "INCOMPATIBLE SAVE V%u (REQUIRES V%u)",
                 (unsigned)snap.hdr.version, (unsigned)FNV_SAVE_VERSION);
        s->vats.banner_timer = 5.0f;
        return -1;
    }
    if (got != sizeof(snap) || snap.hdr.magic != FNVPSP_MAGIC_SAVE || snap.hdr.version != FNV_SAVE_VERSION) {
        return -1;
    }

    s->story_mask = snap.story_mask;
    s->story_mask2 = snap.story_mask2;
    s->story_mask3 = snap.story_mask3;
    s->story_mask4 = snap.story_mask4;
    s->notes_mask = snap.notes_mask;
    s->securitron_vault_state = snap.securitron_vault_state;
    s->zion_ending_choice = snap.zion_ending_choice;
    s->elijah_fate = snap.elijah_fate;
    s->divide_missile_choice = snap.divide_missile_choice;
    for (int ni = 0; ni < s->story_note_count && ni < MAX_STORY_NOTES; ni++) {
        if (!s->story_notes[ni].is_retail_esm && s->story_notes[ni].canonical_id < NOTE_CANONICAL_COUNT) {
            s->story_notes[ni].unlocked = (s->notes_mask & (1u << s->story_notes[ni].canonical_id)) ? 1u : 0u;
        }
    }
    s->discovered_mask = snap.discovered_mask;
    s->has_platinum_chip = snap.has_platinum_chip;
    s->star_caps = snap.star_caps;
    s->caravan_wins = snap.caravan_wins;
    memcpy(s->casino_winnings, snap.casino_winnings, sizeof(snap.casino_winnings));
    memcpy(s->casino_banned, snap.casino_banned, sizeof(snap.casino_banned));
    memcpy(s->companions, snap.companions, sizeof(snap.companions));
    for (int ci = 0; ci < MAX_COMPANIONS; ci++) {
        if (s->companions[ci].gear_count < 0) s->companions[ci].gear_count = 0;
        if (s->companions[ci].gear_count > MAX_COMP_ITEMS) s->companions[ci].gear_count = MAX_COMP_ITEMS;
    }
    memcpy(s->active_chems, snap.active_chems, sizeof(snap.active_chems));
    for (int ci = 0; ci < CHEM_COUNT; ci++) {
        ActiveChemEffect *ef = &s->active_chems[ci];
        if (!ef->active || !isfinite(ef->remaining_sec) || !isfinite(ef->duration_sec) ||
            ef->remaining_sec <= 0.0f) {
            memset(ef, 0, sizeof(*ef));
        } else {
            ef->chem_id = (uint8_t)ci;
            ef->active = 1u;
            if (ef->duration_sec < 1.0f) ef->duration_sec = 1.0f;
            if (ef->duration_sec > 600.0f) ef->duration_sec = 600.0f;
            if (ef->remaining_sec > ef->duration_sec) ef->remaining_sec = ef->duration_sec;
        }
    }
    s->chem_addiction_mask = snap.chem_addiction_mask & ((1u << CHEM_COUNT) - 1u);
    s->fixer_timer = (isfinite(snap.fixer_timer) && snap.fixer_timer >= 0.0f && snap.fixer_timer <= 600.0f)
                     ? snap.fixer_timer : 0.0f;
    /* Recompute sim_time_scale strictly from sanitized chems so NaN never locks slow-mo! */
    if (s->active_chems[CHEM_TURBO].active && s->active_chems[CHEM_TURBO].remaining_sec > 0.0f) {
        s->sim_time_scale = 0.35f;
    } else if (s->active_chems[CHEM_JET].active && s->active_chems[CHEM_JET].remaining_sec > 0.0f) {
        s->sim_time_scale = 0.55f;
    } else {
        s->sim_time_scale = 1.0f;
    }
    memcpy(s->mines, snap.mines, sizeof(snap.mines));
    for (int mi = 0; mi < MAX_MINES; mi++) {
        PlacedMine *m = &s->mines[mi];
        if (!m->active || m->kind >= MINE_KIND_COUNT ||
            !isfinite(m->pos.x) || !isfinite(m->pos.y) || !isfinite(m->pos.z) ||
            !isfinite(m->arm_timer)) {
            memset(m, 0, sizeof(*m));
        } else {
            m->active = 1;
            m->armed = m->armed ? 1u : 0u;
            if (m->arm_timer < 0.0f) m->arm_timer = 0.0f;
            if (m->arm_timer > 10.0f) m->arm_timer = 10.0f;
            if (m->base_dmg < 10 || m->base_dmg > 500) m->base_dmg = 90;
        }
    }
    s->playtime_sec = (float)snap.hdr.playtime_sec;
    memcpy(s->zone_kills, snap.zone_kills, sizeof(snap.zone_kills));
    /* Restore 24h solar clock, weather, Hardcore SLP & persistent world memory BEFORE streaming! */
    s->game_hour = (snap.game_hour >= 0.0f && snap.game_hour < 24.0f) ? snap.game_hour : 9.5f;
    s->game_day = (snap.game_day >= 1) ? snap.game_day : 1;
    s->flashlight_on = snap.flashlight_on ? 1 : 0;
    s->weather = (snap.weather >= 0 && snap.weather <= 3) ? (WeatherKind)snap.weather : WEATHER_CLEAR;
    s->sleep_deprivation = snap.sleep_deprivation;
    s->stimpak_hot_rem = (snap.stimpak_hot_rem >= 0.0f && snap.stimpak_hot_rem <= 500.0f) ? snap.stimpak_hot_rem : 0.0f;
    s->warheads_detonated = snap.warheads_detonated;
    s->gold_bars_taken = snap.gold_bars_taken;
    s->ending_faction = snap.ending_faction;
    if (snap.cfg_fov >= 50.0f && snap.cfg_fov <= 90.0f) s->cfg_fov = snap.cfg_fov;
    if (snap.cfg_detail_dist <= 2) s->cfg_detail_dist = snap.cfg_detail_dist;
    s->cfg_clock_222 = snap.cfg_clock_222 ? 1u : 0u;
    s->player_o2 = (snap.player_o2 >= 0.0f && snap.player_o2 <= 100.0f) ? snap.player_o2 : 100.0f;
    s->world_mem = snap.world_mem;
    if (s->world_mem.dead_count < 0) s->world_mem.dead_count = 0;
    if (s->world_mem.dead_count > MAX_PERSIST_DEAD) s->world_mem.dead_count = MAX_PERSIST_DEAD;
    if (s->world_mem.looted_count < 0) s->world_mem.looted_count = 0;
    if (s->world_mem.looted_count > MAX_PERSIST_PROPS) s->world_mem.looted_count = MAX_PERSIST_PROPS;
    if (s->world_mem.unlocked_count < 0) s->world_mem.unlocked_count = 0;
    if (s->world_mem.unlocked_count > MAX_PERSIST_UNLOCKS) s->world_mem.unlocked_count = MAX_PERSIST_UNLOCKS;
    s->world_mem.dirty_ops = 0;
    s->cam_inited = 0;

    int saved_stack_depth = snap.cell_stack_depth;
    if (saved_stack_depth < 0) saved_stack_depth = 0;
    if (saved_stack_depth > MAX_CELL_STACK) saved_stack_depth = MAX_CELL_STACK;
    CellStackFrame saved_stack[MAX_CELL_STACK];
    memcpy(saved_stack, snap.cell_stack, sizeof(saved_stack));

    ZoneId z = (snap.current_zone >= 0 && snap.current_zone < MAX_ZONES)
               ? (ZoneId)snap.current_zone : ZONE_GOODSPRINGS;
    s->active_world_form_id = snap.active_world_form_id;
    s->active_cell_form_id  = snap.active_cell_form_id;

    if (snap.in_interior && snap.current_interior == INT_RETAIL_CELL && snap.active_cell_form_id != 0u) {
        s->current_zone = z;
        s->cell_stack_depth = 0;
        world_enter_cell_xtel(s, snap.active_cell_form_id, 0u,
                              snap.player_pos, snap.cam_yaw, 1, snap.hdr.active_cell);
        /* Restore saved recursive cell stack cleanly (replacing the 1 synthetic push) */
        s->cell_stack_depth = saved_stack_depth;
        memcpy(s->cell_stack, saved_stack, sizeof(saved_stack));
    } else if (snap.in_interior && snap.current_interior > INT_NONE && snap.current_interior <= INT_LUCKY_38) {
        s->current_zone = z;
        engine_enter_interior_id(s, (InteriorId)snap.current_interior, snap.hdr.active_cell);
        s->cell_stack_depth = saved_stack_depth;
        memcpy(s->cell_stack, saved_stack, sizeof(saved_stack));
    } else {
        engine_load_zone(s, z);
        s->active_world_form_id = snap.active_world_form_id;
        s->cell_stack_depth = saved_stack_depth;
        memcpy(s->cell_stack, saved_stack, sizeof(saved_stack));
    }

    s->player_pos = snap.player_pos;
    if (s->in_interior && s->retail_interior_loaded) {
        s->interior_floor_y = s->player_pos.y;
    }
    s->player_yaw = snap.player_yaw;
    s->cam_yaw = snap.cam_yaw;
    s->cam_pitch = snap.cam_pitch;
    if (!s->in_interior && s->open_world_active) {
        s->active_hub_idx = -1;
        if (s->active_world_form_id != 0u) world_stream_exterior_ring(s, 1);
        else world_stream_mojave_if_needed(s, 1);
    }
    s->active_travel_idx = snap.active_travel_idx;
    s->score_kills = snap.score_kills;
    s->radio_station = snap.radio_station;
    snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "%.39s", snap.active_world);
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%.39s", snap.hdr.active_cell);
    s->player_stats = snap.player_stats;
    s->inventory = snap.inventory;
    if (s->inventory.count < 0) s->inventory.count = 0;
    if (s->inventory.count > FNV_MAX_INVENTORY) s->inventory.count = FNV_MAX_INVENTORY;

    int wc = snap.weapon_count;
    if (wc > MAX_WEAPONS) wc = MAX_WEAPONS;
    if (wc > 0) {
        s->weapon_count = wc;
        memcpy(s->weapons, snap.weapons, sizeof(snap.weapons));
        s->active_weapon_idx = (snap.active_weapon_idx >= 0 && snap.active_weapon_idx < s->weapon_count)
                               ? snap.active_weapon_idx : 0;
        s->weapon = s->weapons[s->active_weapon_idx];
        s->player_ammo = snap.player_ammo;
    }
    int qc = snap.quest_count;
    if (qc > MAX_LOADED_QUESTS) qc = MAX_LOADED_QUESTS;
    if (qc > 0) {
        s->quest_count = qc;
        s->active_quest_idx = (snap.active_quest_idx >= 0 && snap.active_quest_idx < s->quest_count)
                              ? snap.active_quest_idx : 0;
        memcpy(s->quests, snap.quests, sizeof(snap.quests));
        quest_sync_active(s);
    }

    assets_apply_cell_atmosphere(s, s->manifest.active_world, s->manifest.active_cell);
    companion_teleport_near_player(s);
    assets_bind_character_models(s);
    s->mode = MODE_PLAY;
    s->paused = 0;
    s->pause_submode = 0;
    save_refresh_metas(s);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LOADED: %.24s", s->manifest.active_cell);
    s->vats.banner_timer = 1.5f;
    return 0;
}

int save_game_slot(const EngineState *s, const char *save_path) {
    return save_write_slot(s, save_path);
}

int load_game_slot(EngineState *s, const char *save_path) {
    return save_read_slot(s, save_path);
}

int save_write_index(EngineState *s, int slot_idx) {
    char p[300];
    save_slot_path(s, slot_idx, p, sizeof(p));
    int rc = save_write_slot(s, p);
    if (rc == 0) save_refresh_metas(s);
    return rc;
}

int save_read_index(EngineState *s, int slot_idx) {
    char p[300];
    save_slot_path(s, slot_idx, p, sizeof(p));
    return save_read_slot(s, p);
}

int save_autosave(EngineState *s) {
    if (!s || s->mode != MODE_PLAY) return -1;
    int rc = save_write_index(s, 0);
    if (rc == 0) s->autosave_toast_timer = 1.6f;
    return rc;
}

int save_load_latest(EngineState *s) {
    save_refresh_metas(s);
    int best = -1;
    uint32_t best_pt = 0;
    for (int i = 0; i < SAVE_SLOT_COUNT; i++) {
        if (s->save_metas[i].occupied && (best < 0 || s->save_metas[i].playtime_sec >= best_pt)) {
            best = i;
            best_pt = s->save_metas[i].playtime_sec;
        }
    }
    if (best >= 0) return save_read_index(s, best);
    return save_read_slot(s, s->save_path);
}

/* v0.16.0 Runtime Settings File (`fnv_psp.cfg`, inspired by FNV-NX fnv.toml & NVForever):
 * Persists FOV, detailGroup distance, fog preset, perf monitor & HUD preferences cleanly
 * beside Memory Stick saves without touching retail game data. */
static void runtime_cfg_path(const EngineState *s, char *out, size_t out_sz) {
    char dir[256];
    snprintf(dir, sizeof(dir), "%s", (s && s->save_path[0]) ? s->save_path : "ms0:/PSP/SAVEDATA/FNVPSP000/slot0.fnvsav");
    char *slash = strrchr(dir, '/');
    if (slash) *slash = '\0';
    else snprintf(dir, sizeof(dir), ".");
    snprintf(out, out_sz, "%s/fnv_psp.cfg", dir);
}

int cfg_save_runtime(const EngineState *s) {
    if (!s) return -1;
    char p[300];
    runtime_cfg_path(s, p, sizeof(p));
    mkdir_p_parent(p);
    FILE *fp = fopen(p, "w");
    if (!fp) return -1;
    fprintf(fp, "# Fallout: New Vegas PSP v0.23.2 Runtime Settings\n");
    fprintf(fp, "fov=%.1f\n", (double)(s->cfg_fov >= 50.0f ? s->cfg_fov : 62.0f));
    fprintf(fp, "gfx_preset=%u\n", (unsigned)s->gfx_preset);
    fprintf(fp, "detail_dist=%u\n", (unsigned)s->cfg_detail_dist);
    fprintf(fp, "clock_222=%u\n", (unsigned)s->cfg_clock_222);
    fprintf(fp, "perf_monitor=%u\n", (unsigned)s->perf_monitor);
    fprintf(fp, "hud_theme=%d\n", s->cfg.hud_theme);
    fprintf(fp, "difficulty=%u\n", (unsigned)s->player_stats.difficulty);
    fprintf(fp, "hardcore=%u\n", (unsigned)s->player_stats.hardcore);
    fclose(fp);
    return 0;
}

int cfg_load_runtime(EngineState *s) {
    if (!s) return -1;
    char p[300];
    runtime_cfg_path(s, p, sizeof(p));
    FILE *fp = fopen(p, "r");
    if (!fp) return -1;
    char line[128];
    while (fgets(line, sizeof(line), fp)) {
        float fv = 0.0f;
        int iv = 0;
        if (sscanf(line, "fov=%f", &fv) == 1 && fv >= 50.0f && fv <= 90.0f) s->cfg_fov = fv;
        else if (sscanf(line, "gfx_preset=%d", &iv) == 1 && iv >= 0 && iv <= 3) s->gfx_preset = (uint8_t)iv;
        else if (sscanf(line, "detail_dist=%d", &iv) == 1 && iv >= 0 && iv <= 2) s->cfg_detail_dist = (uint8_t)iv;
        else if (sscanf(line, "clock_222=%d", &iv) == 1) s->cfg_clock_222 = iv ? 1u : 0u;
        else if (sscanf(line, "perf_monitor=%d", &iv) == 1) s->perf_monitor = iv ? 1 : 0;
        else if (sscanf(line, "hud_theme=%d", &iv) == 1 && iv >= 0 && iv <= 2) s->cfg.hud_theme = iv;
        else if (sscanf(line, "difficulty=%d", &iv) == 1 && iv >= 0 && iv <= 2) s->player_stats.difficulty = (uint8_t)iv;
        else if (sscanf(line, "hardcore=%d", &iv) == 1) s->player_stats.hardcore = iv ? 1 : 0;
    }
    fclose(fp);
    return 0;
}
