#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsSkinVert {
    pub u: f32,
    pub v: f32,
    pub color: u32,
    pub nx: i8,
    pub ny: i8,
    pub nz: i8,
    pub pad: i8,
    pub x: f32,
    pub y: f32,
    pub z: f32,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsSkinWeight {
    pub b0: u8,
    pub b1: u8,
    pub w0: u8,
    pub w1: u8,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsSkinReq {
    pub rest: *const FnvRsSkinVert,
    pub weights: *const FnvRsSkinWeight,
    pub bone_mats: *const [f32; 12],
    pub bone_count: u32,
    pub out: *mut FnvRsSkinVert,
    pub vert_count: u32,
}

#[inline(always)]
fn clamp_i8(v: f32) -> i8 {
    let s = v * 127.0f32;
    if s >= 127.0f32 { 127 } else if s <= -127.0f32 { -127 } else { s as i8 }
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_skin_verts_lbs")]
#[cfg_attr(not(target_os = "psp"), no_mangle)]
pub extern "C" fn fnv_rs_skin_verts_lbs(req: *const FnvRsSkinReq) -> u32 {
    if req.is_null() {
        return 0;
    }
    let r = unsafe { &*req };
    if r.rest.is_null() || r.weights.is_null() || r.bone_mats.is_null() || r.out.is_null()
        || r.bone_count == 0 || r.vert_count == 0
    {
        return 0;
    }
    let bc = r.bone_count as usize;
    let inv255 = 1.0f32 / 255.0f32;
    let inv127 = 1.0f32 / 127.0f32;
    for i in 0..(r.vert_count as usize) {
        let rv = unsafe { *r.rest.add(i) };
        let sw = unsafe { *r.weights.add(i) };
        let b0 = (sw.b0 as usize).min(bc - 1);
        let b1 = (sw.b1 as usize).min(bc - 1);
        let mut w0 = (sw.w0 as f32) * inv255;
        let mut w1 = (sw.w1 as f32) * inv255;
        let wsum = w0 + w1;
        if wsum < 1e-4f32 {
            w0 = 1.0f32;
            w1 = 0.0f32;
        } else {
            let invs = 1.0f32 / wsum;
            w0 *= invs;
            w1 *= invs;
        }
        let m0 = unsafe { &*r.bone_mats.add(b0) };
        let m1 = unsafe { &*r.bone_mats.add(b1) };

        let x0 = m0[0] * rv.x + m0[1] * rv.y + m0[2] * rv.z + m0[3];
        let y0 = m0[4] * rv.x + m0[5] * rv.y + m0[6] * rv.z + m0[7];
        let z0 = m0[8] * rv.x + m0[9] * rv.y + m0[10] * rv.z + m0[11];

        let x1 = m1[0] * rv.x + m1[1] * rv.y + m1[2] * rv.z + m1[3];
        let y1 = m1[4] * rv.x + m1[5] * rv.y + m1[6] * rv.z + m1[7];
        let z1 = m1[8] * rv.x + m1[9] * rv.y + m1[10] * rv.z + m1[11];

        let nxf = (rv.nx as f32) * inv127;
        let nyf = (rv.ny as f32) * inv127;
        let nzf = (rv.nz as f32) * inv127;

        let nx = (m0[0] * nxf + m0[1] * nyf + m0[2] * nzf) * w0
               + (m1[0] * nxf + m1[1] * nyf + m1[2] * nzf) * w1;
        let ny = (m0[4] * nxf + m0[5] * nyf + m0[6] * nzf) * w0
               + (m1[4] * nxf + m1[5] * nyf + m1[6] * nzf) * w1;
        let nz = (m0[8] * nxf + m0[9] * nyf + m0[10] * nzf) * w0
               + (m1[8] * nxf + m1[9] * nyf + m1[10] * nzf) * w1;

        unsafe {
            *r.out.add(i) = FnvRsSkinVert {
                u: rv.u,
                v: rv.v,
                color: rv.color,
                nx: clamp_i8(nx),
                ny: clamp_i8(ny),
                nz: clamp_i8(nz),
                pad: 0,
                x: x0 * w0 + x1 * w1,
                y: y0 * w0 + y1 * w1,
                z: z0 * w0 + z1 * w1,
            };
        }
    }
    r.vert_count
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn skins_identity_and_90_deg_bone_rotation() {
        let rest = [FnvRsSkinVert {
            u: 0.25, v: 0.75, color: 0xFFFFFFFF, nx: 127, ny: 0, nz: 0, pad: 0,
            x: 1.0, y: 0.0, z: 0.0,
        }];
        let weights = [FnvRsSkinWeight { b0: 0, b1: 1, w0: 0, w1: 255 }];
        let mats: [[f32; 12]; 2] = [
            [1.0, 0.0, 0.0, 0.0,  0.0, 1.0, 0.0, 0.0,  0.0, 0.0, 1.0, 0.0],
            [0.0, 0.0, 1.0, 0.0,  0.0, 1.0, 0.0, 2.0,  -1.0, 0.0, 0.0, 0.0],
        ];
        let mut out = rest;
        let req = FnvRsSkinReq {
            rest: rest.as_ptr(), weights: weights.as_ptr(),
            bone_mats: mats.as_ptr(), bone_count: 2,
            out: out.as_mut_ptr(), vert_count: 1,
        };
        assert_eq!(fnv_rs_skin_verts_lbs(&req), 1);
        assert!((out[0].x - 0.0).abs() < 0.01);
        assert!((out[0].y - 2.0).abs() < 0.01);
        assert!((out[0].z + 1.0).abs() < 0.01);
        assert!(out[0].nz < -120);
    }
}
