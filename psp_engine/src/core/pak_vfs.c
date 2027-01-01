#include "engine_v2.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int has_pack_ext(const char *nm) {
    size_t l = strlen(nm);
    if (l < 5u) return 0;
    const char *e = nm + l - 5u;
    int is_ppak = (e[0] == '.' && tolower((unsigned char)e[1]) == 'p' &&
                   tolower((unsigned char)e[2]) == 'p' && tolower((unsigned char)e[3]) == 'a' &&
                   tolower((unsigned char)e[4]) == 'k');
    int is_pvpk = (e[0] == '.' && tolower((unsigned char)e[1]) == 'p' &&
                   tolower((unsigned char)e[2]) == 'v' && tolower((unsigned char)e[3]) == 'p' &&
                   tolower((unsigned char)e[4]) == 'k');
    return is_ppak || is_pvpk;
}

static int pack_sort_rank(const char *path, int is_sidecar) {
    const char *base = strrchr(path, '/');
    base = base ? (base + 1) : path;
    int r = is_sidecar ? 50 : 0;
    if (strncmp(base, "world_core", 10) == 0) return r + 0;
    if (strncmp(base, "dlc_", 4) == 0)        return r + 20;
    if (strncmp(base, "voices_", 7) == 0)     return r + 30;
    return r + 10;
}

static int mounted_pack_cmp(const void *a, const void *b) {
    const MountedPack *pa = (const MountedPack *)a;
    const MountedPack *pb = (const MountedPack *)b;
    int ra = pack_sort_rank(pa->path, pa->is_sidecar);
    int rb = pack_sort_rank(pb->path, pb->is_sidecar);
    if (ra != rb) return ra - rb;
    return strcmp(pa->path, pb->path);
}

static int mount_single_pack(PakVfs *vfs, const char *path, int is_sidecar) {
    if (!vfs || !path || vfs->pack_count >= FNV2_MAX_PACK_FILES) return -1;
    for (uint32_t i = 0; i < vfs->pack_count; i++) {
        if (strcmp(vfs->packs[i].path, path) == 0) return 0; /* already mounted */
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;

    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsz < (long)sizeof(Fnv2PackHeader)) { fclose(fp); return -1; }

    Fnv2PackHeader hdr;
    if (fread(&hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) { fclose(fp); return -1; }
    if ((hdr.magic != FNV2_MAGIC_PPAK && hdr.magic != FNV2_MAGIC_PVPK) ||
        hdr.version != FNV2_FORMAT_VERSION || hdr.entry_count == 0u ||
        hdr.entry_count > 500000u || hdr.total_bytes > (uint32_t)fsz) {
        fclose(fp); return -1;
    }
    uint64_t table_end = (uint64_t)hdr.table_offset + (uint64_t)hdr.entry_count * (uint64_t)sizeof(Fnv2PackEntry);
    if (table_end > (uint64_t)fsz) { fclose(fp); return -1; }
    Fnv2PackEntry *ents = (Fnv2PackEntry *)malloc((size_t)hdr.entry_count * sizeof(Fnv2PackEntry));
    if (!ents) { fclose(fp); return -1; }
    if (fseek(fp, (long)hdr.table_offset, SEEK_SET) != 0 ||
        fread(ents, sizeof(Fnv2PackEntry), hdr.entry_count, fp) != hdr.entry_count) {
        free(ents); fclose(fp); return -1;
    }

    for (uint32_t i = 0; i < hdr.entry_count; i++) {
        uint64_t end = (uint64_t)ents[i].offset + (uint64_t)ents[i].size;
        if (end > (uint64_t)fsz) { free(ents); fclose(fp); return -1; }
    }

    /* Keep persistent open FILE* handle to eliminate per-record fopen/fclose stalls! */
    MountedPack *mp = &vfs->packs[vfs->pack_count++];
    snprintf(mp->path, sizeof(mp->path), "%.255s", path);
    mp->hdr = hdr;
    mp->entries = ents;
    mp->fp = fp;
    mp->is_sidecar = is_sidecar;
    return 0;
}

static void scan_pack_dir(PakVfs *vfs, const char *dir_path, int is_sidecar) {
    if (!dir_path || !dir_path[0]) return;
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        if (!has_pack_ext(ent->d_name)) continue;
        char full[256];
        snprintf(full, sizeof(full), "%.200s/%.50s", dir_path, ent->d_name);
        mount_single_pack(vfs, full, is_sidecar);
    }
    closedir(d);
}

int pak_vfs_mount(PakVfs *vfs, const char *argv0, const char *extra_sidecar_dir) {
    if (!vfs) return -1;
    memset(vfs, 0, sizeof(*vfs));

    if (argv0 && argv0[0]) {
        const char *sl = strrchr(argv0, '/');
        if (sl && (size_t)(sl - argv0) < sizeof(vfs->base_dir)) {
            size_t n = (size_t)(sl - argv0);
            memcpy(vfs->base_dir, argv0, n);
            vfs->base_dir[n] = '\0';
        }
    }
    if (!vfs->base_dir[0]) snprintf(vfs->base_dir, sizeof(vfs->base_dir), ".");

    char pdir[320];
    snprintf(pdir, sizeof(pdir), "%.240s/data/packs", vfs->base_dir);
    scan_pack_dir(vfs, pdir, 0);

#ifdef TARGET_PSP
    if (vfs->pack_count == 0u) {
        scan_pack_dir(vfs, "disc0:/PSP_GAME/SYSDIR/data/packs", 0);
        if (vfs->pack_count > 0u) snprintf(vfs->base_dir, sizeof(vfs->base_dir), "disc0:/PSP_GAME/SYSDIR");
    }
    if (vfs->pack_count == 0u) {
        scan_pack_dir(vfs, "disc0:/PSP_GAME/USRDIR/data/packs", 0);
        if (vfs->pack_count > 0u) snprintf(vfs->base_dir, sizeof(vfs->base_dir), "disc0:/PSP_GAME/USRDIR");
    }
    scan_pack_dir(vfs, "ms0:/PSP/GAME/FNVPSP/packs", 1);
    scan_pack_dir(vfs, "ef0:/PSP/GAME/FNVPSP/packs", 1);
    snprintf(vfs->sidecar_dir, sizeof(vfs->sidecar_dir), "ms0:/PSP/GAME/FNVPSP/packs");
#endif

    if (extra_sidecar_dir && extra_sidecar_dir[0]) {
        snprintf(vfs->sidecar_dir, sizeof(vfs->sidecar_dir), "%.255s", extra_sidecar_dir);
        snprintf(pdir, sizeof(pdir), "%.240s/packs", extra_sidecar_dir);
        scan_pack_dir(vfs, pdir, 1);
        scan_pack_dir(vfs, extra_sidecar_dir, 1);
    }

    /* Deterministic load-order sort: world_core first, DLC & sidecars higher so reverse lookup lets DLCs override! */
    if (vfs->pack_count > 1u) {
        qsort(vfs->packs, vfs->pack_count, sizeof(MountedPack), mounted_pack_cmp);
    }
    return (vfs->pack_count > 0u) ? 0 : -1;
}

static const Fnv2PackEntry *bsearch_pack(const MountedPack *mp, uint32_t kind, uint32_t key) {
    uint32_t lo = 0, hi = mp->hdr.entry_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        const Fnv2PackEntry *e = &mp->entries[mid];
        if (e->kind < kind || (e->kind == kind && e->key < key)) lo = mid + 1u;
        else hi = mid;
    }
    if (lo < mp->hdr.entry_count && mp->entries[lo].kind == kind && mp->entries[lo].key == key) {
        return &mp->entries[lo];
    }
    return NULL;
}

int pak_vfs_read_record(const PakVfs *vfs, uint32_t kind, uint32_t key,
                        void **out_buf, uint32_t *out_sz) {
    if (!vfs || !out_buf || !out_sz) return -1;
    *out_buf = NULL; *out_sz = 0;

    /* Search highest-priority (DLC / sidecar) packs FIRST! */
    for (int i = (int)vfs->pack_count - 1; i >= 0; i--) {
        const MountedPack *mp = &vfs->packs[i];
        const Fnv2PackEntry *e = bsearch_pack(mp, kind, key);
        if (!e || e->size == 0u) continue;
        FILE *fp = (FILE *)mp->fp;
        if (!fp) continue;
        uint8_t *buf = (uint8_t *)malloc(e->size);
        if (!buf) return -1;
        if (fseek(fp, (long)e->offset, SEEK_SET) != 0 ||
            fread(buf, 1, e->size, fp) != e->size) {
            free(buf); continue;
        }
        *out_buf = buf; *out_sz = e->size;
        return 0;
    }
    return -1;
}

int pak_vfs_read_range(const PakVfs *vfs, uint32_t pack_id, uint32_t offset, uint32_t size,
                       void **out_buf) {
    if (!vfs || !out_buf || size == 0u || size > 4u * 1024u * 1024u) return -1;
    *out_buf = NULL;
    uint32_t target_hdr_id = 10u + pack_id; /* voices_base=10, deadmoney=11, ... */
    for (uint32_t i = 0; i < vfs->pack_count; i++) {
        const MountedPack *mp = &vfs->packs[i];
        if (mp->hdr.magic != FNV2_MAGIC_PVPK) continue;
        if (mp->hdr.pack_id != target_hdr_id && mp->hdr.pack_id != pack_id) continue;
        if ((uint64_t)offset + (uint64_t)size > (uint64_t)mp->hdr.total_bytes) return -1;
        FILE *fp = (FILE *)mp->fp;
        if (!fp) return -1;
        uint8_t *buf = (uint8_t *)malloc(size);
        if (!buf) return -1;
        if (fseek(fp, (long)offset, SEEK_SET) != 0 || fread(buf, 1, size, fp) != size) {
            free(buf); return -1;
        }
        *out_buf = buf;
        return 0;
    }
    return -1;
}

int pak_vfs_read_file(const PakVfs *vfs, const char *rel_path,
                      void **out_buf, uint32_t *out_sz) {
    if (!vfs || !rel_path || !out_buf || !out_sz) return -1;
    *out_buf = NULL; *out_sz = 0;
    const char *roots[2] = { vfs->base_dir, vfs->sidecar_dir };
    for (int r = 0; r < 2; r++) {
        if (!roots[r][0]) continue;
        char full[512];
        snprintf(full, sizeof(full), "%.255s/%.250s", roots[r], rel_path);
        FILE *fp = fopen(full, "rb");
        if (!fp) continue;
        fseek(fp, 0, SEEK_END);
        long sz = ftell(fp);
        if (sz <= 0 || sz > 32 * 1024 * 1024L) { fclose(fp); continue; }
        fseek(fp, 0, SEEK_SET);
        uint8_t *buf = (uint8_t *)malloc((size_t)sz);
        if (!buf || fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
            free(buf); fclose(fp); continue;
        }
        fclose(fp);
        *out_buf = buf; *out_sz = (uint32_t)sz;
        return 0;
    }
    return -1;
}

void pak_vfs_unmount(PakVfs *vfs) {
    if (!vfs) return;
    for (uint32_t i = 0; i < vfs->pack_count; i++) {
        if (vfs->packs[i].fp) fclose((FILE *)vfs->packs[i].fp);
        free(vfs->packs[i].entries);
    }
    memset(vfs, 0, sizeof(*vfs));
}
