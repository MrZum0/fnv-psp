/* ============================================================================
 * MIPS EABI32 (PSPSDK C) <-> MIPS O32 (`rustc --target mipsel-sony-psp`)
 * Hardware-Safe ABI Bridge Trampoline for `psp_rust_core` v2
 *
 * Every exported Rust entry point takes strictly 0..4 pointer/int arguments
 * (`$a0..$a3`) and returns only `void`/`i32`/`u32`/`ptr` (`$v0`), keeping
 * argument & return registers 100% identical across EABI32 and O32.
 * ============================================================================ */

    .text
    .align 2
    .set noreorder

    .globl __fnv_call_rust_o32
    .ent __fnv_call_rust_o32
__fnv_call_rust_o32:
    addiu $sp, $sp, -48
    sw    $ra, 44($sp)
    swc1  $f21, 16($sp)
    swc1  $f23, 20($sp)
    swc1  $f25, 24($sp)
    swc1  $f27, 28($sp)
    swc1  $f29, 32($sp)
    jalr  $t9
    swc1  $f31, 36($sp)
    lwc1  $f21, 16($sp)
    lwc1  $f23, 20($sp)
    lwc1  $f25, 24($sp)
    lwc1  $f27, 28($sp)
    lwc1  $f29, 32($sp)
    lwc1  $f31, 36($sp)
    lw    $ra, 44($sp)
    jr    $ra
    addiu $sp, $sp, 48
    .end __fnv_call_rust_o32

    .set reorder

.macro FNV_RUST_THUNK pub_sym, o32_sym
    .align 2
    .globl \pub_sym
    .ent \pub_sym
\pub_sym:
    la    $t9, \o32_sym
    j     __fnv_call_rust_o32
    .end \pub_sym
.endm

    FNV_RUST_THUNK fnv_rs_backend_name,         __fnv_rs_o32_backend_name
    FNV_RUST_THUNK fnv_rs_cull_aabbs_frustum,   __fnv_rs_o32_cull_aabbs_frustum
    FNV_RUST_THUNK fnv_rs_stream_plan,          __fnv_rs_o32_stream_plan
    FNV_RUST_THUNK fnv_rs_terrain_sample,       __fnv_rs_o32_terrain_sample
    FNV_RUST_THUNK fnv_rs_collide_capsule_mesh, __fnv_rs_o32_collide_capsule_mesh
    FNV_RUST_THUNK fnv_rs_combat_damage,        __fnv_rs_o32_combat_damage
    FNV_RUST_THUNK fnv_rs_vats_hit,             __fnv_rs_o32_vats_hit
    FNV_RUST_THUNK fnv_rs_skin_verts_lbs,       __fnv_rs_o32_skin_verts_lbs
