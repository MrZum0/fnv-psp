//! `fnv_psp_rs` — `no_std` Rust performance & New Vegas logic core for Sony PSP-2000/3000.
//!
//! Clean-room MIT implementation inspired by:
//! - `slaterain/nv-rs`: typed New Vegas ballistics, weapon condition curves, DT/DR & O(1) cell indexing
//! - `AndrewAltimit/rust-psp`: `mipsel-sony-psp` `no_std` MIPS2 `+single-float` compilation patterns
//! - `hobbo91/ReSA-PSP-DX`: vast PSP open-world multi-ring sector streaming, distant skyline LODs & perf budgets
//!
//! All exported FFI entry points take strictly 0..4 pointer/integer arguments (`$a0..$a3`) and
//! return only `void`, `u32`, `i32`, or `*const u8` (`$v0`), with zero panic/libcore dependencies
//! so the compiled MIPS2 single-float object links cleanly into `EBOOT.PBP` via the verified
//! EABI32 <-> O32 assembly bridge (`psp_engine/src/rust_o32_trampoline.S`).

#![cfg_attr(target_os = "psp", no_std)]

pub mod ballistics;
pub mod cull;
pub mod terrain;
pub mod world_stream;

#[cfg(target_os = "psp")]
#[panic_handler]
fn psp_panic(_info: &core::panic::PanicInfo) -> ! {
    loop {
        core::hint::spin_loop();
    }
}

/// Returns a bitmask identifying active Rust PSP core features:
/// - bit 0: `fnv_psp_rs` Rust core linked & active
/// - bit 1: `mipsel-sony-psp` native MIPS2 `+single-float` build
/// - bit 2: EABI32 <-> O32 verified trampoline active
#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_backend_flags")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_backend_flags")]
pub extern "C" fn fnv_rs_backend_flags() -> u32 {
    #[cfg(target_os = "psp")]
    {
        1u32 | 2u32 | 4u32
    }
    #[cfg(not(target_os = "psp"))]
    {
        1u32
    }
}

/// Returns a static NUL-terminated backend identification banner for HUD / Pip-Boy / Perf Monitor.
#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_backend_name")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_backend_name")]
pub extern "C" fn fnv_rs_backend_name() -> *const u8 {
    #[cfg(target_os = "psp")]
    {
        b"RUST-PSP V0.23.0 HW-SKIN+VFPU\0".as_ptr()
    }
    #[cfg(not(target_os = "psp"))]
    {
        b"RUST-CORE V0.23.0 HW-SKIN+VFPU\0".as_ptr()
    }
}
