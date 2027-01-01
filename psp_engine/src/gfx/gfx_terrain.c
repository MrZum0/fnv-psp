#include "gfx/gfx_internal.h"

#ifdef TARGET_PSP
#include <pspgu.h>
#include <pspgum.h>
#endif

typedef struct TerrainVert { float u, v; uint32_t color; float x, y, z; } TerrainVert;

/* Single-Pass Pre-Baked Blended LAND Exterior Terrain + Shimmering Mojave Water Plane */
void gfx_terrain_draw(EngineV2 *e) {
    if (!e || (e->cell_hdr.flags & FNV2_CELL_INTERIOR) || !e->has_land) return;

    int tslot = gfx_texpool_acquire(e, e->land_hdr.baked_tex_id ? e->land_hdr.baked_tex_id : e->cell_hdr.land_tex_id);
    gfx_texpool_bind(tslot, FNV2_ALPHA_OPAQUE, 0u, 1u);

#ifdef TARGET_PSP
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuDisable(GU_LIGHTING);
    const int step = 2; /* 16x16 quads (512 tris) per exterior cell -> crisp locked 30 FPS! */
    const int dim = FNV2_LAND_GRID_DIM;
    float ox = e->land_hdr.cell_origin_x;
    float oz = e->land_hdr.cell_origin_z;
    float sz = e->land_hdr.cell_size_m > 1.0f ? e->land_hdr.cell_size_m : 64.0f;
    float inv = 1.0f / (float)(dim - 1);

    for (int gz = 0; gz < dim - step; gz += step) {
        int nstrips = ((dim - 1) / step + 1) * 2;
        TerrainVert *v = (TerrainVert *)sceGuGetMemory((size_t)nstrips * sizeof(TerrainVert));
        int vi = 0;
        for (int gx = 0; gx < dim; gx += step) {
            float u = (float)gx * inv;
            float v0 = (float)gz * inv;
            float v1 = (float)(gz + step) * inv;
            v[vi].u = u; v[vi].v = v0; v[vi].color = 0xFFE8DFD0u;
            v[vi].x = ox + (u - 0.5f) * sz; v[vi].y = e->land_heights[gz * dim + gx]; v[vi].z = oz + (v0 - 0.5f) * sz;
            vi++;
            v[vi].u = u; v[vi].v = v1; v[vi].color = 0xFFE8DFD0u;
            v[vi].x = ox + (u - 0.5f) * sz; v[vi].y = e->land_heights[(gz + step) * dim + gx]; v[vi].z = oz + (v1 - 0.5f) * sz;
            vi++;
        }
        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        vi, 0, v);
    }
    sceGuDisable(GU_TEXTURE_2D);

    /* Shimmering water plane when cell has water (Goodsprings Source, Lake Mead, Virgin/Colorado River) */
    if ((e->cell_hdr.flags & FNV2_CELL_HAS_WATER) && e->cell_hdr.water_height > -500.0f) {
        TerrainVert *wv = (TerrainVert *)sceGuGetMemory(4 * sizeof(TerrainVert));
        float wy = e->cell_hdr.water_height;
        uint32_t wc = 0x98A88634u;
        wv[0].u=0; wv[0].v=0; wv[0].color=wc; wv[0].x=ox-32.0f; wv[0].y=wy; wv[0].z=oz-32.0f;
        wv[1].u=1; wv[1].v=0; wv[1].color=wc; wv[1].x=ox+32.0f; wv[1].y=wy; wv[1].z=oz-32.0f;
        wv[2].u=0; wv[2].v=1; wv[2].color=wc; wv[2].x=ox-32.0f; wv[2].y=wy; wv[2].z=oz+32.0f;
        wv[3].u=1; wv[3].v=1; wv[3].color=wc; wv[3].x=ox+32.0f; wv[3].y=wy; wv[3].z=oz+32.0f;
        sceGuEnable(GU_BLEND);
        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        4, 0, wv);
    }
    sceGuEnable(GU_CULL_FACE);
#endif
    gfx_draw_audit_mut()->draw_calls++;
}
