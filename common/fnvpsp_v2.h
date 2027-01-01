#ifndef FNVPSP_V2_H
#define FNVPSP_V2_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Fallout: New Vegas PSP (fnv-psp v2) — Versioned Binary Container Contracts
 * All payloads are little-endian, 16-byte aligned for PSP GE/DMA reads, and
 * stored inside indexed .ppak / .pvpk container archives (zero loose-file FAT32
 * sprawl on PSP Memory Sticks and clean Hybrid <1.8 GB UMD + ms0:/ splitting).
 * ============================================================================ */

#define FNV2_FORMAT_VERSION       2u
#define FNV2_FOURCC(a, b, c, d) \
    ((uint32_t)(uint8_t)(a) | ((uint32_t)(uint8_t)(b) << 8) | \
     ((uint32_t)(uint8_t)(c) << 16) | ((uint32_t)(uint8_t)(d) << 24))

#define FNV2_MAGIC_PIDX FNV2_FOURCC('P', 'I', 'D', 'X')
#define FNV2_MAGIC_PPAK FNV2_FOURCC('P', 'P', 'A', 'K')
#define FNV2_MAGIC_PCEL FNV2_FOURCC('P', 'C', 'E', 'L')
#define FNV2_MAGIC_PLND FNV2_FOURCC('P', 'L', 'N', 'D')
#define FNV2_MAGIC_PMDL FNV2_FOURCC('P', 'M', 'D', 'L')
#define FNV2_MAGIC_PANM FNV2_FOURCC('P', 'A', 'N', 'M')
#define FNV2_MAGIC_PTEX FNV2_FOURCC('P', 'T', 'E', 'X')
#define FNV2_MAGIC_PMRK FNV2_FOURCC('P', 'M', 'R', 'K')
#define FNV2_MAGIC_PITM FNV2_FOURCC('P', 'I', 'T', 'M')
#define FNV2_MAGIC_PSTO FNV2_FOURCC('P', 'S', 'T', 'O')
#define FNV2_MAGIC_PVOX FNV2_FOURCC('P', 'V', 'O', 'X')
#define FNV2_MAGIC_PVPK FNV2_FOURCC('P', 'V', 'P', 'K')
#define FNV2_MAGIC_SAV2 FNV2_FOURCC('S', 'A', 'V', '2')

/* Pack record kinds (Fnv2PackEntry.kind) */
enum {
    FNV2_KIND_CELL  = 1u,
    FNV2_KIND_LAND  = 2u,
    FNV2_KIND_MODEL = 3u,
    FNV2_KIND_TEX   = 4u,
    FNV2_KIND_ANIM  = 5u,
    FNV2_KIND_VOICE = 6u
};

/* DLC presence bitmask */
enum {
    FNV2_DLC_BASE          = (1u << 0),
    FNV2_DLC_DEAD_MONEY    = (1u << 1),
    FNV2_DLC_HONEST_HEARTS = (1u << 2),
    FNV2_DLC_OLD_WORLD     = (1u << 3),
    FNV2_DLC_LONESOME_ROAD = (1u << 4),
    FNV2_DLC_GRA           = (1u << 5)
};

/* PSP GU Texture pixel formats */
enum {
    FNV2_PSM_5650 = 0u,
    FNV2_PSM_5551 = 1u,
    FNV2_PSM_4444 = 2u,
    FNV2_PSM_8888 = 3u,
    FNV2_PSM_T8   = 5u /* GU_PSM_T8 CLUT8 (1024-byte RGBA8888 palette + swizzled indices) */
};

/* Texture header flags */
enum {
    FNV2_PTEX_HAS_CLUT    = (1u << 0),
    FNV2_PTEX_ALPHA_TEST  = (1u << 1), /* CLUT index 0 reserved for transparent (0,0,0,0) */
    FNV2_PTEX_LAND_BAKED  = (1u << 2)
};

/* Submesh alpha modes (from NiAlphaProperty) */
enum {
    FNV2_ALPHA_OPAQUE = 0u,
    FNV2_ALPHA_TEST   = 1u,
    FNV2_ALPHA_BLEND  = 2u
};

/* Model header flags */
enum {
    FNV2_PMDL_SKINNED     = (1u << 0),
    FNV2_PMDL_HAS_COLTRIS = (1u << 1),
    FNV2_PMDL_CREATURE    = (1u << 2)
};

/* CellRef object kinds */
enum {
    FNV2_REF_STATIC    = 0u,
    FNV2_REF_DOOR      = 1u,
    FNV2_REF_CONTAINER = 2u,
    FNV2_REF_ACTIVATOR = 3u,
    FNV2_REF_NPC       = 4u,
    FNV2_REF_CREATURE  = 5u,
    FNV2_REF_ITEM      = 6u,
    FNV2_REF_FURNITURE = 7u,
    FNV2_REF_LIGHT     = 8u
};

/* CellRef flags */
enum {
    FNV2_REFF_HAS_XTEL  = (1u << 0),
    FNV2_REFF_LOCKED    = (1u << 1),
    FNV2_REFF_OWNED     = (1u << 2),
    FNV2_REFF_ESSENTIAL = (1u << 3),
    FNV2_REFF_HOSTILE   = (1u << 4),
    FNV2_REFF_MARKER    = (1u << 5)
};

/* Cell header flags */
enum {
    FNV2_CELL_INTERIOR   = (1u << 0),
    FNV2_CELL_HAS_WATER  = (1u << 1),
    FNV2_CELL_SELF_TEST  = (1u << 2)
};

/* Hard architectural limits */
#define FNV2_MAX_SUBMESHES       16u
#define FNV2_MAX_MARKERS         256u
#define FNV2_MAX_HUMANOID_BONES  12u
#define FNV2_MAX_CREATURE_BONES  8u
#define FNV2_VOICE_TYPE_COUNT    48u
#define FNV2_MAX_PACK_FILES      16u
#define FNV2_LAND_GRID_DIM       33u /* Retail Gamebryo LAND is 33x33 vertices per cell */

/* ----------------------------------------------------------------------------
 * 1. Indexed Container Archive (.ppak / .pvpk) — 32B header + 16B sorted table
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2PackHeader {
    uint32_t magic;          /* FNV2_MAGIC_PPAK or FNV2_MAGIC_PVPK */
    uint16_t version;        /* FNV2_FORMAT_VERSION (2) */
    uint16_t flags;          /* bit 0 = self-test fixture, bit 1 = sidecar pack */
    uint32_t entry_count;    /* sorted ascending by (kind, key) */
    uint32_t table_offset;   /* byte offset to Fnv2PackEntry[entry_count] */
    uint32_t payload_offset; /* 16-byte aligned start of payload blobs */
    uint32_t total_bytes;    /* full file size for truncation checks */
    uint32_t pack_id;        /* unique pack slot ID */
    uint32_t reserved;
} Fnv2PackHeader;

typedef struct Fnv2PackEntry {
    uint32_t kind;           /* FNV2_KIND_* */
    uint32_t key;            /* FormID or 32-bit FNV-1a path hash */
    uint32_t offset;         /* 16-byte aligned file offset */
    uint32_t size;           /* payload size in bytes */
} Fnv2PackEntry;

/* ----------------------------------------------------------------------------
 * 2. Master World Index (data/world_index.pidx)
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2WorldspaceEntry {
    uint32_t form_id;
    int32_t  min_cell_x;
    int32_t  max_cell_x;
    int32_t  min_cell_y;
    int32_t  max_cell_y;
    float    water_height;
    uint32_t land_key;
    char     name[32];
} Fnv2WorldspaceEntry;

typedef struct Fnv2CellDirEntry {
    uint32_t cell_form_id;
    uint32_t worldspace_id;
    int16_t  grid_x;
    int16_t  grid_y;
    uint32_t flags;          /* FNV2_CELL_* */
    char     name[32];
} Fnv2CellDirEntry;

typedef struct Fnv2WorldIndexHeader {
    uint32_t magic;          /* FNV2_MAGIC_PIDX */
    uint16_t version;        /* 2 */
    uint16_t flags;          /* bit 0 = self-test fixture */
    uint32_t dlc_mask;       /* FNV2_DLC_* */
    uint32_t start_cell_id;  /* Default: Doc Mitchell's House (0x00104C1A) */
    float    start_pos[3];
    float    start_yaw;
    uint32_t worldspace_count;
    uint32_t cell_count;
    uint32_t model_count;
    uint32_t tex_count;
    uint32_t voice_count;
    uint32_t est_ram_kb;
    uint32_t est_vram_kb;
    uint32_t reserved;
} Fnv2WorldIndexHeader;

/* ----------------------------------------------------------------------------
 * 3. Per-Cell Placement Record (PCEL inside world_core.ppak / dlc_*.ppak)
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2CellHeader {
    uint32_t magic;          /* FNV2_MAGIC_PCEL */
    uint16_t version;        /* 2 */
    uint16_t flags;          /* FNV2_CELL_* */
    uint32_t cell_form_id;
    uint32_t worldspace_id;
    int16_t  grid_x;
    int16_t  grid_y;
    uint32_t ref_count;
    uint32_t ambient_abgr;
    uint32_t fog_abgr;
    float    fog_near;
    float    fog_far;
    float    water_height;
    uint32_t land_tex_id;    /* Pre-baked exterior cell terrain PTEX key (0 for interior) */
    char     name[32];
} Fnv2CellHeader;

typedef struct Fnv2CellRef {
    uint32_t form_id;
    uint32_t base_form_id;
    uint32_t model_id;        /* PMDL key in .ppak */
    uint32_t txst_override_id;/* Optional PTEX override key from ARMO MODS->TXST (0=none) */
    uint16_t kind;            /* FNV2_REF_* */
    uint16_t flags;           /* FNV2_REFF_* */
    float    pos[3];          /* Engine space: X=right, Y=up, Z=forward (meters) */
    float    rot[3];          /* Pitch, Yaw, Roll (radians) */
    float    scale;
    uint32_t xtel_dest_cell;  /* Teleport destination CELL FormID */
    float    xtel_dest_pos[3];
    float    xtel_dest_yaw;
    uint8_t  lock_level;      /* 0=unlocked, 1=VE, 2=E, 3=Avg, 4=Hard, 5=VHard */
    uint8_t  detail_group;    /* 0=landmark/always, 1=medium, 2=small clutter */
    uint16_t owner_faction;
    char     label[24];
} Fnv2CellRef;

/* ----------------------------------------------------------------------------
 * 4. Terrain Tile (PLND inside .ppak — 33x33 heights + baked 1-pass PTEX key)
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2LandHeader {
    uint32_t magic;          /* FNV2_MAGIC_PLND */
    uint16_t version;        /* 2 */
    uint16_t grid_dim;       /* 33 */
    uint32_t worldspace_id;
    int16_t  cell_x;
    int16_t  cell_y;
    float    cell_origin_x;
    float    cell_origin_z;
    float    cell_size_m;    /* 64.0m standard PSP-scaled Gamebryo cell */
    float    water_height;
    uint32_t baked_tex_id;   /* Pre-blended 4-layer CLUT8 PTEX key */
    uint32_t reserved;
    /* Followed by float heights[grid_dim * grid_dim] + uint32_t vcolors[grid_dim * grid_dim] */
} Fnv2LandHeader;

/* ----------------------------------------------------------------------------
 * 5. Multi-Material Skinned + Collidable Mesh (PMDL — 64B aligned header)
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2ModelHeader {
    uint32_t magic;          /* FNV2_MAGIC_PMDL */
    uint16_t version;        /* 2 */
    uint16_t flags;          /* FNV2_PMDL_* */
    uint32_t model_id;
    uint32_t vertex_count;
    uint32_t index_count;
    uint16_t submesh_count;  /* 1..FNV2_MAX_SUBMESHES */
    uint16_t bone_count;     /* 0, 8, or 12 */
    uint32_t col_tri_count;  /* Simplified Havok/visual collision triangles */
    uint32_t skin_weight_count; /* 0 or vertex_count */
    float    bbox_min[3];
    float    bbox_max[3];
    uint32_t reserved[2];
    /* Layout:
     *   Fnv2Submesh    submeshes[submesh_count]
     *   Fnv2Vertex     verts[vertex_count]
     *   uint16_t       indices[index_count] (+2B pad if index_count odd)
     *   Fnv2SkinWeight weights[skin_weight_count]
     *   Fnv2ColTri     col_tris[col_tri_count]
     */
} Fnv2ModelHeader;

typedef struct Fnv2Submesh {
    uint32_t first_idx;
    uint32_t idx_count;
    uint32_t tex_id;         /* Exact BSShaderTextureSet diffuse PTEX key */
    uint8_t  alpha_mode;     /* FNV2_ALPHA_* from NiAlphaProperty */
    uint8_t  alpha_threshold;/* 0..255 from NiAlphaProperty */
    uint8_t  double_sided;   /* 1 = NiStencilProperty disable backface cull */
    uint8_t  flags;
} Fnv2Submesh;

/* Matches PSP GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT | GU_VERTEX_32BITF */
typedef struct Fnv2Vertex {
    float    u, v;
    uint32_t color;
    int8_t   nx, ny, nz, pad;
    float    x, y, z;
} Fnv2Vertex;

typedef struct Fnv2SkinWeight {
    uint8_t b0, b1;
    uint8_t w0, w1; /* w0 + w1 == 255 */
} Fnv2SkinWeight;

typedef struct Fnv2ColTri {
    float v0[3];
    float v1[3];
    float v2[3];
    float normal[3];
} Fnv2ColTri;

/* ----------------------------------------------------------------------------
 * 6. Retargeted Skeletal Animation Clip (PANM)
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2AnimHeader {
    uint32_t magic;          /* FNV2_MAGIC_PANM */
    uint16_t version;        /* 2 */
    uint16_t clip_id;        /* 0=idle,1=walk,2=run,3=fire,4=reload,5=melee,6=swim,7=crouch,8=death */
    uint16_t bone_count;     /* 12 humanoid or 8 creature */
    uint16_t frame_count;
    float    fps;
    uint32_t anim_key;
    /* Followed by Fnv2BoneKey keys[frame_count * bone_count] */
} Fnv2AnimHeader;

typedef struct Fnv2BoneKey {
    float rx, ry, rz;
    float tx, ty, tz;
    float scale;
} Fnv2BoneKey;

/* ----------------------------------------------------------------------------
 * 7. PSP GE Swizzled CLUT8 Texture (PTEX — 48B aligned header)
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2TexHeader {
    uint32_t magic;          /* FNV2_MAGIC_PTEX */
    uint16_t version;        /* 2 */
    uint16_t width;
    uint16_t height;
    uint8_t  format;         /* FNV2_PSM_T8 */
    uint8_t  mip_levels;     /* 1..3 */
    uint8_t  swizzled;       /* 1 = 16x8 PSP GE swizzled */
    uint8_t  has_clut;       /* 1 = 1024B RGBA8888 CLUT precedes mip0 */
    uint16_t flags;          /* FNV2_PTEX_* */
    uint32_t tex_id;
    uint32_t data_size;      /* byte length of CLUT + mip0..mipN */
    uint32_t mip_offsets[3]; /* offset relative to pixel payload start (after 1024B CLUT) */
    uint32_t reserved[3];
} Fnv2TexHeader;

/* ----------------------------------------------------------------------------
 * 8. Retail Map Markers (data/world_markers.pmrk)
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2MarkerFileHeader {
    uint32_t magic;          /* FNV2_MAGIC_PMRK */
    uint16_t version;        /* 2 */
    uint16_t count;          /* <= FNV2_MAX_MARKERS */
    uint32_t reserved[2];
} Fnv2MarkerFileHeader;

typedef struct Fnv2MarkerRec {
    uint32_t form_id;
    uint32_t worldspace_id;
    uint32_t cell_form_id;
    float    pos[3];
    uint8_t  icon_type;
    uint8_t  discovered_default;
    uint16_t dlc_bit;
    char     name[32];
} Fnv2MarkerRec;

/* ----------------------------------------------------------------------------
 * 9. Retail FormID Catalog (data/catalog.pitm): Items, Races, NPCs
 * ---------------------------------------------------------------------------- */
enum {
    FNV2_ITEM_WEAP = 1u,
    FNV2_ITEM_ARMO = 2u,
    FNV2_ITEM_AMMO = 3u,
    FNV2_ITEM_ALCH = 4u,
    FNV2_ITEM_MISC = 5u,
    FNV2_ITEM_KEYM = 6u
};

typedef struct Fnv2CatalogHeader {
    uint32_t magic;          /* FNV2_MAGIC_PITM */
    uint16_t version;        /* 2 */
    uint16_t flags;
    uint32_t item_count;
    uint32_t race_count;
    uint32_t npc_count;
    uint32_t reserved[3];
} Fnv2CatalogHeader;

typedef struct Fnv2ItemRec {
    uint32_t form_id;
    uint32_t model_id;        /* Primary NIF PMDL key */
    uint32_t txst_override_id;/* MODS -> TXST alternate texture PTEX key (e.g. Vault 21!) */
    uint8_t  item_kind;       /* FNV2_ITEM_* */
    uint8_t  sub_kind;        /* weapon class / armor slot / ammo subtype */
    uint8_t  req_perk;        /* e.g. Power Armor Training */
    uint8_t  mod_mask;
    float    damage_or_dt;
    float    weight;
    uint32_t value;
    uint32_t ammo_form_id;
    char     name[32];
} Fnv2ItemRec;

typedef struct Fnv2RaceRec {
    uint32_t form_id;
    uint32_t body_m_model;
    uint32_t body_f_model;
    uint32_t head_model;
    uint32_t hair_model;
    uint32_t skin_tex_id;
    char     name[24];
} Fnv2RaceRec;

typedef struct Fnv2NpcRec {
    uint32_t form_id;
    uint32_t race_form_id;
    uint32_t armor_form_id;
    uint32_t weapon_form_id;
    uint32_t faction_id;
    uint8_t  is_female;
    uint8_t  voice_type_id;   /* 0..47 index into Fnv2VoiceIndexHeader */
    uint8_t  level;
    uint8_t  flags;           /* bit0=essential, bit1=companion, bit2=merchant, bit3=doctor */
    char     name[32];
} Fnv2NpcRec;

/* ----------------------------------------------------------------------------
 * 10. Retail Story & Dialogue Pack (data/story.psto)
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2StoryHeader {
    uint32_t magic;          /* FNV2_MAGIC_PSTO */
    uint16_t version;        /* 2 */
    uint16_t flags;
    uint32_t quest_count;
    uint32_t dial_count;
    uint32_t note_count;
    uint32_t reserved[3];
} Fnv2StoryHeader;

typedef struct Fnv2QuestRec {
    uint32_t form_id;
    uint16_t stage;
    uint16_t dlc_bit;
    char     title[40];
    char     objective[80];
} Fnv2QuestRec;

typedef struct Fnv2DialRec {
    uint32_t info_form_id;    /* Exact Bethesda INFO FormID -> matches voice_index.pvox! */
    uint32_t speaker_form_id; /* From ANAM or CTDA GetIsID */
    uint32_t quest_form_id;
    uint32_t next_topic_id;   /* From TCLT topic link */
    uint8_t  skill_id;        /* 0..12 (all 13 FNV skills), 0xFF = none */
    uint8_t  skill_req;
    uint8_t  voice_type_id;
    uint8_t  flags;
    char     prompt[48];
    char     response[144];
} Fnv2DialRec;

typedef struct Fnv2NoteRec {
    uint32_t form_id;
    uint16_t dlc_bit;
    uint16_t is_terminal;
    char     title[40];
    char     body[208];
} Fnv2NoteRec;

/* ----------------------------------------------------------------------------
 * 11. Dual-Indexed On-Disk Voice Table (data/voice_index.pvox — 408B RAM!)
 * ---------------------------------------------------------------------------- */
typedef struct Fnv2VoiceTypeSpan {
    uint32_t first_idx;
    uint32_t count;
} Fnv2VoiceTypeSpan;

typedef struct Fnv2VoiceIndexHeader {
    uint32_t          magic;            /* FNV2_MAGIC_PVOX */
    uint16_t          version;          /* 2 */
    uint16_t          pack_count;
    uint32_t          total_entries;    /* Up to ~65,000+ Base + 5 DLC lines */
    uint32_t          voice_type_count; /* FNV2_VOICE_TYPE_COUNT (48) */
    Fnv2VoiceTypeSpan spans[FNV2_VOICE_TYPE_COUNT];
    uint32_t          table_offset;
    uint32_t          crc32;
} Fnv2VoiceIndexHeader;

typedef struct Fnv2VoiceEntry {
    uint32_t info_form_id;    /* Sorted ascending for O(log N) on-disk search */
    uint16_t pack_id;         /* voices_base.pvpk / voices_<dlc>.pvpk */
    uint16_t voice_type_id;   /* 0..47 */
    uint32_t offset;          /* Byte offset inside .pvpk */
    uint32_t size;            /* MP3 frame stream byte length */
} Fnv2VoiceEntry;

/* ----------------------------------------------------------------------------
 * 12. Shared Hash & CRC32 Utilities (Header-Only, Zero Double Precision)
 * ---------------------------------------------------------------------------- */
static inline uint32_t fnv2_hash_str_ci(const char *s) {
    uint32_t h = 2166136261u;
    if (!s) return 0u;
    while (*s) {
        uint8_t c = (uint8_t)*s++;
        if (c == '\\') c = '/';
        if (c >= 'A' && c <= 'Z') c = (uint8_t)(c - 'A' + 'a');
        h ^= c;
        h *= 16777619u;
    }
    return h ? h : 1u;
}

static inline uint32_t fnv2_crc32(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)p[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

#ifdef __cplusplus
}
#endif

#endif /* FNVPSP_V2_H */
