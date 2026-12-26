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
#define VRAM_FB_Z_END (BUF_WIDTH * SCR_HEIGHT * 6)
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

/* Helper to place a sub-box in a parent prop's local rotated frame */
static void draw_sub_box(Vec3 origin, float yaw, float lx, float ly, float lz,
                         float sx, float sy, float sz, uint32_t col) {
    float c = cosf(yaw), s = sinf(yaw);
    Vec3 wp = {
        origin.x + lx * c + lz * s,
        origin.y + ly,
        origin.z - lx * s + lz * c
    };
    draw_box_local(wp, (Vec3){ sx, sy, sz }, 0.0f, yaw, col);
}

static void draw_textured_box_uv(Vec3 pos, Vec3 scale, float ry, uint32_t tint, int tex_slot, float uv_rep) {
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

static int sphere_in_front(const EngineState *s, Vec3 center, float radius, float max_dist) {
    float fx = sinf(s->cam_yaw), fz = -cosf(s->cam_yaw);
    float dot = (center.x - s->cam_eye.x) * fx + (center.z - s->cam_eye.z) * fz;
    return (dot + radius > 0.2f && dot - radius < max_dist);
}

/* ============================================================================
 * 1. ANIMATED NON-T-POSE CHARACTERS + HEADS + WEAPONS + SECURITRONS
 * ============================================================================ */

static int actor_is_robot(const char *name) {
    if (!name) return 0;
    return (strstr(name, "VICTOR") || strstr(name, "YES MAN") || strstr(name, "SECURITRON") ||
            strstr(name, "SLIMM") || strstr(name, "VENDORTRON") || strstr(name, "ED-E") ||
            strstr(name, "ROBOSCORP")) ? 1 : 0;
}

static int actor_is_creature(const char *name) {
    if (!name) return 0;
    return (strstr(name, "GECKO") || strstr(name, "SCORP") || strstr(name, "DEATHCLAW")) ? 1 : 0;
}

static void draw_weapon_in_hand(Vec3 pos, float yaw, float py, const ActorPose *pose, int is_rifle) {
    if (pose->death_tilt > 0.25f) return;
    float gyaw = -yaw;
    float rx = cosf(yaw), rz = sinf(yaw);
    float fx = sinf(yaw), fz = -cosf(yaw);
    float bx = pos.x + rx * 0.30f + fx * (0.34f - pose->gun_kick * 0.12f);
    float by = py + 1.12f + pose->gun_kick * 0.08f;
    float bz = pos.z + rz * 0.30f + fz * (0.34f - pose->gun_kick * 0.12f);
    float blen = is_rifle ? 0.62f : 0.34f;
    /* Grip */
    draw_box_local((Vec3){ bx - fx * 0.08f, by - 0.10f, bz - fz * 0.08f },
                   (Vec3){ 0.06f, 0.13f, 0.08f }, 0.2f, gyaw, 0xFF283446u);
    /* Slide / Barrel */
    draw_box_local((Vec3){ bx + fx * (blen * 0.35f), by, bz + fz * (blen * 0.35f) },
                   (Vec3){ 0.07f, 0.09f, blen }, -pose->gun_kick * 0.9f, gyaw, 0xFF34383Eu);
    if (is_rifle) {
        draw_box_local((Vec3){ bx - fx * 0.14f, by - 0.03f, bz - fz * 0.14f },
                       (Vec3){ 0.07f, 0.10f, 0.24f }, 0.0f, gyaw, 0xFF2A4468u);
    }
    /* Muzzle flash burst */
    if (pose->gun_kick > 0.55f) {
        draw_box_local((Vec3){ bx + fx * (blen * 0.85f), by + 0.01f, bz + fz * (blen * 0.85f) },
                       (Vec3){ 0.18f, 0.18f, 0.18f }, 0.0f, gyaw, 0xFF55E0FFu);
    }
}

/*
 * Always draw a well-proportioned head (retail headhuman.pmdl if loaded, OR detailed
 * sculpted head + face + hair/hat) so NO character is EVER headless!
 */
static void draw_character_head(const EngineState *s, Vec3 pos, float yaw, float neck_y,
                                const ActorPose *pose, const char *actor_name, uint32_t skin_abgr) {
    if (pose->death_tilt > 0.6f) return;
    float gyaw = -yaw;

    /* Determine character hair/hat style */
    uint32_t hair_c = 0xFF223044u; /* Warm Mojave dark brown hair */
    int has_hat = 0;
    uint32_t hat_c = 0xFF364860u;
    if (actor_name) {
        if (strstr(actor_name, "DOC MITCHELL") || strstr(actor_name, "EASY PETE")) {
            hair_c = 0xFFA8B0B8u; /* Silver hair */
        } else if (strstr(actor_name, "BENNY")) {
            hair_c = 0xFF18181Eu; /* Slicked black hair */
        } else if (strstr(actor_name, "BOONE")) {
            has_hat = 1; hat_c = 0xFF22229Au; /* 1st Recon Red Beret! */
        } else if (strstr(actor_name, "SUNNY") || strstr(actor_name, "RINGO") || strstr(actor_name, "NASH")) {
            has_hat = 1; hat_c = 0xFF304B6Eu; /* Mojave cowboy hat */
        } else if (strstr(actor_name, "NCR") || strstr(actor_name, "HAYES") || strstr(actor_name, "MONROE")) {
            has_hat = 1; hat_c = 0xFF425E74u; /* NCR Trooper pith helmet */
        } else if (strstr(actor_name, "COBB") || strstr(actor_name, "POWDER") || strstr(actor_name, "CONVICT")) {
            has_hat = 1; hat_c = 0xFF2A323Au; /* Powder Ganger cap */
        } else if (strstr(actor_name, "KHAN") || strstr(actor_name, "JESSUP")) {
            has_hat = 1; hat_c = 0xFF242A38u; /* Great Khan spiked helmet */
        }
    }

    float hy = neck_y + pose->head_bob;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);

    /* Neck column connecting collar cleanly into jaw */
    draw_box_local((Vec3){ pos.x, hy - 0.06f, pos.z }, (Vec3){ 0.13f, 0.12f, 0.13f }, 0.0f, gyaw, mul_color(skin_abgr, 0.88f));

    if (s->head_model_idx >= 0 && s->head_model_idx < s->model_count &&
        s->models[s->head_model_idx].loaded && !s->models[s->head_model_idx].is_sliver) {
        const LoadedModel *hm = &s->models[s->head_model_idx];
        float h_span = hm->bounds_max[1] - hm->bounds_min[1];
        float h_norm = (h_span > 0.01f) ? (0.28f / h_span) : 1.0f;
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        ScePspFVector3 t = { pos.x, hy + 0.01f, pos.z };
        ScePspFVector3 sc = { h_norm, h_norm, h_norm };
        ScePspFVector3 piv = { -hm->hdr.bounds_center[0], -hm->bounds_min[1], -hm->hdr.bounds_center[2] };
        sceGumTranslate(&t);
        sceGumRotateY(gyaw);
        sceGumScale(&sc);
        sceGumTranslate(&piv);

        sceGuEnable(GU_LIGHTING);
        sceGuColor(skin_abgr);
        bind_tex_slot(hm->tex_slot >= 0 ? hm->tex_slot : s->char_tex_slot);
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                        GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                        (int)hm->hdr.index_count, hm->indices, hm->verts);
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDisable(GU_LIGHTING);
    } else {
        /* Sculpted multi-part humanoid head (jaw, cranium, eyes, brow, hair) */
        draw_box_local((Vec3){ pos.x, hy + 0.02f, pos.z }, (Vec3){ 0.24f, 0.27f, 0.24f }, 0.0f, gyaw, skin_abgr);
        /* Eyes & brow on front face */
        draw_box_local((Vec3){ pos.x + fx * 0.125f - rx * 0.055f, hy + 0.16f, pos.z + fz * 0.125f - rz * 0.055f },
                       (Vec3){ 0.04f, 0.03f, 0.02f }, 0.0f, gyaw, 0xFF1A1A1Au);
        draw_box_local((Vec3){ pos.x + fx * 0.125f + rx * 0.055f, hy + 0.16f, pos.z + fz * 0.125f + rz * 0.055f },
                       (Vec3){ 0.04f, 0.03f, 0.02f }, 0.0f, gyaw, 0xFF1A1A1Au);
        /* Nose bridge */
        draw_box_local((Vec3){ pos.x + fx * 0.13f, hy + 0.11f, pos.z + fz * 0.13f },
                       (Vec3){ 0.04f, 0.06f, 0.04f }, 0.0f, gyaw, mul_color(skin_abgr, 0.92f));
    }

    /* Hair cap / iconic Mojave hat perched cleanly on top of head */
    if (has_hat) {
        draw_box_local((Vec3){ pos.x, hy + 0.24f, pos.z }, (Vec3){ 0.36f, 0.04f, 0.36f }, 0.0f, gyaw, hat_c);
        draw_box_local((Vec3){ pos.x, hy + 0.27f, pos.z }, (Vec3){ 0.25f, 0.11f, 0.25f }, 0.0f, gyaw, mul_color(hat_c, 0.90f));
    } else {
        draw_box_local((Vec3){ pos.x - fx * 0.02f, hy + 0.22f, pos.z - fz * 0.02f },
                       (Vec3){ 0.26f, 0.09f, 0.26f }, 0.0f, gyaw, hair_c);
        draw_box_local((Vec3){ pos.x - fx * 0.10f, hy + 0.10f, pos.z - fz * 0.10f },
                       (Vec3){ 0.24f, 0.15f, 0.08f }, 0.0f, gyaw, hair_c);
    }
}

/*
 * Iconic Monowheel Securitron (Victor, Yes Man, Primm Slimm, Strip Securitrons, Vendortron)
 */
static void draw_securitron_rig(Vec3 pos, float yaw, const ActorPose *pose, const char *name, uint32_t tint) {
    float gyaw = -yaw;
    float py = pos.y + pose->pelvis_y;
    float fx = sinf(yaw), fz = -cosf(yaw);
    float rx = cosf(yaw), rz = sinf(yaw);
    uint32_t steel = mul_color(0xFF7A8692u, (tint == 0xFFFFFFFFu) ? 1.0f : 0.8f);
    if (tint != 0xFFFFFFFFu && tint != 0xFF707070u) steel = tint;
    uint32_t screen_c = 0xFF55E088u; /* Classic green Securitron CRT */
    if (name && strstr(name, "VICTOR")) screen_c = 0xFF55C4FFu; /* Victor's cowboy amber screen */
    if (name && strstr(name, "YES MAN")) screen_c = 0xFF66FFAAu;

    /* Monowheel tire + axle */
    draw_box_local((Vec3){ pos.x, py + 0.0f, pos.z }, (Vec3){ 0.22f, 0.56f, 0.56f }, 0.0f, gyaw, 0xFF222428u);
    draw_box_local((Vec3){ pos.x, py + 0.48f, pos.z }, (Vec3){ 0.18f, 0.28f, 0.20f }, 0.0f, gyaw, 0xFF545E68u);
    /* Wide armored chassis + CRT face display */
    draw_box_local((Vec3){ pos.x, py + 0.74f, pos.z }, (Vec3){ 0.78f, 0.78f, 0.52f }, pose->death_tilt, gyaw, steel);
    draw_box_local((Vec3){ pos.x + fx * 0.27f, py + 0.90f, pos.z + fz * 0.27f },
                   (Vec3){ 0.50f, 0.42f, 0.04f }, pose->death_tilt, gyaw, screen_c);
    /* Smiley eyes on CRT */
    draw_box_local((Vec3){ pos.x + fx * 0.30f - rx * 0.10f, py + 1.14f, pos.z + fz * 0.30f - rz * 0.10f },
                   (Vec3){ 0.07f, 0.07f, 0.02f }, 0.0f, gyaw, 0xFF102010u);
    draw_box_local((Vec3){ pos.x + fx * 0.30f + rx * 0.10f, py + 1.14f, pos.z + fz * 0.30f + rz * 0.10f },
                   (Vec3){ 0.07f, 0.07f, 0.02f }, 0.0f, gyaw, 0xFF102010u);
    /* Shoulder pauldrons + twin robot arms + antenna dish */
    draw_box_local((Vec3){ pos.x - rx * 0.54f, py + 0.92f, pos.z - rz * 0.54f },
                   (Vec3){ 0.22f, 0.52f, 0.24f }, pose->l_arm_pitch * 0.5f, gyaw, mul_color(steel, 0.85f));
    draw_box_local((Vec3){ pos.x + rx * 0.54f, py + 0.92f, pos.z + rz * 0.54f },
                   (Vec3){ 0.22f, 0.52f, 0.24f }, pose->r_arm_pitch * 0.5f, gyaw, mul_color(steel, 0.85f));
    draw_box_local((Vec3){ pos.x, py + 1.52f, pos.z }, (Vec3){ 0.32f, 0.16f, 0.28f }, 0.0f, gyaw, 0xFF444C56u);
    draw_box_local((Vec3){ pos.x + rx * 0.18f, py + 1.66f, pos.z + rz * 0.18f },
                   (Vec3){ 0.04f, 0.28f, 0.04f }, 0.0f, gyaw, 0xFF9AA4AEu);
}

/*
 * Render a real retail Fallout: New Vegas character .pmdl with:
 *  - Automatic live T-pose arm lowering (no more T-pose statues!)
 *  - Real-time walk-cycle leg & arm animation driven by ActorPose / .panm
 *  - Mounted head (retail headhuman.pmdl or sculpted face + hair/hat) so NO character is headless!
 */
static void draw_pmdl_character(const EngineState *s, Vec3 pos, float yaw, const ActorPose *pose,
                                const LoadedModel *m, uint32_t tint_abgr, int has_gun,
                                const char *actor_name) {
    if (!m->loaded || !m->verts || !m->indices) return;
    if (!sphere_in_front(s, pos, 2.5f, 85.0f)) return;

    float min_y = m->bounds_min[1], max_y = m->bounds_max[1];
    float span_y = max_y - min_y;
    if (span_y < 1e-4f) span_y = 1.0f;
    float cx = 0.5f * (m->bounds_min[0] + m->bounds_max[0]);
    float cz = 0.5f * (m->bounds_min[2] + m->bounds_max[2]);
    float half_x = 0.5f * (m->bounds_max[0] - m->bounds_min[0]);
    if (half_x < 1e-4f) half_x = 0.5f;

    /* Retail FNV outfit meshes span feet -> collar (~1.46m tall); head adds +0.29m = 1.75m total! */
    int is_robo = actor_is_robot(actor_name);
    int is_crea = actor_is_creature(actor_name);
    float target_body_h = (is_robo || is_crea) ? 1.72f : 1.44f;
    float norm = target_body_h / span_y;
    float py = pos.y + pose->pelvis_y;

    /* Detect T-pose arms (body width noticeably exceeds 0.72 * body height) */
    int is_tpose = (!is_robo && !is_crea && (half_x * 2.0f > span_y * 0.72f)) ? 1 : 0;

    uint32_t vc = m->hdr.vertex_count;
    FnvPspVertex *anim_v = NULL;
    if (!is_robo && !is_crea && vc <= 4096u) {
        anim_v = (FnvPspVertex *)sceGuGetMemory(vc * sizeof(FnvPspVertex));
        float sh_y = min_y + span_y * 0.84f;
        float hip_y = min_y + span_y * 0.48f;
        float sh_x = half_x * 0.30f;

        /* Precompute trig for arm lowering & walk-cycle limb swing */
        float c_ll = cosf(pose->l_leg_pitch), s_ll = sinf(pose->l_leg_pitch);
        float c_rl = cosf(pose->r_leg_pitch), s_rl = sinf(pose->r_leg_pitch);
        float c_la = cosf(pose->l_arm_pitch * 0.75f), s_la = sinf(pose->l_arm_pitch * 0.75f);
        float r_pitch = has_gun ? (-0.72f - pose->gun_kick * 0.45f) : (pose->r_arm_pitch * 0.75f);
        float c_ra = cosf(r_pitch), s_ra = sinf(r_pitch);
        float c_dtl = cosf(1.15f),  s_dtl = sinf(1.15f);
        float c_dtr = cosf(-1.12f), s_dtr = sinf(-1.12f);

        for (uint32_t i = 0; i < vc; i++) {
            FnvPspVertex v = m->verts[i];
            float ny = (v.y - min_y) / span_y;
            float dx = v.x - cx;
            float dz = v.z - cz;

            if (ny < 0.48f) {
                /* Smooth hip-to-ankle leg swing */
                float w = (0.48f - ny) / 0.14f;
                if (w > 1.0f) w = 1.0f;
                float dy = v.y - hip_y;
                float c = (dx < 0.0f) ? c_ll : c_rl;
                float sn = (dx < 0.0f) ? s_ll : s_rl;
                float ny2 = dy * c - dz * sn;
                float nz2 = dy * sn + dz * c;
                v.y = v.y + (hip_y + ny2 - v.y) * w;
                v.z = v.z + (cz + nz2 - v.z) * w;
            } else if (is_tpose && ny > 0.56f && fabsf(dx) > sh_x) {
                /* Smooth shoulder blend so T-pose arms fold down cleanly with zero armpit pinch! */
                float w = (fabsf(dx) - sh_x) / (half_x * 0.22f);
                if (w > 1.0f) w = 1.0f;
                int is_left = (dx < 0.0f);
                float px = is_left ? (cx - sh_x) : (cx + sh_x);
                float ax = v.x - px;
                float ay = v.y - sh_y;
                float az = dz;
                /* 1. Fold arm down around Z */
                float cd = is_left ? c_dtl : c_dtr;
                float sd = is_left ? s_dtl : s_dtr;
                float rx1 = ax * cd - ay * sd;
                float ry1 = ax * sd + ay * cd;
                /* 2. Swing arm forward/back around X */
                float ca = is_left ? c_la : c_ra;
                float sa = is_left ? s_la : s_ra;
                float ry2 = ry1 * ca - az * sa;
                float rz2 = ry1 * sa + az * ca;
                v.x = v.x + (px + rx1 - v.x) * w;
                v.y = v.y + (sh_y + ry2 - v.y) * w;
                v.z = v.z + (cz + rz2 - v.z) * w;
            } else {
                /* Subtle breathing/torso motion */
                v.y += pose->head_bob * (0.25f / norm);
            }
            anim_v[i] = v;
        }
    }

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = { pos.x, py, pos.z };
    ScePspFVector3 sc = { norm, norm, norm };
    ScePspFVector3 pivot = { -cx, -min_y, -cz };
    sceGumTranslate(&t);
    sceGumRotateY(-yaw);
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
                    (int)m->hdr.index_count, m->indices, anim_v ? anim_v : m->verts);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);

    /* Mount head cleanly on neck for EVERY humanoid (retail headhuman.pmdl or sculpted face + hair/hat!) */
    if (!is_robo && !is_crea) {
        uint32_t skin = 0xFF9AC2E4u;
        if (tint_abgr == 0xFF5555FFu) skin = 0xFF6060FFu;
        else if (tint_abgr == 0xFF707070u) skin = 0xFF707070u;
        draw_character_head(s, pos, yaw, py + target_body_h - 0.02f, pose, actor_name, skin);
    }

    if (has_gun) {
        draw_weapon_in_hand(pos, yaw, py, pose, (actor_name && strstr(actor_name, "BOONE")) ? 1 : 0);
    }
}

static void draw_posed_character(const EngineState *s, Vec3 pos, float yaw, const ActorPose *pose,
                                 uint32_t torso_c, uint32_t leg_c, uint32_t skin_c,
                                 int has_gun, const char *actor_name) {
    if (actor_is_robot(actor_name)) {
        draw_securitron_rig(pos, yaw, pose, actor_name, 0xFFFFFFFFu);
        return;
    }
    float gyaw = -yaw;
    float rx = cosf(yaw), rz = sinf(yaw);
    float py = pos.y + pose->pelvis_y;
    float death_rx = pose->death_tilt;

    /* Boots + Legs + Belt + Torso + Shoulders + Arms */
    draw_box_local((Vec3){ pos.x - rx * 0.13f, py + 0.0f, pos.z - rz * 0.13f },
                   (Vec3){ 0.18f, 0.72f, 0.20f }, pose->l_leg_pitch + death_rx, gyaw, leg_c);
    draw_box_local((Vec3){ pos.x + rx * 0.13f, py + 0.0f, pos.z + rz * 0.13f },
                   (Vec3){ 0.18f, 0.72f, 0.20f }, pose->r_leg_pitch + death_rx, gyaw, leg_c);
    draw_box_local((Vec3){ pos.x, py + 0.70f, pos.z },
                   (Vec3){ 0.44f, 0.10f, 0.28f }, pose->torso_pitch + death_rx, gyaw, 0xFF283038u);
    draw_box_local((Vec3){ pos.x, py + 0.78f, pos.z },
                   (Vec3){ 0.46f, 0.62f, 0.26f }, pose->torso_pitch + death_rx, gyaw, torso_c);
    draw_box_local((Vec3){ pos.x - rx * 0.31f, py + 0.80f, pos.z - rz * 0.31f },
                   (Vec3){ 0.15f, 0.56f, 0.16f }, pose->l_arm_pitch + death_rx, gyaw, torso_c);
    draw_box_local((Vec3){ pos.x + rx * 0.31f, py + 0.86f, pos.z + rz * 0.31f },
                   (Vec3){ 0.15f, 0.52f, 0.16f }, (has_gun ? -0.65f : pose->r_arm_pitch) + death_rx, gyaw, torso_c);

    draw_character_head(s, pos, yaw, py + 1.40f, pose, actor_name, skin_c);
    if (has_gun) draw_weapon_in_hand(pos, yaw, py, pose, 0);
}

/* ============================================================================
 * 2. MOJAVE SKY DOME, SUN, CANYON MESA HORIZON & ROLLING DESERT TERRAIN
 * ============================================================================ */

static void draw_mojave_sky(const EngineState *s) {
    if (s->in_interior) return;
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);

    uint32_t zenith = 0xFFB88856u;   /* Deep Mojave desert sky blue-amber */
    uint32_t mid    = 0xFF8AA8C6u;   /* Dusty desert blue-gold */
    uint32_t horiz  = s->sky_abgr ? s->sky_abgr : 0xFF72A4CEu;
    uint32_t mesa_c = 0xFF426282u;   /* Distant warm Mojave red-rock canyon rim */

    if (s->current_zone == ZONE_STRIP) {
        zenith = 0xFF24101Cu; mid = 0xFF3E1C30u; horiz = 0xFF4C2840u; mesa_c = 0xFF2C1A28u;
    } else if (s->current_zone == ZONE_SIERRA_MADRE) {
        zenith = 0xFF1A1448u; mid = 0xFF2E2268u; horiz = 0xFF382874u; mesa_c = 0xFF241A46u;
    } else if (s->current_zone == ZONE_BIG_MT) {
        zenith = 0xFF441810u; mid = 0xFF682C1Au; horiz = 0xFF5A2A1Au; mesa_c = 0xFF3C241Cu;
    }
    if (s->vats.active) {
        zenith = 0xFF244026u; mid = 0xFF365A38u; horiz = 0xFF3E6340u; mesa_c = 0xFF243A26u;
    }

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 follow = { s->player_pos.x, 0.0f, s->player_pos.z };
    sceGumTranslate(&follow);

    const int segs = 16;
    const float R = 175.0f;
    ColorVert *v = (ColorVert *)sceGuGetMemory((size_t)segs * 18 * sizeof(ColorVert));
    int idx = 0;
    for (int i = 0; i < segs; i++) {
        float a0 = ((float)i / (float)segs) * 6.2831853f;
        float a1 = ((float)(i + 1) / (float)segs) * 6.2831853f;
        float x0 = cosf(a0) * R, z0 = sinf(a0) * R;
        float x1 = cosf(a1) * R, z1 = sinf(a1) * R;
        /* Lower horizon band */
        v[idx++] = (ColorVert){ horiz, x0, -8.0f, z0 };
        v[idx++] = (ColorVert){ horiz, x1, -8.0f, z1 };
        v[idx++] = (ColorVert){ mid,   x1, 34.0f, z1 };
        v[idx++] = (ColorVert){ horiz, x0, -8.0f, z0 };
        v[idx++] = (ColorVert){ mid,   x1, 34.0f, z1 };
        v[idx++] = (ColorVert){ mid,   x0, 34.0f, z0 };
        /* Upper sky zenith dome */
        v[idx++] = (ColorVert){ mid,    x0, 34.0f, z0 };
        v[idx++] = (ColorVert){ mid,    x1, 34.0f, z1 };
        v[idx++] = (ColorVert){ zenith, x1 * 0.35f, 92.0f, z1 * 0.35f };
        v[idx++] = (ColorVert){ mid,    x0, 34.0f, z0 };
        v[idx++] = (ColorVert){ zenith, x1 * 0.35f, 92.0f, z1 * 0.35f };
        v[idx++] = (ColorVert){ zenith, x0 * 0.35f, 92.0f, z0 * 0.35f };
        /* Distant Mojave red-rock canyon mesa silhouette rim */
        float mh0 = 11.0f + 7.0f * sinf(a0 * 3.0f + 0.5f) + 4.0f * cosf(a0 * 7.0f);
        float mh1 = 11.0f + 7.0f * sinf(a1 * 3.0f + 0.5f) + 4.0f * cosf(a1 * 7.0f);
        v[idx++] = (ColorVert){ mul_color(mesa_c, 0.82f), x0 * 0.94f, -4.0f, z0 * 0.94f };
        v[idx++] = (ColorVert){ mul_color(mesa_c, 0.82f), x1 * 0.94f, -4.0f, z1 * 0.94f };
        v[idx++] = (ColorVert){ mesa_c,                   x1 * 0.94f, mh1,   z1 * 0.94f };
        v[idx++] = (ColorVert){ mul_color(mesa_c, 0.82f), x0 * 0.94f, -4.0f, z0 * 0.94f };
        v[idx++] = (ColorVert){ mesa_c,                   x1 * 0.94f, mh1,   z1 * 0.94f };
        v[idx++] = (ColorVert){ mesa_c,                   x0 * 0.94f, mh0,   z0 * 0.94f };
    }
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, idx, 0, v);

    /* Bright Mojave Sun disc (high southwest) */
    if (s->current_zone != ZONE_STRIP && s->current_zone != ZONE_SIERRA_MADRE) {
        draw_box_local((Vec3){ s->player_pos.x - 78.0f, 64.0f, s->player_pos.z + 96.0f },
                       (Vec3){ 12.0f, 12.0f, 12.0f }, 0.0f, 0.4f, 0xFFC2F0FFu);
    }

    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_FOG);
}

/*
 * Real Enclosed 4-Walled Interior Architecture:
 * Plank wood / carpet floor, 4 full walls with baseboards & molding, textured ceiling
 * with exposed rafters, glowing Mojave sunlight windows, and warm hanging lamps!
 */
static void draw_interior_room_shell(const EngineState *s) {
    float x0 = -8.0f, x1 = 8.0f, z0 = -9.5f, z1 = 5.6f, H = 3.75f;
    uint32_t wall_c   = 0xFF566E84u; /* Warm clinic wood/plaster */
    uint32_t wain_c   = 0xFF344A62u; /* Darker lower wood wainscot */
    uint32_t ceil_c   = 0xFF425468u;
    uint32_t beam_c   = 0xFF28384Cu;
    uint32_t floor_a  = 0xFF4A647Cu; /* Warm timber floorboards */
    uint32_t floor_b  = 0xFF405870u;
    uint32_t lamp_c   = 0xFF88DEFFu; /* Warm tungsten lamp glow */

    if (s->current_interior == INT_SALOON) {
        wall_c = 0xFF3E5674u; wain_c = 0xFF263850u; ceil_c = 0xFF304054u;
        floor_a = 0xFF3B526Cu; floor_b = 0xFF334860u;
    } else if (s->current_interior == INT_VIKKI_VANCE) {
        wall_c = 0xFF3A2C56u; wain_c = 0xFF261C3Cu; ceil_c = 0xFF282038u;
        floor_a = 0xFF322854u; floor_b = 0xFF2A2248u;
    } else if (s->current_interior == INT_THE_TOPS) {
        wall_c = 0xFF5A4E3Cu; wain_c = 0xFF3A3428u; ceil_c = 0xFF463E34u;
        floor_a = 0xFF4A5A32u; floor_b = 0xFF3E4E2Cu; lamp_c = 0xFFA0F0FFu;
    } else if (s->current_interior == INT_LUCKY_38) {
        wall_c = 0xFF343C40u; wain_c = 0xFF20282Cu; ceil_c = 0xFF222A2Eu;
        floor_a = 0xFF2C3E38u; floor_b = 0xFF243430u; lamp_c = 0xFF68FFA8u;
    }

    /* 1. Plank / Carpet Floor strictly bounded inside room walls (NO infinite void checkerboard!) */
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    const int tx = 8, tz = 8;
    float dx = (x1 - x0) / (float)tx, dz = (z1 - z0) / (float)tz;
    ColorVert *fv = (ColorVert *)sceGuGetMemory((size_t)tx * tz * 6 * sizeof(ColorVert));
    int fi = 0;
    for (int gz = 0; gz < tz; gz++) {
        for (int gx = 0; gx < tx; gx++) {
            float px0 = x0 + gx * dx, pz0 = z0 + gz * dz;
            uint32_t c = (gx & 1) ? floor_a : floor_b; /* Wood plank grain strips */
            if (s->current_interior == INT_THE_TOPS || s->current_interior == INT_VIKKI_VANCE) {
                c = ((gx + gz) & 1) ? floor_a : floor_b;
            }
            fv[fi++] = (ColorVert){ c, px0, 0.0f, pz0 };
            fv[fi++] = (ColorVert){ c, px0, 0.0f, pz0 + dz };
            fv[fi++] = (ColorVert){ c, px0 + dx, 0.0f, pz0 + dz };
            fv[fi++] = (ColorVert){ c, px0, 0.0f, pz0 };
            fv[fi++] = (ColorVert){ c, px0 + dx, 0.0f, pz0 + dz };
            fv[fi++] = (ColorVert){ c, px0 + dx, 0.0f, pz0 };
        }
    }
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, fi, 0, fv);

    /* 2. Full 4 Enclosed Perimeter Walls (North, South, West, East) + Lower Wainscot Trim */
    float mid_z = 0.5f * (z0 + z1), len_z = z1 - z0;
    float len_x = x1 - x0;
    if (s->world_tex_slot >= 0) {
        draw_textured_box_uv((Vec3){ 0.0f, 0.0f, z0 - 0.25f }, (Vec3){ len_x + 0.8f, H, 0.5f }, 0.0f, mul_color(wall_c, 1.35f), s->world_tex_slot, 3.0f);
        draw_textured_box_uv((Vec3){ 0.0f, 0.0f, z1 + 0.25f }, (Vec3){ len_x + 0.8f, H, 0.5f }, 0.0f, mul_color(wall_c, 1.30f), s->world_tex_slot, 3.0f);
        draw_textured_box_uv((Vec3){ x0 - 0.25f, 0.0f, mid_z }, (Vec3){ 0.5f, H, len_z + 0.8f }, 0.0f, mul_color(wall_c, 1.25f), s->world_tex_slot, 3.0f);
        draw_textured_box_uv((Vec3){ x1 + 0.25f, 0.0f, mid_z }, (Vec3){ 0.5f, H, len_z + 0.8f }, 0.0f, mul_color(wall_c, 1.25f), s->world_tex_slot, 3.0f);
    } else {
        draw_box_local((Vec3){ 0.0f, 0.0f, z0 - 0.25f }, (Vec3){ len_x + 0.8f, H, 0.5f }, 0.0f, 0.0f, wall_c);
        draw_box_local((Vec3){ 0.0f, 0.0f, z1 + 0.25f }, (Vec3){ len_x + 0.8f, H, 0.5f }, 0.0f, 0.0f, wall_c);
        draw_box_local((Vec3){ x0 - 0.25f, 0.0f, mid_z }, (Vec3){ 0.5f, H, len_z + 0.8f }, 0.0f, 0.0f, wall_c);
        draw_box_local((Vec3){ x1 + 0.25f, 0.0f, mid_z }, (Vec3){ 0.5f, H, len_z + 0.8f }, 0.0f, 0.0f, wall_c);
    }

    /* Baseboard & wooden wainscoting rails around all 4 walls */
    draw_box_local((Vec3){ 0.0f, 0.0f, z0 + 0.04f }, (Vec3){ len_x, 0.95f, 0.08f }, 0.0f, 0.0f, wain_c);
    draw_box_local((Vec3){ 0.0f, 0.0f, z1 - 0.04f }, (Vec3){ len_x, 0.95f, 0.08f }, 0.0f, 0.0f, wain_c);
    draw_box_local((Vec3){ x0 + 0.04f, 0.0f, mid_z }, (Vec3){ 0.08f, 0.95f, len_z }, 0.0f, 0.0f, wain_c);
    draw_box_local((Vec3){ x1 - 0.04f, 0.0f, mid_z }, (Vec3){ 0.08f, 0.95f, len_z }, 0.0f, 0.0f, wain_c);

    /* 3. Solid Ceiling + 4 Exposed Timber Rafters + 2 Warm Hanging Pendant Lamps! */
    draw_box_local((Vec3){ 0.0f, H, mid_z }, (Vec3){ len_x + 0.8f, 0.22f, len_z + 0.8f }, 0.0f, 0.0f, ceil_c);
    for (int b = 0; b < 4; b++) {
        float bz = z0 + 2.2f + (float)b * 3.5f;
        draw_box_local((Vec3){ 0.0f, H - 0.22f, bz }, (Vec3){ len_x, 0.22f, 0.24f }, 0.0f, 0.0f, beam_c);
    }
    const float lamp_z[2] = { -5.2f, 0.6f };
    for (int l = 0; l < 2; l++) {
        draw_box_local((Vec3){ 0.0f, H - 0.72f, lamp_z[l] }, (Vec3){ 0.06f, 0.72f, 0.06f }, 0.0f, 0.0f, 0xFF38424Cu);
        draw_box_local((Vec3){ 0.0f, H - 0.92f, lamp_z[l] }, (Vec3){ 0.68f, 0.22f, 0.68f }, 0.0f, 0.0f, 0xFF385270u);
        draw_box_local((Vec3){ 0.0f, H - 1.00f, lamp_z[l] }, (Vec3){ 0.42f, 0.14f, 0.42f }, 0.0f, 0.0f, lamp_c);
    }

    /* 4. Framed Mojave Sunlight Windows on West & East Walls (Doc Mitchell & Saloon) */
    if (s->current_interior == INT_DOC_MITCHELL || s->current_interior == INT_SALOON) {
        const float win_z[2] = { -5.5f, 0.2f };
        for (int w = 0; w < 2; w++) {
            /* West wall sunlit window */
            draw_box_local((Vec3){ x0 + 0.05f, 1.35f, win_z[w] }, (Vec3){ 0.10f, 1.30f, 1.75f }, 0.0f, 0.0f, beam_c);
            draw_box_local((Vec3){ x0 + 0.08f, 1.47f, win_z[w] }, (Vec3){ 0.06f, 1.06f, 1.50f }, 0.0f, 0.0f, 0xFF9CD8FFu);
            draw_box_local((Vec3){ x0 + 0.10f, 1.98f, win_z[w] }, (Vec3){ 0.05f, 0.06f, 1.55f }, 0.0f, 0.0f, beam_c);
            draw_box_local((Vec3){ x0 + 0.10f, 1.45f, win_z[w] }, (Vec3){ 0.05f, 1.10f, 0.06f }, 0.0f, 0.0f, beam_c);
            /* East wall sunlit window */
            draw_box_local((Vec3){ x1 - 0.05f, 1.35f, win_z[w] }, (Vec3){ 0.10f, 1.30f, 1.75f }, 0.0f, 0.0f, beam_c);
            draw_box_local((Vec3){ x1 - 0.08f, 1.47f, win_z[w] }, (Vec3){ 0.06f, 1.06f, 1.50f }, 0.0f, 0.0f, 0xFF9CD8FFu);
            draw_box_local((Vec3){ x1 - 0.10f, 1.98f, win_z[w] }, (Vec3){ 0.05f, 0.06f, 1.55f }, 0.0f, 0.0f, beam_c);
            draw_box_local((Vec3){ x1 - 0.10f, 1.45f, win_z[w] }, (Vec3){ 0.05f, 1.10f, 0.06f }, 0.0f, 0.0f, beam_c);
        }
    }
}

/*
 * Warm Sun-Baked Mojave Sand Terrain + Crisp Narrow I-15 / US-95 Highways!
 */
static void draw_desert_ground(const EngineState *s) {
    if (s->in_interior) {
        draw_interior_room_shell(s);
        return;
    }

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    const int tiles = 16;
    const float step = 7.5f;
    float ox = floorf(s->player_pos.x / step) * step - (float)(tiles / 2) * step;
    float oz = floorf(s->player_pos.z / step) * step - (float)(tiles / 2) * step;
    int gslot = (s->ground_tex_slot >= 0 && g_tex_slots[s->ground_tex_slot].used) ? s->ground_tex_slot :
                ((s->manifest.has_ground_ptex && g_tex_slots[0].used) ? 0 : -1);

    /* Warm sunlit Mojave sand base tint (prevents dark/black terrain even on darker retail DDS!) */
    uint32_t sand_base = 0xFF8CB4DCu; /* ABGR: warm golden desert sand */
    if (s->current_zone == ZONE_STRIP)        sand_base = 0xFF56545Cu;
    else if (s->current_zone == ZONE_SIERRA_MADRE) sand_base = 0xFF50485Cu;
    else if (s->current_zone == ZONE_ZION)    sand_base = 0xFF6688BCu;
    else if (s->current_zone == ZONE_BIG_MT)  sand_base = 0xFF68626Au;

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
                if (road == 2)      c = 0xFF72B8E8u; /* Faded amber highway stripe */
                else if (road == 1) c = 0xFF7C8288u; /* Sun-bleached Mojave highway asphalt */
                else {
                    float shade = 0.94f + (y00 + y11) * 0.04f;
                    if (shade < 0.80f) shade = 0.80f;
                    if (shade > 1.12f) shade = 1.12f;
                    c = mul_color(0xFFF6EADCu, shade);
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
            if (road == 2)      c = 0xFF56B8F0u;
            else if (road == 1) c = 0xFF5E6268u;
            else {
                float shade = (((gx + gz) & 1) ? 1.0f : 0.94f) + (y00 + y11) * 0.05f;
                c = mul_color(sand_base, shade);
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

/* ============================================================================
 * 3. MULTI-PART WESTERN/MOJAVE BUILDINGS, FURNITURE & LANDMARKS
 * ============================================================================ */

static void draw_western_building(const EngineState *s, const WorldProp *p) {
    /* Main textured wall structure */
    if (s->world_tex_slot >= 0) {
        draw_textured_box_uv(p->pos, p->scale, p->yaw, mul_color(p->color, 1.35f), s->world_tex_slot, 2.0f);
    } else {
        draw_box_local(p->pos, p->scale, 0.0f, p->yaw, p->color);
    }

    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    uint32_t trim_c = mul_color(p->color, 0.65f);
    uint32_t roof_c = 0xFF3A4450u; /* Corrugated weathered tin roof */
    uint32_t win_c  = 0xFF88D4FFu; /* Warm sunlit/lamp-lit window glass */

    /* Corrugated pitched/stepped roof + western false-front facade parapet */
    draw_sub_box(p->pos, p->yaw, 0.0f, h, 0.0f, w + 0.35f, 0.24f, d + 0.35f, roof_c);
    draw_sub_box(p->pos, p->yaw, 0.0f, h + 0.20f, d * 0.44f, w * 0.92f, 0.78f, 0.26f, mul_color(p->color, 0.88f));
    draw_sub_box(p->pos, p->yaw, 0.0f, h + 0.95f, d * 0.44f, w * 0.96f, 0.14f, 0.34f, trim_c);

    /* Wooden front signboard on false-front parapet */
    draw_sub_box(p->pos, p->yaw, 0.0f, h + 0.34f, d * 0.58f, w * 0.64f, 0.44f, 0.10f, 0xFF283E58u);
    draw_sub_box(p->pos, p->yaw, 0.0f, h + 0.42f, d * 0.63f, w * 0.54f, 0.26f, 0.06f, 0xFF52A8E8u);

    /* Wooden front porch deck, overhanging porch awning & 3 support posts */
    if (w >= 4.5f && d >= 3.5f) {
        draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, d * 0.5f + 0.65f, w * 0.96f, 0.18f, 1.35f, trim_c);
        draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.72f, d * 0.5f + 0.68f, w * 0.98f, 0.14f, 1.45f, roof_c);
        draw_sub_box(p->pos, p->yaw, -w * 0.42f, 0.16f, d * 0.5f + 1.18f, 0.16f, h * 0.72f - 0.16f, 0.16f, trim_c);
        draw_sub_box(p->pos, p->yaw,  0.0f,      0.16f, d * 0.5f + 1.18f, 0.16f, h * 0.72f - 0.16f, 0.16f, trim_c);
        draw_sub_box(p->pos, p->yaw,  w * 0.42f, 0.16f, d * 0.5f + 1.18f, 0.16f, h * 0.72f - 0.16f, 0.16f, trim_c);

        /* Warm framed front windows */
        draw_sub_box(p->pos, p->yaw, -w * 0.28f, h * 0.34f, d * 0.50f + 0.04f, 1.25f, 1.05f, 0.08f, trim_c);
        draw_sub_box(p->pos, p->yaw, -w * 0.28f, h * 0.38f, d * 0.50f + 0.07f, 1.05f, 0.88f, 0.05f, win_c);
        draw_sub_box(p->pos, p->yaw,  w * 0.28f, h * 0.34f, d * 0.50f + 0.04f, 1.25f, 1.05f, 0.08f, trim_c);
        draw_sub_box(p->pos, p->yaw,  w * 0.28f, h * 0.38f, d * 0.50f + 0.07f, 1.05f, 0.88f, 0.05f, win_c);
    }
}

static void draw_flush_door(const WorldProp *p) {
    /* Recessed framed wooden doorway with brass doorknob & subtle porch lantern */
    float w = p->scale.x, h = p->scale.y, d = p->scale.z;
    uint32_t frame_c = 0xFF203044u;
    uint32_t leaf_c  = p->color ? p->color : 0xFF304B6Eu;
    draw_sub_box(p->pos, p->yaw, -w * 0.48f, 0.0f, 0.0f, 0.14f, h + 0.12f, d + 0.10f, frame_c);
    draw_sub_box(p->pos, p->yaw,  w * 0.48f, 0.0f, 0.0f, 0.14f, h + 0.12f, d + 0.10f, frame_c);
    draw_sub_box(p->pos, p->yaw,  0.0f, h, 0.0f, w + 0.24f, 0.18f, d + 0.12f, frame_c);
    draw_sub_box(p->pos, p->yaw,  0.0f, 0.0f, 0.0f, w * 0.88f, h, d * 0.72f, leaf_c);
    /* Door inset trim panels & brass doorknob */
    draw_sub_box(p->pos, p->yaw,  0.0f, h * 0.52f, d * 0.38f, w * 0.58f, h * 0.34f, 0.06f, mul_color(leaf_c, 0.80f));
    draw_sub_box(p->pos, p->yaw,  w * 0.30f, h * 0.46f, d * 0.42f, 0.10f, 0.10f, 0.10f, 0xFF55C4FFu);
    draw_sub_box(p->pos, p->yaw,  w * 0.30f, h * 0.46f, -d * 0.42f, 0.10f, 0.10f, 0.10f, 0xFF55C4FFu);
    /* Warm overhead lantern */
    draw_sub_box(p->pos, p->yaw,  0.0f, h + 0.20f, d * 0.42f, 0.26f, 0.22f, 0.22f, 0xFF88DCFFu);
}

static void draw_water_tower(const WorldProp *p) {
    float h = p->scale.y;
    uint32_t leg_c = 0xFF444E58u;
    /* 4 steel trestle legs */
    draw_sub_box(p->pos, p->yaw, -1.0f, 0.0f, -1.0f, 0.22f, h * 0.62f, 0.22f, leg_c);
    draw_sub_box(p->pos, p->yaw,  1.0f, 0.0f, -1.0f, 0.22f, h * 0.62f, 0.22f, leg_c);
    draw_sub_box(p->pos, p->yaw, -1.0f, 0.0f,  1.0f, 0.22f, h * 0.62f, 0.22f, leg_c);
    draw_sub_box(p->pos, p->yaw,  1.0f, 0.0f,  1.0f, 0.22f, h * 0.62f, 0.22f, leg_c);
    /* Cross braces & wooden platform */
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.30f, 0.0f, 2.2f, 0.14f, 2.2f, leg_c);
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.60f, 0.0f, 3.2f, 0.22f, 3.2f, 0xFF3A4C62u);
    /* Wooden barrel water tank + steel bands + conical tin roof */
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.63f, 0.0f, 2.6f, h * 0.32f, 2.6f, 0xFF4C6886u);
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.72f, 0.0f, 2.72f, 0.12f, 2.72f, 0xFF282E36u);
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.85f, 0.0f, 2.72f, 0.12f, 2.72f, 0xFF282E36u);
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 0.95f, 0.0f, 3.0f, 0.35f, 3.0f, 0xFF4E5660u);
    draw_sub_box(p->pos, p->yaw, 0.0f, h * 1.00f, 0.0f, 1.8f, 0.45f, 1.8f, 0xFF444C56u);
}

static void draw_saguaro_cactus(const WorldProp *p) {
    uint32_t c = p->color ? p->color : 0xFF3A7042u;
    float h = p->scale.y;
    draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.38f, h, 0.38f, c);
    /* Left arm */
    draw_sub_box(p->pos, p->yaw, -0.34f, h * 0.44f, 0.0f, 0.42f, 0.24f, 0.26f, mul_color(c, 0.92f));
    draw_sub_box(p->pos, p->yaw, -0.48f, h * 0.48f, 0.0f, 0.24f, h * 0.34f, 0.26f, c);
    /* Right arm */
    draw_sub_box(p->pos, p->yaw,  0.34f, h * 0.56f, 0.0f, 0.40f, 0.24f, 0.26f, mul_color(c, 0.92f));
    draw_sub_box(p->pos, p->yaw,  0.46f, h * 0.60f, 0.0f, 0.24f, h * 0.28f, 0.26f, c);
}

static void draw_furniture_prop(const WorldProp *p) {
    switch (p->style) {
        case 1: /* Doc Mitchell's Exam Bed */
            draw_sub_box(p->pos, p->yaw, -1.15f, 0.0f, -0.60f, 0.10f, 0.55f, 0.10f, 0xFF424A52u);
            draw_sub_box(p->pos, p->yaw,  1.15f, 0.0f, -0.60f, 0.10f, 0.55f, 0.10f, 0xFF424A52u);
            draw_sub_box(p->pos, p->yaw, -1.15f, 0.0f,  0.60f, 0.10f, 0.55f, 0.10f, 0xFF424A52u);
            draw_sub_box(p->pos, p->yaw,  1.15f, 0.0f,  0.60f, 0.10f, 0.55f, 0.10f, 0xFF424A52u);
            draw_sub_box(p->pos, p->yaw, -1.22f, 0.35f, 0.0f,  0.12f, 0.85f, 1.38f, 0xFF32465Cu); /* Headboard */
            draw_sub_box(p->pos, p->yaw,  0.0f,  0.48f, 0.0f,  2.42f, 0.24f, 1.32f, 0xFFD0CCC4u); /* Mattress */
            draw_sub_box(p->pos, p->yaw,  0.35f, 0.68f, 0.0f,  1.65f, 0.08f, 1.34f, 0xFF42624Eu); /* Olive blanket */
            draw_sub_box(p->pos, p->yaw, -0.82f, 0.72f, 0.0f,  0.46f, 0.16f, 0.86f, 0xFFEAE6DEu); /* Pillow */
            break;
        case 2: /* Authentic Retro Vit-o-matic Vigor Tester Machine! */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f,  0.0f,  0.88f, 0.95f, 0.66f, 0xFF283E54u); /* Base wood/steel cabinet */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.95f, 0.06f, 0.92f, 0.16f, 0.74f, 0xFF4A5662u); /* Brass control shelf */
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.10f,-0.04f, 0.84f, 0.86f, 0.52f, 0xFF324B3Au); /* Upper retro green housing */
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.24f, 0.23f, 0.62f, 0.44f, 0.06f, 0xFF182218u); /* Recessed CRT bezel */
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.28f, 0.25f, 0.52f, 0.34f, 0.04f, 0xFF55C6FFu); /* Glowing amber Vigor dial */
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.96f,-0.04f, 0.78f, 0.18f, 0.48f, 0xFF3E6898u); /* Top marquee header */
            draw_sub_box(p->pos, p->yaw, 0.48f, 1.04f, 0.05f, 0.08f, 0.34f, 0.08f, 0xFF707880u); /* Lever arm */
            draw_sub_box(p->pos, p->yaw, 0.48f, 1.38f, 0.05f, 0.14f, 0.14f, 0.14f, 0xFF3838D8u); /* Red lever ball */
            break;
        case 3: /* Doc's Medical Desk + Desk Lamp + Supplies */
            draw_sub_box(p->pos, p->yaw, -0.82f, 0.0f, -0.42f, 0.12f, 0.78f, 0.12f, 0xFF2B3E56u);
            draw_sub_box(p->pos, p->yaw,  0.82f, 0.0f, -0.42f, 0.12f, 0.78f, 0.12f, 0xFF2B3E56u);
            draw_sub_box(p->pos, p->yaw, -0.82f, 0.0f,  0.42f, 0.12f, 0.78f, 0.12f, 0xFF2B3E56u);
            draw_sub_box(p->pos, p->yaw,  0.82f, 0.0f,  0.42f, 0.12f, 0.78f, 0.12f, 0xFF2B3E56u);
            draw_sub_box(p->pos, p->yaw,  0.0f,  0.76f, 0.0f,  1.95f, 0.10f, 1.05f, 0xFF3A5474u);
            draw_sub_box(p->pos, p->yaw,  0.58f, 0.86f, -0.18f, 0.16f, 0.34f, 0.16f, 0xFF425464u); /* Lamp stem */
            draw_sub_box(p->pos, p->yaw,  0.58f, 1.16f, -0.18f, 0.34f, 0.18f, 0.34f, 0xFF88DCFFu); /* Glowing shade */
            draw_sub_box(p->pos, p->yaw, -0.35f, 0.86f,  0.05f, 0.38f, 0.04f, 0.28f, 0xFFD8D4CCu); /* Clipboard */
            break;
        case 4: /* Padded Mojave Couch */
            draw_sub_box(p->pos, p->yaw,  0.0f,  0.0f,  0.0f,  2.10f, 0.44f, 0.92f, 0xFF385068u);
            draw_sub_box(p->pos, p->yaw,  0.0f,  0.44f,-0.34f, 2.10f, 0.56f, 0.24f, 0xFF32485Eu);
            draw_sub_box(p->pos, p->yaw, -0.96f, 0.42f, 0.0f,  0.22f, 0.34f, 0.90f, 0xFF2E4256u);
            draw_sub_box(p->pos, p->yaw,  0.96f, 0.42f, 0.0f,  0.22f, 0.34f, 0.90f, 0xFF2E4256u);
            break;
        case 5: /* Medical Shelf / Bookshelf */
            draw_sub_box(p->pos, p->yaw,  0.0f, 0.0f, -0.22f, 1.65f, 2.05f, 0.12f, 0xFF2B3C50u);
            draw_sub_box(p->pos, p->yaw, -0.78f,0.0f,  0.0f,  0.12f, 2.05f, 0.52f, 0xFF32465Cu);
            draw_sub_box(p->pos, p->yaw,  0.78f,0.0f,  0.0f,  0.12f, 2.05f, 0.52f, 0xFF32465Cu);
            for (int sh = 0; sh < 4; sh++) {
                float sy = 0.35f + (float)sh * 0.52f;
                draw_sub_box(p->pos, p->yaw, 0.0f, sy, 0.0f, 1.56f, 0.08f, 0.48f, 0xFF3E5670u);
                if (sh < 3) {
                    draw_sub_box(p->pos, p->yaw, -0.40f, sy + 0.08f, 0.02f, 0.26f, 0.26f, 0.22f, 0xFF426A99u);
                    draw_sub_box(p->pos, p->yaw,  0.25f, sy + 0.08f, 0.02f, 0.36f, 0.22f, 0.22f, 0xFF487854u);
                }
            }
            break;
        case 6: /* Prospector Saloon Bar Counter + Barstools */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, p->scale.x, 1.02f, p->scale.z, 0xFF2B4668u);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.02f, 0.0f, p->scale.x + 0.22f, 0.12f, p->scale.z + 0.24f, 0xFF3D5E84u);
            for (int st = -2; st <= 2; st++) {
                float sx = (float)st * 1.15f;
                draw_sub_box(p->pos, p->yaw, sx, 0.0f, 0.92f, 0.12f, 0.68f, 0.12f, 0xFF4A545Eu);
                draw_sub_box(p->pos, p->yaw, sx, 0.68f, 0.92f, 0.42f, 0.10f, 0.42f, 0xFF30386Cu);
            }
            break;
        case 7: /* Green-Felt Poker Table + 2 Chairs */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 0.34f, 0.78f, 0.34f, 0xFF283E58u);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.78f, 0.0f, 1.56f, 0.12f, 1.56f, 0xFF385272u);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.89f, 0.0f, 1.32f, 0.04f, 1.32f, 0xFF326E3Au);
            draw_sub_box(p->pos, p->yaw, -1.05f, 0.0f, 0.0f, 0.46f, 0.46f, 0.46f, 0xFF30445Cu);
            draw_sub_box(p->pos, p->yaw,  1.05f, 0.0f, 0.0f, 0.46f, 0.46f, 0.46f, 0xFF30445Cu);
            break;
        case 8: /* Glowing Retro Jukebox */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 1.05f, 1.75f, 0.72f, 0xFF2A3E5Eu);
            draw_sub_box(p->pos, p->yaw, -0.48f, 0.18f, 0.35f, 0.12f, 1.42f, 0.10f, 0xFF55C6FFu);
            draw_sub_box(p->pos, p->yaw,  0.48f, 0.18f, 0.35f, 0.12f, 1.42f, 0.10f, 0xFF55C6FFu);
            draw_sub_box(p->pos, p->yaw,  0.0f,  0.30f, 0.35f, 0.72f, 0.64f, 0.08f, 0xFF4284B8u);
            draw_sub_box(p->pos, p->yaw,  0.0f,  1.12f, 0.35f, 0.68f, 0.44f, 0.08f, 0xFF88F0FFu);
            break;
        case 9: /* Vikki & Vance Vintage 1930s Death Car on Display Plinth! */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 4.6f, 0.24f, 2.5f, 0xFF2A1E48u); /* Velvet plinth */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.42f, 0.0f, 3.8f, 0.62f, 1.65f, 0xFF303878u); /* Sedan lower hull */
            draw_sub_box(p->pos, p->yaw,-0.25f,1.04f, 0.0f, 2.05f, 0.62f, 1.48f, 0xFF283068u); /* Cabin roof */
            draw_sub_box(p->pos, p->yaw, 0.78f,1.08f, 0.0f, 0.08f, 0.48f, 1.30f, 0xFF90B8C8u); /* Windshield */
            draw_sub_box(p->pos, p->yaw,-1.25f,0.22f,-0.82f, 0.62f, 0.62f, 0.24f, 0xFF1E2024u); /* Wheels */
            draw_sub_box(p->pos, p->yaw, 1.25f,0.22f,-0.82f, 0.62f, 0.62f, 0.24f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw,-1.25f,0.22f, 0.82f, 0.62f, 0.62f, 0.24f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw, 1.25f,0.22f, 0.82f, 0.62f, 0.62f, 0.24f, 0xFF1E2024u);
            draw_sub_box(p->pos, p->yaw, 1.92f,0.58f,-0.52f, 0.14f, 0.18f, 0.18f, 0xFF88E0FFu); /* Headlights */
            draw_sub_box(p->pos, p->yaw, 1.92f,0.58f, 0.52f, 0.14f, 0.18f, 0.18f, 0xFF88E0FFu);
            break;
        case 10: /* Casino Slot Machine Bank */
            for (int m = -1; m <= 1; m++) {
                float mz = (float)m * 1.15f;
                draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, mz, 0.92f, 1.72f, 0.88f, 0xFF425264u);
                draw_sub_box(p->pos, p->yaw, 0.46f, 0.92f, mz, 0.08f, 0.46f, 0.64f, 0xFF88E6FFu);
                draw_sub_box(p->pos, p->yaw,-0.46f, 0.92f, mz, 0.08f, 0.46f, 0.64f, 0xFF88E6FFu);
            }
            break;
        case 11: /* Mr. House's Towering Lucky 38 Mainframe CRT Screen! */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 3.8f, 0.55f, 2.2f, 0xFF2A343Au); /* Pedestal */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.55f, 0.0f, 2.9f, 2.85f, 1.1f, 0xFF36464Eu); /* Monolith casing */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.85f, 0.58f, 2.25f, 2.20f, 0.08f, 0xFF14341Eu); /* Screen cavity */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.96f, 0.62f, 2.02f, 1.98f, 0.05f, 0xFF56E87Au); /* Glowing emerald CRT */
            /* Stylized Mr. House silhouette portrait inside the emerald monitor! */
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.10f, 0.66f, 1.05f, 0.72f, 0.04f, 0xFF184824u); /* Suit shoulders */
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.85f, 0.66f, 0.56f, 0.68f, 0.04f, 0xFF226032u); /* Face silhouette */
            draw_sub_box(p->pos, p->yaw, 0.0f, 2.00f, 0.69f, 0.28f, 0.07f, 0.03f, 0xFF103018u); /* Iconic mustache */
            break;
        case 13: /* Flat Decorative Floor Rug */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.015f, 0.0f, p->scale.x, 0.03f, p->scale.z, p->color);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.025f, 0.0f, p->scale.x * 0.78f, 0.02f, p->scale.z * 0.78f, mul_color(p->color, 1.25f));
            break;
        case 15: /* The Aces Theater Stage */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, p->scale.x, 0.58f, p->scale.z, 0xFF3E3454u);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.58f, -p->scale.z * 0.45f, p->scale.x * 0.94f, 2.95f, 0.22f, 0xFF34246Au);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.58f, p->scale.z * 0.46f, p->scale.x * 0.90f, 0.14f, 0.14f, 0xFF70D8FFu);
            break;
        case 16: /* Art-Deco Illuminated Casino Pillar */
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.0f, 0.0f, 1.15f, 0.35f, 1.15f, 0xFF3A444Cu);
            draw_sub_box(p->pos, p->yaw, 0.0f, 0.35f, 0.0f, 0.85f, 3.10f, 0.85f, p->color);
            draw_sub_box(p->pos, p->yaw, 0.0f, 1.65f, 0.0f, 0.98f, 0.18f, 0.98f, 0xFF80EEFFu);
            draw_sub_box(p->pos, p->yaw, 0.0f, 3.40f, 0.0f, 1.20f, 0.35f, 1.20f, 0xFF55C4FFu);
            break;
        default:
            draw_box_local(p->pos, p->scale, 0.0f, p->yaw, p->color);
            if (p->kind == 7) {
                draw_box_local((Vec3){ p->pos.x, p->pos.y + p->scale.y + 0.06f, p->pos.z },
                               (Vec3){ p->scale.x * 0.90f, 0.14f, p->scale.z * 0.90f }, 0.0f, p->yaw, 0xFF80F0FFu);
            }
            break;
    }
}

static void draw_pmdl_prop(const EngineState *s, const WorldProp *p, const LoadedModel *m) {
    if (!m->loaded || !m->verts || !m->indices) return;
    if (!sphere_in_front(s, p->pos, p->scale.x + p->scale.z + 6.0f, 110.0f)) return;

    float target_r = (p->scale.x + p->scale.z) * 0.42f;
    if (target_r < 0.7f) target_r = 0.7f;
    if (target_r > 2.4f) target_r = 2.4f; /* Keep retail boulder/crate scale well-proportioned */
    float norm = (m->hdr.bounds_radius > 0.1f) ? (target_r / m->hdr.bounds_radius) : 1.0f;

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = { p->pos.x, p->pos.y, p->pos.z };
    ScePspFVector3 sc = { norm, norm, norm };
    ScePspFVector3 pivot = { -m->hdr.bounds_center[0], -m->bounds_min[1], -m->hdr.bounds_center[2] };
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

static void draw_mojave_skyline(const EngineState *s) {
    if (s->in_interior || !s->open_world_active) return;

    float dx = 10.0f - s->player_pos.x, dz = -134.5f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ 10.0f, 0.0f, -134.5f }, (Vec3){ 5.2f, 24.0f, 5.2f }, 0.0f, 0.0f, 0xFF666A78u);
        draw_box_local((Vec3){ 10.0f, 20.0f, -134.5f }, (Vec3){ 11.5f, 2.4f, 11.5f }, 0.0f, 0.0f, 0xFF42B6FFu);
    }
    dx = 92.0f - s->player_pos.x; dz = 49.0f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ 92.0f, 0.0f, 49.0f }, (Vec3){ 4.5f, 13.5f, 5.5f }, 0.0f, 0.0f, 0xFF3A883Cu);
        draw_box_local((Vec3){ 92.0f, 11.5f, 52.0f }, (Vec3){ 3.5f, 2.8f, 5.2f }, 0.0f, 0.0f, 0xFF4AA44Cu);
    }
    dx = -66.0f - s->player_pos.x; dz = 107.0f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ -66.0f, 0.0f, 107.0f }, (Vec3){ 9.5f, 9.0f, 7.5f }, 0.0f, 0.0f, 0xFF425A88u);
        draw_box_local((Vec3){ -70.0f, 8.5f, 112.0f }, (Vec3){ 1.4f, 1.0f, 14.0f }, 0.0f, 0.15f, 0xFF4278A8u);
    }
    dx = 85.0f - s->player_pos.x; dz = 4.0f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ 85.0f, 0.0f, 4.0f }, (Vec3){ 4.2f, 16.0f, 4.2f }, 0.0f, 0.0f, 0xFF6A7A88u);
        draw_box_local((Vec3){ 85.0f, 14.5f, 4.0f }, (Vec3){ 6.4f, 1.8f, 6.4f }, 0.0f, 0.0f, 0xFF66E6FFu);
    }
    dx = -75.0f - s->player_pos.x; dz = 27.0f - s->player_pos.z;
    if (dx * dx + dz * dz > 1600.0f) {
        draw_box_local((Vec3){ -75.0f, 0.0f, 27.0f }, (Vec3){ 2.8f, 9.5f, 2.8f }, 0.0f, 0.0f, 0xFF5C6C7Eu);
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
    sceGuFog(48.0f, 175.0f, 0xFF6B9EC8u);
    sceGuEnable(GU_FOG);

    ScePspFVector3 sun_dir = { 0.45f, 0.78f, 0.42f };
    sceGuAmbient(0xFF989088u);
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE, &sun_dir);
    sceGuLightColor(0, GU_DIFFUSE, 0xFFF8EDE0u);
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

    uint32_t sky = s->vats.active ? 0xFF3E6340u : (s->sky_abgr ? s->sky_abgr : 0xFF72A4CEu);
    float fog_near = s->in_interior ? 22.0f : 52.0f;
    float fog_far  = s->in_interior ? 42.0f : 185.0f;
    sceGuFog(fog_near, fog_far, s->vats.active ? 0xFF3E6340u : (s->fog_abgr ? s->fog_abgr : sky));
    sceGuClearColor(sky);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(58.0f, (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.35f, s->in_interior ? 45.0f : 220.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = { s->cam_eye.x, s->cam_eye.y, s->cam_eye.z };
    ScePspFVector3 ctr = { s->cam_look.x, s->cam_look.y, s->cam_look.z };
    ScePspFVector3 up  = { 0.0f, 1.0f, 0.0f };
    sceGumLookAt(&eye, &ctr, &up);

    draw_mojave_sky(s);

    sceGuEnable(GU_DEPTH_TEST);
    if (s->in_interior) sceGuDisable(GU_FOG); /* Crisp warm interiors without foggy void! */
    else sceGuEnable(GU_FOG);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);

    draw_desert_ground(s);
    draw_mojave_skyline(s);

    for (int i = 0; i < s->prop_count; i++) {
        const WorldProp *p = &s->props[i];
        if (!sphere_in_front(s, p->pos, p->scale.x + p->scale.z + 4.0f, 115.0f)) continue;
        if (p->style > 0) {
            draw_furniture_prop(p);
        } else if (p->kind == 6) {
            draw_flush_door(p);
        } else if (p->kind == 1 && p->label[0] && strstr(p->label, "WATER TOWER")) {
            draw_water_tower(p);
        } else if (p->kind == 3) {
            draw_saguaro_cactus(p);
        } else if (p->model_idx >= 0 && p->model_idx < s->model_count) {
            draw_pmdl_prop(s, p, &s->models[p->model_idx]);
        } else if (p->kind == 0 && !s->in_interior &&
                   !(p->label[0] && (strstr(p->label, "DINKY") || strstr(p->label, "WALL") || strstr(p->label, "MIRROR")))) {
            draw_western_building(s, p);
        } else if (p->kind == 5) {
            /* Detailed military/Mojave supply footlocker with metal straps & brass latch */
            uint32_t c = p->looted ? 0xFF343C44u : p->color;
            draw_box_local(p->pos, p->scale, 0.0f, p->yaw, c);
            draw_sub_box(p->pos, p->yaw, 0.0f, p->scale.y * 0.78f, 0.0f, p->scale.x + 0.06f, 0.08f, p->scale.z + 0.06f, 0xFF242A30u);
            draw_sub_box(p->pos, p->yaw, 0.0f, p->scale.y * 0.72f, p->scale.z * 0.52f, 0.16f, 0.14f, 0.06f, 0xFF55C4FFu);
        } else {
            draw_furniture_prop(p);
        }
    }

    /* Render Courier 6 (animated, de-T-posed, WITH head & weapon!) */
    if (s->player_model_idx >= 0 && s->player_model_idx < s->model_count &&
        s->models[s->player_model_idx].loaded) {
        draw_pmdl_character(s, s->player_pos, s->player_yaw, &s->player_pose,
                            &s->models[s->player_model_idx], 0xFFFFFFFFu, 1, "COURIER");
    } else {
        draw_posed_character(s, s->player_pos, s->player_yaw, &s->player_pose,
                             0xFF8A5226u, 0xFF423A32u, 0xFF9AC2E4u, 1, "COURIER");
    }

    /* Render Mojave NPCs & Enemies (animated, de-T-posed, WITH heads / Securitron rigs!) */
    for (int i = 0; i < s->enemy_count; i++) {
        const ActorEntity *e = &s->enemies[i];
        if (!e->active) continue;
        int is_vats_sel = (s->vats.active && s->vats.target_idx == i);

        uint32_t tint = 0xFFFFFFFFu;
        if (e->dying) tint = 0xFF707070u;
        else if (e->hit_flash_timer > 0.0f) tint = 0xFF5555FFu;
        else if (is_vats_sel) tint = 0xFF66FF88u;

        if (actor_is_robot(e->name) && (e->model_idx < 0 || !strstr(s->models[e->model_idx].rel_path, "securitron"))) {
            draw_securitron_rig(e->pos, e->yaw, &e->pose, e->name, tint);
        } else if (e->model_idx >= 0 && e->model_idx < s->model_count && s->models[e->model_idx].loaded) {
            /* Subtle faction tinting when reusing a shared retail outfit mesh */
            if (tint == 0xFFFFFFFFu) {
                if (strstr(e->name, "DOC MITCHELL")) tint = 0xFFE4DDD4u;
                else if (strstr(e->name, "NCR") || strstr(e->name, "BOONE")) tint = 0xFFCBD4B8u;
                else if (strstr(e->name, "BENNY")) tint = 0xFFF0F0F0u;
                else if (e->is_hostile) tint = 0xFFDCC4B8u;
            }
            draw_pmdl_character(s, e->pos, e->yaw, &e->pose, &s->models[e->model_idx],
                                tint, e->is_hostile || strstr(e->name, "BOONE") || strstr(e->name, "SUNNY"),
                                e->name);
        } else {
            uint32_t tc = e->is_hostile ? 0xFF36428Cu : 0xFF4F6B50u;
            if (strstr(e->name, "DOC MITCHELL")) tc = 0xFFB8B4A8u;
            else if (strstr(e->name, "BENNY")) tc = 0xFFDCDCE0u;
            else if (strstr(e->name, "NCR") || strstr(e->name, "BOONE")) tc = 0xFF48667Eu;
            if (e->dying) tc = 0xFF3B3B3Bu;
            else if (e->hit_flash_timer > 0.0f) tc = 0xFF4040FFu;
            else if (is_vats_sel) tc = 0xFF45FF70u;
            draw_posed_character(s, e->pos, e->yaw, &e->pose,
                                 tc, 0xFF3A3530u, 0xFF9AC2E4u, e->is_hostile, e->name);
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
