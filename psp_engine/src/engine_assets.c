#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#ifdef TARGET_PSP
#include <pspkernel.h>
#include <malloc.h>
#endif
#ifndef _WIN32
#include <dirent.h>
#endif

/*
 * Streaming Asset, Retail Catalog & On-Disk Index Populator (v0.7.0):
 *  - O(log N) on-disk binary search on sorted world_assets.pmap (ALL 15,000+ retail assets)
 *  - O(log N) on-disk binary search on sorted cell_refs.pref (ALL 200,000+ retail cell refs)
 *  - Direct data/model_catalog.txt & data/tex_catalog.txt binding so real converted
 *    retail FNV character, creature, architecture, rock, and ground assets ALWAYS render
 *  - Dynamic 48-slot .pmdl mesh cache + 24-slot CLUT8/mipmapped EDRAM texture cache
 */

static int str_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !*needle) return 0;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t k = 0;
        while (k < nlen && p[k] &&
               tolower((unsigned char)p[k]) == tolower((unsigned char)needle[k])) {
            k++;
        }
        if (k == nlen) return 1;
    }
    return 0;
}

static void str_lower_copy(const char *src, char *dst, size_t dst_sz) {
    if (!dst || dst_sz == 0) return;
    size_t i = 0;
    if (src) {
        for (; src[i] && i + 1 < dst_sz; i++) {
            dst[i] = (char)tolower((unsigned char)src[i]);
        }
    }
    dst[i] = '\0';
}

/* Dual-Root VFS path resolver (v0.22.0): checks primary s->data_dir first (e.g. disc0:/),
 * then falls back to Hybrid ms0:/PSP/GAME/FNVPSP/data sidecar when present! */
int assets_resolve_file_path(const EngineState *s, const char *rel_path, char *out_path, size_t out_sz) {
    if (!s || !rel_path || !rel_path[0] || !out_path || out_sz < 4) return -1;
    out_path[0] = '\0';
    while (*rel_path == '/' || *rel_path == '\\') rel_path++;
    const char *roots[2] = { s->data_dir, s->sidecar_dir };
    for (int r = 0; r < 2; r++) {
        if (!roots[r] || !roots[r][0]) continue;
        snprintf(out_path, out_sz, "%.255s/%.250s", roots[r], rel_path);
        FILE *fp = fopen(out_path, "rb");
        if (fp) { fclose(fp); return 0; }
    }
    out_path[0] = '\0';
    return -1;
}

static uint32_t g_assets_disk_opens = 0u;
static uint32_t g_pmdl_probes = 0u;

/* Boot-time zero-I/O strings.ptxt RAM view (active during engine_load_data_assets()) */
static const uint8_t  *g_boot_ptxt_blob    = NULL;
static const uint32_t *g_boot_ptxt_offsets = NULL;
static uint32_t        g_boot_ptxt_count   = 0u;
static uint32_t        g_boot_ptxt_blob_sz = 0u;

/* Persistent post-boot strings.ptxt handle (avoids fopen/fclose storms during cell streaming!) */
static FILE            *g_ptxt_fp = NULL;
static FnvPspPtxtHeader g_ptxt_hdr;
static char             g_ptxt_path[512];

/* Negative miss caches for repeated missing .pmdl / .ptex lookups across 512 refs */
#define MAX_PMDL_MISS_CACHE 256
#define MAX_PTEX_MISS_CACHE 128
static char g_pmdl_miss[MAX_PMDL_MISS_CACHE][96];
static int  g_pmdl_miss_count = 0;
static char g_ptex_miss[MAX_PTEX_MISS_CACHE][96];
static int  g_ptex_miss_count = 0;

uint32_t assets_get_disk_open_count(void) { return g_assets_disk_opens; }
uint32_t assets_get_pmdl_probe_count(void) { return g_pmdl_probes; }
void assets_reset_io_counters(void) { g_assets_disk_opens = 0u; g_pmdl_probes = 0u; }

void assets_set_boot_ptxt_cache(const uint8_t *blob, const uint32_t *offsets,
                                uint32_t count, uint32_t blob_sz) {
    g_boot_ptxt_blob    = blob;
    g_boot_ptxt_offsets = offsets;
    g_boot_ptxt_count   = count;
    g_boot_ptxt_blob_sz = blob_sz;
}

void assets_close_disk_handles(void) {
    if (g_ptxt_fp) {
        fclose(g_ptxt_fp);
        g_ptxt_fp = NULL;
    }
    memset(&g_ptxt_hdr, 0, sizeof(g_ptxt_hdr));
    g_ptxt_path[0] = '\0';
    g_boot_ptxt_blob = NULL;
    g_boot_ptxt_offsets = NULL;
    g_boot_ptxt_count = 0u;
    g_boot_ptxt_blob_sz = 0u;
    g_pmdl_miss_count = 0;
    g_ptex_miss_count = 0;
}

static int miss_cache_contains(char arr[][96], int count, const char *key) {
    for (int i = 0; i < count; i++) {
        if (strcmp(arr[i], key) == 0) return 1;
    }
    return 0;
}

static void miss_cache_insert(char arr[][96], int *count, int cap, const char *key) {
    if (!key || !key[0] || *count >= cap) return;
    if (miss_cache_contains(arr, *count, key)) return;
    snprintf(arr[(*count)++], 96, "%.95s", key);
}

/* Single-open dual-root VFS helper: opens primary data_dir or sidecar_dir directly with 1 fopen! */
static FILE *assets_open_resolved_file(const EngineState *s, const char *rel_path,
                                       char *out_path, size_t out_sz) {
    if (!s || !rel_path || !rel_path[0]) return NULL;
    while (*rel_path == '/' || *rel_path == '\\') rel_path++;
    const char *roots[2] = { s->data_dir, s->sidecar_dir };
    char tmp[512];
    for (int r = 0; r < 2; r++) {
        if (!roots[r] || !roots[r][0]) continue;
        snprintf(tmp, sizeof(tmp), "%.255s/%.250s", roots[r], rel_path);
        FILE *fp = fopen(tmp, "rb");
        if (fp) {
            if (out_path && out_sz > 0) snprintf(out_path, out_sz, "%s", tmp);
            return fp;
        }
    }
    if (out_path && out_sz > 0) out_path[0] = '\0';
    return NULL;
}

/* Read one string by ID: boot RAM cache -> persistent post-boot handle -> one-shot fallback */
static int read_ptxt_string_cached(const EngineState *s, uint32_t str_id, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return -1;
    out[0] = '\0';
    if (!s || str_id == UINT32_MAX) return -1;

    /* Fast path 1: Zero-I/O boot RAM strings.ptxt view */
    if (g_boot_ptxt_blob && g_boot_ptxt_offsets && str_id < g_boot_ptxt_count) {
        uint32_t off = g_boot_ptxt_offsets[str_id];
        if (off < g_boot_ptxt_blob_sz) {
            snprintf(out, out_sz, "%s", (const char *)(g_boot_ptxt_blob + off));
            return (out[0] != '\0') ? 0 : -1;
        }
        return -1;
    }

    if (!s->data_dir[0]) return -1;
    char path[512];
    snprintf(path, sizeof(path), "%s/strings.ptxt", s->data_dir);

    /* Fast path 2: Persistent strings.ptxt handle when pmap_table is active (1 open per session!) */
    if (s->pmap_table != NULL) {
        if (!g_ptxt_fp || strcmp(g_ptxt_path, path) != 0) {
            if (g_ptxt_fp) { fclose(g_ptxt_fp); g_ptxt_fp = NULL; }
            g_assets_disk_opens++;
            g_ptxt_fp = fopen(path, "rb");
            if (!g_ptxt_fp) return -1;
            if (fread(&g_ptxt_hdr, 1, sizeof(g_ptxt_hdr), g_ptxt_fp) != sizeof(g_ptxt_hdr) ||
                g_ptxt_hdr.magic != FNVPSP_MAGIC_PTXT || g_ptxt_hdr.version != FNVPSP_FMT_VERSION) {
                fclose(g_ptxt_fp);
                g_ptxt_fp = NULL;
                return -1;
            }
            snprintf(g_ptxt_path, sizeof(g_ptxt_path), "%s", path);
        }
        if (str_id >= g_ptxt_hdr.string_count) return -1;
        long off_pos = (long)sizeof(FnvPspPtxtHeader) + (long)str_id * (long)sizeof(uint32_t);
        uint32_t str_off = 0u;
        if (fseek(g_ptxt_fp, off_pos, SEEK_SET) != 0 ||
            fread(&str_off, sizeof(uint32_t), 1, g_ptxt_fp) != 1 ||
            str_off >= g_ptxt_hdr.blob_size) {
            return -1;
        }
        long blob_base = (long)sizeof(FnvPspPtxtHeader) + (long)g_ptxt_hdr.string_count * (long)sizeof(uint32_t);
        if (fseek(g_ptxt_fp, blob_base + (long)str_off, SEEK_SET) != 0) return -1;
        size_t n = fread(out, 1, out_sz - 1, g_ptxt_fp);
        out[n] = '\0';
        return (out[0] != '\0') ? 0 : -1;
    }

    /* Fallback path: standalone one-shot read for unit tests without engine_load_data_assets() */
    g_assets_disk_opens++;
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;

    FnvPspPtxtHeader th;
    if (fread(&th, 1, sizeof(th), fp) != sizeof(th) ||
        th.magic != FNVPSP_MAGIC_PTXT || th.version != FNVPSP_FMT_VERSION ||
        str_id >= th.string_count) {
        fclose(fp);
        return -1;
    }
    long off_pos = (long)sizeof(FnvPspPtxtHeader) + (long)str_id * (long)sizeof(uint32_t);
    uint32_t str_off = 0;
    if (fseek(fp, off_pos, SEEK_SET) != 0 || fread(&str_off, sizeof(uint32_t), 1, fp) != 1 ||
        str_off >= th.blob_size) {
        fclose(fp);
        return -1;
    }
    long blob_base = (long)sizeof(FnvPspPtxtHeader) + (long)th.string_count * (long)sizeof(uint32_t);
    if (fseek(fp, blob_base + (long)str_off, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }
    size_t n = fread(out, 1, out_sz - 1, fp);
    out[n] = '\0';
    fclose(fp);
    return (out[0] != '\0') ? 0 : -1;
}

const AssetMapEntryRam *assets_lookup_form(const EngineState *s, uint32_t form_id) {
    /* Fast binary search if RAM table is sorted, with linear fallback */
    int lo = 0, hi = s->asset_map_count - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        uint32_t fid = s->asset_map[mid].form_id;
        if (fid == form_id) return &s->asset_map[mid];
        if (fid < form_id) lo = mid + 1;
        else hi = mid - 1;
    }
    for (int i = 0; i < s->asset_map_count; i++) {
        if (s->asset_map[i].form_id == form_id) return &s->asset_map[i];
    }
    return NULL;
}

/*
 * O(log N) on-disk binary search across the ENTIRE sorted world_assets.pmap
 * (eliminates the old 512-entry cap on retail FalloutNV.esm + 5 DLCs!).
 */
int assets_lookup_form_disk(const EngineState *s, uint32_t form_id, AssetMapEntryRam *out) {
    if (!s || !out || form_id == 0) return -1;
    const AssetMapEntryRam *ram = assets_lookup_form(s, form_id);
    if (ram) {
        *out = *ram;
        return 0;
    }

    FnvPspAssetMapEntry found;
    int hit = 0;

    /* Fast path: O(log N) binary search over full in-RAM sorted world_assets.pmap (ZERO disk I/O!) */
    if (s->pmap_table != NULL && s->pmap_table_count > 0u) {
        uint32_t lo = 0u, hi = s->pmap_table_count;
        while (lo < hi) {
            uint32_t mid = lo + ((hi - lo) >> 1);
            uint32_t fid = s->pmap_table[mid].form_id;
            if (fid == form_id) {
                found = s->pmap_table[mid];
                hit = 1;
                break;
            }
            if (fid < form_id) lo = mid + 1u;
            else hi = mid;
        }
        /* If the full file fit in pmap_table, a miss here is definitive — NEVER hit disk! */
        if (!hit && s->manifest.pmap_count <= s->pmap_table_count) {
            return -1;
        }
    }

    if (!hit) {
        if (!s->data_dir[0] || s->manifest.pmap_count <= (uint32_t)s->asset_map_count) {
            return -1;
        }
        char path[512];
        snprintf(path, sizeof(path), "%s/world_assets.pmap", s->data_dir);
        g_assets_disk_opens++;
        FILE *fp = fopen(path, "rb");
        if (!fp) return -1;

        FnvPspPmapHeader mh;
        if (fread(&mh, 1, sizeof(mh), fp) != sizeof(mh) ||
            mh.magic != FNVPSP_MAGIC_PMAP || mh.version != FNVPSP_FMT_VERSION ||
            mh.entry_count == 0) {
            fclose(fp);
            return -1;
        }

        uint32_t lo = 0, hi = mh.entry_count;
        while (lo < hi) {
            uint32_t mid = lo + (hi - lo) / 2u;
            long pos = (long)sizeof(FnvPspPmapHeader) + (long)mid * (long)sizeof(FnvPspAssetMapEntry);
            if (fseek(fp, pos, SEEK_SET) != 0) break;
            if (fread(&found, sizeof(found), 1, fp) != 1) break;
            if (found.form_id == form_id) { hit = 1; break; }
            if (found.form_id < form_id) lo = mid + 1u;
            else hi = mid;
        }
        fclose(fp);
        if (!hit) return -1;
    }

    memset(out, 0, sizeof(*out));
    out->form_id = found.form_id;
    memcpy(out->rec_type, found.rec_type, 4);
    out->stat_a = found.stat_a;
    out->txst_submesh_slot = found.txst_submesh_slot;
    out->armor_form_id = found.armor_form_id;
    out->weapon_form_id = found.weapon_form_id;
    out->race_form_id = found.race_form_id;
    out->voice_type_id = found.voice_type_id;
    out->flags = found.flags;
    read_ptxt_string_cached(s, found.name_str_id, out->name, sizeof(out->name));
    read_ptxt_string_cached(s, found.model_str_id, out->model_path, sizeof(out->model_path));
    read_ptxt_string_cached(s, found.txst_diffuse_str_id, out->txst_diffuse_path, sizeof(out->txst_diffuse_path));
    read_ptxt_string_cached(s, found.head_str_id, out->head_path, sizeof(out->head_path));
    read_ptxt_string_cached(s, found.hair_str_id, out->hair_path, sizeof(out->hair_path));
    read_ptxt_string_cached(s, found.hat_str_id, out->hat_path, sizeof(out->hat_path));
    return 0;
}

/*
 * O(log N) on-disk binary search across ALL retail XTEL doors in sorted world_doors.pdr
 * keyed by exact src_ref_form_id (supports both interior & exterior return doors without RAM cap loss!).
 */
int assets_lookup_door_disk(const EngineState *s, uint32_t src_ref_form_id, RetailDoorRam *out) {
    if (!s || !out || src_ref_form_id == 0u || !s->data_dir[0]) return -1;
    FILE *fp = assets_open_resolved_file(s, "world_doors.pdr", NULL, 0);
    if (!fp) return -1;
    FnvPspPdrHeader dh;
    if (fread(&dh, 1, sizeof(dh), fp) != sizeof(dh) ||
        dh.magic != FNVPSP_MAGIC_PDR || dh.version != FNVPSP_FMT_VERSION || dh.door_count == 0u) {
        fclose(fp);
        return -1;
    }
    uint32_t lo = 0, hi = dh.door_count;
    FnvPspTeleportDoor found;
    int hit = 0;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        long pos = (long)sizeof(FnvPspPdrHeader) + (long)mid * (long)sizeof(FnvPspTeleportDoor);
        if (fseek(fp, pos, SEEK_SET) != 0) break;
        if (fread(&found, sizeof(found), 1, fp) != 1) break;
        if (found.src_ref_form_id == src_ref_form_id) { hit = 1; break; }
        if (found.src_ref_form_id < src_ref_form_id) lo = mid + 1u;
        else hi = mid;
    }
    fclose(fp);
    if (!hit) return -1;

    memset(out, 0, sizeof(*out));
    out->src_ref_form_id = found.src_ref_form_id;
    out->src_cell_form_id = found.src_cell_form_id;
    out->dst_cell_form_id = found.dst_cell_form_id;
    out->dst_world_form_id = found.dst_world_form_id;
    memcpy(out->src_pos, found.src_pos, sizeof(out->src_pos));
    memcpy(out->dst_pos, found.dst_pos, sizeof(out->dst_pos));
    out->dst_yaw = found.dst_yaw;
    out->dst_is_interior = found.dst_is_interior ? 1u : 0u;
    if (read_ptxt_string_cached(s, found.dst_name_str_id, out->dst_name, sizeof(out->dst_name)) != 0 ||
        !out->dst_name[0]) {
        snprintf(out->dst_name, sizeof(out->dst_name), "%s",
                 out->dst_is_interior ? "Mojave Interior" : "Mojave Wasteland");
    }
    return 0;
}

/*
 * Sequential chunked scan across ALL retail XTEL doors in world_doors.pdr to find
 * an entrance door pointing into `dst_cell_form_id` (eliminates the 128-entry RAM cap
 * that previously forced Doc Mitchell's House 0x00104C1C to spawn at (0,0,0)!).
 */
int assets_find_door_to_cell_disk(const EngineState *s, uint32_t dst_cell_form_id, RetailDoorRam *out) {
    if (!s || !out || dst_cell_form_id == 0u || !s->data_dir[0]) return -1;
    FILE *fp = assets_open_resolved_file(s, "world_doors.pdr", NULL, 0);
    if (!fp) return -1;
    FnvPspPdrHeader dh;
    if (fread(&dh, 1, sizeof(dh), fp) != sizeof(dh) ||
        dh.magic != FNVPSP_MAGIC_PDR || dh.version != FNVPSP_FMT_VERSION || dh.door_count == 0u) {
        fclose(fp);
        return -1;
    }
    FnvPspTeleportDoor chunk[64];
    FnvPspTeleportDoor found;
    int hit = 0;
    uint32_t rem = dh.door_count;
    while (rem > 0u && !hit) {
        uint32_t take = (rem > 64u) ? 64u : rem;
        size_t got = fread(chunk, sizeof(FnvPspTeleportDoor), take, fp);
        if (got == 0u) break;
        for (size_t i = 0; i < got; i++) {
            if (chunk[i].dst_cell_form_id == dst_cell_form_id) {
                found = chunk[i];
                hit = 1;
                break;
            }
        }
        rem -= (uint32_t)got;
    }
    fclose(fp);
    if (!hit) return -1;

    memset(out, 0, sizeof(*out));
    out->src_ref_form_id = found.src_ref_form_id;
    out->src_cell_form_id = found.src_cell_form_id;
    out->dst_cell_form_id = found.dst_cell_form_id;
    out->dst_world_form_id = found.dst_world_form_id;
    memcpy(out->src_pos, found.src_pos, sizeof(out->src_pos));
    memcpy(out->dst_pos, found.dst_pos, sizeof(out->dst_pos));
    out->dst_yaw = found.dst_yaw;
    out->dst_is_interior = found.dst_is_interior ? 1u : 0u;
    if (read_ptxt_string_cached(s, found.dst_name_str_id, out->dst_name, sizeof(out->dst_name)) != 0 ||
        !out->dst_name[0]) {
        snprintf(out->dst_name, sizeof(out->dst_name), "%s",
                 out->dst_is_interior ? "Mojave Interior" : "Mojave Wasteland");
    }
    return 0;
}

/* O(log N) lookup in v2 cell_refs.pref FnvPspCellSpan[] directory by cell_form_id */
int assets_find_cell_span_disk(const EngineState *s, uint32_t cell_form_id, FnvPspCellSpan *out_span) {
    if (!s || !out_span || cell_form_id == 0u || !s->data_dir[0]) return -1;
    FILE *fp = assets_open_resolved_file(s, "cell_refs.pref", NULL, 0);
    if (!fp) return -1;
    FnvPspPrefHeader rh;
    if (fread(&rh, 1, sizeof(rh), fp) != sizeof(rh) ||
        rh.magic != FNVPSP_MAGIC_PREF || rh.version != FNVPSP_FMT_VERSION ||
        rh.span_count == 0u) {
        fclose(fp);
        return -1;
    }
    uint32_t lo = 0u, hi = rh.span_count;
    FnvPspCellSpan cur;
    int hit = 0;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        long pos = (long)rh.span_offset + (long)mid * (long)sizeof(FnvPspCellSpan);
        if (fseek(fp, pos, SEEK_SET) != 0 || fread(&cur, sizeof(cur), 1, fp) != 1) break;
        if (cur.cell_form_id == cell_form_id) { hit = 1; break; }
        if (cur.cell_form_id < cell_form_id) lo = mid + 1u;
        else hi = mid;
    }
    fclose(fp);
    if (!hit) return -1;
    *out_span = cur;
    return 0;
}

int assets_find_exterior_cell_span(const EngineState *s, uint32_t world_form_id, int gx, int gy,
                                   FnvPspCellSpan *out_span) {
    if (!s || !out_span || world_form_id == 0u || !s->data_dir[0]) return -1;
    FILE *fp = assets_open_resolved_file(s, "cell_refs.pref", NULL, 0);
    if (!fp) return -1;
    FnvPspPrefHeader rh;
    if (fread(&rh, 1, sizeof(rh), fp) != sizeof(rh) ||
        rh.magic != FNVPSP_MAGIC_PREF || rh.version != FNVPSP_FMT_VERSION ||
        rh.span_count == 0u) {
        fclose(fp);
        return -1;
    }
    if (fseek(fp, (long)rh.span_offset, SEEK_SET) != 0) { fclose(fp); return -1; }
    int hit = 0;
    FnvPspCellSpan cur;
    for (uint32_t i = 0; i < rh.span_count; i++) {
        if (fread(&cur, sizeof(cur), 1, fp) != 1) break;
        if ((cur.flags & FNVPSP_CELL_FLAG_INTERIOR) != 0u) continue;
        if (cur.world_form_id == world_form_id && (int)cur.grid_x == gx && (int)cur.grid_y == gy) {
            *out_span = cur;
            hit = 1;
            break;
        }
    }
    fclose(fp);
    return hit ? 0 : -1;
}

int assets_read_cell_span_refs(const EngineState *s, const FnvPspCellSpan *span,
                               FnvPspCellRef *out_refs, int max_refs) {
    if (!s || !span || !out_refs || max_refs <= 0 || span->ref_count == 0u) return 0;
    FILE *fp = assets_open_resolved_file(s, "cell_refs.pref", NULL, 0);
    if (!fp) return 0;
    FnvPspPrefHeader rh;
    if (fread(&rh, 1, sizeof(rh), fp) != sizeof(rh) ||
        rh.magic != FNVPSP_MAGIC_PREF || rh.version != FNVPSP_FMT_VERSION) {
        fclose(fp);
        return 0;
    }
    uint32_t to_read = span->ref_count;
    if (to_read > (uint32_t)max_refs) to_read = (uint32_t)max_refs;
    if (span->first_ref_idx + to_read > rh.ref_count) {
        if (span->first_ref_idx >= rh.ref_count) { fclose(fp); return 0; }
        to_read = rh.ref_count - span->first_ref_idx;
    }
    long pos = (long)rh.refs_offset + (long)span->first_ref_idx * (long)sizeof(FnvPspCellRef);
    int got = 0;
    if (fseek(fp, pos, SEEK_SET) == 0) {
        got = (int)fread(out_refs, sizeof(FnvPspCellRef), to_read, fp);
    }
    fclose(fp);
    return got;
}

int assets_resolve_land_tile_path(const EngineState *s, uint32_t world_form_id, int gx, int gy,
                                  char *out_path, size_t out_sz) {
    if (!s || world_form_id == 0u || !out_path || out_sz < 16) return -1;
    char rel[128];
    snprintf(rel, sizeof(rel), "land_tiles/land_%08x_%d_%d.ptex", (unsigned)world_form_id, gx, gy);
    return assets_resolve_file_path(s, rel, out_path, out_sz);
}

int assets_load_cell_lights_disk(EngineState *s, uint32_t world_form_id, uint32_t cell_form_id) {
    if (!s) return 0;
    s->cell_light_count = 0;
    FILE *fp = assets_open_resolved_file(s, "cell_lights.plgt", NULL, 0);
    if (!fp) return 0;
    FnvPspPlgtHeader hdr;
    if (fread(&hdr, 1, sizeof(hdr), fp) != sizeof(hdr) ||
        hdr.magic != FNVPSP_MAGIC_PLGT || hdr.version != FNVPSP_FMT_VERSION ||
        hdr.span_count == 0u || hdr.light_count == 0u) {
        fclose(fp);
        return 0;
    }
    uint32_t lo = 0u, hi = hdr.span_count;
    FnvPspLightSpan hit;
    int found = 0;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        long off = (long)hdr.span_offset + (long)mid * (long)sizeof(FnvPspLightSpan);
        if (fseek(fp, off, SEEK_SET) != 0 || fread(&hit, 1, sizeof(hit), fp) != sizeof(hit)) break;
        if (hit.world_form_id == world_form_id && hit.cell_form_id == cell_form_id) { found = 1; break; }
        if (hit.world_form_id < world_form_id ||
            (hit.world_form_id == world_form_id && hit.cell_form_id < cell_form_id)) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    if (!found || hit.light_count == 0u || hit.first_light >= hdr.light_count) {
        fclose(fp);
        return 0;
    }
    uint32_t avail = hdr.light_count - hit.first_light;
    uint32_t take = hit.light_count;
    if (take > avail) take = avail;
    if (take > MAX_CELL_LIGHTS) take = MAX_CELL_LIGHTS;
    long loff = (long)hdr.lights_offset + (long)hit.first_light * (long)sizeof(FnvPspPointLight);
    if (fseek(fp, loff, SEEK_SET) == 0) {
        size_t got = fread(s->cell_lights, sizeof(FnvPspPointLight), take, fp);
        s->cell_light_count = (int)got;
    }
    fclose(fp);
    return s->cell_light_count;
}

int assets_load_exterior_lights_disk(EngineState *s, uint32_t world_form_id, int gx, int gy) {
    if (!s) return 0;
    s->cell_light_count = 0;
    if (world_form_id == 0u) return 0;
    FILE *fp = assets_open_resolved_file(s, "cell_lights.plgt", NULL, 0);
    if (!fp) return 0;
    FnvPspPlgtHeader hdr;
    if (fread(&hdr, 1, sizeof(hdr), fp) != sizeof(hdr) ||
        hdr.magic != FNVPSP_MAGIC_PLGT || hdr.version != FNVPSP_FMT_VERSION ||
        hdr.span_count == 0u || hdr.light_count == 0u) {
        fclose(fp);
        return 0;
    }
    if (fseek(fp, (long)hdr.span_offset, SEEK_SET) != 0) { fclose(fp); return 0; }
    for (uint32_t si = 0; si < hdr.span_count && s->cell_light_count < MAX_CELL_LIGHTS; si++) {
        FnvPspLightSpan sp;
        if (fread(&sp, 1, sizeof(sp), fp) != sizeof(sp)) break;
        if (sp.world_form_id < world_form_id) continue;
        if (sp.world_form_id > world_form_id) break;
        int dx = (int)sp.grid_x - gx;
        int dy = (int)sp.grid_y - gy;
        if (dx < -1 || dx > 1 || dy < -1 || dy > 1) continue;
        if (sp.light_count == 0u || sp.first_light >= hdr.light_count) continue;
        long saved = ftell(fp);
        uint32_t avail = hdr.light_count - sp.first_light;
        uint32_t room = (uint32_t)(MAX_CELL_LIGHTS - s->cell_light_count);
        uint32_t take = sp.light_count;
        if (take > avail) take = avail;
        if (take > room) take = room;
        long loff = (long)hdr.lights_offset + (long)sp.first_light * (long)sizeof(FnvPspPointLight);
        if (fseek(fp, loff, SEEK_SET) == 0) {
            size_t got = fread(&s->cell_lights[s->cell_light_count], sizeof(FnvPspPointLight), take, fp);
            s->cell_light_count += (int)got;
        }
        if (saved >= 0) fseek(fp, saved, SEEK_SET);
    }
    fclose(fp);
    return s->cell_light_count;
}

int assets_load_lod_entries_disk(EngineState *s, uint32_t world_form_id) {
    if (!s) return 0;
    s->lod_chunk_count = 0;
    for (int k = 0; k < MAX_LOD_CHUNKS; k++) s->lod_model_slots[k] = -1;
    if (world_form_id == 0u) return 0;
    FILE *fp = assets_open_resolved_file(s, "lod_index.plod", NULL, 0);
    if (!fp) return 0;
    FnvPspPlodHeader hdr;
    if (fread(&hdr, 1, sizeof(hdr), fp) != sizeof(hdr) ||
        hdr.magic != FNVPSP_MAGIC_PLOD || hdr.version != FNVPSP_FMT_VERSION ||
        hdr.entry_count == 0u) {
        fclose(fp);
        return 0;
    }
    float dists[MAX_LOD_CHUNKS];
    for (uint32_t i = 0; i < hdr.entry_count; i++) {
        FnvPspLodEntry le;
        if (fread(&le, 1, sizeof(le), fp) != sizeof(le)) break;
        if (le.world_form_id < world_form_id) continue;
        if (le.world_form_id > world_form_id) break;
        float dx = le.center_x_m - s->player_pos.x;
        float dz = le.center_z_m - s->player_pos.z;
        float d2 = dx * dx + dz * dz;
        if (s->lod_chunk_count < MAX_LOD_CHUNKS) {
            int idx = s->lod_chunk_count++;
            s->lod_chunks[idx] = le;
            dists[idx] = d2;
        } else {
            int worst = 0;
            for (int k = 1; k < MAX_LOD_CHUNKS; k++) {
                if (dists[k] > dists[worst]) worst = k;
            }
            if (d2 < dists[worst]) {
                s->lod_chunks[worst] = le;
                dists[worst] = d2;
            }
        }
    }
    fclose(fp);

    /* Preload up to 12 nearest LOD chunks outside sceGuStart() without permuting lod_chunks[] (negative cache = -2) */
    int order[MAX_LOD_CHUNKS];
    for (int i = 0; i < s->lod_chunk_count; i++) order[i] = i;
    for (int i = 0; i < s->lod_chunk_count; i++) {
        for (int j = i + 1; j < s->lod_chunk_count; j++) {
            if (dists[order[j]] < dists[order[i]]) {
                int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
            }
        }
    }
    int pre_lim = (s->lod_chunk_count > 12) ? 12 : s->lod_chunk_count;
    for (int k = 0; k < pre_lim; k++) {
        int idx = order[k];
        int slot = assets_load_pmdl_cached(s, s->lod_chunks[idx].model_path);
        s->lod_model_slots[idx] = (slot >= 0) ? slot : -2;
    }
    return s->lod_chunk_count;
}

/* ============================================================================
 * Data-Driven Retail ESM CONT/LVLI Container Loot Resolver (world_loot.plut)
 * ============================================================================ */

static const char *plut_ammo_name(uint8_t ammo_kind) {
    switch (ammo_kind) {
        case 1:  return "5.56MM ROUNDS";
        case 2:  return "20 GAUGE";
        case 3:  return "MICROFUSION CELL";
        case 4:  return ".308 ROUNDS";
        case 5:  return ".45 AUTO";
        case 6:  return "FRAG GRENADE";
        case 7:  return "MELEE";
        default: return "9MM ROUNDS";
    }
}

static int plut_find_item(FILE *fp, const FnvPspPlutHeader *hdr, uint32_t fid, FnvPspLootItemDef *out) {
    if (!hdr || hdr->item_count == 0u) return -1;
    uint32_t lo = 0u, hi = hdr->item_count;
    long base = (long)sizeof(FnvPspPlutHeader);
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        if (fseek(fp, base + (long)mid * (long)sizeof(FnvPspLootItemDef), SEEK_SET) != 0) return -1;
        FnvPspLootItemDef cur;
        if (fread(&cur, 1, sizeof(cur), fp) != sizeof(cur)) return -1;
        if (cur.form_id == fid) { *out = cur; return 0; }
        if (cur.form_id < fid) lo = mid + 1u;
        else hi = mid;
    }
    return -1;
}

static int plut_find_cont(FILE *fp, const FnvPspPlutHeader *hdr, uint32_t fid, FnvPspLootContainer *out) {
    if (!hdr || hdr->cont_count == 0u) return -1;
    uint32_t lo = 0u, hi = hdr->cont_count;
    long base = (long)sizeof(FnvPspPlutHeader) + (long)hdr->item_count * (long)sizeof(FnvPspLootItemDef);
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        if (fseek(fp, base + (long)mid * (long)sizeof(FnvPspLootContainer), SEEK_SET) != 0) return -1;
        FnvPspLootContainer cur;
        if (fread(&cur, 1, sizeof(cur), fp) != sizeof(cur)) return -1;
        if (cur.form_id == fid) { *out = cur; return 0; }
        if (cur.form_id < fid) lo = mid + 1u;
        else hi = mid;
    }
    return -1;
}

static uint32_t plut_rng_next(uint32_t *st) {
    uint32_t x = *st;
    if (x == 0u) x = 0x811C9DC5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *st = x;
    return x;
}

static void plut_append_summary(char *buf, size_t sz, const char *txt) {
    if (!buf || sz < 8u || !txt || !*txt) return;
    size_t cur = strlen(buf);
    if (cur + 4u >= sz) return;
    if (cur > 0u) {
        snprintf(buf + cur, sz - cur, ", %.24s", txt);
    } else {
        snprintf(buf, sz, "%.28s", txt);
    }
}

static void plut_expand_recursive(EngineState *s, FILE *fp, const FnvPspPlutHeader *hdr,
                                  uint32_t cont_fid, int depth, uint32_t *rng,
                                  int *added, char *out_summary, size_t out_sz) {
    /* Review Focus #2: Hard depth cap 4 guarantees termination even on cyclic LVLI graphs! */
    if (depth > 4 || *added >= 6) return;
    FnvPspLootContainer c;
    if (plut_find_cont(fp, hdr, cont_fid, &c) != 0 || c.entry_count == 0u) return;
    if (c.first_entry >= hdr->entry_count) return;

    int is_lvli = (c.flags & FNVPSP_LOOT_FLAG_IS_LVLI) ? 1 : 0;
    if (is_lvli) {
        uint32_t cnone = FNVPSP_LOOT_CHANCE_NONE(c.flags);
        if (cnone > 0u && (plut_rng_next(rng) % 100u) < cnone) return;
    }

    uint32_t avail = hdr->entry_count - c.first_entry;
    uint32_t cnt = c.entry_count;
    if (cnt > avail) cnt = avail;
    if (cnt > 1024u) cnt = 1024u;

    long ebase = (long)sizeof(FnvPspPlutHeader) +
                 (long)hdr->item_count * (long)sizeof(FnvPspLootItemDef) +
                 (long)hdr->cont_count * (long)sizeof(FnvPspLootContainer);

    int plvl = (s->player_stats.level > 0) ? s->player_stats.level : 1;
    int pick_one = (is_lvli && (c.flags & FNVPSP_LOOT_FLAG_CALC_EACH_ITEM) == 0u);

    /* Stream-scan ALL entries in 32-entry chunks (zero 32-entry silent truncation on large retail LVLIs!) */
    FnvPspLootEntry selected_one;
    int has_selected_one = 0;
    if (pick_one) {
        uint32_t elig_seen = 0u;
        uint32_t any_seen = 0u;
        FnvPspLootEntry fallback_one;
        memset(&selected_one, 0, sizeof(selected_one));
        memset(&fallback_one, 0, sizeof(fallback_one));
        for (uint32_t off = 0u; off < cnt; off += 32u) {
            uint32_t n = (cnt - off > 32u) ? 32u : (cnt - off);
            FnvPspLootEntry chunk[32];
            if (fseek(fp, ebase + (long)(c.first_entry + off) * (long)sizeof(FnvPspLootEntry), SEEK_SET) != 0) break;
            if (fread(chunk, sizeof(FnvPspLootEntry), n, fp) != n) break;
            for (uint32_t j = 0u; j < n; j++) {
                any_seen++;
                if ((plut_rng_next(rng) % any_seen) == 0u) fallback_one = chunk[j];
                if ((int)chunk[j].min_level <= plvl) {
                    elig_seen++;
                    if ((plut_rng_next(rng) % elig_seen) == 0u) {
                        selected_one = chunk[j];
                        has_selected_one = 1;
                    }
                }
            }
        }
        if (!has_selected_one && any_seen > 0u) {
            selected_one = fallback_one;
            has_selected_one = 1;
        }
    }

    uint32_t loop_total = pick_one ? (has_selected_one ? 1u : 0u) : cnt;
    for (uint32_t off = 0u; off < loop_total && *added < 6; off += 32u) {
        uint32_t n = (loop_total - off > 32u) ? 32u : (loop_total - off);
        FnvPspLootEntry chunk[32];
        if (pick_one) {
            chunk[0] = selected_one;
            n = 1u;
        } else {
            if (fseek(fp, ebase + (long)(c.first_entry + off) * (long)sizeof(FnvPspLootEntry), SEEK_SET) != 0) break;
            if (fread(chunk, sizeof(FnvPspLootEntry), n, fp) != n) break;
        }
        for (uint32_t j = 0u; j < n && *added < 6; j++) {
            const FnvPspLootEntry *en = &chunk[j];
            if (is_lvli && !pick_one && (int)en->min_level > plvl) continue;
            FnvPspLootContainer subc;
            if (plut_find_cont(fp, hdr, en->item_form_id, &subc) == 0) {
                plut_expand_recursive(s, fp, hdr, en->item_form_id, depth + 1, rng, added, out_summary, out_sz);
                continue;
            }
            FnvPspLootItemDef def;
            if (plut_find_item(fp, hdr, en->item_form_id, &def) != 0) continue;
            int qty = (en->count > 0u) ? (int)en->count : 1;

            if (def.item_kind == FNV_ITEM_AMMO && fnv_has_perk(&s->player_stats, FNV_PERK_SCROUNGER)) {
                qty = (qty * 3 + 1) / 2;
            }
            if (def.item_kind == FNV_ITEM_WEAPON && def.mine_id == 0xFFu) {
                float iv = (def.fire_ms >= 80u) ? ((float)def.fire_ms / 1000.0f) : 0.32f;
                float rng_m = (def.range_m >= 2.0f) ? def.range_m : 32.0f;
                engine_unlock_weapon_ex(s, def.form_id, def.name, plut_ammo_name(def.ammo_kind),
                                        def.stat_power > 0 ? def.stat_power : 14,
                                        def.ap_cost > 0 ? (int)def.ap_cost : 20,
                                        def.clip_size > 0 ? (int)def.clip_size : 10,
                                        rng_m, iv, (int)def.crit_bonus,
                                        (FnvWeaponClass)(def.weapon_class <= 4u ? def.weapon_class : 0u));
                plut_append_summary(out_summary, out_sz, def.name);
                (*added)++;
            } else if (def.mine_id < MINE_KIND_COUNT) {
                FnvInventoryItem it;
                memset(&it, 0, sizeof(it));
                it.form_id = def.form_id;
                snprintf(it.name, sizeof(it.name), "%s", mine_name((FnvMineKind)def.mine_id));
                it.kind = FNV_ITEM_AMMO;
                it.quantity = qty;
                it.weight = 0.5f;
                it.value = def.value > 0 ? def.value : 25;
                fnv_inv_add(&s->inventory, &it);
                plut_append_summary(out_summary, out_sz, it.name);
                (*added)++;
            } else {
                FnvInventoryItem it;
                memset(&it, 0, sizeof(it));
                it.form_id = def.form_id;
                snprintf(it.name, sizeof(it.name), "%.27s", def.name);
                it.kind = (FnvItemKind)(def.item_kind <= FNV_ITEM_MOD ? def.item_kind : FNV_ITEM_MISC);
                it.quantity = qty;
                it.weight = (float)def.weight_q8 / 256.0f;
                it.value = def.value;
                if (def.item_kind == FNV_ITEM_ARMOR) {
                    uint8_t aid = (def.weapon_class < FNV_ARMOR_COUNT) ? def.weapon_class : 1u;
                    it.effect_power = (int32_t)aid;
                    s->player_stats.owned_armor_mask |= (1u << aid);
                } else if (def.item_kind == FNV_ITEM_AID && def.chem_id < CHEM_COUNT) {
                    it.effect_power = (int32_t)def.chem_id;
                } else {
                    it.effect_power = def.stat_power;
                }
                fnv_inv_add(&s->inventory, &it);
                plut_append_summary(out_summary, out_sz, it.name);
                (*added)++;
            }
        }
    }
}

int loot_resolve_container_disk(EngineState *s, uint32_t cont_form_id, uint32_t persist_key,
                                char *out_summary, size_t out_sz) {
    if (out_summary && out_sz > 0) out_summary[0] = '\0';
    if (!s || cont_form_id == 0u) return -1;
    FILE *fp = assets_open_resolved_file(s, "world_loot.plut", NULL, 0);
    if (!fp) return -1;
    FnvPspPlutHeader hdr;
    if (fread(&hdr, 1, sizeof(hdr), fp) != sizeof(hdr) ||
        hdr.magic != FNVPSP_MAGIC_PLUT || hdr.version != FNVPSP_FMT_VERSION ||
        hdr.cont_count == 0u) {
        fclose(fp);
        return -1;
    }
    FnvPspLootContainer chk;
    if (plut_find_cont(fp, &hdr, cont_form_id, &chk) != 0) {
        fclose(fp);
        return -1;
    }
    uint32_t rng = (persist_key ^ (uint32_t)s->player_stats.level ^ cont_form_id) * 16777619u + 2166136261u;
    int added = 0;
    plut_expand_recursive(s, fp, &hdr, cont_form_id, 0, &rng, &added, out_summary, out_sz);
    fclose(fp);

    /* Fortune Finder perk grants extra caps from every searched container */
    int bonus_caps = fnv_has_perk(&s->player_stats, FNV_PERK_FORTUNE_FINDER) ? 18 : 6;
    s->player_stats.caps += bonus_caps;
    return added;
}

int assets_load_ptex_file(const char *path, FnvPspTexHeader *out_hdr, uint8_t **out_data) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    FnvPspTexHeader th;
    if (fread(&th, 1, sizeof(th), fp) != sizeof(th) ||
        th.magic != FNVPSP_MAGIC_PTEX || th.version != FNVPSP_FMT_VERSION ||
        th.data_size == 0 || th.data_size > 1024u * 1024u) {
        fclose(fp);
        return -1;
    }
    uint8_t *pix = (uint8_t *)malloc(th.data_size);
    if (!pix) { fclose(fp); return -1; }
    size_t got = fread(pix, 1, th.data_size, fp);
    fclose(fp);
    if (got != th.data_size) { free(pix); return -1; }
    *out_hdr = th;
    *out_data = pix;
    return 0;
}

/* Inspect actual CLUT8 / RGB565 / RGBA4444 / RGBA8888 average RGB of a loaded .ptex */
static void ptex_measure_avg_rgb(const FnvPspTexHeader *th, const uint8_t *px,
                                 int *out_r, int *out_g, int *out_b) {
    uint64_t sr = 0, sg = 0, sb = 0, cnt = 0;
    if (th->format == FNVPSP_PSM_T8 && th->data_size >= 1024u) {
        /* For CLUT8, sample the actual indexed level-0 pixels (up to 4096) via the 256-color CLUT */
        uint32_t np = (uint32_t)th->width * (uint32_t)th->height;
        uint32_t avail = th->data_size - 1024u;
        if (np > avail) np = avail;
        uint32_t step = (np > 1024u) ? (np / 1024u) : 1u;
        const uint8_t *idx_buf = px + 1024u;
        for (uint32_t i = 0; i < np; i += step) {
            uint8_t ci = idx_buf[i];
            sr += px[ci * 4u + 0];
            sg += px[ci * 4u + 1];
            sb += px[ci * 4u + 2];
            cnt++;
        }
    } else if (th->format == FNVPSP_PSM_5650 && th->data_size >= 2u) {
        uint32_t np = th->data_size / 2u;
        uint32_t step = (np > 1024u) ? (np / 1024u) : 1u;
        for (uint32_t i = 0; i < np; i += step) {
            uint16_t p = (uint16_t)(px[i * 2u] | (px[i * 2u + 1u] << 8));
            sr += (p & 0x1Fu) * 8u;
            sg += ((p >> 5) & 0x3Fu) * 4u;
            sb += ((p >> 11) & 0x1Fu) * 8u;
            cnt++;
        }
    } else if (th->format == FNVPSP_PSM_4444 && th->data_size >= 2u) {
        uint32_t np = th->data_size / 2u;
        uint32_t step = (np > 1024u) ? (np / 1024u) : 1u;
        for (uint32_t i = 0; i < np; i += step) {
            uint16_t p = (uint16_t)(px[i * 2u] | (px[i * 2u + 1u] << 8));
            sr += (p & 0x0Fu) * 17u;
            sg += ((p >> 4) & 0x0Fu) * 17u;
            sb += ((p >> 8) & 0x0Fu) * 17u;
            cnt++;
        }
    } else if (th->format == FNVPSP_PSM_8888 && th->data_size >= 4u) {
        uint32_t np = th->data_size / 4u;
        uint32_t step = (np > 1024u) ? (np / 1024u) : 1u;
        for (uint32_t i = 0; i < np; i += step) {
            sr += px[i * 4u + 0];
            sg += px[i * 4u + 1];
            sb += px[i * 4u + 2];
            cnt++;
        }
    }
    if (cnt == 0) { *out_r = *out_g = *out_b = 0; return; }
    *out_r = (int)(sr / cnt);
    *out_g = (int)(sg / cnt);
    *out_b = (int)(sb / cnt);
}

static int tex_is_non_western_surface(const char *rel) {
    if (!rel) return 1;
    return str_contains_ci(rel, "vault") || str_contains_ci(rel, "dungeon") ||
           str_contains_ci(rel, "metro") || str_contains_ci(rel, "sewer") ||
           str_contains_ci(rel, "cave") || str_contains_ci(rel, "tech") ||
           str_contains_ci(rel, "enclave") || str_contains_ci(rel, "brotherhood") ||
           str_contains_ci(rel, "bunker") || str_contains_ci(rel, "silo") ||
           str_contains_ci(rel, "office") || str_contains_ci(rel, "cabinet") ||
           str_contains_ci(rel, "furniture") || str_contains_ci(rel, "clutter") ||
           str_contains_ci(rel, "door") || str_contains_ci(rel, "sign") ||
           str_contains_ci(rel, "window") || str_contains_ci(rel, "trim") ||
           str_contains_ci(rel, "glass") || str_contains_ci(rel, "decal") ||
           str_contains_ci(rel, "grate") || str_contains_ci(rel, "fence") ||
           str_contains_ci(rel, "pipe") || str_contains_ci(rel, "machin") ||
           str_contains_ci(rel, "console") || str_contains_ci(rel, "panel") ||
           str_contains_ci(rel, "terminal") || str_contains_ci(rel, "neon") ||
           str_contains_ci(rel, "monitor") || str_contains_ci(rel, "locker") ||
           str_contains_ci(rel, "crate") || str_contains_ci(rel, "desk") ||
           str_contains_ci(rel, "table") || str_contains_ci(rel, "chair") ||
           str_contains_ci(rel, "shelf") || str_contains_ci(rel, "billboard") ||
           str_contains_ci(rel, "poster") || str_contains_ci(rel, "blood") ||
           str_contains_ci(rel, "gore") || str_contains_ci(rel, "nuka");
}

static int assets_load_ptex_fp(FILE *fp, FnvPspTexHeader *out_hdr, uint8_t **out_data) {
    if (!fp || !out_hdr || !out_data) return -1;
    if (fread(out_hdr, 1, sizeof(*out_hdr), fp) != sizeof(*out_hdr)) return -1;
    if (out_hdr->magic != FNVPSP_MAGIC_PTEX || out_hdr->version != FNVPSP_FMT_VERSION ||
        out_hdr->data_size == 0 || out_hdr->data_size > 2u * 1024u * 1024u) {
        return -1;
    }
    uint8_t *buf = (uint8_t *)malloc(out_hdr->data_size);
    if (!buf) return -1;
    if (fread(buf, 1, out_hdr->data_size, fp) != out_hdr->data_size) {
        free(buf);
        return -1;
    }
    *out_data = buf;
    return 0;
}

/* quality_mode: 0=any, 1=warm sand ground, 2=warm western wood, 3=warm desert rock,
 * 4=warm neutral plaster/adobe (NO Vault green!), 5=warm interior hardwood floor, 6=neutral corrugated roof */
static int upload_ptex_rel_checked(EngineState *s, const char *rel_path, const char *tag, int quality_mode) {
    if (!rel_path || !rel_path[0] || !s->data_dir[0]) return -1;
    char low[256];
    str_lower_copy(rel_path, low, sizeof(low));
    if (miss_cache_contains(g_ptex_miss, g_ptex_miss_count, low)) return -1;

    FnvPspTexHeader th;
    uint8_t *px = NULL;
    int ok = 0;
    FILE *fp = assets_open_resolved_file(s, low, NULL, 0);
    if (!fp && strncmp(low, "textures/", 9) != 0) {
        char pref[280];
        snprintf(pref, sizeof(pref), "textures/%.255s", low);
        fp = assets_open_resolved_file(s, pref, NULL, 0);
    }
    if (!fp && strcmp(low, rel_path) != 0) {
        fp = assets_open_resolved_file(s, rel_path, NULL, 0);
    }
    if (fp) {
        ok = (assets_load_ptex_fp(fp, &th, &px) == 0);
        fclose(fp);
    }
    if (!ok) {
        miss_cache_insert(g_ptex_miss, &g_ptex_miss_count, MAX_PTEX_MISS_CACHE, low);
        return -1;
    }

    if (quality_mode > 0) {
        int ar = 0, ag = 0, ab = 0;
        ptex_measure_avg_rgb(&th, px, &ar, &ag, &ab);
        int reject = 0;
        if (quality_mode == 1) {
            /* Warm sunlit Mojave sand ONLY — reject dark gray/charcoal/ash ground! */
            if (ar < 95 || ag < 76 || ar < ab + 10) reject = 1;
        } else if (quality_mode == 2) {
            /* Warm weathered Mojave wood siding — reject Vault green/blue/soot/furniture! */
            if (ar < 72 || ag < 46 || ar < ab + 12 || ag > ar + 8) reject = 1;
        } else if (quality_mode == 3) {
            /* Warm desert ochre sandstone — reject blue/red signs, blood-red caves & near-black */
            if (ar < 84 || ag < 62 || ar < ab + 6 || (ar > ag * 2) || ab > ar) reject = 1;
        } else if (quality_mode == 4) {
            /* Warm neutral beige/cream adobe plaster — strictly reject Vault 101 green panels & dark dungeon walls! */
            if (ar < 115 || ag < 102 || ab < 72 || ag > ar + 6 || ab > ar + 6) reject = 1;
        } else if (quality_mode == 5) {
            /* Warm interior hardwood planks — strictly reject black/green grated Vault floors! */
            if (ar < 76 || ag < 54 || ar < ab + 10 || ag > ar + 6) reject = 1;
        } else if (quality_mode == 6) {
            /* Weathered corrugated tin roof — neutral metallic gray/tan, no bright neon/green */
            if (ar < 64 || ag < 64 || ab < 60 || abs(ar - ab) > 42 || ag > ar + 14) reject = 1;
        }
        if (reject) {
            free(px);
            return -1;
        }
    }

    if (th.format == FNVPSP_PSM_T8 || (th.flags & FNVPSP_PTEX_FLAG_HAS_CLUT)) {
        s->manifest.tex_clut8_count++;
    }
    if (th.mip_levels > 1 || (th.flags & FNVPSP_PTEX_FLAG_MIPMAPPED)) {
        s->manifest.tex_mipmapped_count++;
    }
    int slot = 1;
#ifdef TARGET_PSP
    slot = engine_gfx_upload_ptex_lru(tag ? tag : low, &th, px);
    if (slot >= 0) {
        s->manifest.vram_tex_used_bytes += th.data_size;
        if (quality_mode > 0) engine_gfx_pin_tex_slot(slot);
    }
#else
    (void)tag;
#endif
    free(px);
    return slot;
}

static int upload_ptex_rel(EngineState *s, const char *rel_path, const char *tag) {
    return upload_ptex_rel_checked(s, rel_path, tag, 0);
}

int assets_load_ptex_cached(EngineState *s, const char *rel_path) {
    return upload_ptex_rel(s, rel_path, rel_path);
}

static int model_slot_is_pinned(const EngineState *s, int slot) {
    if (slot < 0) return 0;
    if (slot == s->player_model_idx || slot == s->head_model_idx ||
        slot == s->cached_courier_slot || slot == s->cached_doctor_slot ||
        slot == s->cached_settler_slot || slot == s->cached_ncr_slot ||
        slot == s->cached_raider_slot || slot == s->cached_benny_slot ||
        slot == s->cached_sec_slot || slot == s->cached_crea_slot ||
        slot == s->cached_gecko_slot || slot == s->cached_deathclaw_slot ||
        slot == s->cached_scorp_slot || slot == s->cached_mutant_slot ||
        slot == s->cached_ghoul_slot || slot == s->cached_joshua_slot ||
        slot == s->cached_ulysses_slot || slot == s->cached_ghost_slot ||
        slot == s->cached_thinktank_slot ||
        slot == s->cached_eyebot_slot || slot == s->cached_cyberdog_slot) {
        return 1;
    }
    for (int i = 0; i < 8; i++) if (s->cached_weap_slots[i] == slot) return 1;
    for (int i = 0; i < 4; i++) if (s->cached_flora_slots[i] == slot) return 1;
    for (int i = 0; i < 6; i++) if (s->cached_furn_slots[i] == slot) return 1;
    for (int i = 0; i < s->cached_arch_count && i < 6; i++) if (s->cached_arch_slots[i] == slot) return 1;
    for (int i = 0; i < s->prop_count && i < MAX_PROPS; i++) {
        if (s->props[i].model_idx == slot) return 1;
    }
    for (int i = 0; i < s->enemy_count && i < MAX_ENEMIES; i++) {
        const ActorEntity *e = &s->enemies[i];
        if (!e->active) continue;
        if (e->model_idx == slot || e->head_model_idx == slot ||
            e->hair_model_idx == slot || e->hat_model_idx == slot || e->weap_model_idx == slot) {
            return 1;
        }
    }
    return 0;
}

static void compact_indices_with_submeshes(uint16_t *idx, uint32_t *io_ic,
                                           FnvPspSubmesh *subs, uint8_t sub_cnt,
                                           const uint8_t *keep_tri, uint32_t tri_cnt) {
    uint32_t ic = *io_ic;
    if (sub_cnt == 0u) {
        uint32_t w = 0;
        for (uint32_t t = 0; t + 2 < ic && (t / 3u) < tri_cnt; t += 3u) {
            if (!keep_tri[t / 3u]) continue;
            idx[w++] = idx[t];
            idx[w++] = idx[t + 1];
            idx[w++] = idx[t + 2];
        }
        if (w >= 24u) *io_ic = w;
        return;
    }
    uint16_t *tmp = (uint16_t *)malloc(ic * sizeof(uint16_t));
    if (!tmp) return;
    FnvPspSubmesh nsubs[FNVPSP_MAX_SUBMESHES];
    memcpy(nsubs, subs, (size_t)sub_cnt * sizeof(FnvPspSubmesh));
    uint32_t w = 0;
    for (uint8_t si = 0; si < sub_cnt; si++) {
        uint32_t s0 = subs[si].first_idx;
        uint32_t s1 = s0 + subs[si].idx_count;
        if (s0 > ic) s0 = ic;
        if (s1 > ic) s1 = ic;
        uint32_t out_start = w;
        for (uint32_t t = s0; t + 2 < s1; t += 3u) {
            if ((t / 3u) >= tri_cnt || !keep_tri[t / 3u]) continue;
            tmp[w++] = idx[t];
            tmp[w++] = idx[t + 1];
            tmp[w++] = idx[t + 2];
        }
        nsubs[si].first_idx = out_start;
        nsubs[si].idx_count = w - out_start;
    }
    if (w >= 24u) {
        memcpy(idx, tmp, w * sizeof(uint16_t));
        memcpy(subs, nsubs, (size_t)sub_cnt * sizeof(FnvPspSubmesh));
        *io_ic = w;
    }
    free(tmp);
}

int assets_load_pmdl_cached(EngineState *s, const char *rel_path) {
    if (!rel_path || !*rel_path || !s->data_dir[0]) return -1;
    char low[128];
    str_lower_copy(rel_path, low, sizeof(low));

    for (int i = 0; i < s->model_count; i++) {
        if (s->models[i].loaded && strcasecmp(s->models[i].rel_path, low) == 0) {
            s->models[i].last_used_frame = ++s->model_lru_tick;
            return i;
        }
    }
    if (miss_cache_contains(g_pmdl_miss, g_pmdl_miss_count, low)) return -1;

    int slot = -1;
    if (s->model_count < MAX_LOADED_MODELS) {
        slot = s->model_count;
    } else {
        /* LRU eviction among non-pinned slots so streaming across all of WastelandNV never stalls */
        uint32_t oldest = UINT32_MAX;
        for (int i = 0; i < MAX_LOADED_MODELS; i++) {
            if (model_slot_is_pinned(s, i)) continue;
            if (!s->models[i].loaded) { slot = i; break; }
            if (s->models[i].last_used_frame < oldest) {
                oldest = s->models[i].last_used_frame;
                slot = i;
            }
        }
        if (slot < 0) return -1;
    }

    FILE *fp = NULL;
    g_pmdl_probes++;
    fp = assets_open_resolved_file(s, low, NULL, 0);
    if (!fp && strncmp(low, "meshes/", 7) != 0) {
        char pref[160];
        snprintf(pref, sizeof(pref), "meshes/%.127s", low);
        fp = assets_open_resolved_file(s, pref, NULL, 0);
    }
    if (!fp && strcmp(low, rel_path) != 0) {
        fp = assets_open_resolved_file(s, rel_path, NULL, 0);
    }
    if (!fp) {
        miss_cache_insert(g_pmdl_miss, &g_pmdl_miss_count, MAX_PMDL_MISS_CACHE, low);
        return -1;
    }

    FnvPspModelHeader mh;
    if (fread(&mh, 1, sizeof(mh), fp) != sizeof(mh) ||
        mh.magic != FNVPSP_MAGIC_PMDL || mh.version != FNVPSP_FMT_VERSION ||
        mh.vertex_count == 0 || mh.vertex_count > 16384u ||
        mh.index_count < 3 || mh.index_count > 49152u) {
        fclose(fp);
        return -1;
    }
    FnvPspVertex *v = (FnvPspVertex *)malloc(mh.vertex_count * sizeof(FnvPspVertex));
    uint16_t *idx = (uint16_t *)malloc(mh.index_count * sizeof(uint16_t));
    if (!v || !idx) { free(v); free(idx); fclose(fp); return -1; }
    int ok = (fread(v, sizeof(FnvPspVertex), mh.vertex_count, fp) == mh.vertex_count &&
              fread(idx, sizeof(uint16_t), mh.index_count, fp) == mh.index_count);

    /* Optional v0.13.5 trailing per-vertex NiSkinData weights & multi-material submeshes! */
    FnvPspSkinWeight *sw = NULL;
    uint32_t sub_cnt = 0;
    FnvPspSubmesh subs[FNVPSP_MAX_SUBMESHES];
    memset(subs, 0, sizeof(subs));
    if (ok && (mh.flags & FNVPSP_PMDL_FLAG_SKINNED)) {
        sw = (FnvPspSkinWeight *)malloc(mh.vertex_count * sizeof(FnvPspSkinWeight));
        if (sw && fread(sw, sizeof(FnvPspSkinWeight), mh.vertex_count, fp) != mh.vertex_count) {
            free(sw);
            sw = NULL;
        }
    }
    if (ok && (mh.flags & FNVPSP_PMDL_FLAG_MULTIMAT)) {
        uint32_t sc = 0;
        if (fread(&sc, sizeof(uint32_t), 1, fp) == 1 && sc > 0 && sc <= FNVPSP_MAX_SUBMESHES) {
            if (fread(subs, sizeof(FnvPspSubmesh), sc, fp) == sc) {
                sub_cnt = sc;
            }
        }
    }
    fclose(fp);
    if (!ok) { free(v); free(idx); free(sw); return -1; }

    if (slot == s->model_count) {
        s->model_count++;
    } else {
        /* Free evicted LRU slot cleanly before overwriting */
        free(s->models[slot].verts);
        free(s->models[slot].rest_verts);
        free(s->models[slot].flat_verts);
        free(s->models[slot].skin_weights);
        free(s->models[slot].hw_skin_verts);
        free(s->models[slot].indices);
    }
    LoadedModel *m = &s->models[slot];
    memset(m, 0, sizeof(*m));
    m->loaded = 1;
    m->last_used_frame = ++s->model_lru_tick;
    snprintf(m->rel_path, sizeof(m->rel_path), "%.95s", low);
    m->hdr = mh;
    m->verts = v;
    m->indices = idx;
    m->skin_weights = sw;
    m->has_real_skin = (sw != NULL) ? 1 : 0;
    m->has_alpha = ((mh.flags & FNVPSP_PMDL_FLAG_HAS_ALPHA) || mh.submesh_alpha_mask != 0u) ? 1 : 0;
    m->submesh_alpha_mask16 = (uint16_t)(mh.submesh_alpha_mask | (uint16_t)((mh.flags >> 9u) & 0xFFu));
    m->submesh_alpha_mask = (uint8_t)(m->submesh_alpha_mask16 & 0xFFu);
    m->submesh_double_sided_mask = mh.submesh_double_sided_mask;
    m->is_interior_shell = (mh.flags & FNVPSP_PMDL_FLAG_INTERIOR_SHELL) ? 1u : 0u;
    m->has_havok = (mh.flags & FNVPSP_PMDL_FLAG_HAS_HAVOK) ? 1u : 0u;
    memcpy(m->havok_min, mh.havok_min, sizeof(m->havok_min));
    memcpy(m->havok_max, mh.havok_max, sizeof(m->havok_max));
    m->tex_slot = -1;
    m->submesh_count = (uint8_t)sub_cnt;
    for (uint32_t si = 0; si < sub_cnt; si++) {
        m->submeshes[si] = subs[si];
        m->submesh_tex[si] = -1;
    }

    /* Compute exact vertex AABB + robust symmetry & torso-mass check (immune to floating shoe dots!) */
    m->bounds_min[0] = m->bounds_max[0] = v[0].x;
    m->bounds_min[1] = m->bounds_max[1] = v[0].y;
    m->bounds_min[2] = m->bounds_max[2] = v[0].z;
    for (uint32_t i = 1; i < mh.vertex_count; i++) {
        if (v[i].x < m->bounds_min[0]) m->bounds_min[0] = v[i].x;
        if (v[i].x > m->bounds_max[0]) m->bounds_max[0] = v[i].x;
        if (v[i].y < m->bounds_min[1]) m->bounds_min[1] = v[i].y;
        if (v[i].y > m->bounds_max[1]) m->bounds_max[1] = v[i].y;
        if (v[i].z < m->bounds_min[2]) m->bounds_min[2] = v[i].z;
        if (v[i].z > m->bounds_max[2]) m->bounds_max[2] = v[i].z;
    }
    float ex = m->bounds_max[0] - m->bounds_min[0];
    float ey = m->bounds_max[1] - m->bounds_min[1];
    float ez = m->bounds_max[2] - m->bounds_min[2];
    float max_e = ex > ey ? (ex > ez ? ex : ez) : (ey > ez ? ey : ez);
    float min_xz = ex < ez ? ex : ez;

    int is_head_mesh = str_contains_ci(low, "headhuman") || str_contains_ci(low, "/head/");
    int is_crea_mesh = str_contains_ci(low, "creatures") || str_contains_ci(low, "securitron") ||
                       str_contains_ci(low, "gecko") || str_contains_ci(low, "scorp") ||
                       str_contains_ci(low, "deathclaw");
    int is_body_mesh = !is_head_mesh && !is_crea_mesh &&
                       ((mh.flags & FNVPSP_PMDL_FLAG_CHARACTER) ||
                        str_contains_ci(low, "armor/") || str_contains_ci(low, "characters/") ||
                        str_contains_ci(low, "outfit"));
    /* Only apply strict vertical/aspect sliver rejection to character body meshes!
     * Flat retail interior walls, floors, ceilings, rugs, desks, tables, beds & doors MUST render! */
    m->is_sliver = (max_e < 1e-4f ||
                    (is_body_mesh && !m->is_interior_shell &&
                     (ey < max_e * 0.28f || min_xz < max_e * 0.08f))) ? 1 : 0;

    if (!m->is_sliver && is_body_mesh && ey > 1e-4f) {
        /*
         * 3-LAYER BULLETPROOF CHARACTER MESH SANITIZER (v0.13.0):
         * Eliminates 100% of stray below-boot blue shards/sleeves/meatcaps EVEN on
         * previously converted .pmdl files, compacts indices[] cleanly, and recomputes
         * tight active-vertex bounds so Courier 6's boots always sit solidly on the floor!
         */
        uint32_t vc = mh.vertex_count;
        uint32_t ic = mh.index_count;

        /* Layer 1: Triangle Connected-Component Pruning (Union-Find / DSU) */
        uint16_t *parent = (uint16_t *)malloc(vc * sizeof(uint16_t));
        uint32_t *c_tris = (uint32_t *)calloc(vc, sizeof(uint32_t));
        float    *c_miny = (float *)malloc(vc * sizeof(float));
        float    *c_maxy = (float *)malloc(vc * sizeof(float));
        if (parent && c_tris && c_miny && c_maxy) {
            for (uint32_t i = 0; i < vc; i++) {
                parent[i] = (uint16_t)i;
                c_miny[i] = 1e9f;
                c_maxy[i] = -1e9f;
            }
            for (uint32_t t = 0; t + 2 < ic; t += 3) {
                uint32_t a = idx[t], b = idx[t + 1], c = idx[t + 2];
                if (a >= vc || b >= vc || c >= vc || a == b || b == c || a == c) continue;
                /* Union a-b */
                uint32_t ra = a, rb = b, rc = c;
                while (parent[ra] != ra) { parent[ra] = parent[parent[ra]]; ra = parent[ra]; }
                while (parent[rb] != rb) { parent[rb] = parent[parent[rb]]; rb = parent[rb]; }
                if (ra != rb) parent[rb] = (uint16_t)ra;
                while (parent[rc] != rc) { parent[rc] = parent[parent[rc]]; rc = parent[rc]; }
                if (ra != rc) parent[rc] = (uint16_t)ra;
            }
            uint32_t total_tris = 0;
            for (uint32_t t = 0; t + 2 < ic; t += 3) {
                uint32_t a = idx[t], b = idx[t + 1], c = idx[t + 2];
                if (a >= vc || b >= vc || c >= vc || a == b || b == c || a == c) continue;
                uint32_t r = a;
                while (parent[r] != r) { parent[r] = parent[parent[r]]; r = parent[r]; }
                c_tris[r]++;
                total_tris++;
                float ya = v[a].y, yb = v[b].y, yc = v[c].y;
                if (ya < c_miny[r]) c_miny[r] = ya;
                if (ya > c_maxy[r]) c_maxy[r] = ya;
                if (yb < c_miny[r]) c_miny[r] = yb;
                if (yb > c_maxy[r]) c_maxy[r] = yb;
                if (yc < c_miny[r]) c_miny[r] = yc;
                if (yc > c_maxy[r]) c_maxy[r] = yc;
            }
            int main_r = -1;
            float best_sc = -1.0f;
            for (uint32_t i = 0; i < vc; i++) {
                if (c_tris[i] < 4u) continue;
                float sp = c_maxy[i] - c_miny[i];
                float sc = sp * sqrtf((float)c_tris[i]);
                if (sc > best_sc) { best_sc = sc; main_r = (int)i; }
            }
            if (main_r >= 0 && total_tris > 12u) {
                float m_miny = c_miny[main_r];
                float m_maxy = c_maxy[main_r];
                float m_span = (m_maxy - m_miny > 1e-4f) ? (m_maxy - m_miny) : ey;
                uint32_t tri_cnt = ic / 3u;
                uint8_t *keep_tri = (uint8_t *)calloc(tri_cnt ? tri_cnt : 1u, 1);
                if (keep_tri) {
                    for (uint32_t t = 0; t + 2 < ic; t += 3) {
                        uint32_t a = idx[t], b = idx[t + 1], c = idx[t + 2];
                        if (a >= vc || b >= vc || c >= vc || a == b || b == c || a == c) continue;
                        uint32_t r = a;
                        while (parent[r] != r) r = parent[r];
                        int keep = 1;
                        if ((int)r != main_r) {
                            float sp = c_maxy[r] - c_miny[r];
                            /* Reject any disconnected island dipping below main body soles OR tiny floating scrap! */
                            if (c_miny[r] < m_miny - m_span * 0.015f) keep = 0;
                            if (c_tris[r] < total_tris / 14u && c_maxy[r] < m_miny + m_span * 0.28f) keep = 0;
                            if (c_tris[r] < total_tris / 24u && sp < m_span * 0.14f) keep = 0;
                        }
                        keep_tri[t / 3u] = (uint8_t)keep;
                    }
                    compact_indices_with_submeshes(idx, &ic, m->submeshes, m->submesh_count, keep_tri, tri_cnt);
                    free(keep_tri);
                }
            }
        }
        free(parent); free(c_tris); free(c_miny); free(c_maxy);

        /* Layer 2a: Gamebryo Standing Ground-Plane Clip (standing FNV boots sit at Y=0, collar ~112!) */
        float act_miny = 1e9f, act_maxy = -1e9f;
        for (uint32_t t = 0; t < ic; t++) {
            float y = v[idx[t]].y;
            if (y < act_miny) act_miny = y;
            if (y > act_maxy) act_maxy = y;
        }
        if (act_maxy > 45.0f && act_miny < -1.0f) {
            uint32_t tri_cnt = ic / 3u;
            uint8_t *keep_tri = (uint8_t *)calloc(tri_cnt ? tri_cnt : 1u, 1);
            if (keep_tri) {
                for (uint32_t t = 0; t + 2 < ic; t += 3) {
                    uint16_t a = idx[t], b = idx[t + 1], c = idx[t + 2];
                    if (v[a].y < -0.75f || v[b].y < -0.75f || v[c].y < -0.75f) continue;
                    keep_tri[t / 3u] = 1u;
                }
                compact_indices_with_submeshes(idx, &ic, m->submeshes, m->submesh_count, keep_tri, tri_cnt);
                free(keep_tri);
            }
        }

        /* Layer 2b: Scale-Independent 64-Bin Y-Density Gap & Below-Boot Tail Trim (catches welded shards!) */
        act_miny = 1e9f; act_maxy = -1e9f;
        uint8_t *vused = (uint8_t *)calloc(vc, 1);
        if (vused) {
            uint32_t used_cnt = 0;
            for (uint32_t t = 0; t < ic; t++) {
                uint16_t vi = idx[t];
                if (!vused[vi]) {
                    vused[vi] = 1;
                    used_cnt++;
                    if (v[vi].y < act_miny) act_miny = v[vi].y;
                    if (v[vi].y > act_maxy) act_maxy = v[vi].y;
                }
            }
            float act_ey = act_maxy - act_miny;
            if (used_cnt >= 24u && act_ey > 1e-4f) {
                uint32_t ybins[64];
                float b_minx[64], b_maxx[64];
                memset(ybins, 0, sizeof(ybins));
                for (int b = 0; b < 64; b++) { b_minx[b] = 1e9f; b_maxx[b] = -1e9f; }
                for (uint32_t i = 0; i < vc; i++) {
                    if (!vused[i]) continue;
                    int b = (int)(((v[i].y - act_miny) / act_ey) * 63.99f);
                    if (b < 0) b = 0;
                    if (b > 63) b = 63;
                    ybins[b]++;
                    if (v[i].x < b_minx[b]) b_minx[b] = v[i].x;
                    if (v[i].x > b_maxx[b]) b_maxx[b] = v[i].x;
                }
                int cut_bin = 0;
                int empty_run = 0;
                for (int b = 20; b >= 0; b--) {
                    if (ybins[b] == 0u) {
                        empty_run++;
                        if (empty_run >= 2 && b < 14) {
                            cut_bin = b + empty_run;
                            break;
                        }
                    } else {
                        empty_run = 0;
                    }
                }
                (void)b_minx; (void)b_maxx;
                if (cut_bin > 0 && cut_bin < 16) {
                    float cut_y = act_miny + ((float)cut_bin / 64.0f) * act_ey;
                    uint32_t tri_cnt = ic / 3u;
                    uint8_t *keep_tri = (uint8_t *)calloc(tri_cnt ? tri_cnt : 1u, 1);
                    if (keep_tri) {
                        for (uint32_t t = 0; t + 2 < ic; t += 3) {
                            uint16_t a = idx[t], b = idx[t + 1], c = idx[t + 2];
                            if (v[a].y < cut_y || v[b].y < cut_y || v[c].y < cut_y) continue;
                            keep_tri[t / 3u] = 1u;
                        }
                        compact_indices_with_submeshes(idx, &ic, m->submeshes, m->submesh_count, keep_tri, tri_cnt);
                        free(keep_tri);
                    }
                }
            }
            free(vused);
        }

        /* Layer 4 (v0.13.5): Impossible-Edge & Extreme-Silhouette-Outlier Triangle Pruner! */
        {
            float c_minx = 1e9f, c_maxx = -1e9f, c_miny = 1e9f, c_maxy = -1e9f, c_minz = 1e9f, c_maxz = -1e9f;
            for (uint32_t t = 0; t < ic; t++) {
                const FnvPspVertex *vp = &v[idx[t]];
                if (vp->x < c_minx) c_minx = vp->x;
                if (vp->x > c_maxx) c_maxx = vp->x;
                if (vp->y < c_miny) c_miny = vp->y;
                if (vp->y > c_maxy) c_maxy = vp->y;
                if (vp->z < c_minz) c_minz = vp->z;
                if (vp->z > c_maxz) c_maxz = vp->z;
            }
            float sp_y = c_maxy - c_miny;
            float mid_x = 0.5f * (c_minx + c_maxx);
            float mid_z = 0.5f * (c_minz + c_maxz);
            if (sp_y > 1e-4f) {
                float max_e2 = (sp_y * 0.52f) * (sp_y * 0.52f);
                float max_dx = sp_y * 0.88f;
                float max_dz = sp_y * 0.44f;
                uint32_t tri_cnt = ic / 3u;
                uint8_t *keep_tri = (uint8_t *)calloc(tri_cnt ? tri_cnt : 1u, 1);
                if (keep_tri) {
                    for (uint32_t t = 0; t + 2 < ic; t += 3) {
                        uint16_t a = idx[t], b = idx[t + 1], c = idx[t + 2];
                        const FnvPspVertex *va = &v[a], *vb = &v[b], *vc_p = &v[c];
                        if (fabsf(va->x - mid_x) > max_dx || fabsf(vb->x - mid_x) > max_dx || fabsf(vc_p->x - mid_x) > max_dx) continue;
                        if (fabsf(va->z - mid_z) > max_dz || fabsf(vb->z - mid_z) > max_dz || fabsf(vc_p->z - mid_z) > max_dz) continue;
                        float e0 = (va->x - vb->x)*(va->x - vb->x) + (va->y - vb->y)*(va->y - vb->y) + (va->z - vb->z)*(va->z - vb->z);
                        float e1 = (vb->x - vc_p->x)*(vb->x - vc_p->x) + (vb->y - vc_p->y)*(vb->y - vc_p->y) + (vb->z - vc_p->z)*(vb->z - vc_p->z);
                        float e2 = (vc_p->x - va->x)*(vc_p->x - va->x) + (vc_p->y - va->y)*(vc_p->y - va->y) + (vc_p->z - va->z)*(vc_p->z - va->z);
                        if (e0 > max_e2 || e1 > max_e2 || e2 > max_e2) continue;
                        keep_tri[t / 3u] = 1u;
                    }
                    compact_indices_with_submeshes(idx, &ic, m->submeshes, m->submesh_count, keep_tri, tri_cnt);
                    free(keep_tri);
                }
            }
        }

        /* Layer 3: Commit compacted index_count & recompute exact tight AABB strictly from active vertices! */
        mh.index_count = ic;
        m->hdr.index_count = ic;
        m->bounds_min[0] = m->bounds_min[1] = m->bounds_min[2] = 1e9f;
        m->bounds_max[0] = m->bounds_max[1] = m->bounds_max[2] = -1e9f;
        for (uint32_t t = 0; t < ic; t++) {
            const FnvPspVertex *vp = &v[idx[t]];
            if (vp->x < m->bounds_min[0]) m->bounds_min[0] = vp->x;
            if (vp->x > m->bounds_max[0]) m->bounds_max[0] = vp->x;
            if (vp->y < m->bounds_min[1]) m->bounds_min[1] = vp->y;
            if (vp->y > m->bounds_max[1]) m->bounds_max[1] = vp->y;
            if (vp->z < m->bounds_min[2]) m->bounds_min[2] = vp->z;
            if (vp->z > m->bounds_max[2]) m->bounds_max[2] = vp->z;
        }
        ex = m->bounds_max[0] - m->bounds_min[0];
        ey = m->bounds_max[1] - m->bounds_min[1];
        ez = m->bounds_max[2] - m->bounds_min[2];
        m->hdr.bounds_center[0] = 0.5f * (m->bounds_min[0] + m->bounds_max[0]);
        m->hdr.bounds_center[1] = m->bounds_min[1];
        m->hdr.bounds_center[2] = 0.5f * (m->bounds_min[2] + m->bounds_max[2]);
        if (ey < 1e-4f) { ey = 1.0f; m->is_sliver = 1; }

        float cx = 0.5f * (m->bounds_min[0] + m->bounds_max[0]);
        float tx_min = 1e9f, tx_max = -1e9f, tz_min = 1e9f, tz_max = -1e9f;
        float chx_min = 1e9f, chx_max = -1e9f, chz_min = 1e9f, chz_max = -1e9f;
        float lx_min = 1e9f, lx_max = -1e9f;
        float wx_min = 1e9f, wx_max = -1e9f;
        double sum_chest_ax = 0.0, sum_leg_ax = 0.0;
        uint32_t left_cnt = 0, right_cnt = 0, upper_cnt = 0, chest_cnt = 0, lower_cnt = 0, active_v_cnt = 0;
        uint32_t chest_l = 0, chest_r = 0;
        uint8_t *seen_v = (uint8_t *)calloc(vc, 1);
        for (uint32_t t = 0; t < ic; t++) {
            uint16_t vi = idx[t];
            if (seen_v && seen_v[vi]) continue;
            if (seen_v) seen_v[vi] = 1;
            active_v_cnt++;
            float ny = (v[vi].y - m->bounds_min[1]) / ey;
            float ax = fabsf(v[vi].x - cx);
            if (v[vi].x < cx - ey * 0.035f) left_cnt++;
            if (v[vi].x > cx + ey * 0.035f) right_cnt++;
            if (ny >= 0.40f && ny <= 0.88f) {
                upper_cnt++;
                if (v[vi].x < tx_min) tx_min = v[vi].x;
                if (v[vi].x > tx_max) tx_max = v[vi].x;
                if (v[vi].z < tz_min) tz_min = v[vi].z;
                if (v[vi].z > tz_max) tz_max = v[vi].z;
            }
            if (ny >= 0.68f && ny <= 0.88f) {
                chest_cnt++;
                sum_chest_ax += (double)ax;
                if (v[vi].x < cx - ey * 0.055f) chest_l++;
                if (v[vi].x > cx + ey * 0.055f) chest_r++;
                if (v[vi].x < chx_min) chx_min = v[vi].x;
                if (v[vi].x > chx_max) chx_max = v[vi].x;
                if (v[vi].z < chz_min) chz_min = v[vi].z;
                if (v[vi].z > chz_max) chz_max = v[vi].z;
            }
            if (ny >= 0.36f && ny <= 0.56f) {
                if (v[vi].x < wx_min) wx_min = v[vi].x;
                if (v[vi].x > wx_max) wx_max = v[vi].x;
            }
            if (ny <= 0.46f) {
                lower_cnt++;
                sum_leg_ax += (double)ax;
                if (v[vi].x < lx_min) lx_min = v[vi].x;
                if (v[vi].x > lx_max) lx_max = v[vi].x;
            }
        }
        free(seen_v);
        float torso_x = (tx_max > tx_min) ? (tx_max - tx_min) : 0.0f;
        float torso_z = (tz_max > tz_min) ? (tz_max - tz_min) : 0.0f;
        float chest_x = (chx_max > chx_min) ? (chx_max - chx_min) : 0.0f;
        float chest_z = (chz_max > chz_min) ? (chz_max - chz_min) : 0.0f;
        float leg_x   = (lx_max > lx_min) ? (lx_max - lx_min) : 0.0f;
        float avg_chest_ax = (chest_cnt > 0u) ? (float)(sum_chest_ax / (double)chest_cnt) : 0.0f;
        float avg_leg_ax   = (lower_cnt > 0u) ? (float)(sum_leg_ax / (double)lower_cnt) : 0.0f;
        float waist_w = (wx_max > wx_min) ? (wx_max - wx_min) : (ey * 0.28f);
        m->torso_width = (waist_w > ey * 0.15f) ? waist_w : (ey * 0.28f);
        /* v0.17.0: Bulletproof mean-width & symmetric-shoulder cone/dress/skirt rejection!
         * Eliminates Ringo & Chomps Lewis tapered cone bodies even when 2 stray verts span chest_x! */
        int bad_garment_path = (str_contains_ci(low, "dress") || str_contains_ci(low, "skirt") ||
                                str_contains_ci(low, "duster") || str_contains_ci(low, "trench") ||
                                str_contains_ci(low, "coat") || str_contains_ci(low, "robe") ||
                                str_contains_ci(low, "apron") || str_contains_ci(low, "cloak") ||
                                str_contains_ci(low, "poncho") || str_contains_ci(low, "_go.") ||
                                str_contains_ci(low, "gnd."));
        if (bad_garment_path || active_v_cnt < 16u || ic < 48u ||
            torso_x < ey * 0.22f || torso_z < ey * 0.085f || leg_x < ey * 0.14f ||
            chest_cnt < active_v_cnt / 9u || chest_x < ey * 0.26f ||
            chest_l < 2u || chest_r < 2u ||
            avg_chest_ax < ey * 0.085f || avg_chest_ax < avg_leg_ax * 0.80f ||
            chest_x < leg_x * 0.80f || chest_z < ey * 0.08f ||
            left_cnt < active_v_cnt / 7u || right_cnt < active_v_cnt / 7u ||
            upper_cnt < active_v_cnt / 6u || lower_cnt < active_v_cnt / 10u) {
            m->is_sliver = 1;
        }
        /* Measure EXACT arm angle from outer arm vertices (v0.14.0):
         * Eliminates false-positive T-pose detection on hanging/A-pose retail FNV jumpsuits
         * (which previously rotated already-hanging arms +77 deg across the waist into wings)! */
        m->arm_drop_rad = 0.0f;
        m->is_tpose = 0;
        if (!m->is_sliver && ((mh.flags & FNVPSP_PMDL_FLAG_REST_POSED) == 0)) {
            float sh_x = ey * 0.175f;
            float sh_y = m->bounds_min[1] + ey * 0.845f;
            double sum_out = 0.0, sum_down = 0.0;
            uint32_t arm_cnt = 0;
            uint8_t *aseen = (uint8_t *)calloc(vc, 1);
            for (uint32_t t = 0; t < ic; t++) {
                uint16_t vi = idx[t];
                if (aseen && aseen[vi]) continue;
                if (aseen) aseen[vi] = 1;
                float adx = fabsf(v[vi].x - cx);
                float ny = (v[vi].y - m->bounds_min[1]) / ey;
                /* Sample distal arm vertices well outside the ribcage (adx > 0.25*ey) */
                if (adx > ey * 0.25f && ny >= 0.45f && ny <= 0.96f) {
                    sum_out  += (double)(adx - sh_x);
                    sum_down += (double)(sh_y - v[vi].y);
                    arm_cnt++;
                }
            }
            free(aseen);
            if (arm_cnt >= 4u) {
                float avg_out  = (float)(sum_out / (double)arm_cnt);
                float avg_down = (float)(sum_down / (double)arm_cnt);
                if (avg_out > ey * 0.12f) {
                    float ang = atan2f(avg_out, avg_down > 1e-3f ? avg_down : 1e-3f);
                    /* Only drop arms if they stick out > 28 deg from vertical (true T-pose or wide A-pose!) */
                    if (ang > 0.48f) {
                        float drop = ang - 0.18f;
                        if (drop > 1.22f) drop = 1.22f;
                        m->arm_drop_rad = drop;
                        m->is_tpose = (drop > 0.55f) ? 1 : 0;
                    }
                }
            }
        }
    }

    /* Ensure every valid humanoid body mesh has smooth 2-bone VFPU skin weights
     * (either real retail NiSkinData weights OR smooth anatomical weights for older .pmdl builds!) */
    if (!m->is_sliver && is_body_mesh) {
        if (!m->skin_weights) {
            assets_generate_anatomical_weights(m);
        }
        /* Pre-bake static de-T-posed resting vertices ONCE on load using exact VFPU 2-bone LBS! */
        if (m->skin_weights && mh.vertex_count <= 4096u) {
            m->rest_verts = (FnvPspVertex *)malloc(mh.vertex_count * sizeof(FnvPspVertex));
            if (m->rest_verts) {
                ActorPose rest_p;
                memset(&rest_p, 0, sizeof(rest_p));
                float bms[FNVPSP_SKIN_BONES][16];
                anim_build_humanoid_bones(m, &rest_p, 1, bms, NULL, NULL);
                anim_vfpu_skin_mesh(v, m->skin_weights, m->rest_verts, mh.vertex_count, bms);
            }
        }
    } else if (!m->is_sliver && mh.index_count >= 3u && mh.index_count <= 4096u) {
        /* PSP Survival Guide + 4096x4096 GE Guard-Band Protection:
         * Pre-expand static .pmdl meshes into a flat non-indexed GU_TRIANGLES stream AND midpoint-subdivide
         * any oversized floor/ceiling/wall triangle (edge > 220 GB units = ~3.14m) up to 2 levels so
         * near-plane-crossing retail room quads NEVER drop out on PSP GE hardware! */
        uint32_t out_cap = mh.index_count;
        const float max_edge2 = 160.0f * 160.0f;
        uint32_t est_extra = 0u;
        for (uint32_t k = 0; k + 2u < mh.index_count; k += 3u) {
            uint16_t ia = idx[k], ib = idx[k + 1u], ic = idx[k + 2u];
            const FnvPspVertex *va = &v[(ia < mh.vertex_count) ? ia : 0u];
            const FnvPspVertex *vb = &v[(ib < mh.vertex_count) ? ib : 0u];
            const FnvPspVertex *vc = &v[(ic < mh.vertex_count) ? ic : 0u];
            float d0 = (va->x - vb->x)*(va->x - vb->x) + (va->y - vb->y)*(va->y - vb->y) + (va->z - vb->z)*(va->z - vb->z);
            float d1 = (vb->x - vc->x)*(vb->x - vc->x) + (vb->y - vc->y)*(vb->y - vc->y) + (vb->z - vc->z)*(vb->z - vc->z);
            float d2 = (vc->x - va->x)*(vc->x - va->x) + (vc->y - va->y)*(vc->y - va->y) + (vc->z - va->z)*(vc->z - va->z);
            float md = (d0 > d1 ? (d0 > d2 ? d0 : d2) : (d1 > d2 ? d1 : d2));
            if (md > max_edge2 * 16.0f)     est_extra += 189u;
            else if (md > max_edge2 * 4.0f) est_extra += 45u;
            else if (md > max_edge2)        est_extra += 9u;
        }
        out_cap += est_extra;
        if (out_cap > 4096u) out_cap = 4096u;
        FnvPspVertex *fv = (FnvPspVertex *)malloc((size_t)out_cap * sizeof(FnvPspVertex));
        if (fv) {
            uint32_t fw = 0u;
            uint8_t nspans = (m->submesh_count > 0u) ? m->submesh_count : 1u;
            for (uint8_t si = 0u; si < nspans; si++) {
                uint32_t s_first = (m->submesh_count > 0u) ? m->submeshes[si].first_idx : 0u;
                uint32_t s_count = (m->submesh_count > 0u) ? m->submeshes[si].idx_count : mh.index_count;
                if (s_first > mh.index_count) s_first = mh.index_count;
                if (s_first + s_count > mh.index_count) s_count = mh.index_count - s_first;
                uint32_t flat_start = fw;
                for (uint32_t k = s_first; k + 2u < s_first + s_count; k += 3u) {
                    uint16_t ia = idx[k], ib = idx[k + 1u], ic = idx[k + 2u];
                    FnvPspVertex a = v[(ia < mh.vertex_count) ? ia : 0u];
                    FnvPspVertex b = v[(ib < mh.vertex_count) ? ib : 0u];
                    FnvPspVertex c = v[(ic < mh.vertex_count) ? ic : 0u];
                    /* Bounded DFS stack (depth <= 3 -> max stack height = 10 entries, ZERO overflow!) */
                    FnvPspVertex st[16][3];
                    int sd[16];
                    int sp = 0;
                    st[sp][0] = a; st[sp][1] = b; st[sp][2] = c; sd[sp] = 0; sp++;
                    uint32_t rem_tris = (s_first + s_count - k - 3u) / 3u;
                    while (sp > 0) {
                        sp--;
                        FnvPspVertex p0 = st[sp][0], p1 = st[sp][1], p2 = st[sp][2];
                        int dep = sd[sp];
                        float d0 = (p0.x - p1.x)*(p0.x - p1.x) + (p0.y - p1.y)*(p0.y - p1.y) + (p0.z - p1.z)*(p0.z - p1.z);
                        float d1 = (p1.x - p2.x)*(p1.x - p2.x) + (p1.y - p2.y)*(p1.y - p2.y) + (p1.z - p2.z)*(p1.z - p2.z);
                        float d2 = (p2.x - p0.x)*(p2.x - p0.x) + (p2.y - p0.y)*(p2.y - p0.y) + (p2.z - p0.z)*(p2.z - p0.z);
                        float md = (d0 > d1 ? (d0 > d2 ? d0 : d2) : (d1 > d2 ? d1 : d2));
                        int can_split = (dep < 3 && md > max_edge2 && sp + 4 <= 16 &&
                                         fw + (uint32_t)(sp + 4) * 3u + rem_tris * 3u <= out_cap);
                        if (can_split) {
                            FnvPspVertex m01 = p0, m12 = p1, m20 = p2;
                            m01.x = 0.5f*(p0.x+p1.x); m01.y = 0.5f*(p0.y+p1.y); m01.z = 0.5f*(p0.z+p1.z);
                            m01.u = 0.5f*(p0.u+p1.u); m01.v = 0.5f*(p0.v+p1.v);
                            m01.nx = (int8_t)(((int)p0.nx + (int)p1.nx) >> 1);
                            m01.ny = (int8_t)(((int)p0.ny + (int)p1.ny) >> 1);
                            m01.nz = (int8_t)(((int)p0.nz + (int)p1.nz) >> 1);
                            m12.x = 0.5f*(p1.x+p2.x); m12.y = 0.5f*(p1.y+p2.y); m12.z = 0.5f*(p1.z+p2.z);
                            m12.u = 0.5f*(p1.u+p2.u); m12.v = 0.5f*(p1.v+p2.v);
                            m12.nx = (int8_t)(((int)p1.nx + (int)p2.nx) >> 1);
                            m12.ny = (int8_t)(((int)p1.ny + (int)p2.ny) >> 1);
                            m12.nz = (int8_t)(((int)p1.nz + (int)p2.nz) >> 1);
                            m20.x = 0.5f*(p2.x+p0.x); m20.y = 0.5f*(p2.y+p0.y); m20.z = 0.5f*(p2.z+p0.z);
                            m20.u = 0.5f*(p2.u+p0.u); m20.v = 0.5f*(p2.v+p0.v);
                            m20.nx = (int8_t)(((int)p2.nx + (int)p0.nx) >> 1);
                            m20.ny = (int8_t)(((int)p2.ny + (int)p0.ny) >> 1);
                            m20.nz = (int8_t)(((int)p2.nz + (int)p0.nz) >> 1);
                            st[sp][0] = p0;  st[sp][1] = m01; st[sp][2] = m20; sd[sp++] = dep + 1;
                            st[sp][0] = m01; st[sp][1] = p1;  st[sp][2] = m12; sd[sp++] = dep + 1;
                            st[sp][0] = m20; st[sp][1] = m12; st[sp][2] = p2;  sd[sp++] = dep + 1;
                            st[sp][0] = m01; st[sp][1] = m12; st[sp][2] = m20; sd[sp++] = dep + 1;
                        } else if (fw + 3u <= out_cap) {
                            fv[fw++] = p0;
                            fv[fw++] = p1;
                            fv[fw++] = p2;
                        }
                    }
                }
                if (m->submesh_count > 0u) {
                    m->submesh_flat_first[si] = flat_start;
                    m->submesh_flat_count[si] = fw - flat_start;
                }
            }
            if (fw >= 3u) {
#ifdef TARGET_PSP
                size_t fb = (size_t)fw * sizeof(FnvPspVertex);
                sceKernelDcacheWritebackRange(fv, (int)((fb + 63u) & ~63u));
#endif
                m->flat_verts = fv;
                m->flat_vert_count = fw;
            } else {
                free(fv);
            }
        }
    }

    /* v0.23.0: Pack 16-byte aligned PSP GE 8-bone hardware skinning vertices ONCE on load! */
    if (m->skin_weights && mh.vertex_count > 0u && mh.vertex_count <= 4096u) {
        size_t hwb = (size_t)mh.vertex_count * sizeof(FnvPspHwSkinVertex);
#ifdef TARGET_PSP
        FnvPspHwSkinVertex *hwv = (FnvPspHwSkinVertex *)memalign(16, (hwb + 15u) & ~15u);
#else
        FnvPspHwSkinVertex *hwv = (FnvPspHwSkinVertex *)malloc(hwb);
#endif
        if (hwv) {
            anim_pack_ge_skin_verts(v, m->skin_weights, hwv, mh.vertex_count);
#ifdef TARGET_PSP
            sceKernelDcacheWritebackRange(hwv, (int)((hwb + 63u) & ~63u));
#endif
            m->hw_skin_verts = hwv;
        }
    }

    if (mh.texture_name[0]) {
        m->tex_slot = upload_ptex_rel(s, mh.texture_name, mh.texture_name);
    }
    if (m->tex_slot < 0) {
        if ((mh.flags & FNVPSP_PMDL_FLAG_CHARACTER) && s->char_tex_slot >= 0) {
            m->tex_slot = s->char_tex_slot;
        } else if (s->world_tex_slot >= 0) {
            m->tex_slot = s->world_tex_slot;
        }
    }
    /* Upload per-submesh textures for multi-material retail buildings & interiors! */
    for (uint8_t si = 0; si < m->submesh_count; si++) {
        if (m->submeshes[si].texture_name[0]) {
            m->submesh_tex[si] = upload_ptex_rel(s, m->submeshes[si].texture_name, m->submeshes[si].texture_name);
        }
        if (m->submesh_tex[si] < 0) m->submesh_tex[si] = m->tex_slot;
    }

    s->manifest.has_custom_pmdl = 1;
    s->manifest.custom_pmdl_verts += mh.vertex_count;
    s->manifest.custom_pmdl_tris += mh.index_count / 3;
    if (mh.flags & FNVPSP_PMDL_FLAG_CHARACTER) {
        s->manifest.char_models_loaded++;
    } else {
        s->manifest.world_models_loaded++;
    }
    return slot;
}

/*
 * Generate smooth, tear-free 2-bone anatomical skin weights for humanoid .pmdl meshes
 * that predate v0.13.5 NiSkinData weight export (eliminates groin split & pinched chest!).
 */
void assets_generate_anatomical_weights(LoadedModel *m) {
    if (!m || !m->verts || m->hdr.vertex_count == 0) return;
    uint32_t vc = m->hdr.vertex_count;
    FnvPspSkinWeight *sw = (FnvPspSkinWeight *)malloc(vc * sizeof(FnvPspSkinWeight));
    if (!sw) return;

    float min_y  = m->bounds_min[1];
    float span_y = m->bounds_max[1] - min_y;
    if (span_y < 1e-4f) span_y = 1.0f;
    float cx     = 0.5f * (m->bounds_min[0] + m->bounds_max[0]);
    float half_x = 0.5f * (m->bounds_max[0] - m->bounds_min[0]);
    if (half_x < 1e-4f) half_x = 0.25f * span_y;

    float sh_x = span_y * 0.175f;
    int outstretched = (m->arm_drop_rad > 0.45f) ? 1 : 0;
    if (outstretched) {
        float alt = half_x * 0.29f;
        if (alt > sh_x) sh_x = alt;
        if (sh_x > half_x * 0.36f) sh_x = half_x * 0.36f;
    }
    float sh_blend  = outstretched ? (half_x * 0.11f) : (span_y * 0.06f);
    float elb_x     = sh_x + (half_x - sh_x) * 0.42f;
    float groin_pad = span_y * 0.060f;

    for (uint32_t i = 0; i < vc; i++) {
        float ny = (m->verts[i].y - min_y) / span_y;
        float dx = m->verts[i].x - cx;
        float adx = fabsf(dx);
        uint8_t b0 = 1, b1 = 1, w0 = 255, w1 = 0;

        if (ny < 0.45f) {
            /* Legs: smooth pelvis blend across midline (adx < groin_pad) -> ZERO crotch seam ripping! */
            float wy = (0.45f - ny) / 0.10f;
            if (wy > 1.0f) wy = 1.0f;
            float wx = (groin_pad > 1e-4f) ? (adx / groin_pad) : 1.0f;
            if (wx > 1.0f) wx = 1.0f;
            float w_leg = wy * wx;
            uint8_t leg_b = (dx < 0.0f) ? 2u : 3u;
            int il = (int)lrintf(w_leg * 255.0f);
            if (il < 0) il = 0;
            if (il > 255) il = 255;
            b0 = leg_b; b1 = 0u; w0 = (uint8_t)il; w1 = (uint8_t)(255 - il);
        } else if (outstretched && ny > 0.65f && adx > sh_x) {
            /* Genuine outstretched arms (T-pose / wide A-pose): clean shoulder ramp -> upper arm -> forearm/wrist */
            int is_l = (dx < 0.0f);
            uint8_t u_b = is_l ? 4u : 5u;
            uint8_t f_b = is_l ? 6u : 7u;
            if (adx < sh_x + sh_blend) {
                float wa = (sh_blend > 1e-4f) ? ((adx - sh_x) / sh_blend) : 1.0f;
                int ia = (int)lrintf(wa * 255.0f);
                if (ia < 0) ia = 0;
                if (ia > 255) ia = 255;
                b0 = u_b; b1 = 1u; w0 = (uint8_t)ia; w1 = (uint8_t)(255 - ia);
            } else if (adx < elb_x) {
                b0 = u_b; b1 = u_b; w0 = 255; w1 = 0;
            } else {
                float wf = (adx - elb_x) / (fmaxf(half_x - elb_x, 1e-4f) * 0.25f);
                if (wf > 1.0f) wf = 1.0f;
                int ifa = (int)lrintf(wf * 255.0f);
                if (ifa < 0) ifa = 0;
                if (ifa > 255) ifa = 255;
                b0 = f_b; b1 = u_b; w0 = (uint8_t)ifa; w1 = (uint8_t)(255 - ifa);
            }
        } else if (!outstretched && ny > 0.48f && adx > sh_x) {
            int is_l = (dx < 0.0f);
            uint8_t u_b = is_l ? 4u : 5u;
            uint8_t f_b = is_l ? 6u : 7u;
            if (ny < 0.67f) { b0 = f_b; b1 = u_b; w0 = 220; w1 = 35; }
            else            { b0 = u_b; b1 = 1u;  w0 = 210; w1 = 45; }
        } else if (ny < 0.56f) {
            b0 = 0u; b1 = 1u; w0 = 160; w1 = 95;
        }
        sw[i].b0 = b0; sw[i].b1 = b1; sw[i].w0 = w0; sw[i].w1 = w1;
    }

    free(m->skin_weights);
    m->skin_weights = sw;
}

static void cat_push_str(char arr[][96], int *count, int max_count, const char *val, int prioritize) {
    if (!val || !*val) return;
    for (int i = 0; i < *count; i++) {
        if (strcasecmp(arr[i], val) == 0) return;
    }
    if (*count < max_count) {
        if (prioritize && *count > 0) {
            for (int i = *count; i > 0; i--) {
                memcpy(arr[i], arr[i - 1], 96);
            }
            snprintf(arr[0], 96, "%.95s", val);
            (*count)++;
        } else {
            snprintf(arr[(*count)++], 96, "%.95s", val);
        }
    } else if (prioritize) {
        for (int i = max_count - 1; i > 0; i--) {
            memcpy(arr[i], arr[i - 1], 96);
        }
        snprintf(arr[0], 96, "%.95s", val);
    }
}

void assets_load_catalogs(EngineState *s) {
    if (!s || !s->data_dir[0]) return;
    memset(&s->catalog, 0, sizeof(s->catalog));

    char path[512];
    snprintf(path, sizeof(path), "%s/model_catalog.txt", s->data_dir);
    FILE *fm = fopen(path, "r");
    if (fm) {
        char line[256];
        while (fgets(line, sizeof(line), fm)) {
            size_t len = strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
            char *sp = strchr(line, ' ');
            if (!sp || !sp[1]) continue;
            *sp = '\0';
            const char *tag = line;
            const char *rel = sp + 1;
            if (strcmp(tag, "HEAD") == 0) {
                int prio = str_contains_ci(rel, "headhuman");
                cat_push_str(s->catalog.head_models, &s->catalog.head_count, 8, rel, prio);
                continue;
            }
            /* Skip degenerate/non-playable fragments like 1stperson, ground folded clothes, gloves, boots, hats */
            if (str_contains_ci(rel, "1stperson") || str_contains_ci(rel, "skeleton") ||
                str_contains_ci(rel, "_lod") || str_contains_ci(rel, "hair") ||
                str_contains_ci(rel, "eye.") || str_contains_ci(rel, "eyelash") ||
                str_contains_ci(rel, "gibs") || str_contains_ci(rel, "gore") ||
                str_contains_ci(rel, "_go.") || str_contains_ci(rel, "gnd.") ||
                str_contains_ci(rel, "glove") || str_contains_ci(rel, "hand") ||
                str_contains_ci(rel, "boot") || str_contains_ci(rel, "shoe") ||
                str_contains_ci(rel, "hat") || str_contains_ci(rel, "helmet") ||
                str_contains_ci(rel, "glasses") || str_contains_ci(rel, "pipboy") ||
                str_contains_ci(rel, "collar")) {
                continue;
            }
            if (strcmp(tag, "CHAR") == 0) {
                if (str_contains_ci(rel, "dress") || str_contains_ci(rel, "gown") ||
                    str_contains_ci(rel, "robe") || str_contains_ci(rel, "skirt") ||
                    str_contains_ci(rel, "cape") || str_contains_ci(rel, "apron") ||
                    str_contains_ci(rel, "cloak")) continue;
                int prio = str_contains_ci(rel, "vault21") || str_contains_ci(rel, "vaultsuit") ||
                           str_contains_ci(rel, "courier") || str_contains_ci(rel, "outfitm") ||
                           str_contains_ci(rel, "ncr") || str_contains_ci(rel, "ranger") ||
                           str_contains_ci(rel, "raider") || str_contains_ci(rel, "benny") ||
                           str_contains_ci(rel, "powder") || str_contains_ci(rel, "doctor");
                cat_push_str(s->catalog.char_models, &s->catalog.char_count, MAX_CAT_MODELS, rel, prio);
            } else if (strcmp(tag, "CREA") == 0) {
                int prio = str_contains_ci(rel, "securitron") || str_contains_ci(rel, "eyebot") ||
                           str_contains_ci(rel, "cyberdog") || str_contains_ci(rel, "gecko") ||
                           str_contains_ci(rel, "robot") || str_contains_ci(rel, "nightkin") ||
                           str_contains_ci(rel, "scorp");
                cat_push_str(s->catalog.crea_models, &s->catalog.crea_count, MAX_CAT_MODELS, rel, prio);
            } else if (strcmp(tag, "ARCH") == 0) {
                if (str_contains_ci(rel, "vault") || str_contains_ci(rel, "dungeon") ||
                    str_contains_ci(rel, "cave") || str_contains_ci(rel, "metro") ||
                    str_contains_ci(rel, "sewer") || str_contains_ci(rel, "interior")) continue;
                int prio = str_contains_ci(rel, "goodsprings") || str_contains_ci(rel, "saloon") ||
                           str_contains_ci(rel, "house") || str_contains_ci(rel, "motel") ||
                           str_contains_ci(rel, "shack") || str_contains_ci(rel, "ranch") ||
                           str_contains_ci(rel, "store") || str_contains_ci(rel, "cabin");
                cat_push_str(s->catalog.arch_models, &s->catalog.arch_count, MAX_CAT_MODELS, rel, prio);
            } else if (strcmp(tag, "WEAP") == 0) {
                if (str_contains_ci(rel, "ammo") || str_contains_ci(rel, "clip") ||
                    str_contains_ci(rel, "mag") || str_contains_ci(rel, "case") ||
                    str_contains_ci(rel, "box") || str_contains_ci(rel, "casing") ||
                    str_contains_ci(rel, "shell") || str_contains_ci(rel, "projectile") ||
                    str_contains_ci(rel, "missile") || str_contains_ci(rel, "mine") ||
                    str_contains_ci(rel, "bomb") || str_contains_ci(rel, "scope") ||
                    str_contains_ci(rel, "silencer") || str_contains_ci(rel, "mod") ||
                    str_contains_ci(rel, "crate") || str_contains_ci(rel, "rack")) continue;
                int prio = str_contains_ci(rel, "9mm") || str_contains_ci(rel, "varmint") ||
                           str_contains_ci(rel, "caravan") || str_contains_ci(rel, "shotgun") ||
                           str_contains_ci(rel, "laser") || str_contains_ci(rel, "sniper") ||
                           str_contains_ci(rel, "service") || str_contains_ci(rel, "machete") ||
                           str_contains_ci(rel, "powerfist");
                cat_push_str(s->catalog.weap_models, &s->catalog.weap_count, 16, rel, prio);
            } else if (strcmp(tag, "FLORA") == 0) {
                if (str_contains_ci(rel, "yucca") || str_contains_ci(rel, "joshua") ||
                    str_contains_ci(rel, "agave") || str_contains_ci(rel, "bush") ||
                    str_contains_ci(rel, "shrub") || str_contains_ci(rel, "fern") ||
                    str_contains_ci(rel, "grass") || str_contains_ci(rel, "leaf") ||
                    str_contains_ci(rel, "plant") || str_contains_ci(rel, "vine") ||
                    str_contains_ci(rel, "tree") || str_contains_ci(rel, "flower") ||
                    str_contains_ci(rel, "weed")) continue;
                int prio = str_contains_ci(rel, "saguaro") || str_contains_ci(rel, "cactus");
                cat_push_str(s->catalog.flora_models, &s->catalog.flora_count, 16, rel, prio);
            } else if (strcmp(tag, "FURN") == 0) {
                int prio = str_contains_ci(rel, "desk") || str_contains_ci(rel, "bed") ||
                           str_contains_ci(rel, "vigor") || str_contains_ci(rel, "slot") ||
                           str_contains_ci(rel, "blackjack") || str_contains_ci(rel, "shelf") ||
                           str_contains_ci(rel, "table") || str_contains_ci(rel, "bar");
                cat_push_str(s->catalog.furn_models, &s->catalog.furn_count, 16, rel, prio);
            } else if (strcmp(tag, "ROCK") == 0) {
                int prio = str_contains_ci(rel, "rock") || str_contains_ci(rel, "boulder") ||
                           str_contains_ci(rel, "cliff");
                cat_push_str(s->catalog.rock_models, &s->catalog.rock_count, MAX_CAT_MODELS, rel, prio);
            } else if (strcmp(tag, "PROP") == 0) {
                int prio = str_contains_ci(rel, "crate") || str_contains_ci(rel, "box") ||
                           str_contains_ci(rel, "barrel") || str_contains_ci(rel, "sign") ||
                           str_contains_ci(rel, "locker");
                cat_push_str(s->catalog.prop_models, &s->catalog.prop_count, MAX_CAT_MODELS, rel, prio);
            }
        }
        fclose(fm);
    }

    snprintf(path, sizeof(path), "%s/tex_catalog.txt", s->data_dir);
    FILE *ft = fopen(path, "r");
    if (ft) {
        char line[256];
        while (fgets(line, sizeof(line), ft)) {
            size_t len = strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
            char *sp = strchr(line, ' ');
            if (!sp || !sp[1]) continue;
            *sp = '\0';
            const char *tag = line;
            const char *rel = sp + 1;
            if (strcmp(tag, "GROUND") == 0) {
                if (str_contains_ci(rel, "rock") || str_contains_ci(rel, "asphalt") ||
                    str_contains_ci(rel, "ash") || str_contains_ci(rel, "charred") ||
                    str_contains_ci(rel, "cave") || str_contains_ci(rel, "burnt") ||
                    str_contains_ci(rel, "mud") || str_contains_ci(rel, "gravel") ||
                    str_contains_ci(rel, "slate")) continue;
                int prio = str_contains_ci(rel, "mojave_sand") || str_contains_ci(rel, "nv_sand") ||
                           str_contains_ci(rel, "sand") || str_contains_ci(rel, "nv_dirt");
                cat_push_str(s->catalog.tex_ground, &s->catalog.tex_ground_count, MAX_CAT_TEX, rel, prio);
            } else if (strcmp(tag, "WOOD") == 0 || strcmp(tag, "ARCH") == 0) {
                if (tex_is_non_western_surface(rel)) continue;
                int prio = str_contains_ci(rel, "saloon") || str_contains_ci(rel, "siding") ||
                           str_contains_ci(rel, "shack") || str_contains_ci(rel, "plank");
                cat_push_str(s->catalog.tex_arch, &s->catalog.tex_arch_count, MAX_CAT_TEX, rel, prio);
            } else if (strcmp(tag, "PLASTER") == 0) {
                if (tex_is_non_western_surface(rel)) continue;
                cat_push_str(s->catalog.tex_plaster, &s->catalog.tex_plaster_count, 16, rel, str_contains_ci(rel, "plaster") || str_contains_ci(rel, "stucco") || str_contains_ci(rel, "adobe"));
            } else if (strcmp(tag, "FLOOR") == 0) {
                if (tex_is_non_western_surface(rel)) continue;
                cat_push_str(s->catalog.tex_floor, &s->catalog.tex_floor_count, 16, rel, str_contains_ci(rel, "wood") || str_contains_ci(rel, "plank") || str_contains_ci(rel, "hardwood"));
            } else if (strcmp(tag, "ROCK") == 0) {
                if (tex_is_non_western_surface(rel)) continue;
                cat_push_str(s->catalog.tex_rock, &s->catalog.tex_rock_count, 16, rel, str_contains_ci(rel, "canyon") || str_contains_ci(rel, "sandstone") || str_contains_ci(rel, "rock"));
            } else if (strcmp(tag, "METAL") == 0) {
                if (tex_is_non_western_surface(rel)) continue;
                cat_push_str(s->catalog.tex_metal, &s->catalog.tex_metal_count, 16, rel, str_contains_ci(rel, "roof") || str_contains_ci(rel, "corrugated") || str_contains_ci(rel, "tin"));
            } else if (strcmp(tag, "CHAR") == 0) {
                int prio = str_contains_ci(rel, "vault") || str_contains_ci(rel, "outfit") ||
                           str_contains_ci(rel, "armor") || str_contains_ci(rel, "leather") ||
                           str_contains_ci(rel, "securitron");
                cat_push_str(s->catalog.tex_char, &s->catalog.tex_char_count, MAX_CAT_TEX, rel, prio);
            }
        }
        fclose(ft);
    }

    /* Pre-bind color-verified retail world, interior, rock, roof, ground & character textures into VRAM! */
    if (s->world_tex_slot < 0) {
        s->world_tex_slot = upload_ptex_rel_checked(s, "textures/architecture/saloon_wood.ptex", "saloon_wood", 2);
        for (int i = 0; s->world_tex_slot < 0 && i < s->catalog.tex_arch_count; i++) {
            s->world_tex_slot = upload_ptex_rel_checked(s, s->catalog.tex_arch[i], "retail_wood", 2);
        }
    }
    if (s->plaster_tex_slot < 0) {
        for (int i = 0; s->plaster_tex_slot < 0 && i < s->catalog.tex_plaster_count; i++) {
            s->plaster_tex_slot = upload_ptex_rel_checked(s, s->catalog.tex_plaster[i], "retail_plaster", 4);
        }
    }
    if (s->floor_tex_slot < 0) {
        for (int i = 0; s->floor_tex_slot < 0 && i < s->catalog.tex_floor_count; i++) {
            s->floor_tex_slot = upload_ptex_rel_checked(s, s->catalog.tex_floor[i], "retail_floor", 5);
        }
    }
    if (s->rock_tex_slot < 0) {
        for (int i = 0; s->rock_tex_slot < 0 && i < s->catalog.tex_rock_count; i++) {
            s->rock_tex_slot = upload_ptex_rel_checked(s, s->catalog.tex_rock[i], "retail_rock", 3);
        }
    }
    if (s->roof_tex_slot < 0) {
        for (int i = 0; s->roof_tex_slot < 0 && i < s->catalog.tex_metal_count; i++) {
            s->roof_tex_slot = upload_ptex_rel_checked(s, s->catalog.tex_metal[i], "retail_roof", 6);
        }
    }
    if (s->char_tex_slot < 0) {
        for (int i = 0; s->char_tex_slot < 0 && i < s->catalog.tex_char_count; i++) {
            s->char_tex_slot = upload_ptex_rel(s, s->catalog.tex_char[i], "retail_char");
        }
    }
    if (s->ground_tex_slot < 0 && !s->manifest.has_ground_ptex) {
        const char *gpath = "textures/landscape/mojave_sand.ptex";
        char gp[512];
        snprintf(gp, sizeof(gp), "%s/%s", s->data_dir, gpath);
        int loaded_g = 0;
        if (assets_load_ptex_file(gp, &s->ground_tex_hdr, &s->ground_tex_data) == 0) {
            int ar = 0, ag = 0, ab = 0;
            ptex_measure_avg_rgb(&s->ground_tex_hdr, s->ground_tex_data, &ar, &ag, &ab);
            if (ar >= 118 && ag >= 96 && ar >= ab + 10) loaded_g = 1;
            else { free(s->ground_tex_data); s->ground_tex_data = NULL; }
        }
        for (int i = 0; !loaded_g && i < s->catalog.tex_ground_count; i++) {
            snprintf(gp, sizeof(gp), "%s/%s", s->data_dir, s->catalog.tex_ground[i]);
            if (assets_load_ptex_file(gp, &s->ground_tex_hdr, &s->ground_tex_data) == 0) {
                int ar = 0, ag = 0, ab = 0;
                ptex_measure_avg_rgb(&s->ground_tex_hdr, s->ground_tex_data, &ar, &ag, &ab);
                if (ar >= 118 && ag >= 96 && ar >= ab + 10) {
                    loaded_g = 1;
                } else {
                    free(s->ground_tex_data);
                    s->ground_tex_data = NULL;
                }
            }
        }
        if (loaded_g) {
            s->manifest.has_ground_ptex = 1;
            if (s->ground_tex_hdr.format == FNVPSP_PSM_T8 || (s->ground_tex_hdr.flags & FNVPSP_PTEX_FLAG_HAS_CLUT)) {
                s->manifest.tex_clut8_count++;
            }
            if (s->ground_tex_hdr.mip_levels > 1 || (s->ground_tex_hdr.flags & FNVPSP_PTEX_FLAG_MIPMAPPED)) {
                s->manifest.tex_mipmapped_count++;
            }
#ifdef TARGET_PSP
            s->ground_tex_slot = engine_gfx_upload_ptex_lru("mojave_ground", &s->ground_tex_hdr, s->ground_tex_data);
            if (s->ground_tex_slot >= 0) {
                s->manifest.vram_tex_used_bytes += s->ground_tex_hdr.data_size;
                engine_gfx_pin_tex_slot(s->ground_tex_slot);
            }
#else
            s->ground_tex_slot = 0;
#endif
        }
    }

    /* Guarantee EVERY interior & exterior surface slot has a crisp swizzled VRAM texture! */
#ifdef TARGET_PSP
    engine_gfx_ensure_surface_textures(s);
#endif
}

void assets_apply_cell_atmosphere(EngineState *s, const char *world_name, const char *cell_name) {
    if (s->in_interior) {
        if (s->current_interior == INT_THE_TOPS) {
            s->sky_abgr    = 0xFF38281Eu;
            s->fog_abgr    = 0xFF38281Eu;
            s->ground_abgr = 0xFF3A4424u;
        } else if (s->current_interior == INT_VIKKI_VANCE) {
            s->sky_abgr    = 0xFF1F1C36u;
            s->fog_abgr    = 0xFF1F1C36u;
            s->ground_abgr = 0xFF282E4Cu;
        } else if (s->current_interior == INT_LUCKY_38) {
            s->sky_abgr    = 0xFF1A2822u;
            s->fog_abgr    = 0xFF1A2822u;
            s->ground_abgr = 0xFF22362Eu;
        } else if (s->current_interior == INT_DOC_MITCHELL) {
            s->sky_abgr    = 0xFF28343Eu;
            s->fog_abgr    = 0xFF28343Eu;
            s->ground_abgr = 0xFF3A4C5Cu;
        } else {
            s->sky_abgr    = 0xFF182234u;
            s->fog_abgr    = 0xFF182234u;
            s->ground_abgr = 0xFF283A52u;
        }
        return;
    }

    s->sky_abgr    = 0xFF6B9EC8u;
    s->fog_abgr    = 0xFF6B9EC8u;
    s->ground_abgr = 0xFF4F82B0u;

    if (s->current_zone == ZONE_STRIP || (cell_name && strstr(cell_name, "Strip"))) {
        s->sky_abgr    = 0xFF3A1B2Au;
        s->fog_abgr    = 0xFF361D30u;
        s->ground_abgr = 0xFF38363Cu;
    } else if (s->current_zone == ZONE_PRIMM || (cell_name && strstr(cell_name, "Primm"))) {
        s->sky_abgr    = 0xFF5D92C4u;
        s->fog_abgr    = 0xFF588ABAu;
        s->ground_abgr = 0xFF4B759Cu;
    } else if (s->current_zone == ZONE_NOVAC || (cell_name && strstr(cell_name, "Novac"))) {
        s->sky_abgr    = 0xFF75A8CEu;
        s->fog_abgr    = 0xFF6B9AC0u;
        s->ground_abgr = 0xFF5684A8u;
    } else if (s->current_zone == ZONE_BOULDER_CITY || (cell_name && strstr(cell_name, "Boulder"))) {
        s->sky_abgr    = 0xFF58758Eu;
        s->fog_abgr    = 0xFF4F6A82u;
        s->ground_abgr = 0xFF485A6Au;
    } else if (s->current_zone == ZONE_SIERRA_MADRE || (world_name && strstr(world_name, "Sierra")) || (cell_name && strstr(cell_name, "Villa"))) {
        s->sky_abgr    = 0xFF282068u;
        s->fog_abgr    = 0xFF282068u;
        s->ground_abgr = 0xFF323244u;
    } else if (s->current_zone == ZONE_ZION || (world_name && strstr(world_name, "Zion")) || (cell_name && strstr(cell_name, "Sorrows"))) {
        s->sky_abgr    = 0xFFD49E5Au;
        s->fog_abgr    = 0xFFC29C6Cu;
        s->ground_abgr = 0xFF4B70A2u;
    } else if (s->current_zone == ZONE_BIG_MT || (world_name && strstr(world_name, "Big MT")) || (cell_name && strstr(cell_name, "Think Tank"))) {
        s->sky_abgr    = 0xFF5A2A1Au;
        s->fog_abgr    = 0xFF4A251Au;
        s->ground_abgr = 0xFF4A4A52u;
    } else if (s->current_zone == ZONE_DIVIDE || (world_name && strstr(world_name, "Divide")) || (cell_name && strstr(cell_name, "Hopeville"))) {
        s->sky_abgr    = 0xFF303846u;
        s->fog_abgr    = 0xFF2D3644u;
        s->ground_abgr = 0xFF3C4048u;
    }
}

void assets_populate_travel_defaults(EngineState *s) {
    if (s->travel_cell_count > 0) return;
    static const char *const kNames[FNV_RS_MOJAVE_HUB_COUNT] = {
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
    for (uint32_t i = 0; i < FNV_RS_MOJAVE_HUB_COUNT && s->travel_cell_count < MAX_FAST_CELLS; i++) {
        RsHubMeta hm;
        if (fnv_rs_get_hub_meta(i, &hm) != 0) continue;
        FastTravelCell *tc = &s->travel_cells[s->travel_cell_count++];
        memset(tc, 0, sizeof(*tc));
        tc->form_id = 0x00010000u + i;
        snprintf(tc->name, sizeof(tc->name), "%s", kNames[i]);
        snprintf(tc->world_name, sizeof(tc->world_name), "Mojave Wasteland");
        tc->grid_x = (int16_t)(hm.ax / 32.0f);
        tc->grid_y = (int16_t)(-hm.az / 32.0f);
        tc->zone_id = hm.zone_id;
        tc->map_x = hm.map_x;
        tc->map_y = hm.map_y;
        tc->on_mojave = 1;
    }
    struct { const char *cell; const char *world; ZoneId zone; uint8_t mx, my; } dlcs[4] = {
        { "Villa Piazza",   "Sierra Madre", ZONE_SIERRA_MADRE, 12, 18 },
        { "Sorrows Camp",   "Zion Canyon",  ZONE_ZION,         88, 14 },
        { "The Think Tank", "Big MT",       ZONE_BIG_MT,       14, 90 },
        { "Hopeville Silo", "The Divide",   ZONE_DIVIDE,       10, 44 },
    };
    for (int i = 0; i < 4 && s->travel_cell_count < MAX_FAST_CELLS; i++) {
        FastTravelCell *tc = &s->travel_cells[s->travel_cell_count++];
        memset(tc, 0, sizeof(*tc));
        tc->form_id = 0x00020000u + (uint32_t)i;
        snprintf(tc->name, sizeof(tc->name), "%s", dlcs[i].cell);
        snprintf(tc->world_name, sizeof(tc->world_name), "%s", dlcs[i].world);
        tc->zone_id = (uint8_t)dlcs[i].zone;
        tc->map_x = dlcs[i].mx;
        tc->map_y = dlcs[i].my;
        tc->on_mojave = 0;
    }
}

/*
 * Stream up to 48 placed objects/doors/NPCs for cell_form_id directly from sorted
 * cell_refs.pref (using O(log N) binary search on disk so ALL 200,000+ retail refs
 * work, not just the first 512!) and bind real .pmdl meshes around the hub anchor.
 */
int assets_populate_cell_from_pref(EngineState *s, uint32_t cell_form_id) {
    FnvPspCellRef local_refs[48];
    int match_n = 0;

    /* 1. Try O(log N) lookup via v2 FnvPspCellSpan directory in cell_refs.pref */
    FnvPspCellSpan span;
    if (cell_form_id != 0 && assets_find_cell_span_disk(s, cell_form_id, &span) == 0) {
        match_n = assets_read_cell_span_refs(s, &span, local_refs, 48);
    }

    /* 2. Fallback to RAM cell_refs[] if disk search found none (e.g., cell_form_id == 0) */
    if (match_n == 0 && s->cell_ref_count > 0) {
        for (int i = 0; i < s->cell_ref_count && match_n < 48; i++) {
            if (cell_form_id != 0 && s->cell_refs[i].cell_form_id != cell_form_id) continue;
            local_refs[match_n++] = s->cell_refs[i];
        }
    }
    if (match_n == 0) return 0;

    float anchor_x = 0.0f, anchor_z = 0.0f;
    if (!s->in_interior && world_is_mojave_zone(s->current_zone)) {
        world_mojave_zone_anchor(s->current_zone, &anchor_x, &anchor_z);
    }

    float cx = 0.0f, cy = 0.0f;
    float max_abs = 0.0f;
    for (int i = 0; i < match_n; i++) {
        /* v0.16.0 Cross-port fix (from Vita FNV gxm_renderer.cpp):
         * Gamebryo REFR.DATA is Z-up (X=east, Y=north, Z=up)! Horizontal plane is (pos[0], pos[1]) -> PSP (x, -z)! */
        cx += local_refs[i].pos[0];
        cy += local_refs[i].pos[1];
        float ax = fabsf(local_refs[i].pos[0]), ay = fabsf(local_refs[i].pos[1]);
        if (ax > max_abs) max_abs = ax;
        if (ay > max_abs) max_abs = ay;
    }
    float unit_scale = (max_abs > 120.0f) ? (1.0f / 64.0f) : 1.0f;
    float ox = (max_abs > 120.0f) ? (cx / (float)match_n) : 0.0f;
    float oy = (max_abs > 120.0f) ? (cy / (float)match_n) : 0.0f;

    int bound = 0;
    int extra_statics = 0;
    for (int i = 0; i < match_n; i++) {
        const FnvPspCellRef *cr = &local_refs[i];
        float lx =  (cr->pos[0] - ox) * unit_scale;
        float lz = -(cr->pos[1] - oy) * unit_scale;
        if (lx < -28.0f) lx = -28.0f;
        if (lx >  28.0f) lx =  28.0f;
        if (lz < -28.0f) lz = -28.0f;
        if (lz >  24.0f) lz =  24.0f;
        float px = anchor_x + lx;
        float pz = anchor_z + lz;
        float py = world_terrain_height(s, px, pz);

        AssetMapEntryRam am;
        int has_am = (assets_lookup_form_disk(s, cr->base_form_id, &am) == 0);
        const char *am_name = (has_am && am.name[0]) ? am.name : "";
        const char *am_mdl  = (has_am && am.model_path[0]) ? am.model_path : "";

        if (cr->kind == FNVPSP_REF_KIND_STATIC) {
            int mslot = am_mdl[0] ? assets_load_pmdl_cached(s, am_mdl) : -1;
            if (mslot >= 0 && !s->models[mslot].is_sliver && extra_statics < 6 && s->prop_count < MAX_PROPS) {
                /* Keep central street clear: push retail detail statics smoothly to perimeter if near center */
                float d2 = lx * lx + lz * lz;
                if (d2 < 196.0f) {
                    float ang = (float)(extra_statics + 1) * 1.45f;
                    px = anchor_x + cosf(ang) * 20.0f;
                    pz = anchor_z + sinf(ang) * 20.0f;
                    py = world_terrain_height(s, px, pz);
                }
                WorldProp *p = &s->props[s->prop_count++];
                memset(p, 0, sizeof(*p));
                p->pos.x = px; p->pos.y = py; p->pos.z = pz;
                float sc = (cr->scale > 0.35f && cr->scale < 2.2f) ? cr->scale : 1.0f;
                p->scale.x = 2.6f * sc; p->scale.y = 2.4f * sc; p->scale.z = 2.6f * sc;
                /* Gamebryo intrinsic ZXY Euler yaw is -rot[2] in CCW Y-up space! */
                p->yaw = -cr->rot[2];
                p->color = 0xFF6A7D92u;
                p->kind = 2;
                p->model_idx = mslot;
                p->txst_tex_slot = -1;
                p->raw_scale = sc;
                if (am_name[0]) snprintf(p->label, sizeof(p->label), "%.31s", am_name);
                extra_statics++;
                bound++;
            }
        } else if (cr->kind == FNVPSP_REF_KIND_DOOR) {
            /* Bind XTEL teleport metadata ONLY to existing flush building doors (never floating orphan doors!) */
            for (int pi = 0; pi < s->prop_count; pi++) {
                if (s->props[pi].kind == 6 && s->props[pi].dest_cell_id == 0) {
                    s->props[pi].dest_cell_id = cr->dest_form_id;
                    bound++;
                    break;
                }
            }
        } else if (cr->kind == FNVPSP_REF_KIND_NPC && am_name[0]) {
            int exists = 0;
            for (int ei = 0; ei < s->enemy_count; ei++) {
                if (strcasecmp(s->enemies[ei].name, am_name) == 0) { exists = 1; break; }
            }
            if (!exists && s->enemy_count < MAX_ENEMIES) {
                ActorEntity *e = &s->enemies[s->enemy_count++];
                memset(e, 0, sizeof(*e));
                e->active = 1;
                e->is_hostile = 0;
                snprintf(e->name, sizeof(e->name), "%.23s", am_name);
                e->pos.x = px; e->pos.y = py; e->pos.z = pz;
                e->home_x = px; e->home_z = pz;
                e->stats.hp = 120; e->stats.hp_max = 120; e->stats.dt = 4;
                e->stats.level = (has_am && am.stat_a > 0) ? am.stat_a : 2;
                e->model_idx = am_mdl[0] ? assets_load_pmdl_cached(s, am_mdl) : -1;
                e->head_model_idx = -1;
                e->hair_model_idx = -1;
                e->hat_model_idx = -1;
                e->weap_model_idx = -1;
                e->txst_tex_slot = -1;
                e->face_tex_slot = -1;
                bound++;
            }
        }
    }
    return bound;
}

static int try_load_valid_body_pmdl(EngineState *s, const char *const *candidates, int count) {
    for (int i = 0; i < count; i++) {
        int slot = assets_load_pmdl_cached(s, candidates[i]);
        if (slot >= 0 && !s->models[slot].is_sliver) return slot;
    }
    return -1;
}

static int load_catalog_match(EngineState *s, char arr[][96], int count,
                              const char *const *keywords, int kw_count, int fallback_idx, int require_body) {
    for (int k = 0; k < kw_count; k++) {
        for (int i = 0; i < count; i++) {
            if (str_contains_ci(arr[i], keywords[k])) {
                int slot = assets_load_pmdl_cached(s, arr[i]);
                if (slot >= 0 && (!require_body || !s->models[slot].is_sliver)) return slot;
            }
        }
    }
    if (count > 0 && fallback_idx >= 0) {
        int start = fallback_idx % count;
        for (int n = 0; n < count; n++) {
            int idx = (start + n) % count;
            int slot = assets_load_pmdl_cached(s, arr[idx]);
            if (slot >= 0 && (!require_body || !s->models[slot].is_sliver)) return slot;
        }
    }
    return -1;
}

static int load_elongated_weap_match(EngineState *s, char arr[][96], int count,
                                     const char *const *keywords, int kw_count) {
    for (int k = 0; k < kw_count; k++) {
        for (int i = 0; i < count; i++) {
            if (!str_contains_ci(arr[i], keywords[k])) continue;
            if (str_contains_ci(arr[i], "holster") || str_contains_ci(arr[i], "1stperson") ||
                str_contains_ci(arr[i], "ammo") || str_contains_ci(arr[i], "mag") ||
                str_contains_ci(arr[i], "clip") || str_contains_ci(arr[i], "case") ||
                str_contains_ci(arr[i], "box") || str_contains_ci(arr[i], "mod")) continue;
            int slot = assets_load_pmdl_cached(s, arr[i]);
            if (slot < 0 || s->models[slot].is_sliver) continue;
            const LoadedModel *wm = &s->models[slot];
            if (wm->hdr.index_count < 72u || wm->tex_slot < 0) continue;
            float wx = wm->bounds_max[0] - wm->bounds_min[0];
            float wy = wm->bounds_max[1] - wm->bounds_min[1];
            float wz = wm->bounds_max[2] - wm->bounds_min[2];
            float a = wx, b = wy, c = wz;
            if (a < b) { float t = a; a = b; b = t; }
            if (b < c) { float t = b; b = c; c = t; }
            if (a < b) { float t = a; a = b; b = t; }
            /* v0.17.0: Require sleek slim firearm/blade profile (rejects fat paddle/box bricks!) */
            if (b > 1e-4f && c > 1e-4f && a >= b * 1.75f && a >= c * 3.0f) return slot;
        }
    }
    return -1;
}

void assets_preload_core_models(EngineState *s) {
    if (!s || !s->data_dir[0] || s->core_models_preloaded) return;
    s->core_models_preloaded = 1;

    /* Load real retail Fallout: New Vegas human head mesh ONCE at startup! */
    if (s->head_model_idx < 0) {
        static const char *const kHeadPaths[] = {
            "meshes/characters/head/headhuman.pmdl",
            "meshes/characters/head/headhumancaucasian.pmdl",
            "meshes/characters/_male/headhuman.pmdl"
        };
        for (int i = 0; i < 3 && s->head_model_idx < 0; i++) {
            int hs = assets_load_pmdl_cached(s, kHeadPaths[i]);
            if (hs >= 0 && !s->models[hs].is_sliver) s->head_model_idx = hs;
        }
        for (int i = 0; i < s->catalog.head_count && s->head_model_idx < 0; i++) {
            int hs = assets_load_pmdl_cached(s, s->catalog.head_models[i]);
            if (hs >= 0 && !s->models[hs].is_sliver) s->head_model_idx = hs;
        }
    }
    /* Authentic Doc Mitchell elder face skin from retail BSA (learned from Vita FNV npc_system.cpp!) */
    if (s->head_old_tex_slot < 0) {
        s->head_old_tex_slot = upload_ptex_rel(s, "textures/characters/male/headhumanold.ptex", "headhumanold");
        if (s->head_old_tex_slot < 0) {
            s->head_old_tex_slot = upload_ptex_rel(s, "textures/characters/male/headhuman.ptex", "headhuman");
        }
    }

    static const char *const kCourierPaths[] = {
        "meshes/armor/vault21/vault21m.pmdl",
        "meshes/armor/vault21/outfitm.pmdl",
        "meshes/armor/vaultsuit/vault21m.pmdl",
        "meshes/armor/vaultsuit/outfitm.pmdl",
        "meshes/armor/vault01/outfitm.pmdl",
        "meshes/characters/courier_vault21.pmdl",
        "meshes/armor/wastelandclothing/outfitm.pmdl"
    };
    static const char *const kRaiderPaths[] = {
        "meshes/armor/powderganger/outfitm.pmdl",
        "meshes/armor/prisoner/outfitm.pmdl",
        "meshes/armor/raider/raider01m.pmdl",
        "meshes/armor/leatherarmor/outfitm.pmdl",
        "meshes/characters/raider_ganger.pmdl"
    };
    static const char *const kSecuritronPaths[] = {
        "meshes/creatures/nvsecuritron/nvsecuritron.pmdl",
        "meshes/creatures/nvsecuritron/securitron.pmdl",
        "meshes/creatures/securitron/securitron.pmdl",
        "meshes/creatures/securitron/nvsecuritron.pmdl",
        "meshes/characters/securitron_victor.pmdl"
    };
    static const char *const kEyebotPaths[] = {
        "meshes/creatures/eyebot/eyebot.pmdl",
        "meshes/creatures/eyebot/nveyebot.pmdl",
        "meshes/creatures/eyebot/ed-e.pmdl"
    };
    static const char *const kCyberdogPaths[] = {
        "meshes/creatures/dog/nvcyberdog.pmdl",
        "meshes/creatures/dog/cyberdog.pmdl",
        "meshes/creatures/dog/dog.pmdl"
    };
    static const char *const kBennyPaths[] = {
        "meshes/armor/benny/bennysuitm.pmdl",
        "meshes/armor/prewar/suitm.pmdl",
        "meshes/characters/benny_suit.pmdl"
    };
    static const char *const kDoctorPaths[] = {
        "meshes/armor/republicans/republican_02.pmdl", /* Authentic Doc Mitchell Field Hand Outfit (Vita FNV!) */
        "meshes/armor/wastelanddoctor/outfitm.pmdl",
        "meshes/armor/wastelandmerchant/outfitm.pmdl",
        "meshes/armor/prewar/relaxedwearm.pmdl",
        "meshes/armor/wastelandclothing/outfit01m.pmdl"
    };
    static const char *const kSettlerPaths[] = {
        "meshes/armor/wastelandclothing/outfit02m.pmdl",
        "meshes/armor/wastelandclothing/outfitm.pmdl",
        "meshes/armor/wastelandsettler/outfitm.pmdl",
        "meshes/armor/leatherarmor/outfitm.pmdl"
    };
    static const char *const kNcrPaths[] = {
        "meshes/armor/ncrtrooper/outfitm.pmdl",
        "meshes/armor/ncrranger/outfitm.pmdl",
        "meshes/armor/combatarmor/outfitm.pmdl"
    };
    static const char *const kCourierKw[] = { "vault21", "vaultsuit", "courier", "outfitm", "wasteland" };
    static const char *const kDocKw[]     = { "republican_02", "doctor", "merchant", "scientist", "prewar", "relaxed" };
    static const char *const kSetKw[]     = { "settler", "wasteland", "farmer", "prospect", "cowboy" };
    static const char *const kNcrKw[]     = { "ncr", "trooper", "ranger", "combat" };
    static const char *const kRaiderKw[]  = { "powder", "raider", "leather", "prisoner", "khan", "mercenary" };
    static const char *const kSecKw[]     = { "nvsecuritron", "securitron", "robot", "protectron" };
    static const char *const kEyeKw[]     = { "eyebot", "ede" };
    static const char *const kDogKw[]     = { "cyberdog", "rex", "dog", "coyote" };
    static const char *const kBennyKw[]   = { "benny", "suit", "formal", "gambler" };
    static const char *const kCreaKw[]    = { "gecko", "scorp", "nightkin", "deathclaw" };

    int m_raider = try_load_valid_body_pmdl(s, kRaiderPaths, 5);
    if (m_raider < 0) m_raider = load_catalog_match(s, s->catalog.char_models, s->catalog.char_count, kRaiderKw, 6, 0, 1);

    int m_courier = try_load_valid_body_pmdl(s, kCourierPaths, 7);
    if (m_courier < 0) m_courier = load_catalog_match(s, s->catalog.char_models, s->catalog.char_count, kCourierKw, 5, 0, 1);
    if (m_courier < 0) m_courier = m_raider;

    /* Never blindly pick unverified random catalog slots for Doc Mitchell / Settlers / NCR / Benny!
     * Only accept verified keyword matches that pass the strict chest/shoulder width test;
     * otherwise cleanly inherit the verified full-body Courier humanoid textured per NPC archetype! */
    int m_doc = try_load_valid_body_pmdl(s, kDoctorPaths, 5);
    if (m_doc < 0) m_doc = load_catalog_match(s, s->catalog.char_models, s->catalog.char_count, kDocKw, 6, -1, 1);
    int m_set = try_load_valid_body_pmdl(s, kSettlerPaths, 4);
    if (m_set < 0) m_set = load_catalog_match(s, s->catalog.char_models, s->catalog.char_count, kSetKw, 5, -1, 1);
    int m_ncr = try_load_valid_body_pmdl(s, kNcrPaths, 3);
    if (m_ncr < 0) m_ncr = load_catalog_match(s, s->catalog.char_models, s->catalog.char_count, kNcrKw, 4, -1, 1);

    int m_sec = try_load_valid_body_pmdl(s, kSecuritronPaths, 5);
    if (m_sec < 0) m_sec = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kSecKw, 4, -1, 0);
    int m_eye = try_load_valid_body_pmdl(s, kEyebotPaths, 3);
    if (m_eye < 0) m_eye = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kEyeKw, 2, -1, 0);
    int m_dog = try_load_valid_body_pmdl(s, kCyberdogPaths, 3);
    if (m_dog < 0) m_dog = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kDogKw, 4, -1, 0);

    int m_benny = try_load_valid_body_pmdl(s, kBennyPaths, 3);
    if (m_benny < 0) m_benny = load_catalog_match(s, s->catalog.char_models, s->catalog.char_count, kBennyKw, 4, -1, 1);

    /* v0.22.0: Per-species retail CREA/NIFZ & DLC character .pmdl preloading (NO forced -1!) */
    static const char *const kGeckoPaths[] = {
        "meshes/creatures/gecko/nvgecko.pmdl",
        "meshes/creatures/gecko/gecko.pmdl",
        "meshes/creatures/gecko/nvgeckogolden.pmdl"
    };
    static const char *const kDeathclawPaths[] = {
        "meshes/creatures/deathclaw/deathclaw.pmdl",
        "meshes/creatures/deathclaw/nvdeathclaw.pmdl"
    };
    static const char *const kScorpPaths[] = {
        "meshes/creatures/radscorpion/radscorpion.pmdl",
        "meshes/creatures/barkscorpion/barkscorpion.pmdl"
    };
    static const char *const kMutantPaths[] = {
        "meshes/creatures/supermutant/supermutant.pmdl",
        "meshes/creatures/nightkin/nightkin.pmdl"
    };
    static const char *const kGhoulPaths[] = {
        "meshes/creatures/feralghoul/feralghoul.pmdl",
        "meshes/creatures/ghoul/feralghoul.pmdl"
    };
    static const char *const kJoshuaPaths[] = {
        "meshes/nvdlc02/armor/joshuagraham/outfitm.pmdl",
        "meshes/armor/joshuagraham/outfitm.pmdl"
    };
    static const char *const kUlyssesPaths[] = {
        "meshes/nvdlc04/armor/ulysses/outfitm.pmdl",
        "meshes/armor/ulysses/outfitm.pmdl"
    };
    static const char *const kGhostPaths[] = {
        "meshes/nvdlc01/creatures/ghostperson/ghostperson.pmdl",
        "meshes/nvdlc01/armor/ghostpeople/outfitm.pmdl",
        "meshes/creatures/ghostperson/ghostperson.pmdl"
    };
    static const char *const kThinkTankPaths[] = {
        "meshes/nvdlc03/creatures/thinktank/thinktank.pmdl",
        "meshes/nvdlc03/creatures/robobrain/thinktank.pmdl"
    };
    static const char *const kGeckoKw[]     = { "gecko" };
    static const char *const kDeathclawKw[] = { "deathclaw" };
    static const char *const kScorpKw[]     = { "scorp" };
    static const char *const kMutantKw[]    = { "supermutant", "nightkin" };
    static const char *const kGhoulKw[]     = { "ghoul" };
    static const char *const kJoshuaKw[]    = { "joshuagraham", "graham" };
    static const char *const kUlyssesKw[]   = { "ulysses" };
    static const char *const kGhostKw[]     = { "ghostperson", "ghostpeople" };
    static const char *const kThinkKw[]     = { "thinktank" };

    int m_gecko = try_load_valid_body_pmdl(s, kGeckoPaths, 3);
    if (m_gecko < 0) m_gecko = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kGeckoKw, 1, -1, 0);
    int m_dc = try_load_valid_body_pmdl(s, kDeathclawPaths, 2);
    if (m_dc < 0) m_dc = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kDeathclawKw, 1, -1, 0);
    int m_scorp = try_load_valid_body_pmdl(s, kScorpPaths, 2);
    if (m_scorp < 0) m_scorp = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kScorpKw, 1, -1, 0);
    int m_mut = try_load_valid_body_pmdl(s, kMutantPaths, 2);
    if (m_mut < 0) m_mut = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kMutantKw, 2, -1, 0);
    int m_ghoul = try_load_valid_body_pmdl(s, kGhoulPaths, 2);
    if (m_ghoul < 0) m_ghoul = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kGhoulKw, 1, -1, 0);

    int m_joshua = try_load_valid_body_pmdl(s, kJoshuaPaths, 2);
    if (m_joshua < 0) m_joshua = load_catalog_match(s, s->catalog.char_models, s->catalog.char_count, kJoshuaKw, 2, -1, 1);
    int m_ulysses = try_load_valid_body_pmdl(s, kUlyssesPaths, 2);
    if (m_ulysses < 0) m_ulysses = load_catalog_match(s, s->catalog.char_models, s->catalog.char_count, kUlyssesKw, 1, -1, 1);
    int m_ghost = try_load_valid_body_pmdl(s, kGhostPaths, 3);
    if (m_ghost < 0) m_ghost = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kGhostKw, 2, -1, 0);
    int m_think = try_load_valid_body_pmdl(s, kThinkTankPaths, 2);
    if (m_think < 0) m_think = load_catalog_match(s, s->catalog.crea_models, s->catalog.crea_count, kThinkKw, 1, -1, 0);

    int m_crea = (m_gecko >= 0) ? m_gecko : ((m_scorp >= 0) ? m_scorp : ((m_dc >= 0) ? m_dc : -1));
    (void)kCreaKw;

    s->cached_courier_slot   = m_courier;
    s->cached_doctor_slot    = (m_doc >= 0) ? m_doc : m_courier;
    s->cached_settler_slot   = (m_set >= 0) ? m_set : m_courier;
    s->cached_ncr_slot       = (m_ncr >= 0) ? m_ncr : m_courier;
    s->cached_raider_slot    = (m_raider >= 0) ? m_raider : m_courier;
    s->cached_benny_slot     = (m_benny >= 0) ? m_benny : m_courier;
    s->cached_sec_slot       = m_sec;
    s->cached_crea_slot      = m_crea;
    s->cached_gecko_slot     = m_gecko;
    s->cached_deathclaw_slot = m_dc;
    s->cached_scorp_slot     = m_scorp;
    s->cached_mutant_slot    = m_mut;
    s->cached_ghoul_slot     = m_ghoul;
    s->cached_joshua_slot    = m_joshua;
    s->cached_ulysses_slot   = m_ulysses;
    s->cached_ghost_slot     = m_ghost;
    s->cached_thinktank_slot = m_think;
    s->cached_eyebot_slot    = m_eye;
    s->cached_cyberdog_slot  = m_dog;

    /* Resolve Courier 6 Vault 21 Jumpsuit (0x0010D8DF) TXST diffuse override from world_assets.pmap if present! */
    if (s->player_txst_tex_slot < 0) {
        AssetMapEntryRam v21;
        if (assets_lookup_form_disk(s, 0x0010D8DFu, &v21) == 0 && v21.txst_diffuse_path[0]) {
            s->player_txst_tex_slot = assets_load_ptex_cached(s, v21.txst_diffuse_path);
            s->player_txst_submesh_slot = v21.txst_submesh_slot;
#ifdef TARGET_PSP
            if (s->player_txst_tex_slot >= 0) engine_gfx_pin_tex_slot(s->player_txst_tex_slot);
#endif
        }
    }

    /* Preload real elongated retail FNV weapon .pmdl meshes (rejects ammo boxes & square bricks!) */
    for (int i = 0; i < 8; i++) s->cached_weap_slots[i] = -1;
    static const char *const kW0[] = { "9mm", "pistol", "10mm", "maria", "357" };
    static const char *const kW1[] = { "varmint", "service", "hunting", "repeater", "carbine", "rifle" };
    static const char *const kW2[] = { "caravan", "shotgun" };
    static const char *const kW3[] = { "laser", "plasma", "gauss" };
    static const char *const kW4[] = { "sniper", "antimateriel", "brush" };
    static const char *const kW5[] = { "machete", "knife", "blade", "bat" };
    static const char *const kW6[] = { "powerfist", "fist", "glove" };
    static const char *const kW7[] = { "smg", "submachine", "9mmsmg" };
    s->cached_weap_slots[0] = load_elongated_weap_match(s, s->catalog.weap_models, s->catalog.weap_count, kW0, 5);
    s->cached_weap_slots[1] = load_elongated_weap_match(s, s->catalog.weap_models, s->catalog.weap_count, kW1, 6);
    s->cached_weap_slots[2] = load_elongated_weap_match(s, s->catalog.weap_models, s->catalog.weap_count, kW2, 2);
    s->cached_weap_slots[3] = load_elongated_weap_match(s, s->catalog.weap_models, s->catalog.weap_count, kW3, 3);
    s->cached_weap_slots[4] = load_elongated_weap_match(s, s->catalog.weap_models, s->catalog.weap_count, kW4, 3);
    s->cached_weap_slots[5] = load_elongated_weap_match(s, s->catalog.weap_models, s->catalog.weap_count, kW5, 4);
    s->cached_weap_slots[6] = load_elongated_weap_match(s, s->catalog.weap_models, s->catalog.weap_count, kW6, 3);
    s->cached_weap_slots[7] = load_elongated_weap_match(s, s->catalog.weap_models, s->catalog.weap_count, kW7, 3);

    s->cached_arch_count = 0;
    for (int i = 0; i < s->catalog.arch_count && s->cached_arch_count < 6; i++) {
        const char *ap = s->catalog.arch_models[i];
        /* Only bind genuine complete western exterior buildings (never wireframe scaffolds/kit pieces!) */
        if (str_contains_ci(ap, "scaffold") || str_contains_ci(ap, "frame") ||
            str_contains_ci(ap, "fence") || str_contains_ci(ap, "railing") ||
            str_contains_ci(ap, "pillar") || str_contains_ci(ap, "beam") ||
            str_contains_ci(ap, "stairs") || str_contains_ci(ap, "int") ||
            str_contains_ci(ap, "wall") || str_contains_ci(ap, "floor") ||
            str_contains_ci(ap, "kit") || str_contains_ci(ap, "part") ||
            str_contains_ci(ap, "debris") || str_contains_ci(ap, "rubble") ||
            str_contains_ci(ap, "lod") || str_contains_ci(ap, "porch") ||
            str_contains_ci(ap, "roof") || str_contains_ci(ap, "trim") ||
            str_contains_ci(ap, "door") || str_contains_ci(ap, "window") ||
            str_contains_ci(ap, "sign") || str_contains_ci(ap, "ruin")) continue;
        if (!str_contains_ci(ap, "goodsprings") && !str_contains_ci(ap, "saloon") &&
            !str_contains_ci(ap, "shack") && !str_contains_ci(ap, "house") &&
            !str_contains_ci(ap, "store") && !str_contains_ci(ap, "motel") &&
            !str_contains_ci(ap, "ranch") && !str_contains_ci(ap, "cabin")) continue;
        int sl = assets_load_pmdl_cached(s, ap);
        if (sl >= 0 && !s->models[sl].is_sliver) {
            const LoadedModel *am = &s->models[sl];
            float ax = am->bounds_max[0] - am->bounds_min[0];
            float ay = am->bounds_max[1] - am->bounds_min[1];
            float az = am->bounds_max[2] - am->bounds_min[2];
            float mx = (ax > az) ? ax : az;
            if (mx > 1e-3f && ay >= mx * 0.25f && ax >= mx * 0.35f && az >= mx * 0.35f &&
                am->hdr.index_count >= 240u && am->hdr.vertex_count >= 80u && am->tex_slot >= 0) {
                s->cached_arch_slots[s->cached_arch_count++] = sl;
            }
        }
    }
    s->cached_flora_count = 0;
    for (int i = 0; i < s->catalog.flora_count && s->cached_flora_count < 4; i++) {
        int sl = assets_load_pmdl_cached(s, s->catalog.flora_models[i]);
        if (sl >= 0 && !s->models[sl].is_sliver) {
            const LoadedModel *fm = &s->models[sl];
            float fx = fm->bounds_max[0] - fm->bounds_min[0];
            float fy = fm->bounds_max[1] - fm->bounds_min[1];
            float fz = fm->bounds_max[2] - fm->bounds_min[2];
            /* Require solid tall vertical cactus proportions (reject wide opaque alpha-card bushes!) */
            if (fx > 1e-3f && fz > 1e-3f && fy >= fx * 1.25f && fy >= fz * 1.25f) {
                s->cached_flora_slots[s->cached_flora_count++] = sl;
            }
        }
    }
    s->cached_furn_count = 0;
    for (int i = 0; i < s->catalog.furn_count && s->cached_furn_count < 6; i++) {
        int sl = assets_load_pmdl_cached(s, s->catalog.furn_models[i]);
        if (sl >= 0 && !s->models[sl].is_sliver) {
            s->cached_furn_slots[s->cached_furn_count++] = sl;
        }
    }
    s->cached_rock_count = 0;
    for (int i = 0; i < s->catalog.rock_count && s->cached_rock_count < 3; i++) {
        int sl = assets_load_pmdl_cached(s, s->catalog.rock_models[i]);
        if (sl >= 0 && !s->models[sl].is_sliver) {
            /* Override dark/blood-red rock textures with verified warm sandstone slot! */
            if (s->rock_tex_slot >= 0) s->models[sl].tex_slot = s->rock_tex_slot;
            s->cached_rock_slots[s->cached_rock_count++] = sl;
        }
    }
    s->cached_prop_count = 0;
    for (int i = 0; i < s->catalog.prop_count && s->cached_prop_count < 3; i++) {
        int sl = assets_load_pmdl_cached(s, s->catalog.prop_models[i]);
        if (sl >= 0 && !s->models[sl].is_sliver) {
            s->cached_prop_slots[s->cached_prop_count++] = sl;
        }
    }
}

/* Zero-disk-I/O character binding after initial preload! */
void assets_bind_character_models(EngineState *s) {
    if (!s->data_dir[0]) return;
    if (!s->core_models_preloaded) assets_preload_core_models(s);

    if (s->cached_courier_slot >= 0) s->player_model_idx = s->cached_courier_slot;

    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active) continue;
        if (e->model_idx >= 0 && s->models[e->model_idx].is_sliver) e->model_idx = -1;
        if (e->model_idx >= 0) continue;

        if (strstr(e->name, "ED-E") || strstr(e->name, "EYEBOT")) {
            e->model_idx = (s->cached_eyebot_slot >= 0) ? s->cached_eyebot_slot : s->cached_sec_slot;
        } else if (strstr(e->name, "REX")) {
            e->model_idx = (s->cached_cyberdog_slot >= 0) ? s->cached_cyberdog_slot : s->cached_crea_slot;
        } else if (strstr(e->name, "VICTOR") || strstr(e->name, "YES MAN") ||
                   strstr(e->name, "SECURITRON") || strstr(e->name, "SLIMM") ||
                   strstr(e->name, "VENDORTRON")) {
            e->model_idx = s->cached_sec_slot;
        } else if (strstr(e->name, "GECKO")) {
            e->model_idx = (s->cached_gecko_slot >= 0) ? s->cached_gecko_slot : s->cached_crea_slot;
        } else if (strstr(e->name, "DEATHCLAW")) {
            e->model_idx = (s->cached_deathclaw_slot >= 0) ? s->cached_deathclaw_slot : s->cached_crea_slot;
        } else if (strstr(e->name, "SCORP")) {
            e->model_idx = (s->cached_scorp_slot >= 0) ? s->cached_scorp_slot : s->cached_crea_slot;
        } else if (strstr(e->name, "NIGHTKIN") || strstr(e->name, "LILY") ||
                   strstr(e->name, "SUPER MUTANT") || strstr(e->name, "MARCUS")) {
            e->model_idx = (s->cached_mutant_slot >= 0) ? s->cached_mutant_slot : s->cached_crea_slot;
        } else if (strstr(e->name, "GHOUL") || strstr(e->name, "GLOWING") || strstr(e->name, "SPORE")) {
            e->model_idx = (s->cached_ghoul_slot >= 0) ? s->cached_ghoul_slot : s->cached_crea_slot;
        } else if (strstr(e->name, "JOSHUA GRAHAM")) {
            e->model_idx = s->cached_joshua_slot;
        } else if (strstr(e->name, "ULYSSES")) {
            e->model_idx = s->cached_ulysses_slot;
        } else if (strstr(e->name, "GHOST ")) {
            e->model_idx = s->cached_ghost_slot;
        } else if (strstr(e->name, "DR. KLEIN") || strstr(e->name, "DR. 0") || strstr(e->name, "DR. DALA") ||
                   strstr(e->name, "DR. MOBIUS")) {
            e->model_idx = s->cached_thinktank_slot;
        } else if (strstr(e->name, "BENNY")) {
            e->model_idx = s->cached_benny_slot;
        } else if (e->is_doctor || strstr(e->name, "DOC MITCHELL") || strstr(e->name, "ARCADE")) {
            e->model_idx = s->cached_doctor_slot;
        } else if (strstr(e->name, "NCR") || strstr(e->name, "BOONE") || strstr(e->name, "RANGER") ||
                   strstr(e->name, "HAYES") || strstr(e->name, "MONROE") || strstr(e->name, "GRANT") ||
                   strstr(e->name, "VERONICA")) {
            e->model_idx = s->cached_ncr_slot;
        } else if (e->is_hostile) {
            e->model_idx = s->cached_raider_slot;
        } else {
            e->model_idx = (s->cached_settler_slot >= 0) ? s->cached_settler_slot : s->cached_doctor_slot;
        }
        /* Hydrate retail RACE head/hair/hat, TXST outfit & WEAP .pmdl from world_assets.pmap if ref_form_id set */
        if (e->ref_form_id != 0u) {
            AssetMapEntryRam am;
            if (assets_lookup_form_disk(s, e->ref_form_id, &am) == 0) {
                if (e->head_model_idx < 0 && am.head_path[0]) e->head_model_idx = assets_load_pmdl_cached(s, am.head_path);
                if (e->hair_model_idx < 0 && am.hair_path[0]) e->hair_model_idx = assets_load_pmdl_cached(s, am.hair_path);
                if (e->hat_model_idx  < 0 && am.hat_path[0])  e->hat_model_idx  = assets_load_pmdl_cached(s, am.hat_path);
                if (e->txst_tex_slot  < 0 && am.txst_diffuse_path[0]) {
                    e->txst_tex_slot = assets_load_ptex_cached(s, am.txst_diffuse_path);
                    e->txst_submesh_slot = am.txst_submesh_slot;
                }
                if (e->weap_model_idx < 0 && am.weapon_form_id != 0u) {
                    AssetMapEntryRam wam;
                    if (assets_lookup_form_disk(s, am.weapon_form_id, &wam) == 0 && wam.model_path[0]) {
                        e->weap_model_idx = assets_load_pmdl_cached(s, wam.model_path);
                    }
                }
            }
        }
    }
    /* Also bind retail .pmdl meshes onto all 8 Companions! */
    for (int ci = 0; ci < MAX_COMPANIONS; ci++) {
        CompanionMember *cm = &s->companions[ci];
        if (ci == COMP_EDE)      cm->model_idx = s->cached_eyebot_slot;
        else if (ci == COMP_REX) cm->model_idx = s->cached_cyberdog_slot;
        else if (ci == COMP_BOONE || ci == COMP_VERONICA) cm->model_idx = s->cached_ncr_slot;
        else if (ci == COMP_ARCADE) cm->model_idx = s->cached_doctor_slot;
        else if (ci == COMP_LILY)   cm->model_idx = (s->cached_crea_slot >= 0) ? s->cached_crea_slot : s->cached_raider_slot;
        else cm->model_idx = (s->cached_settler_slot >= 0) ? s->cached_settler_slot : s->cached_courier_slot;
    }
}

/* Zero-disk-I/O world boulder, desert flora, and multi-material retail architecture binding! */
void assets_bind_world_models(EngineState *s) {
    if (!s->data_dir[0]) return;
    if (!s->core_models_preloaded) assets_preload_core_models(s);
    if (s->in_interior) {
        assets_bind_interior_models(s);
        return;
    }

    int ri = 0, ai = 0, fi = 0;
    for (int i = 0; i < s->prop_count; i++) {
        WorldProp *p = &s->props[i];
        if (p->model_idx >= 0) {
            if (s->models[p->model_idx].is_sliver) p->model_idx = -1;
            continue;
        }
        if (p->kind == 2 && p->label[0] == '\0' && s->cached_rock_count > 0) {
            p->model_idx = s->cached_rock_slots[ri++ % s->cached_rock_count];
        } else if (p->kind == 3 && s->current_zone != ZONE_ZION && s->current_zone != ZONE_STRIP &&
                   s->cached_flora_count > 0) {
            p->model_idx = s->cached_flora_slots[fi++ % s->cached_flora_count];
        } else if (p->kind == 0 && s->cached_arch_count > 0 && p->label[0] &&
                   /* v0.18.0: Bind retail .pmdl architecture across Western Mojave towns, while keeping
                    * Strip Casinos, Hoover Dam, Industrial sites & ALL 4 Story DLC landmarks on their
                    * dedicated authentic sculpted renderers (NEVER wooden shacks in Sierra Madre/Big MT/Strip)! */
                   s->current_zone != ZONE_SIERRA_MADRE && s->current_zone != ZONE_ZION &&
                   s->current_zone != ZONE_BIG_MT && s->current_zone != ZONE_DIVIDE &&
                   !strstr(p->label, "DINKY") && !strstr(p->label, "WALL") &&
                   !strstr(p->label, "MIRROR") && !strstr(p->label, "DAM CREST") &&
                   !strstr(p->label, "TOPS CASINO") && !strstr(p->label, "GOMORRAH") &&
                   !strstr(p->label, "VIKKI AND VANCE") && !strstr(p->label, "PAVILION") &&
                   !strstr(p->label, "VILLA") && !strstr(p->label, "SIERRA") &&
                   !strstr(p->label, "SORROWS") && !strstr(p->label, "THINK TANK") &&
                   !strstr(p->label, "SLOAN") && !strstr(p->label, "MINING") &&
                   !strstr(p->label, "BUNKER") && !strstr(p->label, "HANGAR") &&
                   !strstr(p->label, "RUIN") && !strstr(p->label, "TENT") &&
                   !strstr(p->label, "GATE") && !strstr(p->label, "KIOSK")) {
            p->model_idx = s->cached_arch_slots[ai++ % s->cached_arch_count];
        }
    }
}

static int load_ui_sprite_candidates(EngineState *s, UiSpriteSlot *dst,
                                     const char *const *paths, int count, const char *tag) {
    if (!s || !dst || !paths) return -1;
    dst->tex_slot = -1;
    dst->src_w = dst->src_h = dst->tex_w = dst->tex_h = 0u;
    if (!s->data_dir[0] && !s->sidecar_dir[0]) return -1;
#ifndef TARGET_PSP
    static int s_host_ui_slot = 100;
#endif
    for (int i = 0; i < count; i++) {
        FILE *fp = assets_open_resolved_file(s, paths[i], NULL, 0);
        if (!fp) continue;
        FnvPspTexHeader th;
        uint8_t *px = NULL;
        int ok = (assets_load_ptex_fp(fp, &th, &px) == 0);
        fclose(fp);
        if (!ok) continue;
        int slot = -1;
#ifdef TARGET_PSP
        slot = engine_gfx_upload_ptex_lru(tag ? tag : paths[i], &th, px);
        if (slot >= 0) {
            s->manifest.vram_tex_used_bytes += th.data_size;
            engine_gfx_pin_tex_slot(slot);
        }
#else
        (void)tag;
        slot = s_host_ui_slot++;
#endif
        free(px);
        if (slot >= 0) {
            dst->tex_slot = slot;
            dst->tex_w = th.width;
            dst->tex_h = th.height;
            dst->src_w = (th.src_width  > 0u && th.src_width  <= th.width)  ? th.src_width  : th.width;
            dst->src_h = (th.src_height > 0u && th.src_height <= th.height) ? th.src_height : th.height;
            return 0;
        }
    }
    return -1;
}

void assets_load_ui_sprites(EngineState *s) {
    if (!s) return;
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

    static const char *const kTitleBg[] = {
        "textures/interface/main/main_background.ptex",
        "textures/interface/main/title_background.ptex",
        "textures/interface/title_bg.ptex"
    };
    static const char *const kTitleLogo[] = {
        "textures/interface/main/main_title.ptex",
        "textures/interface/main/title_logo.ptex",
        "textures/interface/title_logo.ptex"
    };
    static const char *const kPipboy[] = {
        "textures/interface/pipboy3000/pipboy_bezel.ptex",
        "textures/interface/pipboy3000/pipboy_frame.ptex",
        "textures/interface/pipboy_frame.ptex"
    };
    static const char *const kVaultBoy[] = {
        "textures/interface/pipboy3000/pipboy_cnd_vaultboy.ptex",
        "textures/interface/icons/pipboyimages/status/status_vaultboy.ptex",
        "textures/interface/icons/vaultboy_limbs.ptex",
        "textures/interface/vaultboy_limbs.ptex"
    };
    static const char *const kHudFrame[] = {
        "textures/interface/hud/hud_main.ptex",
        "textures/interface/hud/hud_frame.ptex",
        "textures/interface/hud_main.ptex"
    };
    static const char *const kCrosshair[] = {
        "textures/interface/hud/crosshair.ptex",
        "textures/interface/crosshair.ptex"
    };
    static const char *const kLockpick[] = {
        "textures/interface/lockpicking/lockpick_dial.ptex",
        "textures/interface/lockpicking/lock_cylinder.ptex",
        "textures/interface/lockpick_dial.ptex"
    };
    static const char *const kTerminal[] = {
        "textures/interface/terminal/terminal_frame.ptex",
        "textures/interface/terminal_frame.ptex"
    };

    load_ui_sprite_candidates(s, &s->ui_sprites.title_bg,       kTitleBg,   3, "ui_title_bg");
    load_ui_sprite_candidates(s, &s->ui_sprites.title_logo,     kTitleLogo, 3, "ui_title_logo");
    load_ui_sprite_candidates(s, &s->ui_sprites.pipboy_frame,   kPipboy,    3, "ui_pipboy");
    load_ui_sprite_candidates(s, &s->ui_sprites.vaultboy_limbs, kVaultBoy,  4, "ui_vaultboy");
    load_ui_sprite_candidates(s, &s->ui_sprites.hud_frame,      kHudFrame,  3, "ui_hud_frame");
    load_ui_sprite_candidates(s, &s->ui_sprites.crosshair,      kCrosshair, 2, "ui_crosshair");
    load_ui_sprite_candidates(s, &s->ui_sprites.lockpick_dial,  kLockpick,  3, "ui_lockpick");
    load_ui_sprite_candidates(s, &s->ui_sprites.terminal_frame, kTerminal,  2, "ui_terminal");

    for (int i = 0; i < MAX_UI_LOADING_SCREENS; i++) {
        char p0[128], p1[128], p2[128], p3[128], tag[32];
        snprintf(p0, sizeof(p0), "textures/interface/loading/loading_screen%02d.ptex", i + 1);
        snprintf(p1, sizeof(p1), "textures/interface/loading/loading%02d.ptex", i + 1);
        snprintf(p2, sizeof(p2), "textures/interface/loading/loadscreen%02d.ptex", i + 1);
        snprintf(p3, sizeof(p3), "textures/interface/loading_screen%02d.ptex", i + 1);
        snprintf(tag, sizeof(tag), "ui_load_%02d", i + 1);
        const char *cands[4] = { p0, p1, p2, p3 };
        if (load_ui_sprite_candidates(s, &s->ui_sprites.loading[s->ui_sprites.loading_count], cands, 4, tag) == 0) {
            s->ui_sprites.loading_count++;
        }
    }
}

/* Bind real retail FNV furniture & clutter .pmdl models inside enclosed interiors (Doc Mitchell's, Saloon, Casinos)! */
void assets_bind_interior_models(EngineState *s) {
    if (!s->data_dir[0] || !s->in_interior) return;
    if (!s->core_models_preloaded) assets_preload_core_models(s);
    if (s->cached_furn_count <= 0 && s->cached_prop_count <= 0) return;

    int fi = 0, pi = 0;
    for (int i = 0; i < s->prop_count; i++) {
        WorldProp *p = &s->props[i];
        if (p->model_idx >= 0) continue;
        /* Keep custom-animated stations (Vigor Tester=2, RobCo Terminal=17, House CRT=11, Rug=13, Car=9) intact,
         * and upgrade general interior furniture/crates/shelves/tables to real retail FNV .pmdl meshes! */
        if (p->kind == 5 && s->cached_prop_count > 0) {
            p->model_idx = s->cached_prop_slots[pi++ % s->cached_prop_count];
        } else if (p->kind == 7 && (p->style == 3 || p->style == 4 || p->style == 5 || p->style == 7) &&
                   s->cached_furn_count > 0) {
            /* Only bind retail furniture .pmdl when filename matches the exact furniture type (prevents misplaced props!) */
            const char *kw = (p->style == 3) ? "desk" :
                             ((p->style == 4) ? "couch" :
                             ((p->style == 5) ? "shelf" : "table"));
            for (int k = 0; k < s->cached_furn_count; k++) {
                int sl = s->cached_furn_slots[(fi + k) % s->cached_furn_count];
                if (sl >= 0 && str_contains_ci(s->models[sl].rel_path, kw)) {
                    p->model_idx = sl;
                    fi++;
                    break;
                }
            }
        }
    }
}
