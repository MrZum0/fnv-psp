#include "pipeline_v2.h"
#include "fnv_decomp_bridge.h"

#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint16_t r16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t r32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static float rf32(const uint8_t *p) {
    uint32_t u = r32(p); float f = 0.0f; memcpy(&f, &u, 4); return f;
}

#define GROW_ARR(ptr, cnt, cap, T) do { \
    if ((cnt) >= (cap)) { \
        uint32_t _nc = (cap) ? ((cap) * 2u) : 64u; \
        T *_np = (T *)realloc((ptr), (size_t)_nc * sizeof(T)); \
        if (!_np) return; \
        (ptr) = _np; (cap) = _nc; \
    } \
} while (0)

static void copy_zstr(const uint8_t *src, uint32_t sz, char *dst, size_t dst_sz) {
    if (!dst || dst_sz == 0) return;
    if (!src || sz == 0) { dst[0] = '\0'; return; }
    size_t n = sz < (dst_sz - 1u) ? (size_t)sz : (dst_sz - 1u);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void norm_prefixed_path(const uint8_t *src, uint32_t sz, const char *prefix,
                               char *dst, size_t dst_sz) {
    char raw[160], norm[160];
    copy_zstr(src, sz, raw, sizeof(raw));
    bsa_normalize_path(raw, norm, sizeof(norm));
    size_t plen = strlen(prefix);
    if (strncmp(norm, prefix, plen) == 0) snprintf(dst, dst_sz, "%s", norm);
    else snprintf(dst, dst_sz, "%s%s", prefix, norm);
}

static uint8_t map_av_to_skill(uint32_t av) {
    switch (av) {
        case 32u: return FNV2_SKILL_BARTER;     case 33u: return FNV2_SKILL_ENERGY;
        case 34u: return FNV2_SKILL_EXPLOSIVES; case 35u: return FNV2_SKILL_LOCKPICK;
        case 36u: return FNV2_SKILL_MEDICINE;   case 37u: return FNV2_SKILL_MELEE;
        case 38u: return FNV2_SKILL_REPAIR;     case 39u: return FNV2_SKILL_SCIENCE;
        case 40u: return FNV2_SKILL_GUNS;       case 41u: return FNV2_SKILL_SNEAK;
        case 42u: return FNV2_SKILL_SPEECH;     case 43u: return FNV2_SKILL_SURVIVAL;
        case 44u: return FNV2_SKILL_UNARMED;    default:  return 0xFFu;
    }
}

typedef struct EsmParseCtx {
    EsmDatabase *db;
    uint16_t     dlc_bit;
    uint32_t     cur_world_id;
    int32_t      cur_cell_idx;
    uint32_t     cur_quest_id;
    char         cur_dial_prompt[48];
} EsmParseCtx;

static void parse_txst(EsmParseCtx *ctx, uint32_t fid, const uint8_t *d, uint32_t len) {
    EsmTxstDef t; memset(&t, 0, sizeof(t)); t.form_id = fid;
    uint32_t p = 0;
    while (p + 6u <= len) {
        uint16_t sl = r16(d + p + 4);
        if (p + 6u + sl > len) break;
        if (memcmp(d + p, "TX00", 4) == 0 && sl > 1u) {
            norm_prefixed_path(d + p + 6, sl, "textures/", t.diffuse, sizeof(t.diffuse));
        }
        p += 6u + sl;
    }
    if (t.diffuse[0]) {
        GROW_ARR(ctx->db->txsts, ctx->db->txst_count, ctx->db->txst_cap, EsmTxstDef);
        ctx->db->txsts[ctx->db->txst_count++] = t;
    }
}

static void parse_ltex(EsmParseCtx *ctx, uint32_t fid, const uint8_t *d, uint32_t len) {
    EsmLtexDef l; memset(&l, 0, sizeof(l)); l.form_id = fid;
    uint32_t p = 0;
    while (p + 6u <= len) {
        uint16_t sl = r16(d + p + 4);
        if (p + 6u + sl > len) break;
        if (memcmp(d + p, "TNAM", 4) == 0 && sl >= 4u) l.txst_form_id = r32(d + p + 6);
        p += 6u + sl;
    }
    GROW_ARR(ctx->db->ltexs, ctx->db->ltex_count, ctx->db->ltex_cap, EsmLtexDef);
    ctx->db->ltexs[ctx->db->ltex_count++] = l;
}

static void parse_base_model(EsmParseCtx *ctx, uint32_t fid, uint16_t kind,
                             const uint8_t *d, uint32_t len) {
    EsmModelBase b; memset(&b, 0, sizeof(b));
    b.form_id = fid; b.ref_kind = kind; b.dlc_bit = ctx->dlc_bit;
    char nifz_first[128] = {0};
    uint32_t p = 0;
    while (p + 6u <= len) {
        uint16_t sl = r16(d + p + 4);
        if (p + 6u + sl > len) break;
        if (memcmp(d + p, "MODL", 4) == 0 && sl > 1u) {
            norm_prefixed_path(d + p + 6, sl, "meshes/", b.modl, sizeof(b.modl));
        } else if (memcmp(d + p, "NIFZ", 4) == 0 && sl > 1u && !nifz_first[0]) {
            /* CREA NIFZ: null-separated mesh filenames in same folder as MODL skeleton */
            copy_zstr(d + p + 6, sl, nifz_first, sizeof(nifz_first));
        } else if (memcmp(d + p, "FULL", 4) == 0 && sl > 1u) {
            copy_zstr(d + p + 6, sl, b.name, sizeof(b.name));
        }
        p += 6u + sl;
    }
    if (kind == FNV2_REF_CREATURE && nifz_first[0] && b.modl[0]) {
        char *sl_pos = strrchr(b.modl, '/');
        if (sl_pos) {
            char dir_buf[160];
            size_t dlen = (size_t)(sl_pos - b.modl);
            if (dlen >= sizeof(dir_buf)) dlen = sizeof(dir_buf) - 1u;
            memcpy(dir_buf, b.modl, dlen); dir_buf[dlen] = '\0';
            char norm_nf[128]; bsa_normalize_path(nifz_first, norm_nf, sizeof(norm_nf));
            char joined[320];
            snprintf(joined, sizeof(joined), "%s/%s", dir_buf, norm_nf);
            memcpy(b.modl, joined, sizeof(b.modl) - 1u);
            b.modl[sizeof(b.modl) - 1u] = '\0';
        }
    }
    GROW_ARR(ctx->db->bases, ctx->db->base_count, ctx->db->base_cap, EsmModelBase);
    ctx->db->bases[ctx->db->base_count++] = b;
}

static uint32_t parse_mods_first_txst(const uint8_t *sub, uint32_t sl, uint8_t *out_slot) {
    if (sl < 12u) return 0u;
    uint32_t cnt = r32(sub);
    uint32_t off = 4u;
    for (uint32_t i = 0; i < cnt && off + 4u <= sl; i++) {
        uint32_t nlen = r32(sub + off); off += 4u;
        if (off + nlen + 8u > sl) break;
        off += nlen;
        uint32_t txst_fid = r32(sub + off);
        uint32_t slot_idx = r32(sub + off + 4u);
        off += 8u;
        if (txst_fid != 0u) {
            if (out_slot) *out_slot = (uint8_t)(slot_idx < FNV2_MAX_SUBMESHES ? slot_idx : 0u);
            return txst_fid;
        }
    }
    return 0u;
}

static void parse_item(EsmParseCtx *ctx, uint32_t fid, uint8_t kind,
                       const uint8_t *d, uint32_t len) {
    EsmItemDef it; memset(&it, 0, sizeof(it));
    it.rec.form_id = fid; it.rec.item_kind = kind; it.dlc_bit = ctx->dlc_bit;
    uint32_t pending_txst = 0u;
    uint32_t p = 0;
    while (p + 6u <= len) {
        uint16_t sl = r16(d + p + 4);
        if (p + 6u + sl > len) break;
        if (memcmp(d + p, "FULL", 4) == 0 && sl > 1u) {
            copy_zstr(d + p + 6, sl, it.rec.name, sizeof(it.rec.name));
        } else if ((memcmp(d + p, "MODL", 4) == 0 || memcmp(d + p, "MOD3", 4) == 0 ||
                    memcmp(d + p, "MOD2", 4) == 0) && sl > 1u && !it.modl[0]) {
            norm_prefixed_path(d + p + 6, sl, "meshes/", it.modl, sizeof(it.modl));
            it.rec.model_id = fnv2_hash_str_ci(it.modl);
        } else if ((memcmp(d + p, "MODS", 4) == 0 || memcmp(d + p, "MO2S", 4) == 0 ||
                    memcmp(d + p, "MO3S", 4) == 0 || memcmp(d + p, "MO4S", 4) == 0) && sl >= 12u) {
            uint8_t sidx = 0u;
            uint32_t t = parse_mods_first_txst(d + p + 6, sl, &sidx);
            if (t && !pending_txst) { pending_txst = t; it.mods_slot_idx = sidx; }
        } else if (memcmp(d + p, "DATA", 4) == 0 && sl >= 8u) {
            it.rec.value = r32(d + p + 6);
            if (sl >= 12u) it.rec.weight = rf32(d + p + 10);
            if (kind == FNV2_ITEM_WEAP && sl >= 14u && p + 20u <= len) it.rec.damage_or_dt = (float)r16(d + p + 18u);
        } else if (memcmp(d + p, "DNAM", 4) == 0 && kind == FNV2_ITEM_ARMO && sl >= 12u && p + 14u <= len) {
            it.rec.damage_or_dt = rf32(d + p + 10u);
        }
        p += 6u + sl;
    }
    it.rec.txst_override_id = pending_txst;
    it.rec.sub_kind = it.mods_slot_idx;
    GROW_ARR(ctx->db->items, ctx->db->item_count, ctx->db->item_cap, EsmItemDef);
    ctx->db->items[ctx->db->item_count++] = it;
}

static void parse_race(EsmParseCtx *ctx, uint32_t fid, const uint8_t *d, uint32_t len) {
    Fnv2RaceRec rc; memset(&rc, 0, sizeof(rc));
    rc.form_id = fid;
    uint32_t p = 0;
    while (p + 6u <= len) {
        uint16_t sl = r16(d + p + 4);
        if (p + 6u + sl > len) break;
        if (memcmp(d + p, "FULL", 4) == 0 && sl > 1u) {
            copy_zstr(d + p + 6, sl, rc.name, sizeof(rc.name));
        } else if (memcmp(d + p, "MODL", 4) == 0 && sl > 1u) {
            char mp[160]; norm_prefixed_path(d + p + 6, sl, "meshes/", mp, sizeof(mp));
            uint32_t mh = fnv2_hash_str_ci(mp);
            if (!rc.head_model) rc.head_model = mh;
            else if (!rc.body_m_model) rc.body_m_model = mh;
            else if (!rc.body_f_model) rc.body_f_model = mh;
        } else if (memcmp(d + p, "ICON", 4) == 0 && sl > 1u && !rc.skin_tex_id) {
            char tp[160]; norm_prefixed_path(d + p + 6, sl, "textures/", tp, sizeof(tp));
            rc.skin_tex_id = fnv2_hash_str_ci(tp);
        }
        p += 6u + sl;
    }
    if (!rc.name[0]) snprintf(rc.name, sizeof(rc.name), "RACE_%08X", fid);
    GROW_ARR(ctx->db->races, ctx->db->race_count, ctx->db->race_cap, Fnv2RaceRec);
    ctx->db->races[ctx->db->race_count++] = rc;
}

static void parse_npc(EsmParseCtx *ctx, uint32_t fid, const uint8_t *d, uint32_t len) {
    Fnv2NpcRec np; memset(&np, 0, sizeof(np));
    np.form_id = fid; np.level = 1u;
    uint32_t p = 0;
    while (p + 6u <= len) {
        uint16_t sl = r16(d + p + 4);
        if (p + 6u + sl > len) break;
        const uint8_t *sd = d + p + 6;
        if (memcmp(d + p, "FULL", 4) == 0 && sl > 1u) {
            copy_zstr(sd, sl, np.name, sizeof(np.name));
        } else if (memcmp(d + p, "RNAM", 4) == 0 && sl >= 4u) {
            np.race_form_id = r32(sd);
        } else if (memcmp(d + p, "VTCK", 4) == 0 && sl >= 4u) {
            np.voice_type_id = (uint8_t)(r32(sd) % FNV2_VOICE_TYPE_COUNT);
        } else if (memcmp(d + p, "SNAM", 4) == 0 && sl >= 4u && !np.faction_id) {
            np.faction_id = r32(sd);
        } else if (memcmp(d + p, "ACBS", 4) == 0 && sl >= 14u) {
            uint32_t fl = r32(sd);
            np.is_female = (fl & 1u) ? 1u : 0u;
            if (fl & 2u) np.flags |= 1u; /* essential */
            uint16_t lv = r16(sd + 12);
            np.level = (uint8_t)(lv > 50u ? 50u : (lv ? lv : 1u));
        } else if (memcmp(d + p, "CNTO", 4) == 0 && sl >= 4u) {
            uint32_t item_fid = r32(sd);
            if (!np.armor_form_id) np.armor_form_id = item_fid;
            else if (!np.weapon_form_id) np.weapon_form_id = item_fid;
        }
        p += 6u + sl;
    }
    if (!np.name[0]) snprintf(np.name, sizeof(np.name), "NPC_%08X", fid);
    GROW_ARR(ctx->db->npcs, ctx->db->npc_count, ctx->db->npc_cap, Fnv2NpcRec);
    ctx->db->npcs[ctx->db->npc_count++] = np;
}

static void parse_cell(EsmParseCtx *ctx, uint32_t fid, const uint8_t *d, uint32_t len) {
    EsmCellDef c; memset(&c, 0, sizeof(c));
    c.hdr.magic = FNV2_MAGIC_PCEL; c.hdr.version = FNV2_FORMAT_VERSION;
    c.hdr.cell_form_id = fid; c.hdr.worldspace_id = ctx->cur_world_id;
    c.dlc_bit = ctx->dlc_bit;
    c.hdr.ambient_abgr = 0xFF9098A4u; c.hdr.fog_abgr = 0xFF8AB4D8u;
    c.hdr.fog_near = 32.0f; c.hdr.fog_far = 88.0f; c.hdr.water_height = -1000.0f;
    snprintf(c.hdr.name, sizeof(c.hdr.name), "CELL_%08X", fid);

    uint32_t p = 0;
    while (p + 6u <= len) {
        uint16_t sl = r16(d + p + 4);
        if (p + 6u + sl > len) break;
        if (memcmp(d + p, "FULL", 4) == 0 && sl > 1u) {
            copy_zstr(d + p + 6, sl, c.hdr.name, sizeof(c.hdr.name));
        } else if (memcmp(d + p, "DATA", 4) == 0 && sl >= 1u) {
            if (d[p + 6] & 1u) c.hdr.flags |= FNV2_CELL_INTERIOR;
            if (d[p + 6] & 2u) c.hdr.flags |= FNV2_CELL_HAS_WATER;
        } else if (memcmp(d + p, "XCLC", 4) == 0 && sl >= 8u) {
            c.hdr.grid_x = (int16_t)(int32_t)r32(d + p + 6);
            c.hdr.grid_y = (int16_t)(int32_t)r32(d + p + 10);
        } else if (memcmp(d + p, "XCLW", 4) == 0 && sl >= 4u) {
            c.hdr.water_height = rf32(d + p + 6) / 64.0f;
            c.hdr.flags |= FNV2_CELL_HAS_WATER;
        }
        p += 6u + sl;
    }
    GROW_ARR(ctx->db->cells, ctx->db->cell_count, ctx->db->cell_cap, EsmCellDef);
    ctx->cur_cell_idx = (int32_t)ctx->db->cell_count;
    ctx->db->cells[ctx->db->cell_count++] = c;
}

static void parse_refr(EsmParseCtx *ctx, uint32_t fid, uint16_t default_kind,
                       const uint8_t *d, uint32_t len) {
    Fnv2CellRef rf; memset(&rf, 0, sizeof(rf));
    rf.form_id = fid; rf.scale = 1.0f; rf.kind = default_kind;
    int is_xmrk = 0;
    uint32_t p = 0;
    while (p + 6u <= len) {
        uint16_t sl = r16(d + p + 4);
        if (p + 6u + sl > len) break;
        if (memcmp(d + p, "NAME", 4) == 0 && sl >= 4u) {
            rf.base_form_id = r32(d + p + 6);
        } else if (memcmp(d + p, "DATA", 4) == 0 && sl >= 24u) {
            rf.pos[0] = rf32(d + p + 6) / 64.0f;
            rf.pos[2] = rf32(d + p + 10) / 64.0f;
            rf.pos[1] = rf32(d + p + 14) / 64.0f;
            rf.rot[0] = rf32(d + p + 18);
            rf.rot[2] = rf32(d + p + 22);
            rf.rot[1] = rf32(d + p + 26);
        } else if (memcmp(d + p, "XSCL", 4) == 0 && sl >= 4u) {
            float sc = rf32(d + p + 6);
            if (sc > 0.05f && sc < 20.0f) rf.scale = sc;
        } else if (memcmp(d + p, "XTEL", 4) == 0 && sl >= 28u) {
            rf.flags |= FNV2_REFF_HAS_XTEL;
            rf.kind = FNV2_REF_DOOR;
            /* Retail XTEL offset 0 stores linked destination DOOR REFR FormID -> resolved post-load! */
            rf.xtel_dest_cell = r32(d + p + 6);
            rf.xtel_dest_pos[0] = rf32(d + p + 10) / 64.0f;
            rf.xtel_dest_pos[2] = rf32(d + p + 14) / 64.0f;
            rf.xtel_dest_pos[1] = rf32(d + p + 18) / 64.0f;
            if (sl >= 28u) rf.xtel_dest_yaw = rf32(d + p + 26);
        } else if (memcmp(d + p, "XLOC", 4) == 0 && sl >= 1u) {
            uint8_t lv = d[p + 6];
            if (lv > 0u) { rf.flags |= FNV2_REFF_LOCKED; rf.lock_level = (lv >= 100u) ? 5u : (uint8_t)((lv / 25u) + 1u); }
        } else if (memcmp(d + p, "XOWN", 4) == 0 && sl >= 4u) {
            rf.flags |= FNV2_REFF_OWNED;
            rf.owner_faction = (uint16_t)(r32(d + p + 6) & 0xFFFFu);
        } else if (memcmp(d + p, "XMRK", 4) == 0) {
            is_xmrk = 1; rf.flags |= FNV2_REFF_MARKER;
        } else if (memcmp(d + p, "FULL", 4) == 0 && sl > 1u) {
            copy_zstr(d + p + 6, sl, rf.label, sizeof(rf.label));
        }
        p += 6u + sl;
    }

    if (is_xmrk && ctx->db->marker_count < FNV2_MAX_MARKERS) {
        Fnv2MarkerRec mk; memset(&mk, 0, sizeof(mk));
        mk.form_id = fid; mk.worldspace_id = ctx->cur_world_id;
        if (ctx->cur_cell_idx >= 0) mk.cell_form_id = ctx->db->cells[ctx->cur_cell_idx].hdr.cell_form_id;
        memcpy(mk.pos, rf.pos, sizeof(mk.pos)); mk.dlc_bit = ctx->dlc_bit;
        snprintf(mk.name, sizeof(mk.name), "%s", rf.label[0] ? rf.label : "Mojave Landmark");
        GROW_ARR(ctx->db->markers, ctx->db->marker_count, ctx->db->marker_cap, Fnv2MarkerRec);
        ctx->db->markers[ctx->db->marker_count++] = mk;
        return;
    }

    if (ctx->cur_cell_idx >= 0 && (uint32_t)ctx->cur_cell_idx < ctx->db->cell_count) {
        EsmCellDef *c = &ctx->db->cells[ctx->cur_cell_idx];
        GROW_ARR(c->refs, c->ref_count, c->ref_cap, Fnv2CellRef);
        c->refs[c->ref_count++] = rf;
        c->hdr.ref_count = c->ref_count;
    }
}

static void parse_land(EsmParseCtx *ctx, const uint8_t *d, uint32_t len) {
    EsmLandCell lc; memset(&lc, 0, sizeof(lc));
    lc.worldspace_id = ctx->cur_world_id; lc.dlc_bit = ctx->dlc_bit;
    lc.water_height = -1000.0f;
    if (ctx->cur_cell_idx >= 0 && (uint32_t)ctx->cur_cell_idx < ctx->db->cell_count) {
        lc.cell_x = ctx->db->cells[ctx->cur_cell_idx].hdr.grid_x;
        lc.cell_y = ctx->db->cells[ctx->cur_cell_idx].hdr.grid_y;
        lc.water_height = ctx->db->cells[ctx->cur_cell_idx].hdr.water_height;
    }
    for (uint32_t i = 0; i < FNV2_LAND_GRID_DIM * FNV2_LAND_GRID_DIM; i++) lc.vcolors[i] = 0xFFFFFFFFu;

    uint32_t p = 0;
    while (p + 6u <= len) {
        uint16_t sl = r16(d + p + 4);
        if (p + 6u + sl > len) break;
        const uint8_t *sd = d + p + 6;
        if (memcmp(d + p, "VHGT", 4) == 0 && sl >= 4u + 1089u) {
            float base_h = rf32(sd) * 8.0f, row_h = base_h;
            for (uint32_t y = 0; y < 33u; y++) {
                float cur_h = row_h;
                for (uint32_t x = 0; x < 33u; x++) {
                    cur_h += (float)((int8_t)sd[4u + y * 33u + x]) * 8.0f;
                    if (x == 0u) row_h = cur_h;
                    lc.heights[y * 33u + x] = cur_h / 64.0f;
                }
            }
        } else if (memcmp(d + p, "VCLR", 4) == 0 && sl >= 1089u * 3u) {
            for (uint32_t i = 0; i < 1089u; i++) {
                lc.vcolors[i] = 0xFF000000u | ((uint32_t)sd[i * 3u + 2u] << 16) |
                                ((uint32_t)sd[i * 3u + 1u] << 8) | (uint32_t)sd[i * 3u];
            }
        } else if ((memcmp(d + p, "ATXT", 4) == 0 || memcmp(d + p, "BTXT", 4) == 0) && sl >= 8u) {
            if (lc.layer_count < 12u) {
                EsmLandLayer *ly = &lc.layers[lc.layer_count++];
                memset(ly, 0, sizeof(*ly));
                ly->ltex_form_id = r32(sd);
                ly->quadrant = sd[4] & 3u;
                ly->layer_idx = (memcmp(d + p, "BTXT", 4) == 0) ? 0u : (uint8_t)(sd[6] + 1u);
                memset(ly->weights, 255, sizeof(ly->weights));
            }
        } else if (memcmp(d + p, "VTXT", 4) == 0 && lc.layer_count > 0u) {
            EsmLandLayer *ly = &lc.layers[lc.layer_count - 1u];
            memset(ly->weights, 0, sizeof(ly->weights));
            for (uint32_t k = 0; k + 8u <= sl; k += 8u) {
                uint16_t pos = r16(sd + k);
                float op = rf32(sd + k + 4);
                if (pos < 289u) {
                    int w = (int)(op * 255.0f + 0.5f);
                    ly->weights[pos] = (uint8_t)(w < 0 ? 0 : (w > 255 ? 255 : w));
                }
            }
        }
        p += 6u + sl;
    }
    GROW_ARR(ctx->db->lands, ctx->db->land_count, ctx->db->land_cap, EsmLandCell);
    ctx->db->lands[ctx->db->land_count++] = lc;
}

static void parse_story_rec(EsmParseCtx *ctx, const char tag[4], uint32_t fid,
                            const uint8_t *d, uint32_t len) {
    uint32_t p = 0;
    if (memcmp(tag, "QUST", 4) == 0) {
        Fnv2QuestRec q; memset(&q, 0, sizeof(q));
        q.form_id = fid; q.dlc_bit = ctx->dlc_bit;
        ctx->cur_quest_id = fid;
        while (p + 6u <= len) {
            uint16_t sl = r16(d + p + 4);
            if (p + 6u + sl > len) break;
            if (memcmp(d + p, "FULL", 4) == 0) copy_zstr(d + p + 6, sl, q.title, sizeof(q.title));
            else if ((memcmp(d + p, "NNAM", 4) == 0 || memcmp(d + p, "CNAM", 4) == 0) && !q.objective[0]) {
                copy_zstr(d + p + 6, sl, q.objective, sizeof(q.objective));
            } else if (memcmp(d + p, "INDX", 4) == 0 && sl >= 2u && q.stage == 0u) q.stage = r16(d + p + 6);
            p += 6u + sl;
        }
        if (q.title[0]) {
            GROW_ARR(ctx->db->quests, ctx->db->quest_count, ctx->db->quest_cap, Fnv2QuestRec);
            ctx->db->quests[ctx->db->quest_count++] = q;
        }
    } else if (memcmp(tag, "DIAL", 4) == 0) {
        ctx->cur_dial_prompt[0] = '\0';
        while (p + 6u <= len) {
            uint16_t sl = r16(d + p + 4);
            if (p + 6u + sl > len) break;
            if (memcmp(d + p, "FULL", 4) == 0) copy_zstr(d + p + 6, sl, ctx->cur_dial_prompt, sizeof(ctx->cur_dial_prompt));
            p += 6u + sl;
        }
    } else if (memcmp(tag, "INFO", 4) == 0) {
        Fnv2DialRec dr; memset(&dr, 0, sizeof(dr));
        dr.info_form_id = fid; dr.quest_form_id = ctx->cur_quest_id; dr.skill_id = 0xFFu;
        snprintf(dr.prompt, sizeof(dr.prompt), "%s", ctx->cur_dial_prompt);
        while (p + 6u <= len) {
            uint16_t sl = r16(d + p + 4);
            if (p + 6u + sl > len) break;
            const uint8_t *sd = d + p + 6;
            if (memcmp(d + p, "QSTI", 4) == 0 && sl >= 4u) dr.quest_form_id = r32(sd);
            else if (memcmp(d + p, "ANAM", 4) == 0 && sl >= 4u) dr.speaker_form_id = r32(sd);
            else if (memcmp(d + p, "TCLT", 4) == 0 && sl >= 4u && !dr.next_topic_id) dr.next_topic_id = r32(sd);
            else if (memcmp(d + p, "NAM1", 4) == 0 && !dr.response[0]) copy_zstr(sd, sl, dr.response, sizeof(dr.response));
            else if (memcmp(d + p, "CTDA", 4) == 0 && sl >= 16u) {
                uint16_t fn = r16(sd + 8); uint32_t param1 = r32(sd + 12);
                if (fn == 72u && !dr.speaker_form_id) dr.speaker_form_id = param1;
                else if (fn == 14u || fn == 277u) {
                    uint8_t sk = map_av_to_skill(param1);
                    if (sk < FNV2_SKILL_COUNT) {
                        dr.skill_id = sk;
                        float cv = rf32(sd + 4);
                        dr.skill_req = (uint8_t)(cv < 0.0f ? 0 : (cv > 100.0f ? 100 : (int)(cv + 0.5f)));
                    }
                }
            }
            p += 6u + sl;
        }
        if (dr.response[0]) {
            GROW_ARR(ctx->db->dials, ctx->db->dial_count, ctx->db->dial_cap, Fnv2DialRec);
            ctx->db->dials[ctx->db->dial_count++] = dr;
        }
    } else if (memcmp(tag, "NOTE", 4) == 0 || memcmp(tag, "TERM", 4) == 0) {
        Fnv2NoteRec nr; memset(&nr, 0, sizeof(nr));
        nr.form_id = fid; nr.dlc_bit = ctx->dlc_bit;
        nr.is_terminal = (memcmp(tag, "TERM", 4) == 0) ? 1u : 0u;
        while (p + 6u <= len) {
            uint16_t sl = r16(d + p + 4);
            if (p + 6u + sl > len) break;
            if (memcmp(d + p, "FULL", 4) == 0) copy_zstr(d + p + 6, sl, nr.title, sizeof(nr.title));
            else if ((memcmp(d + p, "TNAM", 4) == 0 || memcmp(d + p, "DESC", 4) == 0 || memcmp(d + p, "ITXT", 4) == 0) && !nr.body[0]) {
                copy_zstr(d + p + 6, sl, nr.body, sizeof(nr.body));
            }
            p += 6u + sl;
        }
        if (nr.title[0] && nr.body[0]) {
            GROW_ARR(ctx->db->notes, ctx->db->note_count, ctx->db->note_cap, Fnv2NoteRec);
            ctx->db->notes[ctx->db->note_count++] = nr;
        }
    }
}

static void parse_stream(EsmParseCtx *ctx, const uint8_t *buf, uint32_t len, int depth) {
    if (depth > 16) return;
    uint32_t off = 0;
    while (off + 24u <= len) {
        const uint8_t *h = buf + off;
        if (memcmp(h, "GRUP", 4) == 0) {
            uint32_t gsz = r32(h + 4);
            if (gsz < 24u || off + gsz > len) break;
            parse_stream(ctx, buf + off + 24u, gsz - 24u, depth + 1);
            off += gsz;
            continue;
        }
        uint32_t dsz = r32(h + 4), flags = r32(h + 8), fid = r32(h + 12);
        if (off + 24u + dsz > len) break;
        const uint8_t *body = buf + off + 24u;
        uint8_t *decomp = NULL; uint32_t blen = dsz;
        if ((flags & 0x00040000u) && dsz >= 4u) {
            uint32_t usz = r32(body);
            if (usz > 0u && usz <= 16u * 1024u * 1024u) {
                decomp = (uint8_t *)malloc(usz);
                uLongf dl = (uLongf)usz;
                if (decomp && uncompress(decomp, &dl, body + 4u, (uLong)(dsz - 4u)) == Z_OK) {
                    body = decomp; blen = (uint32_t)dl;
                } else { free(decomp); decomp = NULL; blen = 0; }
            }
        }

        if (blen > 0u) {
            if (memcmp(h, "TXST", 4) == 0)      parse_txst(ctx, fid, body, blen);
            else if (memcmp(h, "LTEX", 4) == 0) parse_ltex(ctx, fid, body, blen);
            else if (memcmp(h, "RACE", 4) == 0) parse_race(ctx, fid, body, blen);
            else if (memcmp(h, "NPC_", 4) == 0) parse_npc(ctx, fid, body, blen);
            else if (memcmp(h, "CREA", 4) == 0) parse_base_model(ctx, fid, FNV2_REF_CREATURE, body, blen);
            else if (memcmp(h, "FACT", 4) == 0) { /* tracked via faction FormIDs on NPC_/XOWN */ }
            else if (memcmp(h, "STAT", 4) == 0 || memcmp(h, "MSTT", 4) == 0) parse_base_model(ctx, fid, FNV2_REF_STATIC, body, blen);
            else if (memcmp(h, "DOOR", 4) == 0) parse_base_model(ctx, fid, FNV2_REF_DOOR, body, blen);
            else if (memcmp(h, "CONT", 4) == 0) parse_base_model(ctx, fid, FNV2_REF_CONTAINER, body, blen);
            else if (memcmp(h, "ACTI", 4) == 0) parse_base_model(ctx, fid, FNV2_REF_ACTIVATOR, body, blen);
            else if (memcmp(h, "FURN", 4) == 0) parse_base_model(ctx, fid, FNV2_REF_FURNITURE, body, blen);
            else if (memcmp(h, "ARMO", 4) == 0) parse_item(ctx, fid, FNV2_ITEM_ARMO, body, blen);
            else if (memcmp(h, "WEAP", 4) == 0) parse_item(ctx, fid, FNV2_ITEM_WEAP, body, blen);
            else if (memcmp(h, "AMMO", 4) == 0) parse_item(ctx, fid, FNV2_ITEM_AMMO, body, blen);
            else if (memcmp(h, "ALCH", 4) == 0) parse_item(ctx, fid, FNV2_ITEM_ALCH, body, blen);
            else if (memcmp(h, "MISC", 4) == 0) parse_item(ctx, fid, FNV2_ITEM_MISC, body, blen);
            else if (memcmp(h, "KEYM", 4) == 0) parse_item(ctx, fid, FNV2_ITEM_KEYM, body, blen);
            else if (memcmp(h, "WRLD", 4) == 0) {
                ctx->cur_world_id = fid;
                GROW_ARR(ctx->db->worlds, ctx->db->world_count, ctx->db->world_cap, Fnv2WorldspaceEntry);
                Fnv2WorldspaceEntry *we = &ctx->db->worlds[ctx->db->world_count++];
                memset(we, 0, sizeof(*we)); we->form_id = fid; we->water_height = -1000.0f;
                snprintf(we->name, sizeof(we->name), "WRLD_%08X", fid);
            }
            else if (memcmp(h, "CELL", 4) == 0) parse_cell(ctx, fid, body, blen);
            else if (memcmp(h, "REFR", 4) == 0) parse_refr(ctx, fid, FNV2_REF_STATIC, body, blen);
            else if (memcmp(h, "ACHR", 4) == 0) parse_refr(ctx, fid, FNV2_REF_NPC, body, blen);
            else if (memcmp(h, "ACRE", 4) == 0) parse_refr(ctx, fid, FNV2_REF_CREATURE, body, blen);
            else if (memcmp(h, "LAND", 4) == 0) parse_land(ctx, body, blen);
            else if (memcmp(h, "QUST", 4) == 0 || memcmp(h, "DIAL", 4) == 0 ||
                     memcmp(h, "INFO", 4) == 0 || memcmp(h, "NOTE", 4) == 0 ||
                     memcmp(h, "TERM", 4) == 0) {
                parse_story_rec(ctx, (const char *)h, fid, body, blen);
            }
        }
        free(decomp);
        off += 24u + dsz;
    }
}

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a++) != tolower((unsigned char)*b++)) return 0;
    }
    return *a == '\0' && *b == '\0';
}

static int find_file_ci(const char *dir, const char *target, char *out_path, size_t out_sz) {
    DIR *d = opendir(dir);
    if (!d) return -1;
    struct dirent *ent;
    int found = -1;
    while ((ent = readdir(d)) != NULL) {
        if (ci_eq(ent->d_name, target)) {
            snprintf(out_path, out_sz, "%s/%s", dir, ent->d_name);
            found = 0;
            break;
        }
    }
    closedir(d);
    return found;
}

static int load_single_esm(EsmDatabase *db, const char *path, uint16_t dlc_bit) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz < 24L || sz > 512L * 1024L * 1024L) { fclose(fp); return -1; }
    fseek(fp, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf || fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp); return -1;
    }
    fclose(fp);
    EsmParseCtx ctx; memset(&ctx, 0, sizeof(ctx));
    ctx.db = db; ctx.dlc_bit = dlc_bit; ctx.cur_cell_idx = -1;
    parse_stream(&ctx, buf, (uint32_t)sz, 0);
    free(buf);
    db->dlc_mask |= dlc_bit;
    return 0;
}

typedef struct DoorCellEntry { uint32_t refr_id; uint32_t cell_id; } DoorCellEntry;
static int door_entry_cmp(const void *a, const void *b) {
    uint32_t ka = ((const DoorCellEntry *)a)->refr_id, kb = ((const DoorCellEntry *)b)->refr_id;
    return (ka < kb) ? -1 : ((ka > kb) ? 1 : 0);
}

static uint32_t lookup_door_parent_cell(const DoorCellEntry *map, uint32_t n, uint32_t door_refr) {
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (map[mid].refr_id < door_refr) lo = mid + 1u;
        else if (map[mid].refr_id > door_refr) hi = mid;
        else return map[mid].cell_id;
    }
    return 0u;
}

int esm_load_order(EsmDatabase *db, const char *data_dir) {
    if (!db || !data_dir) return -1;
    memset(db, 0, sizeof(*db));

    static const struct { const char *name; uint16_t bit; } kOrder[6] = {
        { "FalloutNV.esm",         FNV2_DLC_BASE },
        { "DeadMoney.esm",         FNV2_DLC_DEAD_MONEY },
        { "HonestHearts.esm",      FNV2_DLC_HONEST_HEARTS },
        { "OldWorldBlues.esm",     FNV2_DLC_OLD_WORLD },
        { "LonesomeRoad.esm",      FNV2_DLC_LONESOME_ROAD },
        { "GunRunnersArsenal.esm", FNV2_DLC_GRA }
    };
    int loaded = 0;
    for (int i = 0; i < 6; i++) {
        char p[768];
        if (find_file_ci(data_dir, kOrder[i].name, p, sizeof(p)) == 0) {
            if (load_single_esm(db, p, kOrder[i].bit) == 0) loaded++;
        }
    }
    if (loaded == 0) return -1;

    /* 1. Resolve ARMO MODS/MO3S -> TXST diffuse paths cleanly (dangling TXST -> 0!) */
    for (uint32_t i = 0; i < db->item_count; i++) {
        uint32_t tx_fid = db->items[i].rec.txst_override_id;
        if (tx_fid != 0u) {
            const EsmTxstDef *tx = esm_find_txst(db, tx_fid);
            if (tx && tx->diffuse[0]) {
                snprintf(db->items[i].txst_diffuse_path, sizeof(db->items[i].txst_diffuse_path), "%s", tx->diffuse);
                db->items[i].rec.txst_override_id = fnv2_hash_str_ci(tx->diffuse);
            } else {
                db->items[i].rec.txst_override_id = 0u;
                db->items[i].txst_diffuse_path[0] = '\0';
            }
        }
    }

    /* 2. Build sorted REFR FormID -> Parent CELL FormID map to resolve retail XTEL door links! */
    uint32_t total_refs = 0;
    for (uint32_t ci = 0; ci < db->cell_count; ci++) total_refs += db->cells[ci].ref_count;
    DoorCellEntry *door_map = (DoorCellEntry *)malloc((size_t)(total_refs ? total_refs : 1u) * sizeof(DoorCellEntry));
    uint32_t dcnt = 0;
    if (door_map) {
        for (uint32_t ci = 0; ci < db->cell_count; ci++) {
            uint32_t cfid = db->cells[ci].hdr.cell_form_id;
            for (uint32_t ri = 0; ri < db->cells[ci].ref_count; ri++) {
                door_map[dcnt].refr_id = db->cells[ci].refs[ri].form_id;
                door_map[dcnt].cell_id = cfid;
                dcnt++;
            }
        }
        if (dcnt > 1u) qsort(door_map, dcnt, sizeof(DoorCellEntry), door_entry_cmp);
    }

    /* 3. Link REFR/ACHR/ACRE base FormIDs -> model_id, NPC outfit TXST override, and XTEL dest CELL */
    for (uint32_t ci = 0; ci < db->cell_count; ci++) {
        EsmCellDef *c = &db->cells[ci];
        for (uint32_t ri = 0; ri < c->ref_count; ri++) {
            Fnv2CellRef *rf = &c->refs[ri];
            if ((rf->flags & FNV2_REFF_HAS_XTEL) && door_map && rf->xtel_dest_cell != 0u) {
                uint32_t resolved_cell = lookup_door_parent_cell(door_map, dcnt, rf->xtel_dest_cell);
                if (resolved_cell != 0u) rf->xtel_dest_cell = resolved_cell;
            }
            const EsmModelBase *mb = esm_find_base(db, rf->base_form_id);
            if (mb) {
                if (mb->modl[0]) rf->model_id = fnv2_hash_str_ci(mb->modl);
                if (!(rf->flags & FNV2_REFF_HAS_XTEL) && rf->kind == FNV2_REF_STATIC) rf->kind = mb->ref_kind;
                if (!rf->label[0] && mb->name[0]) snprintf(rf->label, sizeof(rf->label), "%.23s", mb->name);
            }
            const Fnv2NpcRec *npc = esm_find_npc(db, rf->base_form_id);
            if (npc) {
                rf->kind = FNV2_REF_NPC;
                if (!rf->label[0]) snprintf(rf->label, sizeof(rf->label), "%.23s", npc->name);
                const EsmItemDef *arm = npc->armor_form_id ? esm_find_item(db, npc->armor_form_id) : NULL;
                if (arm) {
                    if (arm->rec.model_id) rf->model_id = arm->rec.model_id;
                    if (arm->rec.txst_override_id) rf->txst_override_id = arm->rec.txst_override_id;
                }
                if (!rf->model_id && npc->race_form_id) {
                    const Fnv2RaceRec *rc = esm_find_race(db, npc->race_form_id);
                    if (rc) rf->model_id = rc->body_m_model ? rc->body_m_model : rc->head_model;
                }
            }
        }
    }
    free(door_map);
    return 0;
}

const EsmItemDef *esm_find_item(const EsmDatabase *db, uint32_t form_id) {
    if (!db) return NULL;
    for (uint32_t i = 0; i < db->item_count; i++) if (db->items[i].rec.form_id == form_id) return &db->items[i];
    return NULL;
}
const EsmTxstDef *esm_find_txst(const EsmDatabase *db, uint32_t form_id) {
    if (!db) return NULL;
    for (uint32_t i = 0; i < db->txst_count; i++) if (db->txsts[i].form_id == form_id) return &db->txsts[i];
    return NULL;
}
const EsmLtexDef *esm_find_ltex(const EsmDatabase *db, uint32_t form_id) {
    if (!db) return NULL;
    for (uint32_t i = 0; i < db->ltex_count; i++) if (db->ltexs[i].form_id == form_id) return &db->ltexs[i];
    return NULL;
}
const EsmModelBase *esm_find_base(const EsmDatabase *db, uint32_t form_id) {
    if (!db) return NULL;
    for (uint32_t i = 0; i < db->base_count; i++) if (db->bases[i].form_id == form_id) return &db->bases[i];
    return NULL;
}
const Fnv2NpcRec *esm_find_npc(const EsmDatabase *db, uint32_t form_id) {
    if (!db) return NULL;
    for (uint32_t i = 0; i < db->npc_count; i++) if (db->npcs[i].form_id == form_id) return &db->npcs[i];
    return NULL;
}
const Fnv2RaceRec *esm_find_race(const EsmDatabase *db, uint32_t form_id) {
    if (!db) return NULL;
    for (uint32_t i = 0; i < db->race_count; i++) if (db->races[i].form_id == form_id) return &db->races[i];
    return NULL;
}

void esm_database_free(EsmDatabase *db) {
    if (!db) return;
    for (uint32_t i = 0; i < db->cell_count; i++) free(db->cells[i].refs);
    free(db->txsts); free(db->ltexs); free(db->bases); free(db->items);
    free(db->races); free(db->npcs);  free(db->worlds); free(db->cells);
    free(db->lands); free(db->markers); free(db->quests); free(db->dials); free(db->notes);
    memset(db, 0, sizeof(*db));
}
