#define _POSIX_C_SOURCE 200809L
#include "pipeline.h"
#include "../fnv_decomp_bridge/fnv_decomp_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <zlib.h>

/*
 * Bethesda TES4 / Fallout: New Vegas ESM/ESP binary record parser (v0.16.0).
 * Cross-hardware port upgrades inspired by fnv_decomp_psvita_port & NVForever:
 *   - Exact GRUP label/kind hierarchy tracking (World Children=1, Cell Children=6/8/9)
 *   - Full placed-model Bethesda record coverage (STAT, SCOL, MSTT, ACTI, FURN, TREE,
 *     LIGH, CONT, DOOR, WEAP, ARMO, MISC, BOOK, ALCH, AMMO, TACT, KEYM, FLOR, NPC_, CREA)
 *   - Editor-marker exclusion & deleted (0x0020) / initially-disabled (0x0800) REFR filtering
 *   - Exact finite-float validation & LAND VHGT 33x33->9x9 heightmap extraction
 */

#define TES4_REC_FLAG_DELETED    0x00000020u
#define TES4_REC_FLAG_DISABLED   0x00000800u
#define TES4_REC_FLAG_COMPRESSED 0x00040000u

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int32_t rd_i32(const uint8_t *p) { return (int32_t)rd_u32(p); }
static uint16_t rd_u16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static float rd_f32(const uint8_t *p) { uint32_t u = rd_u32(p); float f = 0.0f; memcpy(&f, &u, 4); return f; }

typedef struct StringPool {
    char     *blob;
    uint32_t  blob_len;
    uint32_t  blob_cap;
    uint32_t *offsets;
    uint32_t  count;
    uint32_t  cap;
} StringPool;

static uint32_t strpool_add(StringPool *sp, const char *s, size_t len) {
    if (!s || len == 0) return UINT32_MAX;
    if (len > 256) len = 256;
    if (sp->count >= 1000000u) return UINT32_MAX;

    if (sp->count == sp->cap) {
        uint32_t nc = sp->cap ? sp->cap * 2 : 1024;
        uint32_t *no = (uint32_t *)realloc(sp->offsets, nc * sizeof(uint32_t));
        if (!no) return UINT32_MAX;
        sp->offsets = no;
        sp->cap = nc;
    }
    while (sp->blob_len + len + 1 > sp->blob_cap) {
        uint32_t nc = sp->blob_cap ? sp->blob_cap * 2 : 16384;
        char *nb = (char *)realloc(sp->blob, nc);
        if (!nb) return UINT32_MAX;
        sp->blob = nb;
        sp->blob_cap = nc;
    }

    uint32_t id = sp->count++;
    sp->offsets[id] = sp->blob_len;
    memcpy(sp->blob + sp->blob_len, s, len);
    sp->blob[sp->blob_len + len] = '\0';
    sp->blob_len += (uint32_t)(len + 1);
    return id;
}

static void normalize_modl_to_pmdl(const char *raw, size_t raw_len, char *out, size_t cap) {
    size_t n = strnlen(raw, raw_len);
    char tmp[300];
    size_t j = 0;
    for (size_t i = 0; i < n && j + 1 < sizeof(tmp); i++) {
        char c = raw[i];
        if (c == '\\') c = '/';
        tmp[j++] = (char)tolower((unsigned char)c);
    }
    tmp[j] = '\0';
    /* Strip leading slash if any */
    const char *src = tmp;
    while (*src == '/') src++;
    /* FalloutNV.esm MODL paths omit the leading "meshes/" prefix; prepend it so paths match data/meshes/... */
    if (*src && strncmp(src, "meshes/", 7) != 0) {
        snprintf(out, cap, "meshes/%s", src);
    } else {
        snprintf(out, cap, "%s", src);
    }
    char *dot = strrchr(out, '.');
    if (dot && strcasecmp(dot, ".nif") == 0) {
        snprintf(dot, cap - (size_t)(dot - out), ".pmdl");
    }
}

static void normalize_tex_to_ptex(const char *raw, size_t raw_len, char *out_ptex, size_t pcap,
                                  char *out_dds, size_t dcap) {
    size_t n = strnlen(raw, raw_len);
    char tmp[300];
    size_t j = 0;
    for (size_t i = 0; i < n && j + 1 < sizeof(tmp); i++) {
        char c = raw[i];
        if (c == '\\') c = '/';
        tmp[j++] = (char)tolower((unsigned char)c);
    }
    tmp[j] = '\0';
    const char *src = tmp;
    while (*src == '/') src++;
    char joined[320];
    if (*src && strncmp(src, "textures/", 9) != 0) {
        snprintf(joined, sizeof(joined), "textures/%.295s", src);
    } else {
        snprintf(joined, sizeof(joined), "%.315s", src);
    }
    if (out_dds && dcap > 0) {
        snprintf(out_dds, dcap, "%.*s", (int)(dcap - 1u), joined);
    }
    if (out_ptex && pcap > 0) {
        snprintf(out_ptex, pcap, "%.*s", (int)(pcap - 1u), joined);
        char *dot = strrchr(out_ptex, '.');
        if (dot && strcasecmp(dot, ".dds") == 0 && (size_t)(dot - out_ptex) + 6u <= pcap) {
            memcpy(dot, ".ptex", 6u);
        }
    }
}

/* Map all 13 FNV ActorValue skill indices from CTDA conditions to compact PSP dialogue skill IDs */
static uint8_t av_to_skill_id(int32_t av) {
    switch (av) {
        case 45: return 1;  /* Speech */
        case 41: return 2;  /* Guns */
        case 39: return 3;  /* Medicine */
        case 32: return 4;  /* Barter */
        case 43: return 5;  /* Science */
        case 42: return 6;  /* Repair */
        case 34: return 7;  /* Energy Weapons */
        case 35: return 8;  /* Explosives */
        case 37: return 9;  /* Lockpick */
        case 38: return 10; /* Melee Weapons */
        case 44: return 11; /* Sneak */
        case 46: return 12; /* Survival */
        case 47: return 13; /* Unarmed */
        default: return 0;
    }
}

static int is_printable_note_text(const uint8_t *sd, uint32_t slen) {
    if (!sd || slen < 6u) return 0;
    size_t n = strnlen((const char *)sd, slen);
    if (n < 6u) return 0;
    size_t printable = 0;
    for (size_t i = 0; i < n && i < 64u; i++) {
        uint8_t c = sd[i];
        if ((c >= 32u && c <= 126u) || c == '\n' || c == '\r' || c == '\t') printable++;
    }
    size_t checked = (n < 64u) ? n : 64u;
    return (printable * 10u >= checked * 8u) ? 1 : 0;
}

typedef struct TxstRec {
    uint32_t form_id;
    uint32_t load_seq;
    char     ptex_path[192];
    char     dds_path[192];
} TxstRec;

typedef struct LtexRec {
    uint32_t form_id;
    uint32_t load_seq;
    uint32_t txst_form_id;
} LtexRec;

typedef struct RaceRec {
    uint32_t form_id;
    uint32_t load_seq;
    uint32_t head_str_id;
    uint32_t hair_str_id;
} RaceRec;

typedef struct HairRec {
    uint32_t form_id;
    uint32_t load_seq;
    uint32_t model_str_id;
} HairRec;

typedef struct PendingModSwap {
    uint32_t asset_map_idx;
    uint32_t txst_form_id;
    uint16_t submesh_slot;
} PendingModSwap;

typedef struct PendingNpcGear {
    uint32_t asset_map_idx;
    uint32_t race_form_id;
    uint32_t hair_form_id;
    uint32_t tplt_form_id;
    uint32_t cnto_ids[16];
    uint32_t cnto_count;
} PendingNpcGear;

typedef struct LandSplatRec {
    uint32_t land_idx;
    uint32_t btxt_ltex[4];
    uint32_t atxt_ltex[4][FNV_MAX_LAND_ATXT_LAYERS];
    uint8_t  vtxt_alpha[4][FNV_MAX_LAND_ATXT_LAYERS][289];
    uint8_t  has_vtxt[4][FNV_MAX_LAND_ATXT_LAYERS];
    uint8_t  atxt_count[4];
} LandSplatRec;

typedef struct LighDefRec {
    uint32_t form_id;
    uint32_t load_seq;
    float    radius_m;
    uint32_t color_abgr;
    uint16_t flags;
    uint16_t fade_q8;
    uint8_t  skip_place; /* 1 if radius==0, negative, or off-by-default */
} LighDefRec;

typedef struct LootItemRec {
    FnvPspLootItemDef def;
    uint32_t          load_seq;
} LootItemRec;

typedef struct LootContRec {
    uint32_t form_id;
    uint32_t load_seq;
    uint32_t first_entry;
    uint32_t entry_count;
    uint32_t flags;
} LootContRec;

typedef struct IndexBuilder {
    StringPool            strings;
    FnvPspPidxPlugin     *plugins;
    uint32_t              plugin_count, plugin_cap;
    FnvPspPidxCell       *cells;
    uint32_t              cell_count, cell_cap;
    FnvPspPidxEntity     *entities;
    uint32_t              entity_count, entity_cap;
    FnvPspCellRef        *refs;
    uint32_t              ref_count, ref_cap;
    uint32_t              door_count;
    FnvPspAssetMapEntry  *asset_map;
    uint32_t              asset_map_count, asset_map_cap;
    FnvPspDlgTopic       *topics;
    uint32_t              topic_count, topic_cap;
    FnvPspDlgLine        *lines;
    uint32_t              line_count, line_cap;
    FnvPspQuestLogEntry  *qlogs;
    uint32_t              qlog_count, qlog_cap;
    FnvPspCtdaCond       *ctdas;
    uint32_t              ctda_count, ctda_cap;
    LighDefRec           *ligh_defs;
    uint32_t              ligh_def_count, ligh_def_cap;
    LootItemRec          *loot_items;
    uint32_t              loot_item_count, loot_item_cap;
    LootContRec          *loot_conts;
    uint32_t              loot_cont_count, loot_cont_cap;
    FnvPspLootEntry      *loot_entries;
    uint32_t              loot_entry_count, loot_entry_cap;
    FnvPspStoryNoteEntry *notes;
    uint32_t              note_count, note_cap;
    FnvPspMapMarker      *markers;
    uint32_t              marker_count, marker_cap;
    FnvPspTeleportDoor   *doors;
    uint32_t              door_rec_count, door_rec_cap;
    FnvPspLandCell       *lands;
    uint32_t              land_count, land_cap;
    LandSplatRec         *land_splats;
    uint32_t              land_splat_count, land_splat_cap;
    TxstRec              *txsts;
    uint32_t              txst_count, txst_cap;
    LtexRec              *ltexs;
    uint32_t              ltex_count, ltex_cap;
    RaceRec              *races;
    uint32_t              race_count, race_cap;
    HairRec              *hairs;
    uint32_t              hair_count, hair_cap;
    PendingModSwap       *mod_swaps;
    uint32_t              mod_swap_count, mod_swap_cap;
    PendingNpcGear       *npc_gears;
    uint32_t              npc_gear_count, npc_gear_cap;
    uint32_t              current_world_id;
    uint32_t              current_cell_form_id;
    int                   current_cell_idx;
    int                   current_topic_idx;
    PipelineStats        *stats;
} IndexBuilder;

#define IB_GROW(arr, count, cap, max_n, T) do { \
    if ((count) >= (max_n)) return; \
    if ((count) == (cap)) { \
        uint32_t nc = (cap) ? (cap) * 2 : 256; \
        T *na = (T *)realloc((arr), nc * sizeof(T)); \
        if (!na) return; \
        (arr) = na; (cap) = nc; \
    } \
} while (0)

static void ib_add_cell(IndexBuilder *ib, const FnvPspPidxCell *c) {
    IB_GROW(ib->cells, ib->cell_count, ib->cell_cap, 50000u, FnvPspPidxCell);
    ib->current_cell_idx = (int)ib->cell_count;
    ib->cells[ib->cell_count++] = *c;
}
static void ib_add_entity(IndexBuilder *ib, const FnvPspPidxEntity *e) {
    IB_GROW(ib->entities, ib->entity_count, ib->entity_cap, 120000u, FnvPspPidxEntity);
    ib->entities[ib->entity_count++] = *e;
}
static void ib_add_ref(IndexBuilder *ib, const FnvPspCellRef *r) {
    IB_GROW(ib->refs, ib->ref_count, ib->ref_cap, 1500000u, FnvPspCellRef);
    ib->refs[ib->ref_count++] = *r;
}
static void ib_add_asset_map(IndexBuilder *ib, const FnvPspAssetMapEntry *m) {
    IB_GROW(ib->asset_map, ib->asset_map_count, ib->asset_map_cap, 250000u, FnvPspAssetMapEntry);
    ib->asset_map[ib->asset_map_count++] = *m;
}
static void ib_add_topic(IndexBuilder *ib, const FnvPspDlgTopic *t) {
    IB_GROW(ib->topics, ib->topic_count, ib->topic_cap, 60000u, FnvPspDlgTopic);
    ib->current_topic_idx = (int)ib->topic_count;
    ib->topics[ib->topic_count++] = *t;
}
static void ib_add_line(IndexBuilder *ib, const FnvPspDlgLine *l) {
    IB_GROW(ib->lines, ib->line_count, ib->line_cap, 150000u, FnvPspDlgLine);
    ib->lines[ib->line_count++] = *l;
}
static void ib_add_qlog(IndexBuilder *ib, const FnvPspQuestLogEntry *ql) {
    IB_GROW(ib->qlogs, ib->qlog_count, ib->qlog_cap, 60000u, FnvPspQuestLogEntry);
    ib->qlogs[ib->qlog_count++] = *ql;
}
static void ib_add_ctda(IndexBuilder *ib, const FnvPspCtdaCond *c) {
    IB_GROW(ib->ctdas, ib->ctda_count, ib->ctda_cap, 250000u, FnvPspCtdaCond);
    ib->ctdas[ib->ctda_count++] = *c;
}
static void ib_add_ligh_def(IndexBuilder *ib, const LighDefRec *ld) {
    IB_GROW(ib->ligh_defs, ib->ligh_def_count, ib->ligh_def_cap, 16384u, LighDefRec);
    LighDefRec copy = *ld;
    copy.load_seq = ib->ligh_def_count;
    ib->ligh_defs[ib->ligh_def_count++] = copy;
}
static void ib_add_loot_item(IndexBuilder *ib, const FnvPspLootItemDef *def) {
    IB_GROW(ib->loot_items, ib->loot_item_count, ib->loot_item_cap, 65536u, LootItemRec);
    LootItemRec rec;
    rec.def = *def;
    rec.load_seq = ib->loot_item_count;
    ib->loot_items[ib->loot_item_count++] = rec;
}
static void ib_add_loot_entry(IndexBuilder *ib, const FnvPspLootEntry *e) {
    IB_GROW(ib->loot_entries, ib->loot_entry_count, ib->loot_entry_cap, 250000u, FnvPspLootEntry);
    ib->loot_entries[ib->loot_entry_count++] = *e;
}
static void ib_add_loot_cont(IndexBuilder *ib, const LootContRec *c) {
    IB_GROW(ib->loot_conts, ib->loot_cont_count, ib->loot_cont_cap, 65536u, LootContRec);
    LootContRec copy = *c;
    copy.load_seq = ib->loot_cont_count;
    ib->loot_conts[ib->loot_cont_count++] = copy;
}

static int ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !*needle) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static uint8_t classify_chem_id(const char *name, const char *edid) {
    const char *s1 = name ? name : "";
    const char *s2 = edid ? edid : "";
    if (ci_contains(s1, "stealth boy") || ci_contains(s2, "stealthboy")) return (uint8_t)CHEM_STEALTH_BOY;
    if (ci_contains(s1, "fixer")       || ci_contains(s2, "fixer"))      return (uint8_t)CHEM_FIXER;
    if (ci_contains(s1, "turbo")       || ci_contains(s2, "turbo"))      return (uint8_t)CHEM_TURBO;
    if (ci_contains(s1, "psycho")      || ci_contains(s2, "psycho"))     return (uint8_t)CHEM_PSYCHO;
    if (ci_contains(s1, "buffout")     || ci_contains(s2, "buffout"))    return (uint8_t)CHEM_BUFFOUT;
    if (ci_contains(s1, "med-x")       || ci_contains(s2, "medx"))       return (uint8_t)CHEM_MEDX;
    if (ci_contains(s1, "mentat")      || ci_contains(s2, "mentat"))     return (uint8_t)CHEM_MENTATS;
    if (ci_contains(s1, "hydra")       || ci_contains(s2, "hydra"))      return (uint8_t)CHEM_HYDRA;
    if (strcasecmp(s1, "Jet") == 0 || ci_contains(s1, "ultrajet") || ci_contains(s1, "rocket") ||
        ci_contains(s2, "chemjet") || ci_contains(s2, "nvjet")) {
        return (uint8_t)CHEM_JET;
    }
    return 0xFFu;
}

static uint8_t classify_mine_id(const char *name, const char *edid, uint32_t anim_type) {
    const char *s1 = name ? name : "";
    const char *s2 = edid ? edid : "";
    int is_mine = (anim_type == 11u || anim_type == 12u ||
                   ci_contains(s1, "mine") || ci_contains(s2, "mine"));
    if (!is_mine || ci_contains(s1, "miner") || ci_contains(s1, "mineral")) return 0xFFu;
    if (ci_contains(s1, "bottlecap") || ci_contains(s2, "bottlecap")) return (uint8_t)MINE_BOTTLECAP;
    if (ci_contains(s1, "pulse") || ci_contains(s1, "plasma") || ci_contains(s2, "pulse")) return (uint8_t)MINE_PULSE;
    return (uint8_t)MINE_FRAG;
}

static uint8_t classify_armor_archetype(const char *name, const char *edid, int32_t dt) {
    const char *s1 = name ? name : "";
    const char *s2 = edid ? edid : "";
    if (ci_contains(s1, "elite riot") || ci_contains(s2, "eliteriot")) return 23u;
    if (ci_contains(s1, "riot gear")  || ci_contains(s2, "riotgear"))  return 22u;
    if (ci_contains(s1, "t-51")       || ci_contains(s2, "t51"))       return 13u;
    if (ci_contains(s1, "brotherhood") && ci_contains(s1, "t-45"))     return 18u;
    if (ci_contains(s1, "t-45")       || ci_contains(s1, "power armor")) return 7u;
    if (ci_contains(s1, "ranger patrol") || ci_contains(s2, "rangerpatrol")) return 14u;
    if (ci_contains(s1, "ranger")     || ci_contains(s2, "ncrranger")) return 6u;
    if (ci_contains(s1, "centurion")  || ci_contains(s1, "legion"))    return 15u;
    if (ci_contains(s1, "van graff"))                                  return 17u;
    if (ci_contains(s1, "sierra madre"))                               return 19u;
    if (ci_contains(s1, "vault 34"))                                   return 12u;
    if (ci_contains(s1, "vault 21")   || ci_contains(s1, "vault"))     return 0u;
    if (ci_contains(s1, "stealth suit"))                               return 10u;
    if (ci_contains(s1, "assassin"))                                   return 8u;
    if (ci_contains(s1, "joshua"))                                     return 9u;
    if (ci_contains(s1, "ulysses"))                                    return 11u;
    if (ci_contains(s1, "combat armor"))                               return 5u;
    if (ci_contains(s1, "metal armor"))                                return 4u;
    if (ci_contains(s1, "ncr")        || ci_contains(s1, "trooper"))   return 3u;
    if (ci_contains(s1, "powder"))                                     return 2u;
    if (ci_contains(s1, "khan"))                                       return 16u;
    if (ci_contains(s1, "white leg"))                                  return 20u;
    if (ci_contains(s1, "marked"))                                     return 21u;
    if (ci_contains(s1, "benny"))                                      return 26u;
    if (ci_contains(s1, "vera"))                                       return 27u;
    if (ci_contains(s1, "doctor"))                                     return 25u;
    if (ci_contains(s1, "merc"))                                       return 24u;
    if (ci_contains(s1, "leather"))                                    return 1u;
    if (dt >= 22) return 7u;
    if (dt >= 17) return 5u;
    if (dt >= 12) return 4u;
    if (dt >= 9)  return 3u;
    if (dt >= 5)  return 1u;
    return 0u;
}

static void classify_weapon_fields(const char *name, uint32_t anim_type,
                                   uint8_t *out_class, uint8_t *out_ammo_kind) {
    const char *s = name ? name : "";
    if (anim_type == 0u || ci_contains(s, "fist") || ci_contains(s, "knuckle") || ci_contains(s, "glove")) {
        *out_class = (uint8_t)FNV_WCLASS_UNARMED; *out_ammo_kind = 7u; return;
    }
    if (anim_type == 1u || anim_type == 2u || ci_contains(s, "knife") || ci_contains(s, "machete") ||
        ci_contains(s, "sledge") || ci_contains(s, "bat") || ci_contains(s, "blade") || ci_contains(s, "cleaver")) {
        *out_class = (uint8_t)FNV_WCLASS_MELEE; *out_ammo_kind = 7u; return;
    }
    if (anim_type >= 9u || ci_contains(s, "grenade") || ci_contains(s, "mine") ||
        ci_contains(s, "dynamite") || ci_contains(s, "missile") || ci_contains(s, "fat man")) {
        *out_class = (uint8_t)FNV_WCLASS_EXPLOSIVE; *out_ammo_kind = 6u; return;
    }
    if (anim_type == 4u || anim_type == 7u || ci_contains(s, "laser") || ci_contains(s, "plasma") ||
        ci_contains(s, "gauss") || ci_contains(s, "tesla") || ci_contains(s, "recharger")) {
        *out_class = (uint8_t)FNV_WCLASS_ENERGY; *out_ammo_kind = 3u; return;
    }
    *out_class = (uint8_t)FNV_WCLASS_GUN;
    if (ci_contains(s, "shotgun")) *out_ammo_kind = 2u;
    else if (ci_contains(s, "sniper") || ci_contains(s, ".308") || ci_contains(s, "hunting")) *out_ammo_kind = 4u;
    else if (ci_contains(s, ".45") || ci_contains(s, ".357") || ci_contains(s, ".44")) *out_ammo_kind = 5u;
    else if (ci_contains(s, "rifle") || ci_contains(s, "carbine") || ci_contains(s, "5.56")) *out_ammo_kind = 1u;
    else *out_ammo_kind = 0u;
}
static void ib_add_note(IndexBuilder *ib, const FnvPspStoryNoteEntry *nt) {
    IB_GROW(ib->notes, ib->note_count, ib->note_cap, 8192u, FnvPspStoryNoteEntry);
    ib->notes[ib->note_count++] = *nt;
}
static void ib_add_marker(IndexBuilder *ib, const FnvPspMapMarker *mk) {
    IB_GROW(ib->markers, ib->marker_count, ib->marker_cap, 4096u, FnvPspMapMarker);
    ib->markers[ib->marker_count++] = *mk;
}
static void ib_add_door(IndexBuilder *ib, const FnvPspTeleportDoor *dr) {
    IB_GROW(ib->doors, ib->door_rec_count, ib->door_rec_cap, 32768u, FnvPspTeleportDoor);
    ib->doors[ib->door_rec_count++] = *dr;
}
static void ib_add_land(IndexBuilder *ib, const FnvPspLandCell *lc, const LandSplatRec *sp) {
    IB_GROW(ib->lands, ib->land_count, ib->land_cap, 16384u, FnvPspLandCell);
    uint32_t lidx = ib->land_count;
    ib->lands[ib->land_count++] = *lc;
    if (sp) {
        IB_GROW(ib->land_splats, ib->land_splat_count, ib->land_splat_cap, 16384u, LandSplatRec);
        LandSplatRec copy = *sp;
        copy.land_idx = lidx;
        ib->land_splats[ib->land_splat_count++] = copy;
    }
}
static void ib_add_txst(IndexBuilder *ib, const TxstRec *t) {
    IB_GROW(ib->txsts, ib->txst_count, ib->txst_cap, 32768u, TxstRec);
    TxstRec copy = *t;
    copy.load_seq = ib->txst_count;
    ib->txsts[ib->txst_count++] = copy;
}
static void ib_add_ltex(IndexBuilder *ib, const LtexRec *l) {
    IB_GROW(ib->ltexs, ib->ltex_count, ib->ltex_cap, 4096u, LtexRec);
    LtexRec copy = *l;
    copy.load_seq = ib->ltex_count;
    ib->ltexs[ib->ltex_count++] = copy;
}
static void ib_add_race(IndexBuilder *ib, const RaceRec *r) {
    IB_GROW(ib->races, ib->race_count, ib->race_cap, 512u, RaceRec);
    RaceRec copy = *r;
    copy.load_seq = ib->race_count;
    ib->races[ib->race_count++] = copy;
}
static void ib_add_hair(IndexBuilder *ib, const HairRec *h) {
    IB_GROW(ib->hairs, ib->hair_count, ib->hair_cap, 1024u, HairRec);
    HairRec copy = *h;
    copy.load_seq = ib->hair_count;
    ib->hairs[ib->hair_count++] = copy;
}
static void ib_add_mod_swap(IndexBuilder *ib, const PendingModSwap *ms) {
    IB_GROW(ib->mod_swaps, ib->mod_swap_count, ib->mod_swap_cap, 65536u, PendingModSwap);
    ib->mod_swaps[ib->mod_swap_count++] = *ms;
}
static void ib_add_npc_gear(IndexBuilder *ib, const PendingNpcGear *ng) {
    IB_GROW(ib->npc_gears, ib->npc_gear_count, ib->npc_gear_cap, 32768u, PendingNpcGear);
    ib->npc_gears[ib->npc_gear_count++] = *ng;
}

/* Parse Bethesda TES4/FNV LAND->VHGT + BTXT + ATXT/VTXT (4 quadrants, 17x17 weights) per world_form_id */
static void parse_land_subrecords(IndexBuilder *ib, const uint8_t *buf, size_t len) {
    if (ib->current_cell_idx < 0 || (uint32_t)ib->current_cell_idx >= ib->cell_count) return;
    const FnvPspPidxCell *cell = &ib->cells[ib->current_cell_idx];
    if (cell->flags & FNVPSP_CELL_FLAG_INTERIOR) return;

    int have_vhgt = 0;
    FnvPspLandCell lc;
    memset(&lc, 0, sizeof(lc));
    lc.world_form_id = cell->world_form_id ? cell->world_form_id : ib->current_world_id;
    lc.grid_x = cell->grid_x;
    lc.grid_y = cell->grid_y;
    lc.scale_m = 0.05f;

    LandSplatRec sp;
    memset(&sp, 0, sizeof(sp));
    int has_any_tex = 0;
    int cur_atxt_q = -1;
    int cur_atxt_l = -1;

    size_t pos = 0;
    uint32_t pending_xxxx = 0;
    while (pos + 6 <= len) {
        const char *st = (const char *)(buf + pos);
        uint32_t slen = rd_u16(buf + pos + 4);
        pos += 6;
        if (memcmp(st, "XXXX", 4) == 0 && slen == 4 && pos + 4 <= len) {
            pending_xxxx = rd_u32(buf + pos);
            pos += 4;
            continue;
        }
        if (pending_xxxx > 0) { slen = pending_xxxx; pending_xxxx = 0; }
        if (pos + slen > len) break;
        const uint8_t *sd = buf + pos;

        if (memcmp(st, "VHGT", 4) == 0 && slen >= 4u + 33u * 33u) {
            float base_off = rd_f32(sd);
            const int8_t *deltas = (const int8_t *)(sd + 4);
            float h33[33][33];
            float row_acc = base_off;
            float min_h = 1e9f, max_h = -1e9f;
            for (int y = 0; y < 33; y++) {
                row_acc += (float)deltas[y * 33 + 0];
                float col_acc = row_acc;
                for (int x = 0; x < 33; x++) {
                    if (x > 0) col_acc += (float)deltas[y * 33 + x];
                    /* Gamebryo VHGT unit = 8 game units -> 8/70 = 0.114286m true retail scale */
                    float hm = col_acc * (8.0f / 70.0f);
                    h33[y][x] = hm;
                    if (hm < min_h) min_h = hm;
                    if (hm > max_h) max_h = hm;
                }
            }
            float mid = 0.5f * (min_h + max_h);
            float half_span = 0.5f * (max_h - min_h);
            if (half_span < 0.05f) half_span = 0.05f;
            lc.base_height_m = mid;
            lc.scale_m = half_span / 127.0f;
            for (int gy = 0; gy < 9; gy++) {
                int sy = gy * 4;
                for (int gx = 0; gx < 9; gx++) {
                    int sx = gx * 4;
                    float q = (h33[sy][sx] - mid) / lc.scale_m;
                    if (q > 127.0f) q = 127.0f;
                    if (q < -127.0f) q = -127.0f;
                    lc.heights[gy][gx] = (int8_t)q;
                }
            }
            have_vhgt = 1;
        } else if (memcmp(st, "BTXT", 4) == 0 && slen >= 5u) {
            uint32_t ltex_fid = rd_u32(sd);
            uint8_t quad = sd[4];
            if (quad < 4u && ltex_fid != 0u) {
                sp.btxt_ltex[quad] = ltex_fid;
                has_any_tex = 1;
            }
        } else if (memcmp(st, "ATXT", 4) == 0 && slen >= 5u) {
            uint32_t ltex_fid = rd_u32(sd);
            uint8_t quad = sd[4];
            if (quad < 4u && ltex_fid != 0u) {
                if (sp.atxt_count[quad] < FNV_MAX_LAND_ATXT_LAYERS) {
                    int li = (int)sp.atxt_count[quad]++;
                    sp.atxt_ltex[quad][li] = ltex_fid;
                    cur_atxt_q = (int)quad;
                    cur_atxt_l = li;
                    has_any_tex = 1;
                } else {
                    cur_atxt_q = -1;
                    cur_atxt_l = -1;
                }
            }
        } else if (memcmp(st, "VTXT", 4) == 0 && cur_atxt_q >= 0 && cur_atxt_q < 4 &&
                   cur_atxt_l >= 0 && cur_atxt_l < FNV_MAX_LAND_ATXT_LAYERS && slen >= 8u) {
            uint32_t cnt = slen / 8u;
            for (uint32_t i = 0; i < cnt; i++) {
                uint16_t vpos = rd_u16(sd + i * 8u);
                float op = rd_f32(sd + i * 8u + 4u);
                if (vpos < 289u && isfinite(op)) {
                    int iv = (int)lrintf(op * 255.0f);
                    if (iv < 0) iv = 0;
                    if (iv > 255) iv = 255;
                    sp.vtxt_alpha[cur_atxt_q][cur_atxt_l][vpos] = (uint8_t)iv;
                }
            }
            sp.has_vtxt[cur_atxt_q][cur_atxt_l] = 1u;
        }
        pos += slen;
    }
    if (have_vhgt || has_any_tex) {
        ib_add_land(ib, &lc, has_any_tex ? &sp : NULL);
    }
}

static uint32_t dlc_bit_for_name(const char *basename) {
    size_t n = 0;
    const DlcDescriptor *tbl = fnv_get_dlc_table(&n);
    for (size_t i = 0; i < n; i++) {
        if (strcasecmp(basename, tbl[i].esm_name) == 0) return tbl[i].dlc_bit;
    }
    return 0;
}

static int modl_is_editor_marker(const char *norm_pmdl) {
    if (!norm_pmdl || !norm_pmdl[0]) return 0;
    if (strstr(norm_pmdl, "/markers/") != NULL) return 1;
    const char *sl = strrchr(norm_pmdl, '/');
    const char *base = sl ? sl + 1 : norm_pmdl;
    return (strstr(base, "marker") != NULL) ? 1 : 0;
}

static void parse_ref_subrecords(IndexBuilder *ib, const char type[4], uint32_t ref_form_id,
                                 uint32_t rec_flags, const uint8_t *buf, size_t len) {
    /* Cross-hardware port filter (from Vita export_world.py): skip deleted & initially-disabled refs! */
    if ((rec_flags & (TES4_REC_FLAG_DELETED | TES4_REC_FLAG_DISABLED)) != 0u) return;

    FnvPspCellRef cr;
    memset(&cr, 0, sizeof(cr));
    if (ib->current_cell_form_id != 0u) {
        cr.cell_form_id = ib->current_cell_form_id;
    } else if (ib->current_cell_idx >= 0 && (uint32_t)ib->current_cell_idx < ib->cell_count) {
        cr.cell_form_id = ib->cells[ib->current_cell_idx].form_id;
    }
    cr.ref_form_id = ref_form_id;
    cr.scale = 1.0f;
    cr.flags = (uint8_t)(rec_flags & 0xFFu);
    if (memcmp(type, "ACHR", 4) == 0) cr.kind = FNVPSP_REF_KIND_NPC;
    else if (memcmp(type, "ACRE", 4) == 0) cr.kind = FNVPSP_REF_KIND_CREA;
    else cr.kind = FNVPSP_REF_KIND_STATIC;

    int has_name = 0, has_data = 0, is_xmrk = 0, has_xtel = 0;
    uint32_t marker_full_id = UINT32_MAX;
    uint16_t marker_type = 0, marker_flags = 0;
    float xtel_pos[3] = { 0.0f, 0.0f, 0.0f };
    float xtel_yaw = 0.0f;
    size_t pos = 0;
    while (pos + 6 <= len) {
        const char *st = (const char *)(buf + pos);
        uint32_t slen = rd_u16(buf + pos + 4);
        pos += 6;
        if (pos + slen > len) break;
        const uint8_t *sd = buf + pos;
        if (memcmp(st, "NAME", 4) == 0 && slen == 4) {
            cr.base_form_id = rd_u32(sd);
            has_name = 1;
        } else if (memcmp(st, "DATA", 4) == 0 && slen >= 24) {
            cr.pos[0] = rd_f32(sd + 0);
            cr.pos[1] = rd_f32(sd + 4);
            cr.pos[2] = rd_f32(sd + 8);
            cr.rot[0] = rd_f32(sd + 12);
            cr.rot[1] = rd_f32(sd + 16);
            cr.rot[2] = rd_f32(sd + 20);
            has_data = 1;
        } else if (memcmp(st, "XSCL", 4) == 0 && slen == 4) {
            cr.scale = rd_f32(sd);
        } else if (memcmp(st, "XLOC", 4) == 0 && slen >= 1) {
            cr.lock_level = sd[0];
        } else if (memcmp(st, "XOWN", 4) == 0 && slen >= 4) {
            cr.owned = 1u;
        } else if (memcmp(st, "XMRK", 4) == 0) {
            is_xmrk = 1;
        } else if (memcmp(st, "FULL", 4) == 0 && slen > 0) {
            marker_full_id = strpool_add(&ib->strings, (const char *)sd, strnlen((const char *)sd, slen));
        } else if (memcmp(st, "TNAM", 4) == 0 && slen >= 2) {
            marker_type = rd_u16(sd);
        } else if (memcmp(st, "FNAM", 4) == 0 && slen >= 1) {
            marker_flags = (uint16_t)sd[0];
        } else if (memcmp(st, "XTEL", 4) == 0 && slen >= 4) {
            cr.dest_form_id = rd_u32(sd);
            cr.kind = FNVPSP_REF_KIND_DOOR;
            has_xtel = 1;
            if (slen >= 28) {
                xtel_pos[0] = rd_f32(sd + 4);
                xtel_pos[1] = rd_f32(sd + 8);
                xtel_pos[2] = rd_f32(sd + 12);
                xtel_yaw    = rd_f32(sd + 24);
            }
        }
        pos += slen;
    }
    if (is_xmrk && has_data && marker_full_id != UINT32_MAX &&
        isfinite(cr.pos[0]) && isfinite(cr.pos[1]) && isfinite(cr.pos[2])) {
        FnvPspMapMarker mk;
        memset(&mk, 0, sizeof(mk));
        mk.ref_form_id = ref_form_id;
        mk.world_form_id = ib->current_world_id;
        mk.name_str_id = marker_full_id;
        mk.pos[0] = cr.pos[0]; mk.pos[1] = cr.pos[1]; mk.pos[2] = cr.pos[2];
        mk.grid_x = (int16_t)floorf(cr.pos[0] / 4096.0f);
        mk.grid_y = (int16_t)floorf(cr.pos[1] / 4096.0f);
        mk.marker_type = marker_type;
        mk.flags = marker_flags;
        ib_add_marker(ib, &mk);
    }
    if (has_name && has_data &&
        isfinite(cr.pos[0]) && isfinite(cr.pos[1]) && isfinite(cr.pos[2]) &&
        isfinite(cr.rot[0]) && isfinite(cr.rot[1]) && isfinite(cr.rot[2]) &&
        isfinite(cr.scale) && cr.scale > 0.0f) {
        if (has_xtel && cr.dest_form_id != 0u) {
            FnvPspTeleportDoor dr;
            memset(&dr, 0, sizeof(dr));
            dr.src_ref_form_id = ref_form_id;
            dr.src_cell_form_id = cr.cell_form_id;
            dr.dst_ref_form_id = cr.dest_form_id;
            dr.dst_name_str_id = UINT32_MAX;
            dr.src_pos[0] = cr.pos[0]; dr.src_pos[1] = cr.pos[1]; dr.src_pos[2] = cr.pos[2];
            dr.dst_pos[0] = isfinite(xtel_pos[0]) ? xtel_pos[0] : 0.0f;
            dr.dst_pos[1] = isfinite(xtel_pos[1]) ? xtel_pos[1] : 0.0f;
            dr.dst_pos[2] = isfinite(xtel_pos[2]) ? xtel_pos[2] : 0.0f;
            dr.dst_yaw    = isfinite(xtel_yaw) ? xtel_yaw : 0.0f;
            ib_add_door(ib, &dr);
        }
        if (cr.kind == FNVPSP_REF_KIND_DOOR) ib->door_count++;
        ib_add_ref(ib, &cr);
    }
}

static uint32_t parse_mods_first_txst(const uint8_t *sd, uint32_t slen, uint16_t *out_slot) {
    if (slen < 12u) return 0u;
    uint32_t cnt = rd_u32(sd);
    uint32_t off = 4u;
    for (uint32_t i = 0; i < cnt && off + 4u <= slen; i++) {
        uint32_t nlen = rd_u32(sd + off);
        off += 4u;
        if (off + nlen + 8u > slen) break;
        off += nlen;
        uint32_t txst = rd_u32(sd + off);
        uint32_t idx3d = rd_u32(sd + off + 4u);
        off += 8u;
        if (txst != 0u) {
            if (out_slot) *out_slot = (uint16_t)(idx3d & 0xFFFFu);
            return txst;
        }
    }
    return 0u;
}

static void parse_subrecords(IndexBuilder *ib, const char type[4], uint32_t form_id,
                             uint32_t rec_flags, const uint8_t *buf, size_t len) {
    uint32_t edid_id = UINT32_MAX;
    uint32_t full_id = UINT32_MAX;
    uint32_t modl_id = UINT32_MAX;
    uint32_t biped_modl_id = UINT32_MAX;
    uint32_t nam1_id = UINT32_MAX;
    uint32_t rnam_id = UINT32_MAX;
    uint32_t note_body_id = UINT32_MAX;
    uint32_t speaker_form_id = 0;
    uint32_t qsti_id = 0;
    uint32_t txst_form_id = 0;
    uint16_t txst_slot = 0;
    uint32_t biped_txst_form_id = 0;
    uint16_t biped_txst_slot = 0;
    uint32_t ltex_txst_id = 0;
    uint32_t npc_race_id = 0;
    uint32_t npc_hair_id = 0;
    uint32_t npc_tplt_id = 0;
    uint16_t npc_vtck_id = 0xFFFFu;
    uint32_t npc_cnto[16];
    uint32_t npc_cnto_cnt = 0;
    uint32_t npc_flags = 0;
    uint32_t armo_bmdt_flags = 0;
    char     tx00_ptex[192] = "";
    char     tx00_dds[192] = "";
    char     crea_modl_raw[260] = "";
    char     crea_nifz_first[128] = "";
    int16_t gx = 0, gy = 0;
    uint16_t cell_flags = 0;
    int32_t metric_a = 0, metric_b = 0;
    uint16_t cur_qstage = 0;
    uint8_t skill_id = 0, skill_req = 0;
    FnvPspCtdaCond info_ctdas[16];
    uint32_t info_ctda_cnt = 0;

    /* v0.23.0 LIGH / CONT / LVLI / Loot item parsing state */
    int has_ligh_data = 0;
    LighDefRec ligh_rec;
    memset(&ligh_rec, 0, sizeof(ligh_rec));
    ligh_rec.form_id = form_id;
    ligh_rec.fade_q8 = 256u;

    int32_t  item_value = 0;
    float    item_weight = 0.0f;
    int32_t  item_power = 0;
    uint16_t weap_clip = 0;
    uint16_t weap_ap = 22u;
    uint16_t weap_fire_ms = 320u;
    uint8_t  weap_crit = 5u;
    uint32_t weap_anim = 3u;
    float    weap_range_m = 32.0f;
    uint32_t weap_ammo_fid = 0u;
    uint8_t  lvli_chance_none = 0u;
    uint8_t  lvli_flags = 0u;
    FnvPspLootEntry *cont_entries = NULL;
    uint32_t cont_entry_cnt = 0;
    uint32_t cont_entry_cap = 0;

    int is_armo = (memcmp(type, "ARMO", 4) == 0 || memcmp(type, "ARMA", 4) == 0);
    int is_crea = (memcmp(type, "CREA", 4) == 0);
    int is_npc  = (memcmp(type, "NPC_", 4) == 0);
    int is_race = (memcmp(type, "RACE", 4) == 0);
    int is_hair = (memcmp(type, "HAIR", 4) == 0);
    int is_txst = (memcmp(type, "TXST", 4) == 0);
    int is_ltex = (memcmp(type, "LTEX", 4) == 0);
    int is_ligh = (memcmp(type, "LIGH", 4) == 0);
    int is_lvli = (memcmp(type, "LVLI", 4) == 0);
    int is_cont = (memcmp(type, "CONT", 4) == 0);
    int is_weap = (memcmp(type, "WEAP", 4) == 0);
    int is_alch = (memcmp(type, "ALCH", 4) == 0);
    int is_ammo = (memcmp(type, "AMMO", 4) == 0);
    int is_misc = (memcmp(type, "MISC", 4) == 0 || memcmp(type, "KEYM", 4) == 0 || memcmp(type, "BOOK", 4) == 0);

    size_t pos = 0;
    uint32_t pending_xxxx_len = 0;
    while (pos + 6 <= len) {
        const char *st = (const char *)(buf + pos);
        uint32_t slen = rd_u16(buf + pos + 4);
        pos += 6;
        if (memcmp(st, "XXXX", 4) == 0 && slen == 4 && pos + 4 <= len) {
            pending_xxxx_len = rd_u32(buf + pos);
            pos += 4;
            continue;
        }
        if (pending_xxxx_len > 0) { slen = pending_xxxx_len; pending_xxxx_len = 0; }
        if (pos + slen > len) break;
        const uint8_t *sd = buf + pos;

        if (memcmp(st, "EDID", 4) == 0 && slen > 0) {
            edid_id = strpool_add(&ib->strings, (const char *)sd, strnlen((const char *)sd, slen));
        } else if (memcmp(st, "FULL", 4) == 0 && slen > 0) {
            full_id = strpool_add(&ib->strings, (const char *)sd, strnlen((const char *)sd, slen));
        } else if (is_txst && memcmp(st, "TX00", 4) == 0 && slen > 0) {
            normalize_tex_to_ptex((const char *)sd, slen, tx00_ptex, sizeof(tx00_ptex),
                                  tx00_dds, sizeof(tx00_dds));
        } else if (is_ltex && memcmp(st, "TNAM", 4) == 0 && slen == 4) {
            ltex_txst_id = rd_u32(sd);
        } else if (is_crea && memcmp(st, "MODL", 4) == 0 && slen > 0) {
            normalize_modl_to_pmdl((const char *)sd, slen, crea_modl_raw, sizeof(crea_modl_raw));
            if (crea_modl_raw[0] && modl_id == UINT32_MAX && !modl_is_editor_marker(crea_modl_raw)) {
                modl_id = strpool_add(&ib->strings, crea_modl_raw, strlen(crea_modl_raw));
            }
        } else if (is_crea && memcmp(st, "NIFZ", 4) == 0 && slen > 0 && !crea_nifz_first[0]) {
            size_t n = strnlen((const char *)sd, slen);
            if (n > 0) {
                if (n >= sizeof(crea_nifz_first)) n = sizeof(crea_nifz_first) - 1u;
                memcpy(crea_nifz_first, sd, n);
                crea_nifz_first[n] = '\0';
            }
        } else if (is_armo && (memcmp(st, "MOD2", 4) == 0 || memcmp(st, "MOD3", 4) == 0) &&
                   slen > 0 && biped_modl_id == UINT32_MAX) {
            char norm[260];
            normalize_modl_to_pmdl((const char *)sd, slen, norm, sizeof(norm));
            if (norm[0] && !modl_is_editor_marker(norm)) {
                biped_modl_id = strpool_add(&ib->strings, norm, strlen(norm));
            }
        } else if ((memcmp(st, "MODL", 4) == 0 || memcmp(st, "MOD2", 4) == 0 ||
                    memcmp(st, "MOD3", 4) == 0 || memcmp(st, "MOD4", 4) == 0) &&
                   slen > 0 && modl_id == UINT32_MAX) {
            char norm[260];
            normalize_modl_to_pmdl((const char *)sd, slen, norm, sizeof(norm));
            if (norm[0] && !modl_is_editor_marker(norm)) {
                modl_id = strpool_add(&ib->strings, norm, strlen(norm));
            }
        } else if (is_armo && (memcmp(st, "MO2S", 4) == 0 || memcmp(st, "MO3S", 4) == 0) &&
                   biped_txst_form_id == 0u) {
            biped_txst_form_id = parse_mods_first_txst(sd, slen, &biped_txst_slot);
        } else if ((memcmp(st, "MODS", 4) == 0 || memcmp(st, "MO2S", 4) == 0 ||
                    memcmp(st, "MO3S", 4) == 0 || memcmp(st, "MO4S", 4) == 0) &&
                   txst_form_id == 0u) {
            txst_form_id = parse_mods_first_txst(sd, slen, &txst_slot);
        } else if (is_armo && memcmp(st, "BMDT", 4) == 0 && slen >= 4) {
            armo_bmdt_flags = rd_u32(sd);
        } else if (is_npc && memcmp(st, "RNAM", 4) == 0 && slen == 4) {
            npc_race_id = rd_u32(sd);
        } else if (is_npc && memcmp(st, "HNAM", 4) == 0 && slen == 4) {
            npc_hair_id = rd_u32(sd);
        } else if (is_npc && memcmp(st, "TPLT", 4) == 0 && slen == 4) {
            npc_tplt_id = rd_u32(sd);
        } else if (is_npc && memcmp(st, "VTCK", 4) == 0 && slen == 4) {
            npc_vtck_id = (uint16_t)(rd_u32(sd) & 0xFFFFu);
        } else if (is_npc && memcmp(st, "CNTO", 4) == 0 && slen >= 4 && npc_cnto_cnt < 16u) {
            npc_cnto[npc_cnto_cnt++] = rd_u32(sd);
        } else if (memcmp(type, "CELL", 4) == 0) {
            if (memcmp(st, "XCLC", 4) == 0 && slen >= 8) {
                gx = (int16_t)rd_i32(sd);
                gy = (int16_t)rd_i32(sd + 4);
            } else if (memcmp(st, "DATA", 4) == 0 && slen >= 1) {
                cell_flags = (sd[0] & 0x01u) ? FNVPSP_CELL_FLAG_INTERIOR : 0;
            }
        } else if (is_ligh && memcmp(st, "DATA", 4) == 0 && slen >= 16) {
            uint32_t rad_gu = rd_u32(sd + 4);
            uint8_t r = sd[8], g = sd[9], b = sd[10];
            uint32_t lf = rd_u32(sd + 12);
            float rad_m = (float)rad_gu / 70.0f;
            if (rad_gu == 0u || (lf & (0x0004u | 0x0020u)) != 0u) {
                ligh_rec.skip_place = 1u;
            } else {
                if (rad_m < 1.5f) rad_m = 1.5f;
                if (rad_m > 36.0f) rad_m = 36.0f;
            }
            ligh_rec.radius_m = rad_m;
            ligh_rec.color_abgr = 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
            uint16_t pf = 0u;
            if (lf & (0x0008u | 0x0040u)) pf |= FNVPSP_LIGHT_FLICKER;
            if (lf & (0x0080u | 0x0100u)) pf |= FNVPSP_LIGHT_PULSE;
            if (lf & 0x0004u)             pf |= FNVPSP_LIGHT_NEGATIVE;
            if ((int)r > (int)b + 35 && r > 140u) pf |= FNVPSP_LIGHT_FIRE;
            ligh_rec.flags = pf;
            has_ligh_data = 1;
        } else if (is_ligh && memcmp(st, "FNAM", 4) == 0 && slen >= 4) {
            float fade = rd_f32(sd);
            if (isfinite(fade)) {
                if (fade < 0.2f) fade = 0.2f;
                if (fade > 4.0f) fade = 4.0f;
                ligh_rec.fade_q8 = (uint16_t)(fade * 256.0f + 0.5f);
            }
        } else if (is_cont && memcmp(st, "CNTO", 4) == 0 && slen >= 8) {
            uint32_t cfid = rd_u32(sd);
            int32_t ccnt = rd_i32(sd + 4);
            if (cfid != 0u && ccnt > 0) {
                if (cont_entry_cnt == cont_entry_cap) {
                    uint32_t nc = cont_entry_cap ? cont_entry_cap * 2u : 32u;
                    FnvPspLootEntry *ne = (FnvPspLootEntry *)realloc(cont_entries, nc * sizeof(FnvPspLootEntry));
                    if (ne) { cont_entries = ne; cont_entry_cap = nc; }
                }
                if (cont_entry_cnt < cont_entry_cap) {
                    FnvPspLootEntry le = { cfid, 1u, (uint16_t)(ccnt > 65535 ? 65535 : ccnt), 0u };
                    cont_entries[cont_entry_cnt++] = le;
                }
            }
        } else if (is_lvli && memcmp(st, "LVLD", 4) == 0 && slen >= 1) {
            lvli_chance_none = sd[0];
        } else if (is_lvli && memcmp(st, "LVLF", 4) == 0 && slen >= 1) {
            lvli_flags = sd[0];
        } else if (is_lvli && memcmp(st, "LVLO", 4) == 0 && slen >= 10) {
            uint16_t mlvl = rd_u16(sd);
            uint32_t lfid = rd_u32(sd + 4);
            uint16_t lcnt = rd_u16(sd + 8);
            if (lfid != 0u) {
                if (cont_entry_cnt == cont_entry_cap) {
                    uint32_t nc = cont_entry_cap ? cont_entry_cap * 2u : 32u;
                    FnvPspLootEntry *ne = (FnvPspLootEntry *)realloc(cont_entries, nc * sizeof(FnvPspLootEntry));
                    if (ne) { cont_entries = ne; cont_entry_cap = nc; }
                }
                if (cont_entry_cnt < cont_entry_cap) {
                    FnvPspLootEntry le = { lfid, mlvl > 0 ? mlvl : 1u, lcnt > 0 ? lcnt : 1u, 0u };
                    cont_entries[cont_entry_cnt++] = le;
                }
            }
        } else if (is_weap && memcmp(st, "DATA", 4) == 0 && slen >= 14) {
            item_value = rd_i32(sd);
            if (slen >= 12) {
                float w = rd_f32(sd + 8);
                if (isfinite(w) && w >= 0.0f && w < 200.0f) item_weight = w;
            }
            item_power = (int32_t)rd_u16(sd + 12);
            if (slen >= 15 && sd[14] > 0) weap_clip = (uint16_t)sd[14];
            metric_a = item_power;
            metric_b = item_value;
        } else if (is_weap && memcmp(st, "DNAM", 4) == 0 && slen >= 4) {
            weap_anim = rd_u32(sd);
            if (slen >= 16) {
                float rng = rd_f32(sd + 12) / 70.0f;
                if (isfinite(rng) && rng >= 2.5f && rng <= 80.0f) weap_range_m = rng;
            }
            if (slen >= 24) {
                float fr = rd_f32(sd + 20);
                if (isfinite(fr) && fr > 0.25f && fr < 20.0f) {
                    int ms = (int)(1000.0f / fr + 0.5f);
                    if (ms < 100) ms = 100;
                    if (ms > 1400) ms = 1400;
                    weap_fire_ms = (uint16_t)ms;
                }
            }
            if (slen >= 52) {
                float ap = rd_f32(sd + 48);
                if (isfinite(ap) && ap >= 8.0f && ap <= 65.0f) weap_ap = (uint16_t)(ap + 0.5f);
            }
        } else if (is_weap && memcmp(st, "NAM0", 4) == 0 && slen == 4) {
            weap_ammo_fid = rd_u32(sd);
        } else if (is_weap && memcmp(st, "CRDT", 4) == 0 && slen >= 8) {
            float cm = rd_f32(sd + 4);
            if (isfinite(cm) && cm > 0.0f) {
                int cb = (int)(cm * 5.0f + 0.5f);
                if (cb > 50) cb = 50;
                weap_crit = (uint8_t)cb;
            }
        } else if (is_armo && memcmp(st, "DATA", 4) == 0 && slen >= 12) {
            item_value = rd_i32(sd);
            float w = rd_f32(sd + 8);
            if (isfinite(w) && w >= 0.0f && w < 200.0f) item_weight = w;
        } else if (is_armo && memcmp(st, "DNAM", 4) == 0 && slen >= 8) {
            float dt = rd_f32(sd + 4);
            if (isfinite(dt) && dt >= 0.0f && dt < 100.0f) item_power = (int32_t)(dt + 0.5f);
            else item_power = (int32_t)(rd_u16(sd) / 100u);
        } else if (is_alch && memcmp(st, "DATA", 4) == 0 && slen >= 4) {
            float w = rd_f32(sd);
            if (isfinite(w) && w >= 0.0f && w < 100.0f) item_weight = w;
        } else if (is_alch && memcmp(st, "ENIT", 4) == 0 && slen >= 4) {
            item_value = rd_i32(sd);
        } else if (is_ammo && memcmp(st, "DATA", 4) == 0 && slen >= 12) {
            item_value = rd_i32(sd + 8);
            item_power = 1;
        } else if (is_misc && memcmp(st, "DATA", 4) == 0 && slen >= 8) {
            item_value = rd_i32(sd);
            float w = rd_f32(sd + 4);
            if (isfinite(w) && w >= 0.0f && w < 200.0f) item_weight = w;
        } else if ((is_npc || is_crea) && memcmp(st, "ACBS", 4) == 0 && slen >= 12) {
            uint32_t acbs_flags = rd_u32(sd);
            if (acbs_flags & 0x01u) npc_flags |= 1u; /* Female */
            if (acbs_flags & 0x02u) npc_flags |= 4u; /* Essential */
            metric_a = (int16_t)rd_u16(sd + 8);
        } else if (memcmp(type, "QUST", 4) == 0) {
            if (memcmp(st, "INDX", 4) == 0 && slen >= 2) {
                cur_qstage = rd_u16(sd);
                metric_a++;
            } else if (memcmp(st, "CNAM", 4) == 0 && slen > 0) {
                uint32_t tid = strpool_add(&ib->strings, (const char *)sd, strnlen((const char *)sd, slen));
                if (tid != UINT32_MAX) {
                    FnvPspQuestLogEntry ql = { form_id, cur_qstage, 0, tid };
                    ib_add_qlog(ib, &ql);
                }
            } else if (memcmp(st, "NNAM", 4) == 0 && slen > 0) {
                uint32_t tid = strpool_add(&ib->strings, (const char *)sd, strnlen((const char *)sd, slen));
                if (tid != UINT32_MAX) {
                    FnvPspQuestLogEntry ql = { form_id, cur_qstage, 1, tid };
                    ib_add_qlog(ib, &ql);
                }
            }
        } else if (memcmp(type, "DIAL", 4) == 0 && memcmp(st, "QSTI", 4) == 0 && slen == 4) {
            qsti_id = rd_u32(sd);
        } else if (memcmp(type, "NOTE", 4) == 0) {
            if (memcmp(st, "TNAM", 4) == 0 && note_body_id == UINT32_MAX && is_printable_note_text(sd, slen)) {
                note_body_id = strpool_add(&ib->strings, (const char *)sd, strnlen((const char *)sd, slen));
            }
        } else if (memcmp(type, "TERM", 4) == 0) {
            if ((memcmp(st, "DESC", 4) == 0 || memcmp(st, "ITXT", 4) == 0) &&
                note_body_id == UINT32_MAX && is_printable_note_text(sd, slen)) {
                note_body_id = strpool_add(&ib->strings, (const char *)sd, strnlen((const char *)sd, slen));
            }
        } else if (memcmp(type, "INFO", 4) == 0) {
            if (memcmp(st, "NAM1", 4) == 0 && slen > 0) {
                nam1_id = strpool_add(&ib->strings, (const char *)sd, strnlen((const char *)sd, slen));
            } else if (memcmp(st, "RNAM", 4) == 0 && slen > 0) {
                rnam_id = strpool_add(&ib->strings, (const char *)sd, strnlen((const char *)sd, slen));
            } else if (memcmp(st, "ANAM", 4) == 0 && slen == 4) {
                speaker_form_id = rd_u32(sd);
            } else if (memcmp(st, "CTDA", 4) == 0 && slen >= 16) {
                /* FNV CTDA: op(u8), pad[3], value(f32), func(u16), pad[2], param1(i32), param2(i32) */
                uint8_t type_b = sd[0];
                uint8_t comp_op = (uint8_t)((type_b >> 5) & 0x07u);
                if (comp_op > 5u) comp_op = 0u;
                if (type_b & 0x01u) comp_op |= FNVPSP_CTDA_FLAG_OR;
                float val = rd_f32(sd + 4);
                uint16_t func = rd_u16(sd + 8);
                int32_t p1 = rd_i32(sd + 12);
                int32_t p2 = (slen >= 20u) ? rd_i32(sd + 16) : 0;
                if (info_ctda_cnt < 16u && isfinite(val)) {
                    FnvPspCtdaCond cc;
                    cc.comp_op = comp_op;
                    cc.pad = 0u;
                    cc.func_id = func;
                    cc.comp_val = val;
                    cc.param1 = p1;
                    cc.param2 = p2;
                    info_ctdas[info_ctda_cnt++] = cc;
                }
                /* 72 = GetIsID (speaker NPC/CREA FormID) */
                if (func == 72u && speaker_form_id == 0u && p1 != 0) {
                    speaker_form_id = (uint32_t)p1;
                }
                /* 14 = GetActorValue, 494 = GetPermActorValue (canonical FNV opcode; 449 is HasPerk!) */
                if ((func == 14u || func == 494u) && val > 0.0f && val <= 100.0f) {
                    uint8_t sid = av_to_skill_id(p1);
                    if (sid > 0) { skill_id = sid; skill_req = (uint8_t)(val + 0.5f); }
                }
            }
        }

        pos += slen;
    }

    if (is_armo && biped_modl_id != UINT32_MAX) {
        modl_id = biped_modl_id;
    }
    if (is_armo && biped_txst_form_id != 0u) {
        txst_form_id = biped_txst_form_id;
        txst_slot = biped_txst_slot;
    }
    if (is_crea && crea_nifz_first[0] && crea_modl_raw[0]) {
        char *sl = strrchr(crea_modl_raw, '/');
        if (sl) {
            char dir_buf[180];
            size_t dlen = (size_t)(sl - crea_modl_raw);
            if (dlen >= sizeof(dir_buf)) dlen = sizeof(dir_buf) - 1u;
            memcpy(dir_buf, crea_modl_raw, dlen);
            dir_buf[dlen] = '\0';
            char low_nf[128];
            size_t ni = 0;
            for (; crea_nifz_first[ni] && ni + 1u < sizeof(low_nf); ni++) {
                char c = crea_nifz_first[ni];
                if (c == '\\') c = '/';
                low_nf[ni] = (char)tolower((unsigned char)c);
            }
            low_nf[ni] = '\0';
            char joined[320];
            snprintf(joined, sizeof(joined), "%s/%s", dir_buf, low_nf);
            char *dot = strrchr(joined, '.');
            if (dot && strcasecmp(dot, ".nif") == 0 && (size_t)(dot - joined) + 6u <= sizeof(joined)) {
                memcpy(dot, ".pmdl", 6u);
            }
            modl_id = strpool_add(&ib->strings, joined, strlen(joined));
        }
    }

    if (is_txst) {
        if (tx00_ptex[0]) {
            TxstRec tr;
            memset(&tr, 0, sizeof(tr));
            tr.form_id = form_id;
            snprintf(tr.ptex_path, sizeof(tr.ptex_path), "%s", tx00_ptex);
            snprintf(tr.dds_path, sizeof(tr.dds_path), "%s", tx00_dds);
            ib_add_txst(ib, &tr);
        }
        free(cont_entries);
        return;
    }
    if (is_ltex) {
        if (ltex_txst_id != 0u) {
            LtexRec lr = { form_id, 0u, ltex_txst_id };
            ib_add_ltex(ib, &lr);
        }
        free(cont_entries);
        return;
    }
    if (is_race) {
        RaceRec rr = { form_id, 0u, modl_id, UINT32_MAX };
        ib_add_race(ib, &rr);
        free(cont_entries);
        return;
    }
    if (is_hair) {
        if (modl_id != UINT32_MAX) {
            HairRec hr = { form_id, 0u, modl_id };
            ib_add_hair(ib, &hr);
        }
        free(cont_entries);
        return;
    }

    if (is_ligh && has_ligh_data) {
        ib_add_ligh_def(ib, &ligh_rec);
    }
    if (is_lvli || (is_cont && cont_entry_cnt > 0u)) {
        uint32_t start_e = ib->loot_entry_count;
        for (uint32_t ei = 0; ei < cont_entry_cnt; ei++) {
            ib_add_loot_entry(ib, &cont_entries[ei]);
        }
        uint32_t added = ib->loot_entry_count - start_e;
        if (added > 0u || is_lvli) {
            LootContRec lc;
            memset(&lc, 0, sizeof(lc));
            lc.form_id = form_id;
            lc.first_entry = start_e;
            lc.entry_count = added;
            if (is_lvli) {
                lc.flags |= FNVPSP_LOOT_FLAG_IS_LVLI;
                if (lvli_flags & 0x01u) lc.flags |= FNVPSP_LOOT_FLAG_CALC_ALL_LVLS;
                if (lvli_flags & 0x02u) lc.flags |= FNVPSP_LOOT_FLAG_CALC_EACH_ITEM;
                lc.flags |= ((uint32_t)lvli_chance_none << 8);
            }
            ib_add_loot_cont(ib, &lc);
        }
    }
    free(cont_entries);
    cont_entries = NULL;
    if (is_weap || is_armo || is_alch || is_ammo || is_misc) {
        const char *disp = (full_id != UINT32_MAX && full_id < ib->strings.count)
                           ? (ib->strings.blob + ib->strings.offsets[full_id])
                           : ((edid_id != UINT32_MAX && edid_id < ib->strings.count)
                              ? (ib->strings.blob + ib->strings.offsets[edid_id]) : NULL);
        const char *ed = (edid_id != UINT32_MAX && edid_id < ib->strings.count)
                         ? (ib->strings.blob + ib->strings.offsets[edid_id]) : "";
        if (disp && disp[0]) {
            FnvPspLootItemDef def;
            memset(&def, 0, sizeof(def));
            def.form_id = form_id;
            def.chem_id = 0xFFu;
            def.mine_id = 0xFFu;
            snprintf(def.name, sizeof(def.name), "%.27s", disp);
            def.value = item_value > 0 ? item_value : 5;
            def.weight_q8 = (uint16_t)((item_weight >= 0.0f && item_weight <= 250.0f)
                                       ? (item_weight * 256.0f + 0.5f) : 0.0f);
            if (is_weap) {
                def.item_kind = (uint8_t)FNV_ITEM_WEAPON;
                def.mine_id = classify_mine_id(disp, ed, weap_anim);
                classify_weapon_fields(disp, weap_anim, &def.weapon_class, &def.ammo_kind);
                def.crit_bonus = weap_crit;
                def.clip_size = weap_clip > 0 ? weap_clip : 8u;
                def.ap_cost = weap_ap;
                def.fire_ms = weap_fire_ms;
                def.stat_power = item_power > 0 ? item_power : 12;
                def.range_m = weap_range_m;
                def.ammo_form_id = weap_ammo_fid;
            } else if (is_armo) {
                def.item_kind = (uint8_t)FNV_ITEM_ARMOR;
                def.stat_power = item_power > 0 ? item_power : 4;
                def.weapon_class = classify_armor_archetype(disp, ed, def.stat_power);
            } else if (is_alch) {
                def.item_kind = (uint8_t)FNV_ITEM_AID;
                def.chem_id = classify_chem_id(disp, ed);
                def.stat_power = item_power > 0 ? item_power : 25;
            } else if (is_ammo) {
                def.item_kind = (uint8_t)FNV_ITEM_AMMO;
                def.stat_power = 1;
            } else {
                def.item_kind = (uint8_t)FNV_ITEM_MISC;
                def.stat_power = 0;
            }
            ib_add_loot_item(ib, &def);
        }
    }
    if (is_lvli) return;

    if (memcmp(type, "WRLD", 4) == 0) {
        ib->current_world_id = form_id;
        ib->stats->worldspaces++;
        if (edid_id != UINT32_MAX && edid_id < ib->strings.count) {
            const char *wed = ib->strings.blob + ib->strings.offsets[edid_id];
            if (wed && wed[0]) {
                int updated = 0;
                for (uint32_t wi = 0; wi < ib->stats->world_map_count; wi++) {
                    if (strcasecmp(ib->stats->world_map[wi].edid, wed) == 0) {
                        ib->stats->world_map[wi].form_id = form_id;
                        updated = 1;
                        break;
                    }
                }
                if (!updated && ib->stats->world_map_count < 32u) {
                    PipelineWorldMapEntry *we = &ib->stats->world_map[ib->stats->world_map_count++];
                    snprintf(we->edid, sizeof(we->edid), "%.31s", wed);
                    we->form_id = form_id;
                }
            }
        }
        FnvPspPidxEntity e = { form_id, { 'W','R','L','D' }, edid_id, full_id, rec_flags, 0, 0 };
        ib_add_entity(ib, &e);
    } else if (memcmp(type, "CELL", 4) == 0) {
        ib->stats->cells++;
        FnvPspPidxCell c = { form_id, (cell_flags & FNVPSP_CELL_FLAG_INTERIOR) ? 0u : ib->current_world_id,
                             gx, gy, 0, cell_flags, full_id, edid_id };
        ib_add_cell(ib, &c);
    } else if (memcmp(type, "DIAL", 4) == 0) {
        ib->stats->dialogues++;
        FnvPspDlgTopic t;
        memset(&t, 0, sizeof(t));
        t.form_id = form_id;
        t.prompt_str_id = (full_id != UINT32_MAX) ? full_id : edid_id;
        t.first_line = ib->line_count;
        t.quest_form_id = qsti_id;
        t.flags = rec_flags;
        ib_add_topic(ib, &t);
    } else if (memcmp(type, "NOTE", 4) == 0 || memcmp(type, "TERM", 4) == 0) {
        uint32_t title_id = (full_id != UINT32_MAX) ? full_id : edid_id;
        if (title_id != UINT32_MAX && note_body_id != UINT32_MAX) {
            FnvPspStoryNoteEntry nt;
            memset(&nt, 0, sizeof(nt));
            nt.form_id = form_id;
            nt.title_str_id = title_id;
            nt.body_str_id = note_body_id;
            nt.is_terminal = (memcmp(type, "TERM", 4) == 0) ? 1u : 0u;
            ib_add_note(ib, &nt);
        }
    } else if (memcmp(type, "INFO", 4) == 0) {
        ib->stats->info_lines++;
        if (nam1_id != UINT32_MAX) {
            FnvPspDlgLine ln;
            memset(&ln, 0, sizeof(ln));
            ln.form_id = form_id;
            ln.topic_form_id = (ib->current_topic_idx >= 0) ? ib->topics[ib->current_topic_idx].form_id : 0u;
            ln.speaker_form_id = speaker_form_id;
            ln.text_str_id = nam1_id;
            ln.prompt_str_id = rnam_id;
            ln.skill_id = skill_id;
            ln.skill_req = skill_req;
            ln.first_cond = ib->ctda_count;
            uint32_t before_c = ib->ctda_count;
            for (uint32_t ci = 0; ci < info_ctda_cnt; ci++) {
                ib_add_ctda(ib, &info_ctdas[ci]);
            }
            ln.cond_count = (uint16_t)(ib->ctda_count - before_c);
            ib_add_line(ib, &ln);
            if (ib->current_topic_idx >= 0 && (uint32_t)ib->current_topic_idx < ib->topic_count) {
                ib->topics[ib->current_topic_idx].line_count++;
            }
        }
    } else {
        if (memcmp(type, "NPC_", 4) == 0) ib->stats->npcs++;
        else if (memcmp(type, "CREA", 4) == 0) ib->stats->creatures++;
        else if (memcmp(type, "WEAP", 4) == 0) ib->stats->weapons++;
        else if (memcmp(type, "ARMO", 4) == 0) ib->stats->armors++;
        else if (memcmp(type, "STAT", 4) == 0) ib->stats->statics++;
        else if (memcmp(type, "CONT", 4) == 0) ib->stats->containers++;
        else if (memcmp(type, "QUST", 4) == 0) ib->stats->quests++;

        if (memcmp(type, "NPC_", 4) == 0 || memcmp(type, "CREA", 4) == 0 ||
            memcmp(type, "WEAP", 4) == 0 || memcmp(type, "ARMO", 4) == 0 ||
            memcmp(type, "QUST", 4) == 0) {
            FnvPspPidxEntity e;
            memset(&e, 0, sizeof(e));
            e.form_id = form_id;
            memcpy(e.rec_type, type, 4);
            e.edid_str_id = edid_id;
            e.name_str_id = full_id;
            e.flags = rec_flags;
            e.metric_a = metric_a;
            e.metric_b = metric_b;
            ib_add_entity(ib, &e);
        }

        if (modl_id != UINT32_MAX || is_npc || is_crea || is_armo ||
            memcmp(type, "STAT", 4) == 0 || memcmp(type, "SCOL", 4) == 0 ||
            memcmp(type, "MSTT", 4) == 0 || memcmp(type, "ACTI", 4) == 0 ||
            memcmp(type, "FURN", 4) == 0 || memcmp(type, "TREE", 4) == 0 ||
            memcmp(type, "DOOR", 4) == 0 || memcmp(type, "CONT", 4) == 0 ||
            memcmp(type, "TERM", 4) == 0 || memcmp(type, "WEAP", 4) == 0) {
            FnvPspAssetMapEntry m;
            memset(&m, 0, sizeof(m));
            m.form_id = form_id;
            memcpy(m.rec_type, type, 4);
            m.name_str_id = (full_id != UINT32_MAX) ? full_id : edid_id;
            m.model_str_id = modl_id;
            m.stat_a = metric_a;
            m.stat_b = metric_b;
            m.txst_diffuse_str_id = UINT32_MAX;
            m.head_str_id = UINT32_MAX;
            m.hair_str_id = UINT32_MAX;
            m.hat_str_id = UINT32_MAX;
            m.race_form_id = npc_race_id;
            m.voice_type_id = npc_vtck_id;
            m.flags = npc_flags;
            if (is_armo && (armo_bmdt_flags & ((1u << 0) | (1u << 1) | (1u << 11))) != 0u &&
                (armo_bmdt_flags & (1u << 2)) == 0u) {
                m.flags |= 2u; /* Headgear / Hat / Helmet (not UpperBody) */
            }
            uint32_t am_idx = ib->asset_map_count;
            ib_add_asset_map(ib, &m);
            if (ib->asset_map_count > am_idx) {
                if (txst_form_id != 0u) {
                    PendingModSwap ms = { am_idx, txst_form_id, txst_slot };
                    ib_add_mod_swap(ib, &ms);
                }
                if (is_npc && (npc_race_id != 0u || npc_hair_id != 0u || npc_tplt_id != 0u || npc_cnto_cnt > 0u)) {
                    PendingNpcGear ng;
                    memset(&ng, 0, sizeof(ng));
                    ng.asset_map_idx = am_idx;
                    ng.race_form_id = npc_race_id;
                    ng.hair_form_id = npc_hair_id;
                    ng.tplt_form_id = npc_tplt_id;
                    ng.cnto_count = npc_cnto_cnt;
                    memcpy(ng.cnto_ids, npc_cnto, npc_cnto_cnt * sizeof(uint32_t));
                    ib_add_npc_gear(ib, &ng);
                }
            }
        }
    }
}

static int is_placed_model_type(const char type[4]) {
    /* Full Bethesda FNV MODEL_TYPES + TXST/LTEX/RACE/HAIR/ARMA set (v0.22.0) */
    static const char *const kTypes[] = {
        "WRLD", "CELL", "TXST", "LTEX", "RACE", "HAIR", "NPC_", "CREA", "WEAP", "ARMO", "ARMA",
        "STAT", "SCOL", "MSTT", "ACTI", "CONT", "LVLI", "DOOR", "FURN", "TREE", "LIGH", "MISC",
        "BOOK", "ALCH", "AMMO", "TACT", "KEYM", "FLOR", "QUST", "DIAL", "INFO", "NOTE", "TERM"
    };
    for (size_t i = 0; i < sizeof(kTypes) / sizeof(kTypes[0]); i++) {
        if (memcmp(type, kTypes[i], 4) == 0) return 1;
    }
    return 0;
}

static void walk_records(IndexBuilder *ib, FnvPspPidxPlugin *plug,
                         const uint8_t *buf, size_t start, size_t end, int depth) {
    if (depth > 8) return;
    size_t pos = start;
    while (pos + 24 <= end) {
        const char *type = (const char *)(buf + pos);
        uint32_t data_size = rd_u32(buf + pos + 4);
        if (memcmp(type, "GRUP", 4) == 0) {
            if (data_size < 24 || pos + data_size > end) break;
            plug->group_count++;
            /* Track exact Bethesda GRUP label/kind hierarchy (World Children=1, Cell Children=6/8/9)! */
            uint32_t grp_label = rd_u32(buf + pos + 8);
            int32_t  grp_kind  = rd_i32(buf + pos + 12);
            uint32_t prev_world = ib->current_world_id;
            uint32_t prev_cell  = ib->current_cell_form_id;
            if (grp_kind == 1) {
                ib->current_world_id = grp_label;
            } else if (grp_kind == 6 || grp_kind == 8 || grp_kind == 9) {
                ib->current_cell_form_id = grp_label;
            }
            walk_records(ib, plug, buf, pos + 24, pos + data_size, depth + 1);
            ib->current_world_id = prev_world;
            ib->current_cell_form_id = prev_cell;
            pos += data_size;
            continue;
        }
        if (pos + 24 + data_size > end) break;
        uint32_t rec_flags = rd_u32(buf + pos + 8);
        uint32_t form_id = rd_u32(buf + pos + 12);
        const uint8_t *payload = buf + pos + 24;
        plug->record_count++;

        int is_ref = (memcmp(type, "REFR", 4) == 0 || memcmp(type, "ACHR", 4) == 0 || memcmp(type, "ACRE", 4) == 0);
        int is_land = (memcmp(type, "LAND", 4) == 0);
        int want_sub = is_placed_model_type(type);

        if (is_land) {
            if ((rec_flags & TES4_REC_FLAG_COMPRESSED) && data_size >= 4) {
                uint32_t raw_len = rd_u32(payload);
                if (raw_len > 0 && raw_len <= 1024u * 1024u) {
                    uint8_t *raw = (uint8_t *)malloc(raw_len);
                    if (raw) {
                        uLongf dlen = raw_len;
                        if (uncompress(raw, &dlen, payload + 4, data_size - 4) == Z_OK) {
                            parse_land_subrecords(ib, raw, (size_t)dlen);
                        }
                        free(raw);
                    }
                }
            } else {
                parse_land_subrecords(ib, payload, data_size);
            }
        } else if (is_ref) {
            ib->stats->references++;
            if (ib->current_cell_idx >= 0 && (uint32_t)ib->current_cell_idx < ib->cell_count &&
                ib->cells[ib->current_cell_idx].refr_count < 65535u) {
                ib->cells[ib->current_cell_idx].refr_count++;
            }
            if ((rec_flags & TES4_REC_FLAG_COMPRESSED) && data_size >= 4) {
                uint32_t raw_len = rd_u32(payload);
                if (raw_len > 0 && raw_len <= 1024u * 1024u) {
                    uint8_t *raw = (uint8_t *)malloc(raw_len);
                    if (raw) {
                        uLongf dlen = raw_len;
                        if (uncompress(raw, &dlen, payload + 4, data_size - 4) == Z_OK) {
                            parse_ref_subrecords(ib, type, form_id, rec_flags, raw, (size_t)dlen);
                        }
                        free(raw);
                    }
                }
            } else {
                parse_ref_subrecords(ib, type, form_id, rec_flags, payload, data_size);
            }
        } else if (want_sub) {
            if ((rec_flags & TES4_REC_FLAG_COMPRESSED) && data_size >= 4) {
                uint32_t raw_len = rd_u32(payload);
                if (raw_len > 0 && raw_len <= 16u * 1024u * 1024u) {
                    uint8_t *raw = (uint8_t *)malloc(raw_len);
                    if (raw) {
                        uLongf dlen = raw_len;
                        if (uncompress(raw, &dlen, payload + 4, data_size - 4) == Z_OK) {
                            parse_subrecords(ib, type, form_id, rec_flags, raw, (size_t)dlen);
                        }
                        free(raw);
                    }
                }
            } else {
                parse_subrecords(ib, type, form_id, rec_flags, payload, data_size);
            }
        }
        pos += 24 + data_size;
    }
}

static int cmp_cell_ref_by_cell(const void *a, const void *b) {
    const FnvPspCellRef *ra = (const FnvPspCellRef *)a;
    const FnvPspCellRef *rb = (const FnvPspCellRef *)b;
    if (ra->cell_form_id < rb->cell_form_id) return -1;
    if (ra->cell_form_id > rb->cell_form_id) return 1;
    if (ra->ref_form_id < rb->ref_form_id) return -1;
    return (ra->ref_form_id > rb->ref_form_id) ? 1 : 0;
}

static int cmp_asset_map_by_form(const void *a, const void *b) {
    const FnvPspAssetMapEntry *ma = (const FnvPspAssetMapEntry *)a;
    const FnvPspAssetMapEntry *mb = (const FnvPspAssetMapEntry *)b;
    if (ma->form_id < mb->form_id) return -1;
    return (ma->form_id > mb->form_id) ? 1 : 0;
}

typedef struct RefCellPair { uint32_t ref_id; uint32_t seq; uint32_t cell_id; } RefCellPair;
typedef struct CellMetaPair {
    uint32_t cell_id;
    uint32_t seq;
    uint32_t world_id;
    uint32_t name_id;
    int16_t  gx;
    int16_t  gy;
    uint16_t flags;
    uint32_t is_int;
} CellMetaPair;
typedef struct FormIdxPair { uint32_t form_id; uint32_t idx; } FormIdxPair;

static int cmp_ref_pair_sort(const void *a, const void *b) {
    const RefCellPair *ra = (const RefCellPair *)a, *rb = (const RefCellPair *)b;
    if (ra->ref_id != rb->ref_id) return (ra->ref_id < rb->ref_id) ? -1 : 1;
    return (ra->seq < rb->seq) ? -1 : (ra->seq > rb->seq ? 1 : 0);
}
static int cmp_ref_pair(const void *a, const void *b) {
    uint32_t x = ((const RefCellPair *)a)->ref_id;
    uint32_t y = ((const RefCellPair *)b)->ref_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_cell_meta_sort(const void *a, const void *b) {
    const CellMetaPair *ca = (const CellMetaPair *)a, *cb = (const CellMetaPair *)b;
    if (ca->cell_id != cb->cell_id) return (ca->cell_id < cb->cell_id) ? -1 : 1;
    return (ca->seq < cb->seq) ? -1 : (ca->seq > cb->seq ? 1 : 0);
}
static int cmp_cell_meta(const void *a, const void *b) {
    uint32_t x = ((const CellMetaPair *)a)->cell_id;
    uint32_t y = ((const CellMetaPair *)b)->cell_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_form_idx_sort(const void *a, const void *b) {
    const FormIdxPair *fa = (const FormIdxPair *)a, *fb = (const FormIdxPair *)b;
    if (fa->form_id != fb->form_id) return (fa->form_id < fb->form_id) ? -1 : 1;
    return (fa->idx < fb->idx) ? -1 : (fa->idx > fb->idx ? 1 : 0);
}
static int cmp_form_idx(const void *a, const void *b) {
    uint32_t x = ((const FormIdxPair *)a)->form_id;
    uint32_t y = ((const FormIdxPair *)b)->form_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_txst_sort(const void *a, const void *b) {
    const TxstRec *ta = (const TxstRec *)a, *tb = (const TxstRec *)b;
    if (ta->form_id != tb->form_id) return (ta->form_id < tb->form_id) ? -1 : 1;
    return (ta->load_seq < tb->load_seq) ? -1 : (ta->load_seq > tb->load_seq ? 1 : 0);
}
static int cmp_txst_by_form(const void *a, const void *b) {
    uint32_t x = ((const TxstRec *)a)->form_id;
    uint32_t y = ((const TxstRec *)b)->form_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_ltex_sort(const void *a, const void *b) {
    const LtexRec *la = (const LtexRec *)a, *lb = (const LtexRec *)b;
    if (la->form_id != lb->form_id) return (la->form_id < lb->form_id) ? -1 : 1;
    return (la->load_seq < lb->load_seq) ? -1 : (la->load_seq > lb->load_seq ? 1 : 0);
}
static int cmp_ltex_by_form(const void *a, const void *b) {
    uint32_t x = ((const LtexRec *)a)->form_id;
    uint32_t y = ((const LtexRec *)b)->form_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_race_sort(const void *a, const void *b) {
    const RaceRec *ra = (const RaceRec *)a, *rb = (const RaceRec *)b;
    if (ra->form_id != rb->form_id) return (ra->form_id < rb->form_id) ? -1 : 1;
    return (ra->load_seq < rb->load_seq) ? -1 : (ra->load_seq > rb->load_seq ? 1 : 0);
}
static int cmp_race_by_form(const void *a, const void *b) {
    uint32_t x = ((const RaceRec *)a)->form_id;
    uint32_t y = ((const RaceRec *)b)->form_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_hair_sort(const void *a, const void *b) {
    const HairRec *ha = (const HairRec *)a, *hb = (const HairRec *)b;
    if (ha->form_id != hb->form_id) return (ha->form_id < hb->form_id) ? -1 : 1;
    return (ha->load_seq < hb->load_seq) ? -1 : (ha->load_seq > hb->load_seq ? 1 : 0);
}
static int cmp_hair_by_form(const void *a, const void *b) {
    uint32_t x = ((const HairRec *)a)->form_id;
    uint32_t y = ((const HairRec *)b)->form_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_door_by_src_ref(const void *a, const void *b) {
    const FnvPspTeleportDoor *da = (const FnvPspTeleportDoor *)a;
    const FnvPspTeleportDoor *db = (const FnvPspTeleportDoor *)b;
    if (da->src_ref_form_id < db->src_ref_form_id) return -1;
    return (da->src_ref_form_id > db->src_ref_form_id) ? 1 : 0;
}
static int cmp_ligh_def_sort(const void *a, const void *b) {
    const LighDefRec *la = (const LighDefRec *)a, *lb = (const LighDefRec *)b;
    if (la->form_id != lb->form_id) return (la->form_id < lb->form_id) ? -1 : 1;
    return (la->load_seq < lb->load_seq) ? -1 : (la->load_seq > lb->load_seq ? 1 : 0);
}
static int cmp_ligh_def_by_form(const void *a, const void *b) {
    uint32_t x = ((const LighDefRec *)a)->form_id;
    uint32_t y = ((const LighDefRec *)b)->form_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_point_light_sort(const void *a, const void *b) {
    const FnvPspPointLight *la = (const FnvPspPointLight *)a;
    const FnvPspPointLight *lb = (const FnvPspPointLight *)b;
    if (la->world_form_id != lb->world_form_id) return (la->world_form_id < lb->world_form_id) ? -1 : 1;
    if (la->cell_form_id != lb->cell_form_id)   return (la->cell_form_id < lb->cell_form_id) ? -1 : 1;
    if (la->ref_form_id != lb->ref_form_id)     return (la->ref_form_id < lb->ref_form_id) ? -1 : 1;
    return 0;
}
static int cmp_loot_item_sort(const void *a, const void *b) {
    const LootItemRec *ia = (const LootItemRec *)a, *ib = (const LootItemRec *)b;
    if (ia->def.form_id != ib->def.form_id) return (ia->def.form_id < ib->def.form_id) ? -1 : 1;
    return (ia->load_seq < ib->load_seq) ? -1 : (ia->load_seq > ib->load_seq ? 1 : 0);
}
static int cmp_loot_cont_sort(const void *a, const void *b) {
    const LootContRec *ca = (const LootContRec *)a, *cb = (const LootContRec *)b;
    if (ca->form_id != cb->form_id) return (ca->form_id < cb->form_id) ? -1 : 1;
    return (ca->load_seq < cb->load_seq) ? -1 : (ca->load_seq > cb->load_seq ? 1 : 0);
}

static const char *strpool_get(const StringPool *sp, uint32_t id) {
    if (id == UINT32_MAX || id >= sp->count) return NULL;
    uint32_t off = sp->offsets[id];
    return (off < sp->blob_len) ? (sp->blob + off) : NULL;
}

static int path_is_arch_kit(const char *p) {
    if (!p) return 0;
    return (strstr(p, "architecture/") != NULL || strstr(p, "interiors/") != NULL ||
            strstr(p, "dungeons/") != NULL || strstr(p, "buildings/") != NULL ||
            strstr(p, "nv_vault") != NULL || strstr(p, "_int_") != NULL ||
            strstr(p, "house") != NULL || strstr(p, "saloon") != NULL ||
            strstr(p, "casino") != NULL || strstr(p, "room") != NULL);
}

static int path_has_delim_token(const char *p, const char *tok) {
    size_t tl = strlen(tok);
    for (const char *q = strstr(p, tok); q; q = strstr(q + 1, tok)) {
        int left_ok = (q == p || q[-1] == '/' || q[-1] == '_' || q[-1] == '-' || q[-1] == '.');
        char rc = q[tl];
        int right_ok = (rc == '\0' || rc == '/' || rc == '_' || rc == '-' || rc == '.' || (rc >= '0' && rc <= '9'));
        if (left_ok && right_ok) return 1;
    }
    return 0;
}

static int path_is_hat_name(const char *p) {
    if (!p) return 0;
    return (path_has_delim_token(p, "hat") || path_has_delim_token(p, "cap") ||
            strstr(p, "helm") != NULL || strstr(p, "headgear") != NULL ||
            strstr(p, "glasses") != NULL || strstr(p, "bandana") != NULL);
}

int esm_build_index_ex(const char * const *esm_paths,
                       size_t esm_count,
                       const char *asset_root_dir,
                       const char *out_dir,
                       PipelineStats *stats) {
    IndexBuilder ib;
    memset(&ib, 0, sizeof(ib));
    ib.current_cell_idx = -1;
    ib.current_topic_idx = -1;
    ib.stats = stats;

    for (size_t i = 0; i < esm_count; i++) {
        const char *path = esm_paths[i];
        FILE *fp = fopen(path, "rb");
        if (!fp) continue;
        uint64_t fsize = fs_file_size(path);
        if (fsize < 24 || fsize > 600u * 1024u * 1024u) { fclose(fp); continue; }
        uint8_t *data = (uint8_t *)malloc((size_t)fsize);
        if (!data) { fclose(fp); continue; }
        if (fread(data, 1, (size_t)fsize, fp) != (size_t)fsize) { free(data); fclose(fp); continue; }
        fclose(fp);
        if (memcmp(data, "TES4", 4) != 0) { free(data); continue; }

        const char *slash = strrchr(path, '/');
        const char *base = slash ? slash + 1 : path;
        if (ib.plugin_count == ib.plugin_cap) {
            uint32_t nc = ib.plugin_cap ? ib.plugin_cap * 2 : 16;
            FnvPspPidxPlugin *np = (FnvPspPidxPlugin *)realloc(ib.plugins, nc * sizeof(FnvPspPidxPlugin));
            if (!np) { free(data); break; }
            ib.plugins = np; ib.plugin_cap = nc;
        }
        FnvPspPidxPlugin *plug = &ib.plugins[ib.plugin_count++];
        memset(plug, 0, sizeof(*plug));
        snprintf(plug->name, sizeof(plug->name), "%s", base);
        plug->file_size_bytes = (uint32_t)(fsize > UINT32_MAX ? UINT32_MAX : fsize);
        plug->is_master = fs_str_ends_with_ci(base, ".esm") ? 1 : 0;
        uint32_t bit = dlc_bit_for_name(base);
        if (bit) {
            stats->dlc_mask |= bit;
            for (uint8_t b = 0; b < 31; b++) if (bit == (1u << b)) { plug->dlc_bit = b; break; }
        }
        ib.current_world_id = 0;
        ib.current_cell_form_id = 0;
        ib.current_cell_idx = -1;
        ib.current_topic_idx = -1;
        walk_records(&ib, plug, data, 0, (size_t)fsize, 0);
        stats->esm_parsed++;
        fnv_emit_log("Parsed %s: %u records, %u groups", plug->name, plug->record_count, plug->group_count);
        free(data);
    }

    /* Post-pass 1: Sort & deduplicate TXST, LTEX, RACE, HAIR keeping LAST-loaded (DLC) override! */
    if (ib.txst_count > 1) {
        qsort(ib.txsts, ib.txst_count, sizeof(TxstRec), cmp_txst_sort);
        uint32_t w = 0;
        for (uint32_t i = 0; i < ib.txst_count; i++) {
            if (w > 0 && ib.txsts[w - 1].form_id == ib.txsts[i].form_id) ib.txsts[w - 1] = ib.txsts[i];
            else ib.txsts[w++] = ib.txsts[i];
        }
        ib.txst_count = w;
    }
    if (ib.ltex_count > 1) {
        qsort(ib.ltexs, ib.ltex_count, sizeof(LtexRec), cmp_ltex_sort);
        uint32_t w = 0;
        for (uint32_t i = 0; i < ib.ltex_count; i++) {
            if (w > 0 && ib.ltexs[w - 1].form_id == ib.ltexs[i].form_id) ib.ltexs[w - 1] = ib.ltexs[i];
            else ib.ltexs[w++] = ib.ltexs[i];
        }
        ib.ltex_count = w;
    }
    if (ib.race_count > 1) {
        qsort(ib.races, ib.race_count, sizeof(RaceRec), cmp_race_sort);
        uint32_t w = 0;
        for (uint32_t i = 0; i < ib.race_count; i++) {
            if (w > 0 && ib.races[w - 1].form_id == ib.races[i].form_id) ib.races[w - 1] = ib.races[i];
            else ib.races[w++] = ib.races[i];
        }
        ib.race_count = w;
    }
    if (ib.hair_count > 1) {
        qsort(ib.hairs, ib.hair_count, sizeof(HairRec), cmp_hair_sort);
        uint32_t w = 0;
        for (uint32_t i = 0; i < ib.hair_count; i++) {
            if (w > 0 && ib.hairs[w - 1].form_id == ib.hairs[i].form_id) ib.hairs[w - 1] = ib.hairs[i];
            else ib.hairs[w++] = ib.hairs[i];
        }
        ib.hair_count = w;
    }

    /* Post-pass 2: Resolve MODS/MO2S/MO3S/MO4S TXST swaps into world_assets.pmap (e.g. Vault 21 jumpsuit!) */
    for (uint32_t i = 0; i < ib.mod_swap_count; i++) {
        const PendingModSwap *ms = &ib.mod_swaps[i];
        if (ms->asset_map_idx >= ib.asset_map_count || ib.txst_count == 0) continue;
        TxstRec key;
        memset(&key, 0, sizeof(key));
        key.form_id = ms->txst_form_id;
        TxstRec *hit = (TxstRec *)bsearch(&key, ib.txsts, ib.txst_count, sizeof(TxstRec), cmp_txst_by_form);
        if (hit && hit->ptex_path[0]) {
            uint32_t sid = strpool_add(&ib.strings, hit->ptex_path, strlen(hit->ptex_path));
            if (sid != UINT32_MAX) {
                ib.asset_map[ms->asset_map_idx].txst_diffuse_str_id = sid;
                ib.asset_map[ms->asset_map_idx].txst_submesh_slot = ms->submesh_slot;
            }
        }
    }

    /* Post-pass 3: Resolve NPC_ RACE head, HAIR, CNTO armor/hat/weapon, and TPLT fallback BEFORE deduplicating asset_map */
    FormIdxPair *am_idx_map = (ib.asset_map_count > 0)
        ? (FormIdxPair *)malloc(ib.asset_map_count * sizeof(FormIdxPair)) : NULL;
    uint32_t am_idx_cnt = 0;
    if (am_idx_map) {
        for (uint32_t i = 0; i < ib.asset_map_count; i++) {
            am_idx_map[i].form_id = ib.asset_map[i].form_id;
            am_idx_map[i].idx = i;
        }
        qsort(am_idx_map, ib.asset_map_count, sizeof(FormIdxPair), cmp_form_idx_sort);
        for (uint32_t i = 0; i < ib.asset_map_count; i++) {
            if (am_idx_cnt > 0 && am_idx_map[am_idx_cnt - 1].form_id == am_idx_map[i].form_id) {
                am_idx_map[am_idx_cnt - 1] = am_idx_map[i]; /* Last-loaded DLC override wins */
            } else {
                am_idx_map[am_idx_cnt++] = am_idx_map[i];
            }
        }
    }
    for (uint32_t i = 0; i < ib.npc_gear_count; i++) {
        const PendingNpcGear *ng = &ib.npc_gears[i];
        if (ng->asset_map_idx >= ib.asset_map_count) continue;
        FnvPspAssetMapEntry *am = &ib.asset_map[ng->asset_map_idx];
        if (ng->race_form_id != 0u && ib.race_count > 0) {
            RaceRec rk = { ng->race_form_id, 0u, UINT32_MAX, UINT32_MAX };
            RaceRec *rh = (RaceRec *)bsearch(&rk, ib.races, ib.race_count, sizeof(RaceRec), cmp_race_by_form);
            if (rh) {
                if (am->head_str_id == UINT32_MAX && rh->head_str_id != UINT32_MAX) am->head_str_id = rh->head_str_id;
                if (am->hair_str_id == UINT32_MAX && rh->hair_str_id != UINT32_MAX) am->hair_str_id = rh->hair_str_id;
            }
        }
        if (ng->hair_form_id != 0u && ib.hair_count > 0) {
            HairRec hk = { ng->hair_form_id, 0u, UINT32_MAX };
            HairRec *hh = (HairRec *)bsearch(&hk, ib.hairs, ib.hair_count, sizeof(HairRec), cmp_hair_by_form);
            if (hh && hh->model_str_id != UINT32_MAX) am->hair_str_id = hh->model_str_id;
        }
        if (am_idx_map && am_idx_cnt > 0) {
            for (uint32_t c = 0; c < ng->cnto_count; c++) {
                FormIdxPair fk = { ng->cnto_ids[c], 0 };
                FormIdxPair *fh = (FormIdxPair *)bsearch(&fk, am_idx_map, am_idx_cnt, sizeof(FormIdxPair), cmp_form_idx);
                if (!fh) continue;
                const FnvPspAssetMapEntry *item = &ib.asset_map[fh->idx];
                if (memcmp(item->rec_type, "ARMO", 4) == 0 || memcmp(item->rec_type, "ARMA", 4) == 0) {
                    const char *mpath = strpool_get(&ib.strings, item->model_str_id);
                    if ((item->flags & 2u) != 0u || path_is_hat_name(mpath)) {
                        if (am->hat_str_id == UINT32_MAX && item->model_str_id != UINT32_MAX) {
                            am->hat_str_id = item->model_str_id;
                        }
                    } else if (am->armor_form_id == 0u) {
                        am->armor_form_id = item->form_id;
                    }
                } else if (memcmp(item->rec_type, "WEAP", 4) == 0 && am->weapon_form_id == 0u) {
                    am->weapon_form_id = item->form_id;
                }
            }
        }
    }
    /* Second pass for TPLT inheritance (after template NPCs resolved their own gear/race) */
    if (am_idx_map && am_idx_cnt > 0) {
        for (uint32_t i = 0; i < ib.npc_gear_count; i++) {
            const PendingNpcGear *ng = &ib.npc_gears[i];
            if (ng->tplt_form_id == 0u || ng->asset_map_idx >= ib.asset_map_count) continue;
            FormIdxPair tk = { ng->tplt_form_id, 0 };
            FormIdxPair *th = (FormIdxPair *)bsearch(&tk, am_idx_map, am_idx_cnt, sizeof(FormIdxPair), cmp_form_idx);
            if (!th) continue;
            const FnvPspAssetMapEntry *tpl = &ib.asset_map[th->idx];
            FnvPspAssetMapEntry *am = &ib.asset_map[ng->asset_map_idx];
            if (am->race_form_id == 0u) am->race_form_id = tpl->race_form_id;
            if (am->head_str_id == UINT32_MAX) am->head_str_id = tpl->head_str_id;
            if (am->hair_str_id == UINT32_MAX) am->hair_str_id = tpl->hair_str_id;
            if (am->hat_str_id == UINT32_MAX) am->hat_str_id = tpl->hat_str_id;
            if (am->armor_form_id == 0u) am->armor_form_id = tpl->armor_form_id;
            if (am->weapon_form_id == 0u) am->weapon_form_id = tpl->weapon_form_id;
        }
    }

    /* Deduplicate & sort world_assets.pmap by form_id keeping LAST-loaded DLC override! */
    if (am_idx_map && am_idx_cnt > 0) {
        FnvPspAssetMapEntry *dedup = (FnvPspAssetMapEntry *)malloc(am_idx_cnt * sizeof(FnvPspAssetMapEntry));
        if (dedup) {
            for (uint32_t i = 0; i < am_idx_cnt; i++) {
                dedup[i] = ib.asset_map[am_idx_map[i].idx];
            }
            free(ib.asset_map);
            ib.asset_map = dedup;
            ib.asset_map_count = am_idx_cnt;
            ib.asset_map_cap = am_idx_cnt;
        }
    } else if (ib.asset_map_count > 1) {
        qsort(ib.asset_map, ib.asset_map_count, sizeof(FnvPspAssetMapEntry), cmp_asset_map_by_form);
    }
    free(am_idx_map);

    if (ib.ref_count > 1) {
        qsort(ib.refs, ib.ref_count, sizeof(FnvPspCellRef), cmp_cell_ref_by_cell);
    }

    /* Post-pass 4: Classify REFR kind from base_form_id & build deduplicated Ref->Cell / Cell->Meta lookup maps */
    RefCellPair *rmap = (ib.ref_count > 0) ? (RefCellPair *)malloc(ib.ref_count * sizeof(RefCellPair)) : NULL;
    uint32_t rmap_cnt = 0;
    CellMetaPair *cmap = (ib.cell_count > 0) ? (CellMetaPair *)malloc(ib.cell_count * sizeof(CellMetaPair)) : NULL;
    uint32_t cmap_cnt = 0;
    if (rmap) {
        for (uint32_t i = 0; i < ib.ref_count; i++) {
            rmap[i].ref_id = ib.refs[i].ref_form_id;
            rmap[i].seq = i;
            rmap[i].cell_id = ib.refs[i].cell_form_id;
        }
        qsort(rmap, ib.ref_count, sizeof(RefCellPair), cmp_ref_pair_sort);
        for (uint32_t i = 0; i < ib.ref_count; i++) {
            if (rmap_cnt > 0 && rmap[rmap_cnt - 1].ref_id == rmap[i].ref_id) rmap[rmap_cnt - 1] = rmap[i];
            else rmap[rmap_cnt++] = rmap[i];
        }
    }
    if (cmap) {
        for (uint32_t i = 0; i < ib.cell_count; i++) {
            cmap[i].cell_id = ib.cells[i].form_id;
            cmap[i].seq = i;
            cmap[i].world_id = ib.cells[i].world_form_id;
            cmap[i].name_id = (ib.cells[i].name_str_id != UINT32_MAX) ? ib.cells[i].name_str_id : ib.cells[i].edid_str_id;
            cmap[i].gx = ib.cells[i].grid_x;
            cmap[i].gy = ib.cells[i].grid_y;
            cmap[i].flags = ib.cells[i].flags;
            cmap[i].is_int  = (ib.cells[i].flags & FNVPSP_CELL_FLAG_INTERIOR) ? 1u : 0u;
        }
        qsort(cmap, ib.cell_count, sizeof(CellMetaPair), cmp_cell_meta_sort);
        for (uint32_t i = 0; i < ib.cell_count; i++) {
            if (cmap_cnt > 0 && cmap[cmap_cnt - 1].cell_id == cmap[i].cell_id) cmap[cmap_cnt - 1] = cmap[i];
            else cmap[cmap_cnt++] = cmap[i];
        }
    }

    for (uint32_t i = 0; i < ib.ref_count; i++) {
        FnvPspCellRef *r = &ib.refs[i];
        if (r->kind == FNVPSP_REF_KIND_DOOR && r->dest_form_id != 0u && rmap && rmap_cnt > 0) {
            RefCellPair key = { r->dest_form_id, 0u, 0u };
            RefCellPair *hit = (RefCellPair *)bsearch(&key, rmap, rmap_cnt, sizeof(RefCellPair), cmp_ref_pair);
            if (hit) r->dest_form_id = hit->cell_id;
        }
        if (r->kind == FNVPSP_REF_KIND_STATIC && ib.asset_map_count > 0) {
            FnvPspAssetMapEntry akey;
            memset(&akey, 0, sizeof(akey));
            akey.form_id = r->base_form_id;
            FnvPspAssetMapEntry *am = (FnvPspAssetMapEntry *)bsearch(
                &akey, ib.asset_map, ib.asset_map_count, sizeof(FnvPspAssetMapEntry), cmp_asset_map_by_form);
            if (am) {
                if (memcmp(am->rec_type, "CONT", 4) == 0) r->kind = FNVPSP_REF_KIND_CONT;
                else if (memcmp(am->rec_type, "DOOR", 4) == 0) r->kind = FNVPSP_REF_KIND_DOOR;
                else if (memcmp(am->rec_type, "FURN", 4) == 0) r->kind = FNVPSP_REF_KIND_FURN;
                else if (memcmp(am->rec_type, "TREE", 4) == 0 || memcmp(am->rec_type, "FLOR", 4) == 0) r->kind = FNVPSP_REF_KIND_FLORA;
                else if (memcmp(am->rec_type, "ACTI", 4) == 0 || memcmp(am->rec_type, "TACT", 4) == 0) r->kind = FNVPSP_REF_KIND_ACTI;
                else if (memcmp(am->rec_type, "TERM", 4) == 0) r->kind = FNVPSP_REF_KIND_TERM;
                else if (memcmp(am->rec_type, "MISC", 4) == 0 || memcmp(am->rec_type, "ALCH", 4) == 0 ||
                         memcmp(am->rec_type, "AMMO", 4) == 0 || memcmp(am->rec_type, "KEYM", 4) == 0 ||
                         memcmp(am->rec_type, "BOOK", 4) == 0 || memcmp(am->rec_type, "WEAP", 4) == 0 ||
                         memcmp(am->rec_type, "ARMO", 4) == 0) {
                    r->kind = FNVPSP_REF_KIND_CLUTTER;
                } else if (path_is_arch_kit(strpool_get(&ib.strings, am->model_str_id))) {
                    r->kind = FNVPSP_REF_KIND_ARCH_KIT;
                }
            }
        }
    }

    fs_mkdir_p(out_dir);
    int rc = 0;
    char p[2048];

    snprintf(p, sizeof(p), "%s/world_index.pidx", out_dir);
    FILE *fp_idx = fopen(p, "wb");
    if (fp_idx) {
        FnvPspPidxHeader h;
        memset(&h, 0, sizeof(h));
        h.magic = FNVPSP_MAGIC_PIDX; h.version = FNVPSP_FMT_VERSION;
        h.dlc_mask = stats->dlc_mask; h.plugin_count = ib.plugin_count;
        h.worldspace_count = stats->worldspaces; h.cell_count = ib.cell_count;
        h.entity_count = ib.entity_count; h.npc_count = stats->npcs;
        h.crea_count = stats->creatures; h.weap_count = stats->weapons;
        h.armo_count = stats->armors; h.stat_count = stats->statics;
        h.cont_count = stats->containers; h.quest_count = stats->quests;
        h.dial_count = stats->dialogues; h.info_count = stats->info_lines;
        h.refr_count = stats->references;
        fwrite(&h, 1, sizeof(h), fp_idx);
        if (ib.plugin_count) fwrite(ib.plugins, sizeof(FnvPspPidxPlugin), ib.plugin_count, fp_idx);
        if (ib.cell_count) fwrite(ib.cells, sizeof(FnvPspPidxCell), ib.cell_count, fp_idx);
        if (ib.entity_count) fwrite(ib.entities, sizeof(FnvPspPidxEntity), ib.entity_count, fp_idx);
        fclose(fp_idx);
    } else rc = -1;

    /* Write strings.ptxt AFTER post-passes so resolved TXST ptex strings are included! */
    snprintf(p, sizeof(p), "%s/strings.ptxt", out_dir);
    FILE *fp_txt = fopen(p, "wb");
    if (fp_txt) {
        FnvPspPtxtHeader th = { FNVPSP_MAGIC_PTXT, FNVPSP_FMT_VERSION, ib.strings.count, ib.strings.blob_len };
        fwrite(&th, 1, sizeof(th), fp_txt);
        if (ib.strings.count) fwrite(ib.strings.offsets, sizeof(uint32_t), ib.strings.count, fp_txt);
        if (ib.strings.blob_len) fwrite(ib.strings.blob, 1, ib.strings.blob_len, fp_txt);
        fclose(fp_txt);
        stats->strings_indexed = ib.strings.count;
    } else rc = -1;

    /* Build sorted FnvPspCellSpan[] directory for O(log N) cell_refs.pref streaming */
    FnvPspCellSpan *spans = NULL;
    uint32_t span_count = 0, span_cap = 0;
    for (uint32_t i = 0; i < ib.ref_count; ) {
        uint32_t cid = ib.refs[i].cell_form_id;
        uint32_t start = i;
        while (i < ib.ref_count && ib.refs[i].cell_form_id == cid) i++;
        if (span_count == span_cap) {
            uint32_t nc = span_cap ? span_cap * 2u : 256u;
            FnvPspCellSpan *ns = (FnvPspCellSpan *)realloc(spans, nc * sizeof(FnvPspCellSpan));
            if (!ns) break;
            spans = ns; span_cap = nc;
        }
        FnvPspCellSpan sp;
        memset(&sp, 0, sizeof(sp));
        sp.cell_form_id = cid;
        sp.first_ref_idx = start;
        sp.ref_count = i - start;
        if (cmap && cmap_cnt > 0) {
            CellMetaPair ck = { cid, 0u, 0u, 0u, 0, 0, 0u, 0u };
            CellMetaPair *ch = (CellMetaPair *)bsearch(&ck, cmap, cmap_cnt, sizeof(CellMetaPair), cmp_cell_meta);
            if (ch) {
                sp.world_form_id = ch->world_id;
                sp.grid_x = ch->gx;
                sp.grid_y = ch->gy;
                sp.flags = ch->flags;
            }
        }
        spans[span_count++] = sp;
    }

    snprintf(p, sizeof(p), "%s/cell_refs.pref", out_dir);
    FILE *fp_ref = fopen(p, "wb");
    if (fp_ref) {
        FnvPspPrefHeader rh;
        memset(&rh, 0, sizeof(rh));
        rh.magic = FNVPSP_MAGIC_PREF;
        rh.version = FNVPSP_FMT_VERSION;
        rh.ref_count = ib.ref_count;
        rh.door_count = ib.door_count;
        rh.span_count = span_count;
        rh.span_offset = (uint32_t)sizeof(FnvPspPrefHeader);
        rh.refs_offset = (uint32_t)(sizeof(FnvPspPrefHeader) + (size_t)span_count * sizeof(FnvPspCellSpan));
        fwrite(&rh, 1, sizeof(rh), fp_ref);
        if (span_count) fwrite(spans, sizeof(FnvPspCellSpan), span_count, fp_ref);
        if (ib.ref_count) fwrite(ib.refs, sizeof(FnvPspCellRef), ib.ref_count, fp_ref);
        fclose(fp_ref);
    }
    free(spans);

    snprintf(p, sizeof(p), "%s/world_assets.pmap", out_dir);
    FILE *fp_map = fopen(p, "wb");
    if (fp_map) {
        FnvPspPmapHeader mh = { FNVPSP_MAGIC_PMAP, FNVPSP_FMT_VERSION, ib.asset_map_count, 0 };
        fwrite(&mh, 1, sizeof(mh), fp_map);
        if (ib.asset_map_count) fwrite(ib.asset_map, sizeof(FnvPspAssetMapEntry), ib.asset_map_count, fp_map);
        fclose(fp_map);
        stats->asset_map_entries = ib.asset_map_count;
    }

    snprintf(p, sizeof(p), "%s/dialogue.pdlg", out_dir);
    FILE *fp_dlg = fopen(p, "wb");
    if (fp_dlg) {
        FnvPspPdlgHeader dh = { FNVPSP_MAGIC_PDLG, FNVPSP_FMT_VERSION,
                               ib.topic_count, ib.line_count, ib.qlog_count, ib.ctda_count, 0 };
        fwrite(&dh, 1, sizeof(dh), fp_dlg);
        if (ib.topic_count) fwrite(ib.topics, sizeof(FnvPspDlgTopic), ib.topic_count, fp_dlg);
        if (ib.line_count) fwrite(ib.lines, sizeof(FnvPspDlgLine), ib.line_count, fp_dlg);
        if (ib.qlog_count) fwrite(ib.qlogs, sizeof(FnvPspQuestLogEntry), ib.qlog_count, fp_dlg);
        if (ib.ctda_count) fwrite(ib.ctdas, sizeof(FnvPspCtdaCond), ib.ctda_count, fp_dlg);
        fclose(fp_dlg);
        stats->quest_logs = ib.qlog_count;
        stats->ctda_conditions = ib.ctda_count;
    }

    /* v0.23.0: Export retail ESM cell-indexed LIGH point lights -> cell_lights.plgt */
    if (ib.ligh_def_count > 0u) {
        if (ib.ligh_def_count > 1u) {
            qsort(ib.ligh_defs, ib.ligh_def_count, sizeof(LighDefRec), cmp_ligh_def_sort);
            uint32_t w = 0;
            for (uint32_t i = 0; i < ib.ligh_def_count; i++) {
                if (w > 0 && ib.ligh_defs[w - 1].form_id == ib.ligh_defs[i].form_id) ib.ligh_defs[w - 1] = ib.ligh_defs[i];
                else ib.ligh_defs[w++] = ib.ligh_defs[i];
            }
            ib.ligh_def_count = w;
        }
        FnvPspPointLight *plights = NULL;
        uint32_t pl_cnt = 0, pl_cap = 0;
        for (uint32_t i = 0; i < ib.ref_count; i++) {
            const FnvPspCellRef *r = &ib.refs[i];
            if (r->kind == FNVPSP_REF_KIND_NPC || r->kind == FNVPSP_REF_KIND_CREA) continue;
            LighDefRec lk; memset(&lk, 0, sizeof(lk)); lk.form_id = r->base_form_id;
            LighDefRec *lh = (LighDefRec *)bsearch(&lk, ib.ligh_defs, ib.ligh_def_count, sizeof(LighDefRec), cmp_ligh_def_by_form);
            if (!lh || lh->skip_place || lh->radius_m < 1.5f) continue;
            if (pl_cnt == pl_cap) {
                uint32_t nc = pl_cap ? pl_cap * 2u : 256u;
                FnvPspPointLight *nl = (FnvPspPointLight *)realloc(plights, nc * sizeof(FnvPspPointLight));
                if (!nl) break;
                plights = nl; pl_cap = nc;
            }
            FnvPspPointLight pl;
            memset(&pl, 0, sizeof(pl));
            pl.cell_form_id = r->cell_form_id;
            pl.ref_form_id = r->ref_form_id;
            if (cmap && cmap_cnt > 0) {
                CellMetaPair ck = { r->cell_form_id, 0u, 0u, 0u, 0, 0, 0u, 0u };
                CellMetaPair *ch = (CellMetaPair *)bsearch(&ck, cmap, cmap_cnt, sizeof(CellMetaPair), cmp_cell_meta);
                if (ch) pl.world_form_id = ch->is_int ? 0u : ch->world_id;
            }
            /* Convert Gamebryo Z-up (x, y, z) to metric PSP Y-up (x/70, z/70, -y/70) */
            pl.pos[0] = r->pos[0] / 70.0f;
            pl.pos[1] = r->pos[2] / 70.0f;
            pl.pos[2] = -r->pos[1] / 70.0f;
            pl.radius_m = lh->radius_m;
            pl.color_abgr = lh->color_abgr;
            pl.flags = lh->flags;
            pl.fade_q8 = lh->fade_q8;
            plights[pl_cnt++] = pl;
        }
        if (pl_cnt > 1u) {
            qsort(plights, pl_cnt, sizeof(FnvPspPointLight), cmp_point_light_sort);
            uint32_t w = 0;
            for (uint32_t i = 0; i < pl_cnt; i++) {
                if (w > 0 && plights[w - 1].ref_form_id == plights[i].ref_form_id &&
                    plights[w - 1].cell_form_id == plights[i].cell_form_id) {
                    plights[w - 1] = plights[i];
                } else {
                    plights[w++] = plights[i];
                }
            }
            pl_cnt = w;
        }
        if (pl_cnt > 0u) {
            FnvPspLightSpan *lspans = NULL;
            uint32_t ls_cnt = 0, ls_cap = 0;
            for (uint32_t i = 0; i < pl_cnt; ) {
                uint32_t wid = plights[i].world_form_id;
                uint32_t cid = plights[i].cell_form_id;
                uint32_t start = i;
                while (i < pl_cnt && plights[i].world_form_id == wid && plights[i].cell_form_id == cid) i++;
                if (ls_cnt == ls_cap) {
                    uint32_t nc = ls_cap ? ls_cap * 2u : 256u;
                    FnvPspLightSpan *ns = (FnvPspLightSpan *)realloc(lspans, nc * sizeof(FnvPspLightSpan));
                    if (!ns) break;
                    lspans = ns; ls_cap = nc;
                }
                FnvPspLightSpan sp;
                memset(&sp, 0, sizeof(sp));
                sp.world_form_id = wid;
                sp.cell_form_id = cid;
                sp.first_light = start;
                sp.light_count = i - start;
                if (cmap && cmap_cnt > 0) {
                    CellMetaPair ck = { cid, 0u, 0u, 0u, 0, 0, 0u, 0u };
                    CellMetaPair *ch = (CellMetaPair *)bsearch(&ck, cmap, cmap_cnt, sizeof(CellMetaPair), cmp_cell_meta);
                    if (ch) { sp.grid_x = ch->gx; sp.grid_y = ch->gy; }
                }
                lspans[ls_cnt++] = sp;
            }
            snprintf(p, sizeof(p), "%s/cell_lights.plgt", out_dir);
            FILE *fp_lg = fopen(p, "wb");
            if (fp_lg) {
                FnvPspPlgtHeader lh;
                lh.magic = FNVPSP_MAGIC_PLGT;
                lh.version = FNVPSP_FMT_VERSION;
                lh.span_count = ls_cnt;
                lh.light_count = pl_cnt;
                lh.span_offset = (uint32_t)sizeof(FnvPspPlgtHeader);
                lh.lights_offset = (uint32_t)(sizeof(FnvPspPlgtHeader) + (size_t)ls_cnt * sizeof(FnvPspLightSpan));
                fwrite(&lh, 1, sizeof(lh), fp_lg);
                fwrite(lspans, sizeof(FnvPspLightSpan), ls_cnt, fp_lg);
                fwrite(plights, sizeof(FnvPspPointLight), pl_cnt, fp_lg);
                fclose(fp_lg);
                stats->lights_indexed = pl_cnt;
                fnv_emit_log("Exported %u retail ESM LIGH point lights across %u cells -> cell_lights.plgt", pl_cnt, ls_cnt);
            }
            free(lspans);
        }
        free(plights);
    }

    /* v0.23.0: Export retail ESM CONT/LVLI/WEAP/ARMO/ALCH/AMMO/MISC loot -> world_loot.plut */
    if (ib.loot_item_count > 0u || ib.loot_cont_count > 0u) {
        if (ib.loot_item_count > 1u) {
            qsort(ib.loot_items, ib.loot_item_count, sizeof(LootItemRec), cmp_loot_item_sort);
            uint32_t w = 0;
            for (uint32_t i = 0; i < ib.loot_item_count; i++) {
                if (w > 0 && ib.loot_items[w - 1].def.form_id == ib.loot_items[i].def.form_id) {
                    ib.loot_items[w - 1] = ib.loot_items[i];
                } else {
                    ib.loot_items[w++] = ib.loot_items[i];
                }
            }
            ib.loot_item_count = w;
        }
        if (ib.loot_cont_count > 1u) {
            qsort(ib.loot_conts, ib.loot_cont_count, sizeof(LootContRec), cmp_loot_cont_sort);
            uint32_t w = 0;
            for (uint32_t i = 0; i < ib.loot_cont_count; i++) {
                if (w > 0 && ib.loot_conts[w - 1].form_id == ib.loot_conts[i].form_id) {
                    ib.loot_conts[w - 1] = ib.loot_conts[i];
                } else {
                    ib.loot_conts[w++] = ib.loot_conts[i];
                }
            }
            ib.loot_cont_count = w;
        }
        FnvPspLootItemDef *out_items = ib.loot_item_count
            ? (FnvPspLootItemDef *)malloc(ib.loot_item_count * sizeof(FnvPspLootItemDef)) : NULL;
        for (uint32_t i = 0; i < ib.loot_item_count && out_items; i++) out_items[i] = ib.loot_items[i].def;

        FnvPspLootContainer *out_conts = ib.loot_cont_count
            ? (FnvPspLootContainer *)malloc(ib.loot_cont_count * sizeof(FnvPspLootContainer)) : NULL;
        uint32_t total_out_entries = 0;
        for (uint32_t i = 0; i < ib.loot_cont_count; i++) total_out_entries += ib.loot_conts[i].entry_count;
        FnvPspLootEntry *out_entries = total_out_entries
            ? (FnvPspLootEntry *)malloc(total_out_entries * sizeof(FnvPspLootEntry)) : NULL;
        uint32_t ew = 0;
        for (uint32_t i = 0; i < ib.loot_cont_count && out_conts; i++) {
            out_conts[i].form_id = ib.loot_conts[i].form_id;
            out_conts[i].first_entry = ew;
            out_conts[i].entry_count = ib.loot_conts[i].entry_count;
            out_conts[i].flags = ib.loot_conts[i].flags;
            if (out_entries && ib.loot_conts[i].entry_count > 0u) {
                memcpy(out_entries + ew, ib.loot_entries + ib.loot_conts[i].first_entry,
                       ib.loot_conts[i].entry_count * sizeof(FnvPspLootEntry));
                ew += ib.loot_conts[i].entry_count;
            }
        }
        snprintf(p, sizeof(p), "%s/world_loot.plut", out_dir);
        FILE *fp_lut = fopen(p, "wb");
        if (fp_lut) {
            FnvPspPlutHeader uh = { FNVPSP_MAGIC_PLUT, FNVPSP_FMT_VERSION,
                                    ib.loot_item_count, ib.loot_cont_count, ew, 0u };
            fwrite(&uh, 1, sizeof(uh), fp_lut);
            if (ib.loot_item_count && out_items) fwrite(out_items, sizeof(FnvPspLootItemDef), ib.loot_item_count, fp_lut);
            if (ib.loot_cont_count && out_conts) fwrite(out_conts, sizeof(FnvPspLootContainer), ib.loot_cont_count, fp_lut);
            if (ew && out_entries) fwrite(out_entries, sizeof(FnvPspLootEntry), ew, fp_lut);
            fclose(fp_lut);
            stats->loot_items = ib.loot_item_count;
            stats->loot_containers = ib.loot_cont_count;
            fnv_emit_log("Exported %u loot items & %u CONT/LVLI tables -> world_loot.plut",
                         ib.loot_item_count, ib.loot_cont_count);
        }
        free(out_items); free(out_conts); free(out_entries);
    }

    if (ib.note_count > 0) {
        snprintf(p, sizeof(p), "%s/story_notes.pnot", out_dir);
        FILE *fp_not = fopen(p, "wb");
        if (fp_not) {
            FnvPspPnotHeader nh = { FNVPSP_MAGIC_PNOT, FNVPSP_FMT_VERSION, ib.note_count, 0 };
            fwrite(&nh, 1, sizeof(nh), fp_not);
            fwrite(ib.notes, sizeof(FnvPspStoryNoteEntry), ib.note_count, fp_not);
            fclose(fp_not);
            stats->story_notes = ib.note_count;
            fnv_emit_log("Exported %u retail ESM NOTE/TERM story lore records -> story_notes.pnot", ib.note_count);
        }
    }

    if (ib.marker_count > 0) {
        snprintf(p, sizeof(p), "%s/world_markers.pmrk", out_dir);
        FILE *fp_mk = fopen(p, "wb");
        if (fp_mk) {
            FnvPspPmrkHeader mh = { FNVPSP_MAGIC_PMRK, FNVPSP_FMT_VERSION, ib.marker_count, 0 };
            fwrite(&mh, 1, sizeof(mh), fp_mk);
            fwrite(ib.markers, sizeof(FnvPspMapMarker), ib.marker_count, fp_mk);
            fclose(fp_mk);
            stats->map_markers = ib.marker_count;
            fnv_emit_log("Exported %u retail ESM XMRK Map Markers -> world_markers.pmrk", ib.marker_count);
        }
    }

    if (ib.door_rec_count > 0) {
        for (uint32_t i = 0; i < ib.door_rec_count; i++) {
            FnvPspTeleportDoor *dr = &ib.doors[i];
            if (rmap && rmap_cnt > 0) {
                RefCellPair key = { dr->dst_ref_form_id, 0u, 0u };
                RefCellPair *hit = (RefCellPair *)bsearch(&key, rmap, rmap_cnt, sizeof(RefCellPair), cmp_ref_pair);
                if (hit) dr->dst_cell_form_id = hit->cell_id;
            }
            if (cmap && cmap_cnt > 0 && dr->dst_cell_form_id != 0u) {
                CellMetaPair ckey = { dr->dst_cell_form_id, 0u, 0u, 0u, 0, 0, 0u, 0u };
                CellMetaPair *chit = (CellMetaPair *)bsearch(&ckey, cmap, cmap_cnt, sizeof(CellMetaPair), cmp_cell_meta);
                if (chit) {
                    dr->dst_name_str_id = chit->name_id;
                    dr->dst_is_interior = chit->is_int;
                    dr->dst_world_form_id = chit->is_int ? 0u : chit->world_id;
                }
            }
        }
        qsort(ib.doors, ib.door_rec_count, sizeof(FnvPspTeleportDoor), cmp_door_by_src_ref);

        snprintf(p, sizeof(p), "%s/world_doors.pdr", out_dir);
        FILE *fp_dr = fopen(p, "wb");
        if (fp_dr) {
            FnvPspPdrHeader dh2 = { FNVPSP_MAGIC_PDR, FNVPSP_FMT_VERSION, ib.door_rec_count, 0 };
            fwrite(&dh2, 1, sizeof(dh2), fp_dr);
            fwrite(ib.doors, sizeof(FnvPspTeleportDoor), ib.door_rec_count, fp_dr);
            fclose(fp_dr);
            stats->teleport_doors = ib.door_rec_count;
            fnv_emit_log("Exported %u retail ESM XTEL teleport doors -> world_doors.pdr", ib.door_rec_count);
        }
    }
    free(rmap);
    free(cmap);

    /* Post-pass 5: Bake 1-pass 128x128 CLUT8 swizzled+mipmapped LAND splat tiles (up to 4 ATXT layers/quad!) */
    if (ib.land_splat_count > 0 && asset_root_dir && asset_root_dir[0] && ib.ltex_count > 0 && ib.txst_count > 0) {
        char tiles_dir[2048];
        snprintf(tiles_dir, sizeof(tiles_dir), "%.1980s/land_tiles", out_dir);
        fs_mkdir_p(tiles_dir);
        uint32_t baked_tiles = 0;
        for (uint32_t i = 0; i < ib.land_splat_count; i++) {
            const LandSplatRec *sp = &ib.land_splats[i];
            if (sp->land_idx >= ib.land_count) continue;
            FnvPspLandCell *lc = &ib.lands[sp->land_idx];
            char bpaths[4][2048];
            char apaths[4][FNV_MAX_LAND_ATXT_LAYERS][2048];
            const char *bptr[4] = { NULL, NULL, NULL, NULL };
            const char *aptr[4][FNV_MAX_LAND_ATXT_LAYERS];
            const uint8_t *vptr[4][FNV_MAX_LAND_ATXT_LAYERS];
            int acnts[4] = { 0, 0, 0, 0 };
            memset(aptr, 0, sizeof(aptr));
            memset(vptr, 0, sizeof(vptr));
            int any_resolved = 0;
            for (int q = 0; q < 4; q++) {
                if (sp->btxt_ltex[q] != 0u) {
                    LtexRec lk = { sp->btxt_ltex[q], 0u, 0u };
                    LtexRec *lh = (LtexRec *)bsearch(&lk, ib.ltexs, ib.ltex_count, sizeof(LtexRec), cmp_ltex_by_form);
                    if (lh && lh->txst_form_id != 0u) {
                        TxstRec tk; memset(&tk, 0, sizeof(tk)); tk.form_id = lh->txst_form_id;
                        TxstRec *th = (TxstRec *)bsearch(&tk, ib.txsts, ib.txst_count, sizeof(TxstRec), cmp_txst_by_form);
                        if (th && th->dds_path[0]) {
                            snprintf(bpaths[q], sizeof(bpaths[q]), "%.1700s/%.250s", asset_root_dir, th->dds_path);
                            bptr[q] = bpaths[q];
                            any_resolved = 1;
                        }
                    }
                }
                for (uint8_t li = 0; li < sp->atxt_count[q] && li < FNV_MAX_LAND_ATXT_LAYERS; li++) {
                    if (sp->atxt_ltex[q][li] != 0u && sp->has_vtxt[q][li]) {
                        LtexRec lk = { sp->atxt_ltex[q][li], 0u, 0u };
                        LtexRec *lh = (LtexRec *)bsearch(&lk, ib.ltexs, ib.ltex_count, sizeof(LtexRec), cmp_ltex_by_form);
                        if (lh && lh->txst_form_id != 0u) {
                            TxstRec tk; memset(&tk, 0, sizeof(tk)); tk.form_id = lh->txst_form_id;
                            TxstRec *th = (TxstRec *)bsearch(&tk, ib.txsts, ib.txst_count, sizeof(TxstRec), cmp_txst_by_form);
                            if (th && th->dds_path[0]) {
                                int dst_l = acnts[q]++;
                                snprintf(apaths[q][dst_l], sizeof(apaths[q][dst_l]), "%.1700s/%.250s", asset_root_dir, th->dds_path);
                                aptr[q][dst_l] = apaths[q][dst_l];
                                vptr[q][dst_l] = sp->vtxt_alpha[q][li];
                                any_resolved = 1;
                            }
                        }
                    }
                }
            }
            if (!any_resolved) continue;
            char out_tile[2048];
            snprintf(out_tile, sizeof(out_tile), "%.1920s/land_%08x_%d_%d.ptex",
                     tiles_dir, lc->world_form_id, (int)lc->grid_x, (int)lc->grid_y);
            if (tex_bake_land_tile_ptex_ex(bptr, aptr, vptr, acnts, out_tile) == 0) {
                lc->has_splat_tile = 1u;
                baked_tiles++;
            }
        }
        if (baked_tiles > 0) {
            fnv_emit_log("Baked %u 1-pass 128x128 CLUT8 LAND terrain splat tiles -> land_tiles/", baked_tiles);
        }
    }

    if (ib.land_count > 0) {
        snprintf(p, sizeof(p), "%s/mojave_land.plnd", out_dir);
        FILE *fp_lnd = fopen(p, "wb");
        if (fp_lnd) {
            FnvPspPlndHeader lh = { FNVPSP_MAGIC_PLND, FNVPSP_FMT_VERSION, ib.land_count, 0 };
            fwrite(&lh, 1, sizeof(lh), fp_lnd);
            fwrite(ib.lands, sizeof(FnvPspLandCell), ib.land_count, fp_lnd);
            fclose(fp_lnd);
            stats->land_cells = ib.land_count;
            fnv_emit_log("Exported %u retail ESM LAND 33x33->9x9 heightmap tiles -> mojave_land.plnd", ib.land_count);
        }
    }

    free(ib.strings.blob); free(ib.strings.offsets);
    free(ib.plugins); free(ib.cells); free(ib.entities);
    free(ib.refs); free(ib.asset_map);
    free(ib.topics); free(ib.lines); free(ib.qlogs); free(ib.ctdas); free(ib.notes);
    free(ib.ligh_defs); free(ib.loot_items); free(ib.loot_conts); free(ib.loot_entries);
    free(ib.markers); free(ib.doors); free(ib.lands);
    free(ib.land_splats); free(ib.txsts); free(ib.ltexs);
    free(ib.races); free(ib.hairs); free(ib.mod_swaps); free(ib.npc_gears);
    return rc;
}

int esm_build_index(const char * const *esm_paths,
                    size_t esm_count,
                    const char *out_dir,
                    PipelineStats *stats) {
    return esm_build_index_ex(esm_paths, esm_count, NULL, out_dir, stats);
}
