#include "pipeline_v2.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void bsa_normalize_path(const char *in, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    if (!in) { out[0] = '\0'; return; }
    while (*in == '/' || *in == '\\') in++;
    size_t j = 0;
    for (; in[0] && j + 1u < out_sz; in++) {
        char c = *in;
        if (c == '\\') c = '/';
        c = (char)tolower((unsigned char)c);
        if (c == '/' && j > 0 && out[j - 1] == '/') continue;
        out[j++] = c;
    }
    out[j] = '\0';
}

static int bsa_add_rec(BsaPool *pool, const BsaFileRec *rec) {
    if (pool->file_count >= pool->file_cap) {
        uint32_t ncap = pool->file_cap ? pool->file_cap * 2u : 1024u;
        BsaFileRec *nf = (BsaFileRec *)realloc(pool->files, (size_t)ncap * sizeof(BsaFileRec));
        if (!nf) return -1;
        pool->files = nf;
        pool->file_cap = ncap;
    }
    pool->files[pool->file_count++] = *rec;
    return 0;
}

static int bsa_index_archive(BsaPool *pool, const char *path, uint8_t arch_idx) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    uint8_t hdr[36];
    if (fread(hdr, 1, 36, fp) != 36 || memcmp(hdr, "BSA\0", 4) != 0) {
        fclose(fp);
        return -1;
    }
    uint32_t ver = rd32(hdr + 4);
    uint32_t off = rd32(hdr + 8);
    uint32_t flags = rd32(hdr + 12);
    uint32_t folder_cnt = rd32(hdr + 16);
    uint32_t file_cnt = rd32(hdr + 20);
    uint32_t fname_len = rd32(hdr + 28);
    if (ver != 104u || folder_cnt == 0u || file_cnt == 0u || folder_cnt > 200000u || file_cnt > 2000000u) {
        fclose(fp);
        return -1;
    }
    pool->archive_flags[arch_idx] = flags;

    if (fseek(fp, (long)off, SEEK_SET) != 0) { fclose(fp); return -1; }
    uint32_t *f_counts = (uint32_t *)malloc((size_t)folder_cnt * sizeof(uint32_t));
    if (!f_counts) { fclose(fp); return -1; }
    for (uint32_t i = 0; i < folder_cnt; i++) {
        uint8_t fr[16];
        if (fread(fr, 1, 16, fp) != 16) { free(f_counts); fclose(fp); return -1; }
        f_counts[i] = rd32(fr + 8);
    }

    typedef struct TmpEntry {
        uint32_t offset, raw_size;
        uint8_t  compressed;
        char     dir[96];
    } TmpEntry;
    TmpEntry *tmp = (TmpEntry *)calloc(file_cnt, sizeof(TmpEntry));
    if (!tmp) { free(f_counts); fclose(fp); return -1; }

    uint32_t idx = 0;
    int default_comp = (flags & 0x4u) ? 1 : 0;
    for (uint32_t i = 0; i < folder_cnt; i++) {
        char dname[96] = {0};
        if (flags & 0x1u) {
            int nlen = fgetc(fp);
            if (nlen <= 0 || nlen > 255) { free(tmp); free(f_counts); fclose(fp); return -1; }
            char rawd[256];
            if (fread(rawd, 1, (size_t)nlen, fp) != (size_t)nlen) {
                free(tmp); free(f_counts); fclose(fp); return -1;
            }
            rawd[nlen - 1] = '\0';
            bsa_normalize_path(rawd, dname, sizeof(dname));
        }
        for (uint32_t j = 0; j < f_counts[i]; j++) {
            uint8_t fe[16];
            if (fread(fe, 1, 16, fp) != 16) { free(tmp); free(f_counts); fclose(fp); return -1; }
            if (idx < file_cnt) {
                uint32_t sz_field = rd32(fe + 8);
                uint32_t foff = rd32(fe + 12);
                int toggle = (sz_field & 0x40000000u) ? 1 : 0;
                tmp[idx].raw_size = sz_field & 0x3FFFFFFFu;
                tmp[idx].offset = foff;
                tmp[idx].compressed = (uint8_t)(default_comp ^ toggle);
                snprintf(tmp[idx].dir, sizeof(tmp[idx].dir), "%s", dname);
                idx++;
            }
        }
    }

    char *fnames = (char *)calloc(1, fname_len + 2u);
    if (fnames && fname_len > 0u) {
        if (fread(fnames, 1, fname_len, fp) != fname_len) {
            free(fnames); free(tmp); free(f_counts); fclose(fp); return -1;
        }
    }

    const char *p = fnames ? fnames : "";
    const char *end = fnames ? (fnames + fname_len) : p;
    for (uint32_t i = 0; i < idx; i++) {
        const char *fn = (p < end) ? p : "";
        while (p < end && *p) p++;
        if (p < end) p++;

        BsaFileRec rec;
        memset(&rec, 0, sizeof(rec));
        char joined[256];
        if (tmp[i].dir[0]) snprintf(joined, sizeof(joined), "%s/%s", tmp[i].dir, fn);
        else snprintf(joined, sizeof(joined), "%s", fn);
        bsa_normalize_path(joined, rec.rel_path, sizeof(rec.rel_path));
        rec.path_hash = fnv2_hash_str_ci(rec.rel_path);
        rec.offset = tmp[i].offset;
        rec.raw_size = tmp[i].raw_size;
        rec.compressed = tmp[i].compressed;
        rec.archive_idx = arch_idx;
        if (bsa_add_rec(pool, &rec) != 0) break;
    }

    free(fnames);
    free(tmp);
    free(f_counts);
    fclose(fp);
    return 0;
}

static int bsa_rec_cmp(const void *a, const void *b) {
    const BsaFileRec *ra = (const BsaFileRec *)a;
    const BsaFileRec *rb = (const BsaFileRec *)b;
    if (ra->path_hash < rb->path_hash) return -1;
    if (ra->path_hash > rb->path_hash) return 1;
    int sc = strcmp(ra->rel_path, rb->rel_path);
    if (sc != 0) return sc;
    /* Higher archive_idx (later DLC / override BSA) sorts FIRST so overrides win! */
    return (int)rb->archive_idx - (int)ra->archive_idx;
}

static int has_ci_suffix(const char *name, const char *ext) {
    size_t nl = strlen(name), el = strlen(ext);
    if (nl < el) return 0;
    const char *s = name + nl - el;
    for (size_t i = 0; i < el; i++) {
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)ext[i])) return 0;
    }
    return 1;
}

static int ci_starts_with(const char *s, const char *pre) {
    while (*pre) {
        if (tolower((unsigned char)*s++) != tolower((unsigned char)*pre++)) return 0;
    }
    return 1;
}

static int bsa_name_priority(const char *name) {
    if (ci_starts_with(name, "fallout - ")) return 0;
    if (ci_starts_with(name, "deadmoney")) return 1;
    if (ci_starts_with(name, "honesthearts")) return 2;
    if (ci_starts_with(name, "oldworldblues")) return 3;
    if (ci_starts_with(name, "lonesomeroad")) return 4;
    if (ci_starts_with(name, "gunrunnersarsenal")) return 5;
    return 6;
}

static int bsa_fname_cmp(const void *a, const void *b) {
    const char *sa = (const char *)a;
    const char *sb = (const char *)b;
    int pa = bsa_name_priority(sa), pb = bsa_name_priority(sb);
    if (pa != pb) return pa - pb;
    for (; *sa && *sb; sa++, sb++) {
        int ca = tolower((unsigned char)*sa), cb = tolower((unsigned char)*sb);
        if (ca != cb) return ca - cb;
    }
    return tolower((unsigned char)*sa) - tolower((unsigned char)*sb);
}

int bsa_pool_open(BsaPool *pool, const char *data_dir) {
    if (!pool || !data_dir) return -1;
    memset(pool, 0, sizeof(*pool));
    snprintf(pool->data_dir, sizeof(pool->data_dir), "%s", data_dir);

    DIR *d = opendir(data_dir);
    if (!d) return -1;
    char names[BSA_MAX_ARCHIVES][256];
    uint32_t nnames = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        if (!has_ci_suffix(ent->d_name, ".bsa")) continue;
        if (nnames >= BSA_MAX_ARCHIVES) break;
        snprintf(names[nnames++], sizeof(names[0]), "%s", ent->d_name);
    }
    closedir(d);

    /* Deterministic Fallout: New Vegas BSA load order (base first, then DLCs) */
    if (nnames > 1u) qsort(names, nnames, sizeof(names[0]), bsa_fname_cmp);

    for (uint32_t i = 0; i < nnames; i++) {
        uint8_t ai = (uint8_t)pool->archive_count;
        snprintf(pool->archive_paths[ai], sizeof(pool->archive_paths[ai]),
                 "%.250s/%.250s", data_dir, names[i]);
        if (bsa_index_archive(pool, pool->archive_paths[ai], ai) == 0) {
            pool->archive_count++;
        }
    }

    if (pool->file_count > 1u) {
        qsort(pool->files, pool->file_count, sizeof(BsaFileRec), bsa_rec_cmp);
    }
    return 0;
}

static int read_loose_file(const char *data_dir, const char *norm_rel,
                           uint8_t **out_buf, uint32_t *out_sz) {
    char full[768];
    snprintf(full, sizeof(full), "%s/%s", data_dir, norm_rel);
    FILE *fp = fopen(full, "rb");
    if (!fp) return -1;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz <= 0 || sz > 64 * 1024 * 1024L) { fclose(fp); return -1; }
    fseek(fp, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(fp); return -1; }
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp); return -1;
    }
    fclose(fp);
    *out_buf = buf;
    *out_sz = (uint32_t)sz;
    return 0;
}

int bsa_pool_read(const BsaPool *pool, const char *rel_path,
                  uint8_t **out_buf, uint32_t *out_sz) {
    if (!pool || !rel_path || !out_buf || !out_sz) return -1;
    *out_buf = NULL; *out_sz = 0;

    char norm[192];
    bsa_normalize_path(rel_path, norm, sizeof(norm));
    if (read_loose_file(pool->data_dir, norm, out_buf, out_sz) == 0) return 0;

    uint32_t h = fnv2_hash_str_ci(norm);
    uint32_t lo = 0, hi = pool->file_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (pool->files[mid].path_hash < h) lo = mid + 1u;
        else hi = mid;
    }
    const BsaFileRec *found = NULL;
    for (uint32_t i = lo; i < pool->file_count && pool->files[i].path_hash == h; i++) {
        if (strcmp(pool->files[i].rel_path, norm) == 0) {
            found = &pool->files[i];
            break;
        }
    }
    if (!found) return -1;

    FILE *fp = fopen(pool->archive_paths[found->archive_idx], "rb");
    if (!fp) return -1;
    if (fseek(fp, (long)found->offset, SEEK_SET) != 0) { fclose(fp); return -1; }

    uint32_t rem = found->raw_size;
    if (pool->archive_flags[found->archive_idx] & 0x100u) {
        int nl = fgetc(fp);
        if (nl < 0 || (uint32_t)(nl + 1) > rem) { fclose(fp); return -1; }
        fseek(fp, nl, SEEK_CUR);
        rem -= (uint32_t)(nl + 1);
    }

    if (found->compressed) {
        if (rem < 4u) { fclose(fp); return -1; }
        uint8_t u4[4];
        if (fread(u4, 1, 4, fp) != 4) { fclose(fp); return -1; }
        uint32_t uncomp_sz = rd32(u4);
        rem -= 4u;
        if (uncomp_sz == 0u || uncomp_sz > 64u * 1024u * 1024u) { fclose(fp); return -1; }
        uint8_t *cbuf = (uint8_t *)malloc(rem);
        uint8_t *ubuf = (uint8_t *)malloc(uncomp_sz);
        if (!cbuf || !ubuf || fread(cbuf, 1, rem, fp) != rem) {
            free(cbuf); free(ubuf); fclose(fp); return -1;
        }
        fclose(fp);
        uLongf dst_len = (uLongf)uncomp_sz;
        int zrc = uncompress(ubuf, &dst_len, cbuf, (uLong)rem);
        free(cbuf);
        if (zrc != Z_OK) { free(ubuf); return -1; }
        *out_buf = ubuf;
        *out_sz = (uint32_t)dst_len;
        return 0;
    }

    uint8_t *buf = (uint8_t *)malloc(rem ? rem : 1u);
    if (!buf || (rem && fread(buf, 1, rem, fp) != rem)) {
        free(buf); fclose(fp); return -1;
    }
    fclose(fp);
    *out_buf = buf;
    *out_sz = rem;
    return 0;
}

void bsa_pool_close(BsaPool *pool) {
    if (!pool) return;
    free(pool->files);
    memset(pool, 0, sizeof(*pool));
}
