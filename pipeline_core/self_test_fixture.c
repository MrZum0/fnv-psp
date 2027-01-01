#include "pipeline_v2.h"
#include "fnv_decomp_bridge.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR_P(p) _mkdir(p)
#else
#define MKDIR_P(p) mkdir((p), 0755)
#endif

static void mk_quad(Fnv2Vertex *v, uint16_t *idx, uint32_t *vc, uint32_t *ic,
                    Fnv2ColTri *ct, uint32_t *cc,
                    float x0, float y0, float z0, float x1, float y1, float z1,
                    float x2, float y2, float z2, float x3, float y3, float z3,
                    float nx, float ny, float nz, uint32_t col, float umax, float vmax) {
    uint16_t b = (uint16_t)(*vc);
    float pts[4][3] = { {x0,y0,z0}, {x1,y1,z1}, {x2,y2,z2}, {x3,y3,z3} };
    float uvs[4][2] = { {0,0}, {umax,0}, {umax,vmax}, {0,vmax} };
    for (int i = 0; i < 4; i++) {
        v[b + i].u = uvs[i][0]; v[b + i].v = uvs[i][1];
        v[b + i].color = col;
        v[b + i].nx = (int8_t)(nx * 127.0f); v[b + i].ny = (int8_t)(ny * 127.0f); v[b + i].nz = (int8_t)(nz * 127.0f);
        v[b + i].pad = 0;
        v[b + i].x = pts[i][0]; v[b + i].y = pts[i][1]; v[b + i].z = pts[i][2];
    }
    *vc += 4u;
    uint16_t q[6] = { (uint16_t)(b), (uint16_t)(b+1), (uint16_t)(b+2),
                      (uint16_t)(b), (uint16_t)(b+2), (uint16_t)(b+3) };
    memcpy(idx + *ic, q, sizeof(q));
    *ic += 6u;
    if (ct && cc) {
        for (int t = 0; t < 2; t++) {
            Fnv2ColTri *tr = &ct[(*cc)++];
            int i0 = t == 0 ? 0 : 0, i1 = t == 0 ? 1 : 2, i2 = t == 0 ? 2 : 3;
            memcpy(tr->v0, pts[i0], 12); memcpy(tr->v1, pts[i1], 12); memcpy(tr->v2, pts[i2], 12);
            tr->normal[0] = nx; tr->normal[1] = ny; tr->normal[2] = nz;
        }
    }
}

/* Build a clean concave interior shell (Doc Mitchell's House self-test shell with open south doorway!) */
static void build_concave_room_model(uint32_t model_id, uint32_t wall_tex, uint32_t floor_tex,
                                     CompiledModel *out) {
    memset(out, 0, sizeof(*out));
    out->hdr.magic = FNV2_MAGIC_PMDL; out->hdr.version = FNV2_FORMAT_VERSION;
    out->hdr.model_id = model_id; out->hdr.flags = FNV2_PMDL_HAS_COLTRIS;
    out->verts = (Fnv2Vertex *)calloc(64, sizeof(Fnv2Vertex));
    out->indices = (uint16_t *)calloc(96, sizeof(uint16_t));
    out->col_tris = (Fnv2ColTri *)calloc(32, sizeof(Fnv2ColTri));
    uint32_t vc = 0, ic = 0, cc = 0;

    /* Submesh 0: Floor (10m x 10m at y=0) */
    mk_quad(out->verts, out->indices, &vc, &ic, out->col_tris, &cc,
            -5.0f, 0.0f, -5.0f,  5.0f, 0.0f, -5.0f,  5.0f, 0.0f, 5.0f,  -5.0f, 0.0f, 5.0f,
            0.0f, 1.0f, 0.0f, 0xFFE8DCC8u, 4.0f, 4.0f);
    out->submeshes[0].first_idx = 0u; out->submeshes[0].idx_count = ic;
    out->submeshes[0].tex_id = floor_tex;

    /* Submesh 1: North/East/West walls + South wall with a 2.2m open doorway at x in [-1.1, +1.1]! */
    uint32_t sm1_start = ic;
    /* North wall (z = +5, normal -Z) */
    mk_quad(out->verts, out->indices, &vc, &ic, out->col_tris, &cc,
            -5.0f, 0.0f, 5.0f,  5.0f, 0.0f, 5.0f,  5.0f, 3.2f, 5.0f,  -5.0f, 3.2f, 5.0f,
            0.0f, 0.0f, -1.0f, 0xFFE4D8C4u, 4.0f, 1.5f);
    /* West wall (x = -5, normal +X) */
    mk_quad(out->verts, out->indices, &vc, &ic, out->col_tris, &cc,
            -5.0f, 0.0f, -5.0f, -5.0f, 0.0f, 5.0f, -5.0f, 3.2f, 5.0f, -5.0f, 3.2f, -5.0f,
            1.0f, 0.0f, 0.0f, 0xFFD8CCB8u, 4.0f, 1.5f);
    /* East wall (x = +5, normal -X) */
    mk_quad(out->verts, out->indices, &vc, &ic, out->col_tris, &cc,
            5.0f, 0.0f, 5.0f,  5.0f, 0.0f, -5.0f,  5.0f, 3.2f, -5.0f,  5.0f, 3.2f, 5.0f,
            -1.0f, 0.0f, 0.0f, 0xFFD8CCB8u, 4.0f, 1.5f);
    /* South wall left segment (x in [-5, -1.1], z = -5, normal +Z) */
    mk_quad(out->verts, out->indices, &vc, &ic, out->col_tris, &cc,
            -5.0f, 0.0f, -5.0f, -1.1f, 0.0f, -5.0f, -1.1f, 3.2f, -5.0f, -5.0f, 3.2f, -5.0f,
            0.0f, 0.0f, 1.0f, 0xFFE0D4C0u, 2.0f, 1.5f);
    /* South wall right segment (x in [+1.1, +5], z = -5, normal +Z) */
    mk_quad(out->verts, out->indices, &vc, &ic, out->col_tris, &cc,
            1.1f, 0.0f, -5.0f,  5.0f, 0.0f, -5.0f,  5.0f, 3.2f, -5.0f,  1.1f, 3.2f, -5.0f,
            0.0f, 0.0f, 1.0f, 0xFFE0D4C0u, 2.0f, 1.5f);
    /* Ceiling (y = 3.2) */
    mk_quad(out->verts, out->indices, &vc, &ic, NULL, NULL,
            -5.0f, 3.2f, 5.0f,  5.0f, 3.2f, 5.0f,  5.0f, 3.2f, -5.0f,  -5.0f, 3.2f, -5.0f,
            0.0f, -1.0f, 0.0f, 0xFFC0B098u, 4.0f, 4.0f);
    out->submeshes[1].first_idx = sm1_start; out->submeshes[1].idx_count = ic - sm1_start;
    out->submeshes[1].tex_id = wall_tex;

    out->hdr.submesh_count = 2u; out->hdr.vertex_count = vc;
    out->hdr.index_count = ic; out->hdr.col_tri_count = cc;
    out->hdr.bbox_min[0] = -5.0f; out->hdr.bbox_min[1] = 0.0f; out->hdr.bbox_min[2] = -5.0f;
    out->hdr.bbox_max[0] =  5.0f; out->hdr.bbox_max[1] = 3.2f; out->hdr.bbox_max[2] =  5.0f;
}

/* Build a clean skinned humanoid fixture model (Vault 21 proportions, 12-bone weights) */
static void build_rigged_humanoid_model(uint32_t model_id, uint32_t tex_id, CompiledModel *out) {
    memset(out, 0, sizeof(*out));
    out->hdr.magic = FNV2_MAGIC_PMDL; out->hdr.version = FNV2_FORMAT_VERSION;
    out->hdr.model_id = model_id; out->hdr.flags = FNV2_PMDL_SKINNED;
    out->hdr.bone_count = FNV2_MAX_HUMANOID_BONES;
    out->verts = (Fnv2Vertex *)calloc(32, sizeof(Fnv2Vertex));
    out->indices = (uint16_t *)calloc(48, sizeof(uint16_t));
    out->weights = (Fnv2SkinWeight *)calloc(32, sizeof(Fnv2SkinWeight));
    uint32_t vc = 0, ic = 0;

    /* Clean torso + head + legs box strips (all normalized weights summing to 255) */
    mk_quad(out->verts, out->indices, &vc, &ic, NULL, NULL,
            -0.24f, 0.85f, -0.14f,  0.24f, 0.85f, -0.14f,  0.24f, 1.48f, -0.14f, -0.24f, 1.48f, -0.14f,
            0.0f, 0.0f, -1.0f, 0xFFFFFFFFu, 1.0f, 1.0f);
    mk_quad(out->verts, out->indices, &vc, &ic, NULL, NULL,
            0.24f, 0.85f,  0.14f, -0.24f, 0.85f,  0.14f, -0.24f, 1.48f,  0.14f,  0.24f, 1.48f,  0.14f,
            0.0f, 0.0f,  1.0f, 0xFFFFFFFFu, 1.0f, 1.0f);
    mk_quad(out->verts, out->indices, &vc, &ic, NULL, NULL,
            -0.12f, 1.50f, -0.12f,  0.12f, 1.50f, -0.12f,  0.12f, 1.76f, -0.12f, -0.12f, 1.76f, -0.12f,
            0.0f, 0.0f, -1.0f, 0xFFE8D0B8u, 1.0f, 1.0f);
    mk_quad(out->verts, out->indices, &vc, &ic, NULL, NULL,
            -0.20f, 0.00f, -0.10f,  0.20f, 0.00f, -0.10f,  0.20f, 0.85f, -0.10f, -0.20f, 0.85f, -0.10f,
            0.0f, 0.0f, -1.0f, 0xFFCCD8E8u, 1.0f, 1.0f);

    for (uint32_t i = 0; i < vc; i++) {
        float y = out->verts[i].y;
        uint8_t b = (y > 1.49f) ? 3u : ((y > 0.84f) ? 2u : 8u);
        out->weights[i].b0 = b; out->weights[i].b1 = 0u;
        out->weights[i].w0 = 255u; out->weights[i].w1 = 0u;
    }
    out->submeshes[0].first_idx = 0u; out->submeshes[0].idx_count = ic;
    out->submeshes[0].tex_id = tex_id;
    out->hdr.submesh_count = 1u; out->hdr.vertex_count = vc;
    out->hdr.index_count = ic; out->hdr.skin_weight_count = vc;
    out->hdr.bbox_min[0] = -0.25f; out->hdr.bbox_min[1] = 0.0f; out->hdr.bbox_min[2] = -0.15f;
    out->hdr.bbox_max[0] =  0.25f; out->hdr.bbox_max[1] = 1.78f; out->hdr.bbox_max[2] =  0.15f;
}

/* Build an alpha-tested double-sided desert bush fixture model */
static void build_alpha_shrub_model(uint32_t model_id, uint32_t tex_id, CompiledModel *out) {
    memset(out, 0, sizeof(*out));
    out->hdr.magic = FNV2_MAGIC_PMDL; out->hdr.version = FNV2_FORMAT_VERSION;
    out->hdr.model_id = model_id;
    out->verts = (Fnv2Vertex *)calloc(16, sizeof(Fnv2Vertex));
    out->indices = (uint16_t *)calloc(24, sizeof(uint16_t));
    uint32_t vc = 0, ic = 0;
    mk_quad(out->verts, out->indices, &vc, &ic, NULL, NULL,
            -0.6f, 0.0f, 0.0f,  0.6f, 0.0f, 0.0f,  0.6f, 1.1f, 0.0f, -0.6f, 1.1f, 0.0f,
            0.0f, 0.5f, 0.86f, 0xFFFFFFFFu, 1.0f, 1.0f);
    mk_quad(out->verts, out->indices, &vc, &ic, NULL, NULL,
            0.0f, 0.0f, -0.6f,  0.0f, 0.0f, 0.6f,  0.0f, 1.1f, 0.6f,  0.0f, 1.1f, -0.6f,
            0.86f, 0.5f, 0.0f, 0xFFFFFFFFu, 1.0f, 1.0f);
    out->submeshes[0].first_idx = 0u; out->submeshes[0].idx_count = ic;
    out->submeshes[0].tex_id = tex_id;
    out->submeshes[0].alpha_mode = FNV2_ALPHA_TEST;
    out->submeshes[0].alpha_threshold = 128u;
    out->submeshes[0].double_sided = 1u;
    out->hdr.submesh_count = 1u; out->hdr.vertex_count = vc; out->hdr.index_count = ic;
    out->hdr.bbox_min[0] = -0.6f; out->hdr.bbox_min[1] = 0.0f; out->hdr.bbox_min[2] = -0.6f;
    out->hdr.bbox_max[0] =  0.6f; out->hdr.bbox_max[1] = 1.1f; out->hdr.bbox_max[2] =  0.6f;
}

static void add_proc_tex(PackBuilder *pb, uint32_t tex_id, int kind, int alpha_tested) {
    uint8_t rgba[64 * 64 * 4];
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            uint8_t *p = rgba + (y * 64 + x) * 4;
            int grain = ((x * 37 ^ y * 17) & 15) - 8;
            if (kind == 0) { /* Warm wooden cabin plaster/plank wall */
                p[0] = (uint8_t)(158 + grain); p[1] = (uint8_t)(124 + grain); p[2] = (uint8_t)(88 + grain); p[3] = 255;
            } else if (kind == 1) { /* Wooden plank floor */
                int plank = ((y / 8) & 1) ? 10 : -8;
                p[0] = (uint8_t)(126 + plank + grain); p[1] = (uint8_t)(92 + plank + grain); p[2] = (uint8_t)(60 + grain); p[3] = 255;
            } else if (kind == 2) { /* Vault 21 Cobalt Blue + Gold trim */
                int stripe = (x > 26 && x < 38) ? 1 : 0;
                p[0] = stripe ? 236 : 38; p[1] = stripe ? 188 : 88; p[2] = stripe ? 44 : 168; p[3] = 255;
            } else { /* Alpha-tested desert sagebrush foliage */
                float dx = (float)x - 31.5f, dy = (float)y - 34.0f;
                float r2 = dx * dx + dy * dy;
                int leaf = (r2 < 580.0f && (((x + y) & 3) != 0));
                p[0] = (uint8_t)(86 + grain); p[1] = (uint8_t)(116 + grain); p[2] = (uint8_t)(62 + grain);
                p[3] = leaf ? 255 : 0;
            }
        }
    }
    CompiledTex ct;
    if (tex_compile_rgba_to_ptex(rgba, 64u, 64u, 64u, alpha_tested, tex_id, 0u, &ct) == 0) {
        uint8_t *blob = NULL; uint32_t bsz = 0;
        if (serialize_ptex_blob(&ct, &blob, &bsz) == 0) {
            pack_builder_add(pb, FNV2_KIND_TEX, tex_id, blob, bsz);
            free(blob);
        }
        compiled_tex_free(&ct);
    }
}

int pipeline_build_self_test(const PipelineOpts *opts) {
    if (!opts) return -1;
    printf("[STAGE] scan|done|Self-test fixture\n");
    printf("[STAGE] bsa|active|Preparing v2 self-test fixture\n");
    printf("[PROGRESS] 5|Creating self-test fixture directories\n");
    char data_dir[600], packs_dir[640];
    snprintf(data_dir, sizeof(data_dir), "%s/data", opts->output_dir);
    snprintf(packs_dir, sizeof(packs_dir), "%s/data/packs", opts->output_dir);
    if (pipeline_mkdir_p(packs_dir) != 0) return -1;
    printf("[STAGE] bsa|done|Self-test directories ready\n");

    PackBuilder *pb = pack_builder_new(FNV2_MAGIC_PPAK, 0u, 1u); /* bit0 = self-test fixture */
    if (!pb) return -1;

    uint32_t tx_wall  = fnv2_hash_str_ci("textures/selftest/cabin_wall.dds");
    uint32_t tx_floor = fnv2_hash_str_ci("textures/selftest/cabin_floor.dds");
    uint32_t tx_v21   = fnv2_hash_str_ci("textures/armor/vaultsuit21/outfitm_21.dds");
    uint32_t tx_shrub = fnv2_hash_str_ci("textures/landscape/desert_shrub.dds");
    add_proc_tex(pb, tx_wall,  0, 0);
    add_proc_tex(pb, tx_floor, 1, 0);
    add_proc_tex(pb, tx_v21,   2, 0);
    add_proc_tex(pb, tx_shrub, 3, 1);

    /* Models: Concave Doc Mitchell House + Rigged Vault 21 Humanoid + Alpha-Tested Shrub */
    uint32_t mdl_room  = fnv2_hash_str_ci("meshes/selftest/doc_mitchell_house.nif");
    uint32_t mdl_human = fnv2_hash_str_ci("meshes/armor/vaultsuit/outfitm.nif");
    uint32_t mdl_shrub = fnv2_hash_str_ci("meshes/landscape/desert_shrub.nif");
    CompiledModel cm; uint8_t *blob = NULL; uint32_t bsz = 0;

    build_concave_room_model(mdl_room, tx_wall, tx_floor, &cm);
    if (serialize_pmdl_blob(&cm, &blob, &bsz) == 0) { pack_builder_add(pb, FNV2_KIND_MODEL, mdl_room, blob, bsz); free(blob); }
    compiled_model_free(&cm);

    build_rigged_humanoid_model(mdl_human, tx_v21, &cm);
    if (serialize_pmdl_blob(&cm, &blob, &bsz) == 0) { pack_builder_add(pb, FNV2_KIND_MODEL, mdl_human, blob, bsz); free(blob); }
    compiled_model_free(&cm);

    build_alpha_shrub_model(mdl_shrub, tx_shrub, &cm);
    if (serialize_pmdl_blob(&cm, &blob, &bsz) == 0) { pack_builder_add(pb, FNV2_KIND_MODEL, mdl_shrub, blob, bsz); free(blob); }
    compiled_model_free(&cm);

    /* Canonical animations */
    CompiledAnim ca;
    if (kf_compile_to_panm(NULL, 0, 0, &ca) == 0) {
        if (serialize_panm_blob(&ca, &blob, &bsz) == 0) { pack_builder_add(pb, FNV2_KIND_ANIM, ca.hdr.anim_key, blob, bsz); free(blob); }
        compiled_anim_free(&ca);
    }

    /* Exterior LAND + baked 1-pass PTEX */
    EsmLandCell land; memset(&land, 0, sizeof(land));
    land.worldspace_id = FNV2_FORM_WORLD_MOJAVE; land.cell_x = 0; land.cell_y = 0; land.water_height = -1.5f;
    for (uint32_t i = 0; i < FNV2_LAND_GRID_DIM * FNV2_LAND_GRID_DIM; i++) {
        uint32_t gx = i % FNV2_LAND_GRID_DIM, gy = i / FNV2_LAND_GRID_DIM;
        land.heights[i] = 0.25f * sinf((float)gx * 0.25f) * cosf((float)gy * 0.25f);
        land.vcolors[i] = 0xFFFFFFFFu;
    }
    CompiledTex ltex;
    uint32_t land_tex_id = 0;
    if (tex_bake_land_cell_ptex(&land, NULL, NULL, &ltex) == 0) {
        land_tex_id = ltex.hdr.tex_id;
        if (serialize_ptex_blob(&ltex, &blob, &bsz) == 0) { pack_builder_add(pb, FNV2_KIND_TEX, land_tex_id, blob, bsz); free(blob); }
        compiled_tex_free(&ltex);
    }
    if (serialize_plnd_blob(&land, land_tex_id, &blob, &bsz) == 0) {
        pack_builder_add(pb, FNV2_KIND_LAND, FNV2_FORM_CELL_GOODSPRINGS, blob, bsz); free(blob);
    }

    /* Cell 0: Doc Mitchell's House (interior concave shell + Doc Mitchell + XTEL front door) */
    EsmCellDef c_int; memset(&c_int, 0, sizeof(c_int));
    c_int.hdr.magic = FNV2_MAGIC_PCEL; c_int.hdr.version = FNV2_FORMAT_VERSION;
    c_int.hdr.flags = FNV2_CELL_INTERIOR | FNV2_CELL_SELF_TEST;
    c_int.hdr.cell_form_id = FNV2_FORM_CELL_DOC_MITCHELL;
    c_int.hdr.ambient_abgr = 0xFFA8A094u; c_int.hdr.fog_abgr = 0xFF342E28u;
    c_int.hdr.fog_near = 18.0f; c_int.hdr.fog_far = 42.0f; c_int.hdr.water_height = -1000.0f;
    snprintf(c_int.hdr.name, sizeof(c_int.hdr.name), "Doc Mitchell's House");
    Fnv2CellRef int_refs[3]; memset(int_refs, 0, sizeof(int_refs));
    int_refs[0].form_id = 0x00105000u; int_refs[0].model_id = mdl_room; int_refs[0].scale = 1.0f; int_refs[0].kind = FNV2_REF_STATIC;
    snprintf(int_refs[0].label, sizeof(int_refs[0].label), "Cabin Interior");
    int_refs[1].form_id = FNV2_FORM_NPC_DOC_MITCHELL; int_refs[1].base_form_id = FNV2_FORM_NPC_DOC_MITCHELL;
    int_refs[1].model_id = mdl_human; int_refs[1].scale = 1.0f; int_refs[1].kind = FNV2_REF_NPC;
    int_refs[1].pos[0] = 0.0f; int_refs[1].pos[1] = 0.0f; int_refs[1].pos[2] = 2.4f;
    snprintf(int_refs[1].label, sizeof(int_refs[1].label), "Doc Mitchell");
    int_refs[2].form_id = 0x00105002u; int_refs[2].kind = FNV2_REF_DOOR; int_refs[2].flags = FNV2_REFF_HAS_XTEL;
    int_refs[2].scale = 1.0f; int_refs[2].pos[2] = -4.6f;
    int_refs[2].xtel_dest_cell = FNV2_FORM_CELL_GOODSPRINGS; int_refs[2].xtel_dest_pos[2] = 2.0f;
    snprintf(int_refs[2].label, sizeof(int_refs[2].label), "To Goodsprings");
    c_int.refs = int_refs; c_int.ref_count = 3u;
    if (serialize_pcel_blob(&c_int, &blob, &bsz) == 0) { pack_builder_add(pb, FNV2_KIND_CELL, FNV2_FORM_CELL_DOC_MITCHELL, blob, bsz); free(blob); }

    /* Cell 1: Goodsprings exterior + Sunny Smiles + Alpha Shrub + Return XTEL Door */
    EsmCellDef c_ext; memset(&c_ext, 0, sizeof(c_ext));
    c_ext.hdr.magic = FNV2_MAGIC_PCEL; c_ext.hdr.version = FNV2_FORMAT_VERSION;
    c_ext.hdr.flags = FNV2_CELL_HAS_WATER | FNV2_CELL_SELF_TEST;
    c_ext.hdr.cell_form_id = FNV2_FORM_CELL_GOODSPRINGS; c_ext.hdr.worldspace_id = FNV2_FORM_WORLD_MOJAVE;
    c_ext.hdr.ambient_abgr = 0xFFB4A898u; c_ext.hdr.fog_abgr = 0xFF8CB4D8u;
    c_ext.hdr.fog_near = 32.0f; c_ext.hdr.fog_far = 88.0f; c_ext.hdr.water_height = -1.5f;
    c_ext.hdr.land_tex_id = land_tex_id;
    snprintf(c_ext.hdr.name, sizeof(c_ext.hdr.name), "Goodsprings");
    Fnv2CellRef ext_refs[3]; memset(ext_refs, 0, sizeof(ext_refs));
    ext_refs[0].form_id = FNV2_FORM_NPC_SUNNY_SMILES; ext_refs[0].base_form_id = FNV2_FORM_NPC_SUNNY_SMILES;
    ext_refs[0].model_id = mdl_human; ext_refs[0].txst_override_id = tx_v21; ext_refs[0].scale = 1.0f;
    ext_refs[0].kind = FNV2_REF_NPC; ext_refs[0].pos[0] = 3.5f; ext_refs[0].pos[2] = 6.0f;
    snprintf(ext_refs[0].label, sizeof(ext_refs[0].label), "Sunny Smiles");
    ext_refs[1].form_id = 0x00106010u; ext_refs[1].model_id = mdl_shrub; ext_refs[1].scale = 1.0f;
    ext_refs[1].kind = FNV2_REF_STATIC; ext_refs[1].pos[0] = -3.0f; ext_refs[1].pos[2] = 5.0f;
    snprintf(ext_refs[1].label, sizeof(ext_refs[1].label), "Desert Sagebrush");
    ext_refs[2].form_id = 0x00106011u; ext_refs[2].kind = FNV2_REF_DOOR; ext_refs[2].flags = FNV2_REFF_HAS_XTEL;
    ext_refs[2].scale = 1.0f; ext_refs[2].pos[2] = -2.0f;
    ext_refs[2].xtel_dest_cell = FNV2_FORM_CELL_DOC_MITCHELL; ext_refs[2].xtel_dest_pos[2] = -2.0f;
    snprintf(ext_refs[2].label, sizeof(ext_refs[2].label), "Doc Mitchell's House");
    c_ext.refs = ext_refs; c_ext.ref_count = 3u;
    if (serialize_pcel_blob(&c_ext, &blob, &bsz) == 0) { pack_builder_add(pb, FNV2_KIND_CELL, FNV2_FORM_CELL_GOODSPRINGS, blob, bsz); free(blob); }

    char ppak_p[704];
    snprintf(ppak_p, sizeof(ppak_p), "%s/world_core.ppak", packs_dir);
    if (pack_builder_write(pb, ppak_p) != 0) { pack_builder_free(pb); return -1; }
    pack_builder_free(pb);

    /* Write catalog.pitm, story.psto, world_markers.pmrk, voice_index.pvox + voices_base.pvpk, world_index.pidx */
    char p[704];
    snprintf(p, sizeof(p), "%s/catalog.pitm", data_dir);
    {
        Fnv2CatalogHeader ch; memset(&ch, 0, sizeof(ch));
        ch.magic = FNV2_MAGIC_PITM; ch.version = FNV2_FORMAT_VERSION;
        ch.item_count = 2u; ch.race_count = 1u; ch.npc_count = 2u;
        Fnv2ItemRec items[2]; memset(items, 0, sizeof(items));
        items[0].form_id = FNV2_FORM_VAULT21_SUIT; items[0].model_id = mdl_human; items[0].txst_override_id = tx_v21;
        items[0].item_kind = FNV2_ITEM_ARMO; items[0].damage_or_dt = 4.0f; items[0].weight = 5.0f; items[0].value = 50u;
        snprintf(items[0].name, sizeof(items[0].name), "Vault 21 Jumpsuit");
        items[1].form_id = FNV2_FORM_9MM_PISTOL; items[1].item_kind = FNV2_ITEM_WEAP;
        items[1].damage_or_dt = 16.0f; items[1].weight = 1.5f; items[1].value = 100u;
        snprintf(items[1].name, sizeof(items[1].name), "9mm Pistol");
        Fnv2RaceRec race; memset(&race, 0, sizeof(race));
        race.form_id = 0x19u; race.body_m_model = mdl_human; race.body_f_model = mdl_human;
        snprintf(race.name, sizeof(race.name), "Caucasian");
        Fnv2NpcRec npcs[2]; memset(npcs, 0, sizeof(npcs));
        npcs[0].form_id = FNV2_FORM_NPC_DOC_MITCHELL; npcs[0].race_form_id = 0x19u; npcs[0].voice_type_id = 1u; npcs[0].flags = 9u;
        snprintf(npcs[0].name, sizeof(npcs[0].name), "Doc Mitchell");
        npcs[1].form_id = FNV2_FORM_NPC_USANAGI; npcs[1].race_form_id = 0x19u; npcs[1].voice_type_id = 14u; npcs[1].flags = 9u;
        snprintf(npcs[1].name, sizeof(npcs[1].name), "Dr. Usanagi");
        FILE *fp = fopen(p, "wb");
        if (fp) { fwrite(&ch, 1, sizeof(ch), fp); fwrite(items, sizeof(items[0]), 2, fp); fwrite(&race, sizeof(race), 1, fp); fwrite(npcs, sizeof(npcs[0]), 2, fp); fclose(fp); }
    }

    snprintf(p, sizeof(p), "%s/story.psto", data_dir);
    {
        Fnv2StoryHeader sh; memset(&sh, 0, sizeof(sh));
        sh.magic = FNV2_MAGIC_PSTO; sh.version = FNV2_FORMAT_VERSION;
        sh.quest_count = 1u; sh.dial_count = 2u; sh.note_count = 1u;
        Fnv2QuestRec qr; memset(&qr, 0, sizeof(qr));
        qr.form_id = 0x00104C1Cu; qr.stage = 10u; qr.dlc_bit = FNV2_DLC_BASE;
        snprintf(qr.title, sizeof(qr.title), "Ain't That a Kick in the Head");
        snprintf(qr.objective, sizeof(qr.objective), "Talk to Doc Mitchell, then exit to Goodsprings");
        Fnv2DialRec dr[2]; memset(dr, 0, sizeof(dr));
        dr[0].info_form_id = 0x00104C30u; dr[0].speaker_form_id = FNV2_FORM_NPC_DOC_MITCHELL;
        dr[0].skill_id = 0xFFu; dr[0].voice_type_id = 1u;
        snprintf(dr[0].prompt, sizeof(dr[0].prompt), "Who are you? Where am I?");
        snprintf(dr[0].response, sizeof(dr[0].response), "Whoa. Easy there. You've been out cold a couple of days now. Name's Doc Mitchell.");
        dr[1].info_form_id = 0x00104C31u; dr[1].speaker_form_id = FNV2_FORM_NPC_SUNNY_SMILES;
        dr[1].skill_id = FNV2_SKILL_SURVIVAL; dr[1].skill_req = 20u; dr[1].voice_type_id = 2u;
        snprintf(dr[1].prompt, sizeof(dr[1].prompt), "[Survival 20] Need help with geckos?");
        snprintf(dr[1].response, sizeof(dr[1].response), "Sure thing! Grab that varmint rifle and follow me to Goodsprings Source.");
        Fnv2NoteRec nr; memset(&nr, 0, sizeof(nr));
        nr.form_id = 0x00104C40u; nr.dlc_bit = FNV2_DLC_BASE;
        snprintf(nr.title, sizeof(nr.title), "Mojave Express Delivery Order");
        snprintf(nr.body, sizeof(nr.body), "Deliver the Platinum Chip to the New Vegas Strip. Failure is non-negotiable.");
        FILE *fp = fopen(p, "wb");
        if (fp) { fwrite(&sh, 1, sizeof(sh), fp); fwrite(&qr, sizeof(qr), 1, fp); fwrite(dr, sizeof(dr[0]), 2, fp); fwrite(&nr, sizeof(nr), 1, fp); fclose(fp); }
    }

    snprintf(p, sizeof(p), "%s/world_markers.pmrk", data_dir);
    {
        Fnv2MarkerFileHeader mh; memset(&mh, 0, sizeof(mh));
        mh.magic = FNV2_MAGIC_PMRK; mh.version = FNV2_FORMAT_VERSION; mh.count = 2u;
        Fnv2MarkerRec mk[2]; memset(mk, 0, sizeof(mk));
        mk[0].form_id = 0x00107001u; mk[0].worldspace_id = FNV2_FORM_WORLD_MOJAVE; mk[0].cell_form_id = FNV2_FORM_CELL_GOODSPRINGS;
        mk[0].discovered_default = 1u; snprintf(mk[0].name, sizeof(mk[0].name), "Goodsprings");
        mk[1].form_id = 0x00107002u; mk[1].worldspace_id = FNV2_FORM_WORLD_MOJAVE; mk[1].cell_form_id = FNV2_FORM_CELL_DOC_MITCHELL;
        mk[1].discovered_default = 1u; snprintf(mk[1].name, sizeof(mk[1].name), "Doc Mitchell's House");
        FILE *fp = fopen(p, "wb");
        if (fp) { fwrite(&mh, 1, sizeof(mh), fp); fwrite(mk, sizeof(mk[0]), 2, fp); fclose(fp); }
    }

    uint32_t vcnt = 0, mcnt = 0;
    if (pipeline_stage_audio_video(opts, NULL, &vcnt, &mcnt) != 0) return -1;

    Fnv2WorldIndexHeader ih; memset(&ih, 0, sizeof(ih));
    ih.magic = FNV2_MAGIC_PIDX; ih.version = FNV2_FORMAT_VERSION;
    ih.flags = 1u; /* Self-Test Fixture watermark flag! */
    ih.dlc_mask = FNV2_DLC_BASE;
    ih.start_cell_id = FNV2_FORM_CELL_DOC_MITCHELL;
    ih.start_pos[0] = 0.0f; ih.start_pos[1] = 0.0f; ih.start_pos[2] = -1.5f;
    ih.worldspace_count = 1u; ih.cell_count = 2u; ih.model_count = 3u;
    ih.tex_count = 5u; ih.voice_count = vcnt;
    ih.est_ram_kb = 8192u; ih.est_vram_kb = 1480u;

    Fnv2WorldspaceEntry we; memset(&we, 0, sizeof(we));
    we.form_id = FNV2_FORM_WORLD_MOJAVE; we.water_height = -1.5f;
    snprintf(we.name, sizeof(we.name), "Mojave Wasteland");
    Fnv2CellDirEntry cd[2]; memset(cd, 0, sizeof(cd));
    cd[0].cell_form_id = FNV2_FORM_CELL_DOC_MITCHELL; cd[0].flags = FNV2_CELL_INTERIOR | FNV2_CELL_SELF_TEST;
    snprintf(cd[0].name, sizeof(cd[0].name), "Doc Mitchell's House");
    cd[1].cell_form_id = FNV2_FORM_CELL_GOODSPRINGS; cd[1].worldspace_id = FNV2_FORM_WORLD_MOJAVE; cd[1].flags = FNV2_CELL_HAS_WATER | FNV2_CELL_SELF_TEST;
    snprintf(cd[1].name, sizeof(cd[1].name), "Goodsprings");

    snprintf(p, sizeof(p), "%s/world_index.pidx", data_dir);
    FILE *ifp = fopen(p, "wb");
    if (!ifp) return -1;
    fwrite(&ih, 1, sizeof(ih), ifp);
    fwrite(&we, sizeof(we), 1, ifp);
    fwrite(cd, sizeof(cd[0]), 2, ifp);
    fclose(ifp);

    if (pipeline_write_cfg_and_report(opts, &ih) != 0) return -1;
    printf("[STAGE] textures|done|5 CLUT8 textures\n");
    printf("[STAGE] meshes|done|3 models\n");
    printf("[STAGE] world|done|2 cells\n");
    printf("[STAGE] audio|done|4 voices\n");
    printf("[STAGE] package|done|Self-test fixture complete\n");
    printf("[PROGRESS] 100|Self-test fixture complete\n");
    return 0;
}
