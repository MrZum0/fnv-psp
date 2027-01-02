#include "engine_types.h"
#include "psp_vfpu_math.h"
#include <ctype.h>
#include <string.h>

static uint32_t g_loading_frame_calls = 0u;
static uint32_t g_boot_frame_calls = 0u;
static int      g_last_boot_pct = -1;

uint32_t engine_gfx_get_loading_frame_count(void) {
    return g_loading_frame_calls;
}

uint32_t engine_gfx_get_boot_frame_count(void) {
    return g_boot_frame_calls;
}

int engine_gfx_get_last_boot_pct(void) {
    return g_last_boot_pct;
}

void engine_gfx_reset_boot_frame_stats(void) {
    g_boot_frame_calls = 0u;
    g_last_boot_pct = -1;
}

static int gfx_ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !*needle) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

/* Proportional Gamebryo headgear/hair scaling (glasses stay ~0.06m tall, helmets ~0.26m!) */
float gfx_calc_headgear_scale(float span_y) {
    if (span_y <= 1e-3f) return FNV_GB_UNIT_SCALE;
    float metric_h = span_y * FNV_GB_UNIT_SCALE;
    if (metric_h < 0.04f) return 0.04f / span_y;
    if (metric_h > 0.48f) return 0.48f / span_y;
    return FNV_GB_UNIT_SCALE;
}

/* Species-accurate actor target heights so geckos (~0.85m) never tower like deathclaws (~2.55m)! */
float gfx_calc_actor_target_height(const char *actor_name, int is_robo, int is_crea) {
    if (!is_robo && !is_crea) return 1.48f;
    if (actor_name && actor_name[0]) {
        if (gfx_ci_contains(actor_name, "deathclaw") || gfx_ci_contains(actor_name, "sentry")) return 2.55f;
        if (gfx_ci_contains(actor_name, "mutant") || gfx_ci_contains(actor_name, "nightkin") ||
            gfx_ci_contains(actor_name, "lily") || gfx_ci_contains(actor_name, "marcus")) return 2.15f;
        if (gfx_ci_contains(actor_name, "gecko") || gfx_ci_contains(actor_name, "coyote") ||
            gfx_ci_contains(actor_name, "dog") || gfx_ci_contains(actor_name, "rex") ||
            gfx_ci_contains(actor_name, "roach") || gfx_ci_contains(actor_name, "ant") ||
            gfx_ci_contains(actor_name, "bloatfly")) return 0.85f;
        if (gfx_ci_contains(actor_name, "scorp") || gfx_ci_contains(actor_name, "mole") ||
            gfx_ci_contains(actor_name, "bighorner")) return 1.15f;
        if (gfx_ci_contains(actor_name, "cazador") || gfx_ci_contains(actor_name, "ghoul") ||
            gfx_ci_contains(actor_name, "ghost") || gfx_ci_contains(actor_name, "stalker")) return 1.52f;
    }
    return is_robo ? 1.78f : 1.45f;
}

/*
 * Portable Retail-First 3D Texture & Shell Resolvers (v0.22.0):
 * Compiled on BOTH host and Sony PSP so tests verify the exact production logic.
 */
int gfx_resolve_prop_submesh_tex(const EngineState *s, const WorldProp *p,
                                 const LoadedModel *m, int submesh_idx) {
    if (p && p->txst_tex_slot >= 0 && (int)p->txst_submesh_slot == submesh_idx) {
        return p->txst_tex_slot;
    }
    if (m && submesh_idx >= 0 && submesh_idx < (int)m->submesh_count && m->submesh_tex[submesh_idx] >= 0) {
        return m->submesh_tex[submesh_idx];
    }
    if (m && m->tex_slot >= 0) {
        return m->tex_slot;
    }
    if (!s) return -1;
    if (p && p->kind == 2 && s->rock_tex_slot >= 0) return s->rock_tex_slot;
    return s->world_tex_slot;
}

int gfx_resolve_char_submesh_tex(const EngineState *s, const ActorEntity *a,
                                 int is_courier, const LoadedModel *m, int submesh_idx) {
    if (a && a->txst_tex_slot >= 0 && (int)a->txst_submesh_slot == submesh_idx) {
        return a->txst_tex_slot;
    }
    if (is_courier && s && s->player_txst_tex_slot >= 0 &&
        (int)s->player_txst_submesh_slot == submesh_idx) {
        return s->player_txst_tex_slot;
    }
    if (m && submesh_idx >= 0 && submesh_idx < (int)m->submesh_count && m->submesh_tex[submesh_idx] >= 0) {
        return m->submesh_tex[submesh_idx];
    }
    if (m && m->tex_slot >= 0) {
        return m->tex_slot;
    }
    if (!s) return -1;
    if (is_courier && s->npc_tex_slots[0] >= 0) return s->npc_tex_slots[0];
    return s->char_tex_slot;
}

int gfx_should_draw_interior_room_shell(const EngineState *s) {
    return (s && s->in_interior && (!s->retail_interior_loaded || s->retail_interior_missing_arch)) ? 1 : 0;
}

void gfx_calc_prop_cull_aabb(const WorldProp *p, RsAabbItem *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!p) return;
    Aabb3 b = physics_prop_aabb(p);
    float pad = 1.5f;
    out->min_x = b.min.x - pad;
    out->max_x = b.max.x + pad;
    out->min_y = b.min.y - 0.75f;
    out->max_y = b.max.y + pad;
    out->min_z = b.min.z - pad;
    out->max_z = b.max.z + pad;
    out->detail_group = (p->kind == 0 || p->kind == 1 || p->kind == 6 || p->is_interior_shell) ? 0u :
                        ((p->kind == 2 || p->kind == 3 || p->kind == 5) ? 1u : 2u);
}

static uint32_t gfx_scale_abgr(uint32_t abgr, float k) {
    if (k < 0.0f) k = 0.0f;
    if (k > 1.5f) k = 1.5f;
    int r = (int)((float)(abgr & 0xFFu) * k + 0.5f);
    int g = (int)((float)((abgr >> 8) & 0xFFu) * k + 0.5f);
    int b = (int)((float)((abgr >> 16) & 0xFFu) * k + 0.5f);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (abgr & 0xFF000000u) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}

/*
 * Deterministic 4-Light Hardware Slot Selector (GU_LIGHT1..3 alongside sun/interior GU_LIGHT0):
 *  - Slot 0 (GU_LIGHT1): Pip-Boy wrist flashlight if active, else nearest retail LIGH
 *  - Slot 2 (GU_LIGHT3): Gunfire muzzle flash or blast flash if active, else nearest retail LIGH
 *  - Slot 1 (GU_LIGHT2): Nearest remaining active retail LIGH within radius + 18m (with flicker/pulse)
 */
int gfx_select_active_lights(const EngineState *s, GfxActiveLight out_lights[3]) {
    if (!out_lights) return 0;
    memset(out_lights, 0, 3u * sizeof(GfxActiveLight));
    if (!s) return 0;

    if (s->flashlight_on) {
        float sy = 0.0f, cy = 1.0f;
        fnv_vfpu_sincosf(s->cam_yaw, &sy, &cy);
        out_lights[0].pos = (Vec3){
            s->player_pos.x + sy * 0.8f,
            s->player_pos.y + 1.35f,
            s->player_pos.z - cy * 0.8f
        };
        out_lights[0].radius_m = 16.0f;
        out_lights[0].color_abgr = 0xFF78D4FFu;
        out_lights[0].kind = 1u;
    }

    if (s->muzzle_flash_timer > 0.0f) {
        float sy = 0.0f, cy = 1.0f;
        fnv_vfpu_sincosf(s->player_yaw, &sy, &cy);
        out_lights[2].pos = (Vec3){
            s->player_pos.x + sy * 0.7f,
            s->player_pos.y + 1.35f,
            s->player_pos.z - cy * 0.7f
        };
        out_lights[2].radius_m = 10.0f;
        out_lights[2].color_abgr = 0xFF40B8FFu;
        out_lights[2].kind = 2u;
    } else if (s->blast_flash_timer > 0.0f) {
        out_lights[2].pos = s->blast_flash_pos;
        out_lights[2].radius_m = 18.0f;
        out_lights[2].color_abgr = 0xFF38A4FFu;
        out_lights[2].kind = 2u;
    }

    uint8_t used[MAX_CELL_LIGHTS];
    memset(used, 0, sizeof(used));
    int n_cells = s->cell_light_count;
    if (n_cells > MAX_CELL_LIGHTS) n_cells = MAX_CELL_LIGHTS;

    for (int slot = 0; slot < 3; slot++) {
        if (out_lights[slot].kind != 0u) continue;
        int best_i = -1;
        float best_d2 = 1e18f;
        for (int i = 0; i < n_cells; i++) {
            if (used[i]) continue;
            const FnvPspPointLight *pl = &s->cell_lights[i];
            if ((pl->flags & FNVPSP_LIGHT_NEGATIVE) != 0u || pl->radius_m < 1.0f) continue;
            float dv[3] = {
                pl->pos[0] - s->player_pos.x,
                pl->pos[1] - (s->player_pos.y + 1.1f),
                pl->pos[2] - s->player_pos.z
            };
            float d2 = fnv_vfpu_dot3(dv, dv);
            float max_r = pl->radius_m + 18.0f;
            if (d2 > max_r * max_r) continue;
            if (d2 < best_d2) {
                best_d2 = d2;
                best_i = i;
            }
        }
        if (best_i >= 0) {
            used[best_i] = 1u;
            const FnvPspPointLight *pl = &s->cell_lights[best_i];
            float k = (pl->fade_q8 > 0u) ? ((float)pl->fade_q8 / 256.0f) : 1.0f;
            if (pl->flags & FNVPSP_LIGHT_FLICKER) {
                float w = fnv_vfpu_sinf(s->time_sec * 11.3f + (float)best_i * 1.7f) * 0.16f +
                          fnv_vfpu_sinf(s->time_sec * 23.7f + (float)best_i * 0.9f) * 0.08f;
                k *= (0.88f + w);
            } else if (pl->flags & FNVPSP_LIGHT_PULSE) {
                k *= (0.82f + 0.18f * fnv_vfpu_sinf(s->time_sec * 3.1f + (float)best_i));
            }
            out_lights[slot].pos = (Vec3){ pl->pos[0], pl->pos[1], pl->pos[2] };
            out_lights[slot].radius_m = pl->radius_m;
            out_lights[slot].color_abgr = gfx_scale_abgr(pl->color_abgr, k);
            out_lights[slot].kind = 3u;
        }
    }

    int active = 0;
    for (int i = 0; i < 3; i++) {
        if (out_lights[i].kind != 0u) active++;
    }
    return active;
}

int gfx_should_draw_lod_chunk(const EngineState *s, const FnvPspLodEntry *e) {
    if (!s || !e || s->in_interior || !e->model_path[0]) return 0;
    float dx = e->center_x_m - s->cam_eye.x;
    float dz = e->center_z_m - s->cam_eye.z;
    float d = fnv_vfpu_sqrtf(dx * dx + dz * dz);
    float min_d = (e->min_dist_m > 10.0f) ? e->min_dist_m : 160.0f;
    float max_d = (e->max_dist_m > min_d) ? e->max_dist_m : 3600.0f;
    return (d >= min_d && d <= max_d) ? 1 : 0;
}

#ifdef TARGET_PSP

#include "psp_vfpu_math.h"
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include <pspge.h>
#include <pspkernel.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define BUF_WIDTH     512
#define SCR_WIDTH     480
#define SCR_HEIGHT    272
#define VRAM_FB_Z_END (BUF_WIDTH * SCR_HEIGHT * 6)
#define MAX_TEX_SLOTS 512

/* Atmospheric Mojave distance fog defaults (clearly visible desert haze, crisp towns!) */
#define EXT_FOG_NEAR  28.0f
#define EXT_FOG_FAR   82.0f
#define EXT_CULL_DIST 88.0f

/* Alternating Double-Buffered GU_DIRECT Display Lists (streamed live to GE via stall pointer; zero cache/context hazards!) */
static unsigned int __attribute__((aligned(64))) g_gu_list[2][131072];
static int          g_gu_buf_idx = 0;
static uint32_t     g_vram_total = 2u * 1024u * 1024u;

typedef struct VramTexSlot {
    int       used;
    int       pinned;
    int       in_ram;
    uint32_t  last_use;
    char      tag[96];
    void     *vram_ptr;
    void     *clut_ptr;
    void     *mip_ptrs[3];
    uint16_t  mip_w[3];
    uint16_t  mip_h[3];
    uint8_t   mip_levels;
    uint8_t   has_clut;
    uint8_t   format;
    uint8_t   swizzled;
    uint32_t  bytes;
} VramTexSlot;

static VramTexSlot g_tex_slots[MAX_TEX_SLOTS];
static uint32_t    g_vram_cursor = VRAM_FB_Z_END;
static uint32_t    g_lru_tick = 1;

uint32_t engine_gfx_get_vram_used_bytes(void) { return g_vram_cursor; }
uint32_t engine_gfx_get_vram_total_bytes(void) { return g_vram_total; }

typedef struct ColorVert   { uint32_t color; float x, y, z; } ColorVert;
typedef struct TexVert     { float u, v; uint32_t color; float x, y, z; } TexVert;
typedef struct TexNormVert { float u, v; uint32_t color; int8_t nx, ny, nz, pad; float x, y, z; } TexNormVert;

/* Cached 2.5m fine-tessellation terrain height & road ring (eliminates guard-band holes + 95% terrain CPU!) */
#define TCACHE_TILES 44
#define TCACHE_VERTS (TCACHE_TILES + 1)
#define TCACHE_STEP  2.5f

typedef struct TerrainCache {
    int      valid;
    int      open_world;
    int      ox_cell;
    int      oz_cell;
    float    h[TCACHE_VERTS][TCACHE_VERTS];
    uint8_t  road[TCACHE_TILES][TCACHE_TILES];
} TerrainCache;

static TerrainCache g_tcache;

static const ColorVert kUnitCube[36] = {
    {0xFFFFFFFF, -0.5f, 0.0f,  0.5f}, {0xFFFFFFFF,  0.5f, 0.0f,  0.5f}, {0xFFFFFFFF,  0.5f, 1.0f,  0.5f},
    {0xFFFFFFFF, -0.5f, 0.0f,  0.5f}, {0xFFFFFFFF,  0.5f, 1.0f,  0.5f}, {0xFFFFFFFF, -0.5f, 1.0f,  0.5f},
    {0xFFCCCCCC,  0.5f, 0.0f, -0.5f}, {0xFFCCCCCC, -0.5f, 0.0f, -0.5f}, {0xFFCCCCCC, -0.5f, 1.0f, -0.5f},
    {0xFFCCCCCC,  0.5f, 0.0f, -0.5f}, {0xFFCCCCCC, -0.5f, 1.0f, -0.5f}, {0xFFCCCCCC,  0.5f, 1.0f, -0.5f},
    {0xFFE0E0E0,  0.5f, 0.0f,  0.5f}, {0xFFE0E0E0,  0.5f, 0.0f, -0.5f}, {0xFFE0E0E0,  0.5f, 1.0f, -0.5f},
    {0xFFE0E0E0,  0.5f, 0.0f,  0.5f}, {0xFFE0E0E0,  0.5f, 1.0f, -0.5f}, {0xFFE0E0E0,  0.5f, 1.0f,  0.5f},
    {0xFFBBBBBB, -0.5f, 0.0f, -0.5f}, {0xFFBBBBBB, -0.5f, 0.0f,  0.5f}, {0xFFBBBBBB, -0.5f, 1.0f,  0.5f},
    {0xFFBBBBBB, -0.5f, 0.0f, -0.5f}, {0xFFBBBBBB, -0.5f, 1.0f,  0.5f}, {0xFFBBBBBB, -0.5f, 1.0f, -0.5f},
    {0xFFFFFFFF, -0.5f, 1.0f,  0.5f}, {0xFFFFFFFF,  0.5f, 1.0f,  0.5f}, {0xFFFFFFFF,  0.5f, 1.0f, -0.5f},
    {0xFFFFFFFF, -0.5f, 1.0f,  0.5f}, {0xFFFFFFFF,  0.5f, 1.0f, -0.5f}, {0xFFFFFFFF, -0.5f, 1.0f, -0.5f},
    {0xFF888888, -0.5f, 0.0f, -0.5f}, {0xFF888888,  0.5f, 0.0f, -0.5f}, {0xFF888888,  0.5f, 0.0f,  0.5f},
    {0xFF888888, -0.5f, 0.0f, -0.5f}, {0xFF888888,  0.5f, 0.0f,  0.5f}, {0xFF888888, -0.5f, 0.0f,  0.5f},
};

void engine_gfx_reset_tex_cache(void) {
    for (int i = 0; i < MAX_TEX_SLOTS; i++) {
        if (g_tex_slots[i].used && g_tex_slots[i].in_ram && g_tex_slots[i].vram_ptr) {
            free(g_tex_slots[i].vram_ptr);
        }
    }
    memset(g_tex_slots, 0, sizeof(g_tex_slots));
    memset(&g_tcache, 0, sizeof(g_tcache));
    g_vram_cursor = (VRAM_FB_Z_END + 15u) & ~15u;
    g_lru_tick = 1;
}

void engine_gfx_pin_tex_slot(int slot) {
    if (slot >= 0 && slot < MAX_TEX_SLOTS && g_tex_slots[slot].used) {
        g_tex_slots[slot].pinned = 1;
    }
}

int engine_gfx_upload_ptex_lru(const char *tag, const FnvPspTexHeader *hdr, const uint8_t *pix) {
    if (!hdr || !pix || hdr->data_size == 0) return -1;
    uint32_t aligned = (hdr->data_size + 15u) & ~15u;
    char key[96];
    snprintf(key, sizeof(key), "%.95s", tag ? tag : "tex");

    for (int i = 0; i < MAX_TEX_SLOTS; i++) {
        if (g_tex_slots[i].used && strcmp(g_tex_slots[i].tag, key) == 0) {
            g_tex_slots[i].last_use = g_lru_tick++;
            return i;
        }
    }

    int slot = -1;
    int in_ram = 0;
    uint8_t *dst = NULL;
    uint8_t *vram_base = (uint8_t *)sceGeEdramGetAddr();

    /* 1. Find an unused slot in the 256-slot texture table (EDRAM first, Main RAM overflow on MEMSIZE=1!) */
    for (int i = 0; i < MAX_TEX_SLOTS; i++) {
        if (!g_tex_slots[i].used) { slot = i; break; }
    }
    if (slot >= 0) {
        if (g_vram_cursor + aligned <= g_vram_total) {
            dst = vram_base + g_vram_cursor;
            g_vram_cursor += aligned;
            in_ram = 0;
        } else {
            /* 64MB PSP-2000/3000 Main RAM overflow: 16-byte aligned swizzled GE textures NEVER evict EDRAM! */
            dst = (uint8_t *)memalign(16, aligned);
            if (!dst) return -1;
            in_ram = 1;
        }
    } else {
        /* 2. Only if ALL 256 slots are full, evict oldest UNPINNED slot (core world/road/rock/NPC slots are immune!) */
        uint32_t oldest = 0xFFFFFFFFu;
        for (int i = 0; i < MAX_TEX_SLOTS; i++) {
            if (!g_tex_slots[i].used || g_tex_slots[i].pinned) continue;
            if (!g_tex_slots[i].in_ram && g_tex_slots[i].bytes < aligned) continue;
            if (g_tex_slots[i].last_use < oldest) {
                oldest = g_tex_slots[i].last_use;
                slot = i;
            }
        }
        if (slot < 0) return -1;
        if (g_tex_slots[slot].in_ram) {
            if (g_tex_slots[slot].bytes < aligned) {
                free(g_tex_slots[slot].vram_ptr);
                dst = (uint8_t *)memalign(16, aligned);
                if (!dst) { g_tex_slots[slot].used = 0; g_tex_slots[slot].vram_ptr = NULL; return -1; }
                g_tex_slots[slot].bytes = aligned;
            } else {
                dst = (uint8_t *)g_tex_slots[slot].vram_ptr;
            }
            in_ram = 1;
        } else {
            dst = (uint8_t *)g_tex_slots[slot].vram_ptr;
            in_ram = 0;
        }
    }

    fnv_vfpu_memcpy16(dst, pix, hdr->data_size);
    sceKernelDcacheWritebackRange(dst, aligned);

    VramTexSlot *t = &g_tex_slots[slot];
    t->used = 1;
    t->in_ram = in_ram;
    t->last_use = g_lru_tick++;
    snprintf(t->tag, sizeof(t->tag), "%.95s", key);
    t->vram_ptr = dst;
    t->format = hdr->format;
    t->swizzled = hdr->swizzled;
    t->has_clut = (hdr->format == FNVPSP_PSM_T8 || (hdr->flags & FNVPSP_PTEX_FLAG_HAS_CLUT)) ? 1 : 0;
    t->mip_levels = (hdr->mip_levels >= 1 && hdr->mip_levels <= 3) ? hdr->mip_levels : 1;

    uint32_t off = 0;
    if (t->has_clut) {
        t->clut_ptr = dst;
        off += 1024u;
    } else {
        t->clut_ptr = NULL;
    }
    uint32_t bpp = (hdr->format == FNVPSP_PSM_T8) ? 1u : ((hdr->format == FNVPSP_PSM_8888) ? 4u : 2u);
    uint16_t mw = hdr->width, mh = hdr->height;
    int actual_mips = 0;
    for (int l = 0; l < t->mip_levels; l++) {
        uint32_t sz = (uint32_t)mw * (uint32_t)mh * bpp;
        if (off + sz > hdr->data_size) break;
        t->mip_ptrs[l] = dst + off;
        t->mip_w[l] = mw;
        t->mip_h[l] = mh;
        off += sz;
        mw >>= 1;
        mh >>= 1;
        actual_mips++;
    }
    t->mip_levels = (uint8_t)(actual_mips > 0 ? actual_mips : 1);
    if (t->bytes < aligned) t->bytes = aligned;
    return slot;
}

/* ============================================================================
 * CRISP 64x64 SWIZZLED PROCEDURAL MOJAVE SURFACE TEXTURES (5 KB EACH IN VRAM!)
 * Guarantees EVERY interior & exterior surface is richly textured on frame 1!
 * ============================================================================ */

static uint32_t hash2i(int x, int y) {
    uint32_t h = (uint32_t)(x * 374761393u + y * 668265263u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static void swizzle_128x128_8bit(const uint8_t *src, uint8_t *dst) {
    /* Dispatches 16x8 PSP GE swizzle via ME/MIST bridge (oot-PSP pattern, SC fallback!) */
    me_dispatch_swizzle_tex(src, dst, 128u, 128u);
}

static int upload_proc_clut8_128(const char *tag, int kind) {
    /* Layout: 1024-byte RGBA8888 CLUT + 16384-byte swizzled 128x128 CLUT8 indices = 17408 bytes */
    static uint8_t buf[1024 + 16384];
    static uint8_t lin[16384];
    uint8_t *clut = buf;
    memset(buf, 0, sizeof(buf));

    int r0, g0, b0, r1, g1, b1;
    switch (kind) {
        case 0: /* Sun-baked Mojave golden sand & desert grit */
            r0 = 152; g0 = 122; b0 = 84;  r1 = 228; g1 = 196; b1 = 144; break;
        case 1: /* Weathered Mojave pine wood siding/planks */
            r0 = 92;  g0 = 64;  b0 = 40;  r1 = 178; g1 = 132; b1 = 88;  break;
        case 2: /* Warm interior adobe/plaster wall & ceiling */
            r0 = 152; g0 = 134; b0 = 108; r1 = 216; g1 = 196; b1 = 164; break;
        case 3: /* Interior hardwood floorboards */
            r0 = 104; g0 = 74;  b0 = 48;  r1 = 182; g1 = 140; b1 = 96;  break;
        case 4: /* Corrugated weathered Mojave tin roof */
            r0 = 76;  g0 = 80;  b0 = 84;  r1 = 162; g1 = 152; b1 = 140; break;
        case 5: /* Warm Mojave ochre canyon sandstone */
            r0 = 124; g0 = 84;  b0 = 54;  r1 = 208; g1 = 156; b1 = 106; break;
        case 6: /* Woven southwestern fabric / rug */
            r0 = 108; g0 = 72;  b0 = 46;  r1 = 204; g1 = 152; b1 = 102; break;
        case 7: /* Brushed RobCo/Vault-Tec steel cabinet */
            r0 = 72;  g0 = 82;  b0 = 86;  r1 = 152; g1 = 166; b1 = 168; break;
        case 8: /* Weathered cracked Mojave I-15 highway asphalt */
            r0 = 62;  g0 = 62;  b0 = 66;  r1 = 126; g1 = 124; b1 = 118; break;
        case 9: /* Ribbed olive-green Mojave Saguaro cactus skin */
            r0 = 42;  g0 = 74;  b0 = 38;  r1 = 104; g1 = 148; b1 = 84;  break;
        case 10: /* NPC Archetype 0: Vault 21 Jumpsuit cobalt blue & gold weave */
            r0 = 34;  g0 = 62;  b0 = 118; r1 = 96;  g1 = 138; b1 = 212; break;
        case 11: /* NPC Archetype 1: Doc Mitchell warm Mojave tan & cream shirt */
            r0 = 122; g0 = 104; b0 = 84;  r1 = 210; g1 = 188; b1 = 156; break;
        case 12: /* NPC Archetype 2: Wasteland Settler khaki/rust linen & leather */
            r0 = 104; g0 = 82;  b0 = 60;  r1 = 184; g1 = 148; b1 = 112; break;
        case 13: /* NPC Archetype 3: NCR Trooper khaki-olive fatigues */
            r0 = 92;  g0 = 96;  b0 = 72;  r1 = 172; g1 = 166; b1 = 132; break;
        case 14: /* NPC Archetype 4: Powder Ganger faded NCRCF blue denim & straps */
            r0 = 56;  g0 = 70;  b0 = 96;  r1 = 124; g1 = 142; b1 = 174; break;
        case 15: /* NPC Archetype 5: Benny crisp black-and-white checkered suit */
            r0 = 38;  g0 = 38;  b0 = 42;  r1 = 232; g1 = 230; b1 = 224; break;
        default: /* Layer 1 (4-Layer Splat): Warm sunlit Mojave scrub sand & gravel wash (harmonized!) */
            r0 = 136; g0 = 110; b0 = 78;  r1 = 210; g1 = 178; b1 = 132; break;
    }
    for (int i = 0; i < 256; i++) {
        clut[i * 4 + 0] = (uint8_t)(r0 + ((r1 - r0) * i) / 255);
        clut[i * 4 + 1] = (uint8_t)(g0 + ((g1 - g0) * i) / 255);
        clut[i * 4 + 2] = (uint8_t)(b0 + ((b1 - b0) * i) / 255);
        clut[i * 4 + 3] = 255;
    }

    for (int y = 0; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
            uint32_t h = hash2i(x, y);
            uint32_t h2 = hash2i(x >> 1, y >> 1);
            int n = ((int)(h & 47u) - 24) + ((int)(h2 & 31u) - 16);
            int v = 128;
            if (kind == 0) {
                /* Crisp wind-rippled Mojave sand, fine gravel & dry desert cracks */
                float rip = sinf((float)y * 0.16f + sinf((float)x * 0.08f) * 2.0f) * 26.0f;
                float dune = cosf((float)(x + y) * 0.06f) * 18.0f;
                v = 144 + (int)rip + (int)dune + n;
                if ((h & 255u) < 9u) v -= 60;
                if ((h & 255u) > 250u) v += 38;
            } else if (kind == 1 || kind == 3) {
                /* Crisp 128px wood planks with bevel shadow, plank joints, knots & fine grain */
                int plank = y / 21;
                int py = y % 21;
                int grain = (int)(sinf((float)x * 0.12f + (float)plank * 2.1f) * 18.0f +
                                  sinf((float)y * 0.95f + (float)x * 0.04f) * 14.0f);
                int joint_x = ((x + plank * 47) % 128);
                v = 136 + ((plank & 1) ? 16 : -14) + grain + (n / 2);
                if (py == 0 || py == 20 || joint_x == 0) v = 20;
                else if (py == 1) v += 24;
            } else if (kind == 2) {
                /* Warm mottled adobe/plaster with subtle hairline age cracks */
                float m1 = sinf((float)x * 0.09f) * cosf((float)y * 0.09f) * 24.0f;
                float m2 = sinf((float)(x - y) * 0.15f) * 14.0f;
                v = 154 + (int)(m1 + m2) + (n / 2);
            } else if (kind == 4) {
                /* Sharp corrugated vertical tin sheets with overlap bolts */
                float rib = sinf((float)x * 0.52f) * 62.0f;
                v = 132 + (int)rib + (n / 2);
                if (y == 0 || y == 64) v -= 46;
            } else if (kind == 5) {
                /* Stratified Mojave sandstone canyon bands */
                float strata = sinf((float)y * 0.18f + sinf((float)x * 0.07f) * 2.6f) * 48.0f;
                float fine = cosf((float)y * 0.55f + (float)x * 0.04f) * 16.0f;
                v = 138 + (int)(strata + fine) + n;
            } else if (kind == 6) {
                /* Crisp southwestern woven fabric & bordered Mojave rug */
                int weave = (((x ^ y) & 1) ? 16 : -16) + (((x & 3) == 0) ? 10 : 0);
                int border = (x < 10 || x > 117 || y < 10 || y > 117) ? -42 : 0;
                int diamond = ((abs((x & 31) - 16) + abs((y & 31) - 16)) < 6) ? 30 : 0;
                v = 144 + weave + border + diamond + (n / 3);
            } else if (kind == 7) {
                /* Brushed RobCo steel panel with recessed border & rivets */
                int brush = (int)((hash2i(x >> 3, y) & 31u)) - 16;
                v = 146 + brush;
                if (x <= 2 || x >= 125 || y <= 2 || y >= 125) v = 38;
                if ((x == 8 || x == 119) && (y == 8 || y == 119)) v = 240;
            } else if (kind == 8) {
                /* Fine cracked Mojave desert asphalt aggregate */
                v = 118 + n * 2;
                int cr = abs(((x * 3 + y * 5 + (int)(sinf((float)y * 0.12f) * 8.0f)) % 128) - 64);
                if (cr == 0) v = 28;
            } else if (kind == 9) {
                /* Vertical Saguaro cactus ribs with tiny spine dots along ridge crests */
                float rib = sinf((float)x * 0.49f) * 64.0f;
                v = 138 + (int)rib + (n / 3);
                if (rib > 54.0f && (y % 14 == 0)) v = 235;
            } else if (kind == 15) {
                /* Crisp Benny black-and-white houndstooth/checkered suit weave */
                int chk = (((x >> 3) + (y >> 3)) & 1) ? 228 : 34;
                v = chk + (n / 4);
            } else if (kind == 16) {
                /* Mojave dry creek scrub dirt, pebbles & sagebrush soil (4-Layer Terrain Splat!) */
                float patch = sinf((float)x * 0.11f) * cosf((float)y * 0.13f) * 30.0f;
                v = 126 + (int)patch + n;
                if ((h & 63u) < 5u) v -= 55;
                if ((h & 127u) > 122u) v += 44;
            } else {
                /* Rich wasteland garment texture: collar, vest/shirt seams, utility belt & trousers */
                int weave = (((x ^ y) & 1) ? 10 : -10) + ((x % 16 == 0) ? -14 : 0);
                int torso_vs_legs = (y < 68) ? 20 : -26;
                int vest_panel = (y >= 16 && y < 66 && x >= 24 && x <= 104) ? ((x < 34 || x > 94) ? -22 : 12) : 0;
                int belt = (y >= 67 && y <= 75) ? ((x >= 56 && x <= 72) ? 68 : -84) : 0;
                int collar = (y < 14) ? 44 : 0;
                int pocket = (y >= 40 && y <= 54 && ((x >= 32 && x <= 48) || (x >= 80 && x <= 96))) ? -24 : 0;
                v = 144 + weave + torso_vs_legs + vest_panel + belt + collar + pocket + (n / 3);
            }
            if (v < 0) v = 0;
            if (v > 255) v = 255;
            lin[y * 128 + x] = (uint8_t)v;
        }
    }

    swizzle_128x128_8bit(lin, buf + 1024);

    FnvPspTexHeader th;
    memset(&th, 0, sizeof(th));
    th.magic = FNVPSP_MAGIC_PTEX;
    th.version = FNVPSP_FMT_VERSION;
    th.width = 128;
    th.height = 128;
    th.format = FNVPSP_PSM_T8;
    th.swizzled = 1;
    th.mip_levels = 1;
    th.flags = FNVPSP_PTEX_FLAG_SWIZZLED | FNVPSP_PTEX_FLAG_HAS_CLUT;
    th.data_size = sizeof(buf);
    int slot = engine_gfx_upload_ptex_lru(tag, &th, buf);
    engine_gfx_pin_tex_slot(slot);
    return slot;
}

void engine_gfx_ensure_surface_textures(EngineState *s) {
    if (!s) return;
    if (s->ground_tex_slot  < 0) s->ground_tex_slot  = upload_proc_clut8_128("proc_sand",    0);
    if (s->dirt_tex_slot    < 0) s->dirt_tex_slot    = upload_proc_clut8_128("proc_dirt",   16);
    if (s->world_tex_slot   < 0) s->world_tex_slot   = upload_proc_clut8_128("proc_wood",    1);
    if (s->plaster_tex_slot < 0) s->plaster_tex_slot = upload_proc_clut8_128("proc_plaster", 2);
    if (s->floor_tex_slot   < 0) s->floor_tex_slot   = upload_proc_clut8_128("proc_floor",   3);
    if (s->roof_tex_slot    < 0) s->roof_tex_slot    = upload_proc_clut8_128("proc_roof",    4);
    if (s->rock_tex_slot    < 0) s->rock_tex_slot    = upload_proc_clut8_128("proc_rock",    5);
    if (s->fabric_tex_slot  < 0) s->fabric_tex_slot  = upload_proc_clut8_128("proc_fabric",  6);
    if (s->metal_tex_slot   < 0) s->metal_tex_slot   = upload_proc_clut8_128("proc_metal",   7);
    if (s->road_tex_slot    < 0) s->road_tex_slot    = upload_proc_clut8_128("proc_road",    8);
    if (s->cactus_tex_slot  < 0) s->cactus_tex_slot  = upload_proc_clut8_128("proc_cactus",  9);
    engine_gfx_pin_tex_slot(s->ground_tex_slot);
    engine_gfx_pin_tex_slot(s->dirt_tex_slot);
    engine_gfx_pin_tex_slot(s->world_tex_slot);
    engine_gfx_pin_tex_slot(s->plaster_tex_slot);
    engine_gfx_pin_tex_slot(s->floor_tex_slot);
    engine_gfx_pin_tex_slot(s->roof_tex_slot);
    engine_gfx_pin_tex_slot(s->rock_tex_slot);
    engine_gfx_pin_tex_slot(s->fabric_tex_slot);
    engine_gfx_pin_tex_slot(s->metal_tex_slot);
    engine_gfx_pin_tex_slot(s->road_tex_slot);
    engine_gfx_pin_tex_slot(s->cactus_tex_slot);
    engine_gfx_pin_tex_slot(s->char_tex_slot);
    static const char *const kNpcTags[6] = {
        "npc_vault", "npc_doc", "npc_settler", "npc_ncr", "npc_powder", "npc_benny"
    };
    for (int i = 0; i < 6; i++) {
        if (s->npc_tex_slots[i] < 0) {
            s->npc_tex_slots[i] = upload_proc_clut8_128(kNpcTags[i], 10 + i);
        }
        engine_gfx_pin_tex_slot(s->npc_tex_slots[i]);
    }
}

static void bind_tex_slot_ex(int slot, int alpha_cutout) {
    if (slot < 0 || slot >= MAX_TEX_SLOTS || !g_tex_slots[slot].used) {
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDisable(GU_ALPHA_TEST);
        return;
    }
    VramTexSlot *t = &g_tex_slots[slot];
    t->last_use = g_lru_tick++;
    sceGuEnable(GU_TEXTURE_2D);
    if (t->has_clut && t->clut_ptr) {
        sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
        sceGuClutLoad(32, t->clut_ptr);
    }
    sceGuTexMode(t->format, (t->mip_levels > 1) ? (t->mip_levels - 1) : 0, 0, t->swizzled ? GU_TRUE : GU_FALSE);
    for (int l = 0; l < t->mip_levels; l++) {
        sceGuTexImage(l, t->mip_w[l], t->mip_h[l], t->mip_w[l], t->mip_ptrs[l]);
    }
    if (alpha_cutout) {
        /* v0.16.0 NiAlphaProperty cutout path (Vita FNV lesson): crisp transparent foliage/fences/windows! */
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
        sceGuAlphaFunc(GU_GEQUAL, 0x60, 0xFF);
        sceGuEnable(GU_ALPHA_TEST);
    } else {
        /* Opaque RGB path: specular/mask alpha channels in retail FNV DDS NEVER make armor/walls invisible! */
        sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
        sceGuDisable(GU_ALPHA_TEST);
    }
    sceGuTexFilter((t->mip_levels > 1) ? GU_LINEAR_MIPMAP_LINEAR : GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
}

static void bind_tex_slot(int slot) {
    bind_tex_slot_ex(slot, 0);
}

int engine_gfx_bind_tex_slot_ui(int slot) {
    if (slot < 0 || slot >= MAX_TEX_SLOTS || !g_tex_slots[slot].used) {
        sceGuDisable(GU_TEXTURE_2D);
        return -1;
    }
    VramTexSlot *t = &g_tex_slots[slot];
    t->last_use = g_lru_tick++;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuDisable(GU_ALPHA_TEST);
    if (t->has_clut && t->clut_ptr) {
        sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
        sceGuClutLoad(32, t->clut_ptr);
    }
    sceGuTexMode(t->format, 0, 0, t->swizzled ? GU_TRUE : GU_FALSE);
    sceGuTexImage(0, t->mip_w[0], t->mip_h[0], t->mip_w[0], t->mip_ptrs[0]);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    return 0;
}

static uint32_t mul_color(uint32_t abgr, float shade) {
    uint32_t r = (uint32_t)((float)(abgr & 0xFFu) * shade);
    uint32_t g = (uint32_t)((float)((abgr >> 8) & 0xFFu) * shade);
    uint32_t b = (uint32_t)((float)((abgr >> 16) & 0xFFu) * shade);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (abgr & 0xFF000000u) | (b << 16) | (g << 8) | r;
}

static uint32_t lerp_abgr(uint32_t a, uint32_t b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    uint32_t ar = a & 0xFFu, ag = (a >> 8) & 0xFFu, ab = (a >> 16) & 0xFFu;
    uint32_t br = b & 0xFFu, bg = (b >> 8) & 0xFFu, bb = (b >> 16) & 0xFFu;
    uint32_t rr = (uint32_t)((float)ar + ((float)br - (float)ar) * t);
    uint32_t rg = (uint32_t)((float)ag + ((float)bg - (float)ag) * t);
    uint32_t rb = (uint32_t)((float)ab + ((float)bb - (float)ab) * t);
    return 0xFF000000u | (rb << 16) | (rg << 8) | rr;
}

typedef struct MojaveDayLight {
    uint32_t horiz;
    uint32_t mid;
    uint32_t zenith;
    uint32_t mesa;
    uint32_t ambient;
    uint32_t sun_col;
    float    world_shade; /* Overall exterior terrain/building illumination multiplier */
    float    sun_elev;    /* 0..1 above horizon */
    float    star_alpha;  /* >0 at night */
} MojaveDayLight;

static void eval_mojave_daylight(const EngineState *s, MojaveDayLight *out) {
    float h = s ? s->game_hour : 9.5f;
    while (h < 0.0f) h += 24.0f;
    while (h >= 24.0f) h -= 24.0f;

    /* 6-Phase 24-Hour Mojave Desert Sky & Lighting Palette (ABGR) */
    const uint32_t n_hor = 0xFF3E2C22u, n_mid = 0xFF2E1E16u, n_zen = 0xFF1C100Au;
    const uint32_t d_hor = 0xFF68A6ECu, d_mid = 0xFF7286C6u, d_zen = 0xFF6A4E3Au;
    const uint32_t m_hor = 0xFF8AB4D8u, m_mid = 0xFF98B4CEu, m_zen = 0xFFC2905Cu;
    const uint32_t s_hor = 0xFF4A8EE8u, s_mid = 0xFF5C6AC4u, s_zen = 0xFF623834u;
    const uint32_t t_hor = 0xFF523A32u, t_mid = 0xFF422C24u, t_zen = 0xFF2C1A14u;

    if (h < 5.0f) {
        out->horiz = n_hor; out->mid = n_mid; out->zenith = n_zen;
        out->world_shade = 0.50f; out->sun_elev = 0.0f; out->star_alpha = 1.0f;
    } else if (h < 7.0f) {
        float k = (h - 5.0f) * 0.5f;
        out->horiz = lerp_abgr(n_hor, d_hor, k);
        out->mid   = lerp_abgr(n_mid, d_mid, k);
        out->zenith= lerp_abgr(n_zen, d_zen, k);
        out->world_shade = 0.50f + 0.32f * k;
        out->sun_elev = k * 0.35f;
        out->star_alpha = 1.0f - k;
    } else if (h < 9.0f) {
        float k = (h - 7.0f) * 0.5f;
        out->horiz = lerp_abgr(d_hor, m_hor, k);
        out->mid   = lerp_abgr(d_mid, m_mid, k);
        out->zenith= lerp_abgr(d_zen, m_zen, k);
        out->world_shade = 0.82f + 0.18f * k;
        out->sun_elev = 0.35f + 0.45f * k;
        out->star_alpha = 0.0f;
    } else if (h < 17.0f) {
        out->horiz = m_hor; out->mid = m_mid; out->zenith = m_zen;
        out->world_shade = 1.00f;
        out->sun_elev = 0.80f + 0.20f * sinf(((h - 9.0f) / 8.0f) * 3.1415926f);
        out->star_alpha = 0.0f;
    } else if (h < 19.2f) {
        float k = (h - 17.0f) / 2.2f;
        out->horiz = lerp_abgr(m_hor, s_hor, k);
        out->mid   = lerp_abgr(m_mid, s_mid, k);
        out->zenith= lerp_abgr(m_zen, s_zen, k);
        out->world_shade = 1.00f - 0.22f * k;
        out->sun_elev = 0.72f * (1.0f - k);
        out->star_alpha = k * 0.25f;
    } else if (h < 21.2f) {
        float k = (h - 19.2f) / 2.0f;
        out->horiz = lerp_abgr(s_hor, t_hor, k);
        out->mid   = lerp_abgr(s_mid, t_mid, k);
        out->zenith= lerp_abgr(s_zen, t_zen, k);
        out->world_shade = 0.78f - 0.26f * k;
        out->sun_elev = 0.0f;
        out->star_alpha = 0.25f + 0.75f * k;
    } else {
        float k = (h - 21.2f) / 2.8f;
        if (k > 1.0f) k = 1.0f;
        out->horiz = lerp_abgr(t_hor, n_hor, k);
        out->mid   = lerp_abgr(t_mid, n_mid, k);
        out->zenith= lerp_abgr(t_zen, n_zen, k);
        out->world_shade = 0.52f - 0.02f * k;
        out->sun_elev = 0.0f;
        out->star_alpha = 1.0f;
    }

    if (s && s->flashlight_on && out->world_shade < 0.74f) {
        out->world_shade = 0.74f; /* Pip-Boy 3000 warm wrist light brightens dark Mojave nights! */
    }
    out->mesa    = mul_color(out->horiz, 0.74f);
    out->ambient = lerp_abgr(0xFF5E5650u, 0xFFB0A89Eu, (out->world_shade - 0.45f) / 0.55f);
    out->sun_col = (out->star_alpha > 0.6f) ? 0xFFA8A098u :
                   ((h >= 16.8f && h <= 19.6f) ? 0xFF88BEFFu : 0xFFFCEFE2u);
}

static void draw_box_local(Vec3 pos, Vec3 scale, float rx, float ry, uint32_t base_abgr) {
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = { pos.x, pos.y, pos.z };
    ScePspFVector3 sc = { scale.x, scale.y, scale.z };
    sceGumTranslate(&t);
    sceGumRotateY(ry);
    if (fabsf(rx) > 0.001f) sceGumRotateX(rx);
    sceGumScale(&sc);

    ColorVert *v = (ColorVert *)sceGuGetMemory(36 * sizeof(ColorVert));
    const float face_shades[6] = { 1.0f, 0.74f, 0.88f, 0.78f, 1.08f, 0.60f };
    for (int f = 0; f < 6; f++) {
        uint32_t fc = mul_color(base_abgr, face_shades[f]);
        for (int k = 0; k < 6; k++) {
            int i = f * 6 + k;
            v[i].color = fc;
            v[i].x = kUnitCube[i].x;
            v[i].y = kUnitCube[i].y;
            v[i].z = kUnitCube[i].z;
        }
    }
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 36, 0, v);
}

static void draw_textured_box_uv(Vec3 pos, Vec3 scale, float ry, uint32_t tint, int tex_slot, float uv_rep) {
    if (tex_slot < 0 || tex_slot >= MAX_TEX_SLOTS || !g_tex_slots[tex_slot].used) {
        draw_box_local(pos, scale, 0.0f, ry, tint);
        return;
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = { pos.x, pos.y, pos.z };
    ScePspFVector3 sc = { scale.x, scale.y, scale.z };
    sceGumTranslate(&t);
    sceGumRotateY(ry);
    sceGumScale(&sc);

    bind_tex_slot(tex_slot);
    TexVert *v = (TexVert *)sceGuGetMemory(36 * sizeof(TexVert));
    const float face_shades[6] = { 1.0f, 0.78f, 0.90f, 0.82f, 1.06f, 0.65f };
    const float uv_u[6] = { 0, 1, 1, 0, 1, 0 };
    const float uv_v[6] = { 1, 1, 0, 1, 0, 0 };
    for (int f = 0; f < 6; f++) {
        uint32_t fc = mul_color(tint, face_shades[f]);
        for (int k = 0; k < 6; k++) {
            int i = f * 6 + k;
            v[i].u = uv_u[k] * uv_rep;
            v[i].v = uv_v[k] * uv_rep;
            v[i].color = fc;
            v[i].x = kUnitCube[i].x;
            v[i].y = kUnitCube[i].y;
            v[i].z = kUnitCube[i].z;
        }
    }
    sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 36, 0, v);
    sceGuDisable(GU_TEXTURE_2D);
}

static void draw_sub_box(Vec3 origin, float yaw, float lx, float ly, float lz,
                         float sx, float sy, float sz, uint32_t col) {
    float c = cosf(yaw), sn = sinf(yaw);
    Vec3 wp = { origin.x + lx * c + lz * sn, origin.y + ly, origin.z - lx * sn + lz * c };
    draw_box_local(wp, (Vec3){ sx, sy, sz }, 0.0f, yaw, col);
}

static void draw_sub_tex_box(Vec3 origin, float yaw, float lx, float ly, float lz,
                             float sx, float sy, float sz, uint32_t tint, int tex_slot, float uv_rep) {
    float c = cosf(yaw), sn = sinf(yaw);
    Vec3 wp = { origin.x + lx * c + lz * sn, origin.y + ly, origin.z - lx * sn + lz * c };
    draw_textured_box_uv(wp, (Vec3){ sx, sy, sz }, yaw, tint, tex_slot, uv_rep);
}

/* True 2D Horizontal Frustum Cone + Distance Culling (rejects behind, far-fogged, and off-screen!) */
static int sphere_in_frustum(const EngineState *s, Vec3 center, float radius, float max_dist) {
    float fx = sinf(s->cam_yaw), fz = -cosf(s->cam_yaw);
    float rx = cosf(s->cam_yaw), rz = sinf(s->cam_yaw);
    float dx = center.x - s->cam_eye.x;
    float dz = center.z - s->cam_eye.z;
    float fwd = dx * fx + dz * fz;
    if (fwd + radius < 0.2f || fwd - radius > max_dist) return 0;
    float side = dx * rx + dz * rz;
    if (fabsf(side) > fwd * 1.18f + radius + 1.6f) return 0;
    return 1;
}

/* ============================================================================
 * 1. ANIMATED NON-T-POSE CHARACTERS, ROUNDED HEADS, WEAPONS & SECURITRONS
 * ============================================================================ */

static int actor_is_robot(const char *name) {
    if (!name) return 0;
    return (strstr(name, "VICTOR") || strstr(name, "YES MAN") || strstr(name, "SECURITRON") ||
            strstr(name, "SLIMM") || strstr(name, "VENDORTRON") || strstr(name, "JANE")) ? 1 : 0;
}

static int actor_is_eyebot(const char *name) {
    return (name && strstr(name, "ED-E")) ? 1 : 0;
}

static int actor_is_cyberdog(const char *name) {
    return (name && strstr(name, "REX")) ? 1 : 0;
}

static int actor_is_think_tank(const char *name) {
    return (name && (strstr(name, "DR. KLEIN") || strstr(name, "DR. 0") ||
                     strstr(name, "DR. DALA") || strstr(name, "DR. MOBIUS"))) ? 1 : 0;
}

static int actor_is_ghost_person(const char *name) {
    return (name && strstr(name, "GHOST ") != NULL) ? 1 : 0;
}

static int actor_is_joshua_graham(const char *name) {
    return (name && strstr(name, "JOSHUA GRAHAM") != NULL) ? 1 : 0;
}

static int actor_is_ulysses(const char *name) {
    return (name && strstr(name, "ULYSSES") != NULL) ? 1 : 0;
}

static int actor_is_creature(const char *name) {
    if (!name) return 0;
    return (strstr(name, "GECKO") || strstr(name, "SCORP") || strstr(name, "DEATHCLAW") ||
            strstr(name, "ROBOSCORP") || strstr(name, "SUPER MUTANT") || strstr(name, "NIGHTKIN") ||
            strstr(name, "MARCUS") || strstr(name, "LILY") || strstr(name, "GHOUL") ||
            strstr(name, "GLOWING ONE") || strstr(name, "SPORE")) ? 1 : 0;
}

static void draw_muzzle_flash_star(Vec3 fp, float gyaw, uint32_t flash_c, float sz) {
    draw_box_local(fp, (Vec3){ sz, sz * 0.36f, sz * 0.36f }, 0.0f, gyaw, flash_c);
    draw_box_local(fp, (Vec3){ sz * 0.36f, sz, sz * 0.36f }, 0.0f, gyaw, flash_c);
    draw_box_local(fp, (Vec3){ sz * 0.55f, sz * 0.55f, sz * 1.15f }, 0.0f, gyaw, 0xFFE8FAFFu);
}

static void draw_weapon_in_hand(const EngineState *s, Vec3 pos, float yaw, float py,
                                const ActorPose *pose, const char *weapon_name,
                                const Vec3 *wrist_opt, int actor_weap_model_idx) {
    if (pose->death_tilt > 0.25f) return;
    float gyaw = -yaw;
    float rx = cosf(yaw), rz = sinf(yaw);
    float fx = sinf(yaw), fz = -cosf(yaw);
    float bx = wrist_opt ? (wrist_opt->x + fx * (0.06f - pose->gun_kick * 0.07f))
                         : (pos.x + rx * 0.21f + fx * (0.28f - pose->gun_kick * 0.08f));
    float by = wrist_opt ? (wrist_opt->y + 0.02f + pose->gun_kick * 0.04f)
                         : (py + 0.96f + pose->gun_kick * 0.05f);
    float bz = wrist_opt ? (wrist_opt->z + fz * (0.06f - pose->gun_kick * 0.07f))
                         : (pos.z + rz * 0.21f + fz * (0.28f - pose->gun_kick * 0.08f));

    /* Render real retail Fallout: New Vegas weapon .pmdl mesh (actor override or cached category)! */
    int wcat = 0;
    if (weapon_name) {
        if (strstr(weapon_name, "KNIFE") || strstr(weapon_name, "MACHETE") || strstr(weapon_name, "BLADE")) wcat = 5;
        else if (strstr(weapon_name, "FIST")) wcat = 6;
        else if (strstr(weapon_name, "LASER") || strstr(weapon_name, "PLASMA")) wcat = 3;
        else if (strstr(weapon_name, "SHOTGUN")) wcat = 2;
        else if (strstr(weapon_name, "SNIPER") || strstr(weapon_name, "ANTI-MATERIEL")) wcat = 4;
        else if (strstr(weapon_name, "SMG")) wcat = 7;
        else if (strstr(weapon_name, "RIFLE") || strstr(weapon_name, "REPEATER") || strstr(weapon_name, "CARBINE")) wcat = 1;
    }
    int wslot = (actor_weap_model_idx >= 0) ? actor_weap_model_idx
                                            : ((s && wcat >= 0 && wcat < 8) ? s->cached_weap_slots[wcat] : -1);
    if (wslot >= 0 && wslot < s->model_count && s->models[wslot].loaded && !s->models[wslot].is_sliver) {
        const LoadedModel *wm = &s->models[wslot];
        float wx = wm->bounds_max[0] - wm->bounds_min[0];
        float wy = wm->bounds_max[1] - wm->bounds_min[1];
        float wz = wm->bounds_max[2] - wm->bounds_min[2];
        float max_e = fmaxf(wx, fmaxf(wy, wz));
        float target_len = (wcat == 4) ? 0.78f : ((wcat == 1 || wcat == 2 || wcat == 3) ? 0.56f : 0.26f);
        float wnorm = (max_e > 1e-3f) ? (target_len / max_e) : 1.0f;
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        ScePspFVector3 wt = { bx + fx * (target_len * 0.24f), by, bz + fz * (target_len * 0.24f) };
        ScePspFVector3 wsc = { wnorm, wnorm, wnorm };
        ScePspFVector3 wpiv = { -wm->hdr.bounds_center[0], -0.5f * (wm->bounds_min[1] + wm->bounds_max[1]), -wm->hdr.bounds_center[2] };
        sceGumTranslate(&wt);
        sceGumRotateY(gyaw);
        sceGumRotateX(-pose->gun_kick * 0.55f);
        if (wx > wz && wx >= wy) {
            sceGumRotateY(1.5707963f);
        } else if (wy > wz && wy > wx) {
            sceGumRotateX(-1.5707963f);
        }
        sceGumScale(&wsc);
        sceGumTranslate(&wpiv);
        sceGuEnable(GU_LIGHTING);
        sceGuColor(0xFFFFFFFFu);
        bind_tex_slot(wm->tex_slot >= 0 ? wm->tex_slot : s->metal_tex_slot);
        if (wm->flat_verts && wm->flat_vert_count >= 3u) {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                            (int)wm->flat_vert_count, NULL, wm->flat_verts);
        } else {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                            (int)wm->hdr.index_count, wm->indices, wm->verts);
        }
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDisable(GU_LIGHTING);
        if (pose->gun_kick > 0.45f && wcat != 5 && wcat != 6) {
            uint32_t flash_c = (wcat == 3) ? 0xFF3840FFu : 0xFF55E0FFu;
            draw_muzzle_flash_star((Vec3){ bx + fx * (target_len * 0.80f), by + 0.02f, bz + fz * (target_len * 0.80f) },
                                   gyaw, flash_c, 0.22f);
        }
        return;
    }

    /* Sleek Multi-Part Textured Firearm, Melee & Explosive Models (NEVER chunky black paddles!) */
    if (weapon_name && (strstr(weapon_name, "KNIFE") || strstr(weapon_name, "MACHETE") || strstr(weapon_name, "BLADE"))) {
        float bl = strstr(weapon_name, "MACHETE") ? 0.52f : (strstr(weapon_name, "BLADE") ? 0.68f : 0.26f);
        draw_textured_box_uv((Vec3){ bx, by - 0.04f, bz }, (Vec3){ 0.034f, 0.10f, 0.044f }, gyaw, 0xFF6A7A8Au, s->world_tex_slot, 1.0f);
        draw_box_local((Vec3){ bx + fx * 0.04f, by + 0.02f, bz + fz * 0.04f }, (Vec3){ 0.075f, 0.022f, 0.024f }, 0.0f, gyaw, 0xFF424A52u);
        draw_textured_box_uv((Vec3){ bx + fx * (bl * 0.55f), by + 0.04f, bz + fz * (bl * 0.55f) },
                             (Vec3){ 0.018f, 0.048f, bl }, gyaw, 0xFFE0E6ECu, s->metal_tex_slot, 1.0f);
        return;
    }
    if (weapon_name && strstr(weapon_name, "FIST")) {
        draw_textured_box_uv((Vec3){ bx, by - 0.02f, bz }, (Vec3){ 0.14f, 0.14f, 0.24f }, gyaw, 0xFF9EA8B2u, s->metal_tex_slot, 1.0f);
        draw_box_local((Vec3){ bx + fx * 0.14f, by, bz + fz * 0.14f }, (Vec3){ 0.12f, 0.12f, 0.06f }, 0.0f, gyaw, 0xFF42B6FFu);
        return;
    }
    if (weapon_name && (strstr(weapon_name, "GRENADE") || strstr(weapon_name, "DYNAMITE"))) {
        uint32_t ec = strstr(weapon_name, "DYNAMITE") ? 0xFF4852CCu : 0xFF4A7254u;
        draw_textured_box_uv((Vec3){ bx, by, bz }, (Vec3){ 0.082f, 0.115f, 0.082f }, gyaw, ec, s->metal_tex_slot, 1.0f);
        draw_box_local((Vec3){ bx, by + 0.115f, bz }, (Vec3){ 0.038f, 0.035f, 0.038f }, 0.0f, gyaw, 0xFF88929Au);
        return;
    }

    /* v0.18.0 Distinct 3D Iconic DLC Weapon Silhouettes (Holorifle, LAER, Red Glare, A Light Shining .45, Spear/Flagstaff)! */
    if (weapon_name && (strstr(weapon_name, "SPEAR") || strstr(weapon_name, "OLD GLORY"))) {
        int is_flag = (strstr(weapon_name, "OLD GLORY") != NULL);
        draw_textured_box_uv((Vec3){ bx + fx * 0.16f, by - 0.18f, bz + fz * 0.16f },
                             (Vec3){ 0.032f, 1.38f, 0.032f }, gyaw, 0xFFB0B8C2u, s->metal_tex_slot, 1.5f);
        if (is_flag) {
            draw_box_local((Vec3){ bx + fx * 0.16f, by + 1.18f, bz + fz * 0.16f }, (Vec3){ 0.07f, 0.14f, 0.07f }, 0.0f, gyaw, 0xFF42B6FFu);
            draw_box_local((Vec3){ bx + fx * 0.16f - rx * 0.14f, by + 0.86f, bz + fz * 0.16f - rz * 0.14f }, (Vec3){ 0.24f, 0.30f, 0.025f }, 0.0f, gyaw, 0xFF34429Cu);
        } else {
            draw_textured_box_uv((Vec3){ bx + fx * 0.16f, by + 1.16f, bz + fz * 0.16f },
                                 (Vec3){ 0.022f, 0.32f, 0.058f }, gyaw, 0xFFE4ECF2u, s->metal_tex_slot, 1.0f);
        }
        return;
    }
    if (weapon_name && strstr(weapon_name, "RED GLARE")) {
        /* Heavy Lonesome Road Multi-Tube Shoulder Rocket Launcher with crimson nose ring & optic */
        draw_textured_box_uv((Vec3){ bx + fx * 0.14f, by + 0.08f, bz + fz * 0.14f },
                             (Vec3){ 0.12f, 0.12f, 0.78f }, gyaw, 0xFF4C684Eu, s->metal_tex_slot, 1.4f);
        draw_box_local((Vec3){ bx + fx * 0.50f, by + 0.08f, bz + fz * 0.50f }, (Vec3){ 0.14f, 0.14f, 0.09f }, 0.0f, gyaw, 0xFF3438D0u);
        draw_box_local((Vec3){ bx + fx * 0.12f, by + 0.18f, bz + fz * 0.12f }, (Vec3){ 0.05f, 0.06f, 0.22f }, 0.0f, gyaw, 0xFF282E34u);
        if (pose->gun_kick > 0.45f) {
            draw_muzzle_flash_star((Vec3){ bx + fx * 0.62f, by + 0.08f, bz + fz * 0.62f }, gyaw, 0xFF3890FFu, 0.30f);
        }
        return;
    }
    if (weapon_name && strstr(weapon_name, "HOLORIFLE")) {
        /* Dead Money Sierra Madre Holorifle: pump emitter shroud + glowing cyan crystal hologram tube! */
        draw_textured_box_uv((Vec3){ bx - fx * 0.14f, by - 0.02f, bz - fz * 0.14f }, (Vec3){ 0.044f, 0.072f, 0.24f }, gyaw, 0xFF68788Au, s->world_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){ bx + fx * 0.18f, by + 0.01f, bz + fz * 0.18f }, (Vec3){ 0.072f, 0.082f, 0.48f }, gyaw, 0xFF6A747Eu, s->metal_tex_slot, 1.2f);
        draw_box_local((Vec3){ bx + fx * 0.22f, by + 0.055f, bz + fz * 0.22f }, (Vec3){ 0.042f, 0.042f, 0.32f }, 0.0f, gyaw, 0xFFF2D450u);
        if (pose->gun_kick > 0.45f) {
            draw_muzzle_flash_star((Vec3){ bx + fx * 0.52f, by + 0.03f, bz + fz * 0.52f }, gyaw, 0xFFF2D450u, 0.24f);
        }
        return;
    }
    if (weapon_name && strstr(weapon_name, "LAER")) {
        /* Old World Blues Big MT LAER: sleek white-and-cobalt experimental rifle + twin glowing blue coils! */
        draw_textured_box_uv((Vec3){ bx - fx * 0.12f, by - 0.01f, bz - fz * 0.12f }, (Vec3){ 0.046f, 0.072f, 0.24f }, gyaw, 0xFFDCE4ECu, s->metal_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){ bx + fx * 0.22f, by + 0.01f, bz + fz * 0.22f }, (Vec3){ 0.056f, 0.068f, 0.54f }, gyaw, 0xFFE4ECF4u, s->metal_tex_slot, 1.2f);
        draw_box_local((Vec3){ bx + fx * 0.18f, by + 0.065f, bz + fz * 0.18f }, (Vec3){ 0.068f, 0.048f, 0.08f }, 0.0f, gyaw, 0xFFE89038u);
        draw_box_local((Vec3){ bx + fx * 0.36f, by + 0.065f, bz + fz * 0.36f }, (Vec3){ 0.068f, 0.048f, 0.08f }, 0.0f, gyaw, 0xFFE89038u);
        if (pose->gun_kick > 0.45f) {
            draw_muzzle_flash_star((Vec3){ bx + fx * 0.56f, by + 0.02f, bz + fz * 0.56f }, gyaw, 0xFFF2A840u, 0.25f);
        }
        return;
    }

    int is_laser   = (weapon_name && (strstr(weapon_name, "LASER") || strstr(weapon_name, "PLASMA") || strstr(weapon_name, "LAER")));
    int is_shotgun = (weapon_name && strstr(weapon_name, "SHOTGUN"));
    int is_sniper  = (weapon_name && (strstr(weapon_name, "ANTI-MATERIEL") || strstr(weapon_name, "SNIPER")));
    int is_rifle   = is_laser || is_shotgun || is_sniper ||
                     (weapon_name && (strstr(weapon_name, "RIFLE") || strstr(weapon_name, "REPEATER") ||
                                      strstr(weapon_name, "CARBINE") || strstr(weapon_name, "SMG") ||
                                      strstr(weapon_name, "MEDICINE STICK")));
    int is_maria   = (weapon_name && (strstr(weapon_name, "MARIA") || strstr(weapon_name, "LIGHT SHINING")));

    float blen = is_sniper ? 0.78f : (is_rifle ? 0.58f : 0.25f);
    uint32_t body_c  = is_laser ? 0xFF6E9278u : (is_maria ? 0xFFF4F0E8u : 0xFF7A8490u);
    uint32_t dark_c  = is_maria ? 0xFFE2DCD0u : 0xFF3E444Cu;
    uint32_t stock_c = is_laser ? 0xFF566862u : 0xFF8C9EB4u;

    /* Fitted pistol grip + trigger guard */
    draw_textured_box_uv((Vec3){ bx - fx * 0.02f, by - 0.088f, bz - fz * 0.02f },
                         (Vec3){ 0.032f, 0.098f, 0.048f }, gyaw, is_maria ? 0xFFF4EFE4u : stock_c, s->world_tex_slot, 1.0f);

    if (is_shotgun) {
        /* Authentic Caravan Double-Barrel Shotgun: walnut stock + twin side-by-side steel barrels! */
        draw_textured_box_uv((Vec3){ bx - fx * 0.14f, by - 0.025f, bz - fz * 0.14f },
                             (Vec3){ 0.044f, 0.068f, 0.24f }, gyaw, stock_c, s->world_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){ bx + fx * 0.16f, by - 0.005f, bz + fz * 0.16f },
                             (Vec3){ 0.048f, 0.042f, 0.22f }, gyaw, stock_c, s->world_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){ bx - rx * 0.016f + fx * 0.26f, by + 0.024f, bz - rz * 0.016f + fz * 0.26f },
                             (Vec3){ 0.022f, 0.024f, blen }, gyaw, body_c, s->metal_tex_slot, 1.2f);
        draw_textured_box_uv((Vec3){ bx + rx * 0.016f + fx * 0.26f, by + 0.024f, bz + rz * 0.016f + fz * 0.26f },
                             (Vec3){ 0.022f, 0.024f, blen }, gyaw, body_c, s->metal_tex_slot, 1.2f);
    } else if (is_rifle) {
        /* Detailed Rifle: walnut stock, steel receiver, slim extended barrel, iron sights / scope / MFC */
        draw_textured_box_uv((Vec3){ bx - fx * 0.15f, by - 0.024f, bz - fz * 0.15f },
                             (Vec3){ 0.042f, 0.068f, 0.25f }, gyaw, stock_c, s->world_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){ bx + fx * 0.10f, by, bz + fz * 0.10f },
                             (Vec3){ 0.044f, 0.064f, 0.26f }, gyaw, body_c, s->metal_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){ bx + fx * (blen * 0.56f), by + 0.018f, bz + fz * (blen * 0.56f) },
                             (Vec3){ 0.024f, 0.026f, blen * 0.72f }, gyaw, dark_c, s->metal_tex_slot, 1.2f);
        if (is_laser) {
            draw_box_local((Vec3){ bx + fx * 0.12f, by + 0.056f, bz + fz * 0.12f },
                           (Vec3){ 0.044f, 0.042f, 0.12f }, 0.0f, gyaw, 0xFF55FF88u);
            draw_box_local((Vec3){ bx + fx * (blen * 0.88f), by + 0.016f, bz + fz * (blen * 0.88f) },
                           (Vec3){ 0.048f, 0.048f, 0.055f }, 0.0f, gyaw, 0xFF4044FFu);
        } else if (is_sniper) {
            draw_box_local((Vec3){ bx + fx * 0.12f, by + 0.072f, bz + fz * 0.12f },
                           (Vec3){ 0.032f, 0.032f, 0.26f }, 0.0f, gyaw, 0xFF20242Au);
        }
    } else {
        /* Authentic Sleek Browning Hi-Power 9mm Pistol / Maria: narrow slide, lower frame & sights! */
        draw_textured_box_uv((Vec3){ bx + fx * 0.08f, by - 0.008f, bz + fz * 0.08f },
                             (Vec3){ 0.030f, 0.028f, 0.20f }, gyaw, dark_c, s->metal_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){ bx + fx * 0.10f, by + 0.018f, bz + fz * 0.10f },
                             (Vec3){ 0.032f, 0.032f, 0.23f }, gyaw, body_c, s->metal_tex_slot, 1.0f);
        /* Crisp bright steel ejection port & front sight post */
        draw_box_local((Vec3){ bx + fx * 0.19f, by + 0.048f, bz + fz * 0.19f },
                       (Vec3){ 0.012f, 0.014f, 0.016f }, 0.0f, gyaw, 0xFFD8DEE4u);
    }

    if (pose->gun_kick > 0.45f) {
        uint32_t flash_c = is_laser ? 0xFF3840FFu : 0xFF55E0FFu;
        float tip_d = is_rifle ? (blen * 0.92f) : 0.26f;
        draw_muzzle_flash_star((Vec3){ bx + fx * tip_d, by + 0.025f, bz + fz * tip_d },
                               gyaw, flash_c, is_rifle ? 0.24f : 0.18f);
    }
}

/*
 * Well-proportioned realistic human head (retail headhuman.pmdl if loaded, OR tapered
 * multi-layer rounded head + neck + contoured hair/hat + Courier equipped headgear!)
 */
static void draw_character_head(const EngineState *s, const ActorEntity *actor,
                                Vec3 pos, float yaw, float neck_y,
                                const ActorPose *pose, const char *actor_name, uint32_t skin_abgr) {
    if (pose->death_tilt > 0.6f) return;
    float gyaw = -yaw;

    uint32_t hair_c = 0xFF202D40u;
    int has_hat = 0;
    int has_ranger_visor = 0;
    uint32_t hat_c = 0xFF364860u;
    if (actor_name && strcmp(actor_name, "COURIER") == 0) {
        const FnvHelmDef *hlm = fnv_get_helm(s->player_stats.equipped_helm);
        if (hlm->id > 0) {
            has_hat = 1;
            hat_c = hlm->color_abgr;
            has_ranger_visor = hlm->has_visor;
        }
    } else if (actor_name) {
        if (strstr(actor_name, "DOC MITCHELL") || strstr(actor_name, "EASY PETE")) {
            hair_c = 0xFFA8B0B8u;
        } else if (strstr(actor_name, "BENNY")) {
            hair_c = 0xFF16161Cu;
        } else if (strstr(actor_name, "BOONE")) {
            has_hat = 1; hat_c = 0xFF22229Au; /* 1st Recon Red Beret */
        } else if (strstr(actor_name, "RANGER")) {
            has_hat = 1; hat_c = 0xFF2A2E34u; has_ranger_visor = 1;
        } else if (strstr(actor_name, "SUNNY") || strstr(actor_name, "RINGO") || strstr(actor_name, "NASH") || strstr(actor_name, "BARTON")) {
            has_hat = 1; hat_c = 0xFF304B6Eu;
        } else if (strstr(actor_name, "NCR") || strstr(actor_name, "HAYES") || strstr(actor_name, "MONROE")) {
            has_hat = 1; hat_c = 0xFF425E74u;
        } else if (strstr(actor_name, "COBB") || strstr(actor_name, "POWDER") || strstr(actor_name, "CONVICT")) {
            has_hat = 1; hat_c = 0xFF2A323Au;
        } else if (strstr(actor_name, "KHAN") || strstr(actor_name, "JESSUP")) {
            has_hat = 1; hat_c = 0xFF242A38u;
        } else if (strstr(actor_name, "LOBOTOMITE")) {
            has_hat = 1; hat_c = 0xFF88A4C0u; has_ranger_visor = 1;
        } else if (strstr(actor_name, "WHITE LEGS")) {
            hair_c = 0xFF1A1818u; skin_abgr = 0xFF6878B4u;
        } else if (strstr(actor_name, "MARKED")) {
            hair_c = 0xFF282020u; skin_abgr = 0xFF5660A8u;
        } else if (strstr(actor_name, "DEAN DOMINO")) {
            hair_c = 0xFF28282Eu; skin_abgr = 0xFF727C8Au;
        } else if (strstr(actor_name, "CAESAR")) {
            hair_c = 0xFF8C8C94u; has_hat = 1; hat_c = 0xFF38B8F0u; /* Imperial Gold Laurel Wreath! */
        } else if (strstr(actor_name, "VULPES")) {
            has_hat = 1; hat_c = 0xFF566E84u; /* Iconic Legion Vexillarius Coyote/Wolf Hood! */
        } else if (strstr(actor_name, "DANIEL")) {
            has_hat = 1; hat_c = 0xFF68A2C6u; /* New Canaanite Straw Hat */
        } else if (strstr(actor_name, "CHRISTINE")) {
            hair_c = 0xFF201E1Cu;
        } else if (strstr(actor_name, "BEAGLE")) {
            has_hat = 1; hat_c = 0xFF324664u;
        }
    }

    float hy = neck_y + pose->head_bob;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);

    /* Slim hidden neck dowel connecting seamlessly inside collar (zero visible blocky neck!) */
    draw_box_local((Vec3){ pos.x, hy - 0.068f, pos.z }, (Vec3){ 0.052f, 0.064f, 0.052f }, 0.0f, gyaw, mul_color(skin_abgr, 0.85f));

    int used_retail_head = 0;
    int head_idx = (actor && actor->head_model_idx >= 0) ? actor->head_model_idx : s->head_model_idx;
    if (head_idx >= 0 && head_idx < s->model_count &&
        s->models[head_idx].loaded && !s->models[head_idx].is_sliver) {
        const LoadedModel *hm = &s->models[head_idx];
        float h_span = hm->bounds_max[1] - hm->bounds_min[1];
        float h_norm = (h_span > 0.01f) ? (0.258f / h_span) : 1.0f;
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        ScePspFVector3 t = { pos.x, hy - 0.032f, pos.z };
        ScePspFVector3 sc = { h_norm, h_norm, h_norm };
        ScePspFVector3 piv = { -hm->hdr.bounds_center[0], -hm->bounds_min[1], -hm->hdr.bounds_center[2] };
        sceGumTranslate(&t);
        sceGumRotateY(gyaw);
        sceGumScale(&sc);
        sceGumTranslate(&piv);

        sceGuEnable(GU_LIGHTING);
        sceGuColor(skin_abgr);
        int htex = (actor && actor->face_tex_slot >= 0) ? actor->face_tex_slot :
                   ((actor_name && strstr(actor_name, "DOC MITCHELL") && s->head_old_tex_slot >= 0)
                    ? s->head_old_tex_slot
                    : (hm->tex_slot >= 0 ? hm->tex_slot : s->char_tex_slot));
        bind_tex_slot(htex);
        if (hm->flat_verts && hm->flat_vert_count >= 3u) {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                            (int)hm->flat_vert_count, NULL, hm->flat_verts);
        } else {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                            (int)hm->hdr.index_count, hm->indices, hm->verts);
        }
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDisable(GU_LIGHTING);
        used_retail_head = 1;
    } else {
        /* Tapered multi-tier sculpted head (chin -> mid-cranium -> crown) so it looks rounded, never boxy! */
        draw_box_local((Vec3){ pos.x, hy + 0.01f, pos.z }, (Vec3){ 0.14f, 0.06f, 0.15f }, 0.0f, gyaw, mul_color(skin_abgr, 0.92f));
        draw_box_local((Vec3){ pos.x, hy + 0.06f, pos.z }, (Vec3){ 0.17f, 0.12f, 0.17f }, 0.0f, gyaw, skin_abgr);
        draw_box_local((Vec3){ pos.x, hy + 0.17f, pos.z }, (Vec3){ 0.14f, 0.05f, 0.14f }, 0.0f, gyaw, mul_color(skin_abgr, 0.96f));
        /* Eyes & nose on front face */
        draw_box_local((Vec3){ pos.x + fx * 0.088f - rx * 0.038f, hy + 0.125f, pos.z + fz * 0.088f - rz * 0.038f },
                       (Vec3){ 0.028f, 0.022f, 0.015f }, 0.0f, gyaw, 0xFF1A1A1Au);
        draw_box_local((Vec3){ pos.x + fx * 0.088f + rx * 0.038f, hy + 0.125f, pos.z + fz * 0.088f + rz * 0.038f },
                       (Vec3){ 0.028f, 0.022f, 0.015f }, 0.0f, gyaw, 0xFF1A1A1Au);
        draw_box_local((Vec3){ pos.x + fx * 0.092f, hy + 0.085f, pos.z + fz * 0.092f },
                       (Vec3){ 0.028f, 0.042f, 0.022f }, 0.0f, gyaw, mul_color(skin_abgr, 0.90f));
    }

    /* Retail HAIR & HAT/HELMET .pmdl attachments mounted directly at the neck/head origin! */
    int used_retail_headgear = 0;
    const int attach_ids[2] = {
        (actor && actor->hair_model_idx >= 0) ? actor->hair_model_idx : -1,
        (actor && actor->hat_model_idx  >= 0) ? actor->hat_model_idx  : -1
    };
    for (int ai = 0; ai < 2; ai++) {
        int mid = attach_ids[ai];
        if (mid < 0 || mid >= s->model_count) continue;
        const LoadedModel *am = &s->models[mid];
        if (!am->loaded || am->is_sliver) continue;
        float a_span = am->bounds_max[1] - am->bounds_min[1];
        float a_norm = gfx_calc_headgear_scale(a_span);
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        ScePspFVector3 t = { pos.x, hy + 0.02f, pos.z };
        ScePspFVector3 sc = { a_norm, a_norm, a_norm };
        ScePspFVector3 piv = { -am->hdr.bounds_center[0], -am->bounds_min[1], -am->hdr.bounds_center[2] };
        sceGumTranslate(&t);
        sceGumRotateY(gyaw);
        sceGumScale(&sc);
        sceGumTranslate(&piv);
        sceGuEnable(GU_LIGHTING);
        sceGuColor(0xFFFFFFFFu);
        bind_tex_slot_ex(am->tex_slot >= 0 ? am->tex_slot : s->char_tex_slot, am->has_alpha ? 1 : 0);
        if (am->flat_verts && am->flat_vert_count >= 3u) {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                            (int)am->flat_vert_count, NULL, am->flat_verts);
        } else {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                            (int)am->hdr.index_count, am->indices, am->verts);
        }
        sceGuDisable(GU_ALPHA_TEST);
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDisable(GU_LIGHTING);
        used_retail_headgear = 1;
    }

    /* Flush contoured hair dome (zero floating ring!) / Mojave Hat / NCR Ranger Riot Helmet! */
    if (used_retail_headgear) {
        /* Retail HAIR / HAT .pmdl rendered cleanly above */
    } else if (has_ranger_visor) {
        draw_box_local((Vec3){ pos.x, hy + 0.03f, pos.z }, (Vec3){ 0.21f, 0.21f, 0.21f }, 0.0f, gyaw, hat_c);
        draw_box_local((Vec3){ pos.x + fx * 0.11f - rx * 0.042f, hy + 0.115f, pos.z + fz * 0.11f - rz * 0.042f },
                       (Vec3){ 0.042f, 0.030f, 0.02f }, 0.0f, gyaw, 0xFF3030FFu);
        draw_box_local((Vec3){ pos.x + fx * 0.11f + rx * 0.042f, hy + 0.115f, pos.z + fz * 0.11f + rz * 0.042f },
                       (Vec3){ 0.042f, 0.030f, 0.02f }, 0.0f, gyaw, 0xFF3030FFu);
    } else if (has_hat) {
        draw_box_local((Vec3){ pos.x, hy + 0.175f, pos.z }, (Vec3){ 0.27f, 0.022f, 0.27f }, 0.0f, gyaw, hat_c);
        draw_box_local((Vec3){ pos.x, hy + 0.192f, pos.z }, (Vec3){ 0.165f, 0.072f, 0.165f }, 0.0f, gyaw, mul_color(hat_c, 0.90f));
    } else if (!used_retail_head) {
        draw_box_local((Vec3){ pos.x - fx * 0.01f, hy + 0.195f, pos.z - fz * 0.01f },
                       (Vec3){ 0.155f, 0.038f, 0.16f }, 0.0f, gyaw, hair_c);
        draw_box_local((Vec3){ pos.x - fx * 0.065f, hy + 0.105f, pos.z - fz * 0.065f },
                       (Vec3){ 0.15f, 0.095f, 0.042f }, 0.0f, gyaw, hair_c);
    } else {
        /* Flush skull-hugging crown + tapered back nape fitted cleanly onto retail headhuman.pmdl */
        draw_box_local((Vec3){ pos.x - fx * 0.012f, hy + 0.168f, pos.z - fz * 0.012f },
                       (Vec3){ 0.125f, 0.044f, 0.135f }, 0.0f, gyaw, hair_c);
        draw_box_local((Vec3){ pos.x - fx * 0.056f, hy + 0.098f, pos.z - fz * 0.056f },
                       (Vec3){ 0.120f, 0.082f, 0.040f }, 0.0f, gyaw, mul_color(hair_c, 0.92f));
    }
}

static void draw_securitron_rig(Vec3 pos, float yaw, const ActorPose *pose, const char *name, uint32_t tint) {
    float gyaw = -yaw;
    float py = pos.y + pose->pelvis_y;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);
    uint32_t steel = mul_color(0xFF7A8692u, (tint == 0xFFFFFFFFu) ? 1.0f : 0.8f);
    if (tint != 0xFFFFFFFFu && tint != 0xFF707070u) steel = tint;
    uint32_t screen_c = 0xFF55E088u;
    if (name && strstr(name, "VICTOR")) screen_c = 0xFF55C4FFu;
    if (name && strstr(name, "YES MAN")) screen_c = 0xFF66FFAAu;

    /* Detailed spoked monowheel + armored fender arch + hydraulic strut */
    draw_box_local((Vec3){ pos.x, py + 0.0f, pos.z }, (Vec3){ 0.20f, 0.54f, 0.54f }, 0.0f, gyaw, 0xFF1E2024u);
    draw_box_local((Vec3){ pos.x, py + 0.16f, pos.z }, (Vec3){ 0.24f, 0.22f, 0.22f }, 0.0f, gyaw, 0xFF6A747Eu);
    draw_box_local((Vec3){ pos.x, py + 0.44f, pos.z }, (Vec3){ 0.30f, 0.14f, 0.62f }, 0.0f, gyaw, mul_color(steel, 0.82f));
    draw_box_local((Vec3){ pos.x, py + 0.56f, pos.z }, (Vec3){ 0.22f, 0.24f, 0.24f }, 0.0f, gyaw, 0xFF4C5660u);

    /* Multi-tier tapered Securitron armored chassis + dark CRT bezel */
    draw_box_local((Vec3){ pos.x, py + 0.76f, pos.z }, (Vec3){ 0.66f, 0.22f, 0.46f }, pose->death_tilt, gyaw, mul_color(steel, 0.88f));
    draw_box_local((Vec3){ pos.x, py + 0.94f, pos.z }, (Vec3){ 0.82f, 0.62f, 0.54f }, pose->death_tilt, gyaw, steel);
    draw_box_local((Vec3){ pos.x, py + 1.54f, pos.z }, (Vec3){ 0.68f, 0.12f, 0.44f }, pose->death_tilt, gyaw, mul_color(steel, 0.92f));
    draw_box_local((Vec3){ pos.x + fx * 0.27f, py + 0.98f, pos.z + fz * 0.27f },
                   (Vec3){ 0.58f, 0.48f, 0.05f }, pose->death_tilt, gyaw, 0xFF1E2428u);
    draw_box_local((Vec3){ pos.x + fx * 0.295f, py + 1.01f, pos.z + fz * 0.295f },
                   (Vec3){ 0.50f, 0.40f, 0.03f }, pose->death_tilt, gyaw, screen_c);
    /* Cowboy hat brim & expressive eyes/smile on Victor/Yes Man screen */
    if (name && strstr(name, "VICTOR")) {
        draw_box_local((Vec3){ pos.x + fx * 0.312f, py + 1.32f, pos.z + fz * 0.312f },
                       (Vec3){ 0.34f, 0.05f, 0.02f }, 0.0f, gyaw, 0xFF282018u);
        draw_box_local((Vec3){ pos.x + fx * 0.312f, py + 1.35f, pos.z + fz * 0.312f },
                       (Vec3){ 0.20f, 0.06f, 0.02f }, 0.0f, gyaw, 0xFF282018u);
    }
    draw_box_local((Vec3){ pos.x + fx * 0.312f - rx * 0.09f, py + 1.22f, pos.z + fz * 0.312f - rz * 0.09f },
                   (Vec3){ 0.06f, 0.06f, 0.02f }, 0.0f, gyaw, 0xFF102010u);
    draw_box_local((Vec3){ pos.x + fx * 0.312f + rx * 0.09f, py + 1.22f, pos.z + fz * 0.312f + rz * 0.09f },
                   (Vec3){ 0.06f, 0.06f, 0.02f }, 0.0f, gyaw, 0xFF102010u);
    draw_box_local((Vec3){ pos.x + fx * 0.312f, py + 1.08f, pos.z + fz * 0.312f },
                   (Vec3){ 0.18f, 0.04f, 0.02f }, 0.0f, gyaw, 0xFF102010u);

    /* Angled shoulder missile pods + articulated steel arms + pincer claws */
    draw_box_local((Vec3){ pos.x - rx * 0.50f, py + 1.32f, pos.z - rz * 0.50f }, (Vec3){ 0.24f, 0.22f, 0.32f }, 0.0f, gyaw, 0xFF4A545Eu);
    draw_box_local((Vec3){ pos.x + rx * 0.50f, py + 1.32f, pos.z + rz * 0.50f }, (Vec3){ 0.24f, 0.22f, 0.32f }, 0.0f, gyaw, 0xFF4A545Eu);
    draw_box_local((Vec3){ pos.x - rx * 0.54f, py + 0.86f, pos.z - rz * 0.54f },
                   (Vec3){ 0.16f, 0.48f, 0.18f }, pose->l_arm_pitch * 0.5f, gyaw, mul_color(steel, 0.85f));
    draw_box_local((Vec3){ pos.x + rx * 0.54f, py + 0.86f, pos.z + rz * 0.54f },
                   (Vec3){ 0.16f, 0.48f, 0.18f }, pose->r_arm_pitch * 0.5f, gyaw, mul_color(steel, 0.85f));
    /* Twin RobCo broadcast aerials */
    draw_box_local((Vec3){ pos.x + rx * 0.18f, py + 1.66f, pos.z + rz * 0.18f },
                   (Vec3){ 0.035f, 0.34f, 0.035f }, 0.0f, gyaw, 0xFF9AA4AEu);
    draw_box_local((Vec3){ pos.x - rx * 0.16f, py + 1.66f, pos.z - rz * 0.16f },
                   (Vec3){ 0.035f, 0.22f, 0.035f }, 0.0f, gyaw, 0xFF88929Cu);
}

/* Sculpted Enclave Eyebot ED-E Rig (metallic dome, glowing red/amber optic, side license-plate fins, aerials!) */
static void draw_eyebot_rig(const EngineState *s, Vec3 pos, float yaw, uint32_t tint) {
    float gyaw = -yaw;
    float hover_y = pos.y + 1.15f + sinf(s->time_sec * 3.4f) * 0.08f;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);
    uint32_t hull = (tint == 0xFFFFFFFFu) ? 0xFFA2ACB6u : tint;
    int mtex = s->metal_tex_slot;

    /* Spherical tiered chrome hull + brushed underside speaker grille */
    draw_textured_box_uv((Vec3){ pos.x, hover_y, pos.z }, (Vec3){ 0.44f, 0.38f, 0.44f }, gyaw, hull, mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x, hover_y + 0.36f, pos.z }, (Vec3){ 0.32f, 0.09f, 0.32f }, gyaw, mul_color(hull, 1.08f), mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x, hover_y - 0.10f, pos.z }, (Vec3){ 0.32f, 0.10f, 0.32f }, gyaw, 0xFF56606Au, mtex, 1.0f);
    /* Glowing front optic eye & Enclave visor stripe */
    draw_box_local((Vec3){ pos.x + fx * 0.23f, hover_y + 0.14f, pos.z + fz * 0.23f }, (Vec3){ 0.24f, 0.12f, 0.04f }, 0.0f, gyaw, 0xFF222830u);
    draw_box_local((Vec3){ pos.x + fx * 0.245f, hover_y + 0.16f, pos.z + fz * 0.245f }, (Vec3){ 0.10f, 0.08f, 0.03f }, 0.0f, gyaw, 0xFF42A8FFu);
    /* Side chrome wing bumper fins ("MY LOVE" license plate!) */
    draw_textured_box_uv((Vec3){ pos.x - rx * 0.28f, hover_y + 0.06f, pos.z - rz * 0.28f }, (Vec3){ 0.06f, 0.22f, 0.34f }, gyaw, 0xFF68A2C8u, mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x + rx * 0.28f, hover_y + 0.06f, pos.z + rz * 0.28f }, (Vec3){ 0.06f, 0.22f, 0.34f }, gyaw, 0xFF68A2C8u, mtex, 1.0f);
    /* Triple angled Enclave broadcast aerials */
    draw_box_local((Vec3){ pos.x - fx * 0.16f - rx * 0.10f, hover_y + 0.38f, pos.z - fz * 0.16f - rz * 0.10f }, (Vec3){ 0.025f, 0.40f, 0.025f }, -0.35f, gyaw, 0xFFC0C8D0u);
    draw_box_local((Vec3){ pos.x - fx * 0.16f + rx * 0.10f, hover_y + 0.38f, pos.z - fz * 0.16f + rz * 0.10f }, (Vec3){ 0.025f, 0.40f, 0.025f }, -0.35f, gyaw, 0xFFC0C8D0u);
    draw_box_local((Vec3){ pos.x - fx * 0.20f, hover_y + 0.36f, pos.z - fz * 0.20f }, (Vec3){ 0.025f, 0.32f, 0.025f }, -0.55f, gyaw, 0xFF55C4FFu);
}

/* Sculpted Rex Cyberdog Rig (shepherd frame, steel flank armor, 4 animated legs & glowing emerald brain dome!) */
static void draw_cyberdog_rig(const EngineState *s, Vec3 pos, float yaw, const ActorPose *pose, uint32_t tint) {
    float gyaw = -yaw;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);
    float py = pos.y + pose->pelvis_y;
    uint32_t fur = (tint == 0xFFFFFFFFu) ? 0xFF586472u : tint;
    int mtex = s->metal_tex_slot;

    /* 4 animated cybernetic legs */
    draw_textured_box_uv((Vec3){ pos.x - rx * 0.13f + fx * 0.24f, py, pos.z - rz * 0.13f + fz * 0.24f }, (Vec3){ 0.09f, 0.36f, 0.10f }, gyaw, 0xFF727C86u, mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x + rx * 0.13f + fx * 0.24f, py, pos.z + rz * 0.13f + fz * 0.24f }, (Vec3){ 0.09f, 0.36f, 0.10f }, gyaw, 0xFF727C86u, mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x - rx * 0.13f - fx * 0.24f, py, pos.z - rz * 0.13f - fz * 0.24f }, (Vec3){ 0.09f, 0.36f, 0.10f }, gyaw, 0xFF5A646Eu, mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x + rx * 0.13f - fx * 0.24f, py, pos.z + rz * 0.13f - fz * 0.24f }, (Vec3){ 0.09f, 0.36f, 0.10f }, gyaw, 0xFF5A646Eu, mtex, 1.0f);
    /* Muscular chest + brushed steel cybernetic mid-section + tail */
    draw_textured_box_uv((Vec3){ pos.x, py + 0.34f, pos.z }, (Vec3){ 0.32f, 0.32f, 0.72f }, gyaw, fur, mtex, 1.2f);
    draw_box_local((Vec3){ pos.x - fx * 0.42f, py + 0.50f, pos.z - fz * 0.42f }, (Vec3){ 0.07f, 0.07f, 0.30f }, 0.35f, gyaw, 0xFF424A54u);
    /* Head + snout + glowing emerald glass brain-jar dome! */
    draw_textured_box_uv((Vec3){ pos.x + fx * 0.38f, py + 0.56f, pos.z + fz * 0.38f }, (Vec3){ 0.22f, 0.20f, 0.26f }, gyaw, 0xFF687480u, mtex, 1.0f);
    draw_box_local((Vec3){ pos.x + fx * 0.54f, py + 0.56f, pos.z + fz * 0.54f }, (Vec3){ 0.14f, 0.12f, 0.18f }, 0.0f, gyaw, 0xFF424850u);
    draw_box_local((Vec3){ pos.x + fx * 0.38f, py + 0.75f, pos.z + fz * 0.38f }, (Vec3){ 0.16f, 0.12f, 0.18f }, 0.0f, gyaw, 0xFF70FF88u);
    /* Pointed German Shepherd ears */
    draw_box_local((Vec3){ pos.x + fx * 0.32f - rx * 0.09f, py + 0.76f, pos.z + fz * 0.32f - rz * 0.09f }, (Vec3){ 0.05f, 0.11f, 0.05f }, 0.0f, gyaw, 0xFF3E444Cu);
    draw_box_local((Vec3){ pos.x + fx * 0.32f + rx * 0.09f, py + 0.76f, pos.z + fz * 0.32f + rz * 0.09f }, (Vec3){ 0.05f, 0.11f, 0.05f }, 0.0f, gyaw, 0xFF3E444Cu);
}

/*
 * v0.18.0 Iconic Old World Blues Floating Think Tank Brain-in-Biogel-Jar Robot Rig (hcnawbRdLoY t=61200s):
 *  - Dr. Klein (cobalt-blue biogel dome), Dr. 0 (violet-purple dome), Dr. Dala (lime-green dome)
 *  - Translucent biogel jar + organic brain silhouette + hovering steel thruster skirt + cyan jet flame
 *  - 3 articulated robotic monitor arms: twin glowing cyan CRT eye displays + wide oscillating mouth screen!
 */
static void draw_think_tank_rig(const EngineState *s, Vec3 pos, float yaw, const char *name, uint32_t tint) {
    float gyaw = -yaw;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);
    float bob = sinf(s->time_sec * 2.6f + pos.x * 0.7f) * 0.09f;
    float hy = pos.y + 0.92f + bob;
    int mtex = s->metal_tex_slot;

    uint32_t jar_c = 0xFFE68838u; /* Dr. Klein: Cobalt-Blue Biogel */
    if (name && strstr(name, "DR. 0"))    jar_c = 0xFFD456A8u; /* Dr. 0: Violet-Purple Biogel */
    if (name && strstr(name, "DR. DALA")) jar_c = 0xFF56DC68u; /* Dr. Dala: Lime-Green Biogel */
    if (name && strstr(name, "MOBIUS"))   jar_c = 0xFF4258F4u; /* Dr. Mobius: Crimson-Orange Hologram */
    if (tint != 0xFFFFFFFFu && tint != 0xFF707070u) jar_c = tint;

    /* Hovering cyan propulsion cone + retro-futuristic brushed steel thruster ring */
    float jet_h = 0.24f + 0.06f * sinf(s->time_sec * 16.0f);
    draw_box_local((Vec3){ pos.x, hy - jet_h, pos.z }, (Vec3){ 0.22f, jet_h, 0.22f }, 0.0f, gyaw, 0xFFF4D050u);
    draw_textured_box_uv((Vec3){ pos.x, hy, pos.z }, (Vec3){ 0.44f, 0.18f, 0.44f }, gyaw, 0xFF7A8894u, mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x, hy + 0.16f, pos.z }, (Vec3){ 0.62f, 0.26f, 0.62f }, gyaw, 0xFF96A4B0u, mtex, 1.2f);
    /* Glowing Biogel Cylinder + Pinkish Brain Core + Domed Metallic Top Cap & Antenna */
    draw_box_local((Vec3){ pos.x, hy + 0.42f, pos.z }, (Vec3){ 0.48f, 0.56f, 0.48f }, 0.0f, gyaw, jar_c);
    draw_box_local((Vec3){ pos.x, hy + 0.54f, pos.z }, (Vec3){ 0.28f, 0.28f, 0.28f }, 0.0f, gyaw, 0xFFB8A2E0u);
    draw_textured_box_uv((Vec3){ pos.x, hy + 0.98f, pos.z }, (Vec3){ 0.52f, 0.12f, 0.52f }, gyaw, 0xFF8C9AA6u, mtex, 1.0f);
    draw_box_local((Vec3){ pos.x, hy + 1.10f, pos.z }, (Vec3){ 0.05f, 0.24f, 0.05f }, 0.0f, gyaw, 0xFFC8D4DCu);

    /* 3 Articulated Robotic Monitor Arms: Left Eye CRT, Right Eye CRT & Wide Central Mouth CRT! */
    /* Left & Right upper robotic struts + tilted CRT eye screens */
    draw_textured_box_uv((Vec3){ pos.x - rx * 0.42f + fx * 0.22f, hy + 0.58f, pos.z - rz * 0.42f + fz * 0.22f }, (Vec3){ 0.36f, 0.07f, 0.07f }, gyaw, 0xFF707E8Au, mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x + rx * 0.42f + fx * 0.22f, hy + 0.58f, pos.z + rz * 0.42f + fz * 0.22f }, (Vec3){ 0.36f, 0.07f, 0.07f }, gyaw, 0xFF707E8Au, mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x - rx * 0.56f + fx * 0.42f, hy + 0.56f, pos.z - rz * 0.56f + fz * 0.42f }, (Vec3){ 0.30f, 0.26f, 0.16f }, gyaw, 0xFF424E58u, mtex, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x + rx * 0.56f + fx * 0.42f, hy + 0.56f, pos.z + rz * 0.56f + fz * 0.42f }, (Vec3){ 0.30f, 0.26f, 0.16f }, gyaw, 0xFF424E58u, mtex, 1.0f);
    /* Glowing cyan-white CRT Eye displays + pupils */
    draw_box_local((Vec3){ pos.x - rx * 0.56f + fx * 0.51f, hy + 0.60f, pos.z - rz * 0.56f + fz * 0.51f }, (Vec3){ 0.24f, 0.18f, 0.03f }, 0.0f, gyaw, 0xFFF4EC9Cu);
    draw_box_local((Vec3){ pos.x + rx * 0.56f + fx * 0.51f, hy + 0.60f, pos.z + rz * 0.56f + fz * 0.51f }, (Vec3){ 0.24f, 0.18f, 0.03f }, 0.0f, gyaw, 0xFFF4EC9Cu);
    draw_box_local((Vec3){ pos.x - rx * 0.56f + fx * 0.53f, hy + 0.66f, pos.z - rz * 0.56f + fz * 0.53f }, (Vec3){ 0.07f, 0.07f, 0.02f }, 0.0f, gyaw, 0xFF282018u);
    draw_box_local((Vec3){ pos.x + rx * 0.56f + fx * 0.53f, hy + 0.66f, pos.z + rz * 0.56f + fz * 0.53f }, (Vec3){ 0.07f, 0.07f, 0.02f }, 0.0f, gyaw, 0xFF282018u);

    /* Central Wide Animated Mouth Oscilloscope CRT Monitor */
    draw_textured_box_uv((Vec3){ pos.x + fx * 0.46f, hy + 0.14f, pos.z + fz * 0.46f }, (Vec3){ 0.52f, 0.26f, 0.16f }, gyaw, 0xFF424E58u, mtex, 1.0f);
    draw_box_local((Vec3){ pos.x + fx * 0.55f, hy + 0.18f, pos.z + fz * 0.55f }, (Vec3){ 0.44f, 0.18f, 0.03f }, 0.0f, gyaw, 0xFF344828u);
    float mw = 0.05f + 0.05f * fabsf(sinf(s->time_sec * 5.0f + pos.x));
    draw_box_local((Vec3){ pos.x + fx * 0.57f, hy + 0.25f, pos.z + fz * 0.57f }, (Vec3){ 0.36f, mw, 0.02f }, 0.0f, gyaw, 0xFFF4EC88u);
}

/*
 * v0.18.0 Dead Money Ghost Person Hazmat Suit Rig:
 * Hunched Sierra Madre olive-brown hazmat suit, glowing emerald gas-mask goggles & Cosmic Knife Spear!
 */
static void draw_ghost_person_rig(const EngineState *s, Vec3 pos, float yaw, const ActorPose *pose, uint32_t tint) {
    float gyaw = -yaw;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);
    float py = pos.y + pose->pelvis_y;
    float drx = pose->death_tilt;
    uint32_t suit = (tint != 0xFFFFFFFFu) ? tint : 0xFF48565Cu;
    uint32_t dark = mul_color(suit, 0.72f);

    draw_textured_box_uv((Vec3){ pos.x - rx * 0.14f, py, pos.z - rz * 0.14f }, (Vec3){ 0.17f, 0.68f, 0.19f }, gyaw, dark, s->fabric_tex_slot, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x + rx * 0.14f, py, pos.z + rz * 0.14f }, (Vec3){ 0.17f, 0.68f, 0.19f }, gyaw, dark, s->fabric_tex_slot, 1.0f);
    draw_textured_box_uv((Vec3){ pos.x + fx * 0.06f, py + 0.66f, pos.z + fz * 0.06f }, (Vec3){ 0.48f, 0.62f, 0.30f }, gyaw, suit, s->fabric_tex_slot, 1.2f);
    /* Rebreather hazmat backpack + hunched arms */
    draw_textured_box_uv((Vec3){ pos.x - fx * 0.20f, py + 0.80f, pos.z - fz * 0.20f }, (Vec3){ 0.32f, 0.42f, 0.18f }, gyaw, 0xFF3A444Au, s->metal_tex_slot, 1.0f);
    draw_box_local((Vec3){ pos.x - rx * 0.30f + fx * 0.08f, py + 0.74f, pos.z - rz * 0.30f + fz * 0.08f }, (Vec3){ 0.15f, 0.54f, 0.16f }, pose->l_arm_pitch + drx, gyaw, suit);
    draw_box_local((Vec3){ pos.x + rx * 0.30f + fx * 0.08f, py + 0.78f, pos.z + rz * 0.30f + fz * 0.08f }, (Vec3){ 0.15f, 0.50f, 0.16f }, -0.58f + drx, gyaw, suit);
    /* Hazmat Hood + Twin Glowing Emerald Gas-Mask Lenses + Respirator Snout! */
    float hy = py + 1.28f + pose->head_bob;
    draw_box_local((Vec3){ pos.x + fx * 0.12f, hy, pos.z + fz * 0.12f }, (Vec3){ 0.24f, 0.26f, 0.25f }, 0.12f, gyaw, mul_color(suit, 0.90f));
    draw_box_local((Vec3){ pos.x + fx * 0.26f - rx * 0.055f, hy + 0.12f, pos.z + fz * 0.26f - rz * 0.055f }, (Vec3){ 0.068f, 0.058f, 0.03f }, 0.0f, gyaw, 0xFF66FF78u);
    draw_box_local((Vec3){ pos.x + fx * 0.26f + rx * 0.055f, hy + 0.12f, pos.z + fz * 0.26f + rz * 0.055f }, (Vec3){ 0.068f, 0.058f, 0.03f }, 0.0f, gyaw, 0xFF66FF78u);
    draw_box_local((Vec3){ pos.x + fx * 0.27f, hy + 0.04f, pos.z + fz * 0.27f }, (Vec3){ 0.10f, 0.08f, 0.08f }, 0.0f, gyaw, 0xFF283034u);
    draw_weapon_in_hand(s, pos, yaw, py, pose, "COSMIC KNIFE SPEAR", NULL, -1);
}

/*
 * v0.18.0 Honest Hearts Joshua Graham ("The Burned Man") Rig:
 * Layered white linen head bandages, SLCPD dark tactical SWAT vest, rolled white sleeves & .45 Auto Pistol!
 */
static void draw_joshua_graham_rig(const EngineState *s, Vec3 pos, float yaw, const ActorPose *pose, uint32_t tint) {
    float gyaw = -yaw;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);
    float py = pos.y + pose->pelvis_y;
    float drx = pose->death_tilt;
    uint32_t vest = (tint != 0xFFFFFFFFu) ? tint : 0xFF342A24u;
    uint32_t linen = 0xFFE6E2D8u;

    draw_box_local((Vec3){ pos.x - rx * 0.13f, py, pos.z - rz * 0.13f }, (Vec3){ 0.17f, 0.72f, 0.19f }, pose->l_leg_pitch + drx, gyaw, 0xFF302E32u);
    draw_box_local((Vec3){ pos.x + rx * 0.13f, py, pos.z + rz * 0.13f }, (Vec3){ 0.17f, 0.72f, 0.19f }, pose->r_leg_pitch + drx, gyaw, 0xFF302E32u);
    /* Crisp white dress shirt torso + dark SLCPD tactical ballistic vest over chest */
    draw_box_local((Vec3){ pos.x, py + 0.78f, pos.z }, (Vec3){ 0.44f, 0.62f, 0.25f }, pose->torso_pitch + drx, gyaw, linen);
    draw_textured_box_uv((Vec3){ pos.x, py + 0.86f, pos.z }, (Vec3){ 0.48f, 0.48f, 0.30f }, gyaw, vest, s->fabric_tex_slot, 1.0f);
    /* Rolled white upper sleeves + bandaged forearms! */
    draw_box_local((Vec3){ pos.x - rx * 0.30f, py + 1.08f, pos.z - rz * 0.30f }, (Vec3){ 0.15f, 0.28f, 0.15f }, pose->l_arm_pitch + drx, gyaw, linen);
    draw_box_local((Vec3){ pos.x - rx * 0.30f, py + 0.80f, pos.z - rz * 0.30f }, (Vec3){ 0.13f, 0.28f, 0.14f }, pose->l_arm_pitch + drx, gyaw, 0xFFD4CEBEu);
    draw_box_local((Vec3){ pos.x + rx * 0.30f, py + 1.10f, pos.z + rz * 0.30f }, (Vec3){ 0.15f, 0.26f, 0.15f }, -0.62f + drx, gyaw, linen);
    draw_box_local((Vec3){ pos.x + rx * 0.30f, py + 0.84f, pos.z + rz * 0.30f }, (Vec3){ 0.13f, 0.26f, 0.14f }, -0.62f + drx, gyaw, 0xFFD4CEBEu);
    /* Iconic White Linen Bandaged Head with dark eye slit! */
    float hy = py + 1.40f + pose->head_bob;
    draw_textured_box_uv((Vec3){ pos.x, hy, pos.z }, (Vec3){ 0.20f, 0.24f, 0.20f }, gyaw, linen, s->fabric_tex_slot, 1.4f);
    draw_box_local((Vec3){ pos.x + fx * 0.105f, hy + 0.12f, pos.z + fz * 0.105f }, (Vec3){ 0.14f, 0.036f, 0.02f }, 0.0f, gyaw, 0xFF1E1A18u);
    draw_weapon_in_hand(s, pos, yaw, py, pose, "A LIGHT SHINING .45", NULL, -1);
}

/*
 * v0.18.0 Lonesome Road Ulysses Rig:
 * Sleeveless charcoal Old World Flag duster coat, respirator mask, dreadlocks & Old Glory flagstaff!
 */
static void draw_ulysses_rig(const EngineState *s, Vec3 pos, float yaw, const ActorPose *pose, uint32_t tint) {
    float gyaw = -yaw;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);
    float py = pos.y + pose->pelvis_y;
    float drx = pose->death_tilt;
    uint32_t duster = (tint != 0xFFFFFFFFu) ? tint : 0xFF282C34u;
    uint32_t skin   = 0xFF566E8Cu;

    draw_box_local((Vec3){ pos.x - rx * 0.13f, py, pos.z - rz * 0.13f }, (Vec3){ 0.17f, 0.72f, 0.19f }, pose->l_leg_pitch + drx, gyaw, 0xFF24262Au);
    draw_box_local((Vec3){ pos.x + rx * 0.13f, py, pos.z + rz * 0.13f }, (Vec3){ 0.17f, 0.72f, 0.19f }, pose->r_leg_pitch + drx, gyaw, 0xFF24262Au);
    /* Sweeping charcoal Old World Flag Duster coat tails + glowing stars-and-stripes back emblem! */
    draw_textured_box_uv((Vec3){ pos.x - fx * 0.12f, py + 0.24f, pos.z - fz * 0.12f }, (Vec3){ 0.54f, 0.64f, 0.12f }, gyaw, duster, s->fabric_tex_slot, 1.2f);
    draw_textured_box_uv((Vec3){ pos.x, py + 0.78f, pos.z }, (Vec3){ 0.46f, 0.64f, 0.27f }, gyaw, duster, s->fabric_tex_slot, 1.2f);
    draw_box_local((Vec3){ pos.x - fx * 0.145f, py + 0.96f, pos.z - fz * 0.145f }, (Vec3){ 0.24f, 0.26f, 0.03f }, 0.0f, gyaw, 0xFF88542Cu);
    draw_box_local((Vec3){ pos.x - fx * 0.155f, py + 1.02f, pos.z - fz * 0.155f }, (Vec3){ 0.16f, 0.14f, 0.02f }, 0.0f, gyaw, 0xFF42B6FFu);
    /* Sleeveless muscular arms w/ forearm wraps */
    draw_box_local((Vec3){ pos.x - rx * 0.30f, py + 0.80f, pos.z - rz * 0.30f }, (Vec3){ 0.14f, 0.54f, 0.15f }, pose->l_arm_pitch + drx, gyaw, skin);
    draw_box_local((Vec3){ pos.x + rx * 0.30f, py + 0.84f, pos.z + rz * 0.30f }, (Vec3){ 0.14f, 0.50f, 0.15f }, -0.58f + drx, gyaw, skin);
    /* Head + Dreadlocks + Half-Face Divide Respirator Mask! */
    float hy = py + 1.40f + pose->head_bob;
    draw_box_local((Vec3){ pos.x, hy + 0.02f, pos.z }, (Vec3){ 0.18f, 0.21f, 0.18f }, 0.0f, gyaw, skin);
    draw_box_local((Vec3){ pos.x - fx * 0.06f, hy + 0.06f, pos.z - fz * 0.06f }, (Vec3){ 0.22f, 0.22f, 0.16f }, 0.0f, gyaw, 0xFF18181Cu);
    draw_box_local((Vec3){ pos.x + fx * 0.10f, hy + 0.02f, pos.z + fz * 0.10f }, (Vec3){ 0.16f, 0.10f, 0.08f }, 0.0f, gyaw, 0xFF384048u);
    draw_box_local((Vec3){ pos.x + fx * 0.14f, hy + 0.04f, pos.z + fz * 0.14f }, (Vec3){ 0.05f, 0.04f, 0.03f }, 0.0f, gyaw, 0xFF42A8FFu);
    draw_weapon_in_hand(s, pos, yaw, py, pose, "OLD GLORY", NULL, -1);
}

/*
 * Sculpted Multi-Part Textured Mojave Creature Rigs (v0.17.0):
 * Eliminates 100% of cyan-box Deathclaws, blocky Geckos, and missing-species creatures!
 */
static void draw_creature_rig(const EngineState *s, Vec3 pos, float yaw, const ActorPose *pose,
                              const char *name, uint32_t tint) {
    float gyaw = -yaw;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);
    float py = pos.y + pose->pelvis_y;
    float drx = pose->death_tilt;
    int rtex = s->rock_tex_slot;
    int ctex = s->cactus_tex_slot;
    int mtex = s->metal_tex_slot;

    if (name && strstr(name, "DEATHCLAW")) {
        /* Towering 2.25m Apex Mojave Deathclaw: horned skull, curved spine, sweeping tail & razor claws! */
        uint32_t hide = (tint == 0xFFFFFFFFu) ? 0xFF76685Cu : tint;
        uint32_t dark = mul_color(hide, 0.74f);
        uint32_t horn = 0xFF282624u;
        /* Digitigrade muscular hind legs & talons */
        draw_textured_box_uv((Vec3){ pos.x - rx * 0.24f, py, pos.z - rz * 0.24f }, (Vec3){ 0.22f, 0.84f, 0.30f }, gyaw, dark, rtex, 1.4f);
        draw_textured_box_uv((Vec3){ pos.x + rx * 0.24f, py, pos.z + rz * 0.24f }, (Vec3){ 0.22f, 0.84f, 0.30f }, gyaw, dark, rtex, 1.4f);
        /* Thick armored counter-balance tail sweeping behind */
        draw_textured_box_uv((Vec3){ pos.x - fx * 0.45f, py + 0.62f, pos.z - fz * 0.45f }, (Vec3){ 0.28f, 0.28f, 0.70f }, gyaw, dark, rtex, 1.2f);
        draw_textured_box_uv((Vec3){ pos.x - fx * 1.05f, py + 0.46f, pos.z - fz * 1.05f }, (Vec3){ 0.16f, 0.18f, 0.68f }, gyaw, dark, rtex, 1.0f);
        /* Broad hunched muscular torso & dorsal ridge plates */
        draw_textured_box_uv((Vec3){ pos.x + fx * 0.08f, py + 0.78f, pos.z + fz * 0.08f }, (Vec3){ 0.72f, 0.84f, 0.56f }, gyaw, hide, rtex, 1.6f);
        draw_textured_box_uv((Vec3){ pos.x + fx * 0.20f, py + 1.54f, pos.z + fz * 0.20f }, (Vec3){ 0.82f, 0.32f, 0.50f }, gyaw, mul_color(hide, 1.08f), rtex, 1.2f);
        /* Snarling reptilian skull + glowing amber eyes + iconic swept-back curved horns! */
        draw_textured_box_uv((Vec3){ pos.x + fx * 0.42f, py + 1.72f, pos.z + fz * 0.42f }, (Vec3){ 0.36f, 0.34f, 0.48f }, gyaw, hide, rtex, 1.0f);
        draw_box_local((Vec3){ pos.x + fx * 0.66f - rx * 0.10f, py + 1.92f, pos.z + fz * 0.66f - rz * 0.10f }, (Vec3){ 0.06f, 0.05f, 0.04f }, 0.0f, gyaw, 0xFF40D8FFu);
        draw_box_local((Vec3){ pos.x + fx * 0.66f + rx * 0.10f, py + 1.92f, pos.z + fz * 0.66f + rz * 0.10f }, (Vec3){ 0.06f, 0.05f, 0.04f }, 0.0f, gyaw, 0xFF40D8FFu);
        draw_box_local((Vec3){ pos.x + fx * 0.24f - rx * 0.22f, py + 1.98f, pos.z + fz * 0.24f - rz * 0.22f }, (Vec3){ 0.09f, 0.42f, 0.12f }, -0.68f, gyaw, horn);
        draw_box_local((Vec3){ pos.x + fx * 0.24f + rx * 0.22f, py + 1.98f, pos.z + fz * 0.24f + rz * 0.22f }, (Vec3){ 0.09f, 0.42f, 0.12f }, -0.68f, gyaw, horn);
        /* Long muscular forearms & huge slashing triple claws! */
        draw_box_local((Vec3){ pos.x - rx * 0.48f + fx * 0.22f, py + 1.05f, pos.z - rz * 0.48f + fz * 0.22f },
                       (Vec3){ 0.20f, 0.72f, 0.22f }, -0.65f + pose->l_arm_pitch + drx, gyaw, hide);
        draw_box_local((Vec3){ pos.x + rx * 0.48f + fx * 0.22f, py + 1.05f, pos.z + rz * 0.48f + fz * 0.22f },
                       (Vec3){ 0.20f, 0.72f, 0.22f }, -0.65f + pose->r_arm_pitch + drx, gyaw, hide);
        draw_box_local((Vec3){ pos.x - rx * 0.48f + fx * 0.56f, py + 0.96f, pos.z - rz * 0.48f + fz * 0.56f },
                       (Vec3){ 0.18f, 0.08f, 0.34f }, 0.2f, gyaw, 0xFFD8D0C0u);
        draw_box_local((Vec3){ pos.x + rx * 0.48f + fx * 0.56f, py + 0.96f, pos.z + rz * 0.48f + fz * 0.56f },
                       (Vec3){ 0.18f, 0.08f, 0.34f }, 0.2f, gyaw, 0xFFD8D0C0u);
        return;
    }

    if (name && (strstr(name, "SCORP") || strstr(name, "ROBOSCORP"))) {
        /* Radscorpion / Bark Scorpion / X-42 Giant Robo-Scorpion: 6 legs, twin pincers & curled stinger tail! */
        int is_robo = (strstr(name, "ROBOSCORP") != NULL);
        int is_bark = (strstr(name, "BARK") != NULL);
        float sc = is_robo ? 1.45f : (is_bark ? 0.78f : 1.05f);
        uint32_t shell = (tint != 0xFFFFFFFFu) ? tint : (is_robo ? 0xFF8CA0ACu : (is_bark ? 0xFF6A849Cu : 0xFF424A56u));
        uint32_t stinger = is_robo ? 0xFF55FFAAu : 0xFF55D4FFu;
        int stex = is_robo ? mtex : rtex;

        /* Armored segmented carapace */
        draw_textured_box_uv((Vec3){ pos.x, py + 0.24f * sc, pos.z }, (Vec3){ 0.74f * sc, 0.36f * sc, 0.98f * sc }, gyaw, shell, stex, 1.4f);
        /* 6 articulated scuttling legs (3 left, 3 right) */
        for (int li = -1; li <= 1; li++) {
            float lz = (float)li * 0.28f * sc;
            float lift = ((li & 1) ? 0.06f : -0.06f) * sinf(pose->l_leg_pitch * 4.0f);
            draw_box_local((Vec3){ pos.x - rx * 0.52f * sc + fx * lz, py + 0.02f + fabsf(lift), pos.z - rz * 0.52f * sc + fz * lz },
                           (Vec3){ 0.38f * sc, 0.10f * sc, 0.10f * sc }, 0.0f, gyaw, mul_color(shell, 0.82f));
            draw_box_local((Vec3){ pos.x + rx * 0.52f * sc + fx * lz, py + 0.02f + fabsf(-lift), pos.z + rz * 0.52f * sc + fz * lz },
                           (Vec3){ 0.38f * sc, 0.10f * sc, 0.10f * sc }, 0.0f, gyaw, mul_color(shell, 0.82f));
        }
        /* Twin curved front pincer claws */
        draw_textured_box_uv((Vec3){ pos.x - rx * 0.38f * sc + fx * 0.62f * sc, py + 0.28f * sc, pos.z - rz * 0.38f * sc + fz * 0.62f * sc },
                             (Vec3){ 0.24f * sc, 0.18f * sc, 0.46f * sc }, gyaw + 0.25f, mul_color(shell, 1.12f), stex, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x + rx * 0.38f * sc + fx * 0.62f * sc, py + 0.28f * sc, pos.z + rz * 0.38f * sc + fz * 0.62f * sc },
                             (Vec3){ 0.24f * sc, 0.18f * sc, 0.46f * sc }, gyaw - 0.25f, mul_color(shell, 1.12f), stex, 1.0f);
        /* Arched 4-segment tail curling overhead + glowing venomous/plasma stinger! */
        draw_textured_box_uv((Vec3){ pos.x - fx * 0.56f * sc, py + 0.42f * sc, pos.z - fz * 0.56f * sc }, (Vec3){ 0.28f * sc, 0.24f * sc, 0.34f * sc }, gyaw, shell, stex, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x - fx * 0.64f * sc, py + 0.64f * sc, pos.z - fz * 0.64f * sc }, (Vec3){ 0.22f * sc, 0.38f * sc, 0.22f * sc }, gyaw, shell, stex, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x - fx * 0.38f * sc, py + 0.98f * sc, pos.z - fz * 0.38f * sc }, (Vec3){ 0.18f * sc, 0.18f * sc, 0.46f * sc }, gyaw, shell, stex, 1.0f);
        draw_box_local((Vec3){ pos.x - fx * 0.06f * sc, py + 0.94f * sc, pos.z - fz * 0.06f * sc }, (Vec3){ 0.12f * sc, 0.16f * sc, 0.24f * sc }, 0.3f, gyaw, stinger);
        if (is_robo) {
            draw_box_local((Vec3){ pos.x + fx * 0.52f * sc, py + 0.42f * sc, pos.z + fz * 0.52f * sc }, (Vec3){ 0.30f * sc, 0.10f * sc, 0.06f * sc }, 0.0f, gyaw, 0xFF42B6FFu);
        }
        return;
    }

    if (name && strstr(name, "GECKO")) {
        /* Bipedal Mojave / Golden Gecko with flared neck frill, swishing tail & nimble claws! */
        int is_gold = (strstr(name, "GOLDEN") != NULL);
        uint32_t scale_c = (tint != 0xFFFFFFFFu) ? tint : (is_gold ? 0xFF56BCE8u : 0xFF7EA280u);
        uint32_t frill_c = is_gold ? 0xFF3890D8u : 0xFF567C94u;
        draw_textured_box_uv((Vec3){ pos.x - rx * 0.14f, py, pos.z - rz * 0.14f }, (Vec3){ 0.13f, 0.46f, 0.16f }, gyaw, mul_color(scale_c, 0.85f), ctex, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x + rx * 0.14f, py, pos.z + rz * 0.14f }, (Vec3){ 0.13f, 0.46f, 0.16f }, gyaw, mul_color(scale_c, 0.85f), ctex, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x - fx * 0.44f, py + 0.22f, pos.z - fz * 0.44f }, (Vec3){ 0.14f, 0.14f, 0.68f }, gyaw, mul_color(scale_c, 0.82f), ctex, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x + fx * 0.06f, py + 0.42f, pos.z + fz * 0.06f }, (Vec3){ 0.36f, 0.46f, 0.34f }, gyaw, scale_c, ctex, 1.2f);
        /* Flared Mojave Gecko neck frill + lizard head + glowing eyes */
        draw_box_local((Vec3){ pos.x + fx * 0.18f, py + 0.80f, pos.z + fz * 0.18f }, (Vec3){ 0.56f, 0.30f, 0.08f }, 0.0f, gyaw, frill_c);
        draw_textured_box_uv((Vec3){ pos.x + fx * 0.34f, py + 0.86f, pos.z + fz * 0.34f }, (Vec3){ 0.24f, 0.20f, 0.36f }, gyaw, scale_c, ctex, 1.0f);
        draw_box_local((Vec3){ pos.x + fx * 0.44f - rx * 0.09f, py + 0.98f, pos.z + fz * 0.44f - rz * 0.09f }, (Vec3){ 0.05f, 0.05f, 0.05f }, 0.0f, gyaw, 0xFF42E0FFu);
        draw_box_local((Vec3){ pos.x + fx * 0.44f + rx * 0.09f, py + 0.98f, pos.z + fz * 0.44f + rz * 0.09f }, (Vec3){ 0.05f, 0.05f, 0.05f }, 0.0f, gyaw, 0xFF42E0FFu);
        draw_box_local((Vec3){ pos.x - rx * 0.25f + fx * 0.14f, py + 0.62f, pos.z - rz * 0.25f + fz * 0.14f }, (Vec3){ 0.10f, 0.34f, 0.11f }, -0.55f + pose->l_arm_pitch, gyaw, scale_c);
        draw_box_local((Vec3){ pos.x + rx * 0.25f + fx * 0.14f, py + 0.62f, pos.z + rz * 0.25f + fz * 0.14f }, (Vec3){ 0.10f, 0.34f, 0.11f }, -0.55f + pose->r_arm_pitch, gyaw, scale_c);
        return;
    }

    if (name && (strstr(name, "SUPER MUTANT") || strstr(name, "NIGHTKIN") || strstr(name, "MARCUS") || strstr(name, "LILY"))) {
        /* Hulking 2.15m Super Mutant / Nightkin with muscular torso, leather harness & heavy pauldron! */
        int is_nk = (strstr(name, "NIGHTKIN") || strstr(name, "LILY"));
        uint32_t skin = (tint != 0xFFFFFFFFu) ? tint : (is_nk ? 0xFF8C727Cu : 0xFF568A74u);
        uint32_t gear = 0xFF3E4A58u;
        draw_textured_box_uv((Vec3){ pos.x - rx * 0.20f, py, pos.z - rz * 0.20f }, (Vec3){ 0.25f, 0.86f, 0.28f }, gyaw, gear, s->fabric_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x + rx * 0.20f, py, pos.z + rz * 0.20f }, (Vec3){ 0.25f, 0.86f, 0.28f }, gyaw, gear, s->fabric_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x, py + 0.84f, pos.z }, (Vec3){ 0.72f, 0.86f, 0.44f }, gyaw, skin, rtex, 1.2f);
        draw_textured_box_uv((Vec3){ pos.x, py + 0.96f, pos.z }, (Vec3){ 0.76f, 0.30f, 0.48f }, gyaw, gear, mtex, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x - rx * 0.46f, py + 0.92f, pos.z - rz * 0.46f }, (Vec3){ 0.24f, 0.74f, 0.24f }, gyaw, skin, rtex, 1.0f);
        draw_textured_box_uv((Vec3){ pos.x + rx * 0.46f, py + 0.96f, pos.z + rz * 0.46f }, (Vec3){ 0.24f, 0.70f, 0.24f }, gyaw, skin, rtex, 1.0f);
        draw_box_local((Vec3){ pos.x, py + 1.72f, pos.z }, (Vec3){ 0.28f, 0.30f, 0.28f }, 0.0f, gyaw, mul_color(skin, 1.05f));
        if (strstr(name, "LILY")) {
            /* Grandma Lily's iconic sun hat! */
            draw_box_local((Vec3){ pos.x, py + 2.00f, pos.z }, (Vec3){ 0.46f, 0.04f, 0.46f }, 0.0f, gyaw, 0xFF8CA8C8u);
            draw_box_local((Vec3){ pos.x, py + 2.04f, pos.z }, (Vec3){ 0.28f, 0.10f, 0.28f }, 0.0f, gyaw, 0xFF7C98B8u);
        }
        draw_weapon_in_hand(s, pos, yaw, py + 0.30f, pose, strstr(name, "LILY") ? "VERTIBIRD BLADE" : "ASSAULT RIFLE", NULL, -1);
        return;
    }

    /* Feral Ghoul / Glowing One / Spore Carrier: hunched irradiated silhouette! */
    int is_glow = (name && (strstr(name, "GLOWING") || strstr(name, "SPORE")));
    uint32_t gskin = (tint != 0xFFFFFFFFu) ? tint : (is_glow ? 0xFF66FF78u : 0xFF727C8Au);
    uint32_t grags = is_glow ? 0xFF42AA50u : 0xFF48443Eu;
    draw_box_local((Vec3){ pos.x - rx * 0.12f, py, pos.z - rz * 0.12f }, (Vec3){ 0.14f, 0.66f, 0.16f }, pose->l_leg_pitch + drx, gyaw, grags);
    draw_box_local((Vec3){ pos.x + rx * 0.12f, py, pos.z + rz * 0.12f }, (Vec3){ 0.14f, 0.66f, 0.16f }, pose->r_leg_pitch + drx, gyaw, grags);
    draw_box_local((Vec3){ pos.x + fx * 0.08f, py + 0.64f, pos.z + fz * 0.08f }, (Vec3){ 0.36f, 0.56f, 0.22f }, 0.24f + drx, gyaw, gskin);
    draw_box_local((Vec3){ pos.x - rx * 0.24f + fx * 0.22f, py + 0.72f, pos.z - rz * 0.24f + fz * 0.22f }, (Vec3){ 0.11f, 0.52f, 0.12f }, -0.85f + pose->l_arm_pitch, gyaw, gskin);
    draw_box_local((Vec3){ pos.x + rx * 0.24f + fx * 0.22f, py + 0.72f, pos.z + rz * 0.24f + fz * 0.22f }, (Vec3){ 0.11f, 0.52f, 0.12f }, -0.85f + pose->r_arm_pitch, gyaw, gskin);
    draw_box_local((Vec3){ pos.x + fx * 0.18f, py + 1.22f, pos.z + fz * 0.18f }, (Vec3){ 0.18f, 0.20f, 0.19f }, 0.0f, gyaw, mul_color(gskin, 1.08f));
}

/* ReSA-PSP-DX style dynamic graphics preset ranges — atmospheric Mojave fog hiding far pop-in! */
static void gfx_preset_ranges(uint8_t preset, float *fog_near, float *fog_far, float *cull_d) {
    switch (preset) {
        case 0:  *fog_near = 20.0f; *fog_far = 56.0f;  *cull_d = 60.0f;  break; /* LOW */
        case 2:  *fog_near = 40.0f; *fog_far = 115.0f; *cull_d = 122.0f; break; /* HIGH */
        case 3:  *fog_near = 56.0f; *fog_far = 158.0f; *cull_d = 165.0f; break; /* HORIZON */
        default: *fog_near = 28.0f; *fog_far = 82.0f;  *cull_d = 88.0f;  break; /* BALANCED */
    }
}

/* Ring-2 Retail Distant Landscape LOD Streaming Renderer (meshes/landscape/lod .pmdl) */
static void draw_distant_retail_lods(const EngineState *s, uint32_t fog_c) {
    if (!s || s->in_interior || s->lod_chunk_count <= 0) return;
    sceGumMatrixMode(GU_PROJECTION);
    sceGumPushMatrix();
    sceGumLoadIdentity();
    float fov = (s->cfg_fov >= 50.0f && s->cfg_fov <= 90.0f) ? s->cfg_fov : 62.0f;
    sceGumPerspective(fov, 480.0f / 272.0f, 8.0f, 3800.0f);
    sceGumMatrixMode(GU_MODEL);
    sceGuFog(180.0f, 3200.0f, fog_c);
    sceGuEnable(GU_LIGHTING);
    sceGuColor(0xFFFFFFFFu);

    int drawn = 0;
    for (int i = 0; i < s->lod_chunk_count && drawn < 12; i++) {
        const FnvPspLodEntry *le = &s->lod_chunks[i];
        if (!gfx_should_draw_lod_chunk(s, le)) continue;
        /* Strictly read-only: LOD models are preloaded outside sceGuStart() in assets_load_lod_entries_disk() */
        int mslot = s->lod_model_slots[i];
        if (mslot < 0 || mslot >= s->model_count) continue;
        const LoadedModel *m = &s->models[mslot];
        if (!m->loaded || !m->verts || !m->indices || strcmp(m->rel_path, le->model_path) != 0) continue;
        sceGumLoadIdentity();
        ScePspFVector3 sc = { FNV_GB_UNIT_SCALE, FNV_GB_UNIT_SCALE, FNV_GB_UNIT_SCALE };
        sceGumScale(&sc);
        int tslot = (m->tex_slot >= 0) ? m->tex_slot : s->ground_tex_slot;
        bind_tex_slot_ex(tslot, 0);
        if (m->flat_verts && m->flat_vert_count >= 3u) {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                            (int)m->flat_vert_count, 0, m->flat_verts);
        } else {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                            (int)m->hdr.index_count, m->indices, m->verts);
        }
        drawn++;
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumPopMatrix();
    sceGumMatrixMode(GU_MODEL);
}

/* Ring-2 Sculpted & Textured Multi-Part Distant Mojave Mega-Landmark Skyline LOD Renderer! */
static void draw_distant_horizon_landmarks(const EngineState *s, uint32_t fog_c) {
    if (s->in_interior || !s->open_world_active || s->stream_plan.landmark_count == 0) return;

    /* Atmospheric horizon fog blend across the expanded 2.4km Mojave Wasteland! */
    sceGuFog(95.0f, 440.0f, fog_c);
    int mtex = s->metal_tex_slot;
    int rtex = s->rock_tex_slot;
    int ptex = s->plaster_tex_slot;
    int ctex = s->cactus_tex_slot;

    for (uint8_t i = 0; i < s->stream_plan.landmark_count; i++) {
        RsHubMeta hm;
        if (fnv_rs_get_hub_meta(s->stream_plan.landmark_hubs[i], &hm) != 0) continue;
        float dx = hm.ax - s->cam_eye.x;
        float dz = hm.az - s->cam_eye.z;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < 68.0f || d > 900.0f) continue;

        float px = hm.ax, pz = hm.az;
        float sc = 1.0f;
        if (d > 142.0f) {
            sc = 142.0f / d;
            px = s->cam_eye.x + dx * sc;
            pz = s->cam_eye.z + dz * sc;
        }
        float py = -1.2f;
        switch (hm.landmark_kind) {
            case 1: /* Lucky 38 Tapered Tower, Saucer Deck, Spire & New Vegas Strip Skyline! */
                draw_textured_box_uv((Vec3){ px, py, pz }, (Vec3){ 11.0f * sc, 10.0f * sc, 11.0f * sc }, 0.0f, 0xFF9EA6B4u, mtex, 1.5f);
                draw_textured_box_uv((Vec3){ px, py + 9.0f * sc, pz }, (Vec3){ 6.4f * sc, 30.0f * sc, 6.4f * sc }, 0.0f, 0xFFB0B8C8u, mtex, 2.0f);
                draw_textured_box_uv((Vec3){ px, py + 36.5f * sc, pz }, (Vec3){ 16.5f * sc, 2.2f * sc, 16.5f * sc }, 0.3f, 0xFFC0C8D4u, mtex, 2.0f);
                draw_box_local((Vec3){ px, py + 38.6f * sc, pz }, (Vec3){ 19.5f * sc, 3.0f * sc, 19.5f * sc }, 0.0f, s->time_sec * 0.12f, 0xFF56B8F2u);
                draw_textured_box_uv((Vec3){ px, py + 41.6f * sc, pz }, (Vec3){ 13.0f * sc, 2.8f * sc, 13.0f * sc }, 0.0f, 0xFFB4BCCAu, mtex, 1.5f);
                draw_box_local((Vec3){ px, py + 44.4f * sc, pz }, (Vec3){ 1.6f * sc, 15.0f * sc, 1.6f * sc }, 0.0f, 0.0f, 0xFF9CD8FFu);
                draw_textured_box_uv((Vec3){ px - 17.0f * sc, py, pz + 4.0f * sc }, (Vec3){ 11.0f * sc, 19.0f * sc, 8.0f * sc }, 0.0f, 0xFF988AA4u, ptex, 2.0f);
                draw_box_local((Vec3){ px - 17.0f * sc, py + 19.0f * sc, pz + 4.0f * sc }, (Vec3){ 8.0f * sc, 2.5f * sc, 6.0f * sc }, 0.0f, 0.0f, 0xFF55C4FFu);
                draw_textured_box_uv((Vec3){ px + 18.0f * sc, py, pz + 3.0f * sc }, (Vec3){ 12.0f * sc, 16.0f * sc, 8.0f * sc }, 0.0f, 0xFF9E849Eu, ptex, 2.0f);
                break;
            case 2: /* HELIOS One Tapered Solar Collector Spire & Concentric Mirror Array */
                draw_textured_box_uv((Vec3){ px, py, pz }, (Vec3){ 9.5f * sc, 6.0f * sc, 9.5f * sc }, 0.0f, 0xFFB8C2CAu, mtex, 1.5f);
                draw_textured_box_uv((Vec3){ px, py + 5.5f * sc, pz }, (Vec3){ 4.6f * sc, 26.0f * sc, 4.6f * sc }, 0.0f, 0xFFCCD4DCu, mtex, 2.0f);
                draw_box_local((Vec3){ px, py + 30.5f * sc, pz }, (Vec3){ 6.2f * sc, 5.2f * sc, 6.2f * sc }, 0.0f, 0.0f, 0xFF98EEFFu);
                draw_textured_box_uv((Vec3){ px - 11.0f * sc, py, pz + 2.0f * sc }, (Vec3){ 6.5f * sc, 2.2f * sc, 4.0f * sc }, 0.3f, 0xFFA4C2DCu, mtex, 1.0f);
                draw_textured_box_uv((Vec3){ px + 11.0f * sc, py, pz + 2.0f * sc }, (Vec3){ 6.5f * sc, 2.2f * sc, 4.0f * sc }, -0.3f, 0xFFA4C2DCu, mtex, 1.0f);
                break;
            case 3: /* Sculpted Textured Novac Dinky the T-Rex Silhouette */
                draw_textured_box_uv((Vec3){ px - 2.2f * sc, py, pz }, (Vec3){ 2.6f * sc, 7.5f * sc, 3.2f * sc }, 0.0f, 0xFF9EC4A2u, ctex, 1.5f);
                draw_textured_box_uv((Vec3){ px + 2.2f * sc, py, pz }, (Vec3){ 2.6f * sc, 7.5f * sc, 3.2f * sc }, 0.0f, 0xFF9EC4A2u, ctex, 1.5f);
                draw_textured_box_uv((Vec3){ px, py + 7.0f * sc, pz }, (Vec3){ 5.8f * sc, 6.8f * sc, 8.0f * sc }, 0.0f, 0xFFACD4B0u, ctex, 2.0f);
                draw_textured_box_uv((Vec3){ px, py + 4.0f * sc, pz - 6.8f * sc }, (Vec3){ 2.8f * sc, 3.4f * sc, 8.5f * sc }, 0.0f, 0xFF94BA98u, ctex, 1.5f);
                draw_textured_box_uv((Vec3){ px, py + 13.0f * sc, pz + 3.2f * sc }, (Vec3){ 3.6f * sc, 6.2f * sc, 3.8f * sc }, 0.0f, 0xFFB2DCB6u, ctex, 1.5f);
                draw_textured_box_uv((Vec3){ px, py + 18.2f * sc, pz + 5.8f * sc }, (Vec3){ 4.2f * sc, 3.8f * sc, 6.4f * sc }, 0.0f, 0xFFBCE6C0u, ctex, 1.5f);
                break;
            case 4: /* Hoover Dam Sweeping Concrete Wall, 4 Intake Towers & Canyon Cliffs */
                draw_textured_box_uv((Vec3){ px, py, pz }, (Vec3){ 36.0f * sc, 21.0f * sc, 7.5f * sc }, 0.0f, 0xFFD0D6D8u, ptex, 3.0f);
                draw_textured_box_uv((Vec3){ px - 22.0f * sc, py, pz }, (Vec3){ 12.0f * sc, 25.0f * sc, 12.0f * sc }, 0.2f, 0xFFD0BEAAu, rtex, 2.5f);
                draw_textured_box_uv((Vec3){ px + 22.0f * sc, py, pz }, (Vec3){ 12.0f * sc, 25.0f * sc, 12.0f * sc }, -0.2f, 0xFFD0BEAAu, rtex, 2.5f);
                for (int ti = -1; ti <= 1; ti += 2) {
                    draw_textured_box_uv((Vec3){ px + (float)ti * 10.5f * sc, py, pz + 2.0f * sc }, (Vec3){ 3.6f * sc, 27.0f * sc, 3.6f * sc }, 0.0f, 0xFFBCC4CCu, mtex, 2.0f);
                    draw_textured_box_uv((Vec3){ px + (float)ti * 4.2f * sc,  py, pz + 2.0f * sc }, (Vec3){ 3.2f * sc, 25.0f * sc, 3.2f * sc }, 0.0f, 0xFFC2CAD2u, mtex, 2.0f);
                }
                break;
            case 5: /* Mojave Outpost Giant Ranger Unification Statues */
                draw_textured_box_uv((Vec3){ px, py, pz }, (Vec3){ 18.0f * sc, 4.0f * sc, 7.0f * sc }, 0.0f, 0xFFB8BCC0u, rtex, 2.0f);
                draw_textured_box_uv((Vec3){ px - 4.8f * sc, py + 4.0f * sc, pz }, (Vec3){ 3.8f * sc, 19.0f * sc, 3.8f * sc }, 0.0f, 0xFFA2AAB2u, mtex, 2.0f);
                draw_textured_box_uv((Vec3){ px + 4.8f * sc, py + 4.0f * sc, pz }, (Vec3){ 3.8f * sc, 19.0f * sc, 3.8f * sc }, 0.0f, 0xFFA2AAB2u, mtex, 2.0f);
                draw_textured_box_uv((Vec3){ px, py + 14.5f * sc, pz }, (Vec3){ 10.0f * sc, 2.0f * sc, 2.4f * sc }, 0.0f, 0xFFB8C0C8u, mtex, 1.5f);
                break;
            case 6: /* Black Mountain Tapered Radio Lattice Mast, Dish & Aviation Beacon */
                draw_textured_box_uv((Vec3){ px, py, pz }, (Vec3){ 8.5f * sc, 8.0f * sc, 8.5f * sc }, 0.0f, 0xFFB0AEA8u, rtex, 1.5f);
                draw_textured_box_uv((Vec3){ px, py + 7.5f * sc, pz }, (Vec3){ 4.2f * sc, 15.0f * sc, 4.2f * sc }, 0.0f, 0xFFB4BAC2u, mtex, 2.0f);
                draw_textured_box_uv((Vec3){ px, py + 22.0f * sc, pz }, (Vec3){ 2.2f * sc, 18.0f * sc, 2.2f * sc }, 0.0f, 0xFFC8D0D8u, mtex, 2.0f);
                draw_textured_box_uv((Vec3){ px + 3.0f * sc, py + 28.0f * sc, pz }, (Vec3){ 3.8f * sc, 3.8f * sc, 1.4f * sc }, 0.4f, 0xFFD4DCE4u, mtex, 1.0f);
                if (((int)(s->time_sec * 2.0f)) & 1) {
                    draw_box_local((Vec3){ px, py + 40.0f * sc, pz }, (Vec3){ 2.8f * sc, 2.8f * sc, 2.8f * sc }, 0.0f, 0.0f, 0xFF3838FFu);
                }
                break;
            case 7: /* REPCONN Rocket Dome & Twin Launch Gantries */
                draw_textured_box_uv((Vec3){ px, py, pz }, (Vec3){ 16.0f * sc, 8.0f * sc, 16.0f * sc }, 0.0f, 0xFFB6C0CCu, mtex, 2.0f);
                draw_textured_box_uv((Vec3){ px, py + 8.0f * sc, pz }, (Vec3){ 11.0f * sc, 5.5f * sc, 11.0f * sc }, 0.0f, 0xFFC6D0DCu, ptex, 2.0f);
                draw_textured_box_uv((Vec3){ px - 11.0f * sc, py, pz }, (Vec3){ 2.8f * sc, 19.0f * sc, 2.8f * sc }, 0.0f, 0xFFC0CAD6u, mtex, 2.0f);
                draw_textured_box_uv((Vec3){ px + 11.0f * sc, py, pz }, (Vec3){ 2.8f * sc, 19.0f * sc, 2.8f * sc }, 0.0f, 0xFFC0CAD6u, mtex, 2.0f);
                break;
            default: break;
        }
    }
}

/*
 * Hardware VFPU 2-Bone LBS Character Renderer (v0.13.5):
 *  - Uses pre-baked VFPU rest_verts for idle or far (>32m) actors (ZERO CPU loop!)
 *  - Uses Sony PSP Allegrex VFPU 2-bone LBS (`anim_build_humanoid_bones` + `anim_vfpu_skin_mesh`)
 *    for Courier 6 & moving/shooting characters — ZERO groin split, ZERO chicken-wing shoulders!
 *  - Locks Courier 6's RobCo Pip-Boy 3000 bracer directly to the exact deformed left wrist bone!
 */
static void draw_pmdl_character(const EngineState *s, const ActorEntity *actor,
                                Vec3 pos, float yaw, const ActorPose *pose,
                                const LoadedModel *m, uint32_t tint_abgr, int has_gun,
                                const char *actor_name) {
    if (!m->loaded || !m->verts || !m->indices) return;

    float min_y = m->bounds_min[1], max_y = m->bounds_max[1];
    float span_y = max_y - min_y;
    if (span_y < 1e-4f) span_y = 1.0f;
    float cx = 0.5f * (m->bounds_min[0] + m->bounds_max[0]);
    float cz = 0.5f * (m->bounds_min[2] + m->bounds_max[2]);

    int is_robo = actor_is_robot(actor_name);
    int is_crea = actor_is_creature(actor_name);
    int is_courier = (actor_name && strcmp(actor_name, "COURIER") == 0);
    float target_body_h = gfx_calc_actor_target_height(actor_name, is_robo, is_crea);
    float py = pos.y + pose->pelvis_y;

    /* Exact Gamebryo Humanoid Proportional Sizing (v0.14.0):
     *  - If a NIF is upperbody-only (min_y > 22 on max_y > 80), keep ground reference at y=0
     *    (norm = 1.48 / max_y) and draw fitted legs underneath instead of stretching the torso 1.6x!
     *  - Clamp horizontal X/Z scale so shoulders/torso NEVER exceed authentic human width (~0.46m)! */
    int upper_only = (!is_robo && !is_crea && max_y > 75.0f && min_y > 22.0f);
    float norm_y = upper_only ? (target_body_h / max_y) : (target_body_h / span_y);
    float norm_xz = norm_y;
    if (!is_robo && !is_crea) {
        float tw = (m->torso_width > 1e-3f) ? m->torso_width : (0.28f * span_y);
        float max_tw = 0.46f;
        if (tw * norm_xz > max_tw) {
            norm_xz = max_tw / tw;
        }
    }
    float pivot_y = upper_only ? 0.0f : min_y;

    if (upper_only) {
        float leg_h = min_y * norm_y + 0.06f;
        float rx_v = cosf(yaw), rz_v = sinf(yaw);
        uint32_t leg_c = is_courier ? 0xFF6A482Au : 0xFF3E3B36u;
        draw_box_local((Vec3){ pos.x - rx_v * 0.11f, py, pos.z - rz_v * 0.11f },
                       (Vec3){ 0.14f, leg_h, 0.16f }, pose->l_leg_pitch + pose->death_tilt, -yaw, leg_c);
        draw_box_local((Vec3){ pos.x + rx_v * 0.11f, py, pos.z + rz_v * 0.11f },
                       (Vec3){ 0.14f, leg_h, 0.16f }, pose->r_leg_pitch + pose->death_tilt, -yaw, leg_c);
    }

    float d2 = (pos.x - s->player_pos.x) * (pos.x - s->player_pos.x) +
               (pos.z - s->player_pos.z) * (pos.z - s->player_pos.z);
    int is_moving = (fabsf(pose->l_leg_pitch) > 0.025f || fabsf(pose->r_leg_pitch) > 0.025f ||
                     fabsf(pose->l_arm_pitch) > 0.025f || pose->gun_kick > 0.02f);

    const FnvPspVertex *draw_v = m->rest_verts ? m->rest_verts : m->verts;
    uint32_t vc = m->hdr.vertex_count;
    Vec3 l_wrist_local = { cx - span_y * 0.19f, min_y + span_y * 0.54f, cz };
    Vec3 r_wrist_local = { cx + span_y * 0.19f, min_y + span_y * 0.58f, cz - span_y * 0.14f };
    int use_hw_skin = 0;

    if (!is_robo && !is_crea && m->hw_skin_verts && vc <= 4096u &&
        (is_courier || (is_moving && d2 < 1024.0f))) {
        /* v0.23.0 PSP GE Hardware 8-Bone Vertex Skinning (ZERO CPU vertex loop / ZERO copy!) */
        float bms[FNVPSP_SKIN_BONES][16];
        anim_build_humanoid_bones(m, pose, has_gun, bms, &l_wrist_local, &r_wrist_local);
        for (unsigned b = 0; b < FNVPSP_SKIN_BONES; b++) {
            sceGuBoneMatrix(b, (const ScePspFMatrix4 *)bms[b]);
        }
        use_hw_skin = 1;
        ((EngineState *)s)->perf_hw_skinned_draws++;
    } else if (!is_robo && !is_crea && m->skin_weights && vc <= 4096u &&
               (is_courier || (is_moving && d2 < 1024.0f))) {
        float bms[FNVPSP_SKIN_BONES][16];
        anim_build_humanoid_bones(m, pose, has_gun, bms, &l_wrist_local, &r_wrist_local);
        if (is_moving || !m->rest_verts) {
            FnvPspVertex *anim_v = (FnvPspVertex *)sceGuGetMemory(vc * sizeof(FnvPspVertex));
            anim_vfpu_skin_mesh(m->verts, m->skin_weights, anim_v, vc, bms);
            draw_v = anim_v;
        }
    }

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = { pos.x, py, pos.z };
    ScePspFVector3 sc = { norm_xz, norm_y, norm_xz };
    ScePspFVector3 pivot = { -cx, -pivot_y, -cz };
    sceGumTranslate(&t);
    sceGumRotateY(-yaw);
    if (fabsf(pose->death_tilt + pose->torso_pitch) > 0.002f) {
        sceGumRotateX(pose->death_tilt + pose->torso_pitch * 0.35f);
    }
    sceGumScale(&sc);
    sceGumTranslate(&pivot);

    int use_spec = (is_robo || (is_courier && fnv_get_armor(s->player_stats.equipped_armor)->dt >= 14));
    if (use_spec) {
        sceGuSpecular(12.0f);
        sceGuLightColor(0, GU_SPECULAR, 0xFFE8EEF4u);
    }
    int vtype = use_hw_skin
        ? (GU_WEIGHT_8BIT | GU_WEIGHTS(8) | GU_TEXTURE_32BITF | GU_COLOR_8888 |
           GU_NORMAL_8BIT | GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D)
        : (GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
           GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D);
    const void *vptr = use_hw_skin ? (const void *)m->hw_skin_verts : (const void *)draw_v;

    sceGuEnable(GU_LIGHTING);
    sceGuColor(tint_abgr);
    if (m->submesh_count > 0) {
        for (uint8_t si = 0; si < m->submesh_count; si++) {
            const FnvPspSubmesh *sm = &m->submeshes[si];
            if (sm->idx_count < 3 || sm->first_idx + sm->idx_count > m->hdr.index_count) continue;
            int slot = gfx_resolve_char_submesh_tex(s, actor, is_courier, m, (int)si);
            if (slot < 0) slot = is_robo ? s->metal_tex_slot : s->char_tex_slot;
            int use_alpha = (m->submesh_alpha_mask16 & (1u << si)) ? 1 : 0;
            int dbl = (m->submesh_double_sided_mask & (1u << si)) ? 1 : 0;
            if (dbl) sceGuDisable(GU_CULL_FACE);
            else     sceGuEnable(GU_CULL_FACE);
            bind_tex_slot_ex(slot, use_alpha);
            sceGumDrawArray(GU_TRIANGLES, vtype, (int)sm->idx_count, m->indices + sm->first_idx, vptr);
        }
    } else {
        int slot = gfx_resolve_char_submesh_tex(s, actor, is_courier, m, 0);
        if (slot < 0) slot = is_robo ? s->metal_tex_slot : s->char_tex_slot;
        bind_tex_slot_ex(slot, m->has_alpha ? 1 : 0);
        sceGumDrawArray(GU_TRIANGLES, vtype, (int)m->hdr.index_count, m->indices, vptr);
    }
    if (use_spec) {
        sceGuLightColor(0, GU_SPECULAR, 0x00000000u);
    }
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);

    /* Attach Courier 6's RobCo Pip-Boy 3000 cuff directly onto the exact VFPU-transformed left wrist bone! */
    float cw_c = cosf(-yaw), cw_s = sinf(-yaw);
    if (is_courier && pose->death_tilt < 0.3f) {
        float lx = (l_wrist_local.x - cx) * norm_xz;
        float ly = (l_wrist_local.y - pivot_y) * norm_y;
        float lz = (l_wrist_local.z - cz) * norm_xz;
        Vec3 wp = { pos.x + lx * cw_c + lz * cw_s, py + ly - 0.036f, pos.z - lx * cw_s + lz * cw_c };
        float crx = cosf(yaw), crz = sinf(yaw);
        draw_box_local(wp, (Vec3){ 0.068f, 0.072f, 0.080f }, pose->l_arm_pitch * 0.5f, -yaw, 0xFF424A48u);
        draw_box_local((Vec3){ wp.x - crx * 0.036f, wp.y + 0.016f, wp.z - crz * 0.036f },
                       (Vec3){ 0.016f, 0.038f, 0.044f }, pose->l_arm_pitch * 0.5f, -yaw, 0xFF42B6FFu);
    }

    if (!is_robo && !is_crea) {
        uint32_t skin = 0xFF9AC2E4u;
        if (tint_abgr == 0xFF5555FFu) skin = 0xFF6060FFu;
        else if (tint_abgr == 0xFF707070u) skin = 0xFF707070u;
        draw_character_head(s, actor, pos, yaw, py + target_body_h - 0.048f, pose, actor_name, skin);
    }
    if (has_gun) {
        float rwx = (r_wrist_local.x - cx) * norm_xz;
        float rwy = (r_wrist_local.y - pivot_y) * norm_y;
        float rwz = (r_wrist_local.z - cz) * norm_xz;
        Vec3 rw_world = { pos.x + rwx * cw_c + rwz * cw_s, py + rwy, pos.z - rwx * cw_s + rwz * cw_c };
        const char *wname = is_courier ? s->weapon.name :
                            ((actor_name && strstr(actor_name, "BOONE")) ? "SNIPER RIFLE" : "9MM PISTOL");
        draw_weapon_in_hand(s, pos, yaw, py, pose, wname, &rw_world, actor ? actor->weap_model_idx : -1);
    }
}

static void draw_posed_character(const EngineState *s, Vec3 pos, float yaw, const ActorPose *pose,
                                 uint32_t torso_c, uint32_t leg_c, uint32_t skin_c,
                                 int has_gun, const char *actor_name) {
    float max_d = s->in_interior ? 28.0f : EXT_CULL_DIST;
    if (!sphere_in_frustum(s, pos, 2.0f, max_d)) return;
    if (actor_is_robot(actor_name)) {
        draw_securitron_rig(pos, yaw, pose, actor_name, 0xFFFFFFFFu);
        return;
    }
    float gyaw = -yaw;
    float rx = cosf(yaw), rz = sinf(yaw);
    float py = pos.y + pose->pelvis_y;
    float death_rx = pose->death_tilt;

    draw_box_local((Vec3){ pos.x - rx * 0.13f, py + 0.0f, pos.z - rz * 0.13f },
                   (Vec3){ 0.17f, 0.72f, 0.19f }, pose->l_leg_pitch + death_rx, gyaw, leg_c);
    draw_box_local((Vec3){ pos.x + rx * 0.13f, py + 0.0f, pos.z + rz * 0.13f },
                   (Vec3){ 0.17f, 0.72f, 0.19f }, pose->r_leg_pitch + death_rx, gyaw, leg_c);
    draw_box_local((Vec3){ pos.x, py + 0.70f, pos.z },
                   (Vec3){ 0.42f, 0.10f, 0.26f }, pose->torso_pitch + death_rx, gyaw, 0xFF283038u);
    draw_box_local((Vec3){ pos.x, py + 0.78f, pos.z },
                   (Vec3){ 0.44f, 0.62f, 0.25f }, pose->torso_pitch + death_rx, gyaw, torso_c);
    draw_box_local((Vec3){ pos.x - rx * 0.30f, py + 0.80f, pos.z - rz * 0.30f },
                   (Vec3){ 0.14f, 0.54f, 0.15f }, pose->l_arm_pitch + death_rx, gyaw, torso_c);
    draw_box_local((Vec3){ pos.x + rx * 0.30f, py + 0.86f, pos.z + rz * 0.30f },
                   (Vec3){ 0.14f, 0.50f, 0.15f }, (has_gun ? -0.65f : pose->r_arm_pitch) + death_rx, gyaw, torso_c);

    draw_character_head(s, NULL, pos, yaw, py + 1.40f, pose, actor_name, skin_c);
    if (has_gun) {
        const char *wname = (actor_name && strcmp(actor_name, "COURIER") == 0) ? s->weapon.name : "9MM PISTOL";
        draw_weapon_in_hand(s, pos, yaw, py, pose, wname, NULL, -1);
    }
}

/*
 * High-detail 3rd-person Courier 6 Armor Rig showcasing ALL 8 iconic FNV armor designs
 * + RobCo Pip-Boy 3000 wrist unit (with glowing amber CRT!) + Headgear + Weapon silhouette.
 */
static void draw_courier_armor_rig(const EngineState *s) {
    const FnvArmorDef *arm = fnv_get_armor(s->player_stats.equipped_armor);
    Vec3 pos = s->player_pos;
    float yaw = s->player_yaw;
    const ActorPose *pose = &s->player_pose;
    float gyaw = -yaw;
    float rx = cosf(yaw), rz = sinf(yaw);
    float fx = sinf(yaw), fz = -cosf(yaw);
    float py = pos.y + pose->pelvis_y;
    float drx = pose->death_tilt;
    int aid = arm->id;
    int is_power = (aid == 7); /* T-45d Power Armor */
    int is_ranger = (aid == 6); /* NCR Ranger Combat Armor (duster coat!) */
    int is_heavy = (aid == 4 || aid == 5 || is_power);
    float bulk = is_power ? 1.24f : (is_heavy ? 1.09f : 1.0f);

    /* Combat Boots + Armored Shins + Legs */
    draw_box_local((Vec3){ pos.x - rx * 0.13f * bulk, py + 0.0f, pos.z - rz * 0.13f * bulk },
                   (Vec3){ 0.18f * bulk, 0.24f, 0.23f * bulk }, pose->l_leg_pitch + drx, gyaw, 0xFF222428u);
    draw_box_local((Vec3){ pos.x + rx * 0.13f * bulk, py + 0.0f, pos.z + rz * 0.13f * bulk },
                   (Vec3){ 0.18f * bulk, 0.24f, 0.23f * bulk }, pose->r_leg_pitch + drx, gyaw, 0xFF222428u);
    draw_box_local((Vec3){ pos.x - rx * 0.13f * bulk, py + 0.22f, pos.z - rz * 0.13f * bulk },
                   (Vec3){ 0.17f * bulk, 0.54f, 0.19f * bulk }, pose->l_leg_pitch + drx, gyaw, arm->leg_abgr);
    draw_box_local((Vec3){ pos.x + rx * 0.13f * bulk, py + 0.22f, pos.z + rz * 0.13f * bulk },
                   (Vec3){ 0.17f * bulk, 0.54f, 0.19f * bulk }, pose->r_leg_pitch + drx, gyaw, arm->leg_abgr);

    /* Utility Belt + Brass Buckle */
    draw_box_local((Vec3){ pos.x, py + 0.72f, pos.z },
                   (Vec3){ 0.44f * bulk, 0.10f, 0.27f * bulk }, pose->torso_pitch + drx, gyaw, 0xFF222830u);

    /* Main Armored Torso Cuirass */
    draw_box_local((Vec3){ pos.x, py + 0.80f, pos.z },
                   (Vec3){ 0.45f * bulk, 0.62f, 0.26f * bulk }, pose->torso_pitch + drx, gyaw, arm->torso_abgr);

    /* Armor-Specific Authentic Fallout: New Vegas Silhouette Details! */
    if (aid == 0) {
        /* Vault 21 Jumpsuit: iconic Vault-Tec yellow collar, shoulder piping & back stripe */
        draw_box_local((Vec3){ pos.x, py + 1.35f, pos.z }, (Vec3){ 0.36f, 0.08f, 0.27f }, pose->torso_pitch, gyaw, 0xFF3CC2F2u);
        draw_box_local((Vec3){ pos.x - fx * 0.135f, py + 0.90f, pos.z - fz * 0.135f },
                       (Vec3){ 0.14f, 0.34f, 0.03f }, pose->torso_pitch, gyaw, 0xFF3CC2F2u);
    } else if (aid == 1) {
        /* Leather Armor: asymmetrical right heavy leather pauldron + diagonal ammo bandolier */
        draw_box_local((Vec3){ pos.x + rx * 0.31f, py + 1.24f, pos.z + rz * 0.31f },
                       (Vec3){ 0.22f, 0.22f, 0.24f }, 0.0f, gyaw, 0xFF2A3E58u);
        draw_box_local((Vec3){ pos.x - fx * 0.14f, py + 0.88f, pos.z - fz * 0.14f },
                       (Vec3){ 0.36f, 0.12f, 0.04f }, 0.0f, gyaw, 0xFF38506Cu);
    } else if (aid == 3 || aid == 5) {
        /* NCR Trooper / Combat Armor Mk II: raised front/back ballistic chestplate & shoulder guards */
        uint32_t plate_c = (aid == 5) ? 0xFF324634u : 0xFF425462u;
        draw_box_local((Vec3){ pos.x, py + 0.92f, pos.z }, (Vec3){ 0.49f * bulk, 0.42f, 0.31f * bulk }, pose->torso_pitch, gyaw, plate_c);
        draw_box_local((Vec3){ pos.x - rx * 0.32f, py + 1.24f, pos.z - rz * 0.32f }, (Vec3){ 0.18f, 0.18f, 0.22f }, 0.0f, gyaw, plate_c);
        draw_box_local((Vec3){ pos.x + rx * 0.32f, py + 1.24f, pos.z + rz * 0.32f }, (Vec3){ 0.18f, 0.18f, 0.22f }, 0.0f, gyaw, plate_c);
    } else if (aid == 4) {
        /* Metal Armor: riveted steel breastplate & flared iron shoulder pauldrons */
        draw_box_local((Vec3){ pos.x, py + 0.90f, pos.z }, (Vec3){ 0.50f, 0.46f, 0.32f }, pose->torso_pitch, gyaw, 0xFF88929Au);
        draw_box_local((Vec3){ pos.x - rx * 0.35f, py + 1.24f, pos.z - rz * 0.35f }, (Vec3){ 0.24f, 0.20f, 0.26f }, 0.0f, gyaw, 0xFF727C84u);
        draw_box_local((Vec3){ pos.x + rx * 0.35f, py + 1.24f, pos.z + rz * 0.35f }, (Vec3){ 0.24f, 0.20f, 0.26f }, 0.0f, gyaw, 0xFF727C84u);
    } else if (is_ranger) {
        /* NCR Ranger Combat Armor: iconic sweeping Mojave duster coat tails + LAPD riot vest + canteen! */
        draw_box_local((Vec3){ pos.x - fx * 0.12f, py + 0.26f, pos.z - fz * 0.12f },
                       (Vec3){ 0.52f, 0.62f, 0.12f }, pose->l_leg_pitch * 0.22f, gyaw, 0xFF283E58u);
        draw_box_local((Vec3){ pos.x - rx * 0.24f, py + 0.34f, pos.z - rz * 0.24f },
                       (Vec3){ 0.10f, 0.52f, 0.28f }, pose->l_leg_pitch * 0.20f, gyaw, 0xFF283E58u);
        draw_box_local((Vec3){ pos.x + rx * 0.24f, py + 0.34f, pos.z + rz * 0.24f },
                       (Vec3){ 0.10f, 0.52f, 0.28f }, pose->r_leg_pitch * 0.20f, gyaw, 0xFF283E58u);
        draw_box_local((Vec3){ pos.x, py + 0.94f, pos.z }, (Vec3){ 0.48f, 0.44f, 0.30f }, pose->torso_pitch, gyaw, 0xFF262A30u);
    } else if (is_power) {
        /* T-45d Power Armor: massive steel shoulder pauldrons + rear TX-28 fusion power pack! */
        draw_box_local((Vec3){ pos.x - rx * 0.40f, py + 1.22f, pos.z - rz * 0.40f }, (Vec3){ 0.28f, 0.28f, 0.34f }, 0.0f, gyaw, 0xFF6E767Eu);
        draw_box_local((Vec3){ pos.x + rx * 0.40f, py + 1.22f, pos.z + rz * 0.40f }, (Vec3){ 0.28f, 0.28f, 0.34f }, 0.0f, gyaw, 0xFF6E767Eu);
        draw_box_local((Vec3){ pos.x - fx * 0.22f, py + 0.92f, pos.z - fz * 0.22f }, (Vec3){ 0.38f, 0.48f, 0.22f }, pose->torso_pitch, gyaw, 0xFF565E66u);
        draw_box_local((Vec3){ pos.x - fx * 0.34f, py + 1.10f, pos.z - fz * 0.34f }, (Vec3){ 0.12f, 0.12f, 0.06f }, pose->torso_pitch, gyaw, 0xFF55C6FFu);
    } else if (aid == 8) {
        /* Dead Money Assassin Suit: stealth tactical harness + crimson Sierra Madre accent trim */
        draw_box_local((Vec3){ pos.x, py + 0.96f, pos.z }, (Vec3){ 0.48f, 0.36f, 0.29f }, pose->torso_pitch, gyaw, 0xFF1A1C22u);
        draw_box_local((Vec3){ pos.x, py + 1.32f, pos.z }, (Vec3){ 0.38f, 0.06f, 0.28f }, pose->torso_pitch, gyaw, 0xFF3434B8u);
    } else if (aid == 9) {
        /* Joshua Graham's Armor: dark SLCPD SWAT ballistic vest over crisp white rolled dress shirt! */
        draw_box_local((Vec3){ pos.x, py + 0.88f, pos.z }, (Vec3){ 0.49f, 0.46f, 0.30f }, pose->torso_pitch, gyaw, 0xFF302620u);
        draw_box_local((Vec3){ pos.x, py + 1.34f, pos.z }, (Vec3){ 0.34f, 0.08f, 0.27f }, pose->torso_pitch, gyaw, 0xFFEAE6DCu);
    } else if (aid == 10) {
        /* Old World Blues Stealth Suit Mk II: Big MT midnight-cobalt stealth weave + glowing blue spine core! */
        draw_box_local((Vec3){ pos.x, py + 0.94f, pos.z }, (Vec3){ 0.48f, 0.44f, 0.30f }, pose->torso_pitch, gyaw, 0xFF3A2C22u);
        draw_box_local((Vec3){ pos.x - fx * 0.16f, py + 0.98f, pos.z - fz * 0.16f }, (Vec3){ 0.10f, 0.34f, 0.04f }, pose->torso_pitch, gyaw, 0xFFF2B844u);
    } else if (aid == 11) {
        /* Lonesome Road Ulysses' Duster: sweeping sleeveless charcoal coat + Old World Flag back emblem! */
        draw_box_local((Vec3){ pos.x - fx * 0.12f, py + 0.26f, pos.z - fz * 0.12f }, (Vec3){ 0.54f, 0.62f, 0.12f }, pose->l_leg_pitch * 0.22f, gyaw, 0xFF242830u);
        draw_box_local((Vec3){ pos.x - fx * 0.15f, py + 0.96f, pos.z - fz * 0.15f }, (Vec3){ 0.24f, 0.26f, 0.03f }, pose->torso_pitch, gyaw, 0xFF88542Cu);
        draw_box_local((Vec3){ pos.x - fx * 0.16f, py + 1.02f, pos.z - fz * 0.16f }, (Vec3){ 0.16f, 0.14f, 0.02f }, pose->torso_pitch, gyaw, 0xFF42B6FFu);
    }

    /* Arms */
    draw_box_local((Vec3){ pos.x - rx * 0.31f * bulk, py + 0.80f, pos.z - rz * 0.31f * bulk },
                   (Vec3){ 0.14f * bulk, 0.54f, 0.15f * bulk }, pose->l_arm_pitch + drx, gyaw, arm->torso_abgr);
    draw_box_local((Vec3){ pos.x + rx * 0.31f * bulk, py + 0.86f, pos.z + rz * 0.31f * bulk },
                   (Vec3){ 0.14f * bulk, 0.50f, 0.15f * bulk }, -0.65f + drx, gyaw, arm->torso_abgr);

    /* Iconic RobCo Pip-Boy 3000 Bracer with Glowing Mojave Amber CRT on Left Forearm! */
    draw_box_local((Vec3){ pos.x - rx * 0.33f * bulk, py + 0.88f, pos.z - rz * 0.33f * bulk },
                   (Vec3){ 0.17f, 0.16f, 0.18f }, pose->l_arm_pitch + drx, gyaw, 0xFF424A48u);
    draw_box_local((Vec3){ pos.x - rx * 0.42f * bulk, py + 0.92f, pos.z - rz * 0.42f * bulk },
                   (Vec3){ 0.03f, 0.08f, 0.09f }, pose->l_arm_pitch + drx, gyaw, 0xFF42B6FFu);

    /* Head + Equipped Headgear (or T-45d Power Armor Helmet!) */
    if (is_power) {
        float hy = py + 1.42f + pose->head_bob;
        draw_box_local((Vec3){ pos.x, hy, pos.z }, (Vec3){ 0.26f, 0.28f, 0.26f }, 0.0f, gyaw, 0xFF687078u);
        draw_box_local((Vec3){ pos.x + fx * 0.14f, hy + 0.14f, pos.z + fz * 0.14f }, (Vec3){ 0.18f, 0.06f, 0.04f }, 0.0f, gyaw, 0xFF202428u);
        draw_box_local((Vec3){ pos.x + fx * 0.14f, hy + 0.24f, pos.z + fz * 0.14f }, (Vec3){ 0.07f, 0.07f, 0.06f }, 0.0f, gyaw, 0xFF88E8FFu);
    } else {
        draw_character_head(s, NULL, pos, yaw, py + 1.40f, pose, "COURIER", 0xFF9AC2E4u);
    }
    draw_weapon_in_hand(s, pos, yaw, py, pose, s->weapon.name, NULL, -1);
}

/* ============================================================================
 * 2. MOJAVE SKY DOME, ATMOSPHERIC DUST HAZE & SUBDIVIDED TEXTURED INTERIORS
 * ============================================================================ */

static uint32_t get_exterior_fog_color(const EngineState *s) {
    if (s->vats.active) return 0xFF3E6340u;
    if (s->weather == WEATHER_SIERRA_CLOUD || s->current_zone == ZONE_SIERRA_MADRE) return 0xFF322266u;
    if (s->weather == WEATHER_ZION_RAIN)  return 0xFF8C8272u;
    if (s->weather == WEATHER_DUST_STORM) return 0xFF5684B8u;
    if (s->current_zone == ZONE_BIG_MT)   return 0xFF562C1Eu;
    if (s->current_zone == ZONE_DIVIDE)   return 0xFF424A56u;
    MojaveDayLight dl;
    eval_mojave_daylight(s, &dl);
    if (s->current_zone == ZONE_STRIP) return mul_color(dl.horiz, 0.58f);
    if (s->current_zone == ZONE_ZION)  return lerp_abgr(dl.horiz, 0xFFC8A078u, 0.45f);
    return dl.horiz;
}

/* v0.16.0 Animated 3D Mojave Dust Storm, Honest Hearts Zion Rain & Sierra Madre Toxic Cloud! */
static void draw_weather_particles(const EngineState *s) {
    if (s->in_interior || s->weather == WEATHER_CLEAR || s->weather_intensity <= 0.05f) return;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    const int n = 48;
    ColorVert *lv = (ColorVert *)sceGuGetMemory((size_t)(n * 2) * sizeof(ColorVert));
    float t = s->time_sec;
    uint32_t col = (s->weather == WEATHER_ZION_RAIN) ? 0xCCD8D0C4u :
                   ((s->weather == WEATHER_SIERRA_CLOUD) ? 0xBB4438B8u : 0xBB6EA4D4u);

    for (int i = 0; i < n; i++) {
        uint32_t h = hash2i(i * 17 + 3, i * 31 + 7);
        float ox = ((float)(h & 255u) / 255.0f - 0.5f) * 24.0f;
        float oz = ((float)((h >> 8) & 255u) / 255.0f - 0.5f) * 24.0f;
        float phase = (float)((h >> 16) & 255u) / 255.0f;

        if (s->weather == WEATHER_ZION_RAIN) {
            float y = 11.5f - fmodf(t * 14.0f + phase * 12.0f, 12.0f);
            float x = s->player_pos.x + ox;
            float z = s->player_pos.z + oz;
            lv[i * 2 + 0] = (ColorVert){ col, x,        s->player_pos.y + y,        z };
            lv[i * 2 + 1] = (ColorVert){ col, x + 0.14f, s->player_pos.y + y - 0.85f, z + 0.08f };
        } else if (s->weather == WEATHER_DUST_STORM) {
            float wx = fmodf(t * 9.5f + phase * 24.0f, 24.0f) - 12.0f;
            float y = 0.4f + (float)((h >> 24) & 63u) * 0.12f;
            float x = s->player_pos.x + wx;
            float z = s->player_pos.z + oz;
            lv[i * 2 + 0] = (ColorVert){ col, x,        s->player_pos.y + y, z };
            lv[i * 2 + 1] = (ColorVert){ col, x + 1.1f, s->player_pos.y + y + 0.06f, z + 0.25f };
        } else {
            /* Sierra Madre drifting crimson toxic cloud wisps */
            float wx = fmodf(t * 2.2f + phase * 20.0f, 20.0f) - 10.0f;
            float y = 0.5f + 2.2f * fabsf(sinf(t * 0.7f + phase * 6.28f));
            float x = s->player_pos.x + wx;
            float z = s->player_pos.z + oz;
            lv[i * 2 + 0] = (ColorVert){ col, x,        s->player_pos.y + y, z };
            lv[i * 2 + 1] = (ColorVert){ col, x + 0.65f, s->player_pos.y + y + 0.12f, z - 0.18f };
        }
    }
    sceGumDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, n * 2, 0, lv);
}

static void draw_mojave_sky(const EngineState *s) {
    if (s->in_interior) return;
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);

    MojaveDayLight dl;
    eval_mojave_daylight(s, &dl);
    uint32_t horiz  = get_exterior_fog_color(s);
    uint32_t mid    = dl.mid;
    uint32_t zenith = dl.zenith;
    uint32_t mesa_c = dl.mesa;

    if (s->current_zone == ZONE_STRIP) {
        zenith = mul_color(dl.zenith, 0.55f); mid = mul_color(dl.mid, 0.62f); mesa_c = mul_color(horiz, 0.72f);
    } else if (s->current_zone == ZONE_SIERRA_MADRE) {
        zenith = 0xFF1A1448u; mid = 0xFF281E5Cu; mesa_c = 0xFF281C4Eu;
    } else if (s->current_zone == ZONE_BIG_MT) {
        /* Authentic Big MT Starlit Cobalt-Indigo Dome Sky + Glowing Saturnite Rim! */
        zenith = 0xFF441810u; mid = 0xFF662E1Cu; mesa_c = 0xFF704224u;
    } else if (s->current_zone == ZONE_DIVIDE) {
        /* Apocalyptic Bruised Crimson-Charcoal Lonesome Road Ash Sky! */
        zenith = 0xFF201C2Eu; mid = 0xFF342E48u; mesa_c = 0xFF2A2A3Au;
    }
    if (s->vats.active) {
        zenith = 0xFF244026u; mid = 0xFF345636u; mesa_c = 0xFF2C482Eu;
    }

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 follow = { s->player_pos.x, 0.0f, s->player_pos.z };
    sceGumTranslate(&follow);

    const int segs = 40;
    const float R = 160.0f;
    ColorVert *v = (ColorVert *)sceGuGetMemory((size_t)segs * 30 * sizeof(ColorVert));
    int idx = 0;
    uint32_t far_mtn = mul_color(horiz, 0.87f);
    uint32_t mid_mtn = mul_color(horiz, 0.78f);
    for (int i = 0; i < segs; i++) {
        float a0 = ((float)i / (float)segs) * 6.2831853f;
        float a1 = ((float)(i + 1) / (float)segs) * 6.2831853f;
        float x0 = cosf(a0) * R, z0 = sinf(a0) * R;
        float x1 = cosf(a1) * R, z1 = sinf(a1) * R;
        /* Lower horizon Mojave haze band */
        v[idx++] = (ColorVert){ horiz, x0, -14.0f, z0 };
        v[idx++] = (ColorVert){ horiz, x1, -14.0f, z1 };
        v[idx++] = (ColorVert){ mid,   x1,  30.0f, z1 };
        v[idx++] = (ColorVert){ horiz, x0, -14.0f, z0 };
        v[idx++] = (ColorVert){ mid,   x1,  30.0f, z1 };
        v[idx++] = (ColorVert){ mid,   x0,  30.0f, z0 };
        /* Upper desert sky dome */
        v[idx++] = (ColorVert){ mid,    x0, 30.0f, z0 };
        v[idx++] = (ColorVert){ mid,    x1, 30.0f, z1 };
        v[idx++] = (ColorVert){ zenith, x1 * 0.30f, 88.0f, z1 * 0.30f };
        v[idx++] = (ColorVert){ mid,    x0, 30.0f, z0 };
        v[idx++] = (ColorVert){ zenith, x1 * 0.30f, 88.0f, z1 * 0.30f };
        v[idx++] = (ColorVert){ zenith, x0 * 0.30f, 88.0f, z0 * 0.30f };
        /* Layer 1: High jagged Spring Mountains / Charleston Peak range */
        float fh0 = 15.5f + 7.2f * fabsf(sinf(a0 * 2.0f + 0.8f)) + 4.4f * cosf(a0 * 5.0f) + 2.4f * sinf(a0 * 11.0f);
        float fh1 = 15.5f + 7.2f * fabsf(sinf(a1 * 2.0f + 0.8f)) + 4.4f * cosf(a1 * 5.0f) + 2.4f * sinf(a1 * 11.0f);
        v[idx++] = (ColorVert){ horiz,   x0 * 0.96f, -6.0f, z0 * 0.96f };
        v[idx++] = (ColorVert){ horiz,   x1 * 0.96f, -6.0f, z1 * 0.96f };
        v[idx++] = (ColorVert){ far_mtn, x1 * 0.96f, fh1,   z1 * 0.96f };
        v[idx++] = (ColorVert){ horiz,   x0 * 0.96f, -6.0f, z0 * 0.96f };
        v[idx++] = (ColorVert){ far_mtn, x1 * 0.96f, fh1,   z1 * 0.96f };
        v[idx++] = (ColorVert){ far_mtn, x0 * 0.96f, fh0,   z0 * 0.96f };
        /* Layer 2: Mid Mojave Red Rock / Black Mountain jagged crags */
        float bh0 = 9.8f + 5.2f * sinf(a0 * 3.0f + 1.9f) + 3.0f * fabsf(cosf(a0 * 7.0f)) + 1.8f * sinf(a0 * 13.0f);
        float bh1 = 9.8f + 5.2f * sinf(a1 * 3.0f + 1.9f) + 3.0f * fabsf(cosf(a1 * 7.0f)) + 1.8f * sinf(a1 * 13.0f);
        v[idx++] = (ColorVert){ horiz,   x0 * 0.94f, -6.0f, z0 * 0.94f };
        v[idx++] = (ColorVert){ horiz,   x1 * 0.94f, -6.0f, z1 * 0.94f };
        v[idx++] = (ColorVert){ mid_mtn, x1 * 0.94f, bh1,   z1 * 0.94f };
        v[idx++] = (ColorVert){ horiz,   x0 * 0.94f, -6.0f, z0 * 0.94f };
        v[idx++] = (ColorVert){ mid_mtn, x1 * 0.94f, bh1,   z1 * 0.94f };
        v[idx++] = (ColorVert){ mid_mtn, x0 * 0.94f, bh0,   z0 * 0.94f };
        /* Layer 3: Nearer Mojave terracotta mesa & canyon rim silhouettes */
        float mh0 = 5.2f + 3.6f * sinf(a0 * 4.0f + 0.4f) + 2.1f * cosf(a0 * 9.0f);
        float mh1 = 5.2f + 3.6f * sinf(a1 * 4.0f + 0.4f) + 2.1f * cosf(a1 * 9.0f);
        v[idx++] = (ColorVert){ horiz,  x0 * 0.91f, -6.0f, z0 * 0.91f };
        v[idx++] = (ColorVert){ horiz,  x1 * 0.91f, -6.0f, z1 * 0.91f };
        v[idx++] = (ColorVert){ mesa_c, x1 * 0.91f, mh1,   z1 * 0.91f };
        v[idx++] = (ColorVert){ horiz,  x0 * 0.91f, -6.0f, z0 * 0.91f };
        v[idx++] = (ColorVert){ mesa_c, x1 * 0.91f, mh1,   z1 * 0.91f };
        v[idx++] = (ColorVert){ mesa_c, x0 * 0.91f, mh0,   z0 * 0.91f };
    }
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, idx, 0, v);

    /* Dynamic 24-Hour Solar Arc (East Dawn -> High Noon -> West Sunset) + Moon & Twinkling Desert Stars! */
    if (s->current_zone != ZONE_SIERRA_MADRE) {
        float h = s->game_hour;
        if (h >= 5.2f && h <= 19.4f) {
            float sun_t = (h - 5.2f) / (19.4f - 5.2f);
            float ang = sun_t * 3.1415926f; /* 0 = East (+X), PI/2 = Overhead, PI = West (-X) */
            float sx = s->player_pos.x + cosf(ang) * 105.0f;
            float sy = 8.0f + sinf(ang) * 76.0f;
            float sz = s->player_pos.z + 42.0f;
            uint32_t halo_c = (h < 7.2f || h > 17.2f) ? 0xFF70B0FFu : 0xFFB8ECFFu;
            draw_box_local((Vec3){ sx, sy, sz }, (Vec3){ 12.0f, 12.0f, 12.0f }, 0.0f, 0.4f, halo_c);
            draw_box_local((Vec3){ sx, sy + 1.0f, sz - 1.0f }, (Vec3){ 7.2f, 7.2f, 7.2f }, 0.0f, 0.8f, 0xFFEAFAFFu);
        }
        if (dl.star_alpha > 0.15f || s->current_zone == ZONE_BIG_MT) {
            float sa_eff = (s->current_zone == ZONE_BIG_MT) ? 0.95f : dl.star_alpha;
            /* Mojave Moon rising at dusk & crossing the starry night sky */
            float nh = (h >= 19.0f) ? (h - 19.0f) : (h + 5.0f);
            float m_ang = (nh / 11.0f) * 3.1415926f;
            float mx = s->player_pos.x + cosf(m_ang) * 105.0f;
            float my = 14.0f + sinf(m_ang) * 66.0f;
            float mz = s->player_pos.z - 52.0f;
            uint32_t moon_c = mul_color(0xFFEAECE8u, 0.55f + 0.45f * sa_eff);
            draw_box_local((Vec3){ mx, my, mz }, (Vec3){ 7.5f, 7.5f, 7.5f }, 0.0f, 0.25f, moon_c);
            /* 24 crisp desert / Big MT crater stars twinkling across upper sky dome */
            for (int st = 0; st < 24; st++) {
                float sa = (float)st * 0.2618f + 0.17f;
                float el = 34.0f + (float)((st * 19) % 44);
                float sr = 128.0f - el * 0.45f;
                float tw = 0.65f + 0.35f * sinf(s->time_sec * 2.4f + (float)st * 1.7f);
                uint32_t sc_col = mul_color((s->current_zone == ZONE_BIG_MT) ? 0xFFF8E8C8u : 0xFFE8EEF8u, sa_eff * tw);
                draw_box_local((Vec3){ s->player_pos.x + cosf(sa) * sr, el, s->player_pos.z + sinf(sa) * sr },
                               (Vec3){ 1.15f, 1.15f, 1.15f }, 0.0f, sa, sc_col);
            }
        }
    }

    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_FOG);
}

/* Helper: emit a subdivided textured flat quad (max ~2.0m per sub-quad -> ZERO PSP guard-band tearing!) */
static void emit_subdiv_wall_z(TexVert *v, int *vi, float x0, float x1, float y0, float y1,
                               float z, int nx, int ny, uint32_t col, float uv_scale) {
    float dx = (x1 - x0) / (float)nx, dy = (y1 - y0) / (float)ny;
    for (int iy = 0; iy < ny; iy++) {
        for (int ix = 0; ix < nx; ix++) {
            float ax = x0 + ix * dx, bx = ax + dx;
            float ay = y0 + iy * dy, by = ay + dy;
            float u0 = (ax - x0) * uv_scale, u1 = (bx - x0) * uv_scale;
            float v0 = (ay - y0) * uv_scale, v1 = (by - y0) * uv_scale;
            v[(*vi)++] = (TexVert){ u0, v1, col, ax, ay, z };
            v[(*vi)++] = (TexVert){ u1, v1, col, bx, ay, z };
            v[(*vi)++] = (TexVert){ u1, v0, col, bx, by, z };
            v[(*vi)++] = (TexVert){ u0, v1, col, ax, ay, z };
            v[(*vi)++] = (TexVert){ u1, v0, col, bx, by, z };
            v[(*vi)++] = (TexVert){ u0, v0, col, ax, by, z };
        }
    }
}

static void emit_subdiv_wall_x(TexVert *v, int *vi, float x, float y0, float y1, float z0, float z1,
                               int nz, int ny, uint32_t col, float uv_scale) {
    float dz = (z1 - z0) / (float)nz, dy = (y1 - y0) / (float)ny;
    for (int iy = 0; iy < ny; iy++) {
        for (int iz = 0; iz < nz; iz++) {
            float az = z0 + iz * dz, bz = az + dz;
            float ay = y0 + iy * dy, by = ay + dy;
            float u0 = (az - z0) * uv_scale, u1 = (bz - z0) * uv_scale;
            float v0 = (ay - y0) * uv_scale, v1 = (by - y0) * uv_scale;
            v[(*vi)++] = (TexVert){ u0, v1, col, x, ay, az };
            v[(*vi)++] = (TexVert){ u1, v1, col, x, ay, bz };
            v[(*vi)++] = (TexVert){ u1, v0, col, x, by, bz };
            v[(*vi)++] = (TexVert){ u0, v1, col, x, ay, az };
            v[(*vi)++] = (TexVert){ u1, v0, col, x, by, bz };
            v[(*vi)++] = (TexVert){ u0, v0, col, x, by, az };
        }
    }
}

static void emit_subdiv_horiz(TexVert *v, int *vi, float x0, float x1, float z0, float z1,
                              float y, int nx, int nz, uint32_t col, float uv_scale) {
    float dx = (x1 - x0) / (float)nx, dz = (z1 - z0) / (float)nz;
    for (int iz = 0; iz < nz; iz++) {
        for (int ix = 0; ix < nx; ix++) {
            float ax = x0 + ix * dx, bx = ax + dx;
            float az = z0 + iz * dz, bz = az + dz;
            float u0 = (ax - x0) * uv_scale, u1 = (bx - x0) * uv_scale;
            float v0 = (az - z0) * uv_scale, v1 = (bz - z0) * uv_scale;
            v[(*vi)++] = (TexVert){ u0, v0, col, ax, y, az };
            v[(*vi)++] = (TexVert){ u0, v1, col, ax, y, bz };
            v[(*vi)++] = (TexVert){ u1, v1, col, bx, y, bz };
            v[(*vi)++] = (TexVert){ u0, v0, col, ax, y, az };
            v[(*vi)++] = (TexVert){ u1, v1, col, bx, y, bz };
            v[(*vi)++] = (TexVert){ u1, v0, col, bx, y, az };
        }
    }
}

/*
 * Fully Textured, Subdivided 4-Walled Enclosed Interior Rooms:
 *  - Every wall, floorboard, wainscot, and ceiling tile <= 2.0m -> ZERO guard-band dropouts!
 *  - Batched by material (floor, upper plaster walls, lower wood wainscot, ceiling) -> fast!
 */
static void draw_interior_room_shell(const EngineState *s) {
    float ox = s->retail_interior_missing_arch ? s->interior_shell_origin.x : 0.0f;
    float oy = s->retail_interior_missing_arch ? s->interior_shell_origin.y : 0.0f;
    float oz = s->retail_interior_missing_arch ? s->interior_shell_origin.z : 0.0f;
    float x0 = ox - 8.0f, x1 = ox + 8.0f, z0 = oz - 9.5f, z1 = oz + 5.6f, H = 3.75f;
    uint32_t wall_c   = 0xFFBCD0E0u; /* Bright warm clinic plaster tint */
    uint32_t wain_c   = 0xFF98AEC2u; /* Warm wood wainscot tint */
    uint32_t ceil_c   = 0xFFA2B2BEu; /* Textured ceiling plaster */
    uint32_t floor_c  = 0xFFBCD0E2u; /* Warm hardwood floorboards */
    uint32_t beam_c   = 0xFF566E84u;
    uint32_t lamp_c   = 0xFF88DEFFu;

    if (s->current_interior == INT_SALOON) {
        wall_c = 0xFF9AB4CCu; wain_c = 0xFF7C92A8u; ceil_c = 0xFF8898A8u; floor_c = 0xFFA2B8CCu;
    } else if (s->current_interior == INT_VIKKI_VANCE) {
        wall_c = 0xFF9E84B8u; wain_c = 0xFF74628Cu; ceil_c = 0xFF7C6C94u; floor_c = 0xFF8876A8u;
    } else if (s->current_interior == INT_THE_TOPS) {
        wall_c = 0xFFC8BEAAu; wain_c = 0xFF968C78u; ceil_c = 0xFFA8A092u; floor_c = 0xFF9CB882u; lamp_c = 0xFFA0F0FFu;
    } else if (s->current_interior == INT_LUCKY_38) {
        wall_c = 0xFF8AA49Cu; wain_c = 0xFF607870u; ceil_c = 0xFF6A807Au; floor_c = 0xFF7CA496u; lamp_c = 0xFF68FFA8u;
    }

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    /* 1. Subdivided Textured Floor (8x8 = 64 2m floorboard/carpet tiles in ONE draw call!) */
    {
        int fl_slot = (s->current_interior == INT_THE_TOPS || s->current_interior == INT_VIKKI_VANCE)
                      ? s->fabric_tex_slot : s->floor_tex_slot;
        bind_tex_slot(fl_slot >= 0 ? fl_slot : s->world_tex_slot);
        TexVert *fv = (TexVert *)sceGuGetMemory(8 * 8 * 6 * sizeof(TexVert));
        int fi = 0;
        emit_subdiv_horiz(fv, &fi, x0, x1, z0, z1, oy, 8, 8, floor_c, 0.45f);
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, fi, 0, fv);
    }

    /* 2. Subdivided Textured Upper Walls + Ceiling (plaster_tex_slot, ONE draw call!) */
    {
        bind_tex_slot(s->plaster_tex_slot >= 0 ? s->plaster_tex_slot : s->world_tex_slot);
        /* 4 upper walls (8x2 each = 64 quads) + ceiling (8x8 = 64 quads) = 128 quads */
        TexVert *wv = (TexVert *)sceGuGetMemory(128 * 6 * sizeof(TexVert));
        int wi = 0;
        emit_subdiv_wall_z(wv, &wi, x0, x1, oy + 0.96f, oy + H, z0, 8, 2, wall_c, 0.42f);
        emit_subdiv_wall_z(wv, &wi, x0, x1, oy + 0.96f, oy + H, z1, 8, 2, mul_color(wall_c, 0.92f), 0.42f);
        emit_subdiv_wall_x(wv, &wi, x0, oy + 0.96f, oy + H, z0, z1, 8, 2, mul_color(wall_c, 0.90f), 0.42f);
        emit_subdiv_wall_x(wv, &wi, x1, oy + 0.96f, oy + H, z0, z1, 8, 2, mul_color(wall_c, 0.90f), 0.42f);
        emit_subdiv_horiz(wv, &wi, x0, x1, z0, z1, oy + H, 8, 8, ceil_c, 0.35f);
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, wi, 0, wv);
    }

    /* 3. Subdivided Textured Lower Wood Wainscoting around all 4 Walls (ONE draw call!) */
    {
        bind_tex_slot(s->world_tex_slot);
        TexVert *lv = (TexVert *)sceGuGetMemory(32 * 6 * sizeof(TexVert));
        int li = 0;
        emit_subdiv_wall_z(lv, &li, x0, x1, oy, oy + 0.96f, z0 + 0.02f, 8, 1, wain_c, 0.55f);
        emit_subdiv_wall_z(lv, &li, x0, x1, oy, oy + 0.96f, z1 - 0.02f, 8, 1, mul_color(wain_c, 0.92f), 0.55f);
        emit_subdiv_wall_x(lv, &li, x0 + 0.02f, oy, oy + 0.96f, z0, z1, 8, 1, mul_color(wain_c, 0.88f), 0.55f);
        emit_subdiv_wall_x(lv, &li, x1 - 0.02f, oy, oy + 0.96f, z0, z1, 8, 1, mul_color(wain_c, 0.88f), 0.55f);
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, li, 0, lv);
    }
    sceGuDisable(GU_TEXTURE_2D);

    /* 4. Baseboards, Chair-Rail Molding, Ceiling Crown Molding & Exposed Timber Rafters */
    draw_textured_box_uv((Vec3){ ox, oy + 0.94f, z0 + 0.04f }, (Vec3){ 16.0f, 0.08f, 0.06f }, 0.0f, beam_c, s->world_tex_slot, 4.0f);
    draw_textured_box_uv((Vec3){ ox, oy + 0.94f, z1 - 0.04f }, (Vec3){ 16.0f, 0.08f, 0.06f }, 0.0f, beam_c, s->world_tex_slot, 4.0f);
    draw_textured_box_uv((Vec3){ x0 + 0.04f, oy + 0.94f, oz - 1.95f }, (Vec3){ 0.06f, 0.08f, 15.1f }, 0.0f, beam_c, s->world_tex_slot, 4.0f);
    draw_textured_box_uv((Vec3){ x1 - 0.04f, oy + 0.94f, oz - 1.95f }, (Vec3){ 0.06f, 0.08f, 15.1f }, 0.0f, beam_c, s->world_tex_slot, 4.0f);

    for (int b = 0; b < 4; b++) {
        float bz = z0 + 2.2f + (float)b * 3.5f;
        for (int seg = 0; seg < 4; seg++) {
            float sx_c = x0 + 2.0f + (float)seg * 4.0f;
            draw_textured_box_uv((Vec3){ sx_c, oy + H - 0.22f, bz }, (Vec3){ 4.02f, 0.20f, 0.22f }, 0.0f, beam_c, s->world_tex_slot, 1.0f);
        }
    }
    const float lamp_z[2] = { oz - 5.2f, oz + 0.6f };
    for (int l = 0; l < 2; l++) {
        draw_box_local((Vec3){ ox, oy + H - 0.72f, lamp_z[l] }, (Vec3){ 0.06f, 0.72f, 0.06f }, 0.0f, 0.0f, 0xFF38424Cu);
        draw_textured_box_uv((Vec3){ ox, oy + H - 0.92f, lamp_z[l] }, (Vec3){ 0.68f, 0.22f, 0.68f }, 0.0f, 0xFFA4B8CCu, s->metal_tex_slot, 1.0f);
        draw_box_local((Vec3){ ox, oy + H - 1.00f, lamp_z[l] }, (Vec3){ 0.42f, 0.14f, 0.42f }, 0.0f, 0.0f, lamp_c);
    }
    if (s->retail_interior_missing_arch) return;

    /* Authentic Doc Mitchell's House Cozy Clinic Details: Interior Partition Archway & Wall Frames! */
    if (s->current_interior == INT_DOC_MITCHELL) {
        /* Left & right plaster partition stubs + timber header arch separating exam alcove (z < -3.6) from living room! */
        draw_textured_box_uv((Vec3){ -5.9f, 0.0f, -3.7f }, (Vec3){ 4.1f, H, 0.28f }, 0.0f, wall_c, s->plaster_tex_slot, 1.5f);
        draw_textured_box_uv((Vec3){  5.9f, 0.0f, -3.7f }, (Vec3){ 4.1f, H, 0.28f }, 0.0f, wall_c, s->plaster_tex_slot, 1.5f);
        draw_textured_box_uv((Vec3){ -5.9f, 0.0f, -3.7f }, (Vec3){ 4.12f, 0.96f, 0.31f }, 0.0f, wain_c, s->world_tex_slot, 1.5f);
        draw_textured_box_uv((Vec3){  5.9f, 0.0f, -3.7f }, (Vec3){ 4.12f, 0.96f, 0.31f }, 0.0f, wain_c, s->world_tex_slot, 1.5f);
        draw_textured_box_uv((Vec3){ -3.82f, 0.0f, -3.7f }, (Vec3){ 0.18f, H, 0.34f }, 0.0f, beam_c, s->world_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){  3.82f, 0.0f, -3.7f }, (Vec3){ 0.18f, H, 0.34f }, 0.0f, beam_c, s->world_tex_slot, 1.0f);
        draw_textured_box_uv((Vec3){  0.0f, 2.72f, -3.7f }, (Vec3){ 7.82f, H - 2.72f, 0.32f }, 0.0f, wall_c, s->plaster_tex_slot, 2.0f);
        draw_textured_box_uv((Vec3){  0.0f, 2.62f, -3.7f }, (Vec3){ 7.86f, 0.16f, 0.36f }, 0.0f, beam_c, s->world_tex_slot, 2.0f);

        /* Framed Mojave Landscape Art & Medical Anatomy Diploma on North & South Walls */
        draw_textured_box_uv((Vec3){ -2.1f, 1.52f, z0 + 0.06f }, (Vec3){ 1.45f, 1.05f, 0.06f }, 0.0f, 0xFF5A6E82u, s->world_tex_slot, 1.0f);
        draw_box_local((Vec3){ -2.1f, 1.62f, z0 + 0.09f }, (Vec3){ 1.22f, 0.84f, 0.03f }, 0.0f, 0.0f, 0xFF8CB4CEu);
        draw_box_local((Vec3){ -2.1f, 1.62f, z0 + 0.105f }, (Vec3){ 1.18f, 0.34f, 0.02f }, 0.0f, 0.0f, 0xFF68809Eu);
        draw_textured_box_uv((Vec3){  2.2f, 1.60f, z0 + 0.06f }, (Vec3){ 0.92f, 1.15f, 0.06f }, 0.0f, 0xFF5A6E82u, s->world_tex_slot, 1.0f);
        draw_box_local((Vec3){  2.2f, 1.70f, z0 + 0.09f }, (Vec3){ 0.74f, 0.94f, 0.03f }, 0.0f, 0.0f, 0xFFD8E4E0u);
        draw_textured_box_uv((Vec3){ -2.6f, 1.58f, z1 - 0.06f }, (Vec3){ 1.35f, 0.95f, 0.06f }, 0.0f, 0xFF5A6E82u, s->world_tex_slot, 1.0f);
        draw_box_local((Vec3){ -2.6f, 1.68f, z1 - 0.09f }, (Vec3){ 1.14f, 0.74f, 0.03f }, 0.0f, 0.0f, 0xFF8AA8C0u);
        /* Authentic Doc Mitchell Clinic Wall Clock & Snellen Eye Chart (hcnawbRdLoY t=420s!) */
        draw_box_local((Vec3){ 0.0f, 2.24f, z0 + 0.07f }, (Vec3){ 0.46f, 0.46f, 0.06f }, 0.0f, 0.0f, 0xFF424E5Au);
        draw_box_local((Vec3){ 0.0f, 2.28f, z0 + 0.105f }, (Vec3){ 0.36f, 0.36f, 0.02f }, 0.0f, 0.0f, 0xFFEAE6DCu);
        draw_box_local((Vec3){ 0.0f, 2.45f, z0 + 0.12f }, (Vec3){ 0.03f, 0.14f, 0.02f }, 0.0f, 0.0f, 0xFF181818u);
        draw_box_local((Vec3){ 0.05f, 2.45f, z0 + 0.12f }, (Vec3){ 0.11f, 0.03f, 0.02f }, 0.0f, 0.0f, 0xFF181818u);
        /* Snellen Eye Chart on East Partition Wall */
        draw_box_local((Vec3){ 5.2f, 1.55f, -3.52f }, (Vec3){ 0.66f, 0.92f, 0.04f }, 0.0f, 0.0f, 0xFFEAE8E0u);
        draw_box_local((Vec3){ 5.2f, 2.20f, -3.49f }, (Vec3){ 0.24f, 0.16f, 0.02f }, 0.0f, 0.0f, 0xFF202020u);
        draw_box_local((Vec3){ 5.2f, 1.98f, -3.49f }, (Vec3){ 0.42f, 0.07f, 0.02f }, 0.0f, 0.0f, 0xFF303030u);
        draw_box_local((Vec3){ 5.2f, 1.80f, -3.49f }, (Vec3){ 0.48f, 0.05f, 0.02f }, 0.0f, 0.0f, 0xFF404040u);
    }

    /* 5. Framed Mojave Sunlight Windows on West & East Walls (slatted blinds + sunlit floor patches!) */
    if (s->current_interior == INT_DOC_MITCHELL || s->current_interior == INT_SALOON) {
        MojaveDayLight idl;
        eval_mojave_daylight(s, &idl);
        uint32_t pane_c = (idl.star_alpha > 0.5f) ? 0xFF483A32u : 0xFF9CD8FFu;
        const float win_z[2] = { -5.5f, 0.2f };
        for (int w = 0; w < 2; w++) {
            draw_textured_box_uv((Vec3){ x0 + 0.05f, 1.35f, win_z[w] }, (Vec3){ 0.10f, 1.30f, 1.75f }, 0.0f, 0xFF708294u, s->world_tex_slot, 1.0f);
            draw_box_local((Vec3){ x0 + 0.08f, 1.47f, win_z[w] }, (Vec3){ 0.06f, 1.06f, 1.50f }, 0.0f, 0.0f, pane_c);
            draw_textured_box_uv((Vec3){ x0 + 0.10f, 1.98f, win_z[w] }, (Vec3){ 0.05f, 0.06f, 1.55f }, 0.0f, 0xFF708294u, s->world_tex_slot, 1.0f);
            draw_textured_box_uv((Vec3){ x0 + 0.10f, 1.45f, win_z[w] }, (Vec3){ 0.05f, 1.10f, 0.06f }, 0.0f, 0xFF708294u, s->world_tex_slot, 1.0f);

            draw_textured_box_uv((Vec3){ x1 - 0.05f, 1.35f, win_z[w] }, (Vec3){ 0.10f, 1.30f, 1.75f }, 0.0f, 0xFF708294u, s->world_tex_slot, 1.0f);
            draw_box_local((Vec3){ x1 - 0.08f, 1.47f, win_z[w] }, (Vec3){ 0.06f, 1.06f, 1.50f }, 0.0f, 0.0f, pane_c);
            draw_textured_box_uv((Vec3){ x1 - 0.10f, 1.98f, win_z[w] }, (Vec3){ 0.05f, 0.06f, 1.55f }, 0.0f, 0xFF708294u, s->world_tex_slot, 1.0f);
            draw_textured_box_uv((Vec3){ x1 - 0.10f, 1.45f, win_z[w] }, (Vec3){ 0.05f, 1.10f, 0.06f }, 0.0f, 0xFF708294u, s->world_tex_slot, 1.0f);
            /* Warm sunlit daylight floor patch beneath slatted windows during Mojave daytime! */
            if (idl.star_alpha < 0.4f) {
                draw_box_local((Vec3){ x0 + 1.45f, 0.008f, win_z[w] }, (Vec3){ 1.95f, 0.01f, 1.45f }, 0.0f, 0.0f, 0xFFD4E6F6u);
                draw_box_local((Vec3){ x1 - 1.45f, 0.008f, win_z[w] }, (Vec3){ 1.95f, 0.01f, 1.45f }, 0.0f, 0.0f, 0xFFD4E6F6u);
            }
        }
    }
}

/* ============================================================================
 * 3. CACHED 2.5m FINE-TESSELLATION FRUSTUM-CULLED MOJAVE DESERT TERRAIN
 *    - ZERO near-plane guard-band holes under the player's feet!
 *    - 95% less terrain CPU (recomputes only newly scrolled 2.5m edge strips!)
 *    - Smoothly vanishes into subtle Silent-Hill Mojave dust fog at 52m!
 * ============================================================================ */

static void update_terrain_cache(const EngineState *s) {
    int cx = (int)floorf(s->player_pos.x / TCACHE_STEP) - (TCACHE_TILES / 2);
    int cz = (int)floorf(s->player_pos.z / TCACHE_STEP) - (TCACHE_TILES / 2);

    if (g_tcache.valid && g_tcache.open_world == s->open_world_active &&
        g_tcache.ox_cell == cx && g_tcache.oz_cell == cz) {
        return;
    }

    int dx = cx - g_tcache.ox_cell;
    int dz = cz - g_tcache.oz_cell;
    int can_shift = (g_tcache.valid && g_tcache.open_world == s->open_world_active &&
                     abs(dx) <= 4 && abs(dz) <= 4);

    if (can_shift) {
        static float   tmp_h[TCACHE_VERTS][TCACHE_VERTS];
        static uint8_t tmp_r[TCACHE_TILES][TCACHE_TILES];
        for (int gz = 0; gz < TCACHE_VERTS; gz++) {
            int oz = gz + dz;
            for (int gx = 0; gx < TCACHE_VERTS; gx++) {
                int ox = gx + dx;
                if (ox >= 0 && ox < TCACHE_VERTS && oz >= 0 && oz < TCACHE_VERTS) {
                    tmp_h[gz][gx] = g_tcache.h[oz][ox];
                } else {
                    float wx = (float)(cx + gx) * TCACHE_STEP;
                    float wz = (float)(cz + gz) * TCACHE_STEP;
                    tmp_h[gz][gx] = world_terrain_height(s, wx, wz);
                }
            }
        }
        for (int gz = 0; gz < TCACHE_TILES; gz++) {
            int oz = gz + dz;
            for (int gx = 0; gx < TCACHE_TILES; gx++) {
                int ox = gx + dx;
                if (ox >= 0 && ox < TCACHE_TILES && oz >= 0 && oz < TCACHE_TILES) {
                    tmp_r[gz][gx] = g_tcache.road[oz][ox];
                } else {
                    float mx = ((float)(cx + gx) + 0.5f) * TCACHE_STEP;
                    float mz = ((float)(cz + gz) + 0.5f) * TCACHE_STEP;
                    tmp_r[gz][gx] = s->open_world_active ? (uint8_t)world_road_proximity(mx, mz) : 0;
                }
            }
        }
        memcpy(g_tcache.h, tmp_h, sizeof(tmp_h));
        memcpy(g_tcache.road, tmp_r, sizeof(tmp_r));
    } else {
        /* Single zero-FFI-overhead compiled Rust pass fills 44x44 height & road cache,
         * then blends live retail FalloutNV.esm LAND elevation tiles (`mojave_land.plnd`) when present! */
        fnv_rs_eval_terrain_grid(s->open_world_active ? 1 : 0, cx, cz,
                                 TCACHE_TILES, TCACHE_STEP,
                                 &g_tcache.h[0][0], &g_tcache.road[0][0]);
        if (s->open_world_active && s->land_cells && s->land_cell_count > 0) {
            for (int gz = 0; gz < TCACHE_VERTS; gz++) {
                float wz = (float)(cz + gz) * TCACHE_STEP;
                for (int gx = 0; gx < TCACHE_VERTS; gx++) {
                    float wx = (float)(cx + gx) * TCACHE_STEP;
                    g_tcache.h[gz][gx] = world_terrain_height(s, wx, wz);
                }
            }
        }
    }

    g_tcache.valid = 1;
    g_tcache.open_world = s->open_world_active;
    g_tcache.ox_cell = cx;
    g_tcache.oz_cell = cz;
}

static void draw_desert_ground(const EngineState *s) {
    if (s->in_interior) {
        if (gfx_should_draw_interior_room_shell(s)) {
            draw_interior_room_shell(s);
        }
        return;
    }

    /* v0.22.0 Retail 1-Pass Baked LAND Tile Renderer (1 draw call per cell across the 3x3 ring!) */
    if (s->active_world_form_id != 0u && s->streamed_cell_gx != 32767) {
        int has_baked = 0;
        for (int i = 0; i < 9; i++) {
            if (s->land_tile_slots[i] >= 0) { has_baked = 1; break; }
        }
        if (has_baked) {
            MojaveDayLight gdl;
            eval_mojave_daylight(s, &gdl);
            uint32_t c_land = mul_color(0xFFFFFFFFu, gdl.world_shade);
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            const int N = 8;
            const float cell_m = FNV_GB_CELL_M;
            const float step_m = cell_m / (float)N;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    int idx = (dy + 1) * 3 + (dx + 1);
                    int gx = s->streamed_cell_gx + dx;
                    int gy = s->streamed_cell_gy + dy;
                    float x_base = (float)gx * cell_m;
                    float z_north = -(float)(gy + 1) * cell_m;
                    Vec3 ctr = { x_base + cell_m * 0.5f, s->player_pos.y, z_north + cell_m * 0.5f };
                    if (!sphere_in_frustum(s, ctr, cell_m * 0.85f, 165.0f)) continue;
                    int slot = (s->land_tile_slots[idx] >= 0) ? s->land_tile_slots[idx] : s->ground_tex_slot;
                    bind_tex_slot(slot);
                    sceGuEnable(GU_LIGHTING);
                    TexNormVert *cv = (TexNormVert *)sceGuGetMemory((size_t)(N * N * 6) * sizeof(TexNormVert));
                    int vi = 0;
                    for (int rz = 0; rz < N; rz++) {
                        float z0 = z_north + (float)rz * step_m;
                        float z1 = z0 + step_m;
                        float v0 = 1.0f - (float)rz / (float)N;
                        float v1 = 1.0f - (float)(rz + 1) / (float)N;
                        for (int rx_i = 0; rx_i < N; rx_i++) {
                            float x0 = x_base + (float)rx_i * step_m;
                            float x1 = x0 + step_m;
                            float u0 = (float)rx_i / (float)N;
                            float u1 = (float)(rx_i + 1) / (float)N;
                            float y00 = world_terrain_height(s, x0, z0);
                            float y01 = world_terrain_height(s, x0, z1);
                            float y11 = world_terrain_height(s, x1, z1);
                            float y10 = world_terrain_height(s, x1, z0);
                            float nx_f = -(y10 - y00) / step_m;
                            float nz_f = -(y01 - y00) / step_m;
                            float inv_l = fnv_vfpu_rsqrtf(nx_f * nx_f + 1.0f + nz_f * nz_f);
                            int8_t nx_b = (int8_t)(nx_f * inv_l * 127.0f);
                            int8_t ny_b = (int8_t)(inv_l * 127.0f);
                            int8_t nz_b = (int8_t)(nz_f * inv_l * 127.0f);
                            cv[vi++] = (TexNormVert){ u0, v0, c_land, nx_b, ny_b, nz_b, 0, x0, y00, z0 };
                            cv[vi++] = (TexNormVert){ u0, v1, c_land, nx_b, ny_b, nz_b, 0, x0, y01, z1 };
                            cv[vi++] = (TexNormVert){ u1, v1, c_land, nx_b, ny_b, nz_b, 0, x1, y11, z1 };
                            cv[vi++] = (TexNormVert){ u0, v0, c_land, nx_b, ny_b, nz_b, 0, x0, y00, z0 };
                            cv[vi++] = (TexNormVert){ u1, v1, c_land, nx_b, ny_b, nz_b, 0, x1, y11, z1 };
                            cv[vi++] = (TexNormVert){ u1, v0, c_land, nx_b, ny_b, nz_b, 0, x1, y10, z0 };
                        }
                    }
                    sceGumDrawArray(GU_TRIANGLES,
                                    GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                                    GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                                    vi, 0, cv);
                    sceGuDisable(GU_LIGHTING);
                }
            }
            sceGuDisable(GU_TEXTURE_2D);
            return;
        }
    }

    update_terrain_cache(s);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    float fx = sinf(s->cam_yaw), fz = -cosf(s->cam_yaw);
    float rx = cosf(s->cam_yaw), rz = sinf(s->cam_yaw);
    float ex = s->cam_eye.x, ez = s->cam_eye.z;

    /* Warm sunlit Mojave sand tint modulated smoothly by 24-hour Day/Night cycle! */
    MojaveDayLight gdl;
    eval_mojave_daylight(s, &gdl);
    uint32_t sand_tint = mul_color(0xFFE6F4FFu, gdl.world_shade);
    if (s->current_zone == ZONE_STRIP)             sand_tint = mul_color(0xFF9E9CA4u, gdl.world_shade);
    else if (s->current_zone == ZONE_SIERRA_MADRE) sand_tint = 0xFF9484A0u;
    else if (s->current_zone == ZONE_ZION)         sand_tint = mul_color(0xFFA8C2ECu, gdl.world_shade);
    else if (s->current_zone == ZONE_BIG_MT)       sand_tint = 0xFFA49CA8u;
    else if (s->current_zone == ZONE_DIVIDE)       sand_tint = 0xFF7C767Au;

    /* 4-Layer Mojave Terrain Splatting (Sand, Harmonized Scrub Wash, Canyon Rock, Asphalt Highway + Centerline!)
     * PLUS dedicated non-starving Seamless Outer Desert Skirt (fixes floating dark square carpet!) */
    float fn_ign = 0.0f, ff_ign = 0.0f, terrain_cull = EXT_CULL_DIST;
    gfx_preset_ranges(s->gfx_preset, &fn_ign, &ff_ign, &terrain_cull);

    const int s_max_q = 1050;
    const int o_max_q = 160;
    const int g_max_q = 420;
    const int k_max_q = 260;
    const int r_max_q = 320;
    const int d_max_q = 120;
    TexVert   *sv = (TexVert *)sceGuGetMemory((size_t)s_max_q * 6 * sizeof(TexVert));
    TexVert   *ov = (TexVert *)sceGuGetMemory((size_t)o_max_q * 6 * sizeof(TexVert));
    TexVert   *gv = (TexVert *)sceGuGetMemory((size_t)g_max_q * 6 * sizeof(TexVert));
    TexVert   *kv = (TexVert *)sceGuGetMemory((size_t)k_max_q * 6 * sizeof(TexVert));
    TexVert   *rv = (TexVert *)sceGuGetMemory((size_t)r_max_q * 6 * sizeof(TexVert));
    ColorVert *dv = (ColorVert *)sceGuGetMemory((size_t)d_max_q * 6 * sizeof(ColorVert));
    int si = 0, oi = 0, gi = 0, ki = 0, ri = 0, di = 0;
    int scap = (s_max_q - 1) * 6, ocap = (o_max_q - 1) * 6, gcap = (g_max_q - 1) * 6, kcap = (k_max_q - 1) * 6;
    int rcap = (r_max_q - 1) * 6, dcap = (d_max_q - 1) * 6;

    for (int gz = 0; gz < TCACHE_TILES; gz++) {
        float z0 = (float)(g_tcache.oz_cell + gz) * TCACHE_STEP;
        float z1 = z0 + TCACHE_STEP;
        float czm = z0 + TCACHE_STEP * 0.5f;
        float dz = czm - ez;
        for (int gx = 0; gx < TCACHE_TILES; gx++) {
            float x0 = (float)(g_tcache.ox_cell + gx) * TCACHE_STEP;
            float x1 = x0 + TCACHE_STEP;
            float cxm = x0 + TCACHE_STEP * 0.5f;
            float dx = cxm - ex;

            float fwd = dx * fx + dz * fz;
            if (fwd < -3.0f || fwd > terrain_cull + 4.0f) continue;
            float side = dx * rx + dz * rz;
            if (fabsf(side) > fwd * 1.22f + 5.0f) continue;

            float y00 = g_tcache.h[gz][gx];
            float y01 = g_tcache.h[gz + 1][gx];
            float y11 = g_tcache.h[gz + 1][gx + 1];
            float y10 = g_tcache.h[gz][gx + 1];
            float avg_y = 0.25f * (y00 + y01 + y11 + y10);
            float dy_a = fabsf(y10 - y00), dy_b = fabsf(y01 - y00);
            float slope = ((dy_a > dy_b) ? dy_a : dy_b) / TCACHE_STEP;

            uint8_t road = g_tcache.road[gz][gx];
            uint8_t layer = world_terrain_splat_layer(s, cxm, czm, avg_y, slope, road);
            /* Smoothly blend outer 4 tiles of TCACHE back to primary sand -> ZERO hard box border! */
            if (layer == 1u && (gx < 4 || gx >= TCACHE_TILES - 4 || gz < 4 || gz >= TCACHE_TILES - 4)) {
                layer = 0u;
            }

            if (layer == 3u && ri <= rcap) {
                uint32_t rc = 0xFFA4A8AEu;
                float u0 = x0 * 0.25f, u1 = x1 * 0.25f, v0 = z0 * 0.25f, v1 = z1 * 0.25f;
                rv[ri++] = (TexVert){ u0, v0, rc, x0, y00 + 0.01f, z0 };
                rv[ri++] = (TexVert){ u0, v1, rc, x0, y01 + 0.01f, z1 };
                rv[ri++] = (TexVert){ u1, v1, rc, x1, y11 + 0.01f, z1 };
                rv[ri++] = (TexVert){ u0, v0, rc, x0, y00 + 0.01f, z0 };
                rv[ri++] = (TexVert){ u1, v1, rc, x1, y11 + 0.01f, z1 };
                rv[ri++] = (TexVert){ u1, v0, rc, x1, y10 + 0.01f, z0 };

                if (road == 2 && (((g_tcache.ox_cell + gx + g_tcache.oz_cell + gz) & 1) == 0) && di <= dcap) {
                    float ym = avg_y + 0.03f;
                    uint32_t yc = 0xFF56C0F2u;
                    dv[di++] = (ColorVert){ yc, cxm - 0.16f, ym, czm - 0.55f };
                    dv[di++] = (ColorVert){ yc, cxm - 0.16f, ym, czm + 0.55f };
                    dv[di++] = (ColorVert){ yc, cxm + 0.16f, ym, czm + 0.55f };
                    dv[di++] = (ColorVert){ yc, cxm - 0.16f, ym, czm - 0.55f };
                    dv[di++] = (ColorVert){ yc, cxm + 0.16f, ym, czm + 0.55f };
                    dv[di++] = (ColorVert){ yc, cxm + 0.16f, ym, czm - 0.55f };
                }
            } else if (layer == 2u && ki <= kcap) {
                /* Layer 2: Steep Mojave Canyon Sandstone Cliffs / Ridge Slopes */
                float shade = 0.90f + avg_y * 0.03f;
                if (shade < 0.78f) shade = 0.78f;
                if (shade > 1.12f) shade = 1.12f;
                uint32_t c = mul_color(0xFFD2D8ECu, shade * gdl.world_shade);
                float u0 = x0 * 0.24f, u1 = x1 * 0.24f, v0 = z0 * 0.24f, v1 = z1 * 0.24f;
                kv[ki++] = (TexVert){ u0, v0, c, x0, y00, z0 };
                kv[ki++] = (TexVert){ u0, v1, c, x0, y01, z1 };
                kv[ki++] = (TexVert){ u1, v1, c, x1, y11, z1 };
                kv[ki++] = (TexVert){ u0, v0, c, x0, y00, z0 };
                kv[ki++] = (TexVert){ u1, v1, c, x1, y11, z1 };
                kv[ki++] = (TexVert){ u1, v0, c, x1, y10, z0 };
            } else if (layer == 1u && gi <= gcap) {
                /* Layer 1: Harmonized Warm Mojave Scrub Dirt & Dry Gravel Wash */
                float shade = 0.94f + avg_y * 0.03f;
                if (shade < 0.84f) shade = 0.84f;
                if (shade > 1.08f) shade = 1.08f;
                uint32_t c = mul_color(sand_tint, shade);
                float u0 = x0 * 0.22f, u1 = x1 * 0.22f, v0 = z0 * 0.22f, v1 = z1 * 0.22f;
                gv[gi++] = (TexVert){ u0, v0, c, x0, y00, z0 };
                gv[gi++] = (TexVert){ u0, v1, c, x0, y01, z1 };
                gv[gi++] = (TexVert){ u1, v1, c, x1, y11, z1 };
                gv[gi++] = (TexVert){ u0, v0, c, x0, y00, z0 };
                gv[gi++] = (TexVert){ u1, v1, c, x1, y11, z1 };
                gv[gi++] = (TexVert){ u1, v0, c, x1, y10, z0 };
            } else if (si <= scap) {
                /* Layer 0: Sunlit Golden Mojave Sand */
                float shade = 0.95f + (y00 + y11) * 0.03f;
                if (shade < 0.84f) shade = 0.84f;
                if (shade > 1.10f) shade = 1.10f;
                uint32_t c = mul_color(sand_tint, shade);
                float u0 = x0 * 0.22f, u1 = x1 * 0.22f, v0 = z0 * 0.22f, v1 = z1 * 0.22f;
                sv[si++] = (TexVert){ u0, v0, c, x0, y00, z0 };
                sv[si++] = (TexVert){ u0, v1, c, x0, y01, z1 };
                sv[si++] = (TexVert){ u1, v1, c, x1, y11, z1 };
                sv[si++] = (TexVert){ u0, v0, c, x0, y00, z0 };
                sv[si++] = (TexVert){ u1, v1, c, x1, y11, z1 };
                sv[si++] = (TexVert){ u1, v0, c, x1, y10, z0 };
            }
        }
    }

    /* Seamless Outer Mojave Desert Skirt Ring (v0.17.0):
     *  - Dedicated buffer `ov` (NEVER starved by inner `sv`!)
     *  - Exact `step_s = 27.5f` (`4 * 27.5 == 110.0m` == TCACHE width -> ZERO 5m gap!)
     *  - Evaluates REAL `world_terrain_height()` at all 4 quad corners -> welds flush onto inner mesh! */
    if (s->open_world_active) {
        float inner_x0 = (float)g_tcache.ox_cell * TCACHE_STEP;
        float inner_z0 = (float)g_tcache.oz_cell * TCACHE_STEP;
        const float step_s = 27.5f;
        for (int gz = -4; gz < 8; gz++) {
            float z0 = inner_z0 + (float)gz * step_s;
            float z1 = z0 + step_s;
            float czm = 0.5f * (z0 + z1);
            for (int gx = -4; gx < 8; gx++) {
                if (gx >= 0 && gx < 4 && gz >= 0 && gz < 4) continue; /* Covered by high-res TCACHE */
                float x0 = inner_x0 + (float)gx * step_s;
                float x1 = x0 + step_s;
                float cxm = 0.5f * (x0 + x1);
                float dx = cxm - ex, dz = czm - ez;
                float fwd = dx * fx + dz * fz;
                if (fwd < -step_s || fwd > terrain_cull + 95.0f) continue;
                float side = dx * rx + dz * rz;
                if (fabsf(side) > fwd * 1.32f + step_s * 1.4f) continue;
                if (oi > ocap) break;
                float y00 = world_terrain_height(s, x0, z0);
                float y01 = world_terrain_height(s, x0, z1);
                float y11 = world_terrain_height(s, x1, z1);
                float y10 = world_terrain_height(s, x1, z0);
                uint32_t c = mul_color(sand_tint, 0.95f);
                float u0 = x0 * 0.22f, u1 = x1 * 0.22f, v0 = z0 * 0.22f, v1 = z1 * 0.22f;
                ov[oi++] = (TexVert){ u0, v0, c, x0, y00, z0 };
                ov[oi++] = (TexVert){ u0, v1, c, x0, y01, z1 };
                ov[oi++] = (TexVert){ u1, v1, c, x1, y11, z1 };
                ov[oi++] = (TexVert){ u0, v0, c, x0, y00, z0 };
                ov[oi++] = (TexVert){ u1, v1, c, x1, y11, z1 };
                ov[oi++] = (TexVert){ u1, v0, c, x1, y10, z0 };
            }
        }
    }

    if (si > 0 || oi > 0) {
        bind_tex_slot(s->ground_tex_slot);
        if (si > 0) sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, si, 0, sv);
        if (oi > 0) sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, oi, 0, ov);
    }
    if (gi > 0) {
        bind_tex_slot(s->dirt_tex_slot >= 0 ? s->dirt_tex_slot : s->ground_tex_slot);
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, gi, 0, gv);
    }
    if (ki > 0) {
        bind_tex_slot(s->rock_tex_slot >= 0 ? s->rock_tex_slot : s->ground_tex_slot);
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, ki, 0, kv);
    }
    if (ri > 0) {
        bind_tex_slot(s->road_tex_slot >= 0 ? s->road_tex_slot : s->ground_tex_slot);
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, ri, 0, rv);
    }
    sceGuDisable(GU_TEXTURE_2D);
    if (di > 0) {
        sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, di, 0, dv);
    }
}

/* ============================================================================
 * 4. FULLY TEXTURED WESTERN BUILDINGS, FURNITURE & MOJAVE LANDMARKS
 * ============================================================================ */

static void draw_western_building(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    MojaveDayLight bdl;
    eval_mojave_daylight(s, &bdl);
    int wall_tex = (s->current_zone == ZONE_STRIP) ? s->plaster_tex_slot : s->world_tex_slot;
    uint32_t wall_tint = mul_color(p->color, 1.55f * bdl.world_shade);
    uint32_t trim_c = mul_color(p->color, 1.05f * bdl.world_shade);
    uint32_t shut_c = mul_color(p->color, 0.85f * bdl.world_shade);
    /* Warm glowing saloon/house windows shine bright at dusk & night! */
    uint32_t win_c  = (bdl.star_alpha > 0.3f) ? 0xFF68DCFFu : 0xFF88D4FFu;

    /* 1. Concrete/Sandstone Foundation Plinth + Textured Corner Timber Pilasters */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w + 0.30f, 0.34f, d + 0.30f, mul_color(0xFFA4AAB0u, bdl.world_shade), s->rock_tex_slot, 2.0f);
    draw_textured_box_uv((Vec3){ p->pos.x, p->pos.y + 0.30f, p->pos.z },
                         (Vec3){ w, h - 0.30f, d }, p->yaw, wall_tint, wall_tex, 2.4f);
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.50f, 0.30f,  d * 0.50f, 0.22f, h - 0.25f, 0.22f, trim_c, s->world_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  w * 0.50f, 0.30f,  d * 0.50f, 0.22f, h - 0.25f, 0.22f, trim_c, s->world_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.50f, 0.30f, -d * 0.50f, 0.22f, h - 0.25f, 0.22f, trim_c, s->world_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  w * 0.50f, 0.30f, -d * 0.50f, 0.22f, h - 0.25f, 0.22f, trim_c, s->world_tex_slot, 1.0f);

    /* 2. Tiered Corrugated Tin Roof, Overhanging Eaves, Brick Chimney & Mojave Swamp Cooler */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h, 0.0f, w + 0.55f, 0.22f, d + 0.55f, mul_color(0xFFC2C8CEu, bdl.world_shade), s->roof_tex_slot, 2.4f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 0.20f, -0.10f, w * 0.86f, 0.38f, d * 0.72f, mul_color(0xFFB4BAC2u, bdl.world_shade), s->roof_tex_slot, 2.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 0.54f, -0.10f, w * 0.72f, 0.24f, d * 0.38f, mul_color(0xFFA8AEB6u, bdl.world_shade), s->roof_tex_slot, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.32f, h + 0.30f, -d * 0.22f, 0.65f, 1.15f, 0.65f, mul_color(0xFF9C847Au, bdl.world_shade), s->rock_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  w * 0.26f, h + 0.42f, -d * 0.12f, 0.85f, 0.62f, 0.85f, mul_color(0xFF9EA8AEu, bdl.world_shade), s->metal_tex_slot, 1.0f);

    /* 3. Stepped Western False-Front Facade Parapet, Textured Trim Cornice & Framed Signboard */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 0.18f, d * 0.45f, w * 0.94f, 0.92f, 0.28f, mul_color(wall_tint, 0.94f), wall_tex, 1.8f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 1.05f, d * 0.45f, w * 0.56f, 0.36f, 0.28f, mul_color(wall_tint, 0.90f), wall_tex, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 1.08f, d * 0.46f, w * 0.98f, 0.14f, 0.36f, trim_c, s->world_tex_slot, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 1.40f, d * 0.46f, w * 0.60f, 0.12f, 0.34f, trim_c, s->world_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 0.36f, d * 0.59f, w * 0.66f, 0.52f, 0.12f, mul_color(0xFF88A0B8u, bdl.world_shade), s->world_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 0.46f, d * 0.65f, w * 0.56f, 0.30f, 0.06f, 0xFF68B8F4u, s->plaster_tex_slot, 1.0f);

    /* 4. Detailed Wooden Porch Deck, Front Stairs, Textured Posts, Railings & Shuttered Windows */
    if (w >= 4.5f && d >= 3.5f) {
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, d * 0.5f + 0.72f, w * 0.98f, 0.24f, 1.48f, mul_color(0xFFA2B6C8u, bdl.world_shade), s->floor_tex_slot, 2.2f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, d * 0.5f + 1.62f, 1.90f, 0.13f, 0.38f, mul_color(0xFF94A8BAu, bdl.world_shade), s->floor_tex_slot, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.74f, d * 0.5f + 0.74f, w * 1.02f, 0.14f, 1.58f, mul_color(0xFFB8C0C8u, bdl.world_shade), s->roof_tex_slot, 2.2f);
        draw_sub_tex_box(p->pos, p->yaw, -w * 0.44f, 0.22f, d * 0.5f + 1.32f, 0.16f, h * 0.74f - 0.22f, 0.16f, trim_c, s->world_tex_slot, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw, -w * 0.16f, 0.22f, d * 0.5f + 1.32f, 0.14f, h * 0.74f - 0.22f, 0.14f, trim_c, s->world_tex_slot, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw,  w * 0.16f, 0.22f, d * 0.5f + 1.32f, 0.14f, h * 0.74f - 0.22f, 0.14f, trim_c, s->world_tex_slot, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw,  w * 0.44f, 0.22f, d * 0.5f + 1.32f, 0.16f, h * 0.74f - 0.22f, 0.16f, trim_c, s->world_tex_slot, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw, -w * 0.30f, 0.88f, d * 0.5f + 1.32f, w * 0.28f, 0.09f, 0.12f, trim_c, s->world_tex_slot, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw,  w * 0.30f, 0.88f, d * 0.5f + 1.32f, w * 0.28f, 0.09f, 0.12f, trim_c, s->world_tex_slot, 1.0f);

        const float wx_side[2] = { -w * 0.29f, w * 0.29f };
        for (int wi = 0; wi < 2; wi++) {
            float wx = wx_side[wi];
            draw_sub_tex_box(p->pos, p->yaw, wx, h * 0.33f, d * 0.50f + 0.04f, 1.36f, 1.14f, 0.08f, trim_c, s->world_tex_slot, 1.0f);
            draw_sub_box(p->pos, p->yaw, wx, h * 0.37f, d * 0.50f + 0.07f, 1.12f, 0.94f, 0.05f, win_c);
            draw_sub_tex_box(p->pos, p->yaw, wx, h * 0.37f, d * 0.50f + 0.10f, 0.06f, 0.96f, 0.04f, trim_c, s->world_tex_slot, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, wx, h * 0.37f + 0.45f, d * 0.50f + 0.10f, 1.14f, 0.06f, 0.04f, trim_c, s->world_tex_slot, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, wx, h * 0.31f, d * 0.50f + 0.10f, 1.48f, 0.09f, 0.14f, trim_c, s->world_tex_slot, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, wx - 0.80f, h * 0.35f, d * 0.50f + 0.05f, 0.28f, 1.06f, 0.07f, shut_c, s->world_tex_slot, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, wx + 0.80f, h * 0.35f, d * 0.50f + 0.05f, 0.28f, 1.06f, 0.07f, shut_c, s->world_tex_slot, 1.0f);
        }
    }
}

static void draw_flush_door(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    uint32_t frame_c = 0xFF667C92u;
    uint32_t leaf_c  = p->color ? mul_color(p->color, 1.45f) : 0xFF8AA4C2u;
    uint32_t pan_c   = mul_color(leaf_c, 0.84f);
    /* Crisp timber doorframe + beveled header lintel + recessed wood door panels + brass doorknob (NO floating yellow cube!) */
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.48f, 0.0f, 0.0f, 0.14f, h + 0.12f, d + 0.10f, frame_c, s->world_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  w * 0.48f, 0.0f, 0.0f, 0.14f, h + 0.12f, d + 0.10f, frame_c, s->world_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  0.0f, h, 0.0f, w + 0.24f, 0.18f, d + 0.14f, frame_c, s->world_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  0.0f, 0.0f, 0.0f, w * 0.88f, h, d * 0.72f, leaf_c, s->world_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  0.0f, h * 0.56f, 0.0f, w * 0.56f, h * 0.30f, d * 0.80f, pan_c, s->world_tex_slot, 0.8f);
    draw_sub_tex_box(p->pos, p->yaw,  0.0f, h * 0.14f, 0.0f, w * 0.56f, h * 0.30f, d * 0.80f, pan_c, s->world_tex_slot, 0.8f);
    draw_sub_box(p->pos, p->yaw,  w * 0.30f, h * 0.46f,  d * 0.44f, 0.09f, 0.09f, 0.09f, 0xFF55C4FFu);
    draw_sub_box(p->pos, p->yaw,  w * 0.30f, h * 0.46f, -d * 0.44f, 0.09f, 0.09f, 0.09f, 0xFF55C4FFu);
}

static void draw_water_tower(const EngineState *s, const WorldProp *p) {
    float h = p->scale.y;
    uint32_t leg_c = 0xFF8C98A4u;
    draw_sub_tex_box(p->pos, p->yaw, -1.0f, 0.0f, -1.0f, 0.22f, h * 0.62f, 0.22f, leg_c, s->metal_tex_slot, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw,  1.0f, 0.0f, -1.0f, 0.22f, h * 0.62f, 0.22f, leg_c, s->metal_tex_slot, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw, -1.0f, 0.0f,  1.0f, 0.22f, h * 0.62f, 0.22f, leg_c, s->metal_tex_slot, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw,  1.0f, 0.0f,  1.0f, 0.22f, h * 0.62f, 0.22f, leg_c, s->metal_tex_slot, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.30f, 0.0f, 2.2f, 0.14f, 2.2f, leg_c, s->metal_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.60f, 0.0f, 3.2f, 0.22f, 3.2f, 0xFFA2B6C8u, s->world_tex_slot, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.63f, 0.0f, 2.6f, h * 0.32f, 2.6f, 0xFFB8CCE0u, s->world_tex_slot, 2.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.72f, 0.0f, 2.72f, 0.12f, 2.72f, 0xFF606870u, s->metal_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.85f, 0.0f, 2.72f, 0.12f, 2.72f, 0xFF606870u, s->metal_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.95f, 0.0f, 3.0f, 0.35f, 3.0f, 0xFFBCC4CCu, s->roof_tex_slot, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 1.00f, 0.0f, 1.8f, 0.45f, 1.8f, 0xFFB0B8C0u, s->roof_tex_slot, 1.0f);
}

static void draw_saguaro_cactus(const EngineState *s, const WorldProp *p) {
    /* Textured ribbed olive Mojave Saguaro with tapered crown, elbow joints & desert scrub base! */
    int ctex = s->cactus_tex_slot;
    uint32_t tint = 0xFFD8E4D0u;
    float h = p->scale.y;
    /* Dry desert sage / stone scrub collar at base */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.62f, 0.14f, 0.62f, 0xFFA4A08Cu, s->rock_tex_slot, 1.0f);
    /* Tapered ribbed trunk + rounded cap */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.34f, h * 0.55f, 0.34f, tint, ctex, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.52f, 0.0f, 0.30f, h * 0.44f, 0.30f, tint, ctex, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.94f, 0.0f, 0.22f, 0.12f, 0.22f, mul_color(tint, 1.06f), ctex, 0.8f);
    /* Organic curved left arm & elbow */
    draw_sub_tex_box(p->pos, p->yaw, -0.26f, h * 0.40f, 0.0f, 0.34f, 0.19f, 0.20f, mul_color(tint, 0.92f), ctex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, -0.40f, h * 0.44f, 0.0f, 0.20f, h * 0.34f, 0.20f, tint, ctex, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw, -0.40f, h * 0.77f, 0.0f, 0.15f, 0.09f, 0.15f, tint, ctex, 0.6f);
    /* Organic curved right arm & elbow */
    draw_sub_tex_box(p->pos, p->yaw,  0.25f, h * 0.54f, 0.0f, 0.32f, 0.18f, 0.19f, mul_color(tint, 0.92f), ctex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  0.38f, h * 0.58f, 0.0f, 0.19f, h * 0.28f, 0.19f, tint, ctex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  0.38f, h * 0.85f, 0.0f, 0.14f, 0.08f, 0.14f, tint, ctex, 0.6f);
}

/* Iconic Gnarled Mojave Joshua Tree (fibrous bark trunk + 3 twisted limbs + spiked yucca foliage tufts!) */
static void draw_joshua_tree(const EngineState *s, const WorldProp *p) {
    float h = p->scale.y > 1.0f ? p->scale.y : 2.6f;
    int wtex = s->world_tex_slot;
    int ctex = s->cactus_tex_slot;
    uint32_t bark = 0xFF9EA29Cu;
    uint32_t leaf = 0xFFC2DCACu;
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.72f, 0.14f, 0.72f, 0xFFA4A08Cu, s->rock_tex_slot, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.30f, h * 0.54f, 0.30f, bark, wtex, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw, -0.34f, h * 0.48f, 0.10f, 0.58f, 0.20f, 0.20f, bark, wtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, -0.58f, h * 0.54f, 0.10f, 0.20f, h * 0.34f, 0.20f, bark, wtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, -0.58f, h * 0.86f, 0.10f, 0.56f, 0.42f, 0.56f, leaf, ctex, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw,  0.32f, h * 0.52f, -0.14f, 0.54f, 0.19f, 0.19f, bark, wtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  0.54f, h * 0.58f, -0.14f, 0.19f, h * 0.30f, 0.19f, bark, wtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  0.54f, h * 0.86f, -0.14f, 0.52f, 0.40f, 0.52f, leaf, ctex, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw,  0.04f, h * 0.54f, 0.22f, 0.22f, h * 0.42f, 0.22f, bark, wtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  0.04f, h * 0.94f, 0.22f, 0.62f, 0.46f, 0.62f, mul_color(leaf, 1.06f), ctex, 1.2f);
}

/* Multi-Tier Sculpted Mojave Sandstone Outcrops, Cliffs, Sandbag Barricades & Shallow Graves (ZERO giant cubes!) */
static void draw_rock_formation(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    MojaveDayLight rdl;
    eval_mojave_daylight(s, &rdl);
    int rtex = s->rock_tex_slot;
    uint32_t tint = mul_color(0xFFE6D4BCu, rdl.world_shade);
    if (s->current_zone == ZONE_ZION) tint = mul_color(0xFF9EB4E2u, rdl.world_shade);

    if (p->label[0] && (strstr(p->label, "SANDBAG") || strstr(p->label, "BARRICADE"))) {
        /* Authentic NCR Stacked Burlap Sandbag Wall + Timber Bracing */
        uint32_t bag_c = mul_color(0xFFC2CECCu, rdl.world_shade);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w, h * 0.44f, d, bag_c, s->fabric_tex_slot, 2.5f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.44f, 0.0f, w * 0.94f, h * 0.34f, d * 0.84f, mul_color(bag_c, 0.94f), s->fabric_tex_slot, 2.2f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.78f, 0.0f, w * 0.86f, h * 0.24f, d * 0.66f, mul_color(bag_c, 1.04f), s->fabric_tex_slot, 2.0f);
        draw_sub_tex_box(p->pos, p->yaw, -w * 0.44f, 0.0f, d * 0.44f, 0.14f, h * 1.05f, 0.14f, 0xFF6A7A88u, s->world_tex_slot, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw,  w * 0.44f, 0.0f, d * 0.44f, 0.14f, h * 1.05f, 0.14f, 0xFF6A7A88u, s->world_tex_slot, 1.0f);
        return;
    }
    if (p->label[0] && strstr(p->label, "SHALLOW GRAVE")) {
        /* Courier Six's Shallow Grave in Goodsprings Cemetery: dug dirt depression + excavated soil heap! */
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.01f, 0.0f, w, 0.10f, d, mul_color(0xFF706458u, rdl.world_shade), s->dirt_tex_slot, 1.5f);
        draw_sub_tex_box(p->pos, p->yaw, w * 0.58f, 0.0f, 0.1f, w * 0.56f, 0.32f, d * 0.78f, mul_color(0xFFA89C8Eu, rdl.world_shade), s->dirt_tex_slot, 1.2f);
        draw_sub_tex_box(p->pos, p->yaw, w * 0.62f, 0.28f, 0.1f, w * 0.34f, 0.16f, d * 0.50f, mul_color(0xFFB4A89Au, rdl.world_shade), s->dirt_tex_slot, 1.0f);
        return;
    }

    /* Multi-Tier Stratified Mojave Sandstone Outcrop / Quarry Cliff (stepped base + mid-crag + peak + side boulders) */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w * 1.06f, h * 0.40f, d * 1.04f, mul_color(tint, 0.90f), rtex, 2.2f);
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.08f, h * 0.36f, -d * 0.05f, w * 0.78f, h * 0.36f, d * 0.78f, tint, rtex, 1.8f);
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.16f, h * 0.68f, -d * 0.10f, w * 0.48f, h * 0.32f, d * 0.52f, mul_color(tint, 1.08f), rtex, 1.4f);
    draw_sub_tex_box(p->pos, p->yaw,  w * 0.36f, 0.0f,  d * 0.28f, w * 0.46f, h * 0.52f, d * 0.44f, mul_color(tint, 0.94f), rtex, 1.4f);
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.42f, 0.0f,  d * 0.34f, w * 0.38f, h * 0.30f, d * 0.38f, mul_color(tint, 0.86f), rtex, 1.2f);
}

/* Raised Twin-Post Mojave Highway Signs, Cemetery Wooden Crosses & Headstones (ZERO giant flat red walls!) */
static void draw_highway_sign(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y;
    MojaveDayLight sdl;
    eval_mojave_daylight(s, &sdl);
    int wtex = s->world_tex_slot;
    int mtex = s->metal_tex_slot;

    if (p->label[0] && strstr(p->label, "GRAVE MARKER")) {
        /* Weathered Goodsprings Cemetery Wooden Cross + Small Carved Headstone */
        uint32_t cross_c = mul_color(0xFF9AA8B6u, sdl.world_shade);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.14f, h, 0.12f, cross_c, wtex, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.64f, 0.0f, 0.76f, 0.13f, 0.11f, cross_c, wtex, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.24f, 0.54f, 0.38f, 0.16f, mul_color(0xFFA8AEB4u, sdl.world_shade), s->rock_tex_slot, 1.0f);
        return;
    }
    if (p->label[0] && strstr(p->label, "CARAVAN")) {
        /* Wrecked Mojave Caravan Wagon Frame + Overturned Crate */
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.22f, 0.0f, 3.2f, 0.65f, 1.65f, mul_color(0xFF9EA8B4u, sdl.world_shade), wtex, 1.5f);
        draw_sub_tex_box(p->pos, p->yaw, -1.2f, 0.0f, 0.88f, 0.72f, 0.72f, 0.14f, 0xFF566474u, wtex, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw,  1.2f, 0.0f,-0.88f, 0.72f, 0.72f, 0.14f, 0xFF566474u, wtex, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw,  0.4f, 0.85f, 0.15f, 0.95f, 0.72f, 0.88f, 0xFF8C9EB2u, wtex, 1.0f);
        return;
    }
    if (p->label[0] && strstr(p->label, "PIER")) {
        /* Wooden Colorado River Ferry Dock with Pilings */
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.72f, 0.0f, w, 0.20f, p->scale.z, mul_color(0xFFA8B8C8u, sdl.world_shade), wtex, 2.5f);
        for (int pz = -1; pz <= 1; pz++) {
            draw_sub_tex_box(p->pos, p->yaw, -w * 0.42f, 0.0f, (float)pz * p->scale.z * 0.38f, 0.26f, 1.25f, 0.26f, 0xFF708090u, wtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw,  w * 0.42f, 0.0f, (float)pz * p->scale.z * 0.38f, 0.26f, 1.25f, 0.26f, 0xFF708090u, wtex, 1.0f);
        }
        return;
    }
    if (p->label[0] && strstr(p->label, "ARENA")) {
        /* Fort Gladiator Arena Ring Wall */
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, -p->scale.z * 0.45f, w, 1.4f, 0.45f, mul_color(0xFFB4A498u, sdl.world_shade), s->rock_tex_slot, 2.0f);
        draw_sub_tex_box(p->pos, p->yaw, -w * 0.45f, 0.0f, 0.0f, 0.45f, 1.4f, p->scale.z, mul_color(0xFFB4A498u, sdl.world_shade), s->rock_tex_slot, 2.0f);
        draw_sub_tex_box(p->pos, p->yaw,  w * 0.45f, 0.0f, 0.0f, 0.45f, 1.4f, p->scale.z, mul_color(0xFFB4A498u, sdl.world_shade), s->rock_tex_slot, 2.0f);
        return;
    }

    /* Authentic Elevated Twin-Post Mojave Highway Billboard / Sloan Warning Sign! */
    int is_danger = (p->label[0] && strstr(p->label, "DANGER"));
    float board_w = (w > 2.2f) ? (w * 0.86f) : 2.4f;
    float board_h = 1.22f;
    float leg_h   = 1.38f;
    uint32_t post_c = mul_color(0xFF7A8894u, sdl.world_shade);
    uint32_t face_c = is_danger ? mul_color(0xFF56BCE8u, sdl.world_shade) : mul_color(0xFF668868u, sdl.world_shade);

    /* Twin timber/steel support posts + diagonal crossbrace */
    draw_sub_tex_box(p->pos, p->yaw, -board_w * 0.36f, 0.0f, 0.0f, 0.16f, leg_h + board_h * 0.9f, 0.16f, post_c, wtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  board_w * 0.36f, 0.0f, 0.0f, 0.16f, leg_h + board_h * 0.9f, 0.16f, post_c, wtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  0.0f, leg_h - 0.35f, -0.04f, board_w * 0.72f, 0.10f, 0.08f, post_c, wtex, 1.0f);
    /* Outer dark steel signboard frame + inner weathered sign face + graphic hazard/route stripes */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, leg_h, 0.04f, board_w + 0.16f, board_h + 0.16f, 0.10f, 0xFF444C54u, mtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, leg_h + 0.08f, 0.09f, board_w, board_h, 0.06f, face_c, mtex, 1.2f);
    if (is_danger) {
        /* Crisp Sloan Quarry yellow/black/red warning header bar (authentic FNV roadblock sign!) */
        draw_sub_box(p->pos, p->yaw, 0.0f, leg_h + board_h - 0.24f, 0.13f, board_w * 0.92f, 0.24f, 0.03f, 0xFF2C34B8u);
        draw_sub_box(p->pos, p->yaw, 0.0f, leg_h + 0.56f, 0.13f, board_w * 0.78f, 0.10f, 0.03f, 0xFF202226u);
        draw_sub_box(p->pos, p->yaw, 0.0f, leg_h + 0.32f, 0.13f, board_w * 0.64f, 0.10f, 0.03f, 0xFF202226u);
    } else {
        /* Interstate 15 / US-95 highway green sign text bars & white route shield */
        draw_sub_box(p->pos, p->yaw, -board_w * 0.28f, leg_h + 0.42f, 0.13f, 0.44f, 0.48f, 0.03f, 0xFFE6E2D8u);
        draw_sub_box(p->pos, p->yaw,  board_w * 0.14f, leg_h + 0.74f, 0.13f, board_w * 0.52f, 0.11f, 0.03f, 0xFFE6E2D8u);
        draw_sub_box(p->pos, p->yaw,  board_w * 0.14f, leg_h + 0.46f, 0.13f, board_w * 0.42f, 0.10f, 0.03f, 0xFFE6E2D8u);
    }
}

/* Slender Mojave Highway Wooden Utility Pole w/ Crossarms & Insulators (fixes thick square brown columns!) */
static void draw_power_pylon(const EngineState *s, const WorldProp *p) {
    float h = p->scale.y > 2.0f ? p->scale.y : 7.6f;
    MojaveDayLight pdl;
    eval_mojave_daylight(s, &pdl);
    int wtex = s->world_tex_slot;
    int mtex = s->metal_tex_slot;

    if (p->label[0] && strstr(p->label, "OVERPASS")) {
        /* Concrete I-95 Highway Overpass Pier + Cap Beam */
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 1.45f, h * 0.85f, 1.45f, mul_color(0xFFB4BAC0u, pdl.world_shade), s->plaster_tex_slot, 2.0f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.84f, 0.0f, 5.2f, 0.95f, 2.2f, mul_color(0xFFA4AAB0u, pdl.world_shade), s->plaster_tex_slot, 2.0f);
        return;
    }
    if (p->label[0] && strstr(p->label, "MEMORIAL")) {
        /* Boulder City NCR Memorial Obelisk on Stepped Pedestal */
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 2.8f, 0.55f, 2.8f, mul_color(0xFFB0B6BCu, pdl.world_shade), s->rock_tex_slot, 1.5f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.55f, 0.0f, 1.6f, h * 0.72f, 1.6f, mul_color(0xFFC2C8CEu, pdl.world_shade), s->plaster_tex_slot, 1.5f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.55f + h * 0.72f, 0.0f, 1.0f, 0.75f, 1.0f, mul_color(0xFFD0D4D8u, pdl.world_shade), s->plaster_tex_slot, 1.0f);
        return;
    }
    if (p->label[0] && (strstr(p->label, "LUCKY") || strstr(p->label, "HELIOS") || strstr(p->label, "TOWER") ||
                        strstr(p->label, "GANTRY") || strstr(p->label, "SILO") || strstr(p->label, "STATUE"))) {
        /* Tapered Steel/Concrete Landmark Tower (Lucky 38, HELIOS, Black Mtn, Ranger Statues, Silo) */
        uint32_t col = mul_color(p->color, 1.45f * pdl.world_shade);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, p->scale.x * 1.15f, h * 0.28f, p->scale.z * 1.15f, col, mtex, 2.0f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.28f, 0.0f, p->scale.x * 0.78f, h * 0.44f, p->scale.z * 0.78f, mul_color(col, 1.06f), mtex, 2.0f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.72f, 0.0f, p->scale.x * 0.56f, h * 0.28f, p->scale.z * 0.56f, mul_color(col, 1.12f), mtex, 1.5f);
        return;
    }

    /* Classic Mojave I-15 / US-95 Weathered Timber Utility Pole + Dual Crossarms + Glass Insulators! */
    uint32_t pole_c = mul_color(0xFF98AABCu, pdl.world_shade);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.26f, h, 0.26f, pole_c, wtex, 2.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h - 0.65f, 0.0f, 2.55f, 0.16f, 0.18f, pole_c, wtex, 1.5f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h - 1.35f, 0.0f, 1.85f, 0.14f, 0.16f, pole_c, wtex, 1.2f);
    /* Ceramic insulators along top crossarm */
    draw_sub_box(p->pos, p->yaw, -1.08f, h - 0.49f, 0.0f, 0.12f, 0.18f, 0.12f, 0xFFBCCCA8u);
    draw_sub_box(p->pos, p->yaw,  0.00f, h - 0.49f, 0.0f, 0.12f, 0.18f, 0.12f, 0xFFBCCCA8u);
    draw_sub_box(p->pos, p->yaw,  1.08f, h - 0.49f, 0.0f, 0.12f, 0.18f, 0.12f, 0xFFBCCCA8u);
    /* Steel transformer drum near upper pole */
    draw_sub_tex_box(p->pos, p->yaw, 0.28f, h - 2.15f, 0.0f, 0.42f, 0.68f, 0.42f, 0xFF7A848Eu, mtex, 1.0f);
}

/* Corrugated Steel Mojave Industrial Buildings (Sloan Mining Shack, Hangars, Bunkers, Relays, Ruins) */
static void draw_industrial_building(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    MojaveDayLight idl;
    eval_mojave_daylight(s, &idl);
    int mtex = s->metal_tex_slot;
    int rtex = s->roof_tex_slot;
    uint32_t wall_c = mul_color(0xFFA8B4BEu, idl.world_shade);
    uint32_t rust_c = mul_color(0xFF788EA4u, idl.world_shade);

    /* Concrete slab foundation + corrugated steel main walls + structural I-beam corners */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w + 0.35f, 0.30f, d + 0.35f, mul_color(0xFFA4AAB0u, idl.world_shade), s->rock_tex_slot, 2.0f);
    draw_textured_box_uv((Vec3){ p->pos.x, p->pos.y + 0.28f, p->pos.z }, (Vec3){ w, h - 0.28f, d }, p->yaw, wall_c, rtex, 2.4f);
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.49f, 0.28f,  d * 0.49f, 0.22f, h - 0.20f, 0.22f, rust_c, mtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw,  w * 0.49f, 0.28f,  d * 0.49f, 0.22f, h - 0.20f, 0.22f, rust_c, mtex, 1.0f);
    /* Sloped corrugated tin roof overhang + steel ventilation chimney + front industrial doorway & work light */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h, 0.0f, w + 0.65f, 0.22f, d + 0.65f, mul_color(0xFF9EA8B2u, idl.world_shade), rtex, 2.4f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 0.20f, -d * 0.16f, w * 0.94f, 0.38f, d * 0.56f, mul_color(0xFF909AA4u, idl.world_shade), rtex, 2.0f);
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.28f, h + 0.35f, -d * 0.18f, 0.48f, 1.35f, 0.48f, 0xFF66707Au, mtex, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.28f, d * 0.50f + 0.03f, 1.45f, 2.20f, 0.10f, 0xFF56606Au, mtex, 1.0f);
    draw_sub_tex_box(p->pos, p->yaw, w * 0.28f, h * 0.44f, d * 0.50f + 0.04f, 1.35f, 0.85f, 0.08f, 0xFF424A52u, mtex, 1.0f);
    draw_sub_box(p->pos, p->yaw, w * 0.28f, h * 0.48f, d * 0.50f + 0.07f, 1.15f, 0.66f, 0.04f, 0xFF78CEFFu);
    draw_sub_box(p->pos, p->yaw, 0.0f, 2.58f, d * 0.50f + 0.14f, 0.55f, 0.14f, 0.16f, 0xFF88E4FFu);
}

/*
 * ============================================================================
 * v0.18.0 AUTHENTIC BASE GAME + ALL 5 DLC LANDMARKS, WATER & TREES
 * Modeled directly on retail Fallout: New Vegas + All DLCs (hcnawbRdLoY)!
 * ============================================================================
 */

/* Shimmering Specular-Lit Turquoise Water Plane (Lake Mead, Zion Virgin River, Colorado River!) */
static void draw_water_plane(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, d = p->scale.z;
    MojaveDayLight wdl;
    eval_mojave_daylight(s, &wdl);
    uint32_t deep_c = mul_color(0xFFB8882Cu, wdl.world_shade);
    uint32_t foam_c = mul_color(0xFFE6D48Cu, wdl.world_shade);
    /* Sandy/rocky river shore bed rim */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.00f, 0.0f, w + 0.85f, 0.06f, d + 0.85f, mul_color(0xFF9EA8B4u, wdl.world_shade), s->rock_tex_slot, 3.0f);
    /* v0.23.0 Lit TexNormVert water surface with GU_SPECULAR sunlight/moonlight gleam! */
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 wt = { p->pos.x, p->pos.y + 0.14f, p->pos.z };
    sceGumTranslate(&wt);
    sceGumRotateY(-p->yaw);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_LIGHTING);
    sceGuSpecular(16.0f);
    sceGuLightColor(0, GU_SPECULAR, 0xFFE6F0F8u);
    float hw = w * 0.5f, hd = d * 0.5f;
    float rip = fnv_vfpu_sinf(s->time_sec * 1.9f) * 14.0f;
    int8_t wnx = (int8_t)rip;
    TexNormVert *wv = (TexNormVert *)sceGuGetMemory(6u * sizeof(TexNormVert));
    wv[0] = (TexNormVert){ 0.0f, 0.0f, deep_c, wnx, 125, 0, 0, -hw, 0.0f, -hd };
    wv[1] = (TexNormVert){ 0.0f, 1.0f, deep_c, wnx, 125, 0, 0, -hw, 0.0f,  hd };
    wv[2] = (TexNormVert){ 1.0f, 1.0f, deep_c, wnx, 125, 0, 0,  hw, 0.0f,  hd };
    wv[3] = (TexNormVert){ 0.0f, 0.0f, deep_c, wnx, 125, 0, 0, -hw, 0.0f, -hd };
    wv[4] = (TexNormVert){ 1.0f, 1.0f, deep_c, wnx, 125, 0, 0,  hw, 0.0f,  hd };
    wv[5] = (TexNormVert){ 1.0f, 0.0f, deep_c, wnx, 125, 0, 0,  hw, 0.0f, -hd };
    sceGumDrawArray(GU_TRIANGLES,
                    GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                    GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    6, 0, wv);
    sceGuLightColor(0, GU_SPECULAR, 0x00000000u);
    sceGuDisable(GU_LIGHTING);
    /* Animated sunlit water ripples drifting across surface */
    for (int ri = -2; ri <= 2; ri++) {
        float drift = fmodf(s->time_sec * 0.65f + (float)(ri + 2) * 0.9f, d * 0.78f) - d * 0.39f;
        float rx_off = (float)ri * (w * 0.17f);
        draw_sub_box(p->pos, p->yaw, rx_off, 0.145f, drift, w * 0.16f, 0.015f, 0.18f, foam_c);
    }
}

/* Rustic Wooden Sorrows Footbridge spanning Zion Canyon's Virgin River */
static void draw_zion_footbridge(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, d = p->scale.z;
    int wtex = s->world_tex_slot;
    uint32_t plank_c = 0xFF9CB2C8u;
    uint32_t rail_c  = 0xFF788EA4u;
    /* Stone shore abutments + arched timber deck */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, -d * 0.48f, w + 0.4f, 0.36f, 0.65f, 0xFF8CA4C4u, s->rock_tex_slot, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f,  d * 0.48f, w + 0.4f, 0.36f, 0.65f, 0xFF8CA4C4u, s->rock_tex_slot, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.24f, 0.0f, w, 0.16f, d, plank_c, wtex, 2.5f);
    /* Timber side posts & handrails */
    for (int pz = -2; pz <= 2; pz++) {
        float z = (float)pz * (d * 0.22f);
        draw_sub_tex_box(p->pos, p->yaw, -w * 0.46f, 0.38f, z, 0.14f, 0.88f, 0.14f, rail_c, wtex, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw,  w * 0.46f, 0.38f, z, 0.14f, 0.88f, 0.14f, rail_c, wtex, 1.0f);
    }
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.46f, 1.18f, 0.0f, 0.14f, 0.12f, d * 0.94f, rail_c, wtex, 2.0f);
    draw_sub_tex_box(p->pos, p->yaw,  w * 0.46f, 1.18f, 0.0f, 0.14f, 0.12f, d * 0.94f, rail_c, wtex, 2.0f);
}

/* Lush Multi-Tiered Honest Hearts Zion Canyon Pine Tree */
static void draw_zion_pine(const EngineState *s, const WorldProp *p) {
    float h = (p->scale.y > 1.5f) ? p->scale.y : 4.2f;
    int wtex = s->world_tex_slot;
    int ctex = s->cactus_tex_slot;
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.38f, h * 0.42f, 0.38f, 0xFF6A7E92u, wtex, 1.2f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.28f, 0.0f, 2.35f, h * 0.28f, 2.35f, 0xFF66B470u, ctex, 2.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.52f, 0.0f, 1.75f, h * 0.26f, 1.75f, 0xFF72C27Cu, ctex, 1.8f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.74f, 0.0f, 1.05f, h * 0.24f, 1.05f, 0xFF82D28Cu, ctex, 1.4f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.94f, 0.0f, 0.42f, h * 0.14f, 0.42f, 0xFF90DC98u, ctex, 1.0f);
}

/* New Vegas Strip Desert Fan-Palm Tree */
static void draw_strip_palm(const EngineState *s, const WorldProp *p) {
    float h = (p->scale.y > 2.0f) ? p->scale.y : 4.8f;
    int wtex = s->world_tex_slot;
    int ctex = s->cactus_tex_slot;
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.32f, h, 0.32f, 0xFF8E9EACu, wtex, 2.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h - 0.25f, 0.0f, 2.65f, 0.26f, 0.55f, 0xFF70BA78u, ctex, 1.4f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h - 0.25f, 0.0f, 0.55f, 0.26f, 2.65f, 0xFF70BA78u, ctex, 1.4f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 0.02f, 0.0f, 1.65f, 0.32f, 1.65f, 0xFF84CA8Cu, ctex, 1.2f);
}

/* Iconic Art-Deco New Vegas Strip Casino (The Tops, Gomorrah, Vikki & Vance — NEVER wooden shacks!) */
static void draw_strip_casino(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    int is_gom = (p->label[0] && strstr(p->label, "GOMORRAH") != NULL);
    int is_vv  = (p->label[0] && strstr(p->label, "VIKKI") != NULL);
    int ptex = s->plaster_tex_slot;
    int mtex = s->metal_tex_slot;

    uint32_t wall_c = is_gom ? 0xFF6E5088u : (is_vv ? 0xFF7A6A9Cu : 0xFFC2C8CEu);
    uint32_t trim_c = is_gom ? 0xFF44305Au : (is_vv ? 0xFF52446Cu : 0xFF3E4852u);
    uint32_t neon_a = is_gom ? 0xFF6858FFu : (is_vv ? 0xFF42B6FFu : 0xFF42D8FFu);
    uint32_t neon_b = is_gom ? 0xFFE868FFu : (is_vv ? 0xFF4848FFu : 0xFF68F0FFu);
    int pulse = (((int)(s->time_sec * 3.0f)) & 1);

    /* Marble plinth + main Art-Deco tower body + stepped penthouse crown */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w + 0.5f, 0.42f, d + 0.5f, 0xFF9EA6B0u, s->rock_tex_slot, 2.0f);
    draw_textured_box_uv((Vec3){ p->pos.x, p->pos.y + 0.40f, p->pos.z }, (Vec3){ w, h - 0.40f, d }, p->yaw, wall_c, ptex, 2.4f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h, 0.0f, w * 0.78f, 1.15f, d * 0.78f, mul_color(wall_c, 0.92f), ptex, 1.8f);
    /* Fluted Art-Deco corner & front pilasters */
    for (int px = -1; px <= 1; px += 2) {
        draw_sub_tex_box(p->pos, p->yaw, (float)px * w * 0.48f, 0.40f, d * 0.50f, 0.46f, h + 0.35f, 0.46f, trim_c, mtex, 1.4f);
        draw_sub_box(p->pos, p->yaw, (float)px * w * 0.48f, 0.60f, d * 0.53f, 0.10f, h - 0.40f, 0.08f, pulse ? neon_a : neon_b);
    }
    /* Illuminated upper casino hotel window grid */
    for (int wy = 0; wy < 2; wy++) {
        for (int wx = -1; wx <= 1; wx++) {
            draw_sub_box(p->pos, p->yaw, (float)wx * (w * 0.24f), h * 0.50f + (float)wy * 1.25f, d * 0.51f, 1.15f, 0.78f, 0.06f, 0xFF88DCFFu);
        }
    }
    /* Glowing Golden Porte-Cochere Entrance Canopy + Vertical Neon Sign Pylon! */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 2.75f, d * 0.50f + 1.15f, w * 0.62f, 0.34f, 2.35f, trim_c, mtex, 1.5f);
    draw_sub_box(p->pos, p->yaw, 0.0f, 2.70f, d * 0.50f + 1.15f, w * 0.56f, 0.08f, 2.15f, 0xFF88E8FFu);
    draw_sub_box(p->pos, p->yaw, 0.0f, 3.09f, d * 0.50f + 2.30f, w * 0.60f, 0.14f, 0.12f, neon_a);
    /* Towering Vertical Strip Neon Marquee Pylon */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h + 0.85f, d * 0.42f, 1.45f, 3.85f, 0.52f, trim_c, mtex, 1.2f);
    draw_sub_box(p->pos, p->yaw, 0.0f, h + 1.15f, d * 0.46f, 1.15f, 3.25f, 0.12f, pulse ? neon_b : neon_a);
    draw_sub_box(p->pos, p->yaw, 0.0f, h + 4.70f, d * 0.42f, 0.24f, 1.45f, 0.24f, 0xFFFFFFFFu);
}

/* Iconic Art-Deco Hoover Dam Crest, Buttress Ribs, Winged Figures of the Republic & NCR/Legion Banners! */
static void draw_hoover_dam_monument(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    int ptex = s->plaster_tex_slot;
    int mtex = s->metal_tex_slot;
    /* Sweeping concrete dam wall + roadway parapet + fluted Art-Deco buttresses */
    draw_textured_box_uv(p->pos, (Vec3){ w, h, d }, p->yaw, 0xFFD4DADCu, ptex, 3.5f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h, 0.0f, w + 0.4f, 0.65f, d + 0.55f, 0xFFC2C8CCu, ptex, 3.0f);
    for (int bi = -3; bi <= 3; bi++) {
        float bx = (float)bi * (w * 0.135f);
        draw_sub_tex_box(p->pos, p->yaw, bx, 0.0f, d * 0.52f, 0.95f, h + 0.85f, 0.65f, 0xFFB8C0C6u, ptex, 2.0f);
    }
    /* Twin Bronze Winged Figures of the Republic Pedestal Statues flanking crest */
    for (int side = -1; side <= 1; side += 2) {
        float sx = (float)side * 4.4f;
        draw_sub_tex_box(p->pos, p->yaw, sx, 0.0f, d * 0.55f + 1.2f, 1.85f, 1.45f, 1.45f, 0xFFA4AAB0u, s->rock_tex_slot, 1.2f);
        draw_sub_tex_box(p->pos, p->yaw, sx, 1.45f, d * 0.55f + 1.2f, 0.55f, 2.65f, 0.55f, 0xFF426A8Eu, mtex, 1.0f);
        draw_sub_box(p->pos, p->yaw, sx, 2.45f, d * 0.55f + 1.05f, 1.95f, 1.85f, 0.14f, 0xFF4E78A0u);
    }
    /* NCR (West) & Legion (East) Battle Banners + Floodlights */
    draw_sub_box(p->pos, p->yaw, -7.2f, 0.0f, d * 0.55f + 0.8f, 0.12f, 5.2f, 0.12f, 0xFF88929Au);
    draw_sub_box(p->pos, p->yaw, -6.4f, 3.6f, d * 0.55f + 0.8f, 1.55f, 1.15f, 0.06f, 0xFF56B2D8u);
    draw_sub_box(p->pos, p->yaw,  7.2f, 0.0f, d * 0.55f + 0.8f, 0.12f, 5.2f, 0.12f, 0xFF88929Au);
    draw_sub_box(p->pos, p->yaw,  6.4f, 3.6f, d * 0.55f + 0.8f, 1.55f, 1.15f, 0.06f, 0xFF3434C0u);
}

/* Iconic Novac Dinky the T-Rex Snarling Open Jaw Balcony & Glowing Eyes */
static void draw_dinky_mouth(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    int ctex = s->cactus_tex_slot;
    /* Upper snout & skull + glowing amber eyes */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.45f, 0.0f, w, h * 0.55f, d, 0xFF9ED49Cu, ctex, 1.4f);
    draw_sub_box(p->pos, p->yaw, -w * 0.48f, h * 0.72f, -d * 0.12f, 0.18f, 0.34f, 0.34f, 0xFF55E0FFu);
    draw_sub_box(p->pos, p->yaw,  w * 0.48f, h * 0.72f, -d * 0.12f, 0.18f, 0.34f, 0.34f, 0xFF55E0FFu);
    /* Lower jaw balcony floor + dark open sniper interior */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.15f, w * 0.92f, h * 0.24f, d * 0.95f, 0xFF84BA82u, ctex, 1.2f);
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.24f, -0.35f, w * 0.72f, h * 0.26f, d * 0.58f, 0xFF1A221Cu);
    /* Crisp white concrete T-Rex teeth lining the jaw! */
    for (int ti = -2; ti <= 2; ti++) {
        float tx = (float)ti * (w * 0.18f);
        draw_sub_box(p->pos, p->yaw, tx, h * 0.34f, d * 0.46f, 0.14f, 0.24f, 0.12f, 0xFFF0ECE2u);
        draw_sub_box(p->pos, p->yaw, tx, h * 0.18f, d * 0.46f, 0.14f, 0.18f, 0.12f, 0xFFF0ECE2u);
    }
}

/*
 * v0.18.0 Dead Money Spanish Mediterranean Sierra Madre Architecture:
 * Villa Courtyard Fountain, Terracotta Colonnade Arcade, Belfry Bell Tower & Looming Crimson Casino!
 */
static void draw_sierra_villa_arch(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    int ptex = s->plaster_tex_slot;
    int rtex = s->rock_tex_slot;
    int mtex = s->metal_tex_slot;
    uint32_t stucco = 0xFF72668Cu; /* Weathered Mediterranean terracotta stucco under red Cloud */
    uint32_t tile_c = 0xFF423A78u; /* Dark crimson clay barrel-tile eaves */
    uint32_t iron_c = 0xFF28262Eu;

    if (p->label[0] && strstr(p->label, "FOUNTAIN")) {
        /* Multi-Tiered Stone Villa Piazza Courtyard Fountain with dark Cloud water basin! */
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w, 0.58f, d, 0xFF8C8494u, rtex, 2.0f);
        draw_sub_box(p->pos, p->yaw, 0.0f, 0.54f, 0.0f, w * 0.82f, 0.08f, d * 0.82f, 0xFF482C46u);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.58f, 0.0f, 0.82f, 1.35f, 0.82f, 0xFF9A90A0u, rtex, 1.2f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 1.65f, 0.0f, 2.10f, 0.28f, 2.10f, 0xFF8C8494u, rtex, 1.4f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 1.92f, 0.0f, 0.52f, 0.78f, 0.52f, 0xFFA49AA8u, rtex, 1.0f);
        draw_sub_box(p->pos, p->yaw, 0.0f, 2.68f, 0.0f, 0.26f, 0.34f, 0.26f, 0xFF55C4FFu);
        return;
    }
    if (p->label[0] && strstr(p->label, "BELL TOWER")) {
        /* Crumbling Spanish Villa Belfry Tower with open bell arches & hanging bronze bell! */
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w, h * 0.68f, d, stucco, ptex, 2.2f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.68f, 0.0f, w + 0.45f, 0.28f, d + 0.45f, tile_c, rtex, 1.8f);
        /* 4 open belfry corner piers + hanging bronze bell + pyramidal tile spire */
        for (int sx = -1; sx <= 1; sx += 2) {
            for (int sz = -1; sz <= 1; sz += 2) {
                draw_sub_tex_box(p->pos, p->yaw, (float)sx * w * 0.38f, h * 0.70f, (float)sz * d * 0.38f, 0.58f, h * 0.26f, 0.58f, stucco, ptex, 1.0f);
            }
        }
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.76f, 0.0f, 1.05f, 1.25f, 1.05f, 0xFF426A8Eu, mtex, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.96f, 0.0f, w + 0.35f, 0.65f, d + 0.35f, tile_c, s->roof_tex_slot, 1.8f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 1.02f, 0.0f, w * 0.55f, 1.15f, d * 0.55f, tile_c, s->roof_tex_slot, 1.2f);
        return;
    }
    if (p->label[0] && strstr(p->label, "CASINO")) {
        /* Looming Glowing Crimson Sierra Madre Casino & Resort Spire in the Cloud! */
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w, h * 0.72f, d, 0xFF564468u, ptex, 2.8f);
        draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.72f, 0.0f, w * 0.52f, h * 0.36f, d * 0.58f, 0xFF664E7Au, ptex, 2.0f);
        draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.56f, d * 0.52f, w * 0.78f, 1.15f, 0.24f, 0xFF3E44F8u);
        draw_sub_box(p->pos, p->yaw, 0.0f, h * 1.08f, 0.0f, 0.55f, 4.5f, 0.55f, 0xFF5860FFu);
        return;
    }
    /* Spanish Mediterranean Villa Colonnade Arcade + Wrought-Iron Balcony + Clay Barrel-Tile Roof */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, -d * 0.14f, w, h, d * 0.72f, stucco, ptex, 2.2f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h, 0.0f, w + 0.65f, 0.42f, d + 0.65f, tile_c, s->roof_tex_slot, 2.4f);
    /* Arched colonnade columns along front walkway */
    for (int ci = -1; ci <= 1; ci++) {
        draw_sub_tex_box(p->pos, p->yaw, (float)ci * (w * 0.38f), 0.0f, d * 0.44f, 0.48f, h * 0.58f, 0.48f, 0xFF8C7E9Cu, rtex, 1.2f);
    }
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.54f, d * 0.44f, w, 0.42f, 0.52f, stucco, ptex, 1.8f);
    /* Wrought-iron upper balcony railing & glowing amber Villa windows */
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.62f, d * 0.50f, w * 0.86f, 0.58f, 0.08f, iron_c);
    draw_sub_box(p->pos, p->yaw, -w * 0.24f, h * 0.66f, d * 0.24f, 1.15f, 1.20f, 0.08f, 0xFF568AE0u);
    draw_sub_box(p->pos, p->yaw,  w * 0.24f, h * 0.66f, d * 0.24f, 1.15f, 1.20f, 0.08f, 0xFF568AE0u);
}

/* v0.18.0 Honest Hearts Sorrows Tribal Teepee Camp & Crackling Campfire */
static void draw_tribal_camp(const EngineState *s, const WorldProp *p) {
    int ftex = s->fabric_tex_slot;
    int wtex = s->world_tex_slot;
    const float tx[3] = { -2.4f, 2.4f, 0.0f };
    const float tz[3] = { -0.8f, -0.8f, -3.2f };
    for (int i = 0; i < 3; i++) {
        /* Stepped conical canvas teepee + ochre tribal stripe + crossed lodgepole tips */
        draw_sub_tex_box(p->pos, p->yaw, tx[i], 0.0f,  tz[i], 2.55f, 1.15f, 2.55f, 0xFFD8D0BEu, ftex, 1.6f);
        draw_sub_box(p->pos, p->yaw,     tx[i], 0.52f, tz[i], 2.60f, 0.24f, 2.60f, 0xFF4262A8u);
        draw_sub_tex_box(p->pos, p->yaw, tx[i], 1.12f, tz[i], 1.72f, 1.15f, 1.72f, 0xFFE2DAC8u, ftex, 1.2f);
        draw_sub_tex_box(p->pos, p->yaw, tx[i], 2.24f, tz[i], 0.88f, 0.92f, 0.88f, 0xFFD4CCB8u, ftex, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw, tx[i], 3.00f, tz[i], 0.22f, 0.85f, 0.22f, 0xFF72869Cu, wtex, 1.0f);
        /* Dark entrance flap */
        draw_sub_box(p->pos, p->yaw, tx[i], 0.02f, tz[i] + 1.29f, 0.72f, 1.28f, 0.08f, 0xFF221E1Au);
    }
    /* Warm central Sorrows campfire */
    draw_sub_box(p->pos, p->yaw, 0.0f, 0.08f, 1.2f, 0.95f, 0.18f, 0.95f, 0xFF7A746Cu);
    draw_sub_box(p->pos, p->yaw, 0.0f, 0.22f, 1.2f, 0.36f, 0.46f + 0.10f * sinf(s->time_sec * 10.0f), 0.36f, 0xFF3896FFu);
}

/* v0.18.0 Old World Blues Futuristic Geodesic Think Tank Dome, Saturnite Energy Ring & Radar Dishes! */
static void draw_think_tank_dome(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    int mtex = s->metal_tex_slot;
    int ptex = s->plaster_tex_slot;
    uint32_t hull = 0xFFD4DCE4u;
    uint32_t rib  = 0xFF6E7E8Cu;
    uint32_t glow = (((int)(s->time_sec * 4.0f)) & 1) ? 0xFFF4B844u : 0xFFE888E0u;

    /* Heavy retro-atomic concrete base + stepped silver geodesic dome + glowing Saturnite ring! */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w, h * 0.40f, d, 0xFFA2AEBAu, mtex, 2.4f);
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.38f, 0.0f, w + 0.35f, 0.28f, d + 0.35f, glow);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.42f, 0.0f, w * 0.84f, h * 0.32f, d * 0.84f, hull, ptex, 2.0f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.72f, 0.0f, w * 0.56f, h * 0.26f, d * 0.56f, mul_color(hull, 1.06f), ptex, 1.6f);
    /* Glowing blue observatory viewport windows + central spire & twin parabolic radar dishes! */
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.14f, d * 0.51f, w * 0.64f, 1.35f, 0.10f, 0xFFF2CC58u);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.96f, 0.0f, 0.65f, 3.8f, 0.65f, rib, mtex, 1.5f);
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.96f + 3.6f, 0.0f, 1.35f, 1.35f, 1.35f, 0xFFF8D860u);
    for (int side = -1; side <= 1; side += 2) {
        draw_sub_tex_box(p->pos, p->yaw, (float)side * w * 0.40f, h * 0.62f, 0.0f, 0.38f, 2.2f, 0.38f, rib, mtex, 1.0f);
        draw_sub_tex_box(p->pos, p->yaw, (float)side * w * 0.40f, h * 0.62f + 1.8f, 0.45f, 2.15f, 2.15f, 0.38f, hull, mtex, 1.2f);
    }
}

/* v0.18.0 Lonesome Road Hopeville Missile Silo w/ Corrugated Steel & Cool Cyan/Green Strip Lights (hcnawbRdLoY t=74400s)! */
static void draw_hopeville_silo(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    int mtex = s->metal_tex_slot;
    int rtex = s->roof_tex_slot;
    /* Corrugated steel culvert base + blast door + upper gantry tower */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, w * 1.25f, h * 0.36f, d * 1.15f, 0xFF8C949Cu, rtex, 2.6f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.36f, 0.0f, w * 0.78f, h * 0.46f, d * 0.78f, 0xFF76808Au, mtex, 2.2f);
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, h * 0.82f, 0.0f, w * 0.52f, h * 0.22f, d * 0.52f, 0xFF66707Au, mtex, 1.6f);
    /* Armored steel circular blast door + red "LONESOME ROAD" hazard stripe + cool cyan/green floor strip lights! */
    draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.20f, d * 0.59f, 2.85f, 3.10f, 0.28f, 0xFF545C64u, mtex, 1.2f);
    draw_sub_box(p->pos, p->yaw, 0.0f, 3.45f, d * 0.60f, w * 0.85f, 0.32f, 0.12f, 0xFF3438C8u);
    draw_sub_box(p->pos, p->yaw, -w * 0.52f, 0.14f, d * 0.62f, 0.22f, 0.18f, 3.80f, 0xFFB8F878u);
    draw_sub_box(p->pos, p->yaw,  w * 0.52f, 0.14f, d * 0.62f, 0.22f, 0.18f, 3.80f, 0xFFB8F878u);
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 1.04f, 0.0f, 0.55f, 0.55f, 0.55f, 0xFF3848FFu);
}

/* v0.18.0 Lonesome Road Collapsed Concrete I-15 Highway Overpass & Ruined Bunker with Exposed Rebar */
static void draw_divide_ruins(const EngineState *s, const WorldProp *p) {
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    int ptex = s->plaster_tex_slot;
    int mtex = s->metal_tex_slot;
    /* Sheared concrete overpass piers + tilted fractured asphalt roadway deck */
    draw_sub_tex_box(p->pos, p->yaw, -w * 0.32f, 0.0f, 0.0f, 1.25f, h * 0.85f, 1.25f, 0xFF8C9298u, ptex, 1.8f);
    draw_sub_tex_box(p->pos, p->yaw,  w * 0.32f, 0.0f, 0.0f, 1.25f, h * 0.45f, 1.25f, 0xFF848A90u, ptex, 1.4f);
    draw_box_local((Vec3){ p->pos.x, p->pos.y + h * 0.62f, p->pos.z }, (Vec3){ w, 0.68f, d }, 0.22f, p->yaw, 0xFF727880u);
    /* Cracked asphalt top + protruding rusted rebar steel rods */
    draw_box_local((Vec3){ p->pos.x, p->pos.y + h * 0.88f, p->pos.z }, (Vec3){ w * 0.88f, 0.14f, d * 0.82f }, 0.22f, p->yaw, 0xFF3E4248u);
    for (int ri = -2; ri <= 2; ri++) {
        draw_sub_tex_box(p->pos, p->yaw, w * 0.52f, h * 0.42f + (float)ri * 0.10f, (float)ri * 0.45f, 1.25f, 0.08f, 0.08f, 0xFF566A82u, mtex, 1.0f);
    }
}

static void draw_furniture_prop(const EngineState *s, const WorldProp *p) {
    int wtex = s->world_tex_slot;
    int ftex = s->fabric_tex_slot;
    int mtex = s->metal_tex_slot;

    switch (p->style) {
        case 1: /* Doc Mitchell's Exam Bed (textured wood headboard + woven blanket + crisp mattress) */
            draw_sub_box(p->pos, p->yaw, -1.15f, 0.0f, -0.60f, 0.10f, 0.55f, 0.10f, 0xFF424A52u);
            draw_sub_box(p->pos, p->yaw,  1.15f, 0.0f, -0.60f, 0.10f, 0.55f, 0.10f, 0xFF424A52u);
            draw_sub_box(p->pos, p->yaw, -1.15f, 0.0f,  0.60f, 0.10f, 0.55f, 0.10f, 0xFF424A52u);
            draw_sub_box(p->pos, p->yaw,  1.15f, 0.0f,  0.60f, 0.10f, 0.55f, 0.10f, 0xFF424A52u);
            draw_sub_tex_box(p->pos, p->yaw, -1.22f, 0.35f, 0.0f, 0.12f, 0.85f, 1.38f, 0xFFA2B6C8u, wtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw,  0.0f,  0.48f, 0.0f, 2.42f, 0.24f, 1.32f, 0xFFE6E2DAu, ftex, 1.5f);
            draw_sub_tex_box(p->pos, p->yaw,  0.35f, 0.68f, 0.0f, 1.65f, 0.09f, 1.34f, 0xFF7CA488u, ftex, 1.5f);
            draw_sub_tex_box(p->pos, p->yaw, -0.82f, 0.72f, 0.0f, 0.46f, 0.16f, 0.86f, 0xFFF4F0E8u, ftex, 1.0f);
            break;
        case 2: /* Retro Vit-o-matic Vigor Tester Machine (textured wood cabinet + brushed steel top) */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f,  0.0f,  0.88f, 0.95f, 0.66f, 0xFF98AEC2u, wtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.95f, 0.06f, 0.92f, 0.16f, 0.74f, 0xFFB8C4CEu, mtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 1.10f,-0.04f, 0.84f, 0.86f, 0.52f, 0xFF7CA286u, mtex, 1.0f);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.24f, 0.23f, 0.62f, 0.44f, 0.06f, 0xFF182218u);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.28f, 0.25f, 0.52f, 0.34f, 0.04f, 0xFF55C6FFu);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.96f,-0.04f, 0.78f, 0.18f, 0.48f, 0xFF4270A2u);
            draw_sub_box(p->pos, p->yaw, 0.48f, 1.04f, 0.05f, 0.08f, 0.34f, 0.08f, 0xFF808890u);
            draw_sub_box(p->pos, p->yaw, 0.48f, 1.38f, 0.05f, 0.14f, 0.14f, 0.14f, 0xFF3838D8u);
            break;
        case 3: /* Doc's Medical Desk + Desk Lamp + Supplies */
            draw_sub_box(p->pos, p->yaw, -0.82f, 0.0f, -0.42f, 0.12f, 0.78f, 0.12f, 0xFF3C5068u);
            draw_sub_box(p->pos, p->yaw,  0.82f, 0.0f, -0.42f, 0.12f, 0.78f, 0.12f, 0xFF3C5068u);
            draw_sub_box(p->pos, p->yaw, -0.82f, 0.0f,  0.42f, 0.12f, 0.78f, 0.12f, 0xFF3C5068u);
            draw_sub_box(p->pos, p->yaw,  0.82f, 0.0f,  0.42f, 0.12f, 0.78f, 0.12f, 0xFF3C5068u);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.76f, 0.0f, 1.95f, 0.10f, 1.05f, 0xFFB8CCE0u, wtex, 1.5f);
            draw_sub_box(p->pos, p->yaw,  0.58f, 0.86f, -0.18f, 0.16f, 0.34f, 0.16f, 0xFF485A6Au);
            draw_sub_box(p->pos, p->yaw,  0.58f, 1.16f, -0.18f, 0.34f, 0.18f, 0.34f, 0xFF88DCFFu);
            draw_sub_box(p->pos, p->yaw, -0.35f, 0.86f,  0.05f, 0.38f, 0.04f, 0.28f, 0xFFD8D4CCu);
            break;
        case 4: /* Padded Mojave Couch (woven upholstery) */
            draw_sub_tex_box(p->pos, p->yaw,  0.0f,  0.0f,  0.0f,  2.10f, 0.44f, 0.92f, 0xFFA2B6C8u, ftex, 1.5f);
            draw_sub_tex_box(p->pos, p->yaw,  0.0f,  0.44f,-0.34f, 2.10f, 0.56f, 0.24f, 0xFF96AABCu, ftex, 1.5f);
            draw_sub_tex_box(p->pos, p->yaw, -0.96f, 0.42f, 0.0f,  0.22f, 0.34f, 0.90f, 0xFF8C9EB0u, ftex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw,  0.96f, 0.42f, 0.0f,  0.22f, 0.34f, 0.90f, 0xFF8C9EB0u, ftex, 1.0f);
            break;
        case 5: /* Medical Shelf / Bookshelf */
            draw_sub_tex_box(p->pos, p->yaw,  0.0f, 0.0f, -0.22f, 1.65f, 2.05f, 0.12f, 0xFF90A4B8u, wtex, 1.5f);
            draw_sub_tex_box(p->pos, p->yaw, -0.78f,0.0f,  0.0f,  0.12f, 2.05f, 0.52f, 0xFFA2B6C8u, wtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw,  0.78f,0.0f,  0.0f,  0.12f, 2.05f, 0.52f, 0xFFA2B6C8u, wtex, 1.0f);
            for (int sh = 0; sh < 4; sh++) {
                float sy = 0.35f + (float)sh * 0.52f;
                draw_sub_tex_box(p->pos, p->yaw, 0.0f, sy, 0.0f, 1.56f, 0.08f, 0.48f, 0xFFB0C4D8u, wtex, 1.0f);
                if (sh < 3) {
                    draw_sub_box(p->pos, p->yaw, -0.40f, sy + 0.08f, 0.02f, 0.26f, 0.26f, 0.22f, 0xFF4A72A2u);
                    draw_sub_box(p->pos, p->yaw,  0.25f, sy + 0.08f, 0.02f, 0.36f, 0.22f, 0.22f, 0xFF52825Eu);
                }
            }
            break;
        case 6: /* Prospector Saloon Bar Counter + Barstools */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, p->scale.x, 1.02f, p->scale.z, 0xFFA2B8CEu, wtex, 2.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 1.02f, 0.0f, p->scale.x + 0.22f, 0.12f, p->scale.z + 0.24f, 0xFFC0D4E6u, wtex, 2.0f);
            for (int st = -2; st <= 2; st++) {
                float sx = (float)st * 1.15f;
                draw_sub_box(p->pos, p->yaw, sx, 0.0f, 0.92f, 0.12f, 0.68f, 0.12f, 0xFF5A646Eu);
                draw_sub_box(p->pos, p->yaw, sx, 0.68f, 0.92f, 0.42f, 0.10f, 0.42f, 0xFF3E4484u);
            }
            break;
        case 7: /* Green-Felt Poker Table + 2 Chairs */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.34f, 0.78f, 0.34f, 0xFF384E68u);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.78f, 0.0f, 1.56f, 0.12f, 1.56f, 0xFFB0C4D8u, wtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.89f, 0.0f, 1.32f, 0.04f, 1.32f, 0xFF56B064u, ftex, 1.5f);
            draw_sub_box(p->pos, p->yaw, -1.05f, 0.0f, 0.0f, 0.46f, 0.46f, 0.46f, 0xFF3E526Au);
            draw_sub_box(p->pos, p->yaw,  1.05f, 0.0f, 0.0f, 0.46f, 0.46f, 0.46f, 0xFF3E526Au);
            break;
        case 8: /* Glowing Retro Jukebox */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 1.05f, 1.75f, 0.72f, 0xFF98B0CCu, wtex, 1.0f);
            draw_sub_box(p->pos, p->yaw, -0.48f, 0.18f, 0.35f, 0.12f, 1.42f, 0.10f, 0xFF55C6FFu);
            draw_sub_box(p->pos, p->yaw,  0.48f, 0.18f, 0.35f, 0.12f, 1.42f, 0.10f, 0xFF55C6FFu);
            draw_sub_box(p->pos, p->yaw,  0.0f,  0.30f, 0.35f, 0.72f, 0.64f, 0.08f, 0xFF4284B8u);
            draw_sub_box(p->pos, p->yaw,  0.0f,  1.12f, 0.35f, 0.68f, 0.44f, 0.08f, 0xFF88F0FFu);
            break;
        case 9: /* Vikki & Vance Vintage 1930s Sedan on Plinth */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 4.6f, 0.24f, 2.5f, 0xFF886EA8u, ftex, 2.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.42f, 0.0f, 3.8f, 0.62f, 1.65f, 0xFF6878C0u, mtex, 1.5f);
            draw_sub_tex_box(p->pos, p->yaw,-0.25f,1.04f, 0.0f, 2.05f, 0.62f, 1.48f, 0xFF5A6AB0u, mtex, 1.0f);
            draw_sub_box(p->pos, p->yaw, 0.78f,1.08f, 0.0f, 0.08f, 0.48f, 1.30f, 0xFF90B8C8u);
            draw_sub_box(p->pos, p->yaw,-1.25f,0.22f,-0.82f, 0.62f, 0.62f, 0.24f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw, 1.25f,0.22f,-0.82f, 0.62f, 0.62f, 0.24f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw,-1.25f,0.22f, 0.82f, 0.62f, 0.62f, 0.24f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw, 1.25f,0.22f, 0.82f, 0.62f, 0.62f, 0.24f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw, 1.92f,0.58f,-0.52f, 0.14f, 0.18f, 0.18f, 0xFF88E0FFu);
            draw_sub_box(p->pos, p->yaw, 1.92f,0.58f, 0.52f, 0.14f, 0.18f, 0.18f, 0xFF88E0FFu);
            break;
        case 10: /* Casino Slot Machine Bank */
            for (int m = -1; m <= 1; m++) {
                float mz = (float)m * 1.15f;
                draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, mz, 0.92f, 1.72f, 0.88f, 0xFFB0C0CEu, mtex, 1.0f);
                draw_sub_box(p->pos, p->yaw, 0.46f, 0.92f, mz, 0.08f, 0.46f, 0.64f, 0xFF88E6FFu);
                draw_sub_box(p->pos, p->yaw,-0.46f, 0.92f, mz, 0.08f, 0.46f, 0.64f, 0xFF88E6FFu);
            }
            break;
        case 11: /* Mr. House's Towering Lucky 38 Emerald CRT Monitor */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 3.8f, 0.55f, 2.2f, 0xFF8A9CA4u, mtex, 1.5f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.55f, 0.0f, 2.9f, 2.85f, 1.1f, 0xFF98AEB6u, mtex, 1.5f);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.85f, 0.58f, 2.25f, 2.20f, 0.08f, 0xFF14341Eu);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.96f, 0.62f, 2.02f, 1.98f, 0.05f, 0xFF56E87Au);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.10f, 0.66f, 1.05f, 0.72f, 0.04f, 0xFF184824u);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.85f, 0.66f, 0.56f, 0.68f, 0.04f, 0xFF226032u);
            draw_sub_box(p->pos, p->yaw, 0.0f, 2.00f, 0.69f, 0.28f, 0.07f, 0.03f, 0xFF103018u);
            break;
        case 13: /* Woven Southwestern Floor Rug */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.015f, 0.0f, p->scale.x, 0.03f, p->scale.z, mul_color(p->color, 1.55f), ftex, 2.0f);
            break;
        case 15: /* The Aces Theater / King's School Stage + Crimson Curtain + Overhead Light Truss! */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, p->scale.x, 0.58f, p->scale.z, 0xFFAE9CC6u, ftex, 2.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.58f, -p->scale.z * 0.45f, p->scale.x * 0.94f, 2.95f, 0.22f, 0xFF4238A8u, ftex, 2.0f);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.58f, p->scale.z * 0.46f, p->scale.x * 0.90f, 0.14f, 0.14f, 0xFF70D8FFu);
            /* Overhead metal stage light truss + 3 spotlights (hcnawbRdLoY t=12000s!) */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 3.30f, p->scale.z * 0.34f, p->scale.x * 0.92f, 0.18f, 0.22f, 0xFF7A848Eu, mtex, 2.0f);
            for (int sp = -1; sp <= 1; sp++) {
                draw_sub_box(p->pos, p->yaw, (float)sp * (p->scale.x * 0.28f), 3.12f, p->scale.z * 0.34f, 0.24f, 0.18f, 0.24f, 0xFF98EEFFu);
            }
            break;
        case 16: /* Art-Deco Illuminated Casino Pillar */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 1.15f, 0.35f, 1.15f, 0xFFA2AEB6u, mtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.35f, 0.0f, 0.85f, 3.10f, 0.85f, mul_color(p->color, 1.5f), s->plaster_tex_slot, 1.5f);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.65f, 0.0f, 0.98f, 0.18f, 0.98f, 0xFF80EEFFu);
            draw_sub_box(p->pos, p->yaw, 0.0f, 3.40f, 0.0f, 1.20f, 0.35f, 1.20f, 0xFF55C4FFu);
            break;
        case 17: /* RobCo Industries Green CRT Terminal (Hacking Minigame!) */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.82f, 0.85f, 0.68f, 0xFF7A8C84u, mtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.85f, -0.06f, 0.72f, 0.56f, 0.54f, 0xFF667A72u, mtex, 1.0f);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.94f, 0.22f, 0.54f, 0.38f, 0.04f, p->looted ? 0xFF385038u : 0xFF60FF68u);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.84f, 0.26f, 0.62f, 0.06f, 0.20f, 0xFF323A38u);
            break;
        case 18: /* Mojave Survival Campfire (Stones + Crossed Logs + Glowing Flame!) */
            for (int ri = 0; ri < 6; ri++) {
                float a = (float)ri * 1.0472f;
                draw_sub_tex_box(p->pos, p->yaw, cosf(a) * 0.46f, 0.0f, sinf(a) * 0.46f, 0.26f, 0.20f, 0.26f, 0xFFBCA890u, s->rock_tex_slot, 1.0f);
            }
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.06f, 0.0f, 0.68f, 0.14f, 0.16f, 0xFF6C5038u, wtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.06f, 0.0f, 0.16f, 0.14f, 0.68f, 0xFF6C5038u, wtex, 1.0f);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.16f, 0.0f, 0.28f, 0.34f + 0.08f * sinf(s->time_sec * 9.0f), 0.28f, 0xFF3088FFu);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.24f, 0.0f, 0.16f, 0.24f + 0.06f * cosf(s->time_sec * 12.0f), 0.16f, 0xFF55E0FFu);
            break;
        case 19: /* Mojave Workbench (Timber Table + Steel Vise + Tool Board!) */
            draw_sub_tex_box(p->pos, p->yaw, -0.68f, 0.0f, 0.0f, 0.14f, 0.88f, 0.72f, 0xFF8C7258u, wtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw,  0.68f, 0.0f, 0.0f, 0.14f, 0.88f, 0.72f, 0xFF8C7258u, wtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw,  0.0f, 0.86f, 0.0f, 1.62f, 0.12f, 0.86f, 0xFFB09070u, wtex, 1.5f);
            draw_sub_tex_box(p->pos, p->yaw,  0.0f, 0.98f,-0.38f, 1.54f, 0.72f, 0.08f, 0xFF7A8892u, mtex, 1.5f);
            draw_sub_box(p->pos, p->yaw,  0.48f, 0.98f, 0.22f, 0.24f, 0.22f, 0.28f, 0xFF425468u);
            break;
        case 20: /* Reloading Bench (Brass Press + Powder Hopper + Ammo Trays!) */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 1.38f, 0.88f, 0.78f, 0xFF8C7056u, wtex, 1.2f);
            draw_sub_box(p->pos, p->yaw, -0.35f, 0.88f, 0.12f, 0.22f, 0.44f, 0.22f, 0xFF3E487Au);
            draw_sub_box(p->pos, p->yaw, -0.35f, 1.30f, 0.12f, 0.16f, 0.22f, 0.16f, 0xFF55C4FFu);
            draw_sub_box(p->pos, p->yaw,  0.32f, 0.88f, 0.05f, 0.36f, 0.20f, 0.26f, 0xFF3E6A44u);
            break;
        case 21: /* v0.17.0 Rusted Mojave Desert Wrecked 1950s Corvega (directly on sand, NO purple casino carpet!) */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.28f, 0.0f, 3.85f, 0.56f, 1.68f, 0xFF829AA4u, mtex, 1.6f);
            draw_sub_tex_box(p->pos, p->yaw, -0.28f, 0.82f, 0.0f, 1.92f, 0.52f, 1.46f, 0xFF728A96u, mtex, 1.2f);
            /* Broken windshield frame + rusted hood & chrome bumpers + flat black rubber tires */
            draw_sub_box(p->pos, p->yaw, 0.68f, 0.86f, 0.0f, 0.08f, 0.42f, 1.26f, 0xFF283034u);
            draw_sub_tex_box(p->pos, p->yaw, 1.35f, 0.80f, 0.0f, 0.92f, 0.08f, 1.42f, 0xFF6A7E92u, s->roof_tex_slot, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, 1.98f, 0.30f, 0.0f, 0.16f, 0.18f, 1.72f, 0xFF9AA4ACu, mtex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw,-1.98f, 0.30f, 0.0f, 0.16f, 0.18f, 1.72f, 0xFF9AA4ACu, mtex, 1.0f);
            draw_sub_box(p->pos, p->yaw,-1.20f, 0.04f,-0.82f, 0.60f, 0.54f, 0.22f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw, 1.20f, 0.04f,-0.82f, 0.60f, 0.54f, 0.22f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw,-1.20f, 0.04f, 0.82f, 0.60f, 0.54f, 0.22f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw, 1.20f, 0.04f, 0.82f, 0.60f, 0.54f, 0.22f, 0xFF1E2024u);
            break;
        case 22: /* Doc Mitchell Medical IV Stand + Wall First-Aid Cabinet + Clinic Stool */
            draw_sub_box(p->pos, p->yaw, -0.35f, 0.0f, 0.15f, 0.42f, 0.08f, 0.42f, 0xFF606A72u);
            draw_sub_box(p->pos, p->yaw, -0.35f, 0.06f, 0.15f, 0.06f, 1.92f, 0.06f, 0xFFB0BAC2u);
            draw_sub_box(p->pos, p->yaw, -0.35f, 1.94f, 0.15f, 0.44f, 0.05f, 0.05f, 0xFFB0BAC2u);
            draw_sub_box(p->pos, p->yaw, -0.50f, 1.66f, 0.15f, 0.14f, 0.24f, 0.10f, 0xFFE6F0F4u);
            draw_sub_tex_box(p->pos, p->yaw, 0.25f, 1.28f, -0.18f, 0.72f, 0.82f, 0.34f, 0xFFD0D8DCu, mtex, 1.0f);
            draw_sub_box(p->pos, p->yaw, 0.25f, 1.64f,  0.00f, 0.24f, 0.07f, 0.03f, 0xFF3438CCu);
            draw_sub_box(p->pos, p->yaw, 0.25f, 1.56f,  0.00f, 0.07f, 0.24f, 0.03f, 0xFF3438CCu);
            break;
        case 23: /* 1950s Retro Mojave Kitchen Counter, Sink & Enamel Stove */
            draw_sub_tex_box(p->pos, p->yaw, -0.55f, 0.0f, 0.0f, 1.48f, 0.88f, 0.78f, 0xFFA2B6C8u, wtex, 1.4f);
            draw_sub_tex_box(p->pos, p->yaw, -0.55f, 0.88f, 0.0f, 1.54f, 0.08f, 0.84f, 0xFFD4D8DCu, mtex, 1.2f);
            draw_sub_box(p->pos, p->yaw, -0.55f, 0.96f, -0.04f, 0.56f, 0.04f, 0.44f, 0xFF566068u);
            draw_sub_tex_box(p->pos, p->yaw,  0.72f, 0.0f, 0.0f, 0.96f, 0.94f, 0.80f, 0xFFD6DCDAu, mtex, 1.0f);
            draw_sub_box(p->pos, p->yaw,  0.72f, 0.24f, 0.41f, 0.68f, 0.46f, 0.04f, 0xFF282E34u);
            draw_sub_box(p->pos, p->yaw,  0.52f, 0.94f, -0.14f, 0.22f, 0.04f, 0.22f, 0xFF202226u);
            draw_sub_box(p->pos, p->yaw,  0.92f, 0.94f, -0.14f, 0.22f, 0.04f, 0.22f, 0xFF202226u);
            break;
        case 24: { /* Dead Money Wall-Mounted Bomb Collar Radio Speaker Box (pulsing red LED / green disabled!) */
            int blink = (((int)(s->time_sec * 6.0f)) & 1);
            uint32_t led = p->looted ? 0xFF55E870u : (blink ? 0xFF3434FFu : 0xFF28287Au);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.26f, 1.55f, 0.26f, 0xFF5C646Cu, mtex, 1.2f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 1.48f, 0.10f, 0.72f, 0.56f, 0.42f, 0xFF6E767Eu, mtex, 1.0f);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.56f, 0.32f, 0.52f, 0.32f, 0.04f, 0xFF22262Au);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.92f, 0.32f, 0.18f, 0.10f, 0.06f, led);
            break;
        }
        case 25: /* Sierra Madre Vault Pedestal stacked with 37 Shimmering Gold Bullion Bars! */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 1.68f, 0.86f, 1.18f, 0xFF56606Au, mtex, 1.4f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.86f, 0.0f, 1.76f, 0.10f, 1.26f, 0xFF727E88u, mtex, 1.2f);
            if (!p->looted) {
                for (int row = 0; row < 3; row++) {
                    for (int col = -2; col <= 2; col++) {
                        draw_sub_box(p->pos, p->yaw, (float)col * 0.28f, 0.96f + (float)row * 0.13f,
                                     (row == 2 ? 0.0f : ((row & 1) ? -0.18f : 0.18f)),
                                     0.22f, 0.11f, 0.48f, (row == 2) ? 0xFF58E2FFu : 0xFF40C4F4u);
                    }
                }
            }
            break;
        case 26: { /* Old World Blues Big MT Copper Nikola Tesla Coil Pylon w/ Crackling Plasma Arcs! */
            float h = (p->scale.y > 2.0f) ? p->scale.y : 8.0f;
            int zap = (((int)(s->time_sec * 10.0f + p->pos.x)) & 1);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 1.85f, 1.10f, 1.85f, 0xFF78828Cu, mtex, 1.4f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 1.10f, 0.0f, 0.62f, h - 1.60f, 0.62f, 0xFF6A84AAu, mtex, 2.0f);
            for (int r = 0; r < 4; r++) {
                float ry = 2.0f + (float)r * ((h - 3.2f) * 0.28f);
                float rw = 1.65f - (float)r * 0.18f;
                draw_sub_box(p->pos, p->yaw, 0.0f, ry, 0.0f, rw, 0.24f, rw, 0xFF4A78B8u);
            }
            /* Glowing top plasma toroid & animated lightning arcs! */
            draw_sub_box(p->pos, p->yaw, 0.0f, h - 0.55f, 0.0f, 1.55f, 0.65f, 1.55f, zap ? 0xFFF8D860u : 0xFFE888E8u);
            draw_sub_box(p->pos, p->yaw, zap ? 0.65f : -0.65f, h - 0.20f, 0.0f, 0.85f, 0.12f, 0.12f, 0xFFFFFFFFu);
            break;
        }
        case 27: { /* 1950s Big MT Atomic Mainframe Console Bank w/ Tape Reels & Cyan Oscilloscope (hcnawbRdLoY t=61200s!) */
            int blink = (((int)(s->time_sec * 5.0f + p->pos.x)) & 1);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 2.15f, 2.10f, 0.95f, 0xFF7C8894u, mtex, 1.6f);
            /* Twin upper magnetic tape reels */
            draw_sub_box(p->pos, p->yaw, -0.48f, 1.46f, 0.49f, 0.44f, 0.44f, 0.06f, 0xFF343A40u);
            draw_sub_box(p->pos, p->yaw,  0.48f, 1.46f, 0.49f, 0.44f, 0.44f, 0.06f, 0xFF343A40u);
            /* Glowing cyan oscilloscope screen + blinking retro status bulbs */
            draw_sub_box(p->pos, p->yaw, -0.42f, 0.86f, 0.49f, 0.68f, 0.42f, 0.04f, 0xFFF2D450u);
            draw_sub_box(p->pos, p->yaw,  0.42f, 0.98f, 0.49f, 0.16f, 0.12f, 0.04f, blink ? 0xFF42B6FFu : 0xFF4048FFu);
            draw_sub_box(p->pos, p->yaw,  0.66f, 0.98f, 0.49f, 0.16f, 0.12f, 0.04f, blink ? 0xFF60FF68u : 0xFF42B6FFu);
            break;
        }
        case 28: { /* Lonesome Road Half-Buried Unexploded ICBM Nuclear Warhead w/ Pulsing Armed Nosecone! */
            int pulse = (((int)(s->time_sec * 4.5f)) & 1);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 1.95f, 0.42f, 1.95f, 0xFF6E767Eu, s->rock_tex_slot, 1.5f);
            draw_box_local((Vec3){ p->pos.x, p->pos.y + 0.30f, p->pos.z }, (Vec3){ 0.88f, 2.25f, 0.88f }, 0.24f, p->yaw, p->looted ? 0xFF363A3Eu : 0xFF4C5E50u);
            /* Tail stabilizers & pulsing red-orange armed ICBM nosecone! */
            draw_box_local((Vec3){ p->pos.x, p->pos.y + 2.35f, p->pos.z + 0.50f }, (Vec3){ 0.64f, 0.62f, 0.64f }, 0.24f, p->yaw,
                           p->looted ? 0xFF282A2Eu : (pulse ? 0xFF3850FFu : 0xFF3890FFu));
            draw_sub_box(p->pos, p->yaw, -0.58f, 0.55f, 0.0f, 0.34f, 0.65f, 0.10f, 0xFF3C444Cu);
            draw_sub_box(p->pos, p->yaw,  0.58f, 0.55f, 0.0f, 0.34f, 0.65f, 0.10f, 0xFF3C444Cu);
            break;
        }
        case 29: /* Vintage 1950s "Radiation King" Tabletop Radio (hcnawbRdLoY t=1500s!) */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.46f, 0.30f, 0.26f, 0xFF728AA4u, wtex, 1.0f);
            draw_sub_box(p->pos, p->yaw, -0.09f, 0.06f, 0.135f, 0.20f, 0.18f, 0.02f, 0xFF5A6C7Eu);
            draw_sub_box(p->pos, p->yaw,  0.12f, 0.14f, 0.135f, 0.14f, 0.08f, 0.02f, 0xFF55C6FFu);
            break;
        case 30: /* Bright Red Glass-Front "FIRE HOSE" Wall Cabinet (hcnawbRdLoY t=1500s!) */
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.78f, 0.94f, 0.20f, 0xFF3038C8u, mtex, 1.0f);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.10f, 0.105f, 0.56f, 0.64f, 0.02f, 0xFF484E56u);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.22f, 0.12f, 0.36f, 0.36f, 0.02f, 0xFFD4CEBCu);
            break;
        case 31: /* Shimmering Turquoise Water Surface (Virgin River, Spring, Lake Mead, Colorado River) */
            draw_water_plane(s, p);
            break;
        case 32: /* Wooden Zion Canyon Footbridge */
            draw_zion_footbridge(s, p);
            break;
        default: {
            int tslot = (p->kind == 2) ? s->rock_tex_slot :
                        ((p->kind == 5) ? mtex :
                         ((p->kind == 1 || p->kind == 4) ? wtex : -1));
            if (tslot >= 0) {
                draw_textured_box_uv(p->pos, p->scale, p->yaw, mul_color(p->color, 1.45f), tslot, 1.5f);
            } else {
                draw_box_local(p->pos, p->scale, 0.0f, p->yaw, p->color);
            }
            if (p->kind == 7) {
                draw_box_local((Vec3){ p->pos.x, p->pos.y + p->scale.y + 0.06f, p->pos.z },
                               (Vec3){ p->scale.x * 0.90f, 0.14f, p->scale.z * 0.90f }, 0.0f, p->yaw, 0xFF80F0FFu);
            }
            break;
        }
    }
}

static void draw_pmdl_prop(const EngineState *s, const WorldProp *p, const LoadedModel *m) {
    if (!m->loaded || !m->verts || !m->indices) return;
    float cull_r = p->use_raw_scale ? (m->hdr.bounds_radius * FNV_GB_UNIT_SCALE * (p->raw_scale > 0.1f ? p->raw_scale : 1.0f) + 6.0f)
                                    : (p->scale.x + p->scale.z + 3.0f);
    if (!p->is_interior_shell && !sphere_in_frustum(s, p->pos, cull_r, s->in_interior ? 90.0f : 120.0f)) return;

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = { p->pos.x, p->pos.y, p->pos.z };
    sceGumTranslate(&t);

    if (p->use_raw_scale) {
        /* v0.22.0 True Gamebryo 1/70m World & Interior Kit Transform (ZERO box-squashing / recentering!) */
        float rs = (p->raw_scale > 0.05f && p->raw_scale < 20.0f) ? p->raw_scale : 1.0f;
        float sc_u = FNV_GB_UNIT_SCALE * rs;
        ScePspFVector3 sc = { sc_u, sc_u, sc_u };
        if (fabsf(p->yaw)   > 1e-4f) sceGumRotateY(p->yaw);
        if (fabsf(p->rot_x) > 1e-4f) sceGumRotateX(p->rot_x);
        if (fabsf(p->rot_z) > 1e-4f) sceGumRotateZ(p->rot_z);
        sceGumScale(&sc);
    } else {
        float m_ex = m->bounds_max[0] - m->bounds_min[0];
        float m_ey = m->bounds_max[1] - m->bounds_min[1];
        float m_ez = m->bounds_max[2] - m->bounds_min[2];
        if (m_ex < 1e-3f) m_ex = 1.0f;
        if (m_ey < 1e-3f) m_ey = 1.0f;
        if (m_ez < 1e-3f) m_ez = 1.0f;

        float sx = 1.0f, sy = 1.0f, sz = 1.0f;
        if (p->kind == 0) {
            float norm_xz = (p->scale.x + p->scale.z) / (m_ex + m_ez);
            float norm_y  = (p->scale.y * 1.15f) / m_ey;
            sx = norm_xz; sy = norm_y; sz = norm_xz;
        } else if (p->kind == 3) {
            float norm = (p->scale.y > 0.5f ? p->scale.y : 2.6f) / m_ey;
            sx = sy = sz = norm;
        } else if (p->kind == 7 || p->kind == 5) {
            float norm = fminf(p->scale.x / m_ex, fminf((p->scale.y > 0.4f ? p->scale.y : 1.0f) / m_ey, p->scale.z / m_ez));
            if (norm < 0.005f) norm = 0.015f;
            sx = sy = sz = norm;
        } else {
            float target_r = (p->scale.x + p->scale.z) * 0.38f;
            if (target_r < 0.7f) target_r = 0.7f;
            if (target_r > 2.1f) target_r = 2.1f;
            float norm = (m->hdr.bounds_radius > 0.1f) ? (target_r / m->hdr.bounds_radius) : 1.0f;
            sx = sy = sz = norm;
        }
        ScePspFVector3 sc = { sx, sy, sz };
        ScePspFVector3 pivot = { -m->hdr.bounds_center[0], -m->bounds_min[1], -m->hdr.bounds_center[2] };
        sceGumRotateY(p->yaw);
        sceGumScale(&sc);
        sceGumTranslate(&pivot);
    }

    sceGuEnable(GU_LIGHTING);
    sceGuColor((!p->use_raw_scale && p->kind == 2 && m->tex_slot < 0) ? 0xFFF2DEC2u : 0xFFFFFFFFu);

    if (m->submesh_count > 0) {
        /* True 16-Submesh Multi-Material Retail NIF Rendering w/ TXST, NiAlphaProperty & NiStencilProperty! */
        for (uint8_t si = 0; si < m->submesh_count; si++) {
            const FnvPspSubmesh *sm = &m->submeshes[si];
            if (sm->idx_count < 3 || sm->first_idx + sm->idx_count > m->hdr.index_count) continue;
            int slot = gfx_resolve_prop_submesh_tex(s, p, m, (int)si);
            int use_alpha = (m->submesh_alpha_mask16 & (1u << si)) ? 1 : 0;
            int dbl = (m->submesh_double_sided_mask & (1u << si)) ? 1 : 0;
            if (dbl) sceGuDisable(GU_CULL_FACE);
            else     sceGuEnable(GU_CULL_FACE);
            bind_tex_slot_ex(slot, use_alpha);
            if (m->flat_verts && m->submesh_flat_count[si] >= 3u &&
                m->submesh_flat_first[si] + m->submesh_flat_count[si] <= m->flat_vert_count) {
                sceGumDrawArray(GU_TRIANGLES,
                                GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                                GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                                (int)m->submesh_flat_count[si], NULL, m->flat_verts + m->submesh_flat_first[si]);
            } else {
                sceGumDrawArray(GU_TRIANGLES,
                                GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                                GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                                (int)sm->idx_count, m->indices + sm->first_idx, m->verts);
            }
        }
    } else {
        int use_slot = gfx_resolve_prop_submesh_tex(s, p, m, 0);
        int dbl = (m->submesh_double_sided_mask & 1u) ? 1 : 0;
        if (dbl) sceGuDisable(GU_CULL_FACE);
        else     sceGuEnable(GU_CULL_FACE);
        bind_tex_slot_ex(use_slot, m->has_alpha ? 1 : 0);
        if (m->flat_verts && m->flat_vert_count >= 3u) {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                            (int)m->flat_vert_count, NULL, m->flat_verts);
        } else {
            sceGumDrawArray(GU_TRIANGLES,
                            GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                            GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                            (int)m->hdr.index_count, m->indices, m->verts);
        }
    }
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
}

void engine_gfx_init(void) {
    void *fbp0 = (void *)0;
    void *fbp1 = (void *)(BUF_WIDTH * SCR_HEIGHT * 2);
    void *zbp  = (void *)(BUF_WIDTH * SCR_HEIGHT * 4);
    /* Query unlocked 4 MiB Slim/3000 hardware eDRAM (or safe 2 MiB fallback on PSP-1000 / PPSSPP!) */
    g_vram_total = me_get_edram_bytes();
    if (g_vram_total < 2u * 1024u * 1024u) g_vram_total = 2u * 1024u * 1024u;
    g_gu_buf_idx = 0;
    engine_gfx_reset_tex_cache();

    /* Flush any crt0 dirty .bss lines covering g_gu_list before uncached GU writes begin! */
    sceKernelDcacheWritebackInvalidateAll();

    sceGuInit();
    sceGuStart(GU_DIRECT, (void *)((uintptr_t)g_gu_list[0] | 0x40000000u));
    sceGuDrawBuffer(GU_PSM_5650, fbp0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, fbp1, BUF_WIDTH);
    sceGuDepthBuffer(zbp, BUF_WIDTH);
    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuFrontFace(GU_CCW);
    sceGuShadeModel(GU_SMOOTH);
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuEnable(GU_BLEND);
    sceGuFog(EXT_FOG_NEAR, EXT_FOG_FAR, 0xFF8AB4D8u);
    sceGuEnable(GU_FOG);

    ScePspFVector3 sun_dir = { 0.45f, 0.78f, 0.42f };
    sceGuAmbient(0xFFA8A098u);
    sceGuColorMaterial(GU_AMBIENT | GU_DIFFUSE);
    sceGuModelColor(0x00000000u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFE8EEF4u);
    sceGuSpecular(12.0f);
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &sun_dir);
    sceGuLightColor(0, GU_DIFFUSE, 0xFFFCEFE2u);
    sceGuLightColor(0, GU_SPECULAR, 0x00000000u);
    sceGuEnable(GU_LIGHT0);
    sceGuDisable(GU_LIGHTING);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

void engine_gfx_shutdown(void) {
    sceGuSync(0, 0);
    sceGuTerm();
}

/* Alternating Double-Buffered GU_DIRECT Display List Submit:
 * Uses uncached list alias + live GE stall-pointer streaming (overlaps CPU & GE within every frame
 * without GU_SEND context/cache-writeback black-screen hazards on real PSP or PPSSPP!). */
static void gfx_begin_frame_list(void) {
    sceGuStart(GU_DIRECT, (void *)((uintptr_t)g_gu_list[g_gu_buf_idx] | 0x40000000u));
}

static void gfx_submit_frame_list(void) {
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
    g_gu_buf_idx ^= 1;
}

void engine_gfx_draw_boot_frame(const char *stage_msg, int pct) {
    (void)stage_msg;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    g_boot_frame_calls++;
    g_last_boot_pct = pct;
    gfx_begin_frame_list();
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_BLEND);
    sceGuClearColor(0xFF101822u);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    /* Crisp Amber Pip-Boy boot bar so Frame 0 is ALWAYS visibly rendered before asset I/O! */
    typedef struct BootVert2D { uint32_t color; int16_t x, y, z; } BootVert2D;
    int bw = (320 * pct) / 100;
    BootVert2D *bg = (BootVert2D *)sceGuGetMemory(2 * sizeof(BootVert2D));
    bg[0] = (BootVert2D){ 0xFF1E2D3Du, 80, 130, 0 };
    bg[1] = (BootVert2D){ 0xFF1E2D3Du, 400, 142, 0 };
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, bg);
    if (bw > 0) {
        BootVert2D *fg = (BootVert2D *)sceGuGetMemory(2 * sizeof(BootVert2D));
        fg[0] = (BootVert2D){ 0xFF2CB4FFu, 82, 132, 0 };
        fg[1] = (BootVert2D){ 0xFF2CB4FFu, (int16_t)(82 + (bw > 316 ? 316 : bw)), 140, 0 };
        sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, fg);
    }
    sceGuEnable(GU_DEPTH_TEST);
    gfx_submit_frame_list();
}

void engine_gfx_draw_loading_frame(const EngineState *s, const char *stage_msg, int pct) {
    g_loading_frame_calls++;
    if (!s || s->ui_sprites.loading_count <= 0) {
        engine_gfx_draw_boot_frame(stage_msg, pct);
        return;
    }
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    int idx = (s->frame_count / 60) % s->ui_sprites.loading_count;
    const UiSpriteSlot *ls = &s->ui_sprites.loading[idx];
    int u1 = 0, v1 = 0;
    ui_calc_sprite_uv(ls->src_w, ls->src_h, ls->tex_w, ls->tex_h, &u1, &v1);

    gfx_begin_frame_list();
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_FOG);
    sceGuEnable(GU_BLEND);
    sceGuClearColor(0xFF0A0805u);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    ui_draw_sprite(ls->tex_slot, 0, 0, 480, 272, u1, v1, 0xFFFFFFFFu);

    typedef struct LoadVert2D { uint32_t color; int16_t x, y, z; } LoadVert2D;
    int bw = (320 * pct) / 100;
    LoadVert2D *bg = (LoadVert2D *)sceGuGetMemory(2 * sizeof(LoadVert2D));
    bg[0] = (LoadVert2D){ 0xCC100C08u, 80, 244, 0 };
    bg[1] = (LoadVert2D){ 0xCC100C08u, 400, 256, 0 };
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, bg);
    if (bw > 0) {
        LoadVert2D *fg = (LoadVert2D *)sceGuGetMemory(2 * sizeof(LoadVert2D));
        fg[0] = (LoadVert2D){ ui_theme_accent_color(s->cfg.hud_theme), 82, 246, 0 };
        fg[1] = (LoadVert2D){ ui_theme_accent_color(s->cfg.hud_theme), (int16_t)(82 + (bw > 316 ? 316 : bw)), 254, 0 };
        sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, fg);
    }
    sceGuEnable(GU_DEPTH_TEST);
    gfx_submit_frame_list();
}

/*
 * Iconic Live 3D Mojave Sunset Title Backdrop (v0.17.0):
 * Dramatic Mojave sunset desert + glowing distant New Vegas Strip & Lucky 38 skyline
 * + silhouetted NCR Veteran Ranger with glowing crimson riot-helmet lenses!
 */
static void draw_title_backdrop_3d(const EngineState *s) {
    float t = s->time_sec;
    uint32_t fog_c = 0xFF3A5284u;

    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuFog(22.0f, 118.0f, fog_c);
    sceGuClearColor(fog_c);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(52.0f, (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.35f, 160.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = { -0.55f + sinf(t * 0.24f) * 0.28f, 1.58f, 3.85f };
    ScePspFVector3 ctr = {  0.55f, 1.48f, -18.0f };
    ScePspFVector3 up  = {  0.0f, 1.0f, 0.0f };
    sceGumLookAt(&eye, &ctr, &up);

    /* Deep Mojave Crimson-Amber Sunset Sky Band + Mountain Range */
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_FOG);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    {
        ColorVert *sv = (ColorVert *)sceGuGetMemory(18 * sizeof(ColorVert));
        uint32_t hor = 0xFF4284ECu, mid = 0xFF4C5098u, zen = 0xFF301C34u, mtn = 0xFF2C263Cu;
        int si = 0;
        sv[si++] = (ColorVert){ hor, -120.0f, -12.0f, -95.0f };
        sv[si++] = (ColorVert){ hor,  120.0f, -12.0f, -95.0f };
        sv[si++] = (ColorVert){ mid,  120.0f,  26.0f, -95.0f };
        sv[si++] = (ColorVert){ hor, -120.0f, -12.0f, -95.0f };
        sv[si++] = (ColorVert){ mid,  120.0f,  26.0f, -95.0f };
        sv[si++] = (ColorVert){ mid, -120.0f,  26.0f, -95.0f };
        sv[si++] = (ColorVert){ mid, -120.0f,  26.0f, -95.0f };
        sv[si++] = (ColorVert){ mid,  120.0f,  26.0f, -95.0f };
        sv[si++] = (ColorVert){ zen,  120.0f,  72.0f, -95.0f };
        sv[si++] = (ColorVert){ mid, -120.0f,  26.0f, -95.0f };
        sv[si++] = (ColorVert){ zen,  120.0f,  72.0f, -95.0f };
        sv[si++] = (ColorVert){ zen, -120.0f,  72.0f, -95.0f };
        /* Distant Spring Mountain ridge silhouettes */
        sv[si++] = (ColorVert){ mtn, -110.0f, -2.0f, -86.0f };
        sv[si++] = (ColorVert){ mtn,   -8.0f, -2.0f, -86.0f };
        sv[si++] = (ColorVert){ mtn,  -52.0f, 17.5f, -86.0f };
        sv[si++] = (ColorVert){ mtn,   18.0f, -2.0f, -86.0f };
        sv[si++] = (ColorVert){ mtn,  112.0f, -2.0f, -86.0f };
        sv[si++] = (ColorVert){ mtn,   64.0f, 15.0f, -86.0f };
        sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, si, 0, sv);
    }
    /* Glowing Mojave setting sun low behind New Vegas skyline */
    draw_box_local((Vec3){ 12.0f, 11.5f, -82.0f }, (Vec3){ 10.5f, 10.5f, 1.0f }, 0.0f, 0.0f, 0xFF66B2FFu);
    draw_box_local((Vec3){ 12.0f, 12.6f, -81.0f }, (Vec3){  6.5f,  6.5f, 1.0f }, 0.0f, 0.0f, 0xFFCCF0FFu);

    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_FOG);

    /* Sweeping Sunlit Desert Floor + Highway Ribbon leading toward New Vegas */
    draw_textured_box_uv((Vec3){ 0.0f, -0.2f, -35.0f }, (Vec3){ 120.0f, 0.2f, 100.0f }, 0.0f, 0xFFC8A690u, s->ground_tex_slot, 12.0f);
    draw_textured_box_uv((Vec3){ 2.4f, -0.06f, -30.0f }, (Vec3){ 4.6f, 0.08f, 82.0f }, -0.08f, 0xFF888C92u, s->road_tex_slot, 8.0f);

    /* Iconic Distant New Vegas Strip & Glowing Lucky 38 Spire */
    draw_textured_box_uv((Vec3){ 6.5f, 0.0f, -56.0f }, (Vec3){ 3.2f, 19.5f, 3.2f }, 0.0f, 0xFF9098A6u, s->metal_tex_slot, 2.0f);
    draw_box_local((Vec3){ 6.5f, 16.2f, -56.0f }, (Vec3){ 8.8f, 1.8f, 8.8f }, 0.0f, t * 0.25f, 0xFF42B6FFu);
    draw_box_local((Vec3){ 6.5f, 19.5f, -56.0f }, (Vec3){ 0.8f, 7.5f, 0.8f }, 0.0f, 0.0f, 0xFF88D8FFu);
    draw_textured_box_uv((Vec3){ -2.5f, 0.0f, -52.0f }, (Vec3){ 6.4f, 10.5f, 4.5f }, 0.0f, 0xFF605060u, s->plaster_tex_slot, 2.0f);
    draw_box_local((Vec3){ -2.5f, 8.2f, -49.5f }, (Vec3){ 4.2f, 1.0f, 0.4f }, 0.0f, 0.0f, 0xFF48D4FFu);
    draw_textured_box_uv((Vec3){ 15.0f, 0.0f, -54.0f }, (Vec3){ 6.8f, 9.2f, 4.5f }, 0.0f, 0xFF5A425Cu, s->plaster_tex_slot, 2.0f);
    draw_box_local((Vec3){ 15.0f, 7.2f, -51.5f }, (Vec3){ 4.0f, 0.9f, 0.4f }, 0.0f, 0.0f, 0xFF5866FFu);

    /* Foreground Joshua Tree & Sandstone Outcrop framing the left horizon */
    WorldProp jt; memset(&jt, 0, sizeof(jt));
    jt.pos = (Vec3){ -6.5f, 0.0f, -12.0f }; jt.scale = (Vec3){ 0.5f, 3.1f, 0.5f }; jt.yaw = 0.4f;
    draw_joshua_tree(s, &jt);
    WorldProp rk; memset(&rk, 0, sizeof(rk));
    rk.pos = (Vec3){  9.5f, 0.0f, -14.0f }; rk.scale = (Vec3){ 4.2f, 2.5f, 3.6f }; rk.yaw = -0.3f;
    draw_rock_formation(s, &rk);

    /* Iconic NCR Veteran Ranger Silhouette Standing Guard with Duster Coat, Riot Helmet & Glowing Red Lenses! */
    ActorPose rp; memset(&rp, 0, sizeof(rp));
    rp.head_bob = sinf(t * 1.4f) * 0.012f;
    Vec3 rpos = { -1.25f, 0.0f, 0.55f };
    float ryaw = 2.86f;
    draw_box_local((Vec3){ rpos.x - 0.14f, 0.0f, rpos.z }, (Vec3){ 0.18f, 0.74f, 0.20f }, 0.0f, -ryaw, 0xFF28282Cu);
    draw_box_local((Vec3){ rpos.x + 0.14f, 0.0f, rpos.z }, (Vec3){ 0.18f, 0.74f, 0.20f }, 0.0f, -ryaw, 0xFF28282Cu);
    /* Sweeping Mojave Duster Coat + LAPD Ballistic Riot Chestplate */
    draw_textured_box_uv((Vec3){ rpos.x, 0.28f, rpos.z - 0.08f }, (Vec3){ 0.54f, 0.64f, 0.18f }, -ryaw, 0xFF6A7E94u, s->fabric_tex_slot, 1.2f);
    draw_textured_box_uv((Vec3){ rpos.x, 0.80f, rpos.z }, (Vec3){ 0.48f, 0.62f, 0.28f }, -ryaw, 0xFF424850u, s->metal_tex_slot, 1.0f);
    draw_box_local((Vec3){ rpos.x - 0.30f, 0.82f, rpos.z }, (Vec3){ 0.15f, 0.54f, 0.16f }, 0.0f, -ryaw, 0xFF465A70u);
    draw_box_local((Vec3){ rpos.x + 0.30f, 0.86f, rpos.z }, (Vec3){ 0.15f, 0.50f, 0.16f }, -0.58f, -ryaw, 0xFF465A70u);
    draw_character_head(s, NULL, rpos, ryaw, 1.40f, &rp, "NCR VETERAN RANGER", 0xFF9AC2E4u);
    draw_weapon_in_hand(s, rpos, ryaw, 0.0f, &rp, "ANTI-MATERIEL RIFLE", NULL, -1);

    sceGuEnable(GU_BLEND);
    engine_ui_draw_hud(s);
    gfx_submit_frame_list();
}

/*
 * 3D Cinematic Intro Cutscene Backdrop ("War. War never changes..." + Goodsprings Cemetery Ambush)
 */
static void draw_intro_cutscene_3d(const EngineState *s) {
    float t = s->intro_timer;
    uint32_t bg = (t < 6.0f) ? 0xFF2A1822u : ((t < 11.5f) ? 0xFF567498u : 0xFF141824u);
    if (t >= 19.6f && t < 20.15f) bg = 0xFFFFFFFFu; /* Muzzle flash! */

    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuFog(20.0f, 95.0f, bg);
    sceGuClearColor(bg);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(50.0f, (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.35f, 150.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = { sinf(t * 0.22f) * 1.6f, 2.4f, 10.0f - (t < 6.0f ? t * 0.55f : 0.0f) };
    ScePspFVector3 ctr = { 0.0f, 4.0f, -38.0f };
    if (t >= 11.5f) {
        /* Goodsprings Cemetery POV looking UP at Benny & two Great Khans from the shallow grave! */
        float zoom = (t - 11.5f) * 0.22f;
        if (zoom > 1.8f) zoom = 1.8f;
        eye.x = sinf(t * 0.4f) * 0.35f; eye.y = 0.85f; eye.z = 3.8f - zoom;
        ctr.x = 0.0f; ctr.y = 1.55f; ctr.z = 0.0f;
    }
    ScePspFVector3 up = { 0.0f, 1.0f, 0.0f };
    sceGumLookAt(&eye, &ctr, &up);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_FOG);

    if (t < 6.0f) {
        /* Scene 1 (v0.17.0): Panoramic Starlit Mojave Desert Vista + Distant Glowing Lucky 38 & Strip Skyline! */
        draw_textured_box_uv((Vec3){ 0.0f, -0.2f, -30.0f }, (Vec3){ 120.0f, 0.2f, 100.0f }, 0.0f, 0xFF887670u, s->ground_tex_slot, 12.0f);
        draw_textured_box_uv((Vec3){ 0.0f, -0.05f, -26.0f }, (Vec3){ 4.5f, 0.08f, 74.0f }, 0.0f, 0xFF70747Au, s->road_tex_slot, 8.0f);
        /* Distant glowing Lucky 38 tower & Strip casinos on the horizon (NOT giant foreground boxes!) */
        draw_textured_box_uv((Vec3){ 0.0f, 0.0f, -46.0f }, (Vec3){ 3.4f, 22.0f, 3.4f }, 0.0f, 0xFF909AA8u, s->metal_tex_slot, 2.0f);
        draw_box_local((Vec3){ 0.0f, 18.2f, -46.0f }, (Vec3){ 9.6f, 2.0f, 9.6f }, 0.0f, t * 0.30f, 0xFF42B6FFu);
        draw_box_local((Vec3){ 0.0f, 22.0f, -46.0f }, (Vec3){ 0.8f, 8.0f, 0.8f }, 0.0f, 0.0f, 0xFF98E0FFu);
        draw_textured_box_uv((Vec3){ -10.5f, 0.0f, -44.0f }, (Vec3){ 7.2f, 11.2f, 4.8f }, 0.0f, 0xFF68586Cu, s->plaster_tex_slot, 2.0f);
        draw_box_local((Vec3){ -10.5f, 8.6f, -41.4f }, (Vec3){ 4.8f, 1.1f, 0.3f }, 0.0f, 0.0f, 0xFF40D8FFu);
        draw_textured_box_uv((Vec3){  11.0f, 0.0f, -45.0f }, (Vec3){ 7.5f, 10.2f, 4.8f }, 0.0f, 0xFF62466Au, s->plaster_tex_slot, 2.0f);
        draw_box_local((Vec3){  11.0f, 7.8f, -42.4f }, (Vec3){ 4.6f, 1.0f, 0.3f }, 0.0f, 0.0f, 0xFF5566FFu);
        /* Foreground Mojave Joshua Trees & Sandstone Outcrops flanking I-15 */
        WorldProp jt1; memset(&jt1, 0, sizeof(jt1));
        jt1.pos = (Vec3){ -6.5f, 0.0f, -6.0f }; jt1.scale = (Vec3){ 0.5f, 3.0f, 0.5f };
        draw_joshua_tree(s, &jt1);
        jt1.pos = (Vec3){  7.2f, 0.0f, -9.5f }; jt1.scale = (Vec3){ 0.5f, 2.8f, 0.5f }; jt1.yaw = 1.2f;
        draw_joshua_tree(s, &jt1);
        /* Twinkling Mojave desert stars */
        for (int st = 0; st < 18; st++) {
            float sx = -32.0f + (float)((st * 19) % 64);
            float sy = 16.0f + (float)((st * 7) % 16);
            draw_box_local((Vec3){ sx, sy, -58.0f }, (Vec3){ 0.45f, 0.45f, 0.45f }, 0.0f, 0.0f, 0xFFE8EEF8u);
        }
    } else if (t < 11.5f) {
        /* Scene 2: Hoover Dam Monolith & Mojave Canyon */
        draw_textured_box_uv((Vec3){ 0.0f, -0.2f, -10.0f }, (Vec3){ 60.0f, 0.2f, 60.0f }, 0.0f, 0xFFB8A080u, s->ground_tex_slot, 8.0f);
        draw_textured_box_uv((Vec3){ 0.0f, 0.0f, -16.0f }, (Vec3){ 18.0f, 9.5f, 3.2f }, 0.0f, 0xFFC2C6C8u, s->plaster_tex_slot, 3.0f);
        draw_textured_box_uv((Vec3){ -5.0f, 0.0f, -14.0f }, (Vec3){ 2.2f, 11.5f, 2.2f }, 0.0f, 0xFF9EA6AAu, s->metal_tex_slot, 2.0f);
        draw_textured_box_uv((Vec3){  5.0f, 0.0f, -14.0f }, (Vec3){ 2.2f, 11.5f, 2.2f }, 0.0f, 0xFF9EA6AAu, s->metal_tex_slot, 2.0f);
        draw_textured_box_uv((Vec3){ -15.0f, 0.0f, -15.0f }, (Vec3){ 10.0f, 14.0f, 10.0f }, 0.2f, 0xFFC8A078u, s->rock_tex_slot, 2.0f);
        draw_textured_box_uv((Vec3){  15.0f, 0.0f, -15.0f }, (Vec3){ 10.0f, 14.0f, 10.0f }, -0.2f, 0xFFC8A078u, s->rock_tex_slot, 2.0f);
    } else {
        /* Scene 3 & 4: Goodsprings Cemetery at Night — Benny & 2 Great Khans over your grave! */
        draw_textured_box_uv((Vec3){ 0.0f, -0.1f, 0.0f }, (Vec3){ 34.0f, 0.2f, 34.0f }, 0.0f, 0xFF566070u, s->ground_tex_slot, 6.0f);
        /* Wooden crosses & water tower silhouette in moonlit fog */
        draw_box_local((Vec3){ -3.8f, 0.0f, -3.0f }, (Vec3){ 0.14f, 1.5f, 0.14f }, 0.0f, 0.1f, 0xFF3A4450u);
        draw_box_local((Vec3){ -3.8f, 1.0f, -3.0f }, (Vec3){ 0.75f, 0.14f, 0.14f }, 0.0f, 0.1f, 0xFF3A4450u);
        draw_box_local((Vec3){  4.2f, 0.0f, -4.0f }, (Vec3){ 0.14f, 1.6f, 0.14f }, 0.0f, -0.15f, 0xFF3A4450u);
        draw_box_local((Vec3){  4.2f, 1.05f,-4.0f }, (Vec3){ 0.80f, 0.14f, 0.14f }, 0.0f, -0.15f, 0xFF3A4450u);
        /* Benny (center, checkered white suit, aiming Maria at t > 16.5s) + 2 Khans flanking! */
        ActorPose bp; memset(&bp, 0, sizeof(bp));
        bp.r_arm_pitch = (t > 16.0f) ? -1.45f : -0.35f;
        bp.gun_kick = (t >= 19.6f && t < 20.1f) ? 0.95f : 0.0f;
        draw_posed_character(s, (Vec3){ 0.0f, 0.0f, 0.0f }, 3.14159f, &bp, 0xFFE6E4E0u, 0xFF2E2E32u, 0xFF9AC2E4u, (t > 15.8f) ? 1 : 0, "BENNY");
        /* Spinning Platinum Chip glinting in Benny's left hand before he raises Maria! */
        if (t < 16.2f) {
            draw_box_local((Vec3){ 0.34f, 1.24f, 0.32f }, (Vec3){ 0.14f, 0.14f, 0.03f }, 0.0f, t * 4.5f, 0xFFE8F0FFu);
        }
        ActorPose kp; memset(&kp, 0, sizeof(kp));
        draw_posed_character(s, (Vec3){ -1.45f, 0.0f, -0.6f }, 2.90f, &kp, 0xFF383E4Cu, 0xFF2A2828u, 0xFF94B8D8u, 1, "JESSUP (KHANS)");
        draw_posed_character(s, (Vec3){  1.50f, 0.0f, -0.7f }, 3.38f, &kp, 0xFF3C3846u, 0xFF282626u, 0xFF94B8D8u, 1, "KHAN GUARD");
    }

    sceGuEnable(GU_BLEND);
    engine_ui_draw_hud(s);
    gfx_submit_frame_list();
}

void engine_gfx_render_frame(const EngineState *s) {
    uint32_t t_start_us = sceKernelGetSystemTimeLow();
    /* Ensure crisp 128x128 multi-surface textures are resident in VRAM on frame 1 */
    if (s->ground_tex_slot < 0 || s->dirt_tex_slot < 0 || s->plaster_tex_slot < 0 ||
        s->floor_tex_slot < 0 || s->roof_tex_slot < 0 || s->rock_tex_slot < 0 ||
        s->fabric_tex_slot < 0 || s->metal_tex_slot < 0 || s->road_tex_slot < 0 ||
        s->cactus_tex_slot < 0 || s->npc_tex_slots[0] < 0) {
        engine_gfx_ensure_surface_textures((EngineState *)s);
    }

    gfx_begin_frame_list();

    if (s->mode == MODE_TITLE) {
        draw_title_backdrop_3d(s);
        return;
    }
    if (s->mode == MODE_INTRO) {
        draw_intro_cutscene_3d(s);
        return;
    }

    /* CRITICAL FIX: Disable alpha blending for ALL opaque 3D world & character rendering! */
    sceGuDisable(GU_BLEND);

    float ext_fog_n = EXT_FOG_NEAR, ext_fog_f = EXT_FOG_FAR, ext_cull = EXT_CULL_DIST;
    gfx_preset_ranges(s->gfx_preset, &ext_fog_n, &ext_fog_f, &ext_cull);
    /* Weather dynamically tightens Mojave atmospheric visibility (Dust Storm / Zion Rain / Toxic Cloud) */
    if (!s->in_interior) {
        if (s->weather == WEATHER_SIERRA_CLOUD)     { ext_fog_n *= 0.45f; ext_fog_f *= 0.55f; }
        else if (s->weather == WEATHER_DUST_STORM)  { ext_fog_n *= 0.55f; ext_fog_f *= 0.62f; }
        else if (s->weather == WEATHER_ZION_RAIN)   { ext_fog_n *= 0.68f; ext_fog_f *= 0.76f; }
    }

    uint32_t fog_c = s->in_interior ? (s->fog_abgr ? s->fog_abgr : 0xFF28343Eu) : get_exterior_fog_color(s);
    float fog_near = s->in_interior ? 24.0f : ext_fog_n;
    float fog_far  = s->in_interior ? 78.0f : ext_fog_f;
    sceGuFog(fog_near, fog_far, fog_c);
    sceGuClearColor(fog_c);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    float fov_deg = (s->cfg_fov >= 50.0f && s->cfg_fov <= 90.0f) ? s->cfg_fov : 62.0f;
    ScePspFMatrix4 m_proj, m_view, m_vp;
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(fov_deg, (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.35f, s->in_interior ? 96.0f : 185.0f);
    sceGumStoreMatrix(&m_proj);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = { s->cam_eye.x, s->cam_eye.y, s->cam_eye.z };
    ScePspFVector3 ctr = { s->cam_look.x, s->cam_look.y, s->cam_look.z };
    ScePspFVector3 up  = { 0.0f, 1.0f, 0.0f };
    sceGumLookAt(&eye, &ctr, &up);
    sceGumStoreMatrix(&m_view);
    gumMultMatrix(&m_vp, &m_proj, &m_view);

    /* v0.23.0 All 4 PSP GE Hardware Lights (GU_LIGHT0 Sun/Interior + GU_LIGHT1..3 Flashlight/Muzzle/Retail LIGH)! */
    ((EngineState *)s)->perf_hw_skinned_draws = 0u;
    {
        MojaveDayLight dl;
        eval_mojave_daylight(s, &dl);
        float sun_ang = ((s->game_hour - 6.0f) / 12.0f) * 3.1415926f;
        float sun_s = 0.0f, sun_c = 1.0f;
        fnv_vfpu_sincosf(sun_ang, &sun_s, &sun_c);
        ScePspFVector3 ldir = { sun_c, 0.35f + 0.65f * dl.sun_elev, 0.42f + 0.05f * sun_s };
        if (s->in_interior) {
            sceGuAmbient(s->flashlight_on ? 0xFFC2BCB4u : 0xFFA49C94u);
            ScePspFVector3 idir = { 0.25f, 0.90f, 0.35f };
            sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &idir);
            sceGuLightColor(0, GU_DIFFUSE, 0xFFFCEFE2u);
        } else {
            sceGuAmbient(s->flashlight_on ? lerp_abgr(dl.ambient, 0xFFC0C8D4u, 0.42f) : dl.ambient);
            sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &ldir);
            sceGuLightColor(0, GU_DIFFUSE, dl.sun_col);
        }
        sceGuLightColor(0, GU_SPECULAR, 0x00000000u);

        GfxActiveLight dyn[3];
        gfx_select_active_lights(s, dyn);
        static const int kGuLightIds[3] = { GU_LIGHT1, GU_LIGHT2, GU_LIGHT3 };
        for (int li = 0; li < 3; li++) {
            if (dyn[li].kind != 0u) {
                ScePspFVector3 lpos = { dyn[li].pos.x, dyn[li].pos.y, dyn[li].pos.z };
                float r = (dyn[li].radius_m > 1.5f) ? dyn[li].radius_m : 1.5f;
                sceGuLight(li + 1, GU_POINTLIGHT, GU_DIFFUSE, &lpos);
                sceGuLightColor(li + 1, GU_DIFFUSE, dyn[li].color_abgr);
                sceGuLightAtt(li + 1, 0.35f, 0.9f / r, 1.8f / (r * r));
                sceGuEnable(kGuLightIds[li]);
            } else {
                sceGuDisable(kGuLightIds[li]);
            }
        }
    }

    draw_mojave_sky(s);

    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_FOG);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);

    /* v0.23.0 Ring-2 Retail Distant Landscape LOD Meshes (160m..3600m) + Mojave Mega-Landmarks! */
    draw_distant_retail_lods(s, fog_c);
    draw_distant_horizon_landmarks(s, fog_c);
    sceGuFog(fog_near, fog_far, fog_c);

    draw_desert_ground(s);

    /* v0.16.0 Exact 6-Plane Homogeneous AABB Frustum + 3-Tier detailGroup Rust Batch Culler!
     * (Learned from fnv_decomp_psvita_port frustum_clip.h & world_streaming.h -> drops off-screen &
     * distant clutter/flora BEFORE submitting geometry to Sony PSP GE!) */
    float prop_cull_d = s->in_interior ? 80.0f : ext_cull;
    float detail_mult = (s->cfg_detail_dist == 0) ? 0.65f : ((s->cfg_detail_dist == 2) ? 1.35f : 1.0f);
    RsFrustum6 fr6;
    fr6.planes[0][0] = m_vp.x.w + m_vp.x.x; fr6.planes[0][1] = m_vp.y.w + m_vp.y.x; fr6.planes[0][2] = m_vp.z.w + m_vp.z.x; fr6.planes[0][3] = m_vp.w.w + m_vp.w.x;
    fr6.planes[1][0] = m_vp.x.w - m_vp.x.x; fr6.planes[1][1] = m_vp.y.w - m_vp.y.x; fr6.planes[1][2] = m_vp.z.w - m_vp.z.x; fr6.planes[1][3] = m_vp.w.w - m_vp.w.x;
    fr6.planes[2][0] = m_vp.x.w + m_vp.x.y; fr6.planes[2][1] = m_vp.y.w + m_vp.y.y; fr6.planes[2][2] = m_vp.z.w + m_vp.z.y; fr6.planes[2][3] = m_vp.w.w + m_vp.w.y;
    fr6.planes[3][0] = m_vp.x.w - m_vp.x.y; fr6.planes[3][1] = m_vp.y.w - m_vp.y.y; fr6.planes[3][2] = m_vp.z.w - m_vp.z.y; fr6.planes[3][3] = m_vp.w.w - m_vp.w.y;
    fr6.planes[4][0] = m_vp.x.w + m_vp.x.z; fr6.planes[4][1] = m_vp.y.w + m_vp.y.z; fr6.planes[4][2] = m_vp.z.w + m_vp.z.z; fr6.planes[4][3] = m_vp.w.w + m_vp.w.z;
    fr6.planes[5][0] = m_vp.x.w - m_vp.x.z; fr6.planes[5][1] = m_vp.y.w - m_vp.y.z; fr6.planes[5][2] = m_vp.z.w - m_vp.z.z; fr6.planes[5][3] = m_vp.w.w - m_vp.w.z;
    fr6.eye_x = s->cam_eye.x; fr6.eye_y = s->cam_eye.y; fr6.eye_z = s->cam_eye.z;
    fr6.detail_dist[0] = prop_cull_d;
    fr6.detail_dist[1] = s->in_interior ? 80.0f : fminf(prop_cull_d, 55.0f * detail_mult);
    fr6.detail_dist[2] = s->in_interior ? 80.0f : fminf(prop_cull_d, 28.0f * detail_mult);

    RsCullFrustum cf;
    cf.eye_x = s->cam_eye.x; cf.eye_z = s->cam_eye.z;
    cf.fwd_x = sinf(s->cam_yaw); cf.fwd_z = -cosf(s->cam_yaw);
    cf.right_x = cosf(s->cam_yaw); cf.right_z = sinf(s->cam_yaw);
    cf.fov_tan_pad = 1.24f;
    cf.max_dist = prop_cull_d;

    static RsAabbItem prop_boxes[MAX_PROPS];
    static uint8_t    prop_vis[MAX_PROPS];
    for (int i = 0; i < s->prop_count; i++) {
        gfx_calc_prop_cull_aabb(&s->props[i], &prop_boxes[i]);
    }
    uint32_t vis_props = 0;
    if (me_get_mode() == ME_MODE_MIST_DUAL && s->prop_count > 0) {
        static MeFrustumClipBox me_boxes[MAX_PROPS] __attribute__((aligned(64)));
        static uint8_t me_vis[MAX_PROPS] __attribute__((aligned(64)));
        for (int i = 0; i < s->prop_count; i++) {
            me_boxes[i].min_x = prop_boxes[i].min_x; me_boxes[i].min_y = prop_boxes[i].min_y; me_boxes[i].min_z = prop_boxes[i].min_z;
            me_boxes[i].max_x = prop_boxes[i].max_x; me_boxes[i].max_y = prop_boxes[i].max_y; me_boxes[i].max_z = prop_boxes[i].max_z;
            me_boxes[i].detail_group = prop_boxes[i].detail_group;
            me_boxes[i].pad[0] = me_boxes[i].pad[1] = me_boxes[i].pad[2] = 0;
        }
        float me_eye[3] = { fr6.eye_x, fr6.eye_y, fr6.eye_z };
        vis_props = me_dispatch_frustum_clip(fr6.planes, me_eye, fr6.detail_dist, me_boxes, me_vis, (uint32_t)s->prop_count);
        memcpy(prop_vis, me_vis, (size_t)s->prop_count);
    } else {
        vis_props = fnv_rs_cull_aabbs_frustum_batch(&fr6, prop_boxes, prop_vis, (uint32_t)s->prop_count);
    }
    /* Never frustum/distance-cull enclosing interior room-kit shells while standing inside them! */
    if (s->in_interior) {
        for (int i = 0; i < s->prop_count; i++) {
            if (s->props[i].is_interior_shell && !prop_vis[i]) {
                prop_vis[i] = 1u;
                vis_props++;
            }
        }
    }

    for (int i = 0; i < s->prop_count; i++) {
        if (!prop_vis[i]) continue;
        const WorldProp *p = &s->props[i];
        /* ALWAYS prefer loaded high-detail retail Fallout: New Vegas .pmdl meshes when bound! */
        if (p->model_idx >= 0 && p->model_idx < s->model_count &&
            s->models[p->model_idx].loaded && !s->models[p->model_idx].is_sliver) {
            draw_pmdl_prop(s, p, &s->models[p->model_idx]);
        } else if (p->style > 0) {
            draw_furniture_prop(s, p);
        } else if (p->kind == 6) {
            draw_flush_door(s, p);
        } else if (p->kind == 1 && p->label[0] && strstr(p->label, "WATER TOWER")) {
            draw_water_tower(s, p);
        } else if (p->kind == 1 && p->label[0] && strstr(p->label, "HOPEVILLE SILO")) {
            draw_hopeville_silo(s, p);
        } else if (p->kind == 1) {
            draw_power_pylon(s, p);
        } else if (p->kind == 2 && p->label[0] && (strstr(p->label, "OVERPASS") || strstr(p->label, "RUINED BUNKER"))) {
            draw_divide_ruins(s, p);
        } else if (p->kind == 2) {
            draw_rock_formation(s, p);
        } else if (p->kind == 4) {
            draw_highway_sign(s, p);
        } else if (p->kind == 3) {
            if (p->label[0] && strstr(p->label, "ZION PINE")) draw_zion_pine(s, p);
            else if (p->label[0] && strstr(p->label, "STRIP PALM")) draw_strip_palm(s, p);
            else if (((int)(p->pos.x * 3.0f + p->pos.z * 7.0f) & 1) == 0) draw_saguaro_cactus(s, p);
            else draw_joshua_tree(s, p);
        } else if (p->kind == 7 && p->label[0] && strstr(p->label, "DINKY MOUTH")) {
            draw_dinky_mouth(s, p);
        } else if (p->kind == 0 && !s->in_interior &&
                   !(p->label[0] && (strstr(p->label, "DINKY") || strstr(p->label, "MIRROR")))) {
            if (p->label[0] && (strstr(p->label, "VILLA") || strstr(p->label, "SIERRA"))) {
                draw_sierra_villa_arch(s, p);
            } else if (p->label[0] && strstr(p->label, "SORROWS CAMP")) {
                draw_tribal_camp(s, p);
            } else if (p->label[0] && strstr(p->label, "THINK TANK")) {
                draw_think_tank_dome(s, p);
            } else if (p->label[0] && (strstr(p->label, "TOPS CASINO") || strstr(p->label, "GOMORRAH") ||
                                       strstr(p->label, "VIKKI AND VANCE"))) {
                draw_strip_casino(s, p);
            } else if (p->label[0] && strstr(p->label, "DAM CREST")) {
                draw_hoover_dam_monument(s, p);
            } else {
                int is_ind = (p->label[0] && (strstr(p->label, "SLOAN") || strstr(p->label, "MINING") ||
                              strstr(p->label, "BUNKER") || strstr(p->label, "HANGAR") ||
                              strstr(p->label, "MCCARRAN") || strstr(p->label, "RELAY") ||
                              strstr(p->label, "RUIN") || strstr(p->label, "FACTORY") ||
                              strstr(p->label, "KIOSK") || strstr(p->label, "PUMP") ||
                              strstr(p->label, "BROADCAST") || strstr(p->label, "WALL") ||
                              strstr(p->label, "GATE") || strstr(p->label, "TENT")));
                if (is_ind) draw_industrial_building(s, p);
                else draw_western_building(s, p);
            }
        } else if (p->kind == 5) {
            int crate_tex = (p->lock_level > 0 || (p->label[0] && strstr(p->label, "SAFE"))) ? s->metal_tex_slot : s->world_tex_slot;
            uint32_t c = p->looted ? 0xFF606870u : mul_color(p->color, 1.55f);
            draw_textured_box_uv(p->pos, p->scale, p->yaw, c, crate_tex, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, p->scale.y * 0.78f, 0.0f, p->scale.x + 0.06f, 0.08f, p->scale.z + 0.06f, 0xFF586068u, s->metal_tex_slot, 1.0f);
            draw_sub_tex_box(p->pos, p->yaw, 0.0f, p->scale.y * 0.72f, p->scale.z * 0.52f, 0.16f, 0.14f, 0.06f, 0xFF55C4FFu, s->metal_tex_slot, 1.0f);
        } else {
            draw_furniture_prop(s, p);
        }
    }

    /* Render Active Proximity Landmines on ground (blinking armed LED) */
    for (int mi = 0; mi < MAX_MINES; mi++) {
        const PlacedMine *pm = &s->mines[mi];
        if (!pm->active) continue;
        uint32_t body_c = (pm->kind == MINE_PULSE) ? 0xFFA87848u :
                          ((pm->kind == MINE_BOTTLECAP) ? 0xFF5A7E9Cu : 0xFF425A48u);
        draw_box_local(pm->pos, (Vec3){ 0.34f, 0.09f, 0.34f }, 0.0f, 0.0f, body_c);
        int blink = pm->armed && ((((int)(s->time_sec * 4.0f)) & 1) != 0);
        uint32_t led_c = blink ? 0xFF3838FFu : (pm->armed ? 0xFF308830u : 0xFF38C8FFu);
        draw_box_local((Vec3){ pm->pos.x, pm->pos.y + 0.09f, pm->pos.z },
                       (Vec3){ 0.08f, 0.04f, 0.08f }, 0.0f, 0.0f, led_c);
    }

    /* Render Courier 6 (solid opaque OR translucent Stealth Boy optical cloak when active!) */
    const FnvArmorDef *p_arm = fnv_get_armor(s->player_stats.equipped_armor);
    int stealth_cloak = chem_is_active(s, CHEM_STEALTH_BOY);
    if (stealth_cloak) sceGuEnable(GU_BLEND);
    uint32_t courier_tint = stealth_cloak ? 0x55E0D4BCu : p_arm->tint_abgr;
    if (s->player_model_idx >= 0 && s->player_model_idx < s->model_count &&
        s->models[s->player_model_idx].loaded && !s->models[s->player_model_idx].is_sliver) {
        draw_pmdl_character(s, NULL, s->player_pos, s->player_yaw, &s->player_pose,
                            &s->models[s->player_model_idx], courier_tint, 1, "COURIER");
    } else {
        draw_courier_armor_rig(s);
    }
    if (stealth_cloak) sceGuDisable(GU_BLEND);

    /* Render Active Recruited Companions following Courier 6 across Mojave & Interiors (v0.14.0)! */
    for (int ci = 0; ci < MAX_COMPANIONS; ci++) {
        const CompanionMember *cm = &s->companions[ci];
        if (!cm->recruited) continue;
        if (!sphere_in_frustum(s, cm->pos, 2.0f, prop_cull_d)) continue;
        const char *cname = companion_name(ci);
        if (cm->model_idx >= 0 && cm->model_idx < s->model_count &&
            s->models[cm->model_idx].loaded && !s->models[cm->model_idx].is_sliver) {
            draw_pmdl_character(s, NULL, cm->pos, cm->yaw, &cm->pose, &s->models[cm->model_idx],
                                0xFFFFFFFFu, (ci != COMP_EDE && ci != COMP_REX) ? 1 : 0, cname);
        } else if (ci == COMP_EDE) {
            draw_eyebot_rig(s, cm->pos, cm->yaw, 0xFFFFFFFFu);
        } else if (ci == COMP_REX) {
            draw_cyberdog_rig(s, cm->pos, cm->yaw, &cm->pose, 0xFFFFFFFFu);
        } else if (ci == COMP_LILY) {
            draw_creature_rig(s, cm->pos, cm->yaw, &cm->pose, "LILY BOWEN", 0xFFFFFFFFu);
        } else {
            uint32_t c_tc = (ci == COMP_BOONE) ? 0xFF446478u : ((ci == COMP_VERONICA) ? 0xFF4A5072u :
                            ((ci == COMP_ARCADE) ? 0xFFD0D0C8u : 0xFF685240u));
            draw_posed_character(s, cm->pos, cm->yaw, &cm->pose, c_tc, 0xFF36322Eu, 0xFF9AC2E4u, 1, cname);
        }
    }

    /* Batch-cull ALL Mojave NPCs & Enemies via compiled Rust */
    static RsSphere act_sph[MAX_ENEMIES];
    static uint8_t  act_vis[MAX_ENEMIES];
    for (int i = 0; i < s->enemy_count; i++) {
        act_sph[i].x = s->enemies[i].pos.x; act_sph[i].y = s->enemies[i].pos.y;
        act_sph[i].z = s->enemies[i].pos.z; act_sph[i].r = 2.1f;
    }
    uint32_t vis_actors = fnv_rs_cull_spheres_batch(&cf, act_sph, act_vis, (uint32_t)s->enemy_count);

    for (int i = 0; i < s->enemy_count; i++) {
        const ActorEntity *e = &s->enemies[i];
        if (!e->active || !act_vis[i]) continue;
        int is_vats_sel = (s->vats.active && s->vats.target_idx == i);

        uint32_t tint = 0xFFFFFFFFu;
        if (e->dying) tint = 0xFF707070u;
        else if (e->hit_flash_timer > 0.0f) tint = 0xFF5555FFu;
        else if (is_vats_sel) tint = 0xFF66FF88u;

        /* v0.22.0 Retail-First Actor Rendering: ANY actor with a valid loaded retail .pmdl renders it! */
        if (e->model_idx >= 0 && e->model_idx < s->model_count &&
            s->models[e->model_idx].loaded && !s->models[e->model_idx].is_sliver) {
            int has_gun = (!actor_is_robot(e->name) && !actor_is_creature(e->name) &&
                           !actor_is_eyebot(e->name) && !actor_is_cyberdog(e->name) &&
                           !actor_is_think_tank(e->name)) &&
                          (e->is_hostile || e->weap_model_idx >= 0 ||
                           strstr(e->name, "BOONE") || strstr(e->name, "SUNNY") ||
                           strstr(e->name, "JOSHUA") || strstr(e->name, "ULYSSES"));
            draw_pmdl_character(s, e, e->pos, e->yaw, &e->pose, &s->models[e->model_idx],
                                tint, has_gun, e->name);
        } else if (actor_is_think_tank(e->name)) {
            draw_think_tank_rig(s, e->pos, e->yaw, e->name, tint);
        } else if (actor_is_ghost_person(e->name)) {
            draw_ghost_person_rig(s, e->pos, e->yaw, &e->pose, tint);
        } else if (actor_is_joshua_graham(e->name)) {
            draw_joshua_graham_rig(s, e->pos, e->yaw, &e->pose, tint);
        } else if (actor_is_ulysses(e->name)) {
            draw_ulysses_rig(s, e->pos, e->yaw, &e->pose, tint);
        } else if (actor_is_eyebot(e->name)) {
            draw_eyebot_rig(s, e->pos, e->yaw, tint);
        } else if (actor_is_cyberdog(e->name)) {
            draw_cyberdog_rig(s, e->pos, e->yaw, &e->pose, tint);
        } else if (actor_is_robot(e->name)) {
            draw_securitron_rig(e->pos, e->yaw, &e->pose, e->name, tint);
        } else if (actor_is_creature(e->name)) {
            draw_creature_rig(s, e->pos, e->yaw, &e->pose, e->name, tint);
        } else {
            uint32_t tc = e->is_hostile ? 0xFF36428Cu : 0xFF4F6B50u;
            if (strstr(e->name, "DOC MITCHELL")) tc = 0xFFB8B4A8u;
            else if (strstr(e->name, "BENNY")) tc = 0xFFDCDCE0u;
            else if (strstr(e->name, "NCR") || strstr(e->name, "BOONE") || strstr(e->name, "RANGER")) tc = 0xFF48667Eu;
            else if (strstr(e->name, "LEGION") || strstr(e->name, "LANIUS") || strstr(e->name, "CENTURION") ||
                     strstr(e->name, "CAESAR") || strstr(e->name, "VULPES")) tc = 0xFF36349Cu;
            else if (strstr(e->name, "DANIEL")) tc = 0xFFDAD8D0u;
            else if (strstr(e->name, "CHRISTINE")) tc = 0xFF42546Cu;
            if (e->dying) tc = 0xFF3B3B3Bu;
            else if (e->hit_flash_timer > 0.0f) tc = 0xFF4040FFu;
            else if (is_vats_sel) tc = 0xFF45FF70u;
            draw_posed_character(s, e->pos, e->yaw, &e->pose,
                                 tc, 0xFF3A3530u, 0xFF9AC2E4u, e->is_hostile, e->name);
        }
    }

    /* Record ReSA-PSP-DX / FNV-NX / mojave-ci live performance & culling telemetry before 2D HUD */
    ((EngineState *)s)->perf_props_visible  = vis_props;
    ((EngineState *)s)->perf_props_total    = (uint32_t)s->prop_count;
    ((EngineState *)s)->perf_culled_props   = ((uint32_t)s->prop_count >= vis_props) ? ((uint32_t)s->prop_count - vis_props) : 0u;
    ((EngineState *)s)->perf_actors_visible = vis_actors;
    ((EngineState *)s)->perf_cpu_us         = sceKernelGetSystemTimeLow() - t_start_us;

    /* Render 3D Weather Particles (Dust Storm / Zion Rain / Sierra Madre Toxic Cloud)! */
    draw_weather_particles(s);

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!s->tracers[i].active) continue;
        ColorVert *lv = (ColorVert *)sceGuGetMemory(6 * sizeof(ColorVert));
        int is_laser_shot = (!s->tracers[i].from_enemy && strstr(s->weapon.name, "LASER") != NULL);
        uint32_t tc = s->tracers[i].from_enemy ? 0xFF3844FFu :
                      (is_laser_shot ? 0xFF3038FFu :
                      (s->tracers[i].is_crit ? 0xFF40FFFFu : 0xFF70E0FFu));
        uint32_t core = 0xFFF2FAFFu;
        Vec3 a = s->tracers[i].a, b = s->tracers[i].b;
        lv[0] = (ColorVert){ core, a.x, a.y, a.z };
        lv[1] = (ColorVert){ core, b.x, b.y, b.z };
        lv[2] = (ColorVert){ tc, a.x, a.y + 0.03f, a.z };
        lv[3] = (ColorVert){ tc, b.x, b.y + 0.03f, b.z };
        lv[4] = (ColorVert){ tc, a.x, a.y - 0.03f, a.z };
        lv[5] = (ColorVert){ tc, b.x, b.y - 0.03f, b.z };
        sceGumDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 6, 0, lv);
    }

    /* Render flying & exploding Thrown Grenades / Dynamite! */
    for (int i = 0; i < MAX_GRENADES; i++) {
        const ThrownGrenade *g = &s->grenades[i];
        if (!g->active) continue;
        if (g->exploding) {
            float r = (0.34f - g->blast_timer) * 14.0f + 0.8f;
            draw_box_local((Vec3){ g->pos.x, g->pos.y, g->pos.z }, (Vec3){ r, r, r }, 0.0f, s->time_sec * 8.0f,
                           g->is_plasma ? 0xFF55FF88u : 0xFF3898FFu);
        } else {
            draw_box_local(g->pos, (Vec3){ 0.14f, 0.18f, 0.14f }, s->time_sec * 9.0f, s->time_sec * 6.0f,
                           g->is_plasma ? 0xFF48CC68u : 0xFF3A5C44u);
            draw_box_local((Vec3){ g->pos.x, g->pos.y + 0.16f, g->pos.z }, (Vec3){ 0.08f, 0.08f, 0.08f }, 0.0f, 0.0f, 0xFF40D8FFu);
        }
    }

    /* Re-enable alpha blending strictly for crisp 2D translucent HUD & Pip-Boy overlays! */
    sceGuEnable(GU_BLEND);
    engine_ui_draw_hud(s);

    gfx_submit_frame_list();
}

#else /* Host build stubs for boot-frame contract */

void engine_gfx_draw_boot_frame(const char *stage_msg, int pct) {
    (void)stage_msg;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    g_boot_frame_calls++;
    g_last_boot_pct = pct;
}

void engine_gfx_draw_loading_frame(const EngineState *s, const char *stage_msg, int pct) {
    (void)s; (void)stage_msg; (void)pct;
    g_loading_frame_calls++;
}

#endif /* TARGET_PSP */
