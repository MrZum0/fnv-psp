#ifndef FNVPSP_ENGINE_TYPES_H
#define FNVPSP_ENGINE_TYPES_H

#include <stdint.h>
#ifndef _WIN32
#include <strings.h>
#endif
#include "../../common/fnvpsp_formats.h"
#include "../../fnv_decomp_bridge/fnv_decomp_bridge.h"
#include "../../psp_rust_core/include/fnv_psp_rs.h"

#define MAX_ENEMIES       32
#define MAX_PROPS         128
#define MAX_TRACERS       16
#define MAX_GRENADES      4
#define MAX_VATS_QUEUE    6
#define MAX_LOADED_QUESTS 12
#define MAX_WEAPONS       16
#define MAX_LOADED_MODELS 48
#define MAX_CELL_REFS     512
#define MAX_ASSET_MAP     512
#define MAX_FAST_CELLS    36
#define MAX_DLG_CHOICES   4
#define MAX_VENDOR_STOCK  14
#define MAX_ZONES         10
#define MAX_CAT_MODELS    16
#define MAX_CAT_TEX       12
#define SAVE_SLOT_COUNT   4

#define MOJAVE_WORLD_LIMIT 660.0f

typedef enum GameMode {
    MODE_TITLE = 0,
    MODE_PLAY  = 1,
    MODE_INTRO = 2
} GameMode;

typedef enum ZoneId {
    ZONE_GOODSPRINGS  = 0,
    ZONE_PRIMM        = 1,
    ZONE_NOVAC        = 2,
    ZONE_BOULDER_CITY = 3,
    ZONE_STRIP        = 4,
    ZONE_SIERRA_MADRE = 5,
    ZONE_ZION         = 6,
    ZONE_BIG_MT       = 7,
    ZONE_DIVIDE       = 8,
    ZONE_GUN_RUNNERS  = 9
} ZoneId;

typedef enum InteriorId {
    INT_NONE         = 0,
    INT_DOC_MITCHELL = 1,
    INT_SALOON       = 2,
    INT_VIKKI_VANCE  = 3,
    INT_THE_TOPS     = 4,
    INT_LUCKY_38     = 5
} InteriorId;

/* Story progression bitmask (Act I Main Quest + Side Quests + Act II Lucky 38) */
#define STORY_TALKED_DOC        (1u << 0)
#define STORY_LEFT_DOC          (1u << 1)
#define STORY_LEAD_PRIMM        (1u << 2)
#define STORY_LEAD_NOVAC        (1u << 3)
#define STORY_LEAD_BOULDER      (1u << 4)
#define STORY_LEAD_STRIP        (1u << 5)
#define STORY_GOT_CHIP          (1u << 6)
#define STORY_PRIMM_SHERIFF     (1u << 7)
#define STORY_BOULDER_TRUCE     (1u << 8)
#define STORY_BENNY_DEFEATED    (1u << 9)
#define STORY_DOC_SPECIALTY     (1u << 10)
#define STORY_GOODSPRINGS_ARMOR (1u << 11)
#define STORY_BOONE_BERET       (1u << 12)
#define STORY_HELIOS_POWER      (1u << 13)
#define STORY_HOUSE_CHIP        (1u << 14)
#define STORY_YESMAN_CHIP       (1u << 15)
#define STORY_BACK_SADDLE_DONE  (1u << 16)
#define STORY_RECRUIT_EASY_PETE (1u << 17)
#define STORY_RECRUIT_TRUDY     (1u << 18)
#define STORY_RUN_GOODSPRINGS   (1u << 19)
#define STORY_PRIMM_NCR_LAW     (1u << 20)
#define STORY_REPCONN_LAUNCH    (1u << 21)
#define STORY_HELIOS_ARCHIMEDES (1u << 22)
#define STORY_DAM_OR_FORT       (1u << 23)
#define STORY_SPOKE_RINGO       (1u << 24)
#define STORY_SPOKE_SUNNY       (1u << 25)

typedef enum SfxId {
    SFX_GUNSHOT  = 0,
    SFX_VATS_IN  = 1,
    SFX_VATS_OUT = 2,
    SFX_UI_TICK  = 3,
    SFX_HIT      = 4,
    SFX_STIMPAK  = 5,
    SFX_RELOAD   = 6,
    SFX_LEVELUP  = 7,
    SFX_DOOR     = 8
} SfxId;

typedef struct Vec3 {
    float x, y, z;
} Vec3;

typedef struct Aabb3 {
    Vec3 min;
    Vec3 max;
} Aabb3;

typedef struct ActorPose {
    float pelvis_y;
    float torso_pitch;
    float l_leg_pitch;
    float r_leg_pitch;
    float l_arm_pitch;
    float r_arm_pitch;
    float head_bob;
    float gun_kick;
    float death_tilt;
} ActorPose;

typedef enum AnimState {
    ANIM_IDLE = 0,
    ANIM_WALK = 1,
    ANIM_CROUCH = 2,
    ANIM_STAGGER = 3,
    ANIM_DEAD = 4,
    ANIM_AIM_FIRE = 5,
    ANIM_RELOAD = 6,
    ANIM_MELEE = 7
} AnimState;

typedef struct BakedAnimClip {
    int              loaded;
    FnvPspAnimHeader hdr;
    FnvPspBoneKey   *keys;
} BakedAnimClip;

typedef struct ControlConfig {
    int   preset;
    int   hud_theme;
    int   third_person_only; /* Always 1 */
    int   ads_enabled;       /* Always 0 */
    int   aim_assist;
    float camera_sens;
    int   invert_y;
    int   target_fps;
} ControlConfig;

typedef struct InputState {
    float move_x;
    float move_y;
    float cam_yaw_delta;
    float cam_pitch_delta;
    int   fire_held;
    int   fire_pressed;
    int   vats_pressed;
    int   jump_pressed;
    int   reload_pressed;
    int   interact_pressed;
    int   swap_weapon_pressed;
    int   stimpak_pressed;
    int   crouch_toggled;
    int   pipboy_pressed;
    int   pause_pressed;
    int   part_next;
    int   part_prev;
    int   target_next;
    int   target_prev;
    int   perf_toggle_pressed;
} InputState;

typedef struct WorldProp {
    Vec3     pos;
    Vec3     scale;
    float    yaw;
    uint32_t color;
    int      kind;          /* 0=building/wall, 1=tower, 2=boulder, 3=cactus, 4=billboard, 5=crate/safe, 6=door, 7=furniture/sign/station, 8=decor(non-solid) */
    uint8_t  style;         /* Multi-part style ID (1..16 + 17=RobCo Terminal, 18=Campfire, 19=Workbench, 20=Reloading Bench) */
    uint8_t  lock_level;    /* 0=unlocked, 1=VeryEasy(0), 2=Easy(25), 3=Avg(50), 4=Hard(75), 5=VeryHard(100) */
    uint8_t  is_owned;      /* 1 = [STEAL] owned container (Karma penalty + crime warning) */
    uint8_t  station_kind;  /* 0=none, 1=VigorTester, 2=RobCoTerminal, 3=Campfire, 4=Workbench, 5=ReloadingBench */
    int      model_idx;     /* -1 = sculpted procedural/textured, >=0 = loaded .pmdl */
    int      looted;
    uint32_t dest_cell_id;  /* for kind == 6 doors */
    uint8_t  interior_id;   /* InteriorId for kind == 6 doors */
    char     label[32];     /* door / container / building display label */
} WorldProp;

typedef struct ActorEntity {
    int           active;
    int           is_hostile;
    int           is_vendor;
    int           is_doctor;
    int           dying;
    float         death_timer;
    char          name[24];
    Vec3          pos;
    Vec3          vel;
    float         yaw;
    float         walk_phase;
    float         hit_flash_timer;
    float         stagger_timer;
    float         attack_cooldown;
    FnvActorStats stats;
    float         home_x;
    float         home_z;
    float         patrol_angle;
    int           looted;
    uint8_t       pickpocketed;
    int8_t        faction_id;    /* -1=neutral/creature, else FnvFactionId for disguise system */
    float         planted_bomb_timer; /* >0 = Shady Sands Shuffle reverse-pickpocketed live explosive! */
    int           model_idx;     /* -1 = procedural rig, >=0 = loaded character .pmdl */
    ActorPose     pose;
} ActorEntity;

typedef struct ThrownGrenade {
    int   active;
    int   exploding;
    Vec3  pos;
    Vec3  vel;
    float fuse_timer;
    float blast_timer;
    int   base_dmg;
    int   is_plasma;
} ThrownGrenade;

typedef struct BulletTracer {
    int   active;
    Vec3  a, b;
    float ttl;
    int   is_crit;
    int   from_enemy;
} BulletTracer;

typedef struct VatsQueuedShot {
    int         enemy_idx;
    FnvBodyPart part;
    int         hit_chance;
    int         ap_cost;
} VatsQueuedShot;

typedef struct VatsState {
    int            active;
    int            executing;
    int            target_idx;
    FnvBodyPart    selected_part;
    int            queue_count;
    VatsQueuedShot queue[MAX_VATS_QUEUE];
    int            exec_cursor;
    float          exec_timer;
    char           last_banner[56];
    float          banner_timer;
} VatsState;

typedef struct LoadedModel {
    int               loaded;
    char              rel_path[96];
    FnvPspModelHeader hdr;
    FnvPspVertex     *verts;
    FnvPspVertex     *rest_verts;   /* Pre-baked de-T-posed resting vertices for 0-CPU-overhead idle draw */
    FnvPspSkinWeight *skin_weights; /* Per-vertex 2-bone canonical weights (NiSkinData or smooth anatomical) */
    uint16_t         *indices;
    int               tex_slot;
    uint8_t           submesh_count;
    FnvPspSubmesh     submeshes[FNVPSP_MAX_SUBMESHES];
    int               submesh_tex[FNVPSP_MAX_SUBMESHES];
    float             bounds_min[3];
    float             bounds_max[3];
    uint8_t           is_sliver;
    uint8_t           is_tpose;
    uint8_t           has_real_skin;
} LoadedModel;

typedef struct RetailCatalog {
    char char_models[MAX_CAT_MODELS][96]; int char_count;
    char head_models[8][96];              int head_count;
    char crea_models[MAX_CAT_MODELS][96]; int crea_count;
    char arch_models[MAX_CAT_MODELS][96]; int arch_count;
    char rock_models[MAX_CAT_MODELS][96]; int rock_count;
    char prop_models[MAX_CAT_MODELS][96]; int prop_count;
    char tex_ground[MAX_CAT_TEX][96];     int tex_ground_count;
    char tex_arch[MAX_CAT_TEX][96];       int tex_arch_count;
    char tex_plaster[16][96];             int tex_plaster_count;
    char tex_floor[16][96];               int tex_floor_count;
    char tex_rock[16][96];                int tex_rock_count;
    char tex_metal[16][96];               int tex_metal_count;
    char tex_char[MAX_CAT_TEX][96];       int tex_char_count;
} RetailCatalog;

typedef struct AssetMapEntryRam {
    uint32_t form_id;
    char     rec_type[4];
    char     name[36];
    char     model_path[96];
    int32_t  stat_a;
} AssetMapEntryRam;

typedef struct FastTravelCell {
    uint32_t form_id;
    uint32_t world_form_id;
    char     name[36];
    char     world_name[28];
    int16_t  grid_x, grid_y;
    uint16_t refr_count;
    uint8_t  is_interior;
    uint8_t  zone_id;     /* ZoneId */
    uint8_t  map_x;       /* 0..100 normalized Mojave tactical map X */
    uint8_t  map_y;       /* 0..100 normalized Mojave tactical map Y */
    uint8_t  on_mojave;   /* 1 = plotted on Mojave highway map, 0 = DLC zone */
    uint32_t sky_abgr;
    uint32_t fog_abgr;
    uint32_t ground_abgr;
} FastTravelCell;

typedef struct DlgOptionRam {
    char    prompt[64];
    char    response[120];
    uint8_t skill_id;   /* 0=none, 1=Speech, 2=Guns, 3=Medicine, 4=Barter, 5=Science, 6=Repair */
    uint8_t skill_req;
    uint8_t closes;
    uint8_t action;     /* 0=none, 1=barter, 2=doc_heal, 3=reward, 4=story_beat, 5=attack_actor, 6=benny_chip */
    uint8_t story_beat; /* STORY_* bit index (0..9) to trigger when action==4 */
} DlgOptionRam;

typedef struct DialogueState {
    int          active;
    int          actor_idx;
    char         speaker[28];
    char         subtitle[128];
    float        reveal_chars;
    int          selected;
    int          option_count;
    DlgOptionRam options[MAX_DLG_CHOICES];
    int          loaded_topics;
    int          loaded_lines;
    int          loaded_qlogs;
    int          has_spoken_intro;
} DialogueState;

typedef struct BarterState {
    int              active;
    char             vendor_name[28];
    int              vendor_caps;
    int              cursor;
    int              stock_count;
    FnvInventoryItem stock[MAX_VENDOR_STOCK];
} BarterState;

typedef struct SaveSlotMeta {
    int      occupied;
    int32_t  level;
    int32_t  caps;
    uint32_t playtime_sec;
    uint8_t  difficulty;
    uint8_t  hardcore;
    char     cell[40];
} SaveSlotMeta;

typedef struct LevelUpState {
    int active;
    int page;   /* 0 = Skills, 1 = Perks */
    int cursor;
} LevelUpState;

/* v0.13.0 Core RPG Minigames: CharGen, Lockpicking, Hacking, Crafting, Pickpocketing */
typedef struct CharGenState {
    int     active;
    int     page;       /* 0=S.P.E.C.I.A.L., 1=Tag Skills (3), 2=Traits (max 2) */
    int     cursor;
    int     points_left;
    uint8_t temp_special[7];
    uint32_t temp_tag_mask;
    uint32_t temp_trait_mask;
} CharGenState;

typedef struct LockpickState {
    int   active;
    int   prop_idx;
    int   lock_level;    /* 1..5 */
    int   skill_req;     /* 0, 25, 50, 75, 100 */
    float pin_angle;     /* -90..+90 degrees */
    float sweet_spot;    /* hidden target angle -78..+78 */
    float sweet_width;   /* tolerance degrees (scales with Lockpick skill!) */
    float turn_progress; /* 0.0..1.0 cylinder rotation */
    float pin_hp;        /* 0.0..1.0 bobby pin integrity */
    float shake_timer;
    char  status_msg[48];
} LockpickState;

typedef struct HackState {
    int  active;
    int  prop_idx;
    int  difficulty;     /* 1..5 */
    int  skill_req;
    int  tries_left;
    int  cursor;         /* 0..10 (0..7 = candidate words, 8..10 = bracket tricks) */
    int  secret_idx;
    int  word_len;
    char words[8][10];
    uint8_t removed[8];
    char brackets[3][10];
    uint8_t bracket_used[3];
    char log_lines[4][40];
    int  log_count;
} HackState;

typedef struct CraftState {
    int active;
    int station_kind;    /* 3=Campfire, 4=Workbench, 5=ReloadingBench */
    int cursor;
    char status_msg[52];
} CraftState;

typedef struct PickpocketState {
    int  active;
    int  actor_idx;
    int  cursor;         /* 0=Steal Caps, 1=Steal Stimpak, 2=Steal Ammo, 3=Plant Live Grenade! */
    int  chance_pct;
    char status_msg[52];
} PickpocketState;

typedef struct WorldManifestSummary {
    int      loaded_from_disk;
    uint32_t dlc_mask;
    uint32_t plugin_count;
    uint32_t cell_count;
    uint32_t npc_count;
    uint32_t weap_count;
    uint32_t quest_count;
    uint32_t string_count;
    uint32_t pref_ref_count;
    uint32_t pref_door_count;
    uint32_t pmap_count;
    uint32_t dlg_topic_count;
    uint32_t dlg_line_count;
    uint32_t quest_log_count;
    char     active_world[40];
    char     active_cell[40];
    char     quest_titles[MAX_LOADED_QUESTS][40];
    uint32_t quest_title_count;
    int      has_custom_pmdl;
    uint32_t custom_pmdl_verts;
    uint32_t custom_pmdl_tris;
    uint32_t char_models_loaded;
    uint32_t world_models_loaded;
    uint32_t tex_clut8_count;
    uint32_t tex_mipmapped_count;
    int      has_ground_ptex;
    int      has_baked_panm;
    int      panm_decoded_real_kf;
    uint32_t vram_tex_used_bytes;
} WorldManifestSummary;

typedef struct EngineState {
    int                  running;
    GameMode             mode;
    int                  title_cursor;     /* 0=Continue/New, 1=New Game, 2=Intro */
    int                  has_save_slot;
    float                intro_timer;
    int                  intro_shot_fired;
    int                  paused;
    int                  pause_cursor;     /* 0=Resume, 1=Save Slot, 2=Load Slot, 3=Difficulty, 4=Hardcore, 5=Title */
    int                  pause_submode;    /* 0=Main Pause, 1=Save Picker, 2=Load Picker */
    int                  save_slot_cursor; /* 0=AutoSave, 1..3=Slot 1..3 */
    SaveSlotMeta         save_metas[SAVE_SLOT_COUNT];
    float                autosave_toast_timer;
    float                playtime_sec;
    float                hardcore_tick_acc;
    int                  pipboy_open;
    int                  pipboy_tab;       /* 0=STATS, 1=ITEMS, 2=DATA, 3=MAP, 4=RADIO */
    int                  pipboy_subtab;    /* STATS: 0=CND/RAD, 1=SPECIAL/SKILLS, 2=PERKS/REPUTATION */
    int                  pipboy_cursor;
    int                  radio_station;    /* 0=OFF, 1=RADIO NEW VEGAS, 2=MOJAVE MUSIC */
    int                  in_interior;
    int                  open_world_active;
    int                  active_hub_idx;
    RsStreamPlan         stream_plan;      /* ReSA-PSP-DX multi-ring streaming + distant skyline LOD plan */
    uint8_t              gfx_preset;       /* 0=LOW(45m), 1=BALANCED(60m), 2=HIGH(78m), 3=HORIZON(96m) */
    uint8_t              perf_monitor;     /* ReSA-PSP-DX live Performance Monitor HUD toggle */
    uint8_t              ammo_subtype;     /* nv-rs style live ammo subtype: STD / HP / AP / OC / MC */
    float                armor_blocked_timer;
    uint32_t             perf_props_visible;
    uint32_t             perf_props_total;
    uint32_t             perf_actors_visible;
    uint32_t             perf_cpu_us;
    Vec3                 last_stream_pos;
    Vec3                 ext_return_pos;
    float                ext_return_yaw;
    ZoneId               current_zone;
    InteriorId           current_interior;
    uint32_t             active_cell_id;
    uint32_t             story_mask;       /* STORY_* progression flags */
    uint32_t             discovered_mask;  /* Bitmask of discovered ZoneIds */
    int                  has_platinum_chip;
    int                  zone_kills[MAX_ZONES];
    float                time_sec;
    float                fps_smoothed;
    int                  frame_count;
    uint32_t             sky_abgr;
    uint32_t             fog_abgr;
    uint32_t             ground_abgr;
    char                 data_dir[256];
    char                 save_path[256];

    ControlConfig        cfg;
    WorldManifestSummary manifest;

    /* Player (strictly third-person!) */
    Vec3                 player_pos;
    float                player_vy;
    int                  player_grounded;
    float                player_yaw;
    float                player_walk_phase;
    float                player_recoil;
    float                player_hurt_flash;
    int                  player_crouching;
    int                  player_ammo;
    float                reload_timer;
    float                fire_cooldown;
    float                hit_marker_timer;
    float                ap_regen_acc;
    int                  score_kills;
    int                  stimpaks_used;
    int                  player_model_idx; /* -1 = procedural rig, >=0 = loaded Courier .pmdl */
    int                  head_model_idx;   /* -1 = sculpted head, >=0 = retail headhuman .pmdl */
    int                  world_tex_slot;   /* -1 = untextured, >=0 = wood/western building .ptex slot */
    int                  plaster_tex_slot; /* Interior plaster/stucco walls & ceiling */
    int                  floor_tex_slot;   /* Interior floorboards / carpet */
    int                  roof_tex_slot;    /* Corrugated tin roofing */
    int                  rock_tex_slot;    /* Mojave sandstone boulder texture */
    int                  fabric_tex_slot;  /* Woven rug / upholstery / blanket */
    int                  metal_tex_slot;   /* Vintage RobCo/Vault-Tec metal panels */
    int                  road_tex_slot;    /* Weathered Mojave asphalt highway */
    int                  cactus_tex_slot;  /* Ribbed desert Saguaro & foliage texture */
    int                  npc_tex_slots[6]; /* Distinct NPC archetype clothing textures */
    int                  char_tex_slot;    /* -1 = untextured, >=0 = fallback character .ptex slot */
    int                  ground_tex_slot;  /* -1 = untextured, >=0 = terrain sand ground .ptex slot */
    int                  dirt_tex_slot;    /* -1 = untextured, >=0 = 4-layer Mojave scrub/dirt splat slot */
    int                  core_models_preloaded;
    int                  cached_courier_slot;
    int                  cached_doctor_slot;
    int                  cached_settler_slot;
    int                  cached_ncr_slot;
    int                  cached_raider_slot;
    int                  cached_benny_slot;
    int                  cached_sec_slot;
    int                  cached_crea_slot;
    int                  cached_arch_slots[4];
    int                  cached_arch_count;
    int                  cached_rock_slots[4];
    int                  cached_rock_count;
    int                  cached_prop_slots[4];
    int                  cached_prop_count;
    int                  aim_target_idx;   /* Actor under reticle for FNV top-center HP bar */
    int                  stealth_state;    /* 0=HIDDEN, 1=CAUTION, 2=DANGER */
    ActorPose            player_pose;
    FnvActorStats        player_stats;
    FnvInventory         inventory;
    FnvWeaponDef         weapons[MAX_WEAPONS];
    int                  weapon_count;
    int                  active_weapon_idx;
    FnvWeaponDef         weapon;

    /* Third-person over-the-shoulder camera (NO first-person / NO ADS!) */
    float                cam_yaw;
    float                cam_pitch;
    float                cam_dist;
    Vec3                 cam_eye;
    Vec3                 cam_look;

    /* Active scene */
    WorldProp            props[MAX_PROPS];
    int                  prop_count;
    ActorEntity          enemies[MAX_ENEMIES];
    int                  enemy_count;
    BulletTracer         tracers[MAX_TRACERS];
    ThrownGrenade        grenades[MAX_GRENADES];
    VatsState            vats;
    DialogueState        dialogue;
    BarterState          barter;
    LevelUpState         levelup;
    CharGenState         chargen;
    LockpickState        lockpick;
    HackState            hack;
    CraftState           craft;
    PickpocketState      pickpocket;
    FnvQuestState        quests[MAX_LOADED_QUESTS];
    int                  quest_count;
    int                  active_quest_idx;
    FnvQuestState        quest;

    /* Faction / RPG / Authentic Quest Status Toast */
    char                 rep_toast[56];
    float                rep_toast_timer;
    char                 quest_toast_kind[24];
    char                 quest_toast_title[48];
    float                quest_toast_timer;
    FnvPspLandCell      *land_cells;
    uint32_t             land_cell_count;

    /* Streaming asset tables */
    LoadedModel          models[MAX_LOADED_MODELS];
    int                  model_count;
    RetailCatalog        catalog;
    BakedAnimClip        walk_clip;
    BakedAnimClip        idle_clip;
    BakedAnimClip        attack_clip;
    BakedAnimClip        crouch_clip;
    AnimState            player_anim_state;
    float                player_anim_blend;
    ActorPose            player_prev_pose;
    FnvPspTexHeader      ground_tex_hdr;
    uint8_t             *ground_tex_data;
    FnvPspCellRef        cell_refs[MAX_CELL_REFS];
    int                  cell_ref_count;
    AssetMapEntryRam     asset_map[MAX_ASSET_MAP];
    int                  asset_map_count;
    FastTravelCell       travel_cells[MAX_FAST_CELLS];
    int                  travel_cell_count;
    int                  active_travel_idx;
    int                  enemy_prompt_idx;
    char                 interact_prompt[48];
} EngineState;

/* Core engine API */
void engine_init_defaults(EngineState *s);
int  engine_load_data_assets(EngineState *s, const char *data_dir);
int  engine_resolve_and_load_assets(EngineState *s);
void engine_free_assets(EngineState *s);
void engine_step_simulation(EngineState *s, const InputState *in, float dt);
void engine_swap_weapon(EngineState *s);
int  engine_cycle_ammo_subtype(EngineState *s);
int  engine_cycle_armor(EngineState *s);
int  engine_cycle_helm(EngineState *s);
int  engine_consume_food_water(EngineState *s);
void engine_unlock_weapon(EngineState *s, uint32_t form_id, const char *name, const char *ammo_name,
                          int dmg, int ap, int clip, float range, float interval, int crit);
void engine_unlock_weapon_ex(EngineState *s, uint32_t form_id, const char *name, const char *ammo_name,
                             int dmg, int ap, int clip, float range, float interval, int crit, FnvWeaponClass wclass);
int  engine_attach_next_weapon_mod(EngineState *s);
int  engine_launch_grenade(EngineState *s);
void engine_update_grenades(EngineState *s, float dt);

/* v0.13.0 Minigames, CharGen, Crafting, Weapon Mods & Crime/Pickpocket/Disguise (engine_minigames.c) */
void chargen_open(EngineState *s);
void chargen_update(EngineState *s, const InputState *in);
void chargen_finalize(EngineState *s);
int  lockpick_open(EngineState *s, int prop_idx);
void lockpick_update(EngineState *s, const InputState *in, float dt);
int  hack_open(EngineState *s, int prop_idx);
void hack_update(EngineState *s, const InputState *in);
void craft_open(EngineState *s, int station_kind);
void craft_update(EngineState *s, const InputState *in);
int  craft_execute_recipe(EngineState *s, int recipe_idx);
int  craft_recipe_count(int station_kind);
void craft_recipe_info(int station_kind, int idx, char *out_name, size_t nsz,
                       char *out_req, size_t rsz, int *out_skill_id, int *out_skill_req);
void pickpocket_open(EngineState *s, int actor_idx);
void pickpocket_update(EngineState *s, const InputState *in);
int  pickpocket_attempt(EngineState *s, int option_idx);
int  crime_apply_karma(EngineState *s, int delta, const char *reason);
int  crime_active_disguise_faction(const EngineState *s);
const char *vats_melee_special_name(const FnvWeaponDef *w, int move_idx);
int  engine_use_stimpak(EngineState *s);
int  engine_use_radaway(EngineState *s);
int  engine_use_doctors_bag(EngineState *s);
int  engine_repair_active_weapon(EngineState *s);
int  engine_try_interact(EngineState *s);
int  engine_travel_to_cell(EngineState *s, int travel_idx);
void engine_load_zone(EngineState *s, ZoneId zone);
void engine_enter_interior_id(EngineState *s, InteriorId id, const char *interior_name);
void engine_enter_interior(EngineState *s, const char *interior_name);
void engine_exit_to_exterior(EngineState *s);

/* Open-world Mojave continuous terrain & seamless streaming (engine_world.c) */
int     world_is_mojave_zone(ZoneId zone);
void    world_mojave_zone_anchor(ZoneId zone, float *out_x, float *out_z);
float   world_terrain_height(const EngineState *s, float x, float z);
int     world_sample_plnd_height(const EngineState *s, float x, float z, float *out_h);
uint8_t world_terrain_splat_layer(const EngineState *s, float x, float z, float y, float slope, uint8_t road);
int     world_road_proximity(float x, float z);
void    world_stream_mojave_if_needed(EngineState *s, int force);
void    world_pos_to_map_uv(float x, float z, int *out_mx, int *out_my);

/* RPG / Barter / Level-Up / Reputation (engine_rpg.c) */
void rpg_open_barter(EngineState *s, const char *vendor_name);
int  rpg_barter_buy_selected(EngineState *s);
void rpg_barter_update(EngineState *s, const InputState *in);
void rpg_open_levelup(EngineState *s);
int  rpg_levelup_spend_skill(EngineState *s, int skill_idx);
int  rpg_levelup_pick_perk(EngineState *s, FnvPerkId perk);
void rpg_levelup_update(EngineState *s, const InputState *in);
void rpg_add_faction_rep(EngineState *s, FnvFactionId fac, int fame, int infamy);
void rpg_damage_player(EngineState *s, int raw_damage, FnvBodyPart part);

/* Save / Load Game (4 Slots + Automatic Auto-Save, engine_save.c) */
int  save_slot_exists(const char *save_path);
int  save_write_slot(const EngineState *s, const char *save_path);
int  save_read_slot(EngineState *s, const char *save_path);
void save_slot_path(const EngineState *s, int slot_idx, char *out, size_t out_sz);
void save_refresh_metas(EngineState *s);
int  save_write_index(EngineState *s, int slot_idx);
int  save_read_index(EngineState *s, int slot_idx);
int  save_autosave(EngineState *s);
int  save_load_latest(EngineState *s);

/* Audio — PSP 333 MHz Media Engine sceMp3 + Pure-Integer RAM SFX Mixer (engine_audio.c) */
void        engine_audio_init(void);
void        engine_audio_shutdown(void);
void        audio_load_catalog(const char *data_dir);
void        audio_play_sfx(SfxId sfx);
void        audio_set_radio_station(int station, const char *data_dir);
void        audio_play_voice_for_actor(const char *actor_name);
void        audio_stop_voice(void);
void        audio_render_block(int16_t *stereo_out, int frames);
void        audio_get_status(char *out_buf, size_t out_sz);
const char *audio_get_now_playing(void);
int         audio_me_active(void);

/* Video — PSP 333 MHz Media Engine sceMpeg Hardware Cutscene Engine (engine_media.c) */
void        media_init(const char *data_dir);
void        media_shutdown(void);
int         media_mpeg_ready(void);
int         media_has_intro_stream(void);
int         media_start_intro(void);
int         media_decode_intro_frame(uint16_t *rgb565_512x272);
void        media_stop_intro(void);
void        media_get_status(char *out_buf, size_t out_sz);

/* Asset streamer (engine_assets.c) */
const AssetMapEntryRam *assets_lookup_form(const EngineState *s, uint32_t form_id);
int  assets_lookup_form_disk(const EngineState *s, uint32_t form_id, AssetMapEntryRam *out);
int  assets_load_pmdl_cached(EngineState *s, const char *rel_path);
void assets_generate_anatomical_weights(LoadedModel *m);
int  assets_load_ptex_file(const char *path, FnvPspTexHeader *out_hdr, uint8_t **out_data);
void assets_load_catalogs(EngineState *s);
void assets_apply_cell_atmosphere(EngineState *s, const char *world_name, const char *cell_name);
void assets_populate_travel_defaults(EngineState *s);
int  assets_populate_cell_from_pref(EngineState *s, uint32_t cell_form_id);
void assets_bind_character_models(EngineState *s);
void assets_bind_world_models(EngineState *s);
void assets_preload_core_models(EngineState *s);

/* Dialogue (engine_dialogue.c) */
void dialogue_init(EngineState *s);
void dialogue_open_for_actor(EngineState *s, int actor_idx);
void dialogue_load_pdlg(EngineState *s, const char *pdlg_path,
                        const uint8_t *str_blob, const uint32_t *str_offsets,
                        uint32_t str_count, uint32_t str_blob_sz);
void dialogue_select_option(EngineState *s, int choice_idx);
void dialogue_update(EngineState *s, const InputState *in, float dt);
const char *dialogue_skill_name(uint8_t skill_id);
int  dialogue_player_skill_value(const FnvActorStats *st, uint8_t skill_id);

/* Input */
void engine_input_poll_defaults(ControlConfig *cfg);
void engine_input_load_config(ControlConfig *cfg, const char *cfg_path);

/* V.A.T.S. */
void engine_vats_toggle(EngineState *s);
void engine_vats_cycle_target(EngineState *s, int dir);
void engine_vats_cycle_part(EngineState *s, int dir);
void engine_vats_queue_or_execute(EngineState *s);
void engine_vats_update(EngineState *s, float dt);

/* Lightweight Physics / Havok Replacement */
Aabb3 physics_prop_aabb(const WorldProp *p);
void  physics_resolve_actor_props(Vec3 *pos, float radius, const WorldProp *props, int prop_count);
void  physics_step_vertical(float *y, float *vy, int *grounded, int jump_req, float dt);
void  physics_step_vertical_on_terrain(float *y, float *vy, int *grounded, int jump_req, float ground_y, float dt);
int   physics_ray_hits_aabb(Vec3 origin, Vec3 dir, float max_t, const Aabb3 *box, float *out_t);
int   physics_has_los(Vec3 a, Vec3 b, const WorldProp *props, int prop_count);

/* Skeletal Pose, Multi-Clip .panm State Machine & PSP VFPU 2-Bone LBS Skinning (engine_anim.c) */
int  anim_load_panm(BakedAnimClip *clip, const char *path);
int  anim_load_state_clips(EngineState *s, const char *data_dir);
void anim_free_clip(BakedAnimClip *clip);
void anim_sample_clip(ActorPose *out, const BakedAnimClip *clip, float phase_rad, float recoil);
void anim_blend_pose(ActorPose *dst, const ActorPose *a, const ActorPose *b, float t);
void anim_eval_pose(ActorPose *out, AnimState st, float phase, float recoil,
                    float stagger, float death_t, float time_sec);
void anim_build_humanoid_bones(const LoadedModel *m, const ActorPose *pose, int has_gun,
                               float bone_mats[FNVPSP_SKIN_BONES][16],
                               Vec3 *out_l_wrist, Vec3 *out_r_wrist);
void anim_vfpu_skin_mesh(const FnvPspVertex *src, const FnvPspSkinWeight *weights,
                         FnvPspVertex *dst, uint32_t count,
                         const float bone_mats[FNVPSP_SKIN_BONES][16]);

/* Quest State Machine */
void quest_init_defaults(EngineState *s);
void quest_on_story_beat(EngineState *s, uint32_t story_bit);
void quest_on_enemy_killed(EngineState *s);
void quest_on_named_kill(EngineState *s, const char *enemy_name);
void quest_on_looted_crate(EngineState *s);
void quest_sync_active(EngineState *s);
void quest_hydrate_log_entry(EngineState *s, uint32_t form_id, uint16_t is_obj, const char *text);
int  quest_target_hub(const EngineState *s);
int  quest_target_zone(const EngineState *s);

/* Math helpers */
float engine_dist3(Vec3 a, Vec3 b);
float engine_wrap_angle(float a);

#ifdef TARGET_PSP
void engine_input_read_psp(const ControlConfig *cfg, InputState *out);
void engine_gfx_init(void);
void engine_gfx_shutdown(void);
void engine_gfx_render_frame(const EngineState *s);
int  engine_gfx_upload_ptex_lru(const char *tag, const FnvPspTexHeader *hdr, const uint8_t *pix);
void engine_gfx_ensure_surface_textures(EngineState *s);
void engine_gfx_reset_tex_cache(void);
void engine_ui_draw_hud(const EngineState *s);
#endif

#endif /* FNVPSP_ENGINE_TYPES_H */
