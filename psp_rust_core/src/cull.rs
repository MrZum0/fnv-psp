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

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsAabbItem {
    pub min_x: f32,
    pub min_y: f32,
    pub min_z: f32,
    pub max_x: f32,
    pub max_y: f32,
    pub max_z: f32,
    pub detail_group: u8,
    pub pad: [u8; 3],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsFrustum6 {
    pub planes: [[f32; 4]; 6],
    pub eye_x: f32,
    pub eye_y: f32,
    pub eye_z: f32,
    pub detail_dist: [f32; 3],
}

#[inline(always)]
fn abs_f32(v: f32) -> f32 {
    if v < 0.0 { -v } else { v }
}

/// Exact 6-plane homogeneous AABB frustum + 3-tier `detailGroup` distance batch culler.
/// Uses conservative floating-point cancellation error epsilon (learned from Vita FNV
/// `frustum_clip.h`) so large Mojave coordinates never flicker at frustum edges.
/// Writes `0` = culled, `1` = fully inside, `2` = intersects frustum planes.
#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_cull_aabbs_frustum_batch")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_cull_aabbs_frustum_batch")]
pub extern "C" fn fnv_rs_cull_aabbs_frustum_batch(
    frustum: *const RsFrustum6,
    items: *const RsAabbItem,
    out_vis: *mut u8,
    count: u32,
) -> u32 {
    if frustum.is_null() || items.is_null() || out_vis.is_null() || count == 0 {
        return 0;
    }
    let f = unsafe { &*frustum };
    let mut visible = 0u32;
    let ex = f.eye_x;
    let ey = f.eye_y;
    let ez = f.eye_z;
    let d2_0 = f.detail_dist[0] * f.detail_dist[0];
    let d2_1 = f.detail_dist[1] * f.detail_dist[1];
    let d2_2 = f.detail_dist[2] * f.detail_dist[2];

    let mut i = 0usize;
    let n = count as usize;
    while i < n {
        let b = unsafe { *items.add(i) };
        let cx = 0.5 * (b.min_x + b.max_x);
        let cy = 0.5 * (b.min_y + b.max_y);
        let cz = 0.5 * (b.min_z + b.max_z);
        let dx = cx - ex;
        let dy = cy - ey;
        let dz = cz - ez;
        let dist2 = dx * dx + dy * dy + dz * dz;
        let max_d2 = match b.detail_group {
            1 => d2_1,
            2 => d2_2,
            _ => d2_0,
        };
        let mut status = 0u8;
        if dist2 <= max_d2 {
            let mut outside = false;
            let mut partial = false;
            let mut p = 0usize;
            while p < 6 {
                let pl = f.planes[p];
                let a = pl[0];
                let bb = pl[1];
                let c = pl[2];
                let d = pl[3];
                let lx = if a >= 0.0 { b.min_x } else { b.max_x };
                let ux = if a >= 0.0 { b.max_x } else { b.min_x };
                let ly = if bb >= 0.0 { b.min_y } else { b.max_y };
                let uy = if bb >= 0.0 { b.max_y } else { b.min_y };
                let lz = if c >= 0.0 { b.min_z } else { b.max_z };
                let uz = if c >= 0.0 { b.max_z } else { b.min_z };

                let lower = a * lx + bb * ly + c * lz + d;
                let upper = a * ux + bb * uy + c * uz + d;

                let mx = if abs_f32(b.min_x) > abs_f32(b.max_x) { abs_f32(b.min_x) } else { abs_f32(b.max_x) };
                let my = if abs_f32(b.min_y) > abs_f32(b.max_y) { abs_f32(b.min_y) } else { abs_f32(b.max_y) };
                let mz = if abs_f32(b.min_z) > abs_f32(b.max_z) { abs_f32(b.min_z) } else { abs_f32(b.max_z) };
                let err = (abs_f32(d) + abs_f32(a) * mx + abs_f32(bb) * my + abs_f32(c) * mz) * 0.00002 + 0.0001;

                if upper < -err {
                    outside = true;
                    break;
                }
                if lower <= err {
                    partial = true;
                }
                p += 1;
            }
            if !outside {
                status = if partial { 2u8 } else { 1u8 };
                visible += 1;
            }
        }
        unsafe {
            *out_vis.add(i) = status;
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
    let sh_y = p.min_y + p.span_y * 0.845;
    let hip_y = p.min_y + p.span_y * 0.46;
    let mut sh_x = p.span_y * 0.165;
    if p.half_x * 0.29 > sh_x {
        sh_x = p.half_x * 0.29;
    }
    if sh_x > p.half_x * 0.36 {
        sh_x = p.half_x * 0.36;
    }
    let inv_sh_blend = if p.half_x > 1e-4 { 1.0 / (p.half_x * 0.11) } else { 1.0 };
    let foot_floor = p.min_y - 0.001;
    let groin_pad = p.span_y * 0.055;

    // Precomputed cos/sin of +1.34 rad (+76.8 deg) & -1.32 rad (-75.6 deg) for clean arms-down de-T-pose!
    const C_DTL: f32 = 0.22875;
    const S_DTL: f32 = 0.97348;
    const C_DTR: f32 = 0.24818;
    const S_DTR: f32 = -0.96871;

    let mut i = 0usize;
    let n = count as usize;
    while i < n {
        let mut v = unsafe { *src.add(i) };
        if v.y < foot_floor {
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
        let abs_dx = if dx < 0.0 { -dx } else { dx };

        if ny < 0.45 {
            // Smooth cross-pelvis falloff prevents inner-thigh/groin triangles from ripping apart!
            let mut wy = (0.45 - ny) * (1.0 / 0.11);
            if wy > 1.0 { wy = 1.0; }
            let mut wx = if groin_pad > 1e-4 { abs_dx / groin_pad } else { 1.0 };
            if wx > 1.0 { wx = 1.0; }
            let w = wy * wx;
            let dy = v.y - hip_y;
            let (c, sn) = if dx < 0.0 { (p.c_ll, p.s_ll) } else { (p.c_rl, p.s_rl) };
            let ny2 = dy * c - dz * sn;
            let nz2 = dy * sn + dz * c;
            v.y += (hip_y + ny2 - v.y) * w;
            v.z += (p.cz + nz2 - v.z) * w;
        } else if p.is_tpose != 0 && ny > 0.70 {
            if abs_dx > sh_x {
                let mut w = (abs_dx - sh_x) * inv_sh_blend;
                if w > 1.0 { w = 1.0; }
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

    #[test]
    fn frustum6_culls_behind_vertical_and_detail_group_distance() {
        // Simple camera at origin looking along -Z with 90-deg frustum, near=0.5, far=100
        let fr = RsFrustum6 {
            planes: [
                [ 1.0,  0.0, -1.0,  0.0], // Left:  x - z >= 0  (z <= 0 -> x >= z)
                [-1.0,  0.0, -1.0,  0.0], // Right: -x - z >= 0 (z <= 0 -> x <= -z)
                [ 0.0,  1.0, -1.0,  0.0], // Bottom
                [ 0.0, -1.0, -1.0,  0.0], // Top
                [ 0.0,  0.0, -1.0, -0.5], // Near: -z - 0.5 >= 0 => z <= -0.5
                [ 0.0,  0.0,  1.0, 100.0], // Far: z + 100 >= 0 => z >= -100
            ],
            eye_x: 0.0, eye_y: 0.0, eye_z: 0.0,
            detail_dist: [90.0, 32.0, 52.0],
        };
        let items = [
            // [0] Arch right in front at z=-20 -> fully inside (1)
            RsAabbItem { min_x: -2.0, min_y: -2.0, min_z: -22.0, max_x: 2.0, max_y: 2.0, max_z: -18.0, detail_group: 0, pad: [0; 3] },
            // [1] Clutter at z=-45 (beyond detail_dist[1]=32) -> culled (0)
            RsAabbItem { min_x: -1.0, min_y: -1.0, min_z: -46.0, max_x: 1.0, max_y: 1.0, max_z: -44.0, detail_group: 1, pad: [0; 3] },
            // [2] Flora at z=-45 (inside detail_dist[2]=52) -> visible (1)
            RsAabbItem { min_x: -1.0, min_y: -1.0, min_z: -46.0, max_x: 1.0, max_y: 1.0, max_z: -44.0, detail_group: 2, pad: [0; 3] },
            // [3] High above top frustum plane -> culled (0)
            RsAabbItem { min_x: -1.0, min_y: 40.0, min_z: -12.0, max_x: 1.0, max_y: 44.0, max_z: -10.0, detail_group: 0, pad: [0; 3] },
            // [4] Straddling left frustum plane -> partial (2)
            RsAabbItem { min_x: -24.0, min_y: -1.0, min_z: -21.0, max_x: -16.0, max_y: 1.0, max_z: -19.0, detail_group: 0, pad: [0; 3] },
        ];
        let mut vis = [0u8; 5];
        let n = fnv_rs_cull_aabbs_frustum_batch(&fr, items.as_ptr(), vis.as_mut_ptr(), 5);
        assert_eq!(n, 3);
        assert_eq!(vis, [1, 0, 1, 0, 2]);
    }
}
