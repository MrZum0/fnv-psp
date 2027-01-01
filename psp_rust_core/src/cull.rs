#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsFrustum {
    pub planes: [[f32; 4]; 6],
    pub eye: [f32; 3],
    pub detail_dist: [f32; 3],
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsAabb {
    pub min: [f32; 3],
    pub max: [f32; 3],
    pub detail_group: u8,
    pub pad: [u8; 3],
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_cull_aabbs_frustum")]
#[cfg_attr(not(target_os = "psp"), no_mangle)]
pub extern "C" fn fnv_rs_cull_aabbs_frustum(
    fr: *const FnvRsFrustum,
    boxes: *const FnvRsAabb,
    vis_out: *mut u8,
    count: u32,
) -> u32 {
    if fr.is_null() || boxes.is_null() || vis_out.is_null() || count == 0 {
        return 0;
    }
    let f = unsafe { &*fr };
    let dsq = [
        f.detail_dist[0] * f.detail_dist[0],
        f.detail_dist[1] * f.detail_dist[1],
        f.detail_dist[2] * f.detail_dist[2],
    ];
    let mut visible: u32 = 0;
    for i in 0..(count as usize) {
        let b = unsafe { &*boxes.add(i) };
        let dg = if (b.detail_group as usize) < 3 { b.detail_group as usize } else { 0 };
        let cx = 0.5f32 * (b.min[0] + b.max[0]);
        let cy = 0.5f32 * (b.min[1] + b.max[1]);
        let cz = 0.5f32 * (b.min[2] + b.max[2]);
        let dx = cx - f.eye[0];
        let dy = cy - f.eye[1];
        let dz = cz - f.eye[2];
        if dx * dx + dy * dy + dz * dz > dsq[dg] {
            unsafe { *vis_out.add(i) = 0; }
            continue;
        }
        let mut inside = 1u8;
        for p in 0..6 {
            let pl = f.planes[p];
            let px = if pl[0] >= 0.0f32 { b.max[0] } else { b.min[0] };
            let py = if pl[1] >= 0.0f32 { b.max[1] } else { b.min[1] };
            let pz = if pl[2] >= 0.0f32 { b.max[2] } else { b.min[2] };
            if pl[0] * px + pl[1] * py + pl[2] * pz + pl[3] < 0.0f32 {
                inside = 0;
                break;
            }
        }
        unsafe { *vis_out.add(i) = inside; }
        visible += inside as u32;
    }
    visible
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn culls_outside_and_distant_detail_group() {
        let fr = FnvRsFrustum {
            planes: [
                [1.0, 0.0, 0.0, 10.0],
                [-1.0, 0.0, 0.0, 10.0],
                [0.0, 1.0, 0.0, 10.0],
                [0.0, -1.0, 0.0, 10.0],
                [0.0, 0.0, 1.0, 0.0],
                [0.0, 0.0, -1.0, 80.0],
            ],
            eye: [0.0, 0.0, 0.0],
            detail_dist: [80.0, 45.0, 20.0],
        };
        let boxes = [
            FnvRsAabb { min: [-1.0, -1.0, 5.0], max: [1.0, 1.0, 7.0], detail_group: 0, pad: [0; 3] },
            FnvRsAabb { min: [25.0, -1.0, 5.0], max: [27.0, 1.0, 7.0], detail_group: 0, pad: [0; 3] },
            FnvRsAabb { min: [-1.0, -1.0, 30.0], max: [1.0, 1.0, 32.0], detail_group: 2, pad: [0; 3] },
        ];
        let mut vis = [0u8; 3];
        let n = fnv_rs_cull_aabbs_frustum(&fr, boxes.as_ptr(), vis.as_mut_ptr(), 3);
        assert_eq!(n, 1);
        assert_eq!(vis, [1, 0, 0]);
    }
}
