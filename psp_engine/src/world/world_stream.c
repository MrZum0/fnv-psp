#include "engine_v2.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void world_cell_spawn_actors(EngineV2 *e);
extern void world_cell_scan_interact(EngineV2 *e);

static void rotate_xyz(float x, float y, float z, const float rot[3], float out[3]) {
    float cx = cosf(rot[0]), sx = sinf(rot[0]);
    float cy = cosf(rot[1]), sy = sinf(rot[1]);
    float cz = cosf(rot[2]), sz = sinf(rot[2]);
    /* X (pitch) */
    float y1 = y * cx - z * sx, z1 = y * sx + z * cx, x1 = x;
    /* Z (roll) */
    float x2 = x1 * cz - y1 * sz, y2 = x1 * sz + y1 * cz, z2 = z1;
    /* Y (yaw) */
    out[0] = x2 * cy + z2 * sy;
    out[1] = y2;
    out[2] = -x2 * sy + z2 * cy;
}

static void append_model_col_tris(EngineV2 *e, const Fnv2CellRef *rf) {
    if (!e || !rf || rf->model_id == 0u || e->col_tri_count >= MAX_CELL_COLTRIS) return;
    void *blob = NULL; uint32_t bsz = 0;
    if (pak_vfs_read_record(&e->vfs, FNV2_KIND_MODEL, rf->model_id, &blob, &bsz) != 0) return;
    if (bsz < sizeof(Fnv2ModelHeader)) { free(blob); return; }
    Fnv2ModelHeader mh; memcpy(&mh, blob, sizeof(mh));
    if (mh.magic != FNV2_MAGIC_PMDL || mh.col_tri_count == 0u || mh.col_tri_count > 8192u ||
        mh.submesh_count > FNV2_MAX_SUBMESHES || mh.vertex_count > 32768u || mh.index_count > 98304u) {
        free(blob); return;
    }

    uint64_t sm_sz = (uint64_t)mh.submesh_count * (uint64_t)sizeof(Fnv2Submesh);
    uint64_t v_sz  = (uint64_t)mh.vertex_count * (uint64_t)sizeof(Fnv2Vertex);
    uint64_t i_sz  = (((uint64_t)mh.index_count * 2u) + 3u) & ~3ull;
    uint64_t w_sz  = (uint64_t)mh.skin_weight_count * (uint64_t)sizeof(Fnv2SkinWeight);
    uint64_t c_off = (uint64_t)sizeof(mh) + sm_sz + v_sz + i_sz + w_sz;
    uint64_t c_sz  = (uint64_t)mh.col_tri_count * (uint64_t)sizeof(Fnv2ColTri);
    if (c_off + c_sz > (uint64_t)bsz) { free(blob); return; }

    const Fnv2ColTri *src = (const Fnv2ColTri *)((const uint8_t *)blob + c_off);
    float sc = (rf->scale > 0.05f) ? rf->scale : 1.0f;

    for (uint32_t i = 0; i < mh.col_tri_count && e->col_tri_count < MAX_CELL_COLTRIS; i++) {
        Fnv2ColTri dst;
        for (int k = 0; k < 3; k++) {
            const float *p = (k == 0) ? src[i].v0 : ((k == 1) ? src[i].v1 : src[i].v2);
            float *o       = (k == 0) ? dst.v0    : ((k == 1) ? dst.v1    : dst.v2);
            float rpt[3];
            rotate_xyz(p[0] * sc, p[1] * sc, p[2] * sc, rf->rot, rpt);
            o[0] = rpt[0] + rf->pos[0];
            o[1] = rpt[1] + rf->pos[1];
            o[2] = rpt[2] + rf->pos[2];
        }
        rotate_xyz(src[i].normal[0], src[i].normal[1], src[i].normal[2], rf->rot, dst.normal);
        e->col_tris[e->col_tri_count++] = dst;
    }
    free(blob);
}

static void add_diag_quad(EngineV2 *e,
                          float x0, float y0, float z0, float x1, float y1, float z1,
                          float x2, float y2, float z2, float x3, float y3, float z3,
                          float nx, float ny, float nz) {
    if (e->col_tri_count + 2u > MAX_CELL_COLTRIS) return;
    float p[4][3] = { {x0,y0,z0}, {x1,y1,z1}, {x2,y2,z2}, {x3,y3,z3} };
    for (int t = 0; t < 2; t++) {
        Fnv2ColTri *tr = &e->col_tris[e->col_tri_count++];
        int a = 0, b = (t == 0) ? 1 : 2, c = (t == 0) ? 2 : 3;
        memcpy(tr->v0, p[a], 12); memcpy(tr->v1, p[b], 12); memcpy(tr->v2, p[c], 12);
        tr->normal[0] = nx; tr->normal[1] = ny; tr->normal[2] = nz;
    }
}

/* Built-in concave diagnostic room when EBOOT.PBP launches with zero data/packs/ (#19) */
int world_load_diagnostic_room(EngineV2 *e) {
    if (!e) return -1;
    memset(&e->cell_hdr, 0, sizeof(e->cell_hdr));
    e->cell_hdr.magic = FNV2_MAGIC_PCEL; e->cell_hdr.version = FNV2_FORMAT_VERSION;
    e->cell_hdr.flags = FNV2_CELL_INTERIOR | FNV2_CELL_SELF_TEST;
    e->cell_hdr.cell_form_id = FNV2_FORM_CELL_DOC_MITCHELL;
    e->cell_hdr.fog_abgr = 0xFF342E28u; e->cell_hdr.fog_near = 16.0f; e->cell_hdr.fog_far = 42.0f;
    snprintf(e->cell_hdr.name, sizeof(e->cell_hdr.name), "DIAGNOSTIC ROOM");
    e->current_cell_id = FNV2_FORM_CELL_DOC_MITCHELL;
    e->diagnostic_room_active = 1;
    e->has_land = 0; e->cell_ref_count = 0u; e->col_tri_count = 0u;

    /* 10m x 10m enclosed floor + 4 walls (10+ concave collision triangles) */
    add_diag_quad(e, -5,0,-5,  5,0,-5,  5,0,5,  -5,0,5,  0,1,0);
    add_diag_quad(e, -5,0,5,   5,0,5,   5,3,5,  -5,3,5,  0,0,-1);
    add_diag_quad(e, -5,0,-5, -5,0,5,  -5,3,5,  -5,3,-5, 1,0,0);
    add_diag_quad(e,  5,0,5,   5,0,-5,  5,3,-5,  5,3,5, -1,0,0);
    add_diag_quad(e, -5,0,-5, -1,0,-5, -1,3,-5, -5,3,-5, 0,0,1);
    add_diag_quad(e,  1,0,-5,  5,0,-5,  5,3,-5,  1,3,-5, 0,0,1);

    e->actor_count = 1u;
    memset(&e->actors[0], 0, sizeof(e->actors[0]));
    e->actors[0].active = 1; e->actors[0].form_id = FNV2_FORM_NPC_DOC_MITCHELL;
    e->actors[0].base_form_id = FNV2_FORM_NPC_DOC_MITCHELL;
    e->actors[0].pos[2] = 2.4f; e->actors[0].home_pos[2] = 2.4f;
    e->actors[0].hp = 110.0f; e->actors[0].max_hp = 110.0f;
    snprintf(e->actors[0].name, sizeof(e->actors[0].name), "Doc Mitchell");

    e->player_pos[0] = 0.0f; e->player_pos[1] = 0.0f; e->player_pos[2] = -1.5f;
    e->player_vel[0] = e->player_vel[1] = e->player_vel[2] = 0.0f;
    e->player_yaw = 0.0f; e->player_grounded = 1;
    world_camera_update(e, 0.033f);
    return 0;
}

static void load_land_for_cell(EngineV2 *e) {
    e->has_land = 0;
    if (e->cell_hdr.flags & FNV2_CELL_INTERIOR) return;

    uint32_t keys[2];
    keys[0] = e->cell_hdr.cell_form_id;
    keys[1] = e->cell_hdr.worldspace_id ^
              ((uint32_t)(uint16_t)e->cell_hdr.grid_x << 16) ^
              (uint32_t)(uint16_t)e->cell_hdr.grid_y;
    for (int k = 0; k < 2; k++) {
        void *blob = NULL; uint32_t bsz = 0;
        if (pak_vfs_read_record(&e->vfs, FNV2_KIND_LAND, keys[k], &blob, &bsz) == 0) {
            uint32_t need = (uint32_t)sizeof(Fnv2LandHeader) + FNV2_LAND_GRID_DIM * FNV2_LAND_GRID_DIM * 4u;
            if (bsz >= need) {
                memcpy(&e->land_hdr, blob, sizeof(Fnv2LandHeader));
                memcpy(e->land_heights, (const uint8_t *)blob + sizeof(Fnv2LandHeader),
                       FNV2_LAND_GRID_DIM * FNV2_LAND_GRID_DIM * 4u);
                e->has_land = 1;
            }
            free(blob);
            if (e->has_land) return;
        }
    }
}

int world_enter_cell(EngineV2 *e, uint32_t cell_form_id, const float spawn[3], float yaw) {
    if (!e || cell_form_id == 0u) return -1;
    void *blob = NULL; uint32_t bsz = 0;
    if (pak_vfs_read_record(&e->vfs, FNV2_KIND_CELL, cell_form_id, &blob, &bsz) != 0) return -1;
    if (bsz < sizeof(Fnv2CellHeader)) { free(blob); return -1; }

    Fnv2CellHeader hdr; memcpy(&hdr, blob, sizeof(hdr));
    if (hdr.magic != FNV2_MAGIC_PCEL || hdr.version != FNV2_FORMAT_VERSION) { free(blob); return -1; }

    e->diagnostic_room_active = 0;
    e->cell_hdr = hdr;
    e->current_cell_id = hdr.cell_form_id;
    e->current_world_id = hdr.worldspace_id;
    uint32_t nrefs = hdr.ref_count < MAX_CELL_REFS ? hdr.ref_count : MAX_CELL_REFS;
    uint64_t rneed = (uint64_t)sizeof(hdr) + (uint64_t)nrefs * (uint64_t)sizeof(Fnv2CellRef);
    if (rneed > (uint64_t)bsz) nrefs = (bsz - (uint32_t)sizeof(hdr)) / (uint32_t)sizeof(Fnv2CellRef);
    if (nrefs > 0u) memcpy(e->cell_refs, (const uint8_t *)blob + sizeof(hdr), nrefs * sizeof(Fnv2CellRef));
    e->cell_ref_count = nrefs;
    free(blob);

    /* Wire Rust 3x3 O(1) cell ring planner for exterior streaming (#14) */
    if (!(hdr.flags & FNV2_CELL_INTERIOR)) {
        e->stream_ring_count = fnv_rs_stream_plan((int32_t)hdr.grid_x, (int32_t)hdr.grid_y, e->stream_ring);
    } else {
        e->stream_ring_count = 0u;
    }

    e->col_tri_count = 0u;
    for (uint32_t i = 0; i < e->cell_ref_count; i++) {
        if (e->cell_refs[i].kind == FNV2_REF_STATIC || e->cell_refs[i].kind == FNV2_REF_FURNITURE) {
            append_model_col_tris(e, &e->cell_refs[i]);
        }
    }

    load_land_for_cell(e);
    world_cell_spawn_actors(e);

    if (spawn) memcpy(e->player_pos, spawn, sizeof(e->player_pos));
    else { e->player_pos[0] = 0.0f; e->player_pos[1] = 0.0f; e->player_pos[2] = 0.0f; }
    e->player_vel[0] = e->player_vel[1] = e->player_vel[2] = 0.0f;
    e->player_yaw = yaw;
    e->player_swimming = 0;
    world_camera_update(e, 0.033f);
    return 0;
}

int world_init(EngineV2 *e) {
    if (!e) return -1;
    uint32_t start_cell = e->world_idx.start_cell_id ? e->world_idx.start_cell_id : FNV2_FORM_CELL_DOC_MITCHELL;
    return world_enter_cell(e, start_cell, e->world_idx.start_pos, e->world_idx.start_yaw);
}

int world_trigger_xtel_door(EngineV2 *e, const Fnv2CellRef *door_ref) {
    if (!e || !door_ref || !(door_ref->flags & FNV2_REFF_HAS_XTEL) || door_ref->xtel_dest_cell == 0u) return -1;
    int rc = world_enter_cell(e, door_ref->xtel_dest_cell, door_ref->xtel_dest_pos, door_ref->xtel_dest_yaw);
    if (rc == 0 && e->save_dir[0]) save_v2_write(e, 0);
    return rc;
}

void world_step_frame(EngineV2 *e, float dt) {
    if (!e) return;
    if (e->toast_timer > 0.0f) { e->toast_timer -= dt; if (e->toast_timer < 0.0f) e->toast_timer = 0.0f; }
    if (e->mode == MODE_CUTSCENE) { media_step_cutscene(e, dt); return; }
    if (e->mode != MODE_PLAY) { world_camera_update(e, dt); return; }
    world_advance_time(e, dt / 120.0f);
    world_physics_step(e, dt);
    world_ai_step(e, dt);
    world_cell_scan_interact(e);
    world_camera_update(e, dt);
}
