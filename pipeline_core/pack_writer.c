#include "pipeline_v2.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR_RAW(p) _mkdir(p)
#else
#define MKDIR_RAW(p) mkdir((p), 0755)
#endif

int pipeline_mkdir_p(const char *path) {
    if (!path || !path[0]) return -1;
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1u && (tmp[len - 1u] == '/' || tmp[len - 1u] == '\\')) tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char saved = *p;
            *p = '\0';
            if (tmp[0] && !(strlen(tmp) == 2u && tmp[1] == ':')) {
                if (MKDIR_RAW(tmp) != 0 && errno != EEXIST) {
                    struct stat st;
                    if (stat(tmp, &st) != 0 || !S_ISDIR(st.st_mode)) return -1;
                }
            }
            *p = saved;
        }
    }
    if (MKDIR_RAW(tmp) != 0 && errno != EEXIST) {
        struct stat st;
        if (stat(tmp, &st) != 0 || !S_ISDIR(st.st_mode)) return -1;
    }
    return 0;
}

typedef struct PackItem {
    uint32_t kind;
    uint32_t key;
    uint8_t *data;
    uint32_t size;
} PackItem;

struct PackBuilder {
    uint32_t  magic;
    uint32_t  pack_id;
    uint16_t  flags;
    PackItem *items;
    uint32_t  count;
    uint32_t  cap;
};

PackBuilder *pack_builder_new(uint32_t magic, uint32_t pack_id, uint16_t flags) {
    PackBuilder *pb = (PackBuilder *)calloc(1, sizeof(PackBuilder));
    if (!pb) return NULL;
    pb->magic = magic; pb->pack_id = pack_id; pb->flags = flags;
    return pb;
}

uint32_t pack_builder_count(const PackBuilder *pb) { return pb ? pb->count : 0u; }

int pack_builder_add(PackBuilder *pb, uint32_t kind, uint32_t key,
                     const void *data, uint32_t size) {
    if (!pb || !data || size == 0u) return -1;
    for (uint32_t i = 0; i < pb->count; i++) {
        if (pb->items[i].kind == kind && pb->items[i].key == key) {
            uint8_t *cp = (uint8_t *)malloc(size);
            if (!cp) return -1;
            memcpy(cp, data, size);
            free(pb->items[i].data);
            pb->items[i].data = cp; pb->items[i].size = size;
            return 0;
        }
    }
    if (pb->count >= pb->cap) {
        uint32_t nc = pb->cap ? (pb->cap * 2u) : 128u;
        PackItem *ni = (PackItem *)realloc(pb->items, (size_t)nc * sizeof(PackItem));
        if (!ni) return -1;
        pb->items = ni; pb->cap = nc;
    }
    uint8_t *cp = (uint8_t *)malloc(size);
    if (!cp) return -1;
    memcpy(cp, data, size);
    pb->items[pb->count].kind = kind; pb->items[pb->count].key = key;
    pb->items[pb->count].data = cp;   pb->items[pb->count].size = size;
    pb->count++;
    return 0;
}

static int pack_item_cmp(const void *a, const void *b) {
    const PackItem *ia = (const PackItem *)a;
    const PackItem *ib = (const PackItem *)b;
    if (ia->kind < ib->kind) return -1;
    if (ia->kind > ib->kind) return 1;
    if (ia->key < ib->key) return -1;
    if (ia->key > ib->key) return 1;
    return 0;
}

int pack_builder_write(PackBuilder *pb, const char *path) {
    if (!pb || !path) return -1;
    if (pb->count > 1u) qsort(pb->items, pb->count, sizeof(PackItem), pack_item_cmp);

    uint32_t table_off = (uint32_t)sizeof(Fnv2PackHeader);
    uint32_t table_sz  = pb->count * (uint32_t)sizeof(Fnv2PackEntry);
    uint32_t pay_off   = (table_off + table_sz + 15u) & ~15u;

    Fnv2PackEntry *entries = (Fnv2PackEntry *)calloc(pb->count ? pb->count : 1u, sizeof(Fnv2PackEntry));
    if (!entries) return -1;

    uint32_t cur = pay_off;
    for (uint32_t i = 0; i < pb->count; i++) {
        entries[i].kind = pb->items[i].kind;
        entries[i].key  = pb->items[i].key;
        entries[i].offset = cur;
        entries[i].size   = pb->items[i].size;
        cur = (cur + pb->items[i].size + 15u) & ~15u;
    }

    Fnv2PackHeader hdr; memset(&hdr, 0, sizeof(hdr));
    hdr.magic = pb->magic; hdr.version = FNV2_FORMAT_VERSION;
    hdr.flags = pb->flags; hdr.entry_count = pb->count;
    hdr.table_offset = table_off; hdr.payload_offset = pay_off;
    hdr.total_bytes = cur; hdr.pack_id = pb->pack_id;

    FILE *fp = fopen(path, "wb");
    if (!fp) { free(entries); return -1; }
    static const uint8_t zpad[16] = {0};

    int ok = (fwrite(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
    if (ok && pb->count > 0u) ok = (fwrite(entries, sizeof(Fnv2PackEntry), pb->count, fp) == pb->count);
    uint32_t written = table_off + table_sz;
    if (ok && written < pay_off) {
        ok = (fwrite(zpad, 1, pay_off - written, fp) == (size_t)(pay_off - written));
        written = pay_off;
    }
    for (uint32_t i = 0; ok && i < pb->count; i++) {
        ok = (fwrite(pb->items[i].data, 1, pb->items[i].size, fp) == pb->items[i].size);
        written += pb->items[i].size;
        uint32_t next_off = (written + 15u) & ~15u;
        if (ok && next_off > written) {
            ok = (fwrite(zpad, 1, next_off - written, fp) == (size_t)(next_off - written));
            written = next_off;
        }
    }
    if (fclose(fp) != 0) ok = 0;
    free(entries);
    return ok ? 0 : -1;
}

void pack_builder_free(PackBuilder *pb) {
    if (!pb) return;
    for (uint32_t i = 0; i < pb->count; i++) free(pb->items[i].data);
    free(pb->items); free(pb);
}

int serialize_pmdl_blob(const CompiledModel *m, uint8_t **out_buf, uint32_t *out_sz) {
    if (!m || !out_buf || !out_sz) return -1;
    uint32_t sm_sz  = (uint32_t)m->hdr.submesh_count * (uint32_t)sizeof(Fnv2Submesh);
    uint32_t v_sz   = m->hdr.vertex_count * (uint32_t)sizeof(Fnv2Vertex);
    uint32_t i_sz   = ((m->hdr.index_count * 2u) + 3u) & ~3u;
    uint32_t w_sz   = m->hdr.skin_weight_count * (uint32_t)sizeof(Fnv2SkinWeight);
    uint32_t c_sz   = m->hdr.col_tri_count * (uint32_t)sizeof(Fnv2ColTri);
    uint32_t tot    = (uint32_t)sizeof(Fnv2ModelHeader) + sm_sz + v_sz + i_sz + w_sz + c_sz;

    uint8_t *buf = (uint8_t *)calloc(1, tot);
    if (!buf) return -1;
    uint32_t p = 0;
    memcpy(buf + p, &m->hdr, sizeof(Fnv2ModelHeader)); p += (uint32_t)sizeof(Fnv2ModelHeader);
    if (sm_sz) { memcpy(buf + p, m->submeshes, sm_sz); p += sm_sz; }
    if (v_sz && m->verts) { memcpy(buf + p, m->verts, v_sz); p += v_sz; }
    if (m->hdr.index_count && m->indices) { memcpy(buf + p, m->indices, m->hdr.index_count * 2u); p += i_sz; }
    if (w_sz && m->weights) { memcpy(buf + p, m->weights, w_sz); p += w_sz; }
    if (c_sz && m->col_tris) { memcpy(buf + p, m->col_tris, c_sz); p += c_sz; }
    *out_buf = buf; *out_sz = tot;
    return 0;
}

int serialize_ptex_blob(const CompiledTex *t, uint8_t **out_buf, uint32_t *out_sz) {
    if (!t || !t->payload || !out_buf || !out_sz) return -1;
    uint32_t tot = (uint32_t)sizeof(Fnv2TexHeader) + t->hdr.data_size;
    uint8_t *buf = (uint8_t *)malloc(tot);
    if (!buf) return -1;
    memcpy(buf, &t->hdr, sizeof(Fnv2TexHeader));
    memcpy(buf + sizeof(Fnv2TexHeader), t->payload, t->hdr.data_size);
    *out_buf = buf; *out_sz = tot;
    return 0;
}

int serialize_panm_blob(const CompiledAnim *a, uint8_t **out_buf, uint32_t *out_sz) {
    if (!a || !a->keys || !out_buf || !out_sz) return -1;
    uint32_t k_sz = (uint32_t)a->hdr.frame_count * (uint32_t)a->hdr.bone_count * (uint32_t)sizeof(Fnv2BoneKey);
    uint32_t tot = (uint32_t)sizeof(Fnv2AnimHeader) + k_sz;
    uint8_t *buf = (uint8_t *)malloc(tot);
    if (!buf) return -1;
    memcpy(buf, &a->hdr, sizeof(Fnv2AnimHeader));
    memcpy(buf + sizeof(Fnv2AnimHeader), a->keys, k_sz);
    *out_buf = buf; *out_sz = tot;
    return 0;
}

int serialize_pcel_blob(const EsmCellDef *c, uint8_t **out_buf, uint32_t *out_sz) {
    if (!c || !out_buf || !out_sz) return -1;
    uint32_t r_sz = c->ref_count * (uint32_t)sizeof(Fnv2CellRef);
    uint32_t tot = (uint32_t)sizeof(Fnv2CellHeader) + r_sz;
    uint8_t *buf = (uint8_t *)malloc(tot);
    if (!buf) return -1;
    Fnv2CellHeader h = c->hdr; h.ref_count = c->ref_count;
    memcpy(buf, &h, sizeof(Fnv2CellHeader));
    if (r_sz && c->refs) memcpy(buf + sizeof(Fnv2CellHeader), c->refs, r_sz);
    *out_buf = buf; *out_sz = tot;
    return 0;
}

int serialize_plnd_blob(const EsmLandCell *l, uint32_t baked_tex_id,
                        uint8_t **out_buf, uint32_t *out_sz) {
    if (!l || !out_buf || !out_sz) return -1;
    const uint32_t n = FNV2_LAND_GRID_DIM * FNV2_LAND_GRID_DIM;
    uint32_t tot = (uint32_t)sizeof(Fnv2LandHeader) + n * 4u + n * 4u;
    uint8_t *buf = (uint8_t *)malloc(tot);
    if (!buf) return -1;
    Fnv2LandHeader h; memset(&h, 0, sizeof(h));
    h.magic = FNV2_MAGIC_PLND; h.version = FNV2_FORMAT_VERSION; h.grid_dim = FNV2_LAND_GRID_DIM;
    h.worldspace_id = l->worldspace_id; h.cell_x = l->cell_x; h.cell_y = l->cell_y;
    h.cell_origin_x = (float)l->cell_x * 64.0f; h.cell_origin_z = (float)l->cell_y * 64.0f;
    h.cell_size_m = 64.0f; h.water_height = l->water_height; h.baked_tex_id = baked_tex_id;
    uint32_t p = 0;
    memcpy(buf + p, &h, sizeof(h)); p += (uint32_t)sizeof(h);
    memcpy(buf + p, l->heights, n * 4u); p += n * 4u;
    memcpy(buf + p, l->vcolors, n * 4u);
    *out_buf = buf; *out_sz = tot;
    return 0;
}
