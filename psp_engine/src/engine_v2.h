#ifndef FNV_ENGINE_V2_H
#define FNV_ENGINE_V2_H

#include "fnvpsp_v2.h"
#include "fnv_decomp_bridge.h"
#include "fnv_psp_rs.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Fallout: New Vegas PSP (`fnv-psp` v2) — Clean-Slate Modular Engine State
 * Strictly Third-Person Only | Boot-First Frame 0 | Retail-Data-First
 * ============================================================================ */

/* Boot sequence stage IDs (for deterministic Frame-0-first verification) */
enum {
    BOOT_STAGE_GFX_INIT = 1,
    BOOT_STAGE_FRAME0   = 2,
    BOOT_STAGE_CONFIG   = 3,
    BOOT_STAGE_VFS      = 4,
    BOOT_STAGE_EDRAM_ME = 5,
    BOOT_STAGE_AV       = 6,
    BOOT_STAGE_AUDIO    = 7,
    BOOT_STAGE_WORLD    = 8,
    BOOT_STAGE_DONE     = 9
};

/* Game modes */
enum {
    MODE_BOOT         = 0,
    MODE_NO_DATA_DIAG = 1,
    MODE_TITLE        = 2,
    MODE_CUTSCENE     = 3,
    MODE_CHARGEN      = 4,
    MODE_PLAY         = 5,
    MODE_VATS         = 6,
    MODE_PIPBOY       = 7,
    MODE_DIALOGUE     = 8,
    MODE_PAUSE        = 9,
    MODE_MINIGAME     = 10,
    MODE_COMP_WHEEL   = 11,
    MODE_WAIT_MENU    = 12,
    MODE_ENDING       = 13
};

/* Minigame kinds */
enum {
    MG_NONE      = 0,
    MG_LOCKPICK  = 1,
    MG_HACK      = 2,
    MG_CRAFT     = 3,
    MG_BLACKJACK = 4,
    MG_ROULETTE  = 5,
    MG_SLOTS     = 6,
    MG_CARAVAN   = 7
};

/* Radio stations (6 authentic stations + Off = 9 Dynamic Scores) */
enum {
    RADIO_OFF          = 0,
    RADIO_NEW_VEGAS    = 1,
    RADIO_MOJAVE_MUSIC = 2,
    RADIO_BLACK_MTN    = 3,
    RADIO_MYSTERIOUS   = 4,
    RADIO_SIERRA_MADRE = 5,
    RADIO_COUNT        = 6
};

/* Dynamic context music scores */
enum {
    SCORE_TITLE    = 0,
    SCORE_MOJAVE   = 1,
    SCORE_INTERIOR = 2,
    SCORE_COMBAT   = 3,
    SCORE_DEAD_MNY = 4,
    SCORE_ZION     = 5,
    SCORE_BIG_MT   = 6,
    SCORE_DIVIDE   = 7,
    SCORE_ENDING   = 8,
    SCORE_COUNT    = 9
};

/* Weather kinds */
enum {
    WEATHER_CLEAR = 0,
    WEATHER_DUST  = 1,
    WEATHER_RAIN  = 2,
    WEATHER_ASH   = 3
};

/* Abstracted PSP button bitmask (matches SceCtrlButtons on PSP & host tests) */
enum {
    PAD_BTN_SELECT   = 0x000001u,
    PAD_BTN_START    = 0x000008u,
    PAD_BTN_UP       = 0x000010u,
    PAD_BTN_RIGHT    = 0x000020u,
    PAD_BTN_DOWN     = 0x000040u,
    PAD_BTN_LEFT     = 0x000080u,
    PAD_BTN_LTRIGGER = 0x000100u,
    PAD_BTN_RTRIGGER = 0x000200u,
    PAD_BTN_TRIANGLE = 0x001000u,
    PAD_BTN_CIRCLE   = 0x002000u,
    PAD_BTN_CROSS    = 0x004000u,
    PAD_BTN_SQUARE   = 0x008000u
};

typedef struct PadSnapshot {
    uint32_t buttons;
    uint32_t pressed;
    float    lx; /* -1..+1 analog nub X */
    float    ly; /* -1..+1 analog nub Y */
} PadSnapshot;

typedef struct InputActions {
    float move_x, move_z;
    float cam_yaw, cam_pitch;
    int   fire;
    int   fire_pressed;
    int   vats;
    int   vats_pressed;
    int   interact;
    int   reload;
    int   jump;
    int   crouch;
    int   pipboy;
    int   pause;
    int   wait_btn;
    int   perf_toggle;
    int   first_person_allowed; /* ALWAYS 0 (hard invariant) */
    int   ads_allowed;          /* ALWAYS 0 (hard invariant) */
} InputActions;

typedef struct EngineCfg {
    float   fog_near;
    float   fog_far;
    float   fov;
    uint8_t preset;         /* 0=Perf, 1=Balanced, 2=Quality */
    uint8_t hud_theme;      /* 0=Amber, 1=Green, 2=Blue, 3=White */
    uint8_t control_preset; /* 0=Mojave Classic, 1=Shooter D-Pad, 2=Southpaw */
    uint8_t cpu_222;
    uint8_t edram_4mb_prx;  /* Default 0 (CFW-safe); restart required on toggle */
    uint8_t me_mist;
    uint8_t radio_vol;
    uint8_t voice_vol;
    uint8_t sfx_vol;
    uint8_t music_vol;
} EngineCfg;

/* Mounted .ppak / .pvpk virtual pack reader */
typedef struct MountedPack {
    char           path[256];
    Fnv2PackHeader hdr;
    Fnv2PackEntry *entries;
    void          *fp;         /* Persistent open FILE* handle (closed on unmount!) */
    int            is_sidecar;
} MountedPack;

typedef struct PakVfs {
    char        base_dir[256];
    char        sidecar_dir[256];
    MountedPack packs[FNV2_MAX_PACK_FILES];
    uint32_t    pack_count;
} PakVfs;

/* Active runtime world cell & actors */
#define MAX_CELL_REFS     384u
#define MAX_CELL_ACTORS    48u
#define MAX_CELL_COLTRIS 2048u

typedef struct WorldActor {
    int      active;
    uint32_t form_id;
    uint32_t base_form_id;
    uint32_t model_id;
    uint32_t txst_override_id;
    float    pos[3];
    float    home_pos[3];
    float    yaw;
    float    hp, max_hp;
    float    dt;
    float    anim_time;
    float    attack_cd;
    uint8_t  hostile;
    uint8_t  dead;
    uint8_t  essential;
    uint8_t  is_creature;
    uint8_t  voice_type_id;
    uint8_t  schedule_state; /* 0=patrol, 1=work, 2=sleep */
    char     name[32];
} WorldActor;

/* Dialogue runtime choice */
typedef struct DialOption {
    char     text[64];
    uint8_t  skill_id;
    uint8_t  skill_req;
    uint16_t action_id;
    uint32_t next_node;
    uint32_t info_form_id;
} DialOption;

typedef struct DialogueState {
    int        open;
    uint32_t   speaker_form_id;
    uint32_t   node_id;
    char       speaker_name[32];
    char       npc_line[180];
    DialOption opts[5];
    int        opt_count;
    int        selected;
} DialogueState;

/* V.A.T.S. state */
typedef struct VatsState {
    int     active;
    int     target_actor;
    uint8_t selected_limb;
    int     queued_count;
    uint8_t queued_limbs[6];
    int     hit_chance[FNV2_LIMB_COUNT];
    int     executing;
    float   exec_timer;
} VatsState;

/* Minigame runtime state */
typedef struct MinigameState {
    int      kind;
    int      active;
    int      cursor;
    int      difficulty;
    int      result; /* 0=ongoing, 1=win, -1=fail */
    int      bet_caps;
    int      player_score;
    int      dealer_score;
    int      attempts_left;
    float    pin_angle;
    float    sweet_spot;
    int      pin_durability;
    uint8_t  secret_idx;
    uint8_t  word_tried[4];
    char     hack_words[4][8];
    uint32_t target_ref_id;
    int      caravan_lanes[3];
    int      opp_lanes[3];
    char     status_msg[64];
} MinigameState;

/* Main Engine State */
typedef struct EngineV2 {
    int                mode;
    int                prev_mode;
    int                exit_requested;
    int                is_self_test_fixture;
    uint32_t           edram_bytes;
    uint32_t           me_mode; /* 0=AV-HW, 1=MIST+VME+AV */
    uint32_t           frame_count;
    float              dt_sec;
    float              fps_smoothed;
    uint32_t           perf_frame_us;
    uint32_t           perf_cpu_us;
    uint32_t           perf_vis_refs;
    uint32_t           perf_tot_refs;
    int                perf_monitor;

    /* Boot diagnostic console lines (visible on Frame 0!) */
    char               boot_log[12][64];
    int                boot_log_count;
    char               save_dir[256];
    char               toast_msg[80];
    float              toast_timer;

    EngineCfg          cfg;
    PakVfs             vfs;
    Fnv2WorldIndexHeader world_idx;

    /* Loaded retail tables (from catalog.pitm / story.psto / world_markers.pmrk / voice_index.pvox) */
    Fnv2ItemRec       *items;    uint32_t item_count;
    Fnv2RaceRec       *races;    uint32_t race_count;
    Fnv2NpcRec        *npcs;     uint32_t npc_count;
    Fnv2QuestRec      *quests_db;uint32_t quests_db_count;
    Fnv2DialRec       *dials_db; uint32_t dials_db_count;
    Fnv2NoteRec       *notes_db; uint32_t notes_db_count;
    Fnv2MarkerRec      markers[FNV2_MAX_MARKERS];
    uint32_t           marker_count;
    Fnv2VoiceIndexHeader voice_hdr;
    int                voice_index_loaded;

    /* Active cell & terrain */
    uint32_t           current_cell_id;
    uint32_t           current_world_id;
    Fnv2CellHeader     cell_hdr;
    Fnv2CellRef        cell_refs[MAX_CELL_REFS];
    uint32_t           cell_ref_count;
    Fnv2LandHeader     land_hdr;
    float              land_heights[FNV2_LAND_GRID_DIM * FNV2_LAND_GRID_DIM];
    int                has_land;
    Fnv2ColTri         col_tris[MAX_CELL_COLTRIS];
    uint32_t           col_tri_count;

    WorldActor         actors[MAX_CELL_ACTORS];
    uint32_t           actor_count;

    /* Player transform, camera, movement, swimming, day/night */
    float              player_pos[3];
    float              player_vel[3];
    float              player_yaw;
    float              player_pitch;
    int                player_grounded;
    int                player_crouching;
    int                player_swimming;
    float              player_o2; /* 0..100 */
    float              cam_pos[3];
    float              cam_look[3];
    float              cam_dist;
    float              time_of_day; /* 0..24h */
    uint32_t           day_count;
    uint8_t            weather_kind;
    uint8_t            radio_station;
    uint8_t            music_score;
    uint8_t            ending_choice;
    uint8_t            story_flags;
    uint8_t            active_hum_comp; /* 0xFF = none */
    uint8_t            active_non_comp; /* 0xFF = none */
    int                pipboy_tab;      /* 0=STATS, 1=ITEMS, 2=DATA */
    int                pipboy_sub;      /* DATA: 0=Quests, 1=Map, 2=Notes, 3=Radio */
    int                pipboy_cursor;
    int                menu_cursor;
    int                chargen_page;    /* 0=SPECIAL, 1=TagSkills, 2=Traits */
    int                wait_hours;
    float              cutscene_timer;
    int                ending_slide;
    int                pending_restart_edram;
    int                nearby_ref_idx;
    int                nearby_actor_idx;
    char               interact_prompt[64];
    int                interact_is_steal;
    uint32_t           rng_state;
    int                diagnostic_room_active;
    int                edram_prx_requested;
    FnvRsCellCoord     stream_ring[9];
    uint32_t           stream_ring_count;
    uint32_t           frustum_culled_refs;

    InputActions       actions;
    uint32_t           prev_buttons;

    /* RPG / Combat / Dialogue / Companions / Minigames / World Memory */
    Fnv2PlayerStats    stats;
    Fnv2Inventory      inv;
    Fnv2WeaponState    weapon;
    Fnv2QuestRuntime   quests[FNV2_MAX_QUEST_SLOTS];
    uint16_t           quest_count;
    uint32_t           notes_unlocked[FNV2_MAX_NOTES_UNLOCK];
    uint16_t           notes_count;
    uint8_t            markers_discovered[FNV2_MAX_MARKERS / 8u];
    Fnv2CompanionState companions[FNV2_COMP_COUNT];
    Fnv2WorldMem       world_mem;
    DialogueState      dialogue;
    VatsState          vats;
    MinigameState      minigame;

    /* Audio & Cutscene runtime status */
    uint32_t           last_voice_form_id;
    uint32_t           radio_dj_counter;
    uint32_t           audio_sfx_played;
    uint32_t           audio_voice_played;
    float              radio_track_timer;
    int                voice_ducking;
    int                cutscene_active;
    char               cur_radio_track[64];
    char               audio_status[64];
} EngineV2;

/* Core (`core/`) */
typedef void (*BootStageHook)(int stage_id);
void     engine_set_boot_stage_hook(BootStageHook fn);
void     engine_boot_log(EngineV2 *e, const char *msg);
int      engine_boot_sequence(EngineV2 *e, const char *argv0);
void     engine_toast(EngineV2 *e, const char *msg);

void     config_defaults(EngineCfg *cfg);
int      config_load(EngineCfg *cfg, const char *path);
int      config_save(const EngineCfg *cfg, const char *path);

int      pak_vfs_mount(PakVfs *vfs, const char *argv0, const char *extra_sidecar_dir);
int      pak_vfs_read_record(const PakVfs *vfs, uint32_t kind, uint32_t key,
                             void **out_buf, uint32_t *out_sz);
int      pak_vfs_read_range(const PakVfs *vfs, uint32_t pack_id, uint32_t offset, uint32_t size,
                            void **out_buf);
int      pak_vfs_read_file(const PakVfs *vfs, const char *rel_path,
                           void **out_buf, uint32_t *out_sz);
void     pak_vfs_unmount(PakVfs *vfs);

uint32_t edram_me_init(const EngineCfg *cfg);
void     edram_me_shutdown(void);
uint32_t edram_me_get_bytes(void);
const char *edram_me_label(void);
void     edram_me_apply_clock(int cpu_222);

void     input_poll_pad(EngineV2 *e, PadSnapshot *out);
void     input_map_frame(EngineV2 *e, const PadSnapshot *pad);

void     world_mem_set_flag(Fnv2WorldMem *wm, uint32_t ref_fid, uint8_t flag_bit);
uint8_t  world_mem_get_flag(const Fnv2WorldMem *wm, uint32_t ref_fid);
int      save_v2_write(const EngineV2 *e, int slot);
int      save_v2_read(EngineV2 *e, int slot);

/* Gfx (`gfx/`) */
void     gfx_init(uint32_t edram_bytes);
void     gfx_set_vram_limit(uint32_t edram_bytes);
void     gfx_shutdown(void);
void     gfx_draw_boot_console(const EngineV2 *e);
void     gfx_render_frame(EngineV2 *e);
int      gfx_texpool_acquire(EngineV2 *e, uint32_t tex_id);
void     gfx_texpool_reset(uint32_t edram_bytes);
uint32_t gfx_texpool_used_bytes(void);
uint32_t gfx_texpool_total_bytes(void);
uint32_t gfx_texpool_slot_count(void);
int      gfx_mesh_acquire(EngineV2 *e, uint32_t model_id);
void     gfx_mesh_draw(EngineV2 *e, int slot, uint32_t txst_override_id,
                       const float pos[3], const float rot[3], float scale,
                       float anim_t, int is_char);
void     gfx_terrain_draw(EngineV2 *e);
void     gfx_sky_draw(const EngineV2 *e);
void     gfx_hud_draw(const EngineV2 *e);
void     gfx_pipboy_draw(const EngineV2 *e);

/* World (`world/`) */
int      world_init(EngineV2 *e);
int      world_load_diagnostic_room(EngineV2 *e);
int      world_enter_cell(EngineV2 *e, uint32_t cell_form_id, const float spawn[3], float yaw);
int      world_trigger_xtel_door(EngineV2 *e, const Fnv2CellRef *door_ref);
void     world_step_frame(EngineV2 *e, float dt);
void     world_camera_update(EngineV2 *e, float dt);
void     world_physics_step(EngineV2 *e, float dt);
void     world_ai_step(EngineV2 *e, float dt);
void     world_advance_time(EngineV2 *e, float hours);

/* Gameplay (`gameplay/`) */
void     gameplay_init(EngineV2 *e);
void     gameplay_sync_weapon(EngineV2 *e);
void     gameplay_step(EngineV2 *e, float dt);
void     gameplay_chargen_apply(EngineV2 *e);
int      gameplay_grant_perk(EngineV2 *e, uint32_t perk_id);
int      gameplay_install_implant(EngineV2 *e, uint32_t implant_id);
void     gameplay_fire_weapon(EngineV2 *e);
void     gameplay_vats_toggle(EngineV2 *e);
void     gameplay_vats_queue_limb(EngineV2 *e, uint8_t limb);
void     gameplay_vats_execute(EngineV2 *e);
void     gameplay_interact(EngineV2 *e);
void     gameplay_open_dialogue(EngineV2 *e, uint32_t speaker_fid, const char *name);
void     gameplay_dialogue_choose(EngineV2 *e, int opt_idx);
int      gameplay_recruit_companion(EngineV2 *e, uint32_t comp_id);
void     gameplay_companion_wheel(EngineV2 *e, int slice);
void     gameplay_start_minigame(EngineV2 *e, int kind, int diff, uint32_t ref_id);
void     gameplay_minigame_input(EngineV2 *e, int action);
const Fnv2ItemRec *gameplay_find_item(const EngineV2 *e, uint32_t form_id);
void     gameplay_set_quest_stage(EngineV2 *e, uint32_t quest_fid, uint16_t stage, int completed);

/* Audio & Cutscenes (`audio/`) */
int      audio_init(EngineV2 *e);
void     audio_shutdown(void);
void     audio_step(EngineV2 *e, float dt);
void     audio_set_radio_station(EngineV2 *e, uint8_t station);
int      audio_play_voice_formid(EngineV2 *e, uint32_t info_form_id, uint8_t fallback_vt);
void     audio_play_sfx(int sfx_id);
int      media_play_cutscene(EngineV2 *e, const char *stem);
void     media_step_cutscene(EngineV2 *e, float dt);

#ifdef __cplusplus
}
#endif

#endif /* FNV_ENGINE_V2_H */
