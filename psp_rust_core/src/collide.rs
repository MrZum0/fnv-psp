#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsCapsule {
    pub x: f32,
    pub y: f32,
    pub z: f32,
    pub radius: f32,
    pub height: f32,
    pub grounded: u32,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsColTri {
    pub v0: [f32; 3],
    pub v1: [f32; 3],
    pub v2: [f32; 3],
    pub normal: [f32; 3],
}

#[inline(always)]
fn dot3(a: [f32; 3], b: [f32; 3]) -> f32 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}

#[inline(always)]
fn sub3(a: [f32; 3], b: [f32; 3]) -> [f32; 3] {
    [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
}

#[inline(always)]
fn fast_sqrt_f32(x: f32) -> f32 {
    if x <= 1e-12f32 {
        return 0.0f32;
    }
    let half = 0.5f32 * x;
    let i = 0x5f3759dfu32.wrapping_sub(x.to_bits() >> 1);
    let mut y = f32::from_bits(i);
    y = y * (1.5f32 - half * y * y);
    y = y * (1.5f32 - half * y * y);
    x * y
}

#[inline(always)]
fn closest_pt_triangle(p: [f32; 3], a: [f32; 3], b: [f32; 3], c: [f32; 3]) -> [f32; 3] {
    let ab = sub3(b, a);
    let ac = sub3(c, a);
    let ap = sub3(p, a);
    let d1 = dot3(ab, ap);
    let d2 = dot3(ac, ap);
    if d1 <= 0.0f32 && d2 <= 0.0f32 {
        return a;
    }
    let bp = sub3(p, b);
    let d3 = dot3(ab, bp);
    let d4 = dot3(ac, bp);
    if d3 >= 0.0f32 && d4 <= d3 {
        return b;
    }
    let vc = d1 * d4 - d3 * d2;
    if vc <= 0.0f32 && d1 >= 0.0f32 && d3 <= 0.0f32 {
        let v = d1 / (d1 - d3);
        return [a[0] + v * ab[0], a[1] + v * ab[1], a[2] + v * ab[2]];
    }
    let cp = sub3(p, c);
    let d5 = dot3(ab, cp);
    let d6 = dot3(ac, cp);
    if d6 >= 0.0f32 && d5 <= d6 {
        return c;
    }
    let vb = d5 * d2 - d1 * d6;
    if vb <= 0.0f32 && d2 >= 0.0f32 && d6 <= 0.0f32 {
        let w = d2 / (d2 - d6);
        return [a[0] + w * ac[0], a[1] + w * ac[1], a[2] + w * ac[2]];
    }
    let va = d3 * d6 - d5 * d4;
    if va <= 0.0f32 && (d4 - d3) >= 0.0f32 && (d5 - d6) >= 0.0f32 {
        let bc = sub3(c, b);
        let w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return [b[0] + w * bc[0], b[1] + w * bc[1], b[2] + w * bc[2]];
    }
    let denom = 1.0f32 / (va + vb + vc);
    let v = vb * denom;
    let w = vc * denom;
    [
        a[0] + ab[0] * v + ac[0] * w,
        a[1] + ab[1] * v + ac[1] * w,
        a[2] + ab[2] * v + ac[2] * w,
    ]
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_collide_capsule_mesh")]
#[cfg_attr(not(target_os = "psp"), no_mangle)]
pub extern "C" fn fnv_rs_collide_capsule_mesh(
    cap: *mut FnvRsCapsule,
    tris: *const FnvRsColTri,
    tri_count: u32,
    max_iters: u32,
) -> u32 {
    if cap.is_null() || tris.is_null() || tri_count == 0 {
        return 0;
    }
    let c = unsafe { &mut *cap };
    let iters = if max_iters == 0 { 1 } else if max_iters > 8 { 8 } else { max_iters };
    let r = if c.radius > 0.05f32 { c.radius } else { 0.35f32 };
    let r2 = r * r;
    let h = if c.height > r * 2.0f32 { c.height } else { r * 2.0f32 + 0.1f32 };
    let mut total_hits: u32 = 0;

    for _ in 0..iters {
        let mut iter_hits: u32 = 0;
        let seg_lo = c.y + r;
        let seg_hi = c.y + h - r;
        for i in 0..(tri_count as usize) {
            let t = unsafe { &*tris.add(i) };
            /* Fast AABB reject against capsule bounds */
            let min_x = t.v0[0].min(t.v1[0]).min(t.v2[0]);
            let max_x = t.v0[0].max(t.v1[0]).max(t.v2[0]);
            if c.x + r < min_x || c.x - r > max_x { continue; }
            let min_z = t.v0[2].min(t.v1[2]).min(t.v2[2]);
            let max_z = t.v0[2].max(t.v1[2]).max(t.v2[2]);
            if c.z + r < min_z || c.z - r > max_z { continue; }
            let min_y = t.v0[1].min(t.v1[1]).min(t.v2[1]);
            let max_y = t.v0[1].max(t.v1[1]).max(t.v2[1]);
            if c.y + h < min_y || c.y > max_y { continue; }

            /* Test 3 capsule axis samples (bottom sphere, mid, top sphere) */
            let ys = [seg_lo, 0.5f32 * (seg_lo + seg_hi), seg_hi];
            for &sy in &ys {
                let sp = [c.x, sy, c.z];
                let q = closest_pt_triangle(sp, t.v0, t.v1, t.v2);
                let diff = sub3(sp, q);
                let dist2 = dot3(diff, diff);
                if dist2 < r2 {
                    let dist = fast_sqrt_f32(dist2);
                    let (nx, ny, nz) = if dist > 1e-5f32 {
                        let inv = 1.0f32 / dist;
                        (diff[0] * inv, diff[1] * inv, diff[2] * inv)
                    } else {
                        (t.normal[0], t.normal[1], t.normal[2])
                    };
                    /* Enforce facing along triangle normal when deep inside thin wall */
                    let sign = if nx * t.normal[0] + ny * t.normal[1] + nz * t.normal[2] < -0.25f32 {
                        -1.0f32
                    } else {
                        1.0f32
                    };
                    let mut pen = r - dist;
                    if pen > r { pen = r; }
                    c.x += nx * sign * pen;
                    c.y += ny * sign * pen;
                    c.z += nz * sign * pen;
                    if ny * sign > 0.55f32 || t.normal[1] > 0.65f32 {
                        c.grounded = 1;
                    }
                    iter_hits += 1;
                    total_hits += 1;
                }
            }
        }
        if iter_hits == 0 {
            break;
        }
    }
    total_hits
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn concave_doorway_corner_slides_smoothly_without_tunneling() {
        let tris = [
            FnvRsColTri {
                v0: [0.0, 0.0, -4.0], v1: [0.0, 3.0, -4.0], v2: [0.0, 0.0, 4.0],
                normal: [1.0, 0.0, 0.0],
            },
            FnvRsColTri {
                v0: [0.0, 3.0, -4.0], v1: [0.0, 3.0, 4.0], v2: [0.0, 0.0, 4.0],
                normal: [1.0, 0.0, 0.0],
            },
            FnvRsColTri {
                v0: [-4.0, 0.0, 0.0], v1: [4.0, 0.0, 0.0], v2: [-4.0, 3.0, 0.0],
                normal: [0.0, 0.0, 1.0],
            },
            FnvRsColTri {
                v0: [4.0, 0.0, 0.0], v1: [4.0, 3.0, 0.0], v2: [-4.0, 3.0, 0.0],
                normal: [0.0, 0.0, 1.0],
            },
            FnvRsColTri {
                v0: [-4.0, 0.0, -4.0], v1: [4.0, 0.0, 4.0], v2: [4.0, 0.0, -4.0],
                normal: [0.0, 1.0, 0.0],
            },
            FnvRsColTri {
                v0: [-4.0, 0.0, -4.0], v1: [-4.0, 0.0, 4.0], v2: [4.0, 0.0, 4.0],
                normal: [0.0, 1.0, 0.0],
            },
        ];
        let mut cap = FnvRsCapsule { x: 0.15, y: -0.05, z: 0.18, radius: 0.45, height: 1.7, grounded: 0 };
        let hits = fnv_rs_collide_capsule_mesh(&mut cap, tris.as_ptr(), tris.len() as u32, 4);
        assert!(hits >= 2);
        assert!(cap.x >= 0.44 && cap.z >= 0.44 && cap.y >= -0.001);
        assert_eq!(cap.grounded, 1);
        assert!(!cap.x.is_nan() && !cap.y.is_nan() && !cap.z.is_nan());
    }
}
