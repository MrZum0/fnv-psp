#include "../psp_engine/src/engine_types.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/*
 * v0.23.2 Regression Suite (TDD RED -> GREEN):
 *  1. Retail Doc Mitchell's House (0x00104C1C) at off-origin Gamebryo coords
 *     with entrance door past MAX_RETAIL_DOORS (128) & >512 clutter refs:
 *     - Spawns Courier 6 inside the room on the real retail floor Y (+2.0m), NOT (0,0,0)!
 *     - Prioritizes ARCH_KIT/DOOR/FURN even when >512 clutter refs precede them!
 *     - world_terrain_height() returns the retail interior floor Y (+2.0m), NOT 0.0f!
 *  2. Retail Interior Camera Tracking:
 *     - Normal 3rd-person camera smoothly follows Courier 6 at retail coords (20m, +2m, 17m -> 30m, +2m, 25m)
 *       WITHOUT clamping to the procedural [-7.55..7.55, 0.45..3.35, -9.05..5.15] box!
 *     - Dialogue camera tracks NPCs at retail coords WITHOUT clamping to the procedural box!
 *     - Camera collision raycast skips enclosing p->is_interior_shell AABBs!
 *     - Procedural interiors (!retail_interior_loaded) STILL keep the procedural room box clamp!
 *  3. Sliver Filter & Empty-Room Fallback:
 *     - Flat retail desks/floors/walls (ey/max_e < 0.28 or min_xz/max_e < 0.08) are NOT rejected as slivers!
 *     - If a retail interior has 0 loaded architecture .pmdl meshes, falls back cleanly so
 *       gfx_should_draw_interior_room_shell() stays 1 (NEVER empty void)!
 *  4. Off-Pivot Frustum Culler AABB & Guard-Band Large-Triangle Subdivision:
 *     - gfx_calc_prop_cull_aabb() incorporates rotated p->col_offset so off-pivot room kits aren't culled!
 *     - Huge 12m single-quad static room meshes are subdivided to <= 220 GB-unit edges (~3.1m) on load
 *       so PSP GE's 4096x4096 guard band NEVER drops floors/ceilings/walls crossing the near plane!
 */

typedef struct {
    char *blob;
    uint32_t blob_len, blob_cap;
    uint32_t *offs;
    uint32_t cnt, cap;
} TestSp;

static uint32_t tsp_add(TestSp *sp, const char *s) {
    if (sp->cnt == sp->cap) {
        sp->cap = sp->cap ? sp->cap * 2 : 64;
        sp->offs = (uint32_t *)realloc(sp->offs, sp->cap * sizeof(uint32_t));
    }
    uint32_t l = (uint32_t)strlen(s) + 1;
    while (sp->blob_len + l > sp->blob_cap) {
        sp->blob_cap = sp->blob_cap ? sp->blob_cap * 2 : 1024;
        sp->blob = (char *)realloc(sp->blob, sp->blob_cap);
    }
    uint32_t id = sp->cnt++;
    sp->offs[id] = sp->blob_len;
    memcpy(sp->blob + sp->blob_len, s, l);
    sp->blob_len += l;
    return id;
}

static void write_box_pmdl(const char *path, float x0, float x1, float y0, float y1, float z0, float z1,
                           uint32_t flags) {
    FnvPspVertex v[24];
    uint16_t idx[36];
    int vi = 0, ii = 0;
    #define AQ(a0,a1,a2, b0,b1,b2, c0,c1,c2, d0,d1,d2, nx,ny,nz) do { \
        int b = vi; \
        v[vi++] = (FnvPspVertex){ 0,0, 0xFFFFFFFFu, nx,ny,nz,0, a0,a1,a2 }; \
        v[vi++] = (FnvPspVertex){ 1,0, 0xFFFFFFFFu, nx,ny,nz,0, b0,b1,b2 }; \
        v[vi++] = (FnvPspVertex){ 1,1, 0xFFFFFFFFu, nx,ny,nz,0, c0,c1,c2 }; \
        v[vi++] = (FnvPspVertex){ 0,1, 0xFFFFFFFFu, nx,ny,nz,0, d0,d1,d2 }; \
        idx[ii++] = (uint16_t)(b+0); idx[ii++] = (uint16_t)(b+1); idx[ii++] = (uint16_t)(b+2); \
        idx[ii++] = (uint16_t)(b+0); idx[ii++] = (uint16_t)(b+2); idx[ii++] = (uint16_t)(b+3); \
    } while (0)
    AQ(x0,y0,z0, x0,y0,z1, x1,y0,z1, x1,y0,z0, 0,127,0);
    AQ(x0,y1,z0, x1,y1,z0, x1,y1,z1, x0,y1,z1, 0,-127,0);
    AQ(x0,y0,z0, x1,y0,z0, x1,y1,z0, x0,y1,z0, 0,0,127);
    AQ(x1,y0,z1, x0,y0,z1, x0,y1,z1, x1,y1,z1, 0,0,-127);
    AQ(x0,y0,z1, x0,y0,z0, x0,y1,z0, x0,y1,z1, 127,0,0);
    AQ(x1,y0,z0, x1,y0,z1, x1,y1,z1, x1,y1,z0, -127,0,0);
    #undef AQ

    FnvPspModelHeader mh;
    memset(&mh, 0, sizeof(mh));
    mh.magic = FNVPSP_MAGIC_PMDL;
    mh.version = FNVPSP_FMT_VERSION;
    mh.vertex_count = 24;
    mh.index_count = 36;
    mh.src_vertex_count = 24;
    mh.src_triangle_count = 12;
    mh.bounds_center[0] = 0.5f * (x0 + x1);
    mh.bounds_center[1] = y0;
    mh.bounds_center[2] = 0.5f * (z0 + z1);
    mh.bounds_radius = 650.0f;
    mh.bounds_min[0] = x0; mh.bounds_min[1] = y0; mh.bounds_min[2] = z0;
    mh.bounds_max[0] = x1; mh.bounds_max[1] = y1; mh.bounds_max[2] = z1;
    mh.flags = FNVPSP_PMDL_FLAG_NORMALS | FNVPSP_PMDL_FLAG_UVS | FNVPSP_PMDL_FLAG_COLORS | flags;
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(&mh, sizeof(mh), 1, fp) == 1);
    assert(fwrite(v, sizeof(FnvPspVertex), 24, fp) == 24);
    assert(fwrite(idx, sizeof(uint16_t), 36, fp) == 36);
    fclose(fp);
}

static void build_retail_doc_fixture(const char *dir, int include_pmdl_files, int include_door) {
    char p[512];
    mkdir(dir, 0755);
    snprintf(p, sizeof(p), "%s/meshes", dir); mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/meshes/architecture", dir); mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/meshes/furniture", dir); mkdir(p, 0755);

    if (include_pmdl_files) {
        /* Large 12m x 3.43m x 12m room shell WITHOUT FNVPSP_PMDL_FLAG_INTERIOR_SHELL ("ranchhouseint") */
        snprintf(p, sizeof(p), "%s/meshes/architecture/ranchhouseint01.pmdl", dir);
        write_box_pmdl(p, -420.0f, 420.0f, 0.0f, 240.0f, -420.0f, 420.0f, 0u);
        /* Flat clinic desk (height 56, width 220 -> ey/max_e = 0.25 < 0.28!) */
        snprintf(p, sizeof(p), "%s/meshes/furniture/clinic_desk.pmdl", dir);
        write_box_pmdl(p, -110.0f, 110.0f, 0.0f, 56.0f, -60.0f, 60.0f, 0u);
        /* Thin wall panel (thickness 12, width 256 -> min_xz/max_e = 0.047 < 0.08!) */
        snprintf(p, sizeof(p), "%s/meshes/architecture/ranch_wall_panel.pmdl", dir);
        write_box_pmdl(p, -128.0f, 128.0f, 0.0f, 240.0f, -6.0f, 6.0f, 0u);
    }

    TestSp sp;
    memset(&sp, 0, sizeof(sp));
    uint32_t s_cell = tsp_add(&sp, "Doc Mitchell's House");
    uint32_t s_room = tsp_add(&sp, "Ranch House Int");
    uint32_t s_rmp  = tsp_add(&sp, "meshes/architecture/ranchhouseint01.pmdl");
    uint32_t s_desk = tsp_add(&sp, "Clinic Desk");
    uint32_t s_dmp  = tsp_add(&sp, "meshes/furniture/clinic_desk.pmdl");
    uint32_t s_wall = tsp_add(&sp, "Wall Panel");
    uint32_t s_wmp  = tsp_add(&sp, "meshes/architecture/ranch_wall_panel.pmdl");
    uint32_t s_clut = tsp_add(&sp, "Tin Can");
    uint32_t s_exit = tsp_add(&sp, "Goodsprings");

    snprintf(p, sizeof(p), "%s/strings.ptxt", dir);
    FILE *fp = fopen(p, "wb");
    FnvPspPtxtHeader th = { FNVPSP_MAGIC_PTXT, FNVPSP_FMT_VERSION, sp.cnt, sp.blob_len };
    fwrite(&th, sizeof(th), 1, fp);
    fwrite(sp.offs, sizeof(uint32_t), sp.cnt, fp);
    fwrite(sp.blob, 1, sp.blob_len, fp);
    fclose(fp);

    snprintf(p, sizeof(p), "%s/world_index.pidx", dir);
    fp = fopen(p, "wb");
    FnvPspPidxHeader ih; memset(&ih, 0, sizeof(ih));
    ih.magic = FNVPSP_MAGIC_PIDX; ih.version = FNVPSP_FMT_VERSION;
    ih.cell_count = 1;
    fwrite(&ih, sizeof(ih), 1, fp);
    FnvPspPidxCell cell = { 0x00104C1Cu, 0u, 0, 0, 603, FNVPSP_CELL_FLAG_INTERIOR, s_cell, s_cell };
    fwrite(&cell, sizeof(cell), 1, fp);
    fclose(fp);

    snprintf(p, sizeof(p), "%s/world_assets.pmap", dir);
    fp = fopen(p, "wb");
    FnvPspPmapHeader mh = { FNVPSP_MAGIC_PMAP, FNVPSP_FMT_VERSION, 4, 0 };
    fwrite(&mh, sizeof(mh), 1, fp);
    FnvPspAssetMapEntry am[4];
    memset(am, 0, sizeof(am));
    am[0].form_id = 0x00030001u; memcpy(am[0].rec_type, "STAT", 4);
    am[0].name_str_id = s_room; am[0].model_str_id = s_rmp;
    am[1].form_id = 0x00030002u; memcpy(am[1].rec_type, "FURN", 4);
    am[1].name_str_id = s_desk; am[1].model_str_id = s_dmp;
    am[2].form_id = 0x00030003u; memcpy(am[2].rec_type, "STAT", 4);
    am[2].name_str_id = s_wall; am[2].model_str_id = s_wmp;
    am[3].form_id = 0x00030004u; memcpy(am[3].rec_type, "MISC", 4);
    am[3].name_str_id = s_clut; am[3].model_str_id = UINT32_MAX;
    for (int i = 0; i < 4; i++) {
        am[i].txst_diffuse_str_id = am[i].head_str_id = am[i].hair_str_id = am[i].hat_str_id = UINT32_MAX;
    }
    fwrite(am, sizeof(am), 1, fp);
    fclose(fp);

    /* 600 low-priority clutter refs BEFORE the 3 high-priority room/desk/wall refs (> MAX_PROPS=512!) */
    const uint32_t total_refs = 603;
    FnvPspCellRef *refs = (FnvPspCellRef *)calloc(total_refs, sizeof(FnvPspCellRef));
    for (uint32_t i = 0; i < 600; i++) {
        refs[i].ref_form_id = 0x00105000u + i;
        refs[i].base_form_id = 0x00030004u;
        refs[i].cell_form_id = 0x00104C1Cu;
        refs[i].kind = FNVPSP_REF_KIND_CLUTTER;
        refs[i].scale = 1.0f;
        refs[i].pos[0] = 1400.0f; refs[i].pos[1] = -1050.0f; refs[i].pos[2] = 140.0f;
    }
    /* High-priority refs sit AFTER index 600 (past MAX_PROPS=512)! */
    refs[600].ref_form_id = 0x00106001u; refs[600].base_form_id = 0x00030001u; refs[600].cell_form_id = 0x00104C1Cu;
    refs[600].kind = FNVPSP_REF_KIND_ARCH_KIT; refs[600].scale = 1.0f;
    refs[600].pos[0] = 1400.0f; refs[600].pos[1] = -1050.0f; refs[600].pos[2] = 140.0f; /* PSP (20.0, +2.0, +15.0) */
    refs[601].ref_form_id = 0x00106002u; refs[601].base_form_id = 0x00030002u; refs[601].cell_form_id = 0x00104C1Cu;
    refs[601].kind = FNVPSP_REF_KIND_FURN; refs[601].scale = 1.0f;
    refs[601].pos[0] = 1400.0f; refs[601].pos[1] = -840.0f; refs[601].pos[2] = 140.0f; /* PSP (20.0, +2.0, +12.0) */
    refs[602].ref_form_id = 0x00106003u; refs[602].base_form_id = 0x00030003u; refs[602].cell_form_id = 0x00104C1Cu;
    refs[602].kind = FNVPSP_REF_KIND_ARCH_KIT; refs[602].scale = 1.0f;
    refs[602].pos[0] = 1540.0f; refs[602].pos[1] = -1050.0f; refs[602].pos[2] = 140.0f;

    snprintf(p, sizeof(p), "%s/cell_refs.pref", dir);
    fp = fopen(p, "wb");
    FnvPspPrefHeader rh; memset(&rh, 0, sizeof(rh));
    rh.magic = FNVPSP_MAGIC_PREF; rh.version = FNVPSP_FMT_VERSION;
    rh.ref_count = total_refs; rh.span_count = 1;
    rh.span_offset = (uint32_t)sizeof(FnvPspPrefHeader);
    rh.refs_offset = (uint32_t)(sizeof(FnvPspPrefHeader) + sizeof(FnvPspCellSpan));
    FnvPspCellSpan span; memset(&span, 0, sizeof(span));
    span.cell_form_id = 0x00104C1Cu; span.first_ref_idx = 0; span.ref_count = total_refs;
    span.flags = FNVPSP_CELL_FLAG_INTERIOR;
    fwrite(&rh, sizeof(rh), 1, fp);
    fwrite(&span, sizeof(span), 1, fp);
    fwrite(refs, sizeof(FnvPspCellRef), total_refs, fp);
    fclose(fp);
    free(refs);

    /* world_doors.pdr: 150 dummy doors + Doc Mitchell door at index 150 (> MAX_RETAIL_DOORS=128!) */
    snprintf(p, sizeof(p), "%s/world_doors.pdr", dir);
    fp = fopen(p, "wb");
    uint32_t dcnt = include_door ? 151u : 150u;
    FnvPspPdrHeader dh = { FNVPSP_MAGIC_PDR, FNVPSP_FMT_VERSION, dcnt, 0 };
    fwrite(&dh, sizeof(dh), 1, fp);
    for (uint32_t i = 0; i < 150u; i++) {
        FnvPspTeleportDoor d; memset(&d, 0, sizeof(d));
        d.src_ref_form_id = 0x00010000u + i;
        d.src_cell_form_id = 0x00010001u;
        d.dst_cell_form_id = 0x00090000u + i;
        d.dst_is_interior = 1;
        d.dst_name_str_id = s_exit;
        fwrite(&d, sizeof(d), 1, fp);
    }
    if (include_door) {
        FnvPspTeleportDoor dm; memset(&dm, 0, sizeof(dm));
        dm.src_ref_form_id = 0x00104E00u;
        dm.src_cell_form_id = 0x000DA726u;
        dm.dst_cell_form_id = 0x00104C1Cu;
        dm.dst_pos[0] = 1400.0f; dm.dst_pos[1] = -1190.0f; dm.dst_pos[2] = 140.0f; /* PSP (20.0, +2.0, +17.0) */
        dm.dst_yaw = 0.0f;
        dm.dst_is_interior = 1;
        dm.dst_name_str_id = s_cell;
        fwrite(&dm, sizeof(dm), 1, fp);
    }
    fclose(fp);
    free(sp.blob);
    free(sp.offs);
}

static void test_retail_doc_spawn_priority_and_floor_y(void) {
    const char *dir = "/tmp/fnv_v232_doc_retail";
    build_retail_doc_fixture(dir, 1, 1);

    static EngineState s;
    engine_init_defaults(&s);
    engine_load_data_assets(&s, dir);

    /* 1. Retail Doc Mitchell's House loaded & spawned ARCH_KIT even behind 600 clutter refs! */
    assert(s.in_interior == 1);
    assert(s.retail_interior_loaded == 1);
    assert(s.active_cell_form_id == 0x00104C1Cu);

    int found_room = 0, found_desk = 0, found_wall = 0;
    for (int i = 0; i < s.prop_count; i++) {
        const WorldProp *p = &s.props[i];
        if (strcmp(p->label, "Ranch House Int") == 0) {
            found_room = 1;
            assert(p->model_idx >= 0);
            assert(s.models[p->model_idx].is_sliver == 0);
            /* Large 12m single-quad room faces MUST be subdivided into <= 220 GB-unit edges! */
            assert(s.models[p->model_idx].flat_verts != NULL);
            assert(s.models[p->model_idx].flat_vert_count > 36u);
            for (uint32_t t = 0; t + 2 < s.models[p->model_idx].flat_vert_count; t += 3) {
                const FnvPspVertex *a = &s.models[p->model_idx].flat_verts[t];
                const FnvPspVertex *b = &s.models[p->model_idx].flat_verts[t + 1];
                const FnvPspVertex *c = &s.models[p->model_idx].flat_verts[t + 2];
                float e0 = hypotf(a->x - b->x, hypotf(a->y - b->y, a->z - b->z));
                float e1 = hypotf(b->x - c->x, hypotf(b->y - c->y, b->z - c->z));
                float e2 = hypotf(c->x - a->x, hypotf(c->y - a->y, c->z - a->z));
                assert(e0 <= 260.0f && e1 <= 260.0f && e2 <= 260.0f);
            }
        } else if (strcmp(p->label, "Clinic Desk") == 0) {
            found_desk = 1;
            assert(p->model_idx >= 0);
            assert(s.models[p->model_idx].is_sliver == 0);
        } else if (strcmp(p->label, "Wall Panel") == 0) {
            found_wall = 1;
            assert(p->model_idx >= 0);
            assert(s.models[p->model_idx].is_sliver == 0);
        }
    }
    assert(found_room == 1);
    assert(found_desk == 1);
    assert(found_wall == 1);

    /* 2. Spawned at door destination (20.0, +2.0, +17.0), NOT (0,0,0), even though door is at index 150! */
    assert(fabsf(s.player_pos.x - 20.0f) < 0.2f);
    assert(fabsf(s.player_pos.y -  2.0f) < 0.2f);
    assert(fabsf(s.player_pos.z - 17.0f) < 0.2f);

    /* 3. Stepping simulation keeps Courier 6 & Doc Mitchell on floor Y = +2.0m (NOT dropped to 0.0m)! */
    s.mode = MODE_PLAY;
    InputState in;
    memset(&in, 0, sizeof(in));
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(fabsf(world_terrain_height(&s, s.player_pos.x, s.player_pos.z) - 2.0f) < 0.1f);
    assert(fabsf(s.player_pos.y - 2.0f) < 0.1f);
    assert(s.enemy_count >= 1);
    assert(fabsf(s.enemies[0].pos.y - 2.0f) < 0.1f);

    /* 4. Camera MUST follow Courier 6 inside retail interior (NOT clamped to [-7.55..7.55, 0.45..3.35, -9.05..5.15])! */
    float cam_dist = engine_dist3(s.cam_eye, s.player_pos);
    assert(cam_dist >= 1.5f && cam_dist <= 4.5f);
    assert(s.cam_eye.x > 18.0f && s.cam_eye.z > 16.0f && s.cam_eye.y > 3.0f);

    /* Walk forward & sideways across the retail interior and confirm camera tracks every step! */
    in.move_y = 1.0f;
    in.move_x = 0.5f;
    for (int f = 0; f < 30; f++) {
        engine_step_simulation(&s, &in, 1.0f / 30.0f);
    }
    float cam_dist_after = engine_dist3(s.cam_eye, s.player_pos);
    assert(cam_dist_after >= 1.5f && cam_dist_after <= 4.5f);
    assert(fabsf(s.cam_eye.x - s.player_pos.x) < 3.8f);
    assert(fabsf(s.cam_eye.z - s.player_pos.z) < 4.0f);

    /* 5. Dialogue camera inside retail interior MUST also track speaker at (20, 2, 14.5), NOT clamp to [-7.55..7.55]! */
    s.dialogue.active = 1;
    s.dialogue.actor_idx = 0;
    s.cam_inited = 0;
    memset(&in, 0, sizeof(in));
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    float dlg_dist = engine_dist3(s.cam_eye, s.enemies[0].pos);
    assert(dlg_dist >= 1.2f && dlg_dist <= 3.5f);
    assert(s.cam_eye.x > 16.0f && s.cam_eye.z > 10.0f);

    engine_free_assets(&s);
    printf("PASS: test_retail_doc_spawn_priority_and_floor_y\n");
}

static void test_retail_interior_without_door_derives_inside_room_spawn(void) {
    const char *dir = "/tmp/fnv_v232_doc_nodoor";
    build_retail_doc_fixture(dir, 1, 0);

    static EngineState s;
    engine_init_defaults(&s);
    engine_load_data_assets(&s, dir);

    assert(s.retail_interior_loaded == 1);
    /* Even with NO door pointing to 0x00104C1C, Courier 6 MUST spawn inside the room near (20, 2, 15)! */
    assert(fabsf(s.player_pos.x - 20.0f) < 6.0f);
    assert(fabsf(s.player_pos.y -  2.0f) < 0.5f);
    assert(fabsf(s.player_pos.z - 15.0f) < 6.0f);

    engine_free_assets(&s);
    printf("PASS: test_retail_interior_without_door_derives_inside_room_spawn\n");
}

static void test_missing_pmdl_falls_back_to_visible_procedural_room(void) {
    const char *dir = "/tmp/fnv_v232_doc_nopmdl";
    build_retail_doc_fixture(dir, 0, 1);

    static EngineState s;
    engine_init_defaults(&s);
    engine_load_data_assets(&s, dir);

    /* When 0 room .pmdl files actually loaded, NEVER leave Doc Mitchell's House an empty void! */
    assert(s.in_interior == 1);
    assert(s.retail_interior_missing_arch == 1);
    assert(gfx_should_draw_interior_room_shell(&s) == 1);
    assert(fabsf(s.interior_shell_origin.x - s.player_pos.x) < 0.2f);
    assert(fabsf(s.interior_shell_origin.y - s.player_pos.y) < 0.2f);

    /* Procedural interior (!retail_interior_loaded) STILL clamps camera cleanly inside [-7.55..7.55, 0.45..3.35, -9.05..5.15]! */
    engine_free_assets(&s);
    engine_init_defaults(&s);
    assert(s.in_interior == 1 && s.retail_interior_loaded == 0);
    s.mode = MODE_PLAY;
    s.player_pos = (Vec3){ 7.0f, 0.0f, 4.8f };
    s.cam_yaw = 0.0f;
    s.cam_inited = 0;
    InputState in;
    memset(&in, 0, sizeof(in));
    engine_step_simulation(&s, &in, 1.0f / 30.0f);
    assert(s.cam_eye.x <= 7.56f && s.cam_eye.z <= 5.16f);

    engine_free_assets(&s);
    printf("PASS: test_missing_pmdl_falls_back_to_visible_procedural_room\n");
}

static void test_off_pivot_prop_cull_aabb_and_shell_los(void) {
    WorldProp p;
    memset(&p, 0, sizeof(p));
    p.pos = (Vec3){ 0.0f, 2.0f, 0.0f };
    p.scale = (Vec3){ 8.0f, 3.5f, 8.0f };
    p.col_offset = (Vec3){ 12.0f, -1.0f, -10.0f }; /* Pivot 15m away from mesh geometry! */
    p.yaw = 0.0f;
    p.kind = 0;
    p.is_interior_shell = 1u;

    RsAabbItem box;
    gfx_calc_prop_cull_aabb(&p, &box);
    /* Must enclose actual shifted geometry [8..16, 1..4.5, -14..-6], NOT origin [-4..4, 1.5..5.5, -4..4]! */
    assert(box.min_x <= 8.01f && box.max_x >= 15.99f);
    assert(box.min_y <= 1.01f && box.max_y >= 4.49f);
    assert(box.min_z <= -13.99f && box.max_z >= -6.01f);

    /* Enclosing interior room shell AABB must NEVER block LOS inside the room! */
    Vec3 a = { 10.0f, 2.5f, -10.0f };
    Vec3 b = { 14.0f, 2.5f, -10.0f };
    assert(physics_has_los(a, b, &p, 1) == 1);

    printf("PASS: test_off_pivot_prop_cull_aabb_and_shell_los\n");
}

int main(void) {
    test_retail_doc_spawn_priority_and_floor_y();
    test_retail_interior_without_door_derives_inside_room_spawn();
    test_missing_pmdl_falls_back_to_visible_procedural_room();
    test_off_pivot_prop_cull_aabb_and_shell_los();
    printf("ALL v0.23.2 INTERIOR & CAMERA REGRESSION TESTS PASSED!\n");
    return 0;
}
