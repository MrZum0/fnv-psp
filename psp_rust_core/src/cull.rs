//! Fast `no_std` Rust batch frustum cone + distance culling & de-T-pose limb vertex skinning.
//!
//! Designed for tight MIPS II Allegrex FPU scheduling with zero heap allocation, zero
//! panic/libcore dependencies, and zero pointer-aliasing penalties.

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsSphere {
    pub x: f32,
    pub y: f32,
    pub z: f32,
    pub r: f32,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsCullFrustum {
    pub eye_x: f32,
    pub eye_z: f32,
    pub fwd_x: f32,
    pub fwd_z: f32,
    pub right_x: f32,
    pub right_z: f32,
    pub fov_tan_pad: f32,
    pub max_dist: f32,
}

/// Batch-cull `count` bounding spheres against the camera's 2D horizontal FOV cone and
/// ReSA-PSP-DX-style dynamic draw-distance plane. Returns number of visible objects.
#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_cull_spheres_batch")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_cull_spheres_batch")]
pub extern "C" fn fnv_rs_cull_spheres_batch(
    frustum: *const RsCullFrustum,
    spheres: *const RsSphere,
    out_vis: *mut u8,
    count: u32,
) -> u32 {
    if frustum.is_null() || spheres.is_null() || out_vis.is_null() || count == 0 {
        return 0;
    }
    let f = unsafe { &*frustum };
    let mut visible = 0u32;
    let ex = f.eye_x;
    let ez = f.eye_z;
    let fx = f.fwd_x;
    let fz = f.fwd_z;
    let rx = f.right_x;
    let rz = f.right_z;
    let slope = f.fov_tan_pad;
    let max_d = f.max_dist;

    let mut i = 0usize;
    let n = count as usize;
    while i < n {
        let s = unsafe { *spheres.add(i) };
        let dx = s.x - ex;
        let dz = s.z - ez;
        let fwd = dx * fx + dz * fz;
        let r = s.r;
        let mut keep = 0u8;
        if fwd + r >= 0.2 && fwd - r <= max_d {
            let side = dx * rx + dz * rz;
            let abs_side = if side < 0.0 { -side } else { side };
            if abs_side <= fwd * slope + r + 1.6 {
                keep = 1;
                visible += 1;
            }
        }
        unsafe {
            *out_vis.add(i) = keep;
        }
        i += 1;
    }
    visible
}

/// Exact binary layout of `FnvPspVertex` from `common/fnvpsp_formats.h` (28 bytes).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsPspVertex {
    pub u: f32,
    pub v: f32,
    pub color: u32,
    pub nx: i8,
    pub ny: i8,
    pub nz: i8,
    pub pad: u8,
    pub x: f32,
    pub y: f32,
    pub z: f32,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsSkinParams {
    pub min_y: f32,
    pub span_y: f32,
    pub cx: f32,
    pub cz: f32,
    pub half_x: f32,
    pub is_tpose: u8,
    pub c_ll: f32,
    pub s_ll: f32,
    pub c_rl: f32,
    pub s_rl: f32,
    pub c_la: f32,
    pub s_la: f32,
    pub c_ra: f32,
    pub s_ra: f32,
}

/// Fast non-aliasing `no_std` Rust limb & de-T-pose vertex skinning pass for retail `.pmdl` meshes.
#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_skin_pmdl_verts")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_skin_pmdl_verts")]
pub extern "C" fn fnv_rs_skin_pmdl_verts(
    src: *const RsPspVertex,
    dst: *mut RsPspVertex,
    count: u32,
    params: *const RsSkinParams,
) {
    if src.is_null() || dst.is_null() || params.is_null() || count == 0 {
        return;
    }
    let p = unsafe { &*params };
    let inv_span = if p.span_y > 1e-4 { 1.0 / p.span_y } else { 1.0 };
    let sh_y = p.min_y + p.span_y * 0.80;
    let hip_y = p.min_y + p.span_y * 0.48;
    let sh_x = p.half_x * 0.23;
    let inv_sh_blend = if p.half_x > 1e-4 { 1.0 / (p.half_x * 0.14) } else { 1.0 };
    let foot_floor = p.min_y - p.span_y * 0.04;

    // Precomputed cos/sin of +1.29 rad (+74 deg) & -1.26 rad (-72 deg) for clean arms-down de-T-pose!
    const C_DTL: f32 = 0.27712;
    const S_DTL: f32 = 0.96084;
    const C_DTR: f32 = 0.30582;
    const S_DTR: f32 = -0.95209;

    let mut i = 0usize;
    let n = count as usize;
    while i < n {
        let mut v = unsafe { *src.add(i) };
        if v.y < foot_floor {
            // Collapse any stray below-foot dismemberment debris cleanly onto ankle center
            v.x = p.cx;
            v.y = p.min_y;
            v.z = p.cz;
            unsafe { *dst.add(i) = v; }
            i += 1;
            continue;
        }
        let ny = (v.y - p.min_y) * inv_span;
        let dx = v.x - p.cx;
        let dz = v.z - p.cz;

        if ny < 0.48 {
            let mut w = (0.48 - ny) * (1.0 / 0.14);
            if w > 1.0 {
                w = 1.0;
            }
            let dy = v.y - hip_y;
            let (c, sn) = if dx < 0.0 { (p.c_ll, p.s_ll) } else { (p.c_rl, p.s_rl) };
            let ny2 = dy * c - dz * sn;
            let nz2 = dy * sn + dz * c;
            v.y += (hip_y + ny2 - v.y) * w;
            v.z += (p.cz + nz2 - v.z) * w;
        } else if p.is_tpose != 0 && ny > 0.52 {
            let abs_dx = if dx < 0.0 { -dx } else { dx };
            if abs_dx > sh_x {
                let mut w = (abs_dx - sh_x) * inv_sh_blend;
                if w > 1.0 {
                    w = 1.0;
                }
                let is_left = dx < 0.0;
                let px_sh = if is_left { p.cx - sh_x } else { p.cx + sh_x };
                let ax = v.x - px_sh;
                let ay = v.y - sh_y;
                let (cd, sd) = if is_left { (C_DTL, S_DTL) } else { (C_DTR, S_DTR) };
                let rx1 = ax * cd - ay * sd;
                let ry1 = ax * sd + ay * cd;
                let (ca, sa) = if is_left { (p.c_la, p.s_la) } else { (p.c_ra, p.s_ra) };
                let ry2 = ry1 * ca + dz * sa;
                let rz2 = -ry1 * sa + dz * ca;
                v.x += (px_sh + rx1 - v.x) * w;
                v.y += (sh_y + ry2 - v.y) * w;
                v.z += (p.cz + rz2 - v.z) * w;
            }
        }
        unsafe {
            *dst.add(i) = v;
        }
        i += 1;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn batch_cull_rejects_behind_and_beyond_max_dist() {
        let fr = RsCullFrustum {
            eye_x: 0.0, eye_z: 0.0, fwd_x: 0.0, fwd_z: -1.0,
            right_x: 1.0, right_z: 0.0, fov_tan_pad: 1.18, max_dist: 55.0,
        };
        let sphs = [
            RsSphere { x: 0.0, y: 0.0, z: -20.0, r: 2.0 },  // visible
            RsSphere { x: 0.0, y: 0.0, z:  15.0, r: 2.0 },  // behind
            RsSphere { x: 0.0, y: 0.0, z: -80.0, r: 2.0 },  // past far cull
            RsSphere { x: 60.0, y: 0.0, z: -10.0, r: 2.0 }, // outside FOV cone
        ];
        let mut vis = [0u8; 4];
        let n = fnv_rs_cull_spheres_batch(&fr, sphs.as_ptr(), vis.as_mut_ptr(), 4);
        assert_eq!(n, 1);
        assert_eq!(vis, [1, 0, 0, 0]);
    }
}
