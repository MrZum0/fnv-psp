#ifndef FNV_PIPELINE_V2_H
#define FNV_PIPELINE_V2_H

#include "fnvpsp_v2.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Portable C11 Asset Compiler Interfaces (`pipeline_core/` v2)
 * ============================================================================ */

#define BSA_MAX_ARCHIVES 32

typedef struct BsaFileRec {
    uint32_t path_hash;
    uint32_t offset;
    uint32_t raw_size;
    uint8_t  compressed;
    uint8_t  archive_idx;
    uint16_t pad;
    char     rel_path[160];
} BsaFileRec;

typedef struct BsaPool {
    char        data_dir[512];
    char        archive_paths[BSA_MAX_ARCHIVES][512];
    uint32_t    archive_flags[BSA_MAX_ARCHIVES];
    uint32_t    archive_count;
    BsaFileRec *files;
    uint32_t    file_count;
    uint32_t    file_cap;
} BsaPool;

/* ESM Intermediate Records */
typedef struct EsmTxstDef {
    uint32_t form_id;
    char     diffuse[160];
} EsmTxstDef;

typedef struct EsmLtexDef {
    uint32_t form_id;
    uint32_t txst_form_id;
} EsmLtexDef;

typedef struct EsmModelBase {
    uint32_t form_id;
    uint16_t ref_kind;
    uint16_t dlc_bit;
    char     modl[160];
    char     name[32];
} EsmModelBase;

typedef struct EsmItemDef {
    Fnv2ItemRec rec;
    uint16_t    dlc_bit;
    uint8_t     mods_slot_idx;
    uint8_t     pad;
    char        modl[160];
    char        txst_diffuse_path[160];
} EsmItemDef;

typedef struct EsmLandLayer {
    uint32_t ltex_form_id;
    uint8_t  quadrant;
    uint8_t  layer_idx;
    uint8_t  weights[289]; /* 17x17 quadrant weights */
} EsmLandLayer;

typedef struct EsmLandCell {
    uint32_t     worldspace_id;
    int16_t      cell_x;
    int16_t      cell_y;
    uint16_t     dlc_bit;
    uint16_t     pad;
    float        water_height;
    float        heights[FNV2_LAND_GRID_DIM * FNV2_LAND_GRID_DIM];
    uint32_t     vcolors[FNV2_LAND_GRID_DIM * FNV2_LAND_GRID_DIM];
    uint32_t     layer_count;
    EsmLandLayer layers[12];
} EsmLandCell;

typedef struct EsmCellDef {
    Fnv2CellHeader hdr;
    uint16_t       dlc_bit;
    uint16_t       pad;
    Fnv2CellRef   *refs;
    uint32_t       ref_count;
    uint32_t       ref_cap;
} EsmCellDef;

typedef struct EsmDatabase {
    uint32_t             dlc_mask;
    EsmTxstDef          *txsts;      uint32_t txst_count, txst_cap;
    EsmLtexDef          *ltexs;      uint32_t ltex_count, ltex_cap;
    EsmModelBase        *bases;      uint32_t base_count, base_cap;
    EsmItemDef          *items;      uint32_t item_count, item_cap;
    Fnv2RaceRec         *races;      uint32_t race_count, race_cap;
    Fnv2NpcRec          *npcs;       uint32_t npc_count, npc_cap;
    Fnv2WorldspaceEntry *worlds;     uint32_t world_count, world_cap;
    EsmCellDef          *cells;      uint32_t cell_count, cell_cap;
    EsmLandCell         *lands;      uint32_t land_count, land_cap;
    Fnv2MarkerRec       *markers;    uint32_t marker_count, marker_cap;
    Fnv2QuestRec        *quests;     uint32_t quest_count, quest_cap;
    Fnv2DialRec         *dials;      uint32_t dial_count, dial_cap;
    Fnv2NoteRec         *notes;      uint32_t note_count, note_cap;
} EsmDatabase;

/* Compiled Output Blobs */
typedef struct CompiledModel {
    Fnv2ModelHeader hdr;
    Fnv2Submesh     submeshes[FNV2_MAX_SUBMESHES];
    char            submesh_tex_paths[FNV2_MAX_SUBMESHES][160];
    Fnv2Vertex     *verts;
    uint16_t       *indices;
    Fnv2SkinWeight *weights;
    Fnv2ColTri     *col_tris;
} CompiledModel;

typedef struct CompiledAnim {
    Fnv2AnimHeader hdr;
    Fnv2BoneKey   *keys;
} CompiledAnim;

typedef struct CompiledTex {
    Fnv2TexHeader hdr;
    uint8_t      *payload; /* 1024B CLUT + mip0..mipN */
} CompiledTex;

/* Pipeline Build Configuration */
typedef struct PipelineOpts {
    char     source_dir[512];
    char     output_dir[512];
    char     report_json[512];
    uint16_t max_tex_dim;     /* 64, 128, or 256 */
    uint16_t max_char_tex;    /* 64, 128, or 256 */
    uint16_t audio_workers;   /* 1..16 */
    uint8_t  self_test;       /* 1 = build watermarked v2 fixture */
    uint8_t  edram_prx_optin; /* default 0 (CFW safe) */
    uint8_t  fog_preset;      /* 0=subtle, 1=balanced, 2=dense */
    uint8_t  skip_audio;      /* for fast CI unit runs */
    uint8_t  control_preset;  /* 0=Classic D-Pad, 1=Face Cam, 2=Southpaw */
    uint8_t  hud_theme;       /* 0=Amber, 1=Green, 2=Blue, 3=White */
    uint8_t  aim_assist;      /* 0 or 1 */
    uint8_t  invert_y;        /* 0 or 1 */
    uint8_t  include_dlc;     /* 1=include all 5 DLCs, 0=base only */
    uint8_t  no_mipmaps;      /* 0=3 mips, 1=1 mip */
} PipelineOpts;

/* Shared recursive directory helper (`pack_writer.c`) */
int  pipeline_mkdir_p(const char *path);

/* BSA Reader (`bsa_reader.c`) */
int  bsa_pool_open(BsaPool *pool, const char *data_dir);
int  bsa_pool_read(const BsaPool *pool, const char *rel_path,
                   uint8_t **out_buf, uint32_t *out_sz);
void bsa_pool_close(BsaPool *pool);
void bsa_normalize_path(const char *in, char *out, size_t out_sz);

/* ESM Parser (`esm_parser.c`) */
int                 esm_load_order(EsmDatabase *db, const char *data_dir);
const EsmItemDef   *esm_find_item(const EsmDatabase *db, uint32_t form_id);
const EsmTxstDef   *esm_find_txst(const EsmDatabase *db, uint32_t form_id);
const EsmLtexDef   *esm_find_ltex(const EsmDatabase *db, uint32_t form_id);
const EsmModelBase *esm_find_base(const EsmDatabase *db, uint32_t form_id);
const Fnv2NpcRec   *esm_find_npc(const EsmDatabase *db, uint32_t form_id);
const Fnv2RaceRec  *esm_find_race(const EsmDatabase *db, uint32_t form_id);
void                esm_database_free(EsmDatabase *db);

/* NIF / KF / Texture Compilers */
int  nif_compile_to_pmdl(const uint8_t *nif_bytes, uint32_t nif_sz,
                         const BsaPool *bsa, uint32_t max_verts, CompiledModel *out);
void compiled_model_free(CompiledModel *m);

int  kf_compile_to_panm(const uint8_t *kf_bytes, uint32_t kf_sz,
                        uint8_t rig_kind, CompiledAnim *out);
void compiled_anim_free(CompiledAnim *a);

int  tex_compile_dds_to_ptex(const uint8_t *dds_bytes, uint32_t dds_sz,
                             uint16_t max_dim, int alpha_tested, CompiledTex *out);
int  tex_compile_rgba_to_ptex(const uint8_t *rgba, uint32_t w, uint32_t h,
                              uint16_t max_dim, int alpha_tested, uint32_t tex_id,
                              uint16_t extra_flags, CompiledTex *out);
int  tex_bake_land_cell_ptex(const EsmLandCell *land, const EsmDatabase *db,
                             const BsaPool *bsa, CompiledTex *out);
void compiled_tex_free(CompiledTex *t);

/* Task 4 Pack Writer, Audio/Video Stage & Self-Test Fixture */
typedef struct PackBuilder PackBuilder;
PackBuilder *pack_builder_new(uint32_t magic, uint32_t pack_id, uint16_t flags);
int          pack_builder_add(PackBuilder *pb, uint32_t kind, uint32_t key,
                              const void *data, uint32_t size);
int          pack_builder_write(PackBuilder *pb, const char *path);
uint32_t     pack_builder_count(const PackBuilder *pb);
void         pack_builder_free(PackBuilder *pb);

int  serialize_pmdl_blob(const CompiledModel *m, uint8_t **out_buf, uint32_t *out_sz);
int  serialize_ptex_blob(const CompiledTex *t, uint8_t **out_buf, uint32_t *out_sz);
int  serialize_panm_blob(const CompiledAnim *a, uint8_t **out_buf, uint32_t *out_sz);
int  serialize_pcel_blob(const EsmCellDef *c, uint8_t **out_buf, uint32_t *out_sz);
int  serialize_plnd_blob(const EsmLandCell *l, uint32_t baked_tex_id,
                         uint8_t **out_buf, uint32_t *out_sz);

int  pipeline_stage_audio_video(const PipelineOpts *opts, const BsaPool *bsa,
                                uint32_t *out_voice_count, uint32_t *out_music_count);
int  pipeline_build_self_test(const PipelineOpts *opts);
int  pipeline_build_retail(const PipelineOpts *opts);
int  pipeline_write_cfg_and_report(const PipelineOpts *opts, const Fnv2WorldIndexHeader *idx);

#ifdef __cplusplus
}
#endif

#endif /* FNV_PIPELINE_V2_H */
