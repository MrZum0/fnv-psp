#ifdef TARGET_PSP

#include "engine_types.h"
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include <pspge.h>
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#define BUF_WIDTH     512
#define SCR_WIDTH     480
#define SCR_HEIGHT    272
#define VRAM_FB_Z_END (BUF_WIDTH * SCR_HEIGHT * 6) /* 835,584 B: 2x 16-bit FB + 16-bit Z */
#define VRAM_TOTAL    (2 * 1024 * 1024)
#define MAX_TEX_SLOTS 24

static unsigned int __attribute__((aligned(16))) g_gu_list[262144];

typedef struct VramTexSlot {
    int       used;
    uint32_t  last_use;
    char      tag[32];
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

typedef struct ColorVert { uint32_t color; float x, y, z; } ColorVert;
typedef struct TexVert   { float u, v; uint32_t color; float x, y, z; } TexVert;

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
    memset(g_tex_slots, 0, sizeof(g_tex_slots));
    g_vram_cursor = (VRAM_FB_Z_END + 15u) & ~15u;
    g_lru_tick = 1;
}

int engine_gfx_upload_ptex_lru(const char *tag, const FnvPspTexHeader *hdr, const uint8_t *pix) {
    if (!hdr || !pix || hdr->data_size == 0) return -1;
    uint32_t aligned = (hdr->data_size + 15u) & ~15u;

    for (int i = 0; i < MAX_TEX_SLOTS; i++) {
        if (g_tex_slots[i].used && tag && strcmp(g_tex_slots[i].tag, tag) == 0) {
            g_tex_slots[i].last_use = g_lru_tick++;
            return i;
        }
    }

    int slot = -1;
    uint8_t *dst = NULL;
    uint8_t *vram_base = (uint8_t *)sceGeEdramGetAddr();

    if (g_vram_cursor + aligned <= VRAM_TOTAL) {
        for (int i = 0; i < MAX_TEX_SLOTS; i++) {
            if (!g_tex_slots[i].used) { slot = i; break; }
        }
        if (slot >= 0) {
            dst = vram_base + g_vram_cursor;
            g_vram_cursor += aligned;
        }
    }

    if (slot < 0) {
        uint32_t oldest = 0xFFFFFFFFu;
        for (int i = 0; i < MAX_TEX_SLOTS; i++) {
            if (g_tex_slots[i].used && g_tex_slots[i].bytes >= aligned && g_tex_slots[i].last_use < oldest) {
                oldest = g_tex_slots[i].last_use;
                slot = i;
            }
        }
        if (slot < 0) return -1;
        dst = (uint8_t *)g_tex_slots[slot].vram_ptr;
    }

    memcpy(dst, pix, hdr->data_size);
    sceKernelDcacheWritebackRange(dst, aligned);

    VramTexSlot *t = &g_tex_slots[slot];
    t->used = 1;
    t->last_use = g_lru_tick++;
    snprintf(t->tag, sizeof(t->tag), "%.31s", tag ? tag : "tex");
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

static void bind_tex_slot(int slot) {
    if (slot < 0 || slot >= MAX_TEX_SLOTS || !g_tex_slots[slot].used) {
        sceGuDisable(GU_TEXTURE_2D);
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
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter((t->mip_levels > 1) ? GU_LINEAR_MIPMAP_LINEAR : GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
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
    const float face_shades[6] = { 1.0f, 0.72f, 0.88f, 0.76f, 1.08f, 0.55f };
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

static void draw_textured_box(Vec3 pos, Vec3 scale, float ry, uint32_t tint, int tex_slot) {
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = { pos.x, pos.y, pos.z };
    ScePspFVector3 sc = { scale.x, scale.y, scale.z };
    sceGumTranslate(&t);
    sceGumRotateY(ry);
    sceGumScale(&sc);

    bind_tex_slot(tex_slot);
    TexVert *v = (TexVert *)sceGuGetMemory(36 * sizeof(TexVert));
    const float face_shades[6] = { 1.0f, 0.74f, 0.88f, 0.78f, 1.05f, 0.58f };
    const float uv_u[6] = { 0, 1, 1, 0, 1, 0 };
    const float uv_v[6] = { 1, 1, 0, 1, 0, 0 };
    for (int f = 0; f < 6; f++) {
        uint32_t fc = mul_color(tint, face_shades[f]);
        for (int k = 0; k < 6; k++) {
            int i = f * 6 + k;
            v[i].u = uv_u[k] * 2.0f;
            v[i].v = uv_v[k] * 2.0f;
            v[i].color = fc;
            v[i].x = kUnitCube[i].x;
            v[i].y = kUnitCube[i].y;
            v[i].z = kUnitCube[i].z;
        }
    }
    sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 36, 0, v);
    sceGuDisable(GU_TEXTURE_2D);
}

static int sphere_in_front(const EngineState *s, Vec3 center, float radius, float max_dist) {
    float fx = sinf(s->cam_yaw), fz = -cosf(s->cam_yaw);
    float dot = (center.x - s->cam_eye.x) * fx + (center.z - s->cam_eye.z) * fz;
    return (dot + radius > 0.2f && dot - radius < max_dist);
}

static void draw_pmdl_prop(const EngineState *s, const WorldProp *p, const LoadedModel *m) {
    if (!m->loaded || !m->verts || !m->indices) return;
    if (!sphere_in_front(s, p->pos, p->scale.x + p->scale.z + 6.0f, 110.0f)) return;

    float target_r = (p->scale.x + p->scale.z) * 0.42f;
    if (target_r < 0.7f) target_r = 0.7f;
    float norm = (m->hdr.bounds_radius > 0.1f) ? (target_r / m->hdr.bounds_radius) : 1.0f;
    if (m->hdr.bounds_radius <= 8.0f && m->hdr.bounds_radius >= 0.4f && p->kind == 0 && norm > 2.2f) {
        norm = 2.2f;
    }

    /* Ground mesh floor (bounds_center[1] == minp[1]) flush on terrain p->pos.y and center XZ! */
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = { p->pos.x, p->pos.y, p->pos.z };
    ScePspFVector3 sc = { norm, norm, norm };
    ScePspFVector3 pivot = { -m->hdr.bounds_center[0], -m->hdr.bounds_center[1], -m->hdr.bounds_center[2] };
    sceGumTranslate(&t);
    sceGumRotateY(p->yaw);
    sceGumScale(&sc);
    sceGumTranslate(&pivot);

    sceGuEnable(GU_LIGHTING);
    sceGuColor(0xFFFFFFFFu);
    bind_tex_slot(m->tex_slot >= 0 ? m->tex_slot : s->world_tex_slot);
    sceGumDrawArray(GU_TRIANGLES,
                    GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                    GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                    (int)m->hdr.index_count, m->indices, m->verts);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
}

static void draw_pmdl_character(const EngineState *s, Vec3 pos, float yaw, const ActorPose *pose,
                                const LoadedModel *m, uint32_t tint_abgr, int has_gun) {
    if (!m->loaded || !m->verts || !m->indices) return;
    if (!sphere_in_front(s, pos, 2.5f, 85.0f)) return;

    /* Auto-normalize Gamebryo humanoid (~128u) or metric (~1.75m) bounds cleanly to 1.75m tall */
    float norm = (m->hdr.bounds_radius > 0.15f) ? (0.94f / m->hdr.bounds_radius) : 1.0f;
    float py = pos.y + pose->pelvis_y;

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = { pos.x, py, pos.z };
    ScePspFVector3 sc = { norm, norm, norm };
    ScePspFVector3 pivot = { -m->hdr.bounds_center[0], -m->hdr.bounds_center[1], -m->hdr.bounds_center[2] };
    sceGumTranslate(&t);
    sceGumRotateY(yaw);
    if (fabsf(pose->death_tilt + pose->torso_pitch) > 0.002f) {
        sceGumRotateX(pose->death_tilt + pose->torso_pitch * 0.45f);
    }
    sceGumScale(&sc);
    sceGumTranslate(&pivot);

    sceGuEnable(GU_LIGHTING);
    sceGuColor(tint_abgr);
    bind_tex_slot(m->tex_slot >= 0 ? m->tex_slot : s->char_tex_slot);
    sceGumDrawArray(GU_TRIANGLES,
                    GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                    GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                    (int)m->hdr.index_count, m->indices, m->verts);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);

    if (has_gun && pose->death_tilt < 0.25f) {
        float rx = cosf(yaw), rz = sinf(yaw);
        float fx = sinf(yaw), fz = -cosf(yaw);
        draw_box_local((Vec3){ pos.x + rx * 0.34f + fx * (0.42f - pose->gun_kick),
                               py + 1.15f + pose->gun_kick * 0.25f,
                               pos.z + rz * 0.34f + fz * (0.42f - pose->gun_kick) },
                       (Vec3){ 0.10f, 0.12f, 0.40f }, -pose->gun_kick * 1.4f, yaw, 0xFF2B2B2Bu);
    }
}

/*
 * Continuous Rolling Open-World Desert Terrain + Paved I-15 / US-95 Highways!
 * Grid snaps around player_pos so terrain extends smoothly across the entire 350m Mojave.
 */
static void draw_desert_ground(const EngineState *s) {
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    if (s->in_interior) {
        const int tiles = 8;
        const float half = 12.0f;
        const float step = (half * 2.0f) / (float)tiles;
        ColorVert *v = (ColorVert *)sceGuGetMemory((size_t)tiles * tiles * 6 * sizeof(ColorVert));
        int idx = 0;
        uint32_t g1 = s->ground_abgr ? s->ground_abgr : 0xFF3A4C5Cu;
        uint32_t g2 = mul_color(g1, 0.88f);
        for (int gz = 0; gz < tiles; gz++) {
            for (int gx = 0; gx < tiles; gx++) {
                float x0 = -half + (float)gx * step, z0 = -half + (float)gz * step;
                uint32_t c = ((gx + gz) & 1) ? g1 : g2;
                v[idx++] = (ColorVert){ c, x0, 0.0f, z0 };
                v[idx++] = (ColorVert){ c, x0, 0.0f, z0 + step };
                v[idx++] = (ColorVert){ c, x0 + step, 0.0f, z0 + step };
                v[idx++] = (ColorVert){ c, x0, 0.0f, z0 };
                v[idx++] = (ColorVert){ c, x0 + step, 0.0f, z0 + step };
                v[idx++] = (ColorVert){ c, x0 + step, 0.0f, z0 };
            }
        }
        sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, idx, 0, v);
        return;
    }

    const int tiles = 16;
    const float step = 7.5f; /* 16 * 7.5m = 120m x 120m rolling desert around Courier! */
    float ox = floorf(s->player_pos.x / step) * step - (float)(tiles / 2) * step;
    float oz = floorf(s->player_pos.z / step) * step - (float)(tiles / 2) * step;
    int gslot = (s->ground_tex_slot >= 0 && g_tex_slots[s->ground_tex_slot].used) ? s->ground_tex_slot :
                ((s->manifest.has_ground_ptex && g_tex_slots[0].used) ? 0 : -1);

    if (gslot >= 0) {
        bind_tex_slot(gslot);
        TexVert *v = (TexVert *)sceGuGetMemory((size_t)tiles * tiles * 6 * sizeof(TexVert));
        int idx = 0;
        for (int gz = 0; gz < tiles; gz++) {
            for (int gx = 0; gx < tiles; gx++) {
                float x0 = ox + (float)gx * step, z0 = oz + (float)gz * step;
                float x1 = x0 + step, z1 = z0 + step;
                float y00 = world_terrain_height(s, x0, z0);
                float y01 = world_terrain_height(s, x0, z1);
                float y11 = world_terrain_height(s, x1, z1);
                float y10 = world_terrain_height(s, x1, z0);
                int road = s->open_world_active ? world_road_proximity(x0 + step * 0.5f, z0 + step * 0.5f) : 0;
                uint32_t c;
                if (road == 2)      c = 0xFF689CC8u; /* Weathered amber highway stripe */
                else if (road == 1) c = 0xFF64666Cu; /* Cracked Mojave I-15/US-95 asphalt */
                else {
                    float shade = 0.88f + (y00 + y11) * 0.045f;
                    if (shade < 0.72f) shade = 0.72f;
                    if (shade > 1.08f) shade = 1.08f;
                    c = mul_color(0xFFE6DDD2u, shade);
                }
                v[idx++] = (TexVert){ 0.0f, 0.0f, c, x0, y00, z0 };
                v[idx++] = (TexVert){ 0.0f, 1.0f, c, x0, y01, z1 };
                v[idx++] = (TexVert){ 1.0f, 1.0f, c, x1, y11, z1 };
                v[idx++] = (TexVert){ 0.0f, 0.0f, c, x0, y00, z0 };
                v[idx++] = (TexVert){ 1.0f, 1.0f, c, x1, y11, z1 };
                v[idx++] = (TexVert){ 1.0f, 0.0f, c, x1, y10, z0 };
            }
        }
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, idx, 0, v);
        sceGuDisable(GU_TEXTURE_2D);
        return;
    }

    ColorVert *v = (ColorVert *)sceGuGetMemory((size_t)tiles * tiles * 6 * sizeof(ColorVert));
    int idx = 0;
    uint32_t g1 = s->ground_abgr ? s->ground_abgr : 0xFF4F82B0u;
    for (int gz = 0; gz < tiles; gz++) {
        for (int gx = 0; gx < tiles; gx++) {
            float x0 = ox + (float)gx * step, z0 = oz + (float)gz * step;
            float x1 = x0 + step, z1 = z0 + step;
            float y00 = world_terrain_height(s, x0, z0);
            float y01 = world_terrain_height(s, x0, z1);
            float y11 = world_terrain_height(s, x1, z1);
            float y10 = world_terrain_height(s, x1, z0);
            int road = s->open_world_active ? world_road_proximity(x0 + step * 0.5f, z0 + step * 0.5f) : 0;
            uint32_t c;
            if (road == 2)      c = 0xFF45A8E8u;
            else if (road == 1) c = 0xFF44464Au;
            else {
                float shade = (((gx + gz) & 1) ? 1.0f : 0.92f) + (y00 + y11) * 0.05f;
                c = mul_color(g1, shade);
            }
            v[idx++] = (ColorVert){ c, x0, y00, z0 };
            v[idx++] = (ColorVert){ c, x0, y01, z1 };
            v[idx++] = (ColorVert){ c, x1, y11, z1 };
            v[idx++] = (ColorVert){ c, x0, y00, z0 };
            v[idx++] = (ColorVert){ c, x1, y11, z1 };
            v[idx++] = (ColorVert){ c, x1, y10, z0 };
        }
    }
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, idx, 0, v);
}

/*
 * Distant Mojave Skyline Landmarks:
 * Visible from miles across the desert so players can orient visually toward
 * New Vegas (Lucky 38), Novac (Dinky), Primm (Bison Steve), Helios One, & Goodsprings!
 */
static void draw_mojave_skyline(const EngineState *s) {
    if (s->in_interior || !s->open_world_active) return;

    /* 1. Lucky 38 Needle & Glowing Crown (10, -134.5) visible all the way from Goodsprings! */
    float dx = 10.0f - s->player_pos.x, dz = -134.5f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ 10.0f, 0.0f, -134.5f }, (Vec3){ 5.2f, 24.0f, 5.2f }, 0.0f, 0.0f, 0xFF666A78u);
        draw_box_local((Vec3){ 10.0f, 20.0f, -134.5f }, (Vec3){ 11.5f, 2.4f, 11.5f }, 0.0f, 0.0f, 0xFF42B6FFu);
    }
    /* 2. Dinky the T-Rex silhouette in Novac (92, 49) */
    dx = 92.0f - s->player_pos.x; dz = 49.0f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ 92.0f, 0.0f, 49.0f }, (Vec3){ 4.5f, 13.5f, 5.5f }, 0.0f, 0.0f, 0xFF3A883Cu);
        draw_box_local((Vec3){ 92.0f, 11.5f, 52.0f }, (Vec3){ 3.5f, 2.8f, 5.2f }, 0.0f, 0.0f, 0xFF4AA44Cu);
    }
    /* 3. Bison Steve Hotel & Rollercoaster in Primm (-66, 107) */
    dx = -66.0f - s->player_pos.x; dz = 107.0f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ -66.0f, 0.0f, 107.0f }, (Vec3){ 9.5f, 9.0f, 7.5f }, 0.0f, 0.0f, 0xFF425A88u);
        draw_box_local((Vec3){ -70.0f, 8.5f, 112.0f }, (Vec3){ 1.4f, 1.0f, 14.0f }, 0.0f, 0.15f, 0xFF4278A8u);
    }
    /* 4. Helios One Solar Reflector Tower (85, 4) */
    dx = 85.0f - s->player_pos.x; dz = 4.0f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ 85.0f, 0.0f, 4.0f }, (Vec3){ 4.2f, 16.0f, 4.2f }, 0.0f, 0.0f, 0xFF6A7A88u);
        draw_box_local((Vec3){ 85.0f, 14.5f, 4.0f }, (Vec3){ 6.4f, 1.8f, 6.4f }, 0.0f, 0.0f, 0xFF66E6FFu);
    }
    /* 5. Goodsprings Water Tower (-75, 27) */
    dx = -75.0f - s->player_pos.x; dz = 27.0f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ -75.0f, 0.0f, 27.0f }, (Vec3){ 2.8f, 9.5f, 2.8f }, 0.0f, 0.0f, 0xFF5C6C7Eu);
    }
}

static void draw_posed_character(Vec3 pos, float yaw, const ActorPose *pose,
                                 uint32_t torso_c, uint32_t leg_c, uint32_t head_c,
                                 int has_gun) {
    float rx = cosf(yaw), rz = sinf(yaw);
    float fx = sinf(yaw), fz = -cosf(yaw);
    float py = pos.y + pose->pelvis_y;
    float death_rx = pose->death_tilt;

    draw_box_local((Vec3){ pos.x - rx * 0.14f, py + 0.0f, pos.z - rz * 0.14f },
                   (Vec3){ 0.20f, 0.72f, 0.22f }, pose->l_leg_pitch + death_rx, yaw, leg_c);
    draw_box_local((Vec3){ pos.x + rx * 0.14f, py + 0.0f, pos.z + rz * 0.14f },
                   (Vec3){ 0.20f, 0.72f, 0.22f }, pose->r_leg_pitch + death_rx, yaw, leg_c);
    draw_box_local((Vec3){ pos.x, py + 0.72f, pos.z },
                   (Vec3){ 0.48f, 0.66f, 0.28f }, pose->torso_pitch + death_rx, yaw, torso_c);
    draw_box_local((Vec3){ pos.x - rx * 0.34f, py + 0.78f, pos.z - rz * 0.34f },
                   (Vec3){ 0.16f, 0.56f, 0.18f }, pose->l_arm_pitch + death_rx, yaw, torso_c);
    draw_box_local((Vec3){ pos.x + rx * 0.34f, py + 0.88f, pos.z + rz * 0.34f },
                   (Vec3){ 0.16f, 0.52f, 0.18f }, pose->r_arm_pitch + death_rx, yaw, torso_c);
    draw_box_local((Vec3){ pos.x, py + 1.40f + pose->head_bob, pos.z },
                   (Vec3){ 0.32f, 0.34f, 0.32f }, pose->torso_pitch * 0.5f + death_rx, yaw, head_c);
    if (has_gun && death_rx < 0.25f) {
        draw_box_local((Vec3){ pos.x + rx * 0.34f + fx * (0.42f - pose->gun_kick),
                               py + 1.15f + pose->gun_kick * 0.25f,
                               pos.z + rz * 0.34f + fz * (0.42f - pose->gun_kick) },
                       (Vec3){ 0.10f, 0.12f, 0.40f }, -pose->gun_kick * 1.4f, yaw, 0xFF2B2B2Bu);
    }
}

void engine_gfx_init(void) {
    void *fbp0 = (void *)0;
    void *fbp1 = (void *)(BUF_WIDTH * SCR_HEIGHT * 2);
    void *zbp  = (void *)(BUF_WIDTH * SCR_HEIGHT * 4);
    engine_gfx_reset_tex_cache();

    sceGuInit();
    sceGuStart(GU_DIRECT, g_gu_list);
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
    sceGuFog(38.0f, 155.0f, 0xFF6B9EC8u);
    sceGuEnable(GU_FOG);

    ScePspFVector3 sun_dir = { 0.45f, 0.78f, 0.42f };
    sceGuAmbient(0xFF847A70u);
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE, &sun_dir);
    sceGuLightColor(0, GU_DIFFUSE, 0xFFEFE2D2u);
    sceGuEnable(GU_LIGHT0);
    sceGuDisable(GU_LIGHTING);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

void engine_gfx_shutdown(void) { sceGuTerm(); }

void engine_gfx_render_frame(const EngineState *s) {
    sceGuStart(GU_DIRECT, g_gu_list);

    uint32_t sky = s->vats.active ? 0xFF3E6340u : (s->sky_abgr ? s->sky_abgr : 0xFF6B9EC8u);
    float fog_near = s->in_interior ? 12.0f : 42.0f;
    float fog_far  = s->in_interior ? 32.0f : 165.0f;
    sceGuFog(fog_near, fog_far, s->vats.active ? 0xFF3E6340u : (s->fog_abgr ? s->fog_abgr : sky));
    sceGuClearColor(sky);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_FOG);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(58.0f, (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.4f, s->in_interior ? 45.0f : 210.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = { s->cam_eye.x, s->cam_eye.y, s->cam_eye.z };
    ScePspFVector3 ctr = { s->cam_look.x, s->cam_look.y, s->cam_look.z };
    ScePspFVector3 up  = { 0.0f, 1.0f, 0.0f };
    sceGumLookAt(&eye, &ctr, &up);

    draw_desert_ground(s);
    draw_mojave_skyline(s);

    for (int i = 0; i < s->prop_count; i++) {
        const WorldProp *p = &s->props[i];
        if (!sphere_in_front(s, p->pos, p->scale.x + p->scale.z + 4.0f, 115.0f)) continue;
        if (p->model_idx >= 0 && p->model_idx < s->model_count) {
            draw_pmdl_prop(s, p, &s->models[p->model_idx]);
        } else if (p->kind == 0 && s->world_tex_slot >= 0) {
            draw_textured_box(p->pos, p->scale, p->yaw, p->color, s->world_tex_slot);
        } else {
            uint32_t c = (p->kind == 5 && p->looted) ? 0xFF2E3844u : p->color;
            draw_box_local(p->pos, p->scale, 0.0f, p->yaw, c);
            if (p->kind == 1) {
                draw_box_local((Vec3){ p->pos.x, p->pos.y + p->scale.y * 0.65f, p->pos.z },
                               (Vec3){ 3.0f, 2.2f, 3.0f }, 0.0f, p->yaw, 0xFF425E7Du);
            } else if (p->kind == 6) {
                draw_box_local((Vec3){ p->pos.x, p->pos.y + p->scale.y, p->pos.z },
                               (Vec3){ p->scale.x + 0.25f, 0.18f, p->scale.z + 0.1f }, 0.0f, p->yaw, 0xFF42B6FFu);
            } else if (p->kind == 7) {
                draw_box_local((Vec3){ p->pos.x, p->pos.y + p->scale.y + 0.08f, p->pos.z },
                               (Vec3){ p->scale.x * 0.92f, 0.16f, p->scale.z * 0.92f }, 0.0f, p->yaw, 0xFF80F0FFu);
            }
        }
    }

    if (s->player_model_idx >= 0 && s->player_model_idx < s->model_count &&
        s->models[s->player_model_idx].loaded) {
        draw_pmdl_character(s, s->player_pos, s->player_yaw, &s->player_pose,
                            &s->models[s->player_model_idx], 0xFFFFFFFFu, 1);
    } else {
        draw_posed_character(s->player_pos, s->player_yaw, &s->player_pose,
                             0xFF7B4C2Au, 0xFF453B34u, 0xFFA2C4E8u, 1);
    }

    for (int i = 0; i < s->enemy_count; i++) {
        const ActorEntity *e = &s->enemies[i];
        if (!e->active) continue;
        int is_vats_sel = (s->vats.active && s->vats.target_idx == i);
        if (e->model_idx >= 0 && e->model_idx < s->model_count && s->models[e->model_idx].loaded) {
            uint32_t tint = 0xFFFFFFFFu;
            if (e->dying) tint = 0xFF707070u;
            else if (e->hit_flash_timer > 0.0f) tint = 0xFF5555FFu;
            else if (is_vats_sel) tint = 0xFF66FF88u;
            draw_pmdl_character(s, e->pos, e->yaw, &e->pose, &s->models[e->model_idx], tint, e->is_hostile);
        } else {
            uint32_t tc = e->is_hostile ? 0xFF313D88u : 0xFF4D6B4Bu;
            if (strstr(e->name, "BENNY")) tc = 0xFFD8D8D8u;
            else if (strstr(e->name, "VICTOR") || strstr(e->name, "YES MAN") || strstr(e->name, "SECURITRON"))
                tc = 0xFF788490u;
            else if (strstr(e->name, "NCR") || strstr(e->name, "BOONE"))
                tc = 0xFF46627Au;
            if (e->dying) tc = 0xFF3B3B3Bu;
            else if (e->hit_flash_timer > 0.0f) tc = 0xFF4040FFu;
            else if (is_vats_sel) tc = 0xFF45FF70u;
            draw_posed_character(e->pos, e->yaw, &e->pose,
                                 tc, 0xFF3A3530u, e->is_hostile ? 0xFF9AC0E0u : 0xFF8AA8C0u,
                                 e->is_hostile);
        }
    }

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    for (int i = 0; i < MAX_TRACERS; i++) {
        if (!s->tracers[i].active) continue;
        ColorVert *lv = (ColorVert *)sceGuGetMemory(2 * sizeof(ColorVert));
        uint32_t tc = s->tracers[i].from_enemy ? 0xFF3540FFu :
                      (s->tracers[i].is_crit ? 0xFF40FFFFu : 0xFF70D8FFu);
        lv[0] = (ColorVert){ tc, s->tracers[i].a.x, s->tracers[i].a.y, s->tracers[i].a.z };
        lv[1] = (ColorVert){ tc, s->tracers[i].b.x, s->tracers[i].b.y, s->tracers[i].b.z };
        sceGumDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 2, 0, lv);
    }

    engine_ui_draw_hud(s);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

#endif /* TARGET_PSP */
