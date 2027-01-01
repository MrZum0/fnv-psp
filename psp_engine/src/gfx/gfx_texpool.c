#include "gfx/gfx_internal.h"

#include <stdlib.h>
#include <string.h>

#ifdef TARGET_PSP
#include <pspgu.h>
#include <pspge.h>
#include <pspkernel.h>
#include <malloc.h>
#endif

#define MAX_TEX_SLOTS_4MB 384u
#define MAX_TEX_SLOTS_2MB 256u

typedef struct TexSlot {
    int      used;
    int      pinned;
    int      in_ram;
    uint32_t tex_id;
    uint32_t last_tick;
    uint32_t bytes;
    uint16_t width, height;
    uint8_t  format, mip_levels, swizzled, has_clut;
    uint8_t *base_ptr;
    uint8_t *clut_ptr;
    uint8_t *mip_ptrs[3];
    uint16_t mip_w[3], mip_h[3];
} TexSlot;

static TexSlot  g_slots[MAX_TEX_SLOTS_4MB];
static uint32_t g_max_slots = MAX_TEX_SLOTS_2MB;
static uint32_t g_vram_total = 2u * 1024u * 1024u;
static uint32_t g_vram_cursor = VRAM_FB_Z_END;
static uint32_t g_lru_tick = 1u;

uint32_t gfx_texpool_used_bytes(void)  { return g_vram_cursor; }
uint32_t gfx_texpool_total_bytes(void) { return g_vram_total; }
uint32_t gfx_texpool_slot_count(void)  { return g_max_slots; }

void gfx_texpool_reset(uint32_t edram_bytes) {
    for (uint32_t i = 0; i < MAX_TEX_SLOTS_4MB; i++) {
        if (g_slots[i].used && g_slots[i].in_ram && g_slots[i].base_ptr) {
            free(g_slots[i].base_ptr);
        }
    }
    memset(g_slots, 0, sizeof(g_slots));
    g_vram_total = (edram_bytes >= 4u * 1024u * 1024u) ? (4u * 1024u * 1024u) : (2u * 1024u * 1024u);
    g_max_slots  = (g_vram_total >= 4u * 1024u * 1024u) ? MAX_TEX_SLOTS_4MB : MAX_TEX_SLOTS_2MB;
    g_vram_cursor = VRAM_FB_Z_END;
    g_lru_tick = 1u;
}

static void *alloc_ram_64(uint32_t bytes) {
    uint32_t al = (bytes + 63u) & ~63u;
#ifdef TARGET_PSP
    return memalign(64, al);
#else
    return calloc(1, al);
#endif
}

int gfx_texpool_upload(const Fnv2TexHeader *hdr, const uint8_t *payload, int pinned) {
    if (!hdr || !payload || hdr->data_size == 0u) return -1;
    for (uint32_t i = 0; i < g_max_slots; i++) {
        if (g_slots[i].used && g_slots[i].tex_id == hdr->tex_id) {
            g_slots[i].last_tick = g_lru_tick++;
            return (int)i;
        }
    }

    uint32_t aligned = (hdr->data_size + 63u) & ~63u;
    int slot = -1;
    int in_ram = 0;
    uint8_t *dst = NULL;

    for (uint32_t i = 0; i < g_max_slots; i++) {
        if (!g_slots[i].used) { slot = (int)i; break; }
    }
    if (slot >= 0) {
#ifdef TARGET_PSP
        if (g_vram_cursor + aligned <= g_vram_total) {
            dst = (uint8_t *)sceGeEdramGetAddr() + g_vram_cursor;
            g_vram_cursor += aligned;
            in_ram = 0;
        } else {
            dst = (uint8_t *)alloc_ram_64(aligned);
            if (!dst) return -1;
            in_ram = 1;
        }
#else
        if (g_vram_cursor + aligned <= g_vram_total) g_vram_cursor += aligned;
        dst = (uint8_t *)alloc_ram_64(aligned);
        if (!dst) return -1;
        in_ram = 1;
#endif
    } else {
        uint32_t oldest = 0xFFFFFFFFu;
        for (uint32_t i = 0; i < g_max_slots; i++) {
            if (!g_slots[i].used || g_slots[i].pinned) continue;
            if (!g_slots[i].in_ram && g_slots[i].bytes < aligned) continue;
            if (g_slots[i].last_tick < oldest) { oldest = g_slots[i].last_tick; slot = (int)i; }
        }
        if (slot < 0) return -1;
        if (g_slots[slot].in_ram) {
            free(g_slots[slot].base_ptr);
            dst = (uint8_t *)alloc_ram_64(aligned);
            if (!dst) { g_slots[slot].used = 0; g_slots[slot].base_ptr = NULL; return -1; }
            in_ram = 1;
        } else {
            dst = g_slots[slot].base_ptr;
            in_ram = 0;
        }
    }

    /* Safe standard memcpy (NEVER VFPU EDRAM stores, NEVER DCache writeback on VRAM!) */
    memcpy(dst, payload, hdr->data_size);
#ifdef TARGET_PSP
    if (in_ram) {
        sceKernelDcacheWritebackRange(dst, (int)aligned);
    }
#endif

    TexSlot *t = &g_slots[slot];
    t->used = 1;
    t->pinned = pinned;
    t->in_ram = in_ram;
    t->tex_id = hdr->tex_id;
    t->last_tick = g_lru_tick++;
    t->bytes = aligned;
    t->width = hdr->width;
    t->height = hdr->height;
    t->format = hdr->format;
    t->mip_levels = (hdr->mip_levels >= 1u && hdr->mip_levels <= 3u) ? hdr->mip_levels : 1u;
    t->swizzled = hdr->swizzled;
    t->has_clut = hdr->has_clut;
    t->base_ptr = dst;
    uint32_t px_off = hdr->has_clut ? 1024u : 0u;
    t->clut_ptr = hdr->has_clut ? dst : NULL;
    for (uint8_t l = 0; l < t->mip_levels; l++) {
        uint32_t mw = (uint32_t)hdr->width >> l;
        uint32_t mh = (uint32_t)hdr->height >> l;
        t->mip_w[l] = (uint16_t)(mw ? mw : 1u);
        t->mip_h[l] = (uint16_t)(mh ? mh : 1u);
        t->mip_ptrs[l] = dst + px_off + hdr->mip_offsets[l];
    }
    return slot;
}

int gfx_texpool_acquire(EngineV2 *e, uint32_t tex_id) {
    if (!e || tex_id == 0u) return -1;
    for (uint32_t i = 0; i < g_max_slots; i++) {
        if (g_slots[i].used && g_slots[i].tex_id == tex_id) {
            g_slots[i].last_tick = g_lru_tick++;
            return (int)i;
        }
    }
    void *blob = NULL; uint32_t bsz = 0;
    if (pak_vfs_read_record(&e->vfs, FNV2_KIND_TEX, tex_id, &blob, &bsz) != 0) return -1;
    if (bsz < sizeof(Fnv2TexHeader)) { free(blob); return -1; }
    Fnv2TexHeader hdr; memcpy(&hdr, blob, sizeof(hdr));
    if (hdr.magic != FNV2_MAGIC_PTEX || hdr.data_size > 2u * 1024u * 1024u ||
        (uint64_t)sizeof(hdr) + (uint64_t)hdr.data_size > (uint64_t)bsz) {
        free(blob); return -1;
    }
    hdr.tex_id = tex_id;
    int slot = gfx_texpool_upload(&hdr, (const uint8_t *)blob + sizeof(hdr), 0);
    free(blob);
    return slot;
}

void gfx_texpool_bind(int slot, uint8_t alpha_mode, uint8_t alpha_thresh, uint8_t double_sided) {
    GfxDrawAudit *aud = gfx_draw_audit_mut();
    aud->alpha_mode = alpha_mode;
    aud->alpha_threshold = alpha_thresh;
    aud->double_sided = double_sided;

    if (slot < 0 || (uint32_t)slot >= g_max_slots || !g_slots[slot].used) {
        aud->bound_tex_id = 0u;
#ifdef TARGET_PSP
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDisable(GU_ALPHA_TEST);
#endif
        return;
    }
    const TexSlot *t = &g_slots[slot];
    aud->bound_tex_id = t->tex_id;
#ifdef TARGET_PSP
    sceGuEnable(GU_TEXTURE_2D);
    if (t->has_clut && t->clut_ptr) {
        sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
        sceGuClutLoad(32, t->clut_ptr);
    }
    sceGuTexMode(t->format, (t->mip_levels > 1u) ? (t->mip_levels - 1) : 0, 0,
                 t->swizzled ? GU_TRUE : GU_FALSE);
    for (uint8_t l = 0; l < t->mip_levels; l++) {
        sceGuTexImage(l, t->mip_w[l], t->mip_h[l], t->mip_w[l], t->mip_ptrs[l]);
    }
    if (alpha_mode == FNV2_ALPHA_TEST) {
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuAlphaFunc(GU_GEQUAL, alpha_thresh ? alpha_thresh : 0x60u, 0xFF);
        sceGuEnable(GU_ALPHA_TEST);
    } else if (alpha_mode == FNV2_ALPHA_BLEND) {
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuDisable(GU_ALPHA_TEST);
    } else {
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
        sceGuDisable(GU_ALPHA_TEST);
    }
    if (double_sided) sceGuDisable(GU_CULL_FACE);
    else              sceGuEnable(GU_CULL_FACE);
    sceGuTexFilter((t->mip_levels > 1u) ? GU_LINEAR_MIPMAP_LINEAR : GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
#endif
}
