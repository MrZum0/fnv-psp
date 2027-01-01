/* ============================================================================
 * MIPS EABI32 (PSPSDK C) <-> MIPS O32 (`rustc --target mipsel-sony-psp`)
 * Hardware-Safe ABI Bridge Trampoline for `psp_rust_core`
 *
 * Why this exists:
 *   - `psp-gcc` + PSPSDK (`libpspgu.a`, `crt0.o`) use MIPS EABI32 (`-mabi=eabi`).
 *   - `rustc --target mipsel-sony-psp` (`AndrewAltimit/rust-psp`) emits MIPS O32
 *     (`+single-float`, MIPS2).
 *   - All 12 `psp_rust_core` FFI entry points take strictly 0..4 pointer/uint32
 *     arguments (`$a0..$a3`) and return only `void`/`i32`/`u32`/`ptr` (`$v0`),
 *     so argument and return registers are 100% identical across EABI32 & O32.
 *   - The ONLY remaining ABI differences are:
 *       1. O32 callees expect a 16-byte caller argument save area at `0($sp)..15($sp)`.
 *       2. O32 treats odd FPRs `$f21/$f23/$f25/$f27/$f29/$f31` as volatile while
 *          EABI32 treats them as callee-saved.
 *       3. O32 CPIC expects `$t9` (`$25`) to hold the callee entry address.
 *   - `__fnv_call_rust_o32` bridges all three in 18 instructions with 8-byte
 *     stack alignment preserved (`48 == 6 * 8`).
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
    swc1  $f31, 36($sp)     /* delay slot: save $f31 before entering Rust O32 */
    lwc1  $f21, 16($sp)
    lwc1  $f23, 20($sp)
    lwc1  $f25, 24($sp)
    lwc1  $f27, 28($sp)
    lwc1  $f29, 32($sp)
    lwc1  $f31, 36($sp)
    lw    $ra, 44($sp)
    jr    $ra
    addiu $sp, $sp, 48      /* delay slot: restore stack frame */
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

    FNV_RUST_THUNK fnv_rs_backend_flags,        __fnv_rs_o32_backend_flags
    FNV_RUST_THUNK fnv_rs_backend_name,         __fnv_rs_o32_backend_name
    FNV_RUST_THUNK fnv_rs_ammo_name,            __fnv_rs_o32_ammo_name
    FNV_RUST_THUNK fnv_rs_calc_combat_damage,   __fnv_rs_o32_calc_combat_damage
    FNV_RUST_THUNK fnv_rs_calc_vats_hit_req,    __fnv_rs_o32_calc_vats_hit_req
    FNV_RUST_THUNK fnv_rs_cull_spheres_batch,   __fnv_rs_o32_cull_spheres_batch
    FNV_RUST_THUNK fnv_rs_cull_aabbs_frustum_batch, __fnv_rs_o32_cull_aabbs_frustum_batch
    FNV_RUST_THUNK fnv_rs_skin_pmdl_verts,      __fnv_rs_o32_skin_pmdl_verts
    FNV_RUST_THUNK fnv_rs_eval_point_req,       __fnv_rs_o32_eval_point_req
    FNV_RUST_THUNK fnv_rs_eval_terrain_grid_req,__fnv_rs_o32_eval_terrain_grid_req
    FNV_RUST_THUNK fnv_rs_hub_count,            __fnv_rs_o32_hub_count
    FNV_RUST_THUNK fnv_rs_get_hub_meta,         __fnv_rs_o32_get_hub_meta
    FNV_RUST_THUNK fnv_rs_plan_stream_req,      __fnv_rs_o32_plan_stream_req
