#include "engine_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Streaming Asset Manager (v0.3.0):
 *  - Loads world_assets.pmap (FormID -> display name + .pmdl path)
 *  - Loads .pmdl meshes & embedded .ptex diffuse textures into LRU VRAM cache
 *  - Manages worldspace atmosphere palettes & fast-travel cell streaming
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

    /* Try loading & uploading the embedded diffuse .ptex referenced inside .pmdl */
#ifdef TARGET_PSP
    if (mh.texture_name[0]) {
        char tp[512];
        snprintf(tp, sizeof(tp), "%s/%s", s->data_dir, mh.texture_name);
        FnvPspTexHeader th;
        uint8_t *px = NULL;
        if (assets_load_ptex_file(tp, &th, &px) == 0) {
            m->tex_slot = engine_gfx_upload_ptex_lru(mh.texture_name, &th, px);
            if (m->tex_slot >= 0) s->manifest.vram_tex_used_bytes += th.data_size;
            free(px);
        }
    }
#endif

    s->manifest.has_custom_pmdl = 1;
    s->manifest.custom_pmdl_verts += mh.vertex_count;
    s->manifest.custom_pmdl_tris += mh.index_count / 3;
    return slot;
}

void assets_apply_cell_atmosphere(EngineState *s, const char *world_name, const char *cell_name) {
    /* ABGR packed for PSP GU */
    s->sky_abgr    = 0xFF6B9EC8u; /* Mojave Afternoon Amber Sky */
    s->fog_abgr    = 0xFF6B9EC8u;
    s->ground_abgr = 0xFF4F82B0u;

    if ((world_name && strstr(world_name, "Sierra")) || (cell_name && strstr(cell_name, "Villa"))) {
        s->sky_abgr    = 0xFF282068u; /* Dead Money Crimson Cloud */
        s->fog_abgr    = 0xFF282068u;
        s->ground_abgr = 0xFF323244u;
    } else if ((world_name && strstr(world_name, "Zion")) || (cell_name && strstr(cell_name, "Sorrows"))) {
        s->sky_abgr    = 0xFFD49E5Au; /* Honest Hearts Bright Canyon Sky */
        s->fog_abgr    = 0xFFC29C6Cu;
        s->ground_abgr = 0xFF4B70A2u;
    } else if ((world_name && strstr(world_name, "Big MT")) || (cell_name && strstr(cell_name, "Think Tank"))) {
        s->sky_abgr    = 0xFF5A2A1Au; /* Old World Blues Electric Night */
        s->fog_abgr    = 0xFF4A251Au;
        s->ground_abgr = 0xFF4A4A52u;
    } else if ((world_name && strstr(world_name, "Divide")) || (cell_name && strstr(cell_name, "Hopeville"))) {
        s->sky_abgr    = 0xFF303846u; /* Lonesome Road Ash Storm */
        s->fog_abgr    = 0xFF2D3644u;
        s->ground_abgr = 0xFF3C4048u;
    }
}

void assets_populate_travel_defaults(EngineState *s) {
    if (s->travel_cell_count > 0) return;
    struct { const char *cell; const char *world; int gx, gy; } defs[6] = {
        { "Goodsprings",       "Mojave Wasteland", -17,  1 },
        { "Villa Piazza",      "Sierra Madre",       0,  0 },
        { "Sorrows Camp",      "Zion Canyon",        2, -1 },
        { "The Think Tank",    "Big MT",             4,  3 },
        { "Hopeville Silo",    "The Divide",        -6, -2 },
        { "Gun Runners Kiosk", "Mojave Arsenal",     3,  7 },
    };
    for (int i = 0; i < 6 && s->travel_cell_count < MAX_FAST_CELLS; i++) {
        FastTravelCell *tc = &s->travel_cells[s->travel_cell_count++];
        memset(tc, 0, sizeof(*tc));
        tc->form_id = (uint32_t)(0x00010000u + i);
        snprintf(tc->name, sizeof(tc->name), "%s", defs[i].cell);
        snprintf(tc->world_name, sizeof(tc->world_name), "%s", defs[i].world);
        tc->grid_x = (int16_t)defs[i].gx;
        tc->grid_y = (int16_t)defs[i].gy;
    }
}

int engine_travel_to_cell(EngineState *s, int travel_idx) {
    if (travel_idx < 0 || travel_idx >= s->travel_cell_count) return -1;
    s->active_travel_idx = travel_idx;
    FastTravelCell *tc = &s->travel_cells[travel_idx];
    snprintf(s->manifest.active_cell, sizeof(s->manifest.active_cell), "%s", tc->name);
    snprintf(s->manifest.active_world, sizeof(s->manifest.active_world), "%s", tc->world_name);
    assets_apply_cell_atmosphere(s, tc->world_name, tc->name);

    /* Reset player gently to cell arrival point */
    s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 8.0f;
    s->cam_yaw = 0.0f;

    /* Try resolving matching real cell_refs.pref entries via world_assets.pmap */
    int matched = 0;
    for (int i = 0; i < s->cell_ref_count && matched < 4; i++) {
        const FnvPspCellRef *cr = &s->cell_refs[i];
        if (cr->cell_form_id != tc->form_id) continue;
        if (cr->kind == FNVPSP_REF_KIND_STATIC) {
            const AssetMapEntryRam *am = assets_lookup_form(s, cr->base_form_id);
            if (am && am->model_path[0]) {
                int mslot = assets_load_pmdl_cached(s, am->model_path);
                if (mslot >= 0 && s->prop_count > 0) {
                    s->props[0].model_idx = mslot;
                    matched++;
                }
            }
        }
    }

    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "FAST TRAVELED: %.22s", tc->name);
    s->vats.banner_timer = 1.6f;
    s->pipboy_open = 0;
    return 0;
}
