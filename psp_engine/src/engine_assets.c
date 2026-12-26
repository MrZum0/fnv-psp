#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/*
 * Streaming Asset & Cell Reference Populator (v0.4.0):
 *  - Looks up FormIDs in world_assets.pmap (STAT, NPC_, CREA, CONT, WEAP, DOOR)
 *  - Dynamically caches up to 24 .pmdl meshes + embedded .ptex diffuse textures
 *  - Instantiates multiple placed cell_refs.pref objects, doors (XTEL), and NPCs
 */

const AssetMapEntryRam *assets_lookup_form(const EngineState *s, uint32_t form_id) {
    for (int i = 0; i < s->asset_map_count; i++) {
        if (s->asset_map[i].form_id == form_id) return &s->asset_map[i];
    }
    return NULL;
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

int assets_load_pmdl_cached(EngineState *s, const char *rel_path) {
    if (!rel_path || !*rel_path) return -1;
    for (int i = 0; i < s->model_count; i++) {
        if (s->models[i].loaded && strcasecmp(s->models[i].rel_path, rel_path) == 0) {
            return i;
        }
    }
    if (s->model_count >= MAX_LOADED_MODELS) return -1;

    char full[512];
    snprintf(full, sizeof(full), "%s/%s", s->data_dir, rel_path);
    FILE *fp = fopen(full, "rb");
    if (!fp) return -1;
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
    fclose(fp);
    if (!ok) { free(v); free(idx); return -1; }

    int slot = s->model_count++;
    LoadedModel *m = &s->models[slot];
    memset(m, 0, sizeof(*m));
    m->loaded = 1;
    snprintf(m->rel_path, sizeof(m->rel_path), "%s", rel_path);
    m->hdr = mh;
    m->verts = v;
    m->indices = idx;
    m->tex_slot = -1;

    if (mh.texture_name[0]) {
        char tp[512];
        FnvPspTexHeader th;
        uint8_t *px = NULL;
        snprintf(tp, sizeof(tp), "%s/%s", s->data_dir, mh.texture_name);
        int loaded_tex = (assets_load_ptex_file(tp, &th, &px) == 0);
        if (!loaded_tex && strncmp(mh.texture_name, "textures/", 9) != 0) {
            snprintf(tp, sizeof(tp), "%s/textures/%s", s->data_dir, mh.texture_name);
            loaded_tex = (assets_load_ptex_file(tp, &th, &px) == 0);
        }
        if (loaded_tex) {
            if (th.format == FNVPSP_PSM_T8 || (th.flags & FNVPSP_PTEX_FLAG_HAS_CLUT)) {
                s->manifest.tex_clut8_count++;
            }
            if (th.mip_levels > 1 || (th.flags & FNVPSP_PTEX_FLAG_MIPMAPPED)) {
                s->manifest.tex_mipmapped_count++;
            }
#ifdef TARGET_PSP
            m->tex_slot = engine_gfx_upload_ptex_lru(mh.texture_name, &th, px);
            if (m->tex_slot >= 0) s->manifest.vram_tex_used_bytes += th.data_size;
#endif
            free(px);
        }
    }

    s->manifest.has_custom_pmdl = 1;
    s->manifest.custom_pmdl_verts += mh.vertex_count;
    s->manifest.custom_pmdl_tris += mh.index_count / 3;
    if (mh.flags & FNVPSP_PMDL_FLAG_CHARACTER) {
        s->manifest.char_models_loaded++;
    }
    return slot;
}

void assets_apply_cell_atmosphere(EngineState *s, const char *world_name, const char *cell_name) {
    if (s->in_interior) {
        if (s->current_interior == INT_THE_TOPS) {
            s->sky_abgr    = 0xFF38281Eu; /* Art-deco warm casino lounge */
            s->fog_abgr    = 0xFF38281Eu;
            s->ground_abgr = 0xFF3A4424u; /* Checkered teal/olive carpet */
        } else if (s->current_interior == INT_VIKKI_VANCE) {
            s->sky_abgr    = 0xFF1F1C36u; /* Vintage crimson parlor */
            s->fog_abgr    = 0xFF1F1C36u;
            s->ground_abgr = 0xFF282E4Cu;
        } else if (s->current_interior == INT_DOC_MITCHELL) {
            s->sky_abgr    = 0xFF28343Eu; /* Warm lamp-lit clinic */
            s->fog_abgr    = 0xFF28343Eu;
            s->ground_abgr = 0xFF3A4C5Cu;
        } else {
            s->sky_abgr    = 0xFF182234u; /* Warm dimly lit Saloon wood interior */
            s->fog_abgr    = 0xFF182234u;
            s->ground_abgr = 0xFF283A52u;
        }
        return;
    }

    s->sky_abgr    = 0xFF6B9EC8u; /* Mojave Afternoon Amber Sky */
    s->fog_abgr    = 0xFF6B9EC8u;
    s->ground_abgr = 0xFF4F82B0u;

    if (s->current_zone == ZONE_STRIP || (cell_name && strstr(cell_name, "Strip"))) {
        s->sky_abgr    = 0xFF3A1B2Au; /* Neon Vegas Twilight Violet */
        s->fog_abgr    = 0xFF361D30u;
        s->ground_abgr = 0xFF38363Cu; /* Strip Asphalt Boulevard */
    } else if (s->current_zone == ZONE_PRIMM || (cell_name && strstr(cell_name, "Primm"))) {
        s->sky_abgr    = 0xFF5D92C4u; /* I-15 Sun-Baked Haze */
        s->fog_abgr    = 0xFF588ABAu;
        s->ground_abgr = 0xFF4B759Cu;
    } else if (s->current_zone == ZONE_NOVAC || (cell_name && strstr(cell_name, "Novac"))) {
        s->sky_abgr    = 0xFF75A8CEu; /* Bright Mojave Noon */
        s->fog_abgr    = 0xFF6B9AC0u;
        s->ground_abgr = 0xFF5684A8u;
    } else if (s->current_zone == ZONE_BOULDER_CITY || (cell_name && strstr(cell_name, "Boulder"))) {
        s->sky_abgr    = 0xFF58758Eu; /* Smoky Boulder Ruins */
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
    struct {
        const char *cell;
        const char *world;
        int gx, gy;
        ZoneId zone;
        uint8_t mx, my;
        uint8_t on_mojave;
    } defs[10] = {
        { "Goodsprings",       "Mojave Wasteland", -17,   1, ZONE_GOODSPRINGS,  20, 64, 1 },
        { "Primm (I-15)",      "Mojave Wasteland", -14, -12, ZONE_PRIMM,        24, 86, 1 },
        { "Novac (Dinky)",     "Mojave Wasteland",  12, -10, ZONE_NOVAC,        74, 72, 1 },
        { "Boulder City",      "Mojave Wasteland",  16,   4, ZONE_BOULDER_CITY, 78, 42, 1 },
        { "New Vegas Strip",   "Mojave Wasteland",   4,  15, ZONE_STRIP,        54, 22, 1 },
        { "Gun Runners Kiosk", "Mojave Wasteland",   7,  13, ZONE_GUN_RUNNERS,  64, 28, 1 },
        { "Villa Piazza",      "Sierra Madre",       0,   0, ZONE_SIERRA_MADRE, 12, 18, 0 },
        { "Sorrows Camp",      "Zion Canyon",        2,  -1, ZONE_ZION,         88, 14, 0 },
        { "The Think Tank",    "Big MT",             4,   3, ZONE_BIG_MT,       14, 90, 0 },
        { "Hopeville Silo",    "The Divide",        -6,  -2, ZONE_DIVIDE,       10, 44, 0 },
    };
    for (int i = 0; i < 10 && s->travel_cell_count < MAX_FAST_CELLS; i++) {
        FastTravelCell *tc = &s->travel_cells[s->travel_cell_count++];
        memset(tc, 0, sizeof(*tc));
        tc->form_id = (uint32_t)(0x00010000u + i);
        snprintf(tc->name, sizeof(tc->name), "%s", defs[i].cell);
        snprintf(tc->world_name, sizeof(tc->world_name), "%s", defs[i].world);
        tc->grid_x = (int16_t)defs[i].gx;
        tc->grid_y = (int16_t)defs[i].gy;
        tc->zone_id = (uint8_t)defs[i].zone;
        tc->map_x = defs[i].mx;
        tc->map_y = defs[i].my;
        tc->on_mojave = defs[i].on_mojave;
    }
}

/*
 * Populate active cell props, doors, and NPCs from real extracted cell_refs.pref + world_assets.pmap.
 * Returns number of real refs bound into the scene.
 */
int assets_populate_cell_from_pref(EngineState *s, uint32_t cell_form_id) {
    if (s->cell_ref_count <= 0) return 0;

    /* Compute centroid & coordinate scale (Gamebryo uses ~64 units/meter when raw > 100) */
    double cx = 0.0, cz = 0.0;
    float max_abs = 0.0f;
    int match_n = 0;
    for (int i = 0; i < s->cell_ref_count; i++) {
        if (cell_form_id != 0 && s->cell_refs[i].cell_form_id != cell_form_id) continue;
        cx += s->cell_refs[i].pos[0];
        cz += s->cell_refs[i].pos[2];
        float ax = fabsf(s->cell_refs[i].pos[0]), az = fabsf(s->cell_refs[i].pos[2]);
        if (ax > max_abs) max_abs = ax;
        if (az > max_abs) max_abs = az;
        match_n++;
    }
    if (match_n == 0) return 0;
    float unit_scale = (max_abs > 120.0f) ? (1.0f / 64.0f) : 1.0f;
    float ox = (max_abs > 120.0f) ? (float)(cx / match_n) : 0.0f;
    float oz = (max_abs > 120.0f) ? (float)(cz / match_n) : 0.0f;

    int bound = 0;
    for (int i = 0; i < s->cell_ref_count; i++) {
        const FnvPspCellRef *cr = &s->cell_refs[i];
        if (cell_form_id != 0 && cr->cell_form_id != cell_form_id) continue;

        float px = (cr->pos[0] - ox) * unit_scale;
        float pz = (cr->pos[2] - oz) * unit_scale;
        if (px < -20.0f) px = -20.0f;
        if (px > 20.0f) px = 20.0f;
        if (pz < -22.0f) pz = -22.0f;
        if (pz > 16.0f) pz = 16.0f;

        const AssetMapEntryRam *am = assets_lookup_form(s, cr->base_form_id);
        char am_name[36];
        am_name[0] = '\0';
        if (am && am->name[0]) {
            strncpy(am_name, am->name, sizeof(am_name) - 1);
            am_name[sizeof(am_name) - 1] = '\0';
        }
        if (cr->kind == FNVPSP_REF_KIND_STATIC) {
            int mslot = (am && am->model_path[0]) ? assets_load_pmdl_cached(s, am->model_path) : -1;
            if (mslot >= 0 && bound == 0 && s->prop_count > 0) {
                s->props[0].model_idx = mslot;
                bound++;
            } else if (mslot >= 0 && s->prop_count < MAX_PROPS) {
                WorldProp *p = &s->props[s->prop_count++];
                memset(p, 0, sizeof(*p));
                p->pos.x = px; p->pos.y = 0.0f; p->pos.z = pz;
                float sc = (cr->scale > 0.2f && cr->scale < 4.0f) ? cr->scale : 1.0f;
                p->scale.x = 3.2f * sc; p->scale.y = 2.6f * sc; p->scale.z = 3.2f * sc;
                p->yaw = cr->rot[1];
                p->color = 0xFF4C6B8Au;
                p->kind = 0;
                p->model_idx = mslot;
                if (am_name[0]) snprintf(p->label, sizeof(p->label), "%.31s", am_name);
                bound++;
            }
        } else if (cr->kind == FNVPSP_REF_KIND_DOOR && s->prop_count < MAX_PROPS) {
            /* Update existing saloon door if nearby or spawn a new interactive XTEL door */
            int updated = 0;
            for (int pi = 0; pi < s->prop_count; pi++) {
                if (s->props[pi].kind == 6 && s->props[pi].dest_cell_id == 0) {
                    s->props[pi].dest_cell_id = cr->dest_form_id;
                    if (am_name[0]) snprintf(s->props[pi].label, sizeof(s->props[pi].label), "%.31s", am_name);
                    updated = 1;
                    bound++;
                    break;
                }
            }
            if (!updated) {
                WorldProp *p = &s->props[s->prop_count++];
                memset(p, 0, sizeof(*p));
                p->pos.x = px; p->pos.y = 0.0f; p->pos.z = pz;
                p->scale.x = 1.2f; p->scale.y = 2.2f; p->scale.z = 0.35f;
                p->yaw = cr->rot[1];
                p->color = 0xFF34567Au;
                p->kind = 6;
                p->model_idx = -1;
                p->dest_cell_id = cr->dest_form_id;
                snprintf(p->label, sizeof(p->label), "%.31s", am_name[0] ? am_name : "INTERIOR DOOR");
                bound++;
            }
        } else if (cr->kind == FNVPSP_REF_KIND_NPC && am_name[0]) {
            /* Label NPC slots with real ESM NPC names if not already present */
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
                e->pos.x = px; e->pos.y = 0.0f; e->pos.z = pz;
                e->home_x = px; e->home_z = pz;
                e->stats.hp = 120; e->stats.hp_max = 120; e->stats.dt = 4;
                e->stats.level = (am && am->stat_a > 0) ? am->stat_a : 2;
                e->model_idx = (am && am->model_path[0]) ? assets_load_pmdl_cached(s, am->model_path) : -1;
                bound++;
            }
        }
    }
    return bound;
}

static int try_load_first_pmdl(EngineState *s, const char *const *candidates, int count) {
    for (int i = 0; i < count; i++) {
        int slot = assets_load_pmdl_cached(s, candidates[i]);
        if (slot >= 0) return slot;
    }
    return -1;
}

void assets_bind_character_models(EngineState *s) {
    if (!s->data_dir[0]) return;

    static const char *const kCourierPaths[] = {
        "meshes/armor/vault21/vault21m.pmdl",
        "meshes/characters/_male/upperbody.pmdl",
        "meshes/characters/courier_vault21.pmdl"
    };
    static const char *const kRaiderPaths[] = {
        "meshes/armor/powderganger/outfitm.pmdl",
        "meshes/armor/raider/raider01m.pmdl",
        "meshes/characters/raider_ganger.pmdl",
        "meshes/characters/_male/upperbody.pmdl"
    };
    static const char *const kSecuritronPaths[] = {
        "meshes/creatures/securitron/securitron.pmdl",
        "meshes/characters/securitron_victor.pmdl"
    };
    static const char *const kBennyPaths[] = {
        "meshes/armor/benny/bennysuitm.pmdl",
        "meshes/characters/benny_suit.pmdl",
        "meshes/characters/courier_vault21.pmdl"
    };

    int m_courier = try_load_first_pmdl(s, kCourierPaths, 3);
    int m_raider  = try_load_first_pmdl(s, kRaiderPaths, 4);
    int m_sec     = try_load_first_pmdl(s, kSecuritronPaths, 2);
    int m_benny   = try_load_first_pmdl(s, kBennyPaths, 3);

    if (m_courier >= 0) s->player_model_idx = m_courier;

    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active) continue;
        /* 1. Try exact NPC_ name match from extracted world_assets.pmap first */
        if (e->model_idx < 0) {
            for (int mi = 0; mi < s->asset_map_count; mi++) {
                if ((memcmp(s->asset_map[mi].rec_type, "NPC_", 4) == 0 ||
                     memcmp(s->asset_map[mi].rec_type, "CREA", 4) == 0) &&
                    s->asset_map[mi].model_path[0] &&
                    s->asset_map[mi].name[0] &&
                    strcasecmp(s->asset_map[mi].name, e->name) == 0) {
                    int mslot = assets_load_pmdl_cached(s, s->asset_map[mi].model_path);
                    if (mslot >= 0) { e->model_idx = mslot; break; }
                }
            }
        }
        /* 2. Archetype character .pmdl fallback (Securitron / Benny / Raider / Humanoid) */
        if (e->model_idx < 0) {
            if (strstr(e->name, "VICTOR") || strstr(e->name, "YES MAN") ||
                strstr(e->name, "SECURITRON") || strstr(e->name, "SLIMM") ||
                strstr(e->name, "VENDORTRON")) {
                e->model_idx = m_sec;
            } else if (strstr(e->name, "BENNY")) {
                e->model_idx = m_benny;
            } else if (e->is_hostile) {
                e->model_idx = (m_raider >= 0) ? m_raider : m_courier;
            } else {
                e->model_idx = m_courier;
            }
        }
    }

    /* Bind architectural building diffuse texture (e.g. saloon_wood.ptex) into VRAM */
    if (s->world_tex_slot < 0) {
        char wp[512];
        snprintf(wp, sizeof(wp), "%s/textures/architecture/saloon_wood.ptex", s->data_dir);
        FnvPspTexHeader th;
        uint8_t *px = NULL;
        if (assets_load_ptex_file(wp, &th, &px) == 0) {
            if (th.format == FNVPSP_PSM_T8 || (th.flags & FNVPSP_PTEX_FLAG_HAS_CLUT)) {
                s->manifest.tex_clut8_count++;
            }
            if (th.mip_levels > 1 || (th.flags & FNVPSP_PTEX_FLAG_MIPMAPPED)) {
                s->manifest.tex_mipmapped_count++;
            }
#ifdef TARGET_PSP
            s->world_tex_slot = engine_gfx_upload_ptex_lru("saloon_wood", &th, px);
            if (s->world_tex_slot >= 0) s->manifest.vram_tex_used_bytes += th.data_size;
#else
            s->world_tex_slot = 1;
#endif
            free(px);
        }
    }
}
