#include "gfx/gfx_internal.h"
#include "gfx/psp_vfpu.h"

#include <stdlib.h>
#include <string.h>

#ifdef TARGET_PSP
#include <pspgu.h>
#include <pspgum.h>
#include <pspkernel.h>
#include <malloc.h>
#endif

#define MAX_MESH_CACHE 96u

typedef struct CachedMesh {
    int             used;
    uint32_t        model_id;
    uint32_t        last_tick;
    Fnv2ModelHeader hdr;
    Fnv2Submesh     submeshes[FNV2_MAX_SUBMESHES];
    Fnv2Vertex     *verts;
    Fnv2Vertex     *skin_verts; /* 64B-aligned runtime skinned scratch */
    uint16_t       *indices;
    Fnv2SkinWeight *weights;
    Fnv2ColTri     *col_tris;
} CachedMesh;

static CachedMesh g_meshes[MAX_MESH_CACHE];
static uint32_t   g_mesh_tick = 1u;

/* Cached compiled .panm humanoid walk clip (loaded from .ppak once) */
static Fnv2AnimHeader g_anim_hdr;
static Fnv2BoneKey   *g_anim_keys = NULL;
static int            g_anim_loaded = 0;

static void *alloc_aligned_64(size_t bytes) {
    size_t al = (bytes + 63u) & ~63u;
#ifdef TARGET_PSP
    return memalign(64, al);
#else
    return calloc(1, al);
#endif
}

static void free_mesh_slot(CachedMesh *m) {
    free(m->verts); free(m->skin_verts); free(m->indices);
    free(m->weights); free(m->col_tris);
    memset(m, 0, sizeof(*m));
}

static void ensure_panm_loaded(EngineV2 *e) {
    if (g_anim_loaded || !e) return;
    g_anim_loaded = 1;
    void *blob = NULL; uint32_t bsz = 0;
    uint32_t key = fnv2_hash_str_ci("humanoid_walk");
    if (pak_vfs_read_record(&e->vfs, FNV2_KIND_ANIM, key, &blob, &bsz) != 0) return;
    if (bsz < sizeof(Fnv2AnimHeader)) { free(blob); return; }
    Fnv2AnimHeader ah; memcpy(&ah, blob, sizeof(ah));
    uint64_t ksz = (uint64_t)ah.frame_count * (uint64_t)ah.bone_count * (uint64_t)sizeof(Fnv2BoneKey);
    if (ah.magic == FNV2_MAGIC_PANM && ah.frame_count > 0u && ah.frame_count <= 256u &&
        ah.bone_count >= 1u && ah.bone_count <= FNV2_MAX_HUMANOID_BONES &&
        (uint64_t)sizeof(ah) + ksz <= (uint64_t)bsz) {
        g_anim_keys = (Fnv2BoneKey *)malloc((size_t)ksz);
        if (g_anim_keys) {
            memcpy(g_anim_keys, (const uint8_t *)blob + sizeof(ah), (size_t)ksz);
            g_anim_hdr = ah;
        }
    }
    free(blob);
}

int gfx_mesh_acquire(EngineV2 *e, uint32_t model_id) {
    if (!e || model_id == 0u) return -1;
    for (uint32_t i = 0; i < MAX_MESH_CACHE; i++) {
        if (g_meshes[i].used && g_meshes[i].model_id == model_id) {
            g_meshes[i].last_tick = g_mesh_tick++;
            return (int)i;
        }
    }

    void *blob = NULL; uint32_t bsz = 0;
    if (pak_vfs_read_record(&e->vfs, FNV2_KIND_MODEL, model_id, &blob, &bsz) != 0) return -1;
    if (bsz < sizeof(Fnv2ModelHeader)) { free(blob); return -1; }
    Fnv2ModelHeader mh; memcpy(&mh, blob, sizeof(mh));
    if (mh.magic != FNV2_MAGIC_PMDL || mh.version != FNV2_FORMAT_VERSION ||
        mh.submesh_count == 0u || mh.submesh_count > FNV2_MAX_SUBMESHES ||
        mh.vertex_count == 0u || mh.vertex_count > 32768u ||
        mh.index_count < 3u || mh.index_count > 98304u ||
        mh.skin_weight_count > 32768u || mh.col_tri_count > 8192u) {
        free(blob); return -1;
    }

    uint64_t sm_sz = (uint64_t)mh.submesh_count * (uint64_t)sizeof(Fnv2Submesh);
    uint64_t v_sz  = (uint64_t)mh.vertex_count * (uint64_t)sizeof(Fnv2Vertex);
    uint64_t i_sz  = (((uint64_t)mh.index_count * 2u) + 3u) & ~3ull;
    uint64_t w_sz  = (uint64_t)mh.skin_weight_count * (uint64_t)sizeof(Fnv2SkinWeight);
    uint64_t c_sz  = (uint64_t)mh.col_tri_count * (uint64_t)sizeof(Fnv2ColTri);
    if ((uint64_t)sizeof(mh) + sm_sz + v_sz + i_sz + w_sz + c_sz > (uint64_t)bsz) { free(blob); return -1; }

    int slot = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < MAX_MESH_CACHE; i++) {
        if (!g_meshes[i].used) { slot = (int)i; break; }
        if (g_meshes[i].last_tick < oldest) { oldest = g_meshes[i].last_tick; slot = (int)i; }
    }
    if (slot < 0) { free(blob); return -1; }
    if (g_meshes[slot].used) free_mesh_slot(&g_meshes[slot]);

    CachedMesh *m = &g_meshes[slot];
    m->hdr = mh; m->model_id = model_id; m->last_tick = g_mesh_tick++;
    const uint8_t *p = (const uint8_t *)blob + sizeof(mh);
    memcpy(m->submeshes, p, (size_t)sm_sz); p += sm_sz;

    m->verts   = (Fnv2Vertex *)alloc_aligned_64((size_t)v_sz);
    m->indices = (uint16_t *)alloc_aligned_64((size_t)i_sz);
    if (!m->verts || !m->indices) { free_mesh_slot(m); free(blob); return -1; }
    memcpy(m->verts, p, (size_t)v_sz); p += v_sz;
    memcpy(m->indices, p, (size_t)mh.index_count * 2u); p += i_sz;

    if (w_sz) {
        m->weights = (Fnv2SkinWeight *)malloc((size_t)w_sz);
        m->skin_verts = (Fnv2Vertex *)alloc_aligned_64((size_t)v_sz);
        if (m->weights && m->skin_verts) {
            memcpy(m->weights, p, (size_t)w_sz);
            memcpy(m->skin_verts, m->verts, (size_t)v_sz);
        }
        p += w_sz;
    }
    if (c_sz) {
        m->col_tris = (Fnv2ColTri *)malloc((size_t)c_sz);
        if (m->col_tris) memcpy(m->col_tris, p, (size_t)c_sz);
    }
    free(blob);

#ifdef TARGET_PSP
    sceKernelDcacheWritebackRange(m->verts, (int)((v_sz + 63u) & ~63u));
    sceKernelDcacheWritebackRange(m->indices, (int)((i_sz + 63u) & ~63u));
#endif
    m->used = 1;
    return slot;
}

static int build_humanoid_bones(EngineV2 *e, float anim_t, float mats[FNV2_MAX_HUMANOID_BONES][12]) {
    ensure_panm_loaded(e);
    if (g_anim_keys && g_anim_hdr.frame_count > 0u) {
        float fps = (g_anim_hdr.fps > 1.0f) ? g_anim_hdr.fps : 24.0f;
        uint32_t fi = (uint32_t)(anim_t * fps) % g_anim_hdr.frame_count;
        uint32_t nb = g_anim_hdr.bone_count;
        for (uint32_t b = 0; b < FNV2_MAX_HUMANOID_BONES; b++) {
            memset(mats[b], 0, 12 * sizeof(float));
            const Fnv2BoneKey *k = (b < nb) ? &g_anim_keys[fi * nb + b] : NULL;
            float rx = k ? k->rx : 0.0f;
            float cx = vfpu_cosf(rx), sx = vfpu_sinf(rx);
            mats[b][0] = 1.0f;
            mats[b][5] = cx;  mats[b][6]  = -sx;
            mats[b][9] = sx;  mats[b][10] =  cx;
            mats[b][3] = k ? k->tx : 0.0f;
            mats[b][7] = k ? k->ty : 0.0f;
            mats[b][11]= k ? k->tz : 0.0f;
        }
        return 1;
    }
    float sw = vfpu_sinf(anim_t * 4.5f);
    for (uint32_t b = 0; b < FNV2_MAX_HUMANOID_BONES; b++) {
        memset(mats[b], 0, 12 * sizeof(float));
        mats[b][0] = 1.0f; mats[b][5] = 1.0f; mats[b][10] = 1.0f;
        if (b == 0u) mats[b][7] = 0.02f * (sw > 0.0f ? sw : -sw);
        else if (b == 4u) mats[b][11] =  0.05f * sw;
        else if (b == 6u) mats[b][11] = -0.05f * sw;
        else if (b == 8u) mats[b][11] =  0.08f * sw;
        else if (b == 10u) mats[b][11] = -0.08f * sw;
    }
    return 0;
}

void gfx_mesh_draw(EngineV2 *e, int slot, uint32_t txst_override_id,
                   const float pos[3], const float rot[3], float scale,
                   float anim_t, int is_char) {
    if (!e || slot < 0 || (uint32_t)slot >= MAX_MESH_CACHE || !g_meshes[slot].used) return;
    CachedMesh *m = &g_meshes[slot];
    Fnv2Vertex *draw_verts = m->verts;

    GfxDrawAudit *aud = gfx_draw_audit_mut();
    aud->skinned = 0u;
    aud->panm_used = 0u;
    if (is_char && m->weights && m->skin_verts && m->hdr.skin_weight_count == m->hdr.vertex_count) {
        float bones[FNV2_MAX_HUMANOID_BONES][12];
        aud->panm_used = (uint8_t)build_humanoid_bones(e, anim_t, bones);
#ifdef TARGET_PSP
        FnvRsSkinReq req;
        req.rest = (const FnvRsSkinVert *)m->verts;
        req.weights = (const FnvRsSkinWeight *)m->weights;
        req.bone_mats = bones;
        req.bone_count = FNV2_MAX_HUMANOID_BONES;
        req.out = (FnvRsSkinVert *)m->skin_verts;
        req.vert_count = m->hdr.vertex_count;
        fnv_rs_skin_verts_lbs(&req);
        uint32_t v_sz = m->hdr.vertex_count * (uint32_t)sizeof(Fnv2Vertex);
        sceKernelDcacheWritebackRange(m->skin_verts, (int)((v_sz + 63u) & ~63u));
        draw_verts = m->skin_verts;
#endif
        aud->skinned = 1u;
    }

#ifdef TARGET_PSP
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 tr = { pos[0], pos[1], pos[2] };
    ScePspFVector3 sc = { scale, scale, scale };
    sceGumTranslate(&tr);
    sceGumRotateY(rot[1]);
    if (rot[0] != 0.0f) sceGumRotateX(rot[0]);
    if (rot[2] != 0.0f) sceGumRotateZ(rot[2]);
    sceGumScale(&sc);
    sceGuEnable(GU_LIGHTING);
    sceGuColor(0xFFFFFFFFu);
#else
    (void)pos; (void)rot; (void)scale; (void)draw_verts;
#endif

    /* Resolve multi-submesh MODS target slot from equipped armor item when available */
    uint16_t override_slot = 0u;
    if (is_char && txst_override_id != 0u) {
        const Fnv2ItemRec *arm = gameplay_find_item(e, e->stats.equipped_armor_form_id);
        if (arm && arm->txst_override_id == txst_override_id && arm->sub_kind < m->hdr.submesh_count) {
            override_slot = arm->sub_kind;
        }
    }

    for (uint16_t s = 0; s < m->hdr.submesh_count; s++) {
        const Fnv2Submesh *sm = &m->submeshes[s];
        int use_override = (txst_override_id != 0u) && (s == override_slot || sm->tex_id == 0u);
        uint32_t tex_key = use_override ? txst_override_id : sm->tex_id;
        int tslot = gfx_texpool_acquire(e, tex_key);
        if (tslot < 0 && use_override && sm->tex_id != 0u) {
            tslot = gfx_texpool_acquire(e, sm->tex_id);
        }
        gfx_texpool_bind(tslot, sm->alpha_mode, sm->alpha_threshold, sm->double_sided);
        aud->draw_calls++;
#ifdef TARGET_PSP
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_8BIT |
                        GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D,
                        (int)sm->idx_count, m->indices + sm->first_idx, draw_verts);
#endif
    }

#ifdef TARGET_PSP
    sceGuDisable(GU_ALPHA_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_LIGHTING);
    sceGuEnable(GU_CULL_FACE);
#endif
}
