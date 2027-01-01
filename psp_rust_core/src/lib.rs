#![cfg_attr(not(test), no_std)]

pub mod collide;
pub mod combat;
pub mod cull;
pub mod skin;
pub mod stream;
pub mod terrain;

#[cfg(not(test))]
#[panic_handler]
fn panic(_info: &core::panic::PanicInfo) -> ! {
    loop {}
}

static BACKEND_NAME: &[u8] = b"fnv-psp-rs v2.0 (MIPS2 no_std)\0";

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_backend_name")]
#[cfg_attr(not(target_os = "psp"), no_mangle)]
pub extern "C" fn fnv_rs_backend_name() -> *const u8 {
    BACKEND_NAME.as_ptr()
}
