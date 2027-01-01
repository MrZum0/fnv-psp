#include "gfx/gfx_internal.h"
#include "gfx/psp_vfpu.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef TARGET_PSP
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include <pspkernel.h>

/* Alternating Double-Buffered GU_DIRECT Display Lists — FULL 1 MiB EACH! */
static unsigned int __attribute__((aligned(64))) g_gu_list[2][262144];
static int g_gu_idx = 0;

typedef struct SpriteVert { uint32_t color; int16_t x, y, z; } SpriteVert;
#endif

static GfxDrawAudit g_draw_audit;
static GfxHudAudit  g_hud_audit;

GfxDrawAudit       *gfx_draw_audit_mut(void)     { return &g_draw_audit; }
const GfxDrawAudit *gfx_get_last_draw_audit(void){ return &g_draw_audit; }
GfxHudAudit        *gfx_hud_audit_mut(void)      { return &g_hud_audit; }
const GfxHudAudit  *gfx_get_last_hud_audit(void) { return &g_hud_audit; }

uint32_t gfx_theme_accent(uint8_t theme) {
    switch (theme) {
        case 1u: return 0xFF55FF48u; /* Classic Pip-Boy Green */
        case 2u: return 0xFFFFCC48u; /* Vault-Tec Blue */
        case 3u: return 0xFFF2F2F2u; /* Crisp White */
        default: return 0xFF42B6FFu; /* Authentic Mojave Amber (ABGR) */
    }
}

void gfx_hud_clamp_rect(int *x, int *y, int *w, int *h) {
    if (!x || !y || !w || !h) return;
    if (*w < 0) *w = 0;
    if (*h < 0) *h = 0;
    if (*w > SCR_WIDTH)  *w = SCR_WIDTH;
    if (*h > SCR_HEIGHT) *h = SCR_HEIGHT;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
    if (*x + *w > SCR_WIDTH)  *x = SCR_WIDTH - *w;
    if (*y + *h > SCR_HEIGHT) *y = SCR_HEIGHT - *h;
}

/* Complete 5x7 uppercase bitmap glyphs covering all HUD, VATS, Radio, & Boot ASCII symbols */
static uint8_t glyph_row(char ch, int row) {
    unsigned char u = (unsigned char)toupper((unsigned char)ch);
    static const uint8_t kDig[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E},
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}
    };
    static const uint8_t kAlp[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x12,0x12,0x0C},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}
    };
    if (row < 0 || row >= 7) return 0;
    if (u >= '0' && u <= '9') return kDig[u - '0'][row];
    if (u >= 'A' && u <= 'Z') return kAlp[u - 'A'][row];
    switch (u) {
        case ':': return (row == 2 || row == 5) ? 0x04 : 0;
        case ';': return (row == 2 || row == 5) ? 0x04 : ((row == 6) ? 0x08 : 0);
        case '.': return (row == 6) ? 0x04 : 0;
        case ',': return (row == 5) ? 0x04 : ((row == 6) ? 0x08 : 0);
        case '-': return (row == 3) ? 0x0E : 0;
        case '+': return (row == 3) ? 0x1F : ((row >= 1 && row <= 5) ? 0x04 : 0);
        case '/': return (uint8_t)(1u << (row < 5 ? (4 - row) : 0));
        case '[': return (row == 0 || row == 6) ? 0x0E : 0x08;
        case ']': return (row == 0 || row == 6) ? 0x0E : 0x02;
        case '(': return (row == 0 || row == 6) ? 0x02 : ((row == 1 || row == 5) ? 0x04 : 0x08);
        case ')': return (row == 0 || row == 6) ? 0x08 : ((row == 1 || row == 5) ? 0x04 : 0x02);
        case '>': return (row == 1 || row == 5) ? 0x08 : ((row == 2 || row == 4) ? 0x04 : ((row == 3) ? 0x02 : 0));
        case '<': return (row == 1 || row == 5) ? 0x02 : ((row == 2 || row == 4) ? 0x04 : ((row == 3) ? 0x08 : 0));
        case '*': return (row == 1 || row == 5) ? 0x15 : ((row == 2 || row == 4) ? 0x0E : ((row == 3) ? 0x1F : 0));
        case '?': return (row == 0) ? 0x0E : ((row == 1) ? 0x11 : ((row == 2) ? 0x02 : ((row == 3 || row == 4 || row == 6) ? 0x04 : 0)));
        case '=': return (row == 2 || row == 4) ? 0x1F : 0;
        case '"': return (row <= 1) ? 0x0A : 0;
        case '\'': return (row <= 1) ? 0x04 : 0;
        case '&': return (row == 0 || row == 3) ? 0x0C : ((row == 1 || row == 2) ? 0x12 : ((row == 4 || row == 5) ? 0x15 : 0x0D));
        case '!': return (row <= 4 || row == 6) ? 0x04 : 0;
        case '%': return (row == 0 || row == 6) ? 0x11 : ((row == 1) ? 0x12 : ((row == 3) ? 0x04 : ((row == 5) ? 0x09 : 0)));
        case '_': return (row == 6) ? 0x1F : 0;
        default: return 0;
    }
}

int gfx_glyph_has_pixels(char ch) {
    for (int r = 0; r < 7; r++) if (glyph_row(ch, r) != 0u) return 1;
    return 0;
}

void gfx_rect(int x, int y, int w, int h, uint32_t abgr) {
#ifdef TARGET_PSP
    if (w <= 0 || h <= 0) return;
    SpriteVert *v = (SpriteVert *)sceGuGetMemory(2 * sizeof(SpriteVert));
    v[0].color = abgr; v[0].x = (int16_t)x;       v[0].y = (int16_t)y;       v[0].z = 0;
    v[1].color = abgr; v[1].x = (int16_t)(x + w); v[1].y = (int16_t)(y + h); v[1].z = 0;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
#else
    (void)x; (void)y; (void)w; (void)h; (void)abgr;
#endif
}

void gfx_frame(int x, int y, int w, int h, uint32_t abgr) {
    gfx_rect(x, y, w, 1, abgr);
    gfx_rect(x, y + h - 1, w, 1, abgr);
    gfx_rect(x, y, 1, h, abgr);
    gfx_rect(x + w - 1, y, 1, h, abgr);
}

/* Batched single-draw-call string renderer (eliminates 500x per-pixel draw-call overhead!) */
void gfx_text(int x, int y, int scale, uint32_t abgr, const char *str) {
    if (!str || !str[0]) return;
    if (scale < 1) scale = 1;
    /* Pass 1: Count lit pixels so we allocate ONE exact GU_SPRITES vertex batch per string! */
    int npix = 0;
    int cx = x;
    for (const char *p = str; *p && cx < SCR_WIDTH; p++, cx += 6 * scale) {
        for (int r = 0; r < 7; r++) {
            uint8_t bits = glyph_row(*p, r);
            if (!bits) continue;
            for (int c = 0; c < 5; c++) if (bits & (0x10u >> c)) npix++;
        }
    }
    if (npix <= 0) return;
    if (npix > 1536) npix = 1536;
    g_hud_audit.text_draw_calls++;
    g_hud_audit.text_glyph_pixels += npix;

#ifdef TARGET_PSP
    SpriteVert *verts = (SpriteVert *)sceGuGetMemory((size_t)(npix * 2) * sizeof(SpriteVert));
    int vi = 0;
    cx = x;
    for (const char *p = str; *p && cx < SCR_WIDTH && vi < npix * 2; p++, cx += 6 * scale) {
        for (int r = 0; r < 7 && vi < npix * 2; r++) {
            uint8_t bits = glyph_row(*p, r);
            if (!bits) continue;
            int py = y + r * scale;
            for (int c = 0; c < 5 && vi < npix * 2; c++) {
                if (bits & (0x10u >> c)) {
                    int px = cx + c * scale;
                    verts[vi].color = abgr; verts[vi].x = (int16_t)px; verts[vi].y = (int16_t)py; verts[vi].z = 0;
                    verts[vi + 1].color = abgr; verts[vi + 1].x = (int16_t)(px + scale); verts[vi + 1].y = (int16_t)(py + scale); verts[vi + 1].z = 0;
                    vi += 2;
                }
            }
        }
    }
    if (vi > 0) {
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, vi, 0, verts);
    }
#else
    (void)y; (void)abgr;
#endif
}

void gfx_text_shadow(int x, int y, int scale, uint32_t abgr, const char *str) {
    gfx_text(x + 1, y + 1, scale, 0xD0000000u, str);
    gfx_text(x, y, scale, abgr, str);
}

void gfx_init(uint32_t edram_bytes) {
    memset(&g_draw_audit, 0, sizeof(g_draw_audit));
    memset(&g_hud_audit, 0, sizeof(g_hud_audit));
    gfx_texpool_reset(edram_bytes);

#ifdef TARGET_PSP
    g_gu_idx = 0;
    sceKernelDcacheWritebackInvalidateAll();
    sceGuInit();
    sceGuStart(GU_DIRECT, g_gu_list[0]);
    sceGuDrawBuffer(GU_PSM_5650, (void *)0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, (void *)(BUF_WIDTH * SCR_HEIGHT * 2), BUF_WIDTH);
    sceGuDepthBuffer((void *)(BUF_WIDTH * SCR_HEIGHT * 4), BUF_WIDTH);
    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuFrontFace(GU_CCW);
    sceGuShadeModel(GU_SMOOTH);
    sceGuEnable(GU_CULL_FACE);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuEnable(GU_BLEND);
    sceGuFog(30.0f, 86.0f, 0xFF8AB4D8u);
    sceGuEnable(GU_FOG);

    ScePspFVector3 sun = { 0.45f, 0.78f, 0.42f };
    sceGuAmbient(0xFFA8A098u);
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE, &sun);
    sceGuLightColor(0, GU_DIFFUSE, 0xFFFCEFE2u);
    sceGuEnable(GU_LIGHT0);
    sceGuDisable(GU_LIGHTING);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
#endif
}

void gfx_set_vram_limit(uint32_t edram_bytes) { gfx_texpool_reset(edram_bytes); }

void gfx_shutdown(void) {
#ifdef TARGET_PSP
    sceGuSync(0, 0);
    sceGuTerm();
#endif
}

void gfx_draw_boot_console(const EngineV2 *e) {
    g_hud_audit.boot_console_frames++;
    uint32_t acc = gfx_theme_accent(e ? e->cfg.hud_theme : 0u);
#ifdef TARGET_PSP
    sceGuStart(GU_DIRECT, g_gu_list[g_gu_idx]);
    sceGuClearColor(0xFF100C08u);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_FOG);
    sceGuEnable(GU_BLEND);
#endif
    gfx_rect(14, 14, 452, 244, 0xE614100Au);
    gfx_frame(14, 14, 452, 244, acc);
    gfx_text_shadow(28, 26, 2, acc, "FALLOUT: NEW VEGAS PSP");
    gfx_text(28, 46, 1, 0xFFD8D0C4u, "CLEAN-SLATE V2.0.0-ALPHA.1  BOOT DIAGNOSTICS");
    gfx_rect(28, 58, 424, 1, acc);
    if (e) {
        for (int i = 0; i < e->boot_log_count && i < 12; i++) {
            gfx_text(28, 68 + i * 14, 1, 0xFFEFE8DCu, e->boot_log[i]);
        }
    }
#ifdef TARGET_PSP
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
    g_gu_idx ^= 1;
#endif
}

#ifdef TARGET_PSP
static void build_camera_frustum(const EngineV2 *e, FnvRsFrustum *fr) {
    memset(fr, 0, sizeof(*fr));
    float fx = e->cam_look[0] - e->cam_pos[0];
    float fy = e->cam_look[1] - e->cam_pos[1];
    float fz = e->cam_look[2] - e->cam_pos[2];
    float fl = vfpu_sqrtf(fx * fx + fy * fy + fz * fz);
    if (fl < 1e-4f) { fx = 0.0f; fy = 0.0f; fz = 1.0f; fl = 1.0f; }
    fx /= fl; fy /= fl; fz /= fl;
    /* Right = normalize(cross(fwd, up)), Up = cross(right, fwd) */
    float rx = -fz, ry = 0.0f, rz = fx;
    float rl = vfpu_sqrtf(rx * rx + rz * rz);
    if (rl > 1e-4f) { rx /= rl; rz /= rl; } else { rx = 1.0f; rz = 0.0f; }
    float ux = ry * fz - rz * fy, uy = rz * fx - rx * fz, uz = rx * fy - ry * fx;
    float cx = e->cam_pos[0], cy = e->cam_pos[1], cz = e->cam_pos[2];
    float ffar = e->cfg.fog_far > 20.0f ? e->cfg.fog_far * 1.15f : 96.0f;
    /* Near plane (0) & Far plane (1) */
    fr->planes[0][0] =  fx; fr->planes[0][1] =  fy; fr->planes[0][2] =  fz; fr->planes[0][3] = -(fx * cx + fy * cy + fz * cz + 0.25f);
    fr->planes[1][0] = -fx; fr->planes[1][1] = -fy; fr->planes[1][2] = -fz; fr->planes[1][3] =  (fx * cx + fy * cy + fz * cz) + ffar;
    /* Left (2) / Right (3) / Bottom (4) / Top (5) generous 16:9 FOV planes */
    float hkx = 0.55f, hky = 0.85f;
    fr->planes[2][0] = fx * hkx + rx; fr->planes[2][1] = fy * hkx; fr->planes[2][2] = fz * hkx + rz;
    fr->planes[2][3] = -(fr->planes[2][0] * cx + fr->planes[2][1] * cy + fr->planes[2][2] * cz);
    fr->planes[3][0] = fx * hkx - rx; fr->planes[3][1] = fy * hkx; fr->planes[3][2] = fz * hkx - rz;
    fr->planes[3][3] = -(fr->planes[3][0] * cx + fr->planes[3][1] * cy + fr->planes[3][2] * cz);
    fr->planes[4][0] = fx * hky + ux; fr->planes[4][1] = fy * hky + uy; fr->planes[4][2] = fz * hky + uz;
    fr->planes[4][3] = -(fr->planes[4][0] * cx + fr->planes[4][1] * cy + fr->planes[4][2] * cz);
    fr->planes[5][0] = fx * hky - ux; fr->planes[5][1] = fy * hky - uy; fr->planes[5][2] = fz * hky - uz;
    fr->planes[5][3] = -(fr->planes[5][0] * cx + fr->planes[5][1] * cy + fr->planes[5][2] * cz);
    fr->eye[0] = cx; fr->eye[1] = cy; fr->eye[2] = cz;
    fr->detail_dist[0] = ffar;
    fr->detail_dist[1] = ffar * 0.78f;
    fr->detail_dist[2] = ffar * 0.55f;
}
#endif

void gfx_render_frame(EngineV2 *e) {
    if (!e) return;
    g_draw_audit.draw_calls = 0u;
#ifdef TARGET_PSP
    sceGuStart(GU_DIRECT, g_gu_list[g_gu_idx]);
    sceGuClearColor(e->cell_hdr.fog_abgr ? e->cell_hdr.fog_abgr : 0xFF8AB4D8u);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(e->cfg.fov > 45.0f ? e->cfg.fov : 65.0f, 16.0f / 9.0f, 0.25f, 180.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = { e->cam_pos[0], e->cam_pos[1], e->cam_pos[2] };
    ScePspFVector3 ctr = { e->cam_look[0], e->cam_look[1], e->cam_look[2] };
    ScePspFVector3 up  = { 0.0f, 1.0f, 0.0f };
    if (e->mode == MODE_TITLE) {
        eye.x = 0.0f; eye.y = 3.2f; eye.z = -9.0f;
        ctr.x = 0.0f; ctr.y = 2.0f; ctr.z = 12.0f;
    }
    sceGumLookAt(&eye, &ctr, &up);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_FOG);
    sceGuFog(e->cfg.fog_near, e->cfg.fog_far,
             e->cell_hdr.fog_abgr ? e->cell_hdr.fog_abgr : 0xFF8AB4D8u);
#endif

    gfx_sky_draw(e);
    if (e->mode == MODE_PLAY || e->mode == MODE_VATS || e->mode == MODE_DIALOGUE ||
        e->mode == MODE_PAUSE || e->mode == MODE_COMP_WHEEL || e->mode == MODE_WAIT_MENU ||
        e->mode == MODE_CHARGEN) {
        gfx_terrain_draw(e);
        e->perf_tot_refs = e->cell_ref_count;
        e->perf_vis_refs = 0u;
#ifdef TARGET_PSP
        /* Wire Rust 6-plane AABB frustum culling on PSP (#14)! */
        static FnvRsAabb g_boxes[MAX_CELL_REFS];
        static uint8_t   g_vis[MAX_CELL_REFS];
        FnvRsFrustum fr;
        build_camera_frustum(e, &fr);
        for (uint32_t i = 0; i < e->cell_ref_count; i++) {
            const Fnv2CellRef *rf = &e->cell_refs[i];
            float rad = 6.0f * (rf->scale > 0.25f ? rf->scale : 1.0f);
            g_boxes[i].min[0] = rf->pos[0] - rad; g_boxes[i].min[1] = rf->pos[1] - 2.0f; g_boxes[i].min[2] = rf->pos[2] - rad;
            g_boxes[i].max[0] = rf->pos[0] + rad; g_boxes[i].max[1] = rf->pos[1] + rad * 1.5f; g_boxes[i].max[2] = rf->pos[2] + rad;
            g_boxes[i].detail_group = rf->detail_group;
        }
        if (e->cell_ref_count > 0u) {
            uint32_t vis_n = fnv_rs_cull_aabbs_frustum(&fr, g_boxes, g_vis, e->cell_ref_count);
            e->frustum_culled_refs = e->cell_ref_count - vis_n;
        }
#endif
        for (uint32_t i = 0; i < e->cell_ref_count; i++) {
            const Fnv2CellRef *rf = &e->cell_refs[i];
            if (rf->model_id == 0u) continue;
            if (world_mem_get_flag(&e->world_mem, rf->form_id) & 0x01u) continue;
#ifdef TARGET_PSP
            if (!g_vis[i]) continue;
#endif
            int slot = gfx_mesh_acquire(e, rf->model_id);
            if (slot >= 0) {
                gfx_mesh_draw(e, slot, rf->txst_override_id, rf->pos, rf->rot,
                              rf->scale > 0.05f ? rf->scale : 1.0f, 0.0f, 0);
                e->perf_vis_refs++;
            }
        }
        for (uint32_t i = 0; i < e->actor_count; i++) {
            const WorldActor *a = &e->actors[i];
            if (!a->active || a->dead || a->model_id == 0u) continue;
            int slot = gfx_mesh_acquire(e, a->model_id);
            if (slot >= 0) {
                float rot[3] = { 0.0f, a->yaw, 0.0f };
                gfx_mesh_draw(e, slot, a->txst_override_id, a->pos, rot, 1.0f, a->anim_time, 1);
            }
        }
        const Fnv2ItemRec *arm = gameplay_find_item(e, e->stats.equipped_armor_form_id);
        uint32_t p_mdl = arm ? arm->model_id : fnv2_hash_str_ci("meshes/armor/vaultsuit/outfitm.nif");
        uint32_t p_tx  = arm ? arm->txst_override_id : 0u;
        int pslot = gfx_mesh_acquire(e, p_mdl);
        if (pslot >= 0) {
            float prot[3] = { 0.0f, e->player_yaw, 0.0f };
            gfx_mesh_draw(e, pslot, p_tx, e->player_pos, prot, 1.0f, (float)e->frame_count * 0.05f, 1);
        }
    }

#ifdef TARGET_PSP
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_FOG);
    sceGuEnable(GU_BLEND);
#endif
    if (e->mode == MODE_PIPBOY) gfx_pipboy_draw(e);
    else                        gfx_hud_draw(e);

#ifdef TARGET_PSP
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
    g_gu_idx ^= 1;
#endif
}
