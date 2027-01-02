#ifndef FNVPSP_ENGINE_TYPES_H
#define FNVPSP_ENGINE_TYPES_H

#include <stdint.h>
#ifndef _WIN32
#include <strings.h>
#endif
#include "../../common/fnvpsp_formats.h"
#include "../../fnv_decomp_bridge/fnv_decomp_bridge.h"
#include "../../psp_rust_core/include/fnv_psp_rs.h"
#include "engine_me.h"

#define MAX_ENEMIES       32
#define MAX_PROPS         512
#define MAX_TRACERS       16
#define MAX_GRENADES      4
#define MAX_VATS_QUEUE    6
#define MAX_LOADED_QUESTS 64
#define MAX_WEAPONS       48
#define MAX_LOADED_MODELS 192
#define MAX_CELL_REFS     512
#define MAX_ASSET_MAP     512
#define MAX_FAST_CELLS      192
#define MAX_RETAIL_DOORS    128
#define MAX_DLG_CHOICES     8
#define MAX_STORY_NOTES     32
#define MAX_VENDOR_STOCK    14
#define MAX_ZONES           10
#define MAX_CAT_MODELS      32
#define MAX_CAT_TEX         16
#define SAVE_SLOT_COUNT     4
#define MAX_COMPANIONS      8
#define MAX_CASINOS         5
#define MAX_PERSIST_DEAD    256
#define MAX_PERSIST_PROPS   256
#define MAX_PERSIST_UNLOCKS 128
#define MAX_CELL_STACK      8
#define MAX_CELL_LIGHTS     32
#define MAX_LOD_CHUNKS      32
#define MAX_MINES           16
#define MAX_COMP_ITEMS      12

#define FNV_GB_UNIT_SCALE   (1.0f / 70.0f)
#define FNV_GB_CELL_M       (4096.0f / 70.0f) /* 58.514286m per Gamebryo exterior cell */
#define MOJAVE_WORLD_LIMIT  3600.0f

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
    INT_LUCKY_38     = 5,
    INT_RETAIL_CELL  = 6  /* Dynamically streamed retail FalloutNV.esm XTEL interior cell! */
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

/* v0.14.0 Side Quests, Vaults & Companion Loyalty progression bitmask (`story_mask2`) */
#define STORY2_VOLARE_DONE      (1u << 0)
#define STORY2_STILL_DARK_DONE  (1u << 1)
#define STORY2_BEYOND_BEEF_DONE (1u << 2)
#define STORY2_GI_BLUES_DONE    (1u << 3)
#define STORY2_BOUNTY_NEPHI     (1u << 4)
#define STORY2_BOUNTY_VIOLET    (1u << 5)
#define STORY2_BOUNTY_COOK      (1u << 6)
#define STORY2_OH_MY_PAPA_DONE  (1u << 7)
#define STORY2_LEGEND_STAR_DONE (1u << 8)
#define STORY2_VAULT3_DONE      (1u << 9)
#define STORY2_VAULT11_DONE     (1u << 10)
#define STORY2_VAULT19_DONE     (1u << 11)
#define STORY2_VAULT22_DONE     (1u << 12)
#define STORY2_VAULT34_DONE     (1u << 13)
#define STORY2_COMP_BOONE_Q     (1u << 14)
#define STORY2_COMP_EDE_Q       (1u << 15)
#define STORY2_COMP_VERONICA_Q  (1u << 16)
#define STORY2_COMP_CASS_Q      (1u << 17)
#define STORY2_COMP_ARCADE_Q    (1u << 18)
#define STORY2_COMP_RAUL_Q      (1u << 19)
#define STORY2_COMP_LILY_Q      (1u << 20)
#define STORY2_COMP_REX_Q       (1u << 21)

/* v0.16.0 Act III Hoover Dam Finale, 5-DLC Campaigns & GRA Challenges (`story_mask3`) */
#define STORY3_HOOVER_NCR       (1u << 0)
#define STORY3_HOOVER_LEGION    (1u << 1)
#define STORY3_HOOVER_HOUSE     (1u << 2)
#define STORY3_HOOVER_YESMAN    (1u << 3)
#define STORY3_DM_SPEAKER_OFF   (1u << 4)
#define STORY3_DM_VAULT_DONE    (1u << 5)
#define STORY3_HH_ZION_DONE     (1u << 6)
#define STORY3_OWB_MOBIUS_DONE  (1u << 7)
#define STORY3_LR_WARHEAD_DONE  (1u << 8)
#define STORY3_LR_ULYSSES_DONE  (1u << 9)
#define STORY3_GRA_CHALL_1      (1u << 10) /* 1-Star: Kill 5 enemies with Guns/Melee */
#define STORY3_GRA_CHALL_2      (1u << 11) /* 2-Star: Kill a Deathclaw/Super Mutant/Boss */
#define STORY3_GRA_CHALL_3      (1u << 12) /* 3-Star: Complete a DLC or Hoover Dam finale */

/* v0.19.0 Deep Story Integration, Nipton, Novac Detective, Fort Vault & DLC Branching (`story_mask4`) */
#define STORY4_NIPTON_SPOKE_OLIVER (1u << 0)  /* Oliver Swanick lottery encounter */
#define STORY4_NIPTON_VULPES_MET   (1u << 1)  /* Vulpes Inculta Cold, Cold Heart speech */
#define STORY4_NIPTON_REPORTED_NCR (1u << 2)  /* Reported Nipton atrocities to Ranger Ghost */
#define STORY4_NIPTON_VULPES_SLAIN (1u << 3)  /* Executed Vulpes Inculta at Nipton */
#define STORY4_BEAGLE_RESCUED      (1u << 4)  /* Spoke with Deputy Beagle in Primm */
#define STORY4_BOONE_BILL_OF_SALE  (1u << 5)  /* Found Jeannie May's Bill of Sale in Novac safe */
#define STORY4_JEANNIE_EXPOSED     (1u << 6)  /* Exposed Jeannie May to Craig Boone (One for My Baby) */
#define STORY4_SWANK_CONVINCED     (1u << 7)  /* Convinced Swank to disarm Benny's guards at The Tops */
#define STORY4_BENNY_FLED_FORT     (1u << 8)  /* Benny escaped The Tops to Caesar's Fort */
#define STORY4_MARK_OF_CAESAR      (1u << 9)  /* Received Mark of Caesar safe passage */
#define STORY4_CAESAR_MET          (1u << 10) /* Spoke with Caesar inside Caesar's Pavilion */
#define STORY4_VAULT_UPGRADED      (1u << 11) /* Upgraded Securitron Mk II Army beneath The Fort */
#define STORY4_VAULT_DESTROYED     (1u << 12) /* Destroyed Securitron Vault for Caesar */
#define STORY4_CHRISTINE_MET       (1u << 13) /* Decoded Christine Royce's hand signals (Dead Money) */
#define STORY4_ELIJAH_TRAPPED      (1u << 14) /* Trapped Father Elijah inside Sierra Madre Vault */
#define STORY4_ELIJAH_DEFEATED     (1u << 15) /* Defeated Father Elijah in Sierra Madre Vault */
#define STORY4_ZION_CRUSH_LEGS     (1u << 16) /* Sided with Joshua Graham to crush White Legs */
#define STORY4_ZION_EVAC_DANIEL    (1u << 17) /* Sided with Daniel to evacuate the Sorrows */
#define STORY4_MOBIUS_SPARED       (1u << 18) /* Spared Dr. Mobius in Big MT Forbidden Zone */
#define STORY4_DIVIDE_DISARMED     (1u << 19) /* ED-E sacrificed to disarm Divide ICBMs */
#define STORY4_DIVIDE_STRUCK_LEG   (1u << 20) /* Struck Caesar's Legion with Divide ICBMs */
#define STORY4_DIVIDE_STRUCK_NCR   (1u << 21) /* Struck NCR I-15 with Divide ICBMs */
#define STORY4_DIVIDE_STRUCK_BOTH  (1u << 22) /* Struck both NCR & Legion with Divide ICBMs */
#define STORY4_DOC_MED_SUPPLIES    (1u << 23) /* Passed Doc Mitchell [Medicine 25] clinic check */

/* 12 Canonical Collectible Story Notes & Holotapes (`notes_mask` bits 0..11) */
typedef enum CanonicalNoteId {
    NOTE_MOJAVE_ORDER     = 0,
    NOTE_CEMETERY_CLUE    = 1,
    NOTE_BEAGLE_TAPE      = 2,
    NOTE_NIPTON_WARNING   = 3,
    NOTE_BILL_OF_SALE     = 4,
    NOTE_BENNY_NOTE       = 5,
    NOTE_MARK_OF_CAESAR   = 6,
    NOTE_HOUSE_DOSSIER    = 7,
    NOTE_VERA_TAPE        = 8,
    NOTE_SURVIVALIST_LOG  = 9,
    NOTE_MOBIUS_BROADCAST = 10,
    NOTE_ULYSSES_LOG      = 11,
    NOTE_CANONICAL_COUNT  = 12
} CanonicalNoteId;

typedef struct StoryNoteRam {
    uint8_t  unlocked;
    uint8_t  is_terminal;
    uint8_t  is_retail_esm;
    uint8_t  canonical_id; /* 0..11 built-in canonical note, 255 = retail ESM NOTE/TERM */
    uint32_t form_id;
    char     title[40];
    char     body[220];
} StoryNoteRam;

typedef enum WeatherKind {
    WEATHER_CLEAR        = 0,
    WEATHER_DUST_STORM   = 1, /* Mojave amber dust storm + wind particles + tighter fog */
    WEATHER_ZION_RAIN    = 2, /* Honest Hearts dynamic Zion canyon rainstorm */
    WEATHER_SIERRA_CLOUD = 3  /* Dead Money Sierra Madre crimson toxic cloud */
} WeatherKind;

typedef struct EndingSlideState {
    int   active;
    int   slide_idx;
    int   slide_count;
    uint8_t faction; /* 1=NCR, 2=Legion, 3=House, 4=Yes Man */
    char  titles[6][44];
    char  bodies[6][196];
} EndingSlideState;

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

/* All 8 Iconic Fallout: New Vegas Companions (1 Humanoid + 1 Non-Humanoid active rule!) */
typedef enum CompanionId {
    COMP_BOONE    = 0, /* Craig Boone — Novac (Spotter perk, Sniper Rifle) */
    COMP_EDE      = 1, /* ED-E — Primm (Enhanced Sensors perk, Zap Laser, non-humanoid) */
    COMP_VERONICA = 2, /* Veronica Santangelo — 188/Boulder Rd (Scribe Assistant, Power Fist) */
    COMP_CASS     = 3, /* Rose of Sharon Cassidy — Mojave Outpost (Whiskey Rose, Caravan Shotgun) */
    COMP_ARCADE   = 4, /* Arcade Gannon — Freeside (Better Healing, Plasma Defender) */
    COMP_RAUL     = 5, /* Raul Tejada — Black Mountain (Regular Maintenance, .44 Revolver) */
    COMP_LILY     = 6, /* Lily Bowen — Jacobstown (Stealth Girl, Vertibird Blade) */
    COMP_REX      = 7  /* Rex — Freeside (Search and Mark, Cyberdog Bite, non-humanoid) */
} CompanionId;

typedef struct CompanionMember {
    uint8_t id;
    uint8_t recruited;      /* 1 = currently in Courier's active party */
    uint8_t unlocked;       /* 1 = met & eligible to re-recruit */
    uint8_t is_nonhuman;    /* 1 = ED-E or Rex (fills non-humanoid slot) */
    uint8_t waiting;        /* Wheel: 0=Follow, 1=Stay/Wait */
    uint8_t aggressive;     /* Wheel: 1=Aggressive, 0=Passive */
    uint8_t use_melee;      /* Wheel: 0=Ranged, 1=Melee */
    uint8_t keep_distance;  /* Wheel: 0=Close, 1=Keep Distance */
    uint8_t loyalty_stage;  /* 0=none, 1=started, 2=completed personal quest! */
    int32_t hp;
    int32_t hp_max;
    int32_t dt;
    int32_t base_dmg;
    Vec3    pos;
    float   yaw;
    float   walk_phase;
    float   attack_cd;
    int     model_idx;
    ActorPose pose;
    /* v0.23.0 Companion Inventory & Auto-Equip Sharing */
    FnvInventoryItem gear[MAX_COMP_ITEMS];
    int              gear_count;
    int              equipped_armor_dt;
    int              equipped_weap_dmg;
    char             equipped_weap_name[28];
} CompanionMember;

typedef struct CompanionWheelState {
    int active;
    int comp_id;     /* CompanionId (0..7) */
    int slice;       /* 0..7 radial command slice */
    int trade_mode;  /* 1 = [L] Trade Gear sub-panel open */
    int trade_cursor;
    int trade_side;  /* 0 = Courier -> Companion, 1 = Companion -> Courier */
    char status_msg[52];
} CompanionWheelState;

typedef struct ActiveChemEffect {
    uint8_t chem_id;
    uint8_t active;
    uint16_t pad;
    float   remaining_sec;
    float   duration_sec;
} ActiveChemEffect;

typedef struct PlacedMine {
    int     active;
    uint8_t kind;        /* FnvMineKind (0=Frag, 1=Pulse, 2=Bottlecap) */
    uint8_t armed;       /* 1 once arm_timer reaches 0 */
    uint8_t hostile_own; /* 0 = Courier-placed, 1 = enemy-placed */
    uint8_t pad;
    Vec3    pos;
    float   arm_timer;
    float   blast_timer;
    int     base_dmg;
} PlacedMine;

/* Playable Casino Games (Blackjack, Roulette, Slots) + 3-Lane Caravan Card Game! */
typedef enum CasinoGameKind {
    CASINO_NONE      = 0,
    CASINO_BLACKJACK = 1,
    CASINO_ROULETTE  = 2,
    CASINO_SLOTS     = 3,
    CASINO_CARAVAN   = 4
} CasinoGameKind;

typedef struct CasinoState {
    int   active;
    int   kind;             /* CasinoGameKind */
    int   casino_id;        /* 0=Vikki&Vance, 1=AtomicWrangler, 2=Tops, 3=Gomorrah, 4=UltraLuxe */
    char  venue_name[32];
    int   bet;
    int   phase;            /* 0=betting, 1=playing, 2=round_over */
    /* Blackjack */
    uint8_t p_cards[8]; int p_cnt;
    uint8_t d_cards[8]; int d_cnt;
    /* Roulette */
    int   roulette_bet_type; /* 0=Red, 1=Black, 2=Even, 3=Odd, 4=1-12, 5=Single # */
    int   roulette_pick_num; /* 0..36 */
    int   roulette_result;   /* 0..36 */
    /* Slots */
    uint8_t reels[3];        /* 0=Cherry, 1=Orange, 2=Bell, 3=Cap, 4=BAR, 5=777 */
    /* 3-Lane Caravan Card Game (values 1..10, 11=J, 12=Q, 13=K) */
    uint8_t p_hand[8];  int p_hand_cnt;
    int     p_cursor;        /* Selected hand card */
    int     p_lane_sel;      /* Target lane 0..2 */
    int     p_lane_val[3];   /* Total score of player's 3 caravans */
    int8_t  p_lane_dir[3];   /* 0=any, +1=asc, -1=desc */
    int     p_lane_last[3];  /* Last number card played */
    int     ai_lane_val[3];  /* Opponent's 3 caravans */
    int     ai_lane_last[3];
    char    banner[64];
} CasinoState;

typedef enum MusicContext {
    MUS_CTX_TITLE         = 0,
    MUS_CTX_MOJAVE        = 1,
    MUS_CTX_INTERIOR      = 2,
    MUS_CTX_COMBAT        = 3,
    MUS_CTX_DEAD_MONEY    = 4,
    MUS_CTX_HONEST_HEARTS = 5,
    MUS_CTX_OWB           = 6,
    MUS_CTX_LONESOME_ROAD = 7,
    MUS_CTX_ENDING        = 8,
    MUS_CTX_COUNT         = 9
} MusicContext;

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

typedef struct CellStackFrame {
    uint32_t cell_form_id;
    uint32_t world_form_id;
    Vec3     return_pos;
    float    return_yaw;
    uint8_t  was_interior;
    uint8_t  zone_id;
    uint8_t  interior_id;
    uint8_t  pad;
    char     cell_name[40];
} CellStackFrame;

typedef struct WorldProp {
    Vec3     pos;
    Vec3     scale;
    Vec3     col_offset;    /* Local-space OBB center X/Z & base Y offset for un-centered raw-scale props */
    float    yaw;
    float    rot_x;
    float    rot_z;
    float    raw_scale;     /* Gamebryo XSCL when use_raw_scale == 1 */
    uint32_t color;
    int      kind;          /* 0=building/wall, 1=tower, 2=boulder, 3=cactus, 4=billboard, 5=crate/safe, 6=door, 7=furniture/sign/station, 8=decor(non-solid) */
    uint8_t  style;         /* Multi-part style ID (1..16 + 17=RobCo Terminal, 18=Campfire, 19=Workbench, 20=Reloading Bench) */
    uint8_t  lock_level;    /* 0=unlocked, 1=VeryEasy(0), 2=Easy(25), 3=Avg(50), 4=Hard(75), 5=VeryHard(100) */
    uint8_t  is_owned;      /* 1 = [STEAL] owned container (Karma penalty + crime warning) */
    uint8_t  station_kind;  /* 0=none, 1=VigorTester, 2=RobCoTerminal, 3=Campfire, 4=Workbench, 5=ReloadingBench */
    uint8_t  use_raw_scale; /* 1 = render loaded .pmdl at true Gamebryo 1/70m scale without box-squashing */
    uint8_t  is_interior_shell; /* 1 = walkable concave interior kit shell (skip solid cube collision!) */
    uint16_t txst_submesh_slot; /* Submesh slot overridden by txst_tex_slot */
    int      txst_tex_slot; /* >=0 = retail TXST diffuse .ptex override slot, -1 = none */
    int      model_idx;     /* -1 = sculpted procedural/textured, >=0 = loaded .pmdl */
    int      looted;
    uint32_t ref_form_id;   /* Original FalloutNV.esm REFR FormID (0 for procedural props) */
    uint32_t base_form_id;  /* Original FalloutNV.esm base STAT/CONT/DOOR FormID */
    uint32_t persist_key;   /* Deterministic FNV-1a or FormID key for RAM & Save v12 persistence */
    uint32_t dest_cell_id;  /* for kind == 6 doors */
    uint32_t dest_world_id; /* XTEL destination worldspace FormID (0 for interiors) */
    Vec3     dest_pos;      /* XTEL arrival coordinates (metric) */
    float    dest_yaw;      /* XTEL arrival yaw (radians) */
    uint8_t  dest_is_interior;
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
    uint32_t      ref_form_id;        /* Original FalloutNV.esm ACHR/ACRE FormID (0 for procedural actors) */
    uint32_t      base_form_id;       /* Original FalloutNV.esm NPC_/CREA FormID */
    uint32_t      persist_key;        /* Deterministic FNV-1a or FormID key for persistent deaths */
    int           model_idx;          /* -1 = procedural rig, >=0 = loaded character .pmdl */
    int           head_model_idx;     /* >=0 = RACE head .pmdl */
    int           hair_model_idx;     /* >=0 = HAIR .pmdl */
    int           hat_model_idx;      /* >=0 = equipped hat/helmet .pmdl */
    int           weap_model_idx;     /* >=0 = equipped retail weapon .pmdl */
    int           txst_tex_slot;      /* >=0 = TXST outfit texture override (e.g. Vault 21!) */
    uint16_t      txst_submesh_slot;  /* Submesh slot for txst_tex_slot */
    int           face_tex_slot;      /* >=0 = RACE/NPC face .ptex slot */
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
    FnvPspVertex     *flat_verts;   /* Non-indexed flat GU_TRIANGLES stream (PSP Survival Guide: zero GU_INDEX_16BIT stalls!) */
    uint32_t          flat_vert_count;
    FnvPspSkinWeight *skin_weights; /* Per-vertex 2-bone canonical weights (NiSkinData or smooth anatomical) */
    FnvPspHwSkinVertex *hw_skin_verts; /* v0.23.0 GE GU_WEIGHT_8BIT | GU_WEIGHTS(8) 16-byte aligned buffer */
    uint16_t         *indices;
    int               tex_slot;
    uint8_t           submesh_count;
    FnvPspSubmesh     submeshes[FNVPSP_MAX_SUBMESHES];
    int               submesh_tex[FNVPSP_MAX_SUBMESHES];
    uint32_t          submesh_flat_first[FNVPSP_MAX_SUBMESHES];
    uint32_t          submesh_flat_count[FNVPSP_MAX_SUBMESHES];
    float             bounds_min[3];
    float             bounds_max[3];
    float             arm_drop_rad;  /* Exact measured arm rotation (rad) from mesh vertices (0 for arms-down!) */
    float             torso_width;   /* Measured core torso width (prevents giant wide Hulk scaling!) */
    uint8_t           is_sliver;
    uint8_t           is_tpose;
    uint8_t           has_real_skin;
    uint8_t           has_alpha;
    uint8_t           submesh_alpha_mask; /* Legacy low-8 bitmask */
    uint16_t          submesh_alpha_mask16;
    uint16_t          submesh_double_sided_mask;
    uint8_t           is_interior_shell;
    uint8_t           has_havok;
    float             havok_min[3];
    float             havok_max[3];
    uint32_t          last_used_frame; /* LRU eviction timestamp */
} LoadedModel;

typedef struct RetailCatalog {
    char char_models[MAX_CAT_MODELS][96]; int char_count;
    char head_models[8][96];              int head_count;
    char crea_models[MAX_CAT_MODELS][96]; int crea_count;
    char arch_models[MAX_CAT_MODELS][96]; int arch_count;
    char rock_models[MAX_CAT_MODELS][96]; int rock_count;
    char prop_models[MAX_CAT_MODELS][96]; int prop_count;
    char weap_models[16][96];             int weap_count;
    char flora_models[16][96];            int flora_count;
    char furn_models[16][96];             int furn_count;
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
    char     txst_diffuse_path[96];
    uint16_t txst_submesh_slot;
    uint16_t voice_type_id;
    char     head_path[96];
    char     hair_path[96];
    char     hat_path[96];
    uint32_t armor_form_id;
    uint32_t weapon_form_id;
    uint32_t race_form_id;
    uint16_t flags;
} AssetMapEntryRam;

typedef struct RetailDoorRam {
    uint32_t src_ref_form_id;
    uint32_t src_cell_form_id;
    uint32_t dst_cell_form_id;
    uint32_t dst_world_form_id;
    float    src_pos[3];
    float    dst_pos[3];
    float    dst_yaw;
    uint8_t  dst_is_interior;
    char     dst_name[36];
} RetailDoorRam;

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
    uint8_t  is_retail_marker; /* 1 = loaded directly from retail ESM world_markers.pmrk */
    float    world_x;     /* Projected 2.4km Mojave X for retail ESM markers */
    float    world_z;     /* Projected 2.4km Mojave Z for retail ESM markers */
    uint32_t sky_abgr;
    uint32_t fog_abgr;
    uint32_t ground_abgr;
} FastTravelCell;

typedef struct DlgOptionRam {
    char    prompt[68];
    char    response[220];
    uint8_t skill_id;    /* 0=none, 1..13 all original FNV skills */
    uint8_t skill_req;
    uint8_t closes;
    uint8_t action;      /* 0=none, 1=barter, 2=doc_heal, 3=reward, 4=story_beat, 5=attack_actor, 6=benny_chip,
                            7=chargen, 8=recruit_comp, 9=story2_beat, 10=casino, 11=story3_beat, 12=story4_beat,
                            13=goto_node, 14=securitron_vault_action, 15=elijah_vault_action */
    uint8_t story_beat;  /* STORY_* / STORY2_* / STORY3_* / STORY4_* bit index or sub-action */
    uint8_t next_node;   /* Multi-turn dialogue branch node to display on selection (0 = stay/close) */
    uint8_t note_unlock; /* 0=none, 1..12 unlocks CanonicalNoteId (note_unlock - 1) */
    uint8_t pad;
    uint32_t info_form_id; /* Optional retail ESM INFO FormID for exact 1:1 voice-line playback! */
} DlgOptionRam;

typedef struct DialogueState {
    int          active;
    int          actor_idx;
    int          node_id;        /* Multi-turn conversation tree node (0=root, 1..7=follow-up branches) */
    int          station_dialog; /* 0=NPC actor, 9=Securitron Vault Terminal, 10=Elijah Vault Terminal */
    char         speaker[28];
    char         subtitle[240];
    float        reveal_chars;
    int          selected;
    int          option_count;
    DlgOptionRam options[MAX_DLG_CHOICES];
    int          loaded_topics;
    int          loaded_lines;
    int          loaded_qlogs;
    int          loaded_speaker_lines;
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

typedef struct WaitState {
    int  active;
    int  hours;          /* 1..24 in-game hours to wait */
    char msg[56];
} WaitState;

typedef struct WorldMemory {
    uint32_t dead_keys[MAX_PERSIST_DEAD];
    float    dead_hours[MAX_PERSIST_DEAD]; /* total Mojave hours when slain (72h generic respawn) */
    uint8_t  dead_perm[MAX_PERSIST_DEAD];  /* 1 = named boss/NPC (permanent), 0 = generic (72h respawn) */
    int32_t  dead_count;
    uint32_t looted_keys[MAX_PERSIST_PROPS];
    int32_t  looted_count;
    uint32_t unlocked_keys[MAX_PERSIST_UNLOCKS];
    int32_t  unlocked_count;
    int32_t  dirty_ops;                    /* RAM <-> AutoSave flush cadence counter */
} WorldMemory;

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
    uint32_t story_note_count;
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

#define MAX_UI_LOADING_SCREENS 8

typedef struct UiSpriteSlot {
    int      tex_slot;
    uint16_t src_w;
    uint16_t src_h;
    uint16_t tex_w;
    uint16_t tex_h;
} UiSpriteSlot;

typedef struct UiSpriteBank {
    UiSpriteSlot title_logo;
    UiSpriteSlot title_bg;
    UiSpriteSlot loading[MAX_UI_LOADING_SCREENS];
    int          loading_count;
    UiSpriteSlot pipboy_frame;
    UiSpriteSlot vaultboy_limbs;
    UiSpriteSlot hud_frame;
    UiSpriteSlot crosshair;
    UiSpriteSlot lockpick_dial;
    UiSpriteSlot terminal_frame;
} UiSpriteBank;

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
    int                  pipboy_data_subtab;/* DATA: 0=QUESTS, 1=NOTES & HOLOTAPES */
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
    uint32_t             perf_frame_us_cur;  /* v0.16.0: Frame-time spike telemetry (mojave-ci / FNV-NX) */
    uint32_t             perf_frame_us_max;
    uint32_t             perf_culled_props;  /* Props dropped by Rust 6-plane frustum + detailGroup */
    uint32_t             perf_hw_skinned_draws; /* v0.23.0 GE 8-bone hardware skinned draws per frame */
    FnvPspPointLight     cell_lights[MAX_CELL_LIGHTS]; /* Active retail ESM LIGH point lights */
    int                  cell_light_count;
    FnvPspLodEntry       lod_chunks[MAX_LOD_CHUNKS];   /* Active retail distant landscape LODs */
    int                  lod_model_slots[MAX_LOD_CHUNKS]; /* Preloaded model slots (-1=unloaded, -2=missing) */
    int                  lod_chunk_count;
    ActiveChemEffect     active_chems[CHEM_COUNT];
    uint32_t             chem_addiction_mask; /* Bitmask of FnvChemId addictions */
    float                fixer_timer;         /* >0 suppresses withdrawal penalties */
    float                sim_time_scale;      /* 1.0 normal, 0.55 Jet, 0.35 Turbo */
    PlacedMine           mines[MAX_MINES];
    float                muzzle_flash_timer;  /* Drives dynamic GU_LIGHT3 gunfire flash */
    float                blast_flash_timer;   /* Drives dynamic GU_LIGHT3 grenade/mine blast flash */
    Vec3                 blast_flash_pos;
    float                cfg_fov;            /* Runtime fnv_psp.cfg FOV (55..85, default 62) */
    uint8_t              cfg_detail_dist;    /* 0=SHORT, 1=NORMAL, 2=FAR clutter/flora detailGroup */
    uint8_t              cfg_clock_222;      /* 0=333 MHz max, 1=222 MHz PSP Survival Guide test clock */
    uint32_t             retail_marker_count;/* Retail ESM XMRK markers loaded from world_markers.pmrk */
    uint32_t             retail_door_count;  /* Retail ESM XTEL teleport doors in world_doors.pdr */
    RetailDoorRam        retail_doors[MAX_RETAIL_DOORS];
    int                  retail_door_ram_count;
    uint32_t             active_retail_cell_id;
    uint32_t             active_world_form_id;  /* Active WRLD FormID (0x000DA726 WastelandNV, DLCs, or 0 for interiors) */
    uint32_t             active_cell_form_id;   /* Active CELL FormID for retail XTEL interior/exterior tracking */
    int                  retail_interior_loaded;/* 1 when retail cell_refs.pref populated the active interior */
    int                  retail_interior_missing_arch; /* 1 when retail cell_refs had 0 loaded .pmdl meshes -> keep room shell visible! */
    float                interior_floor_y;      /* Active interior floor elevation in meters (0.0 for procedural rooms) */
    Vec3                 interior_shell_origin; /* Origin of procedural/fallback interior room shell */
    int                  has_retail_cell_spans; /* 1 when v2 cell_refs.pref has indexed spans */
    uint32_t             zone_world_form_ids[MAX_ZONES]; /* Resolved WRLD FormID per ZoneId */
    uint32_t             model_lru_tick;        /* Monotonic LRU counter for assets_load_pmdl_cached() */
    CellStackFrame       cell_stack[MAX_CELL_STACK]; /* Recursive interior->interior->exterior XTEL stack */
    int                  cell_stack_depth;
    int                  streamed_cell_gx;
    int                  streamed_cell_gy;
    uint32_t             streamed_world_form_id;
    int                  land_tile_slots[9];    /* 3x3 baked 1-pass land_tiles .ptex VRAM slots */
    int                  player_swimming;    /* 1 when swimming in Mojave / Zion / Hoover water plane */
    float                player_o2;          /* 0..100 underwater oxygen breath meter */
    float                mon_regen_acc;      /* Monocyte Breeder / Rad Child HP regen accumulator */
    Vec3                 last_stream_pos;
    Vec3                 ext_return_pos;
    float                ext_return_yaw;
    ZoneId               current_zone;
    InteriorId           current_interior;
    uint32_t             active_cell_id;
    uint32_t             story_mask;       /* STORY_* progression flags */
    uint32_t             story_mask2;      /* STORY2_* v0.14.0 side quests, Vaults & loyalty flags */
    uint32_t             story_mask3;      /* STORY3_* v0.16.0 Act III Hoover Dam, 5-DLC & GRA flags */
    uint32_t             story_mask4;      /* STORY4_* v0.19.0 deep story arcs, Nipton, Fort Vault & DLC choices */
    uint32_t             notes_mask;       /* Bitmask of unlocked CanonicalNoteId (0..11) */
    uint8_t              securitron_vault_state; /* 0=untouched, 1=upgraded Mk II, 2=destroyed */
    uint8_t              zion_ending_choice;     /* 0=none, 1=crush White Legs, 2=evacuate w/ Daniel */
    uint8_t              elijah_fate;            /* 0=none, 1=trapped in Vault, 2=defeated */
    uint8_t              divide_missile_choice;  /* 0=none, 1=disarmed ED-E, 2=Legion, 3=NCR, 4=Both */
    StoryNoteRam         story_notes[MAX_STORY_NOTES];
    int                  story_note_count;
    uint32_t             discovered_mask;  /* Bitmask of discovered ZoneIds */
    int                  has_platinum_chip;
    int                  star_caps;        /* Sunset Sarsaparilla Star Bottle Caps (Legend of the Star!) */
    int                  caravan_wins;
    int32_t              casino_winnings[MAX_CASINOS];
    uint8_t              casino_banned[MAX_CASINOS];
    int                  zone_kills[MAX_ZONES];
    float                time_sec;
    float                game_hour;        /* 0.0..24.0 Mojave 24-hour solar clock (starts 9.5 = 09:30 AM) */
    int32_t              game_day;         /* Mojave calendar day counter (starts Day 1) */
    int                  flashlight_on;    /* Pip-Boy 3000 warm amber wrist flashlight toggle */
    WeatherKind          weather;          /* v0.16.0: 4-state Mojave & DLC dynamic weather */
    float                weather_timer;
    float                weather_intensity;
    int32_t              sleep_deprivation;/* Hardcore SLP (0..1000) */
    float                stimpak_hot_rem;  /* Hardcore delayed Stimpak Heal-over-Time HP remaining */
    float                stimpak_hot_acc;
    float                collar_timer;     /* Dead Money Bomb Collar danger timer (0..10s) */
    int32_t              warheads_detonated; /* Lonesome Road Divide Warheads blown up */
    int32_t              gold_bars_taken;  /* Dead Money Sierra Madre Vault gold bars */
    uint8_t              ending_faction;   /* 0=none, 1=NCR, 2=Legion, 3=House, 4=Yes Man */
    EndingSlideState     ending_ui;
    float                fps_smoothed;
    int                  frame_count;
    uint32_t             sky_abgr;
    uint32_t             fog_abgr;
    uint32_t             ground_abgr;
    char                 data_dir[256];
    char                 sidecar_dir[256]; /* Hybrid UMD ms0:/PSP/GAME/FNVPSP/data fallback */
    char                 boot_dir[256];    /* Derived absolute <argv0_dir>/data on PSP */
    char                 save_path[256];
    int                  stale_v1_detected;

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
    int                  player_txst_tex_slot;     /* >=0 = Vault 21 / equipped armor TXST diffuse override */
    uint16_t             player_txst_submesh_slot; /* Submesh slot for player_txst_tex_slot */
    int                  head_model_idx;   /* -1 = sculpted head, >=0 = retail headhuman .pmdl */
    int                  head_old_tex_slot;/* Authentic headhumanold.ptex for Doc Mitchell (Vita FNV lesson) */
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
    int                  cached_gecko_slot;
    int                  cached_deathclaw_slot;
    int                  cached_scorp_slot;
    int                  cached_mutant_slot;
    int                  cached_ghoul_slot;
    int                  cached_joshua_slot;
    int                  cached_ulysses_slot;
    int                  cached_ghost_slot;
    int                  cached_thinktank_slot;
    int                  cached_eyebot_slot;
    int                  cached_cyberdog_slot;
    int                  cached_arch_slots[6];
    int                  cached_arch_count;
    int                  cached_rock_slots[4];
    int                  cached_rock_count;
    int                  cached_prop_slots[4];
    int                  cached_prop_count;
    int                  cached_weap_slots[8]; /* 0=pistol,1=rifle,2=shotgun,3=laser,4=sniper,5=melee,6=unarmed,7=smg */
    int                  cached_flora_slots[4];
    int                  cached_flora_count;
    int                  cached_furn_slots[6];
    int                  cached_furn_count;
    UiSpriteBank         ui_sprites;       /* v0.22.0 Retail textures/interface GU_SPRITES bank */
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
    int                  cam_inited;
    Vec3                 cam_smooth_eye;
    Vec3                 cam_smooth_look;
    float                cam_fire_zoom;
    float                player_aim_timer;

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
    WaitState            wait_ui;
    WorldMemory          world_mem;
    CompanionMember      companions[MAX_COMPANIONS];
    CompanionWheelState  comp_wheel;
    CasinoState          casino;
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
    FnvPspAssetMapEntry *pmap_table;       /* Full sorted world_assets.pmap RAM cache (1 bulk fread!) */
    uint32_t             pmap_table_count;
    FastTravelCell       travel_cells[MAX_FAST_CELLS];
    int                  travel_cell_count;
    int                  active_travel_idx;
    int                  enemy_prompt_idx;
    char                 interact_prompt[48];
} EngineState;

/* Core engine API & Boot-First Contract (v0.22.0) */
#define BOOT_STAGE_GFX_INIT 1
#define BOOT_STAGE_FRAME0   2
#define BOOT_STAGE_ASSETS   3

void engine_set_boot_hook(void (*fn)(int stage));
void engine_set_boot_argv0(EngineState *s, const char *argv0);
int  engine_derive_boot_data_dir(const char *argv0, char *out_dir, size_t out_sz);
void engine_boot_sequence(EngineState *s, const char *override_data_dir);
void engine_gfx_draw_boot_frame(const char *stage_msg, int pct);
uint32_t engine_gfx_get_boot_frame_count(void);
int      engine_gfx_get_last_boot_pct(void);
void     engine_gfx_reset_boot_frame_stats(void);
int  assets_resolve_file_path(const EngineState *s, const char *rel_path, char *out_path, size_t out_sz);
void assets_set_boot_ptxt_cache(const uint8_t *blob, const uint32_t *offsets,
                                uint32_t count, uint32_t blob_sz);
void assets_close_disk_handles(void);
uint32_t assets_get_disk_open_count(void);
uint32_t assets_get_pmdl_probe_count(void);
void     assets_reset_io_counters(void);
void audio_set_sidecar_dir(const char *sidecar_dir);
void media_set_sidecar_dir(const char *sidecar_dir);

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
int  engine_can_fast_travel(const EngineState *s);
int  engine_travel_to_cell(EngineState *s, int travel_idx);
int  world_is_animal_calm(const EngineState *s, const ActorEntity *e);
int  world_actor_is_robot(const ActorEntity *e);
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
void    world_stream_exterior_ring(EngineState *s, int force);
void    world_enter_cell_xtel(EngineState *s, uint32_t dst_cell_id, uint32_t dst_world_id,
                              Vec3 dst_pos, float dst_yaw, int dst_is_interior, const char *label);
int     world_pop_cell_stack(EngineState *s);
int     world_sample_plnd_height_for_world(const EngineState *s, uint32_t world_form_id,
                                           float x, float z, float *out_h);
void    world_pos_to_map_uv(float x, float z, int *out_mx, int *out_my);

/* v0.15.0 Day/Night Cycle, Wait Menu & Persistent World State Memory (RAM + Save v7) */
float    world_total_hours(const EngineState *s);
void     engine_format_clock(const EngineState *s, char *out, size_t out_sz);
uint32_t world_entity_key(int loc_id, const char *label, int ordinal);
int      world_actor_is_named_permanent(const char *name);
void     world_mem_mark_dead(EngineState *s, uint32_t key, const char *name);
int      world_mem_is_dead(const EngineState *s, uint32_t key);
void     world_mem_mark_looted(EngineState *s, uint32_t key);
int      world_mem_is_looted(const EngineState *s, uint32_t key);
void     world_mem_mark_unlocked(EngineState *s, uint32_t key);
int      world_mem_is_unlocked(const EngineState *s, uint32_t key);
void     wait_open(EngineState *s);
int      wait_execute(EngineState *s, int hours);
void     wait_update(EngineState *s, const InputState *in);

/* v0.16.0 Weather, DLC Hazards, Act III Ending Slideshow & Runtime fnv_psp.cfg */
const char *world_weather_name(WeatherKind w);
void        world_cycle_weather(EngineState *s);
void        world_update_weather_and_hazards(EngineState *s, float dt);
void        quest_on_story3_beat(EngineState *s, uint32_t story3_bit);
void        ending_open(EngineState *s, uint8_t faction);
void        ending_update(EngineState *s, const InputState *in);
int         cfg_load_runtime(EngineState *s);
int         cfg_save_runtime(const EngineState *s);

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
void rpg_damage_player_explosive(EngineState *s, int raw_damage);
int  rpg_use_or_equip_inventory_item(EngineState *s, int inv_idx);

/* v0.23.0 Chems, Addiction, Stealth Boy & Proximity Landmines (engine_chems.c) */
const char *chem_name(FnvChemId chem);
const char *mine_name(FnvMineKind kind);
int         chem_use(EngineState *s, FnvChemId chem);
void        chem_step(EngineState *s, float real_dt);
void        chem_clear_addictions(EngineState *s);
int         chem_is_active(const EngineState *s, FnvChemId chem);
float       chem_damage_multiplier(const EngineState *s);
float       chem_dr_bonus(const EngineState *s);
float       chem_carry_bonus(const EngineState *s);
int         chem_str_bonus(const EngineState *s);
int         chem_end_bonus(const EngineState *s);
int         chem_per_bonus(const EngineState *s);
int         chem_ap_bonus(const EngineState *s);
int         chem_dt_bonus(const EngineState *s);
int         mine_place(EngineState *s, FnvMineKind kind);
void        mine_update(EngineState *s, float dt);
int         mine_try_disarm(EngineState *s);

/* Save / Load Game (4 Slots + Automatic Auto-Save, engine_save.c) */
int  save_slot_exists(const char *save_path);
int  save_write_slot(const EngineState *s, const char *save_path);
int  save_read_slot(EngineState *s, const char *save_path);
int  save_game_slot(const EngineState *s, const char *save_path);
int  load_game_slot(EngineState *s, const char *save_path);
void save_slot_path(const EngineState *s, int slot_idx, char *out, size_t out_sz);
void save_refresh_metas(EngineState *s);
int  save_write_index(EngineState *s, int slot_idx);
int  save_read_index(EngineState *s, int slot_idx);
int  save_autosave(EngineState *s);
int  save_load_latest(EngineState *s);

/* Audio — PSP 333 MHz Media Engine sceMp3 (All Base+DLC Music, 6 Radio Stations + DJs, All 65k+ Voice Lines via voice_index.pvox) */
void         engine_audio_init(void);
void         engine_audio_shutdown(void);
void         audio_load_catalog(const char *data_dir);
void         audio_play_sfx(SfxId sfx);
void         audio_set_radio_station(int station, const char *data_dir);
void         audio_set_music_context(MusicContext ctx);
MusicContext audio_get_music_context(void);
void         audio_skip_track(void);
void         audio_play_voice_for_info(uint32_t info_form_id, const char *actor_name);
void         audio_play_voice_for_actor(const char *actor_name);
void         audio_play_cutscene_mp3(const char *full_path);
void         audio_stop_voice(void);
int          audio_lookup_voice_by_info(uint32_t info_form_id, char *out_rel, size_t out_sz);
int          audio_lookup_voice_by_role(int role_id, uint32_t index, char *out_rel, size_t out_sz);
int          audio_actor_to_voice_role(const char *actor_name);
uint32_t     audio_get_total_voice_lines(void);
uint32_t     audio_get_total_music_tracks(void);
int          audio_get_station_track_count(int station);
int          audio_get_context_track_count(MusicContext ctx);
const char  *audio_get_last_voice_rel(void);
void         audio_render_block(int16_t *stereo_out, int frames);
void         audio_get_status(char *out_buf, size_t out_sz);
const char  *audio_get_now_playing(void);
int          audio_me_active(void);

/* Video — PSP 333 MHz Media Engine sceMpeg Hardware Cutscene Engine (engine_media.c) */
void        media_init(const char *data_dir);
void        media_shutdown(void);
int         media_mpeg_ready(void);
int         media_has_intro_stream(void);
int         media_start_intro(void);
int         media_decode_intro_frame(uint16_t *rgb565_512x272);
void        media_stop_intro(void);
void        media_get_status(char *out_buf, size_t out_sz);
int         media_open_cutscene(const EngineState *s, const char *stem);
const char *media_get_active_video_path(void);
const char *media_get_active_audio_path(void);

/* Portable Retail-First 3D Renderer Resolvers (engine_gfx.c) */
typedef struct GfxActiveLight {
    Vec3     pos;
    float    radius_m;
    uint32_t color_abgr;
    uint8_t  kind; /* 0=none, 1=Pip-Boy flashlight, 2=muzzle/blast flash, 3=retail ESM LIGH */
    uint8_t  pad[3];
} GfxActiveLight;

int gfx_resolve_prop_submesh_tex(const EngineState *s, const WorldProp *p,
                                 const LoadedModel *m, int submesh_idx);
int gfx_resolve_char_submesh_tex(const EngineState *s, const ActorEntity *a,
                                 int is_courier, const LoadedModel *m, int submesh_idx);
int gfx_should_draw_interior_room_shell(const EngineState *s);
void gfx_calc_prop_cull_aabb(const WorldProp *p, RsAabbItem *out);
int gfx_select_active_lights(const EngineState *s, GfxActiveLight out_lights[3]);
int gfx_should_draw_lod_chunk(const EngineState *s, const FnvPspLodEntry *e);

/* Retail Interface UI Sprites & Portable HUD Helpers (engine_assets.c / engine_ui.c) */
void     assets_load_ui_sprites(EngineState *s);
void     ui_calc_sprite_uv(uint16_t src_w, uint16_t src_h, uint16_t tex_w, uint16_t tex_h,
                           int *out_u1, int *out_v1);
uint32_t ui_theme_accent_color(int theme);
int      ui_slot_fits_hud_corner(const UiSpriteSlot *sp);
void     ui_draw_sprite(int tex_slot, int x, int y, int w, int h, int u1, int v1, uint32_t tint_abgr);
void     engine_ui_draw_hud(const EngineState *s);

/* Portable retail scaling & media/loading helpers (v0.22.0) */
float       gfx_calc_headgear_scale(float span_y);
float       gfx_calc_actor_target_height(const char *actor_name, int is_robo, int is_crea);
const char *media_get_intro_path(void);
void        engine_gfx_draw_loading_frame(const EngineState *s, const char *stage_msg, int pct);
uint32_t    engine_gfx_get_loading_frame_count(void);

/* Asset streamer (engine_assets.c) */
const AssetMapEntryRam *assets_lookup_form(const EngineState *s, uint32_t form_id);
int  assets_lookup_form_disk(const EngineState *s, uint32_t form_id, AssetMapEntryRam *out);
int  assets_lookup_door_disk(const EngineState *s, uint32_t src_ref_form_id, RetailDoorRam *out);
int  assets_find_door_to_cell_disk(const EngineState *s, uint32_t dst_cell_form_id, RetailDoorRam *out);
int  assets_find_cell_span_disk(const EngineState *s, uint32_t cell_form_id, FnvPspCellSpan *out_span);
int  assets_find_exterior_cell_span(const EngineState *s, uint32_t world_form_id, int gx, int gy, FnvPspCellSpan *out_span);
int  assets_read_cell_span_refs(const EngineState *s, const FnvPspCellSpan *span, FnvPspCellRef *out_refs, int max_refs);
int  assets_resolve_land_tile_path(const EngineState *s, uint32_t world_form_id, int gx, int gy, char *out_path, size_t out_sz);
int  assets_load_cell_lights_disk(EngineState *s, uint32_t world_form_id, uint32_t cell_form_id);
int  assets_load_exterior_lights_disk(EngineState *s, uint32_t world_form_id, int gx, int gy);
int  assets_load_lod_entries_disk(EngineState *s, uint32_t world_form_id);
int  loot_resolve_container_disk(EngineState *s, uint32_t cont_form_id, uint32_t persist_key,
                                 char *out_summary, size_t out_sz);
int  assets_load_ptex_cached(EngineState *s, const char *rel_path);
int  assets_load_pmdl_cached(EngineState *s, const char *rel_path);
void assets_generate_anatomical_weights(LoadedModel *m);
int  assets_load_ptex_file(const char *path, FnvPspTexHeader *out_hdr, uint8_t **out_data);
void assets_load_catalogs(EngineState *s);
void assets_apply_cell_atmosphere(EngineState *s, const char *world_name, const char *cell_name);
void assets_populate_travel_defaults(EngineState *s);
int  assets_populate_cell_from_pref(EngineState *s, uint32_t cell_form_id);
void assets_bind_character_models(EngineState *s);
void assets_bind_world_models(EngineState *s);
void assets_bind_interior_models(EngineState *s);
void assets_preload_core_models(EngineState *s);

/* v0.14.0 Companions (8 Iconic FNV Companions + 8-Slice PSP Companion Wheel, engine_companions.c) */
void        companions_init(EngineState *s);
const char *companion_name(int id);
const char *companion_perk_name(int id);
const char *companion_weapon_name(int id);
const char *companion_home_label(int id);
int         companion_count_active(const EngineState *s);
int         companion_is_active(const EngineState *s, int id);
int         companion_recruit(EngineState *s, int id);
void        companion_dismiss(EngineState *s, int id);
void        companion_wheel_open(EngineState *s, int id);
void        companion_wheel_open_active(EngineState *s);
void        companion_wheel_update(EngineState *s, const InputState *in);
int         companion_wheel_execute(EngineState *s, int slice);
void        companion_update_ai(EngineState *s, float dt);
void        companion_teleport_near_player(EngineState *s);
int         companion_has_perk(const EngineState *s, int comp_id);
void        companion_advance_loyalty(EngineState *s, int id);
int         companion_trade_give(EngineState *s, int comp_id, int inv_idx);
int         companion_trade_take(EngineState *s, int comp_id, int gear_idx);
void        companion_recalc_gear(EngineState *s, int comp_id);

/* v0.14.0 Playable Casino Games (Blackjack/Roulette/Slots) & 3-Lane Caravan (engine_casino.c) */
void        casino_open(EngineState *s, CasinoGameKind kind, int casino_id, const char *venue);
void        casino_update(EngineState *s, const InputState *in);
int         casino_bj_hand_value(const uint8_t *cards, int cnt);
int         casino_bj_start_round(EngineState *s);
void        casino_bj_hit(EngineState *s);
void        casino_bj_stand(EngineState *s);
int         casino_roulette_spin(EngineState *s);
int         casino_slots_spin(EngineState *s);
int         casino_caravan_start(EngineState *s);
int         casino_caravan_play_card(EngineState *s, int hand_idx, int lane_idx);
void        quest_on_story2_beat(EngineState *s, uint32_t story2_bit);

/* Dialogue & Story Notes Codex (engine_dialogue.c) */
void dialogue_init(EngineState *s);
void story_notes_init(EngineState *s);
void story_notes_unlock(EngineState *s, int canonical_id);
int  story_notes_has(const EngineState *s, int canonical_id);
void story_notes_load_pnot(EngineState *s, const char *pnot_path,
                           const uint8_t *str_blob, const uint32_t *str_offsets,
                           uint32_t str_count, uint32_t str_blob_sz);
void dialogue_open_for_actor(EngineState *s, int actor_idx);
void dialogue_open_station(EngineState *s, int station_kind);
void dialogue_load_pdlg(EngineState *s, const char *pdlg_path,
                        const uint8_t *str_blob, const uint32_t *str_offsets,
                        uint32_t str_count, uint32_t str_blob_sz);
void dialogue_select_option(EngineState *s, int choice_idx);
void dialogue_update(EngineState *s, const InputState *in, float dt);
const char *dialogue_skill_name(uint8_t skill_id);
int  dialogue_player_skill_value(const FnvActorStats *st, uint8_t skill_id);
void quest_on_story4_beat(EngineState *s, uint32_t story4_bit);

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
void  physics_resolve_actor_props_obb(Vec3 *pos, float radius, const WorldProp *props, int prop_count);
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
void anim_pack_ge_skin_verts(const FnvPspVertex *src, const FnvPspSkinWeight *weights,
                             FnvPspHwSkinVertex *dst, uint32_t count);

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

int  world_eval_stealth_state(const EngineState *s, float move_mag);
int  ctda_eval_conditions(const EngineState *s, const ActorEntity *speaker,
                          const FnvPspCtdaCond *conds, int count);
float engine_dist3(Vec3 a, Vec3 b);
float engine_wrap_angle(float a);
void  engine_enter_retail_interior(EngineState *s, uint32_t cell_form_id, const char *interior_name);
void  world_update_swimming(EngineState *s, float dt);
void  world_update_radiant_ai(EngineState *s, float dt);
void  engine_apply_cpu_clock(int mhz_222);

#ifdef TARGET_PSP
void engine_input_read_psp(const ControlConfig *cfg, InputState *out);
void engine_gfx_init(void);
void engine_gfx_shutdown(void);
void engine_gfx_render_frame(const EngineState *s);
int  engine_gfx_upload_ptex_lru(const char *tag, const FnvPspTexHeader *hdr, const uint8_t *pix);
int  engine_gfx_bind_tex_slot_ui(int slot);
void engine_gfx_pin_tex_slot(int slot);
void engine_gfx_ensure_surface_textures(EngineState *s);
void engine_gfx_reset_tex_cache(void);
uint32_t engine_gfx_get_vram_used_bytes(void);
uint32_t engine_gfx_get_vram_total_bytes(void);
#endif

#endif /* FNVPSP_ENGINE_TYPES_H */
