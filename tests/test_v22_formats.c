#include "fnvpsp_formats.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    assert(FNVPSP_VERSION_MAJOR == 0);
    assert(FNVPSP_VERSION_MINOR == 22);
    assert(FNVPSP_VERSION_PATCH == 0);
    assert(FNVPSP_FMT_VERSION == 2u);
    assert(FNVPSP_MAX_SUBMESHES == 16u);
    assert(sizeof(FnvPspVertex) == 28u);

    /* Model header v2 fields: raw Gamebryo bounds, Havok bounds, 16-submesh masks & flags */
    FnvPspModelHeader mh;
    memset(&mh, 0, sizeof(mh));
    mh.bounds_min[0] = -1.0f; mh.bounds_max[2] = 2.0f;
    mh.havok_min[0]  = -0.5f; mh.havok_max[1]  = 1.5f;
    mh.submesh_alpha_mask = 0x8001u;
    mh.submesh_double_sided_mask = 0x4002u;
    mh.flags = FNVPSP_PMDL_FLAG_INTERIOR_SHELL | FNVPSP_PMDL_FLAG_HAS_HAVOK;
    assert(mh.submesh_alpha_mask == 0x8001u);
    assert(mh.submesh_double_sided_mask == 0x4002u);
    assert((mh.flags & FNVPSP_PMDL_FLAG_INTERIOR_SHELL) != 0u);
    assert((mh.flags & FNVPSP_PMDL_FLAG_HAS_HAVOK) != 0u);
    assert((FNVPSP_PMDL_FLAG_INTERIOR_SHELL & FNVPSP_PMDL_FLAG_HAS_ALPHA) == 0u);
    assert((FNVPSP_PMDL_FLAG_HAS_HAVOK & FNVPSP_PMDL_FLAG_INTERIOR_SHELL) == 0u);

    /* Indexed cell_refs.pref header + FnvPspCellSpan + expanded FnvPspCellRef */
    FnvPspPrefHeader ph;
    memset(&ph, 0, sizeof(ph));
    ph.magic = FNVPSP_MAGIC_PREF;
    ph.version = FNVPSP_FMT_VERSION;
    ph.span_count = 12u;
    ph.span_offset = (uint32_t)sizeof(FnvPspPrefHeader);
    ph.refs_offset = ph.span_offset + ph.span_count * (uint32_t)sizeof(FnvPspCellSpan);
    assert(ph.refs_offset > ph.span_offset);

    FnvPspCellSpan sp;
    memset(&sp, 0, sizeof(sp));
    sp.cell_form_id = 0x00104C1Cu;
    sp.world_form_id = 0x000DA726u;
    sp.grid_x = -14; sp.grid_y = -11;
    sp.flags = FNVPSP_CELL_FLAG_INTERIOR;
    sp.first_ref_idx = 0u;
    sp.ref_count = 75u;
    assert(sp.ref_count == 75u);

    FnvPspCellRef cr;
    memset(&cr, 0, sizeof(cr));
    cr.kind = FNVPSP_REF_KIND_ARCH_KIT;
    cr.lock_level = 25u;
    cr.owned = 1u;
    assert(FNVPSP_REF_KIND_FURN == 6u);
    assert(FNVPSP_REF_KIND_CLUTTER == 7u);
    assert(FNVPSP_REF_KIND_FLORA == 8u);
    assert(FNVPSP_REF_KIND_ACTI == 9u);
    assert(FNVPSP_REF_KIND_TERM == 10u);
    assert(cr.lock_level == 25u && cr.owned == 1u);

    /* Expanded world_assets.pmap entry (TXST, RACE, NPC_ gear, CREA/ARMO) */
    FnvPspAssetMapEntry am;
    memset(&am, 0, sizeof(am));
    am.form_id = 0x0010D8DFu;
    am.txst_diffuse_str_id = 123u;
    am.txst_submesh_slot = 0u;
    am.head_str_id = 10u;
    am.hair_str_id = 11u;
    am.hat_str_id = 12u;
    am.armor_form_id = 0x0010D8DFu;
    am.weapon_form_id = 0x000E3778u;
    am.race_form_id = 0x00000019u;
    am.voice_type_id = VOX_DOC_MITCHELL;
    am.flags = 1u;
    assert(am.txst_diffuse_str_id == 123u && am.race_form_id == 0x19u);

    /* Multi-worldspace FnvPspLandCell */
    FnvPspLandCell lc;
    memset(&lc, 0, sizeof(lc));
    lc.world_form_id = 0x000DA726u;
    lc.grid_x = -14; lc.grid_y = -11;
    lc.has_splat_tile = 1u;
    assert(lc.world_form_id == 0x000DA726u && lc.has_splat_tile == 1u);
    assert((sizeof(FnvPspLandCell) % 4u) == 0u);
    assert((sizeof(FnvPspCellSpan) % 4u) == 0u);
    assert((sizeof(FnvPspCellRef) % 4u) == 0u);
    assert((sizeof(FnvPspAssetMapEntry) % 4u) == 0u);

    printf("ALL V22 FORMAT CONTRACT TESTS PASSED (ModelHdr=%zu PrefHdr=%zu Span=%zu Ref=%zu AssetMap=%zu Land=%zu)\n",
           sizeof(FnvPspModelHeader), sizeof(FnvPspPrefHeader), sizeof(FnvPspCellSpan),
           sizeof(FnvPspCellRef), sizeof(FnvPspAssetMapEntry), sizeof(FnvPspLandCell));
    return 0;
}
