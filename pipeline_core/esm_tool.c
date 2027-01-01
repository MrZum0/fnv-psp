#define _POSIX_C_SOURCE 200809L
#include "pipeline.h"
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
    if (sp->count >= 400000u) return UINT32_MAX;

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
    FnvPspStoryNoteEntry *notes;
    uint32_t              note_count, note_cap;
    FnvPspMapMarker      *markers;
    uint32_t              marker_count, marker_cap;
    FnvPspTeleportDoor   *doors;
    uint32_t              door_rec_count, door_rec_cap;
    FnvPspLandCell       *lands;
    uint32_t              land_count, land_cap;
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
    IB_GROW(ib->refs, ib->ref_count, ib->ref_cap, 250000u, FnvPspCellRef);
    ib->refs[ib->ref_count++] = *r;
}
static void ib_add_asset_map(IndexBuilder *ib, const FnvPspAssetMapEntry *m) {
    IB_GROW(ib->asset_map, ib->asset_map_count, ib->asset_map_cap, 120000u, FnvPspAssetMapEntry);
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
static void ib_add_land(IndexBuilder *ib, const FnvPspLandCell *lc) {
    IB_GROW(ib->lands, ib->land_count, ib->land_cap, 4096u, FnvPspLandCell);
    ib->lands[ib->land_count++] = *lc;
}

/* Parse Bethesda TES4/FNV LAND->VHGT (4-byte float offset + 33x33 signed byte deltas) into 9x9 tile */
static void parse_land_subrecords(IndexBuilder *ib, const uint8_t *buf, size_t len) {
    if (ib->current_cell_idx < 0 || (uint32_t)ib->current_cell_idx >= ib->cell_count) return;
    const FnvPspPidxCell *cell = &ib->cells[ib->current_cell_idx];
    if (cell->flags & FNVPSP_CELL_FLAG_INTERIOR) return;

    size_t pos = 0;
    while (pos + 6 <= len) {
        const char *st = (const char *)(buf + pos);
        uint32_t slen = rd_u16(buf + pos + 4);
        pos += 6;
        if (pos + slen > len) break;
        if (memcmp(st, "VHGT", 4) == 0 && slen >= 4u + 33u * 33u) {
            const uint8_t *sd = buf + pos;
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
                    /* Gamebryo VHGT unit = 8 game units = 0.125m; gentle Mojave vertical scale */
                    float hm = col_acc * 0.125f;
                    h33[y][x] = hm;
                    if (hm < min_h) min_h = hm;
                    if (hm > max_h) max_h = hm;
                }
            }
            float mid = 0.5f * (min_h + max_h);
            float half_span = 0.5f * (max_h - min_h);
            if (half_span < 0.05f) half_span = 0.05f;
            FnvPspLandCell lc;
            memset(&lc, 0, sizeof(lc));
            lc.grid_x = cell->grid_x;
            lc.grid_y = cell->grid_y;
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
            ib_add_land(ib, &lc);
            break;
        }
        pos += slen;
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

static void parse_subrecords(IndexBuilder *ib, const char type[4], uint32_t form_id,
                             uint32_t rec_flags, const uint8_t *buf, size_t len) {
    uint32_t edid_id = UINT32_MAX;
    uint32_t full_id = UINT32_MAX;
    uint32_t modl_id = UINT32_MAX;
    uint32_t nam1_id = UINT32_MAX;
    uint32_t rnam_id = UINT32_MAX;
    uint32_t note_body_id = UINT32_MAX;
    uint32_t speaker_form_id = 0;
    uint32_t qsti_id = 0;
    int16_t gx = 0, gy = 0;
    uint16_t cell_flags = 0;
    int32_t metric_a = 0, metric_b = 0;
    uint16_t cur_qstage = 0;
    uint8_t skill_id = 0, skill_req = 0;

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
        } else if ((memcmp(st, "MODL", 4) == 0 || memcmp(st, "MOD2", 4) == 0 ||
                    memcmp(st, "MOD3", 4) == 0 || memcmp(st, "MOD4", 4) == 0) &&
                   slen > 0 && modl_id == UINT32_MAX) {
            char norm[260];
            normalize_modl_to_pmdl((const char *)sd, slen, norm, sizeof(norm));
            if (norm[0] && !modl_is_editor_marker(norm)) {
                modl_id = strpool_add(&ib->strings, norm, strlen(norm));
            }
        } else if (memcmp(type, "CELL", 4) == 0) {
            if (memcmp(st, "XCLC", 4) == 0 && slen >= 8) {
                gx = (int16_t)rd_i32(sd);
                gy = (int16_t)rd_i32(sd + 4);
            } else if (memcmp(st, "DATA", 4) == 0 && slen >= 1) {
                cell_flags = (sd[0] & 0x01u) ? FNVPSP_CELL_FLAG_INTERIOR : 0;
            }
        } else if (memcmp(type, "WEAP", 4) == 0 && memcmp(st, "DATA", 4) == 0 && slen >= 14) {
            metric_a = (int32_t)rd_u16(sd + 12);
            metric_b = (int32_t)rd_u32(sd);
        } else if ((memcmp(type, "NPC_", 4) == 0 || memcmp(type, "CREA", 4) == 0) &&
                   memcmp(st, "ACBS", 4) == 0 && slen >= 12) {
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
                /* FNV CTDA: op(u8), pad[3], value(f32), func(u16), pad[2], param1(i32) */
                float val = rd_f32(sd + 4);
                uint16_t func = rd_u16(sd + 8);
                int32_t p1 = rd_i32(sd + 12);
                /* 72 = GetIsID (speaker NPC/CREA FormID) */
                if (func == 72u && speaker_form_id == 0u && p1 != 0) {
                    speaker_form_id = (uint32_t)p1;
                }
                /* 14 = GetActorValue, 449 = GetPermActorValue */
                if ((func == 14u || func == 449u) && val > 0.0f && val <= 100.0f) {
                    uint8_t sid = av_to_skill_id(p1);
                    if (sid > 0) { skill_id = sid; skill_req = (uint8_t)(val + 0.5f); }
                }
            }
        }

        pos += slen;
    }

    if (memcmp(type, "WRLD", 4) == 0) {
        ib->current_world_id = form_id;
        ib->stats->worldspaces++;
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

        if (modl_id != UINT32_MAX || memcmp(type, "NPC_", 4) == 0 ||
            memcmp(type, "STAT", 4) == 0 || memcmp(type, "SCOL", 4) == 0 ||
            memcmp(type, "MSTT", 4) == 0 || memcmp(type, "ACTI", 4) == 0 ||
            memcmp(type, "FURN", 4) == 0 || memcmp(type, "TREE", 4) == 0 ||
            memcmp(type, "DOOR", 4) == 0) {
            FnvPspAssetMapEntry m;
            memset(&m, 0, sizeof(m));
            m.form_id = form_id;
            memcpy(m.rec_type, type, 4);
            m.name_str_id = (full_id != UINT32_MAX) ? full_id : edid_id;
            m.model_str_id = modl_id;
            m.stat_a = metric_a;
            m.stat_b = metric_b;
            ib_add_asset_map(ib, &m);
        }
    }
}

static int is_placed_model_type(const char type[4]) {
    /* Full Bethesda FNV MODEL_TYPES set (from fnv_decomp_psvita_port & NVForever) */
    static const char *const kTypes[] = {
        "WRLD", "CELL", "NPC_", "CREA", "WEAP", "ARMO", "STAT", "SCOL",
        "MSTT", "ACTI", "CONT", "DOOR", "FURN", "TREE", "LIGH", "MISC",
        "BOOK", "ALCH", "AMMO", "TACT", "KEYM", "FLOR", "QUST", "DIAL", "INFO",
        "NOTE", "TERM"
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

typedef struct RefCellPair { uint32_t ref_id; uint32_t cell_id; } RefCellPair;
typedef struct CellMetaPair { uint32_t cell_id; uint32_t name_id; uint32_t is_int; } CellMetaPair;

static int cmp_ref_pair(const void *a, const void *b) {
    uint32_t x = ((const RefCellPair *)a)->ref_id;
    uint32_t y = ((const RefCellPair *)b)->ref_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_cell_meta(const void *a, const void *b) {
    uint32_t x = ((const CellMetaPair *)a)->cell_id;
    uint32_t y = ((const CellMetaPair *)b)->cell_id;
    return (x < y) ? -1 : (x > y ? 1 : 0);
}
static int cmp_door_by_src_cell(const void *a, const void *b) {
    const FnvPspTeleportDoor *da = (const FnvPspTeleportDoor *)a;
    const FnvPspTeleportDoor *db = (const FnvPspTeleportDoor *)b;
    if (da->src_cell_form_id < db->src_cell_form_id) return -1;
    if (da->src_cell_form_id > db->src_cell_form_id) return 1;
    if (da->src_ref_form_id < db->src_ref_form_id) return -1;
    return (da->src_ref_form_id > db->src_ref_form_id) ? 1 : 0;
}

int esm_build_index(const char * const *esm_paths,
                    size_t esm_count,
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

    /* Sort cell_refs.pref by cell_form_id and world_assets.pmap by form_id for O(log N) on-disk streaming! */
    if (ib.ref_count > 1) {
        qsort(ib.refs, ib.ref_count, sizeof(FnvPspCellRef), cmp_cell_ref_by_cell);
    }
    if (ib.asset_map_count > 1) {
        qsort(ib.asset_map, ib.asset_map_count, sizeof(FnvPspAssetMapEntry), cmp_asset_map_by_form);
    }

    snprintf(p, sizeof(p), "%s/cell_refs.pref", out_dir);
    FILE *fp_ref = fopen(p, "wb");
    if (fp_ref) {
        FnvPspPrefHeader rh = { FNVPSP_MAGIC_PREF, FNVPSP_FMT_VERSION, ib.ref_count, ib.door_count };
        fwrite(&rh, 1, sizeof(rh), fp_ref);
        if (ib.ref_count) fwrite(ib.refs, sizeof(FnvPspCellRef), ib.ref_count, fp_ref);
        fclose(fp_ref);
    }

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
        FnvPspPdlgHeader dh = { FNVPSP_MAGIC_PDLG, FNVPSP_FMT_VERSION, ib.topic_count, ib.line_count, ib.qlog_count, 0 };
        fwrite(&dh, 1, sizeof(dh), fp_dlg);
        if (ib.topic_count) fwrite(ib.topics, sizeof(FnvPspDlgTopic), ib.topic_count, fp_dlg);
        if (ib.line_count) fwrite(ib.lines, sizeof(FnvPspDlgLine), ib.line_count, fp_dlg);
        if (ib.qlog_count) fwrite(ib.qlogs, sizeof(FnvPspQuestLogEntry), ib.qlog_count, fp_dlg);
        fclose(fp_dlg);
        stats->quest_logs = ib.qlog_count;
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
        /* Resolve every XTEL door's dst_ref_form_id -> dst_cell_form_id & destination CELL FULL name! */
        RefCellPair *rmap = (ib.ref_count > 0) ? (RefCellPair *)malloc(ib.ref_count * sizeof(RefCellPair)) : NULL;
        CellMetaPair *cmap = (ib.cell_count > 0) ? (CellMetaPair *)malloc(ib.cell_count * sizeof(CellMetaPair)) : NULL;
        if (rmap) {
            for (uint32_t i = 0; i < ib.ref_count; i++) {
                rmap[i].ref_id = ib.refs[i].ref_form_id;
                rmap[i].cell_id = ib.refs[i].cell_form_id;
            }
            qsort(rmap, ib.ref_count, sizeof(RefCellPair), cmp_ref_pair);
        }
        if (cmap) {
            for (uint32_t i = 0; i < ib.cell_count; i++) {
                cmap[i].cell_id = ib.cells[i].form_id;
                cmap[i].name_id = (ib.cells[i].name_str_id != UINT32_MAX) ? ib.cells[i].name_str_id : ib.cells[i].edid_str_id;
                cmap[i].is_int  = (ib.cells[i].flags & FNVPSP_CELL_FLAG_INTERIOR) ? 1u : 0u;
            }
            qsort(cmap, ib.cell_count, sizeof(CellMetaPair), cmp_cell_meta);
        }
        for (uint32_t i = 0; i < ib.door_rec_count; i++) {
            FnvPspTeleportDoor *dr = &ib.doors[i];
            if (rmap && ib.ref_count > 0) {
                RefCellPair key = { dr->dst_ref_form_id, 0 };
                RefCellPair *hit = (RefCellPair *)bsearch(&key, rmap, ib.ref_count, sizeof(RefCellPair), cmp_ref_pair);
                if (hit) dr->dst_cell_form_id = hit->cell_id;
            }
            if (cmap && ib.cell_count > 0 && dr->dst_cell_form_id != 0u) {
                CellMetaPair ckey = { dr->dst_cell_form_id, 0, 0 };
                CellMetaPair *chit = (CellMetaPair *)bsearch(&ckey, cmap, ib.cell_count, sizeof(CellMetaPair), cmp_cell_meta);
                if (chit) {
                    dr->dst_name_str_id = chit->name_id;
                    dr->dst_is_interior = chit->is_int;
                }
            }
        }
        free(rmap);
        free(cmap);
        qsort(ib.doors, ib.door_rec_count, sizeof(FnvPspTeleportDoor), cmp_door_by_src_cell);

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
    free(ib.topics); free(ib.lines); free(ib.qlogs); free(ib.notes);
    free(ib.markers); free(ib.doors); free(ib.lands);
    return rc;
}
