#define _POSIX_C_SOURCE 200809L
#include "pipeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <zlib.h>

/*
 * Bethesda BSA v104 reader & extractor (Fallout 3 / Fallout: New Vegas format).
 * Archive header (36 bytes):
 *   char     file_id[4];            // "BSA\0"
 *   uint32_t version;               // 104
 *   uint32_t offset;                // 36
 *   uint32_t archive_flags;
 *   uint32_t folder_count;
 *   uint32_t file_count;
 *   uint32_t total_folder_name_len;
 *   uint32_t total_file_name_len;
 *   uint32_t file_flags;
 */

#define BSA_FLAG_DIR_NAMES      0x0001u
#define BSA_FLAG_FILE_NAMES     0x0002u
#define BSA_FLAG_COMPRESSED     0x0004u
#define BSA_FLAG_EMBED_NAMES    0x0100u
#define BSA_FILE_COMP_TOGGLE    0x40000000u
#define BSA_FILE_SIZE_MASK      0x3FFFFFFFu

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint64_t rd_u64(const uint8_t *p) {
    return (uint64_t)rd_u32(p) | ((uint64_t)rd_u32(p + 4) << 32);
}

typedef struct BsaFolderRec {
    uint64_t hash;
    uint32_t count;
    uint32_t offset;
} BsaFolderRec;

typedef struct BsaFileRec {
    uint64_t hash;
    uint32_t size_flags;
    uint32_t offset;
} BsaFileRec;

static int matches_ext_filter(const char *filename, const char *filter_csv) {
    if (!filter_csv || !*filter_csv) return 1;
    char buf[256];
    size_t len = strlen(filter_csv);
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, filter_csv, len);
    buf[len] = '\0';

    char *tok = strtok(buf, ",");
    while (tok) {
        while (*tok && isspace((unsigned char)*tok)) tok++;
        size_t tlen = strlen(tok);
        while (tlen > 0 && isspace((unsigned char)tok[tlen - 1])) tok[--tlen] = '\0';
        if (tlen > 0 && fs_str_ends_with_ci(filename, tok)) return 1;
        tok = strtok(NULL, ",");
    }
    return 0;
}

static void sanitize_rel_path(char *s) {
    for (char *p = s; *p; p++) {
        if (*p == '\\') *p = '/';
        else *p = (char)tolower((unsigned char)*p);
    }
}

static int bsa_is_safe_rel_path(const char *p) {
    if (!p || !*p) return 0;
    if (p[0] == '/' || strstr(p, "..") != NULL) return 0;
    return 1;
}

static int bsa_process(const char *bsa_path,
                       const char *out_dir,
                       const char *ext_filter_csv,
                       uint32_t max_files,
                       int do_extract,
                       int print_entries,
                       BsaSummary *out_summary) {
    FILE *fp = fopen(bsa_path, "rb");
    if (!fp) {
        fnv_emit_log("BSA open failed: %s", bsa_path);
        return -1;
    }

    uint8_t hdr[36];
    if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        fclose(fp);
        return -1;
    }

    if (memcmp(hdr, "BSA\0", 4) != 0) {
        fnv_emit_log("BSA invalid magic in %s", bsa_path);
        fclose(fp);
        return -1;
    }

    uint32_t version = rd_u32(hdr + 4);
    uint32_t header_offset = rd_u32(hdr + 8);
    uint32_t archive_flags = rd_u32(hdr + 12);
    uint32_t folder_count = rd_u32(hdr + 16);
    uint32_t file_count = rd_u32(hdr + 20);
    uint32_t total_folder_name_len = rd_u32(hdr + 24);
    uint32_t total_file_name_len = rd_u32(hdr + 28);
    (void)total_folder_name_len;

    if (version != 104u && version != 103u) {
        fnv_emit_log("BSA unsupported version %u in %s (expected 104)", version, bsa_path);
        fclose(fp);
        return -1;
    }

    if (folder_count > 100000u || file_count > 2000000u) {
        fnv_emit_log("BSA implausible counts (%u folders, %u files)", folder_count, file_count);
        fclose(fp);
        return -1;
    }

    if (fseek(fp, (long)header_offset, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }

    BsaFolderRec *folders = NULL;
    if (folder_count > 0) {
        folders = (BsaFolderRec *)calloc(folder_count, sizeof(BsaFolderRec));
        if (!folders) {
            fclose(fp);
            return -1;
        }
        for (uint32_t i = 0; i < folder_count; i++) {
            uint8_t fb[16];
            if (fread(fb, 1, 16, fp) != 16) {
                free(folders);
                fclose(fp);
                return -1;
            }
            folders[i].hash = rd_u64(fb);
            folders[i].count = rd_u32(fb + 8);
            folders[i].offset = rd_u32(fb + 12);
        }
    }

    char **folder_names = (char **)calloc(folder_count ? folder_count : 1, sizeof(char *));
    BsaFileRec **folder_files = (BsaFileRec **)calloc(folder_count ? folder_count : 1, sizeof(BsaFileRec *));
    if (!folder_names || !folder_files) {
        free(folder_names);
        free(folder_files);
        free(folders);
        fclose(fp);
        return -1;
    }

    int rc = 0;
    for (uint32_t i = 0; i < folder_count; i++) {
        if (archive_flags & BSA_FLAG_DIR_NAMES) {
            uint8_t nlen = 0;
            if (fread(&nlen, 1, 1, fp) != 1) { rc = -1; goto cleanup; }
            folder_names[i] = (char *)calloc((size_t)nlen + 1, 1);
            if (!folder_names[i]) { rc = -1; goto cleanup; }
            if (nlen > 0 && fread(folder_names[i], 1, nlen, fp) != nlen) { rc = -1; goto cleanup; }
            folder_names[i][nlen] = '\0';
            sanitize_rel_path(folder_names[i]);
        } else {
            folder_names[i] = (char *)calloc(32, 1);
            if (!folder_names[i]) { rc = -1; goto cleanup; }
            snprintf(folder_names[i], 32, "folder_%04u", i);
        }

        if (folders[i].count > 0) {
            if (folders[i].count > file_count) { rc = -1; goto cleanup; }
            folder_files[i] = (BsaFileRec *)calloc(folders[i].count, sizeof(BsaFileRec));
            if (!folder_files[i]) { rc = -1; goto cleanup; }
            for (uint32_t j = 0; j < folders[i].count; j++) {
                uint8_t rec[16];
                if (fread(rec, 1, 16, fp) != 16) { rc = -1; goto cleanup; }
                folder_files[i][j].hash = rd_u64(rec);
                folder_files[i][j].size_flags = rd_u32(rec + 8);
                folder_files[i][j].offset = rd_u32(rec + 12);
            }
        }
    }

    uint8_t *file_names_blob = NULL;
    if ((archive_flags & BSA_FLAG_FILE_NAMES) && total_file_name_len > 0) {
        if (total_file_name_len > 64u * 1024u * 1024u) { rc = -1; goto cleanup; }
        file_names_blob = (uint8_t *)malloc(total_file_name_len + 1);
        if (!file_names_blob) { rc = -1; goto cleanup; }
        if (fread(file_names_blob, 1, total_file_name_len, fp) != total_file_name_len) {
            rc = -1;
            goto cleanup;
        }
        file_names_blob[total_file_name_len] = '\0';
    }

    uint64_t fsize = fs_file_size(bsa_path);
    size_t name_cursor = 0;
    uint32_t extracted = 0;
    uint64_t extracted_bytes = 0;
    int default_comp = (archive_flags & BSA_FLAG_COMPRESSED) ? 1 : 0;

    for (uint32_t i = 0; i < folder_count; i++) {
        for (uint32_t j = 0; j < folders[i].count; j++) {
            char fname[260];
            if (file_names_blob && name_cursor < total_file_name_len) {
                const char *s = (const char *)(file_names_blob + name_cursor);
                size_t slen = strnlen(s, total_file_name_len - name_cursor);
                size_t copy = slen < sizeof(fname) - 1 ? slen : sizeof(fname) - 1;
                memcpy(fname, s, copy);
                fname[copy] = '\0';
                name_cursor += slen + 1;
            } else {
                snprintf(fname, sizeof(fname), "file_%08llx.bin",
                         (unsigned long long)folder_files[i][j].hash);
            }
            sanitize_rel_path(fname);

            char rel[1024];
            if (folder_names[i] && folder_names[i][0]) {
                snprintf(rel, sizeof(rel), "%s/%s", folder_names[i], fname);
            } else {
                snprintf(rel, sizeof(rel), "%s", fname);
            }

            uint32_t raw_size = folder_files[i][j].size_flags & BSA_FILE_SIZE_MASK;
            int is_comp = default_comp ^ ((folder_files[i][j].size_flags & BSA_FILE_COMP_TOGGLE) ? 1 : 0);

            if (print_entries) {
                printf("%s\t%u\t%s\n", rel, raw_size, is_comp ? "zlib" : "raw");
            }

            if (!do_extract) continue;
            if (max_files > 0 && extracted >= max_files) goto done_loop;
            if (!matches_ext_filter(rel, ext_filter_csv)) continue;
            if (!bsa_is_safe_rel_path(rel)) continue;

            uint32_t data_off = folder_files[i][j].offset;
            if ((uint64_t)data_off + raw_size > fsize || raw_size > 128u * 1024u * 1024u) {
                continue;
            }

            if (fseek(fp, (long)data_off, SEEK_SET) != 0) continue;

            uint32_t payload_off = 0;
            uint32_t payload_size = raw_size;
            if (version == 104u && (archive_flags & BSA_FLAG_EMBED_NAMES)) {
                uint8_t enlen = 0;
                if (fread(&enlen, 1, 1, fp) != 1) continue;
                if ((uint32_t)enlen + 1u > raw_size) continue;
                if (fseek(fp, enlen, SEEK_CUR) != 0) continue;
                payload_off = (uint32_t)enlen + 1u;
                payload_size = raw_size - payload_off;
            }

            uint8_t *src = (uint8_t *)malloc(payload_size ? payload_size : 1);
            if (!src) continue;
            if (payload_size > 0 && fread(src, 1, payload_size, fp) != payload_size) {
                free(src);
                continue;
            }

            uint8_t *out_buf = src;
            size_t out_len = payload_size;
            uint8_t *inflated = NULL;

            if (is_comp && payload_size >= 4) {
                uint32_t orig_size = rd_u32(src);
                if (orig_size > 0 && orig_size <= 256u * 1024u * 1024u) {
                    inflated = (uint8_t *)malloc(orig_size);
                    if (inflated) {
                        uLongf dest_len = (uLongf)orig_size;
                        int zrc = uncompress(inflated, &dest_len, src + 4, (uLong)(payload_size - 4));
                        if (zrc == Z_OK) {
                            out_buf = inflated;
                            out_len = (size_t)dest_len;
                        } else {
                            free(inflated);
                            inflated = NULL;
                            free(src);
                            continue;
                        }
                    }
                }
            }

            char full_out[2048];
            snprintf(full_out, sizeof(full_out), "%s/%s", out_dir, rel);
            char parent[2048];
            snprintf(parent, sizeof(parent), "%s", full_out);
            char *slash = strrchr(parent, '/');
            if (slash) {
                *slash = '\0';
                fs_mkdir_p(parent);
            }

            FILE *ofp = fopen(full_out, "wb");
            if (ofp) {
                if (out_len > 0) fwrite(out_buf, 1, out_len, ofp);
                fclose(ofp);
                extracted++;
                extracted_bytes += out_len;
            }

            free(inflated);
            free(src);
        }
    }

done_loop:
    if (out_summary) {
        out_summary->version = version;
        out_summary->archive_flags = archive_flags;
        out_summary->folder_count = folder_count;
        out_summary->file_count = file_count;
        out_summary->extracted_count = extracted;
        out_summary->extracted_bytes = extracted_bytes;
    }

    free(file_names_blob);
cleanup:
    if (folder_names) {
        for (uint32_t i = 0; i < folder_count; i++) free(folder_names[i]);
        free(folder_names);
    }
    if (folder_files) {
        for (uint32_t i = 0; i < folder_count; i++) free(folder_files[i]);
        free(folder_files);
    }
    free(folders);
    fclose(fp);
    return rc;
}

static int bsa_ci_prefix(const char *s, const char *p) {
    while (*p) {
        if (tolower((unsigned char)*s) != tolower((unsigned char)*p)) return 0;
        s++; p++;
    }
    return 1;
}

static int bsa_load_rank(const char *name) {
    if (!name) return 99;
    const char *sl = strrchr(name, '/');
    const char *b = sl ? sl + 1 : name;
    if (bsa_ci_prefix(b, "fallout - meshes"))    return 0;
    if (bsa_ci_prefix(b, "fallout - textures.")) return 1;
    if (bsa_ci_prefix(b, "fallout - textures2")) return 2;
    if (bsa_ci_prefix(b, "fallout - sound"))     return 3;
    if (bsa_ci_prefix(b, "fallout - voices"))    return 4;
    if (bsa_ci_prefix(b, "fallout - misc"))      return 5;
    if (bsa_ci_prefix(b, "fallout"))             return 6;
    if (bsa_ci_prefix(b, "deadmoney"))           return 10;
    if (bsa_ci_prefix(b, "honesthearts"))        return 20;
    if (bsa_ci_prefix(b, "oldworldblues"))       return 30;
    if (bsa_ci_prefix(b, "lonesomeroad"))        return 40;
    if (bsa_ci_prefix(b, "gunrunnersarsenal"))   return 50;
    if (bsa_ci_prefix(b, "caravanpack") || bsa_ci_prefix(b, "classicpack") ||
        bsa_ci_prefix(b, "mercenarypack") || bsa_ci_prefix(b, "tribalpack")) return 60;
    return 70;
}

int bsa_compare_load_order(const char *a, const char *b) {
    int ra = bsa_load_rank(a);
    int rb = bsa_load_rank(b);
    if (ra != rb) return (ra < rb) ? -1 : 1;
    return strcasecmp(a ? a : "", b ? b : "");
}

int bsa_list_archive(const char *bsa_path, BsaSummary *out_summary, int print_entries) {
    return bsa_process(bsa_path, NULL, NULL, 0, 0, print_entries, out_summary);
}

int bsa_extract_archive(const char *bsa_path,
                        const char *out_dir,
                        const char *ext_filter_csv,
                        uint32_t max_files,
                        BsaSummary *out_summary) {
    fs_mkdir_p(out_dir);
    return bsa_process(bsa_path, out_dir, ext_filter_csv, max_files, 1, 0, out_summary);
}
