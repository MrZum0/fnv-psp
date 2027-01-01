#include "fnvpsp_v2.h"
#include "fnv_decomp_bridge.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    /* 1. Format version & FourCC magics */
    assert(FNV2_FORMAT_VERSION == 2u);
    assert(FNV2_MAGIC_PIDX == FNV2_FOURCC('P', 'I', 'D', 'X'));
    assert(FNV2_MAGIC_PPAK == FNV2_FOURCC('P', 'P', 'A', 'K'));
    assert(FNV2_MAGIC_PCEL == FNV2_FOURCC('P', 'C', 'E', 'L'));
    assert(FNV2_MAGIC_PLND == FNV2_FOURCC('P', 'L', 'N', 'D'));
    assert(FNV2_MAGIC_PMDL == FNV2_FOURCC('P', 'M', 'D', 'L'));
    assert(FNV2_MAGIC_PANM == FNV2_FOURCC('P', 'A', 'N', 'M'));
    assert(FNV2_MAGIC_PTEX == FNV2_FOURCC('P', 'T', 'E', 'X'));
    assert(FNV2_MAGIC_PMRK == FNV2_FOURCC('P', 'M', 'R', 'K'));
    assert(FNV2_MAGIC_PITM == FNV2_FOURCC('P', 'I', 'T', 'M'));
    assert(FNV2_MAGIC_PSTO == FNV2_FOURCC('P', 'S', 'T', 'O'));
    assert(FNV2_MAGIC_PVOX == FNV2_FOURCC('P', 'V', 'O', 'X'));
    assert(FNV2_MAGIC_PVPK == FNV2_FOURCC('P', 'V', 'P', 'K'));
    assert(FNV2_MAGIC_SAV2 == FNV2_FOURCC('S', 'A', 'V', '2'));

    /* 2. 16-byte DMA/GE alignment & exact container struct invariants */
    assert((sizeof(Fnv2PackHeader) % 16u) == 0u);
    assert((sizeof(Fnv2PackEntry) % 16u) == 0u);
    assert((sizeof(Fnv2TexHeader) % 16u) == 0u);
    assert((sizeof(Fnv2ModelHeader) % 16u) == 0u);
    assert((sizeof(Fnv2Vertex) % 4u) == 0u);
    assert(sizeof(Fnv2Vertex) == 28u);
    assert(sizeof(Fnv2SkinWeight) == 4u);
    assert(sizeof(Fnv2ColTri) == 48u);
    assert(sizeof(Fnv2BoneKey) == 28u);

    /* 3. 408-byte-class RAM resident voice index header (must stay <= 448 bytes) */
    assert(sizeof(Fnv2VoiceIndexHeader) <= 448u);
    assert(FNV2_VOICE_TYPE_COUNT == 48u);
    assert(FNV2_MAX_SUBMESHES == 16u);
    assert(FNV2_MAX_MARKERS == 256u);
    assert(FNV2_MAX_HUMANOID_BONES == 12u);

    /* 4. Alpha / Stencil / TXST override fields present on Submesh & CellRef */
    Fnv2Submesh sm;
    memset(&sm, 0, sizeof(sm));
    sm.tex_id = 0x12345678u;
    sm.alpha_mode = FNV2_ALPHA_TEST;
    sm.alpha_threshold = 128u;
    sm.double_sided = 1u;
    assert(sm.alpha_mode == 1u && sm.alpha_threshold == 128u && sm.double_sided == 1u);

    Fnv2CellRef ref;
    memset(&ref, 0, sizeof(ref));
    ref.form_id = 0x00104C1Au;
    ref.txst_override_id = 0x00127C6Bu; /* Vault 21 TXST override */
    ref.xtel_dest_cell = 0x000DA726u;
    assert(ref.txst_override_id == 0x00127C6Bu && ref.xtel_dest_cell == 0x000DA726u);

    /* 5. FormID-driven fnv_decomp_bridge & Save v2 contract */
    Fnv2PlayerStats ps;
    memset(&ps, 0, sizeof(ps));
    ps.special[FNV2_STAT_END] = 7;
    ps.level = 1;
    ps.equipped_armor_form_id = FNV2_FORM_VAULT21_SUIT;
    ps.equipped_weapon_form_id = FNV2_FORM_9MM_PISTOL;
    assert(ps.equipped_armor_form_id == FNV2_FORM_VAULT21_SUIT);

    /* Inline pure-C bridge helper smoke checks */
    assert(fnv2_has_perk(&ps, FNV2_PERK_JURY_RIGGING) == 0);
    ps.perk_mask |= (1u << FNV2_PERK_JURY_RIGGING);
    assert(fnv2_has_perk(&ps, FNV2_PERK_JURY_RIGGING) == 1);

    assert(fnv2_apply_implant(&ps, FNV2_IMPLANT_STR) == 1);
    assert(ps.special[FNV2_STAT_STR] == 1 && ps.implants_installed == 1u);
    /* Duplicate implant rejected */
    assert(fnv2_apply_implant(&ps, FNV2_IMPLANT_STR) == 0);

    /* DT 20% minimum damage floor */
    float dmg = fnv2_calc_damage(10.0f, 1.0f, 50.0f, 0.0f, FNV2_AMMO_STD, 0, 0);
    assert(dmg >= 1.99f && dmg <= 2.01f);

    /* V.A.T.S. hit chance clamped to [5, 95] */
    int hc_far = fnv2_calc_vats_hit(20, 120.0f, FNV2_LIMB_HEAD, 0);
    int hc_near = fnv2_calc_vats_hit(100, 3.0f, FNV2_LIMB_TORSO, 1);
    assert(hc_far == 5 && hc_near == 95);

    /* Save v2 header fields & CRC32 helper */
    Fnv2SaveFile sv;
    memset(&sv, 0, sizeof(sv));
    sv.magic = FNV2_MAGIC_SAV2;
    sv.version = FNV2_FORMAT_VERSION;
    sv.crc32 = fnv2_crc32(&sv.version, sizeof(sv) - offsetof(Fnv2SaveFile, version));
    assert(sv.magic == FNV2_MAGIC_SAV2 && sv.crc32 != 0u);

    printf("ALL V2 FORMAT CONTRACT TESTS PASSED (PackHdr=%zu TexHdr=%zu ModelHdr=%zu VoiceHdr=%zu Save=%zu)\n",
           sizeof(Fnv2PackHeader), sizeof(Fnv2TexHeader), sizeof(Fnv2ModelHeader),
           sizeof(Fnv2VoiceIndexHeader), sizeof(Fnv2SaveFile));
    return 0;
}
