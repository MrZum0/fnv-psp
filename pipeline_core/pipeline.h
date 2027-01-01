#ifndef FNVPSP_PIPELINE_H
#define FNVPSP_PIPELINE_H

#include <stdint.h>
#include <stddef.h>
#include "../common/fnvpsp_formats.h"

#ifdef _WIN32
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <string.h>
#ifndef strcasecmp
#define strcasecmp _stricmp
#endif
#ifndef strncasecmp
#define strncasecmp _strnicmp
#endif
#ifndef strdup
#define strdup _strdup
#endif
#else
#include <strings.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PipelineOptions {
    char     data_dir[1024];
    char     output_dir[1024];
    char     eboot_path[1024];
    int      psp_model;        /* 2000, 3000, or 1000 */
    int      target_fps;       /* 30 */
    int      max_world_tex;    /* 64, 128, or 256 */
    int      max_char_tex;     /* 64, 128, or 256 (hero/NPC/armor priority) */
    int      max_ui_tex;       /* 128 or 256 */
    int      tex_format;       /* FnvPspTexFormat (default FNVPSP_PSM_T8) */
    int      swizzle_textures; /* 1 recommended */
    int      enable_mipmaps;   /* 1 = up to 3 hardware mip levels */
    int      enable_sharpen;   /* 1 = Mitchell-Netravali + unsharp detail boost */
    int      skip_non_diffuse; /* 1 = skip _n/_g/_m/_e normal/spec maps unused by PSP GE */
    int      decimation_pct;   /* Keep ratio: 20..100 */
    int      audio_sample_rate;/* 11025 or 22050 */
    int      audio_bitrate_kbps;/* 48, 64, or 96 */
    int      audio_limit;      /* 0 = no limit (all), >0 = cap audio files */
    int      extract_bsa_limit;/* 0 = no limit (all), >0 = cap for quick preview */
    int      include_dlc;      /* 1 = include all 5 major DLCs + pre-order packs */
    int      control_preset;   /* FnvPspControlPreset */
    int      hud_theme;        /* FnvPspHudTheme */
    int      aim_assist;       /* 0..100 */
    float    camera_sens;      /* 0.5..2.5 */
    int      invert_y;         /* 0 or 1 */
    int      enable_audio_transcode; /* 1 = run ffmpeg when available */
} PipelineOptions;

typedef struct PipelineWorldMapEntry {
    char     edid[32];
    uint32_t form_id;
} PipelineWorldMapEntry;

typedef struct PipelineStats {
    uint32_t dlc_mask;
    PipelineWorldMapEntry world_map[32];
    uint32_t world_map_count;
    uint32_t bsa_count;
    uint32_t bsa_entries_total;
    uint32_t bsa_entries_extracted;
    uint32_t tex_converted;
    uint32_t tex_skipped;
    uint64_t tex_src_bytes;
    uint64_t tex_dst_bytes;
    uint32_t nif_parsed;
    uint32_t nif_converted;
    uint32_t nif_skipped;
    uint64_t nif_src_tris;
    uint64_t nif_dst_tris;
    uint32_t esm_parsed;
    uint32_t worldspaces;
    uint32_t cells;
    uint32_t npcs;
    uint32_t creatures;
    uint32_t weapons;
    uint32_t armors;
    uint32_t statics;
    uint32_t containers;
    uint32_t quests;
    uint32_t dialogues;
    uint32_t info_lines;
    uint32_t asset_map_entries;
    uint32_t quest_logs;
    uint32_t story_notes;
    uint32_t map_markers;
    uint32_t teleport_doors;
    uint32_t land_cells;
    uint32_t lights_indexed;
    uint32_t loot_containers;
    uint32_t loot_items;
    uint32_t ctda_conditions;
    uint32_t lod_meshes;
    uint32_t videos_found;
    uint32_t videos_converted;
    uint32_t anim_baked;
    uint32_t references;
    uint32_t strings_indexed;
    uint32_t audio_found;
    uint32_t audio_converted;
    uint32_t audio_skipped;
    uint32_t audio_failed;
    uint32_t audio_cataloged;
    uint32_t music_tracks_indexed;
    uint32_t voice_lines_indexed;
    uint32_t sfx_wav_baked;
    uint64_t audio_dst_bytes;
    uint64_t total_output_bytes;
    uint64_t est_peak_ram_bytes;
    uint64_t est_peak_vram_bytes;
} PipelineStats;

typedef struct DlcDescriptor {
    const char *esm_name;
    const char *display_name;
    uint32_t    steam_app_id;
    uint32_t    dlc_bit;
    int         is_major;
} DlcDescriptor;

const DlcDescriptor *fnv_get_dlc_table(size_t *out_count);
void                 fnv_default_options(PipelineOptions *opts);
void                 fnv_emit_stage(const char *stage_id, const char *status, const char *detail);
void                 fnv_emit_progress(int pct, const char *msg);
void                 fnv_emit_log(const char *fmt, ...);
int                  fnv_is_cancelled(void);

/* BSA v104 reader & extractor */
typedef struct BsaSummary {
    uint32_t version;
    uint32_t archive_flags;
    uint32_t folder_count;
    uint32_t file_count;
    uint32_t extracted_count;
    uint64_t extracted_bytes;
} BsaSummary;

int bsa_compare_load_order(const char *a, const char *b);
int bsa_list_archive(const char *bsa_path, BsaSummary *out_summary, int print_entries);
int bsa_extract_archive(const char *bsa_path,
                        const char *out_dir,
                        const char *ext_filter_csv, /* e.g. ".dds,.nif" or NULL for all */
                        uint32_t max_files,
                        BsaSummary *out_summary);

/* DDS decoder, downscaler & PSP .ptex swizzler */
typedef struct TexConvertStats {
    uint16_t src_w, src_h;
    uint16_t dst_w, dst_h;
    uint32_t dst_bytes;
    uint32_t fourcc;
    uint8_t  mip_levels;
    uint8_t  dst_format;
    uint8_t  avg_r, avg_g, avg_b;
} TexConvertStats;

int tex_is_non_diffuse_map(const char *path);

int tex_convert_dds_to_ptex_ex(const char *dds_path,
                               const char *ptex_path,
                               int max_dim,
                               int target_format,
                               int swizzle,
                               int is_ui_sprite,
                               int is_character,
                               int enable_mipmaps,
                               int enable_sharpen,
                               TexConvertStats *out_stats);

int tex_convert_dds_to_ptex(const char *dds_path,
                            const char *ptex_path,
                            int max_dim,
                            int target_format,
                            int swizzle,
                            int is_ui_sprite,
                            TexConvertStats *out_stats);

/* Bake 4-quadrant ESM LAND (BTXT + multi-layer ATXT/VTXT 17x17 alpha) into 1-pass 128x128 CLUT8 .ptex */
#define FNV_MAX_LAND_ATXT_LAYERS 4

int tex_bake_land_tile_ptex_ex(const char *btxt_dds[4],
                               const char *atxt_dds[4][FNV_MAX_LAND_ATXT_LAYERS],
                               const uint8_t *vtxt_alpha[4][FNV_MAX_LAND_ATXT_LAYERS],
                               const int atxt_counts[4],
                               const char *out_ptex_path);

int tex_bake_land_tile_ptex(const char *btxt_dds[4],
                            const char *atxt_dds[4],
                            const uint8_t *vtxt_alpha[4],
                            const char *out_ptex_path);

/* Gamebryo NIF v20.2.0.7 parser & decimator -> .pmdl */
typedef struct NifConvertStats {
    uint32_t version;
    uint32_t block_count;
    uint32_t shapes_found;
    uint32_t src_vertices;
    uint32_t src_triangles;
    uint32_t dst_vertices;
    uint32_t dst_triangles;
    uint32_t has_skinning;
    uint32_t has_havok;
    uint32_t has_anim_seq;
    uint32_t bone_nodes;
    uint32_t tex_paths_found;
    uint32_t anim_clips_baked;
    uint32_t skin_weights_baked;
    uint32_t submeshes_baked;
} NifConvertStats;

int nif_convert_to_pmdl(const char *nif_path,
                        const char *pmdl_path,
                        int keep_pct,
                        NifConvertStats *out_stats);

/* Extract Gamebryo NiControllerSequence / NiTransformData keyframes (.nif/.kf) -> .panm */
int nif_bake_panm(const char *nif_or_kf_path,
                  const char *panm_path,
                  NifConvertStats *out_stats);

/* TES4/FNV ESM/ESP parser -> world_index.pidx, strings.ptxt, indexed cell_refs.pref, world_assets.pmap & LAND tiles */
int esm_build_index_ex(const char * const *esm_paths,
                       size_t esm_count,
                       const char *asset_root_dir,
                       const char *out_dir,
                       PipelineStats *stats);
int esm_build_index(const char * const *esm_paths,
                    size_t esm_count,
                    const char *out_dir,
                    PipelineStats *stats);

/* Audio transcoding hook (WAV/MP3/OGG/XWM via parallel posix_spawn ffmpeg with -nostdin & timeout) */
int audio_optimize_roots_ex(const char * const *src_roots,
                            const char * const *dst_roots,
                            size_t root_count,
                            int sample_rate,
                            int bitrate_kbps,
                            int channels, /* 1=mono (voice), 2=stereo (music/radio) */
                            int enable_ffmpeg,
                            int audio_limit,
                            PipelineStats *stats);

int audio_optimize_roots(const char * const *src_roots,
                         const char * const *dst_roots,
                         size_t root_count,
                         int sample_rate,
                         int bitrate_kbps,
                         int enable_ffmpeg,
                         int audio_limit,
                         PipelineStats *stats);

/* Build full data/audio_catalog.txt (all Base+5 DLC music & 6 radio stations), data/voice_index.pvox (ALL voice lines) & SFX WAVs */
int audio_build_catalog_and_sfx(const char *data_out,
                                int enable_ffmpeg,
                                PipelineStats *stats);

/* UI layout, controls config, budget report, and PSP package writer */
int profile_write_outputs(const PipelineOptions *opts, const PipelineStats *stats);

/* Full pipeline orchestration */
int pipeline_run_build(const PipelineOptions *opts, PipelineStats *stats);
int pipeline_scan_data_dir(const char *data_dir, int print_json);
int pipeline_generate_selftest_fixture(const char *out_data_dir);

/* Portable path helpers */
int  fs_mkdir_p(const char *path);
int  fs_copy_file(const char *src, const char *dst);
int  fs_file_exists(const char *path);
int  fs_dir_exists(const char *path);
int  fs_str_ends_with_ci(const char *s, const char *suffix);
uint64_t fs_file_size(const char *path);
uint64_t fs_file_mtime(const char *path);

typedef void (*FsDirEntryCb)(const char *name, int is_dir, uint64_t size, uint64_t mtime, void *ctx);
int  fs_list_dir(const char *dir_path, FsDirEntryCb cb, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* FNVPSP_PIPELINE_H */
