#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsTerrainReq {
    pub grid: *const f32,
    pub dim: u32,
    pub u: f32,
    pub v: f32,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsTerrainOut {
    pub height: f32,
    pub nx: f32,
    pub ny: f32,
    pub nz: f32,
}

#[inline(always)]
fn fast_inv_sqrt_f32(x: f32) -> f32 {
    if x <= 1e-12f32 {
        return 0.0f32;
    }
    let half = 0.5f32 * x;
    let i = 0x5f3759dfu32.wrapping_sub(x.to_bits() >> 1);
    let mut y = f32::from_bits(i);
    y = y * (1.5f32 - half * y * y);
    y = y * (1.5f32 - half * y * y);
    y
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_terrain_sample")]
#[cfg_attr(not(target_os = "psp"), no_mangle)]
pub extern "C" fn fnv_rs_terrain_sample(
    req: *const FnvRsTerrainReq,
    out: *mut FnvRsTerrainOut,
) -> u32 {
    if req.is_null() || out.is_null() {
        return 0;
    }
    let r = unsafe { &*req };
    if r.grid.is_null() || r.dim < 2 {
        return 0;
    }
    let d = r.dim as usize;
    let max_f = (d - 1) as f32;
    let uu = if r.u < 0.0f32 { 0.0f32 } else if r.u > 1.0f32 { 1.0f32 } else { r.u };
    let vv = if r.v < 0.0f32 { 0.0f32 } else if r.v > 1.0f32 { 1.0f32 } else { r.v };

    let gx = uu * max_f;
    let gz = vv * max_f;
    let ix0 = (gx as usize).min(d - 2);
    let iz0 = (gz as usize).min(d - 2);
    let fx = gx - (ix0 as f32);
    let fz = gz - (iz0 as f32);

    let h00 = unsafe { *r.grid.add(iz0 * d + ix0) };
    let h10 = unsafe { *r.grid.add(iz0 * d + ix0 + 1) };
    let h01 = unsafe { *r.grid.add((iz0 + 1) * d + ix0) };
    let h11 = unsafe { *r.grid.add((iz0 + 1) * d + ix0 + 1) };

    let hx0 = h00 + (h10 - h00) * fx;
    let hx1 = h01 + (h11 - h01) * fx;
    let height = hx0 + (hx1 - hx0) * fz;

    let dhdx = (h10 - h00) * (1.0f32 - fz) + (h11 - h01) * fz;
    let dhdz = (h01 - h00) * (1.0f32 - fx) + (h11 - h10) * fx;
    let nx = -dhdx;
    let ny = 2.0f32;
    let nz = -dhdz;
    let inv = fast_inv_sqrt_f32(nx * nx + ny * ny + nz * nz);
    unsafe {
        *out = FnvRsTerrainOut {
            height,
            nx: nx * inv,
            ny: ny * inv,
            nz: nz * inv,
        };
    }
    1
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn samples_bilinear_height_and_normal() {
        let grid = [0.0f32, 2.0, 4.0, 6.0];
        let req = FnvRsTerrainReq { grid: grid.as_ptr(), dim: 2, u: 0.5, v: 0.5 };
        let mut out = FnvRsTerrainOut { height: -1.0, nx: 0.0, ny: 0.0, nz: 0.0 };
        assert_eq!(fnv_rs_terrain_sample(&req, &mut out), 1);
        assert!((out.height - 3.0).abs() < 0.001);
        assert!(out.ny > 0.1 && out.ny <= 1.0);
    }
}
