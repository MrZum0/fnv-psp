#ifndef FNVPSP_FORMATS_H
#define FNVPSP_FORMATS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Shared little-endian binary asset formats for Fallout: New Vegas PSP.
 * Consumed directly by both the native Apple Silicon macOS asset pipeline
 * (pipeline_core/) and the MIPS Allegrex PSP engine (psp_engine/).
 */

#define FNVPSP_VERSION_MAJOR 0
#define FNVPSP_VERSION_MINOR 23
#define FNVPSP_VERSION_PATCH 0

#define FNVPSP_SCREEN_W 480
#define FNVPSP_SCREEN_H 272

#define FNVPSP_MAGIC_PTEX 0x58455450u /* "PTEX" */
#define FNVPSP_MAGIC_PMDL 0x4C444D50u /* "PMDL" */
#define FNVPSP_MAGIC_PIDX 0x58444950u /* "PIDX" */
#define FNVPSP_MAGIC_PTXT 0x54585450u /* "PTXT" */
#define FNVPSP_MAGIC_PREF 0x46455250u /* "PREF" - cell object/NPC/door placement records */
#define FNVPSP_MAGIC_PANM 0x4D4E4150u /* "PANM" - baked PSP bone-palette animation */
#define FNVPSP_MAGIC_PMAP 0x50414D50u /* "PMAP" - FormID -> .pmdl/.ptex/name lookup table */
#define FNVPSP_MAGIC_PDLG 0x474C4450u /* "PDLG" - dialogue topics, lines, skill checks & quest logs */
#define FNVPSP_MAGIC_PNOT 0x544F4E50u /* "PNOT" - retail NOTE & TERM story codex & holotape archive */
#define FNVPSP_MAGIC_PVOX 0x584F5650u /* "PVOX" - sorted binary voice index (all 65,000+ Base+DLC INFO/VoiceType lines) */
#define FNVPSP_MAGIC_PMRK 0x4B524D50u /* "PMRK" - retail ESM XMRK Map Markers (~187 Mojave + DLC locations) */
#define FNVPSP_MAGIC_PDR  0x31524450u /* "PDR1" - retail ESM XTEL enterable teleport doors */
#define FNVPSP_MAGIC_PLND 0x444E4C50u /* "PLND" - ESM LAND 33x33 -> 9x9 Mojave heightmap tiles */
#define FNVPSP_MAGIC_PLGT 0x54474C50u /* "PLGT" - retail ESM cell-indexed LIGH point lights */
#define FNVPSP_MAGIC_PLUT 0x54554C50u /* "PLUT" - retail ESM CONT/LVLI/ALCH/AMMO/WEAP/ARMO loot tables */
#define FNVPSP_MAGIC_PLOD 0x444F4C50u /* "PLOD" - retail meshes/landscape/lod distant horizon LOD index */
#define FNVPSP_MAGIC_SAVE 0x56415346u /* "FSAV" - PSP memory-stick savegame slot */

#define FNVPSP_FMT_VERSION 3u

/* DLC bitmask flags (Base + 5 major DLCs + pre-order packs) */
#define FNVPSP_DLC_BASE        (1u << 0) /* FalloutNV.esm */
#define FNVPSP_DLC_DEADMONEY   (1u << 1) /* DeadMoney.esm (72730) */
#define FNVPSP_DLC_HONESTHEARTS (1u << 2) /* HonestHearts.esm (72740) */
#define FNVPSP_DLC_OWB         (1u << 3) /* OldWorldBlues.esm (72750) */
#define FNVPSP_DLC_LONESOMEROAD (1u << 4) /* LonesomeRoad.esm (72760) */
#define FNVPSP_DLC_GRA         (1u << 5) /* GunRunnersArsenal.esm (72840) */
#define FNVPSP_DLC_PREORDER    (1u << 6) /* Caravan/Classic/Mercenary/Tribal */

/* PSP GU pixel storage formats matching <pspgu.h> */
typedef enum FnvPspTexFormat {
    FNVPSP_PSM_5650 = 0, /* RGB565 (16 bpp, opaque) */
    FNVPSP_PSM_5551 = 1, /* RGBA5551 (16 bpp, 1-bit alpha cutout) */
    FNVPSP_PSM_4444 = 2, /* RGBA4444 (16 bpp, 4-bit alpha) */
    FNVPSP_PSM_8888 = 3, /* RGBA8888 (32 bpp, high quality UI) */
    FNVPSP_PSM_T8   = 5  /* 8-bit Palettized CLUT8 (GU_PSM_T8: 1024B RGBA8888 CLUT + 8bpp swizzled) */
} FnvPspTexFormat;

#define FNVPSP_PTEX_FLAG_ALPHA_CUTOUT (1u << 0)
#define FNVPSP_PTEX_FLAG_UI_SPRITE    (1u << 1)
#define FNVPSP_PTEX_FLAG_SWIZZLED     (1u << 2)
#define FNVPSP_PTEX_FLAG_HAS_CLUT     (1u << 3) /* 1024-byte RGBA8888 palette precedes mip 0 */
#define FNVPSP_PTEX_FLAG_MIPMAPPED    (1u << 4) /* mip_levels > 1 stored consecutively */
#define FNVPSP_PTEX_FLAG_CHARACTER    (1u << 5) /* Character / armor / creature diffuse */

typedef struct FnvPspTexHeader {
    uint32_t magic;       /* FNVPSP_MAGIC_PTEX */
    uint32_t version;     /* FNVPSP_FMT_VERSION */
    uint16_t width;       /* Power-of-two <= 512 */
    uint16_t height;      /* Power-of-two <= 512 */
    uint16_t src_width;   /* Original DDS width */
    uint16_t src_height;  /* Original DDS height */
    uint8_t  format;      /* FnvPspTexFormat */
    uint8_t  swizzled;    /* 1 if 16-byte x 8-row PSP GE swizzled */
    uint8_t  mip_levels;  /* Currently 1 (base mip stored) */
    uint8_t  reserved;
    uint32_t flags;       /* FNVPSP_PTEX_FLAG_* */
    uint32_t data_size;   /* Payload bytes immediately following header */
    uint32_t src_fourcc;  /* Original DDS fourCC or 0 if uncompressed */
} FnvPspTexHeader;

/*
 * Interleaved PSP GU vertex matching:
 * GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT | GU_VERTEX_32BITF
 * Byte offsets match Allegrex GE hardware alignment (32-bit aligned after normal).
 */
typedef struct FnvPspVertex {
    float    u;
    float    v;
    uint32_t color; /* ABGR packed for PSP GU_COLOR_8888 */
    int8_t   nx;
    int8_t   ny;
    int8_t   nz;
    uint8_t  pad;
    float    x;
    float    y;
    float    z;
} FnvPspVertex;

/*
 * Interleaved PSP GE 8-bone hardware skinning vertex (36 bytes, 4-byte aligned):
 * GU_WEIGHT_8BIT | GU_WEIGHTS(8) | GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT | GU_VERTEX_32BITF
 * CRITICAL PSP GE invariant: GU_WEIGHT_8BIT divides uint8_t by 128.0f (128 == 1.0f, NOT 255!).
 */
typedef struct FnvPspHwSkinVertex {
    uint8_t  weights[8]; /* Sum of weights[0..7] MUST equal 128u */
    float    u;
    float    v;
    uint32_t color;
    int8_t   nx;
    int8_t   ny;
    int8_t   nz;
    uint8_t  pad;
    float    x;
    float    y;
    float    z;
} FnvPspHwSkinVertex;

#define FNVPSP_PMDL_FLAG_NORMALS     (1u << 0)
#define FNVPSP_PMDL_FLAG_UVS         (1u << 1)
#define FNVPSP_PMDL_FLAG_COLORS      (1u << 2)
#define FNVPSP_PMDL_FLAG_DECIMATED   (1u << 3)
#define FNVPSP_PMDL_FLAG_CHARACTER   (1u << 4)
#define FNVPSP_PMDL_FLAG_REST_POSED  (1u << 5) /* T-pose arms pre-baked into natural rest pose */
#define FNVPSP_PMDL_FLAG_TRANSFORMED (1u << 6) /* NiNode scene-graph world transforms baked */
#define FNVPSP_PMDL_FLAG_SKINNED     (1u << 7) /* Trailing FnvPspSkinWeight[vertex_count] after indices[] */
#define FNVPSP_PMDL_FLAG_MULTIMAT    (1u << 8) /* Trailing uint32 submesh_count + FnvPspSubmesh[] */
/* Bits 9..16: legacy low-8 submesh alpha mask; full 16-submesh masks live on FnvPspModelHeader */
#define FNVPSP_PMDL_FLAG_SUB_ALPHA(i)    (1u << (9u + ((uint32_t)(i) & 7u)))
#define FNVPSP_PMDL_FLAG_HAS_ALPHA       (1u << 17) /* At least one submesh or single-mat mesh uses NiAlphaProperty */
#define FNVPSP_PMDL_FLAG_INTERIOR_SHELL  (1u << 18) /* Walkable concave interior room/hall/floor/ceiling kit */
#define FNVPSP_PMDL_FLAG_HAS_HAVOK       (1u << 19) /* havok_min/havok_max extracted from bhkBoxShape/Convex */

/* Canonical 8-bone humanoid skin palette for PSP Allegrex VFPU 2-bone LBS skinning:
 * 0=Pelvis, 1=Torso/Spine, 2=L_Leg, 3=R_Leg, 4=L_UpperArm, 5=R_UpperArm, 6=L_Forearm, 7=R_Forearm */
#define FNVPSP_SKIN_BONES    8u
#define FNVPSP_MAX_SUBMESHES 16u

typedef struct FnvPspSkinWeight {
    uint8_t b0; /* Primary canonical bone index (0..7) */
    uint8_t b1; /* Secondary canonical bone index (0..7) */
    uint8_t w0; /* Primary weight (0..255) */
    uint8_t w1; /* Secondary weight (255 - w0) */
} FnvPspSkinWeight;

typedef struct FnvPspSubmesh {
    uint32_t first_idx;        /* Start index inside indices[] (multiple of 3) */
    uint32_t idx_count;        /* Number of uint16_t indices in this material group */
    char     texture_name[64]; /* Diffuse .ptex path/basename for this submesh */
} FnvPspSubmesh;

typedef struct FnvPspModelHeader {
    uint32_t magic;                     /* FNVPSP_MAGIC_PMDL */
    uint32_t version;                   /* FNVPSP_FMT_VERSION (2) */
    uint32_t vertex_count;
    uint32_t index_count;               /* Multiple of 3 (uint16_t indices) */
    uint32_t src_vertex_count;
    uint32_t src_triangle_count;
    float    bounds_center[3];
    float    bounds_radius;
    float    bounds_min[3];             /* Raw Gamebryo local-space AABB min */
    float    bounds_max[3];             /* Raw Gamebryo local-space AABB max */
    float    havok_min[3];              /* Havok bhkBoxShape/Convex min (if FNVPSP_PMDL_FLAG_HAS_HAVOK) */
    float    havok_max[3];              /* Havok bhkBoxShape/Convex max (if FNVPSP_PMDL_FLAG_HAS_HAVOK) */
    uint32_t flags;
    uint16_t submesh_alpha_mask;        /* Bit i: submesh i uses NiAlphaProperty */
    uint16_t submesh_double_sided_mask; /* Bit i: submesh i uses NiStencilProperty double-sided */
    char     texture_name[64];          /* Primary diffuse .ptex basename */
} FnvPspModelHeader;

/*
 * World streaming index (.pidx): built from FalloutNV.esm + DLC ESMs.
 */
typedef struct FnvPspPidxHeader {
    uint32_t magic;            /* FNVPSP_MAGIC_PIDX */
    uint32_t version;          /* FNVPSP_FMT_VERSION */
    uint32_t dlc_mask;         /* FNVPSP_DLC_* */
    uint32_t plugin_count;
    uint32_t worldspace_count;
    uint32_t cell_count;
    uint32_t entity_count;     /* Summary table entries (NPC_/CREA/WEAP/ARMO/QUST/STAT/CONT) */
    uint32_t npc_count;
    uint32_t crea_count;
    uint32_t weap_count;
    uint32_t armo_count;
    uint32_t stat_count;
    uint32_t cont_count;
    uint32_t quest_count;
    uint32_t dial_count;
    uint32_t info_count;
    uint32_t refr_count;
    uint32_t reserved;
} FnvPspPidxHeader;

typedef struct FnvPspPidxPlugin {
    char     name[48];
    uint32_t record_count;
    uint32_t group_count;
    uint32_t file_size_bytes;
    uint8_t  is_master;
    uint8_t  dlc_bit;
    uint16_t reserved;
} FnvPspPidxPlugin;

#define FNVPSP_CELL_FLAG_INTERIOR (1u << 0)

typedef struct FnvPspPidxCell {
    uint32_t form_id;
    uint32_t world_form_id;
    int16_t  grid_x;
    int16_t  grid_y;
    uint16_t refr_count;
    uint16_t flags;
    uint32_t name_str_id; /* UINT32_MAX if unnamed */
    uint32_t edid_str_id; /* UINT32_MAX if missing */
} FnvPspPidxCell;

typedef struct FnvPspPidxEntity {
    uint32_t form_id;
    char     rec_type[4]; /* e.g. "NPC_", "WEAP", "QUST", "WRLD" */
    uint32_t edid_str_id; /* UINT32_MAX if missing */
    uint32_t name_str_id; /* UINT32_MAX if missing */
    uint32_t flags;
    int32_t  metric_a;    /* Type-specific compact metadata (e.g. dmg/stages/level) */
    int32_t  metric_b;
} FnvPspPidxEntity;

/*
 * Compact string table (.ptxt) referenced by .pidx string IDs.
 */
typedef struct FnvPspPtxtHeader {
    uint32_t magic;        /* FNVPSP_MAGIC_PTXT */
    uint32_t version;      /* FNVPSP_FMT_VERSION */
    uint32_t string_count;
    uint32_t blob_size;
} FnvPspPtxtHeader;

/*
 * Cell placement sidecar (cell_refs.pref — FMT_VERSION 2):
 * Layout:
 *   1. FnvPspPrefHeader
 *   2. FnvPspCellSpan[span_count] sorted by (cell_form_id) for O(log N) cell lookup
 *   3. FnvPspCellRef[ref_count]   grouped contiguously by cell_form_id
 */
#define FNVPSP_REF_KIND_STATIC   0u /* Generic STAT/MSTT/SCOL REFR */
#define FNVPSP_REF_KIND_NPC      1u /* ACHR */
#define FNVPSP_REF_KIND_CREA     2u /* ACRE */
#define FNVPSP_REF_KIND_DOOR     3u /* DOOR REFR (with or without XTEL) */
#define FNVPSP_REF_KIND_CONT     4u /* Container REFR */
#define FNVPSP_REF_KIND_ARCH_KIT 5u /* Architecture / interior room kit piece */
#define FNVPSP_REF_KIND_FURN     6u /* Furniture (beds, chairs, benches, tables) */
#define FNVPSP_REF_KIND_CLUTTER  7u /* Small clutter / items / pickups */
#define FNVPSP_REF_KIND_FLORA    8u /* Trees, cacti, shrubs, plants */
#define FNVPSP_REF_KIND_ACTI     9u /* Activators (Vigor Tester, switches, workbenches) */
#define FNVPSP_REF_KIND_TERM    10u /* RobCo Terminals */

typedef struct FnvPspPrefHeader {
    uint32_t magic;        /* FNVPSP_MAGIC_PREF */
    uint32_t version;      /* FNVPSP_FMT_VERSION (2) */
    uint32_t ref_count;
    uint32_t door_count;
    uint32_t span_count;   /* Number of FnvPspCellSpan directory records */
    uint32_t span_offset;  /* Byte offset to FnvPspCellSpan[] */
    uint32_t refs_offset;  /* Byte offset to FnvPspCellRef[] */
    uint32_t reserved;
} FnvPspPrefHeader;

typedef struct FnvPspCellSpan {
    uint32_t cell_form_id;
    uint32_t world_form_id; /* 0 for interiors, WRLD FormID for exteriors */
    int16_t  grid_x;
    int16_t  grid_y;
    uint32_t flags;         /* FNVPSP_CELL_FLAG_* */
    uint32_t first_ref_idx; /* Index into FnvPspCellRef[] */
    uint32_t ref_count;
} FnvPspCellSpan;

typedef struct FnvPspCellRef {
    uint32_t cell_form_id;
    uint32_t ref_form_id;
    uint32_t base_form_id; /* NAME subrecord: STAT/NPC_/CREA/CONT/WEAP/DOOR */
    uint32_t dest_form_id; /* XTEL target door/cell FormID if kind == DOOR */
    float    pos[3];       /* X, Y, Z in raw Gamebryo units */
    float    rot[3];       /* Euler RX, RY, RZ in radians */
    float    scale;        /* XSCL (default 1.0) */
    uint8_t  kind;         /* FNVPSP_REF_KIND_* */
    uint8_t  flags;
    uint8_t  lock_level;   /* XLOC lock difficulty (0=unlocked, 25/50/75/100/255) */
    uint8_t  owned;        /* 1 if XOWN present (stealing/crime) */
} FnvPspCellRef;

/*
 * Compact baked bone-palette keyframe animation (.panm) for PSP-2000/3000.
 * Fits hierarchical humanoid/creature rigs (max 24 bones) for sceGumMultMatrix.
 */
#define FNVPSP_MAX_BONES 24u

typedef struct FnvPspBoneKey {
    float pos[3];
    float rot_euler[3]; /* XYZ radians (quantized quaternion path planned for v0.3) */
} FnvPspBoneKey;

typedef struct FnvPspAnimHeader {
    uint32_t magic;        /* FNVPSP_MAGIC_PANM */
    uint32_t version;      /* FNVPSP_FMT_VERSION */
    char     name[32];
    uint16_t bone_count;   /* <= FNVPSP_MAX_BONES */
    uint16_t frame_count;
    float    fps;
    uint32_t flags;        /* bit 0 = looping */
} FnvPspAnimHeader;

/*
 * FormID -> asset path lookup map (world_assets.pmap):
 * Bridges ESM records (STAT, NPC_, CREA, CONT, WEAP, ARMO) directly to
 * converted .pmdl/.ptex assets so cell_refs.pref streams real FNV geometry.
 */
typedef struct FnvPspPmapHeader {
    uint32_t magic;        /* FNVPSP_MAGIC_PMAP */
    uint32_t version;      /* FNVPSP_FMT_VERSION */
    uint32_t entry_count;
    uint32_t reserved;
} FnvPspPmapHeader;

typedef struct FnvPspAssetMapEntry {
    uint32_t form_id;
    char     rec_type[4];         /* "STAT", "NPC_", "CREA", "CONT", "WEAP", "ARMO", "RACE" */
    uint32_t name_str_id;         /* Display name in strings.ptxt (UINT32_MAX if none) */
    uint32_t model_str_id;        /* Normalized .pmdl relative path in strings.ptxt */
    int32_t  stat_a;              /* Type-specific (e.g. NPC level, WEAP damage) */
    int32_t  stat_b;              /* Type-specific (e.g. WEAP value, faction flags) */
    uint32_t txst_diffuse_str_id; /* MODS/MO2S->TXST diffuse .ptex path (UINT32_MAX if none) */
    uint32_t head_str_id;         /* RACE/NPC_ head .pmdl path (UINT32_MAX if none) */
    uint32_t hair_str_id;         /* RACE/NPC_ hair .pmdl path (UINT32_MAX if none) */
    uint32_t hat_str_id;          /* NPC_ equipped hat/helmet .pmdl path (UINT32_MAX if none) */
    uint32_t armor_form_id;       /* NPC_ equipped ARMO FormID (0 if none) */
    uint32_t weapon_form_id;      /* NPC_ equipped WEAP FormID (0 if none) */
    uint32_t race_form_id;        /* NPC_ RNAM RACE FormID (0 if none) */
    uint16_t txst_submesh_slot;   /* Target 3D submesh index for MODS TXST swap */
    uint16_t voice_type_id;       /* FnvPspVoiceRole (0..47) or 0xFFFF */
    uint32_t flags;               /* Bit 0=female, Bit 1=hostile, Bit 2=essential */
} FnvPspAssetMapEntry;

/*
 * Story dialogue & quest objective archive (dialogue.pdlg — FMT_VERSION 3):
 * Extracted from TES4/FNV DIAL, INFO (NAM1/RNAM/CTDA), and QUST (NNAM/CNAM) records.
 * Layout: Header -> Topics -> Lines -> QuestLogs -> FnvPspCtdaCond[cond_count]
 */
#define FNVPSP_CTDA_OP_EQ   0u
#define FNVPSP_CTDA_OP_NE   1u
#define FNVPSP_CTDA_OP_GT   2u
#define FNVPSP_CTDA_OP_GE   3u
#define FNVPSP_CTDA_OP_LT   4u
#define FNVPSP_CTDA_OP_LE   5u
#define FNVPSP_CTDA_FLAG_OR 0x10u

typedef struct FnvPspCtdaCond {
    uint8_t  comp_op;  /* low 4 bits: 0=EQ..5=LE, bit 4 (0x10) = OR_NEXT */
    uint8_t  pad;
    uint16_t func_id;  /* Raw Bethesda CTDA function opcode */
    float    comp_val;
    int32_t  param1;
    int32_t  param2;
} FnvPspCtdaCond;

typedef struct FnvPspPdlgHeader {
    uint32_t magic;        /* FNVPSP_MAGIC_PDLG */
    uint32_t version;      /* FNVPSP_FMT_VERSION (3) */
    uint32_t topic_count;
    uint32_t line_count;
    uint32_t quest_log_count;
    uint32_t cond_count;   /* Trailing FnvPspCtdaCond[] count (v3) */
    uint32_t reserved;
} FnvPspPdlgHeader;

typedef struct FnvPspDlgTopic {
    uint32_t form_id;
    uint32_t prompt_str_id; /* DIAL FULL / topic label in strings.ptxt */
    uint32_t first_line;    /* Start index into lines[] */
    uint32_t line_count;
    uint32_t quest_form_id; /* QSTI link if present */
    uint32_t flags;
} FnvPspDlgTopic;

typedef struct FnvPspDlgLine {
    uint32_t form_id;
    uint32_t topic_form_id;
    uint32_t speaker_form_id; /* Associated NPC/CREA if known */
    uint32_t text_str_id;     /* INFO NAM1 response text in strings.ptxt */
    uint32_t prompt_str_id;   /* INFO RNAM player prompt if present */
    uint8_t  skill_id;        /* 0=none, 1=Speech, 2=Guns, 3=Med, 4=Barter, 5=Sci, 6=Rep, 7=Energy, 8=Exp, 9=Lock, 10=Melee, 11=Sneak, 12=Surv, 13=Unarmed */
    uint8_t  skill_req;       /* Required skill threshold (0..100) */
    uint16_t quest_stage;     /* Optional stage trigger */
    uint32_t first_cond;      /* Start index into trailing FnvPspCtdaCond[] */
    uint16_t cond_count;      /* Number of CTDA conditions on this INFO */
    uint16_t cond_pad;
} FnvPspDlgLine;

typedef struct FnvPspQuestLogEntry {
    uint32_t quest_form_id;
    uint16_t stage;
    uint16_t is_objective;    /* 1=NNAM objective, 0=CNAM journal log */
    uint32_t text_str_id;     /* Text in strings.ptxt */
} FnvPspQuestLogEntry;

/*
 * Retail story notes, holotapes & terminal lore archive (story_notes.pnot):
 * Extracted from TES4/FNV NOTE (FULL/TNAM) and TERM (FULL/DESC/ITXT) records.
 */
typedef struct FnvPspPnotHeader {
    uint32_t magic;        /* FNVPSP_MAGIC_PNOT */
    uint32_t version;      /* FNVPSP_FMT_VERSION */
    uint32_t note_count;
    uint32_t reserved;
} FnvPspPnotHeader;

typedef struct FnvPspStoryNoteEntry {
    uint32_t form_id;
    uint32_t title_str_id; /* NOTE/TERM FULL in strings.ptxt */
    uint32_t body_str_id;  /* NOTE TNAM or TERM DESC/ITXT in strings.ptxt */
    uint8_t  is_terminal;  /* 0=NOTE/Holotape, 1=TERM Terminal Entry */
    uint8_t  pad[3];
} FnvPspStoryNoteEntry;

/*
 * Compact on-disk binary voice index (voice_index.pvox — v0.20.0):
 * Indexes ALL ~65,000+ retail Fallout: New Vegas + 5 DLC voice lines using < 2 KB PSP RAM!
 * Layout on disk:
 *   1. FnvPspPvoxHeader
 *   2. FnvPspVoiceRoleSpan[FNVPSP_VOICE_ROLE_COUNT]  (offset + count in role_sorted[])
 *   3. FnvPspVoiceEntry[entry_count]                 (sorted ascending by info_form_id for O(log N) exact lookup!)
 *   4. uint32_t role_sorted_offsets[entry_count]     (path_offset grouped by role_id for O(1) character lookup!)
 *   5. char path_blob[str_blob_size]                 (NUL-terminated relative paths: "sound/voice/...")
 */
#define FNVPSP_VOICE_ROLE_COUNT 48u

typedef enum FnvPspVoiceRole {
    VOX_DOC_MITCHELL   = 0,
    VOX_VICTOR         = 1,
    VOX_BENNY          = 2,
    VOX_SUNNY_SMILES   = 3,
    VOX_YES_MAN        = 4,
    VOX_MR_HOUSE       = 5,
    VOX_BOONE          = 6,
    VOX_CAESAR         = 7,
    VOX_VULPES         = 8,
    VOX_LANIUS         = 9,
    VOX_TRUDY          = 10,
    VOX_EASY_PETE      = 11,
    VOX_CHET           = 12,
    VOX_RINGO          = 13,
    VOX_JOHNSON_NASH   = 14,
    VOX_DEPUTY_BEAGLE  = 15,
    VOX_PRIMM_SLIMM    = 16,
    VOX_OLIVER_SWANICK = 17,
    VOX_JEANNIE_MAY    = 18,
    VOX_MANNY_VARGAS   = 19,
    VOX_CLIFF_BRISCOE  = 20,
    VOX_JASON_BRIGHT   = 21,
    VOX_FANTASTIC      = 22,
    VOX_JESSUP         = 23,
    VOX_SWANK          = 24,
    VOX_THE_KING       = 25,
    VOX_PEARL          = 26,
    VOX_MCNAMARA       = 27,
    VOX_PAPA_KHAN      = 28,
    VOX_MARCUS         = 29,
    VOX_VERONICA       = 30,
    VOX_CASS           = 31,
    VOX_ARCADE         = 32,
    VOX_RAUL           = 33,
    VOX_LILY           = 34,
    VOX_EDE            = 35,
    VOX_REX            = 36,
    VOX_DEAN_DOMINO    = 37,
    VOX_CHRISTINE      = 38,
    VOX_ELIJAH         = 39,
    VOX_JOSHUA_GRAHAM  = 40,
    VOX_DANIEL         = 41,
    VOX_DR_KLEIN       = 42,
    VOX_DR_MOBIUS      = 43,
    VOX_ULYSSES        = 44,
    VOX_MR_NEW_VEGAS   = 45,
    VOX_TABITHA_BMR    = 46,
    VOX_MOJAVE_GENERIC = 47
} FnvPspVoiceRole;

typedef struct FnvPspPvoxHeader {
    uint32_t magic;         /* FNVPSP_MAGIC_PVOX */
    uint32_t version;       /* FNVPSP_FMT_VERSION */
    uint32_t entry_count;   /* Total retail voice MP3 files indexed */
    uint32_t role_count;    /* FNVPSP_VOICE_ROLE_COUNT (48) */
    uint32_t str_blob_size; /* Byte length of trailing NUL-terminated path blob */
    uint32_t exact_id_count;/* Entries with parsed 8-hex Bethesda INFO FormID > 0 */
} FnvPspPvoxHeader;

typedef struct FnvPspVoiceRoleSpan {
    uint32_t first_idx;     /* Start index into role_sorted_offsets[] */
    uint32_t count;         /* Number of voice clips for this character/VoiceType role */
} FnvPspVoiceRoleSpan;

typedef struct FnvPspVoiceEntry {
    uint32_t info_form_id;  /* Parsed 8-hex INFO FormID (0 if unnamed/generic) */
    uint32_t path_offset;   /* Byte offset into trailing path_blob[] */
    uint16_t role_id;       /* 0..47 character/DLC/DJ VoiceType bucket */
    uint8_t  resp_idx;      /* Response index (1, 2, 3...) */
    uint8_t  dlc_bit;       /* 0=Base, 1=DM, 2=HH, 3=OWB, 4=LR */
} FnvPspVoiceEntry;

/*
 * Retail ESM Map Markers (world_markers.pmrk — v0.21.0):
 * Extracted from Bethesda REFR records carrying XMRK + FULL + TNAM + DATA (~187 Mojave + 5 DLC sites!).
 */
typedef struct FnvPspPmrkHeader {
    uint32_t magic;        /* FNVPSP_MAGIC_PMRK */
    uint32_t version;      /* FNVPSP_FMT_VERSION */
    uint32_t marker_count;
    uint32_t reserved;
} FnvPspPmrkHeader;

typedef struct FnvPspMapMarker {
    uint32_t ref_form_id;
    uint32_t world_form_id;
    uint32_t name_str_id;  /* Display name in strings.ptxt */
    float    pos[3];       /* Raw Gamebryo X, Y, Z coordinates */
    int16_t  grid_x;       /* Derived exterior cell X (floor(pos.x / 4096)) */
    int16_t  grid_y;       /* Derived exterior cell Y (floor(pos.y / 4096)) */
    uint16_t marker_type;  /* TNAM icon type (City, Settlement, Vault, Cave, Military, etc.) */
    uint16_t flags;        /* FNAM flags (bit 0=visible, bit 1=can travel) */
} FnvPspMapMarker;

/*
 * Retail ESM XTEL Teleport Doors (world_doors.pdr — v0.21.0):
 * Connects exterior buildings & interiors directly to their destination CELL FormID & arrival coords!
 */
typedef struct FnvPspPdrHeader {
    uint32_t magic;        /* FNVPSP_MAGIC_PDR */
    uint32_t version;      /* FNVPSP_FMT_VERSION */
    uint32_t door_count;
    uint32_t reserved;
} FnvPspPdrHeader;

typedef struct FnvPspTeleportDoor {
    uint32_t src_ref_form_id;
    uint32_t src_cell_form_id;
    uint32_t dst_ref_form_id;   /* Linked door REFR FormID from XTEL[0..3] */
    uint32_t dst_cell_form_id;  /* Resolved target CELL FormID */
    uint32_t dst_world_form_id; /* Resolved target WRLD FormID (0 for interiors) */
    uint32_t dst_name_str_id;   /* Resolved destination CELL FULL name in strings.ptxt */
    float    src_pos[3];        /* Door world position (Gamebryo X, Y, Z) */
    float    dst_pos[3];        /* Arrival position inside target cell (XTEL[4..15]) */
    float    dst_yaw;           /* Arrival facing (XTEL rot Z) */
    uint32_t dst_is_interior;   /* 1 if destination CELL has interior flag */
} FnvPspTeleportDoor;

/*
 * Compact retail ESM LAND heightmap archive (mojave_land.plnd):
 * Downsampled 9x9 elevation tiles per WastelandNV exterior cell (XCLC gx, gy)
 * extracted directly from FalloutNV.esm LAND->VHGT 33x33 records.
 */
typedef struct FnvPspPlndHeader {
    uint32_t magic;        /* FNVPSP_MAGIC_PLND */
    uint32_t version;      /* FNVPSP_FMT_VERSION */
    uint32_t cell_count;
    uint32_t reserved;
} FnvPspPlndHeader;

typedef struct FnvPspLandCell {
    uint32_t world_form_id; /* WRLD FormID (WastelandNV or DLC worldspace) */
    int16_t  grid_x;
    int16_t  grid_y;
    float    base_height_m;
    float    scale_m;
    int8_t   heights[9][9]; /* Quantized height offsets relative to base_height_m */
    uint8_t  has_splat_tile;/* 1 if data/land_tiles/land_<world>_<gx>_<gy>.ptex baked */
    uint8_t  pad[2];
} FnvPspLandCell;

/*
 * Retail ESM Cell-Indexed Point Lights (data/cell_lights.plgt — FMT_VERSION 3):
 * Layout: FnvPspPlgtHeader -> FnvPspLightSpan[span_count] -> FnvPspPointLight[light_count]
 */
#define FNVPSP_LIGHT_FLICKER  (1u << 0)
#define FNVPSP_LIGHT_PULSE    (1u << 1)
#define FNVPSP_LIGHT_FIRE     (1u << 2)
#define FNVPSP_LIGHT_NEGATIVE (1u << 3)

typedef struct FnvPspPlgtHeader {
    uint32_t magic;         /* FNVPSP_MAGIC_PLGT */
    uint32_t version;       /* FNVPSP_FMT_VERSION (3) */
    uint32_t span_count;
    uint32_t light_count;
    uint32_t span_offset;   /* Byte offset to FnvPspLightSpan[] */
    uint32_t lights_offset; /* Byte offset to FnvPspPointLight[] */
} FnvPspPlgtHeader;

typedef struct FnvPspLightSpan {
    uint32_t world_form_id;
    uint32_t cell_form_id;
    int16_t  grid_x;
    int16_t  grid_y;
    uint32_t first_light;
    uint32_t light_count;
} FnvPspLightSpan;

typedef struct FnvPspPointLight {
    uint32_t cell_form_id;
    uint32_t world_form_id;
    uint32_t ref_form_id;
    float    pos[3];        /* Metric PSP Y-up (x, y, z) */
    float    radius_m;      /* Clamped [1.5f, 36.0f] */
    uint32_t color_abgr;    /* PSP ABGR8888 */
    uint16_t flags;         /* FNVPSP_LIGHT_* */
    uint16_t fade_q8;       /* Fixed-point fade * 256 (default 256 == 1.0) */
} FnvPspPointLight;

/*
 * Retail ESM Data-Driven Container & Leveled Loot (data/world_loot.plut — FMT_VERSION 3):
 * Layout: FnvPspPlutHeader -> FnvPspLootItemDef[item_count] (sorted by form_id)
 *         -> FnvPspLootContainer[cont_count] (sorted by form_id)
 *         -> FnvPspLootEntry[entry_count]
 */
#define FNVPSP_LOOT_FLAG_IS_LVLI        (1u << 0)
#define FNVPSP_LOOT_FLAG_CALC_ALL_LVLS  (1u << 1)
#define FNVPSP_LOOT_FLAG_CALC_EACH_ITEM (1u << 2)
#define FNVPSP_LOOT_CHANCE_NONE(flags)  (((flags) >> 8) & 0xFFu)

typedef struct FnvPspPlutHeader {
    uint32_t magic;       /* FNVPSP_MAGIC_PLUT */
    uint32_t version;     /* FNVPSP_FMT_VERSION (3) */
    uint32_t item_count;
    uint32_t cont_count;
    uint32_t entry_count;
    uint32_t reserved;
} FnvPspPlutHeader;

typedef struct FnvPspLootItemDef {
    uint32_t form_id;
    uint8_t  item_kind;    /* FnvItemKind */
    uint8_t  chem_id;      /* 0xFF if non-chem, else FnvChemId (0..8) */
    uint8_t  mine_id;      /* 0xFF if non-mine, else FnvMineKind (0..2) */
    uint8_t  weapon_class; /* FnvWeaponClass for WEAP, or armor catalog idx 0..27 for ARMO */
    uint8_t  ammo_kind;    /* 0=9mm, 1=5.56mm, 2=20ga, 3=MFC, 4=.308, 5=.45, 6=Exp, 7=Melee */
    uint8_t  crit_bonus;
    uint16_t clip_size;
    uint16_t ap_cost;
    uint16_t fire_ms;      /* Fire interval in ms (default 320) */
    char     name[28];
    int32_t  value;
    int32_t  stat_power;   /* Base DMG (WEAP), DT (ARMO), heal/effect (ALCH) */
    uint16_t weight_q8;    /* Weight * 256 */
    uint16_t flags;
    float    range_m;      /* Effective weapon reach/range in meters */
    uint32_t ammo_form_id; /* Optional linked AMMO FormID */
    uint32_t extra_flags;  /* Reserved / durability metadata */
} FnvPspLootItemDef;

typedef struct FnvPspLootContainer {
    uint32_t form_id;
    uint32_t first_entry;
    uint32_t entry_count;
    uint32_t flags;        /* FNVPSP_LOOT_FLAG_* | (chance_none << 8) */
} FnvPspLootContainer;

typedef struct FnvPspLootEntry {
    uint32_t item_form_id; /* Item in FnvPspLootItemDef[] or nested LVLI in FnvPspLootContainer[] */
    uint16_t min_level;
    uint16_t count;
    uint32_t flags;
} FnvPspLootEntry;

/*
 * Retail Distant Landscape LOD Streaming Index (data/lod_index.plod — FMT_VERSION 3):
 * Layout: FnvPspPlodHeader -> FnvPspLodEntry[entry_count] (sorted by world_form_id)
 */
typedef struct FnvPspPlodHeader {
    uint32_t magic;       /* FNVPSP_MAGIC_PLOD */
    uint32_t version;     /* FNVPSP_FMT_VERSION (3) */
    uint32_t entry_count;
    uint32_t reserved;
} FnvPspPlodHeader;

typedef struct FnvPspLodEntry {
    uint32_t world_form_id;
    float    center_x_m;
    float    center_y_m;
    float    center_z_m;
    float    radius_m;
    float    min_dist_m;     /* Default 160.0f */
    float    max_dist_m;     /* Default 3600.0f */
    char     model_path[96]; /* Matches LoadedModel.rel_path[96] for full Bethesda LOD paths */
} FnvPspLodEntry;

/* Controls & camera invariants for PSP-2000/3000 */
typedef enum FnvPspControlPreset {
    FNVPSP_CTRL_PEACE_WALKER = 0, /* Face buttons aim/camera, Nub moves, R=Fire, L=VATS */
    FNVPSP_CTRL_RESISTANCE   = 1, /* Soft lock-on camera, Nub moves, R=Fire, L=VATS */
    FNVPSP_CTRL_CLASSIC_TPS  = 2  /* D-Pad camera + auto-center, Nub moves, R=Fire, L=VATS */
} FnvPspControlPreset;

typedef enum FnvPspHudTheme {
    FNVPSP_THEME_AMBER = 0, /* Mojave Amber */
    FNVPSP_THEME_GREEN = 1, /* Vault Green */
    FNVPSP_THEME_WHITE = 2  /* High-Contrast White */
} FnvPspHudTheme;

#ifdef __cplusplus
}
#endif

#endif /* FNVPSP_FORMATS_H */
