//! Vast 1,400m x 1,400m Mojave Wasteland open-world multi-biome heightmap & highway evaluator
//! compiled in `no_std` Rust (zero `libm` and zero `core::panicking` dependencies!).
//!
//! Covers all 28 connected Mojave hubs & 30 paved highway/trail corridors, flattening
//! settlement pads & highway roadbeds smoothly while sculpting Mojave dunes, Black Mountain,
//! Red Rock Canyon, Jacobstown highlands, and the Colorado River / Hoover Dam canyon.

use crate::world_stream::{world_to_map_uv_inner, MOJAVE_HUBS, MOJAVE_ROADS};

const PI: f32 = 3.14159265;
const TWO_PI: f32 = 6.28318530;
const INV_TWO_PI: f32 = 0.15915494;

const POINT_HEIGHT: u32 = 1;
const POINT_ROAD: u32 = 2;
const POINT_MAPUV: u32 = 4;
const POINT_RETAIL_LAND: u32 = 8;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsPointQuery {
    pub open_world: i32,
    pub flags: u32,
    pub x: f32,
    pub z: f32,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsPointResult {
    pub height: f32,
    pub road: i32,
    pub map_x: i32,
    pub map_y: i32,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsTerrainGridReq {
    pub open_world: i32,
    pub ox_cell: i32,
    pub oz_cell: i32,
    pub tiles: u32,
    pub step: f32,
    pub out_heights: *mut f32,
    pub out_roads: *mut u8,
}

/// Fast minimax sine (~1e-4 accuracy, zero libm call overhead on MIPS Allegrex!).
#[inline]
pub fn fast_sin(x: f32) -> f32 {
    let mut k = (x * INV_TWO_PI) as i32;
    if x < 0.0 {
        k -= 1;
    }
    let mut r = x - (k as f32) * TWO_PI;
    if r > PI {
        r -= TWO_PI;
    }
    const B: f32 = 4.0 / PI;
    const C: f32 = -4.0 / (PI * PI);
    const P: f32 = 0.225;
    let abs_r = if r < 0.0 { -r } else { r };
    let y = B * r + C * r * abs_r;
    let abs_y = if y < 0.0 { -y } else { y };
    P * (y * abs_y - y) + y
}

#[inline]
pub fn fast_cos(x: f32) -> f32 {
    fast_sin(x + 1.5707963)
}

#[inline]
pub fn fast_sqrt(x: f32) -> f32 {
    if x <= 0.0 {
        return 0.0;
    }
    let i = 0x5f37_5a86u32.wrapping_sub(x.to_bits() >> 1);
    let mut y = f32::from_bits(i);
    let half_x = 0.5 * x;
    y = y * (1.5 - half_x * y * y);
    y = y * (1.5 - half_x * y * y);
    x * y
}

#[inline]
fn point_to_seg_dist_sq(px: f32, pz: f32, x1: f32, z1: f32, x2: f32, z2: f32) -> f32 {
    let dx = x2 - x1;
    let dz = z2 - z1;
    let len2 = dx * dx + dz * dz;
    let mut t = 0.0f32;
    if len2 > 1e-4 {
        t = ((px - x1) * dx + (pz - z1) * dz) / len2;
        if t < 0.0 {
            t = 0.0;
        } else if t > 1.0 {
            t = 1.0;
        }
    }
    let cx = x1 + t * dx;
    let cz = z1 + t * dz;
    let ex = px - cx;
    let ez = pz - cz;
    ex * ex + ez * ez
}

#[inline]
pub fn min_road_dist_sq(x: f32, z: f32) -> f32 {
    let mut best = 1e9f32;
    for r in MOJAVE_ROADS.iter() {
        let min_x = if r[0] < r[2] { r[0] } else { r[2] } - 16.0;
        let max_x = if r[0] > r[2] { r[0] } else { r[2] } + 16.0;
        let min_z = if r[1] < r[3] { r[1] } else { r[3] } - 16.0;
        let max_z = if r[1] > r[3] { r[1] } else { r[3] } + 16.0;
        if x < min_x || x > max_x || z < min_z || z > max_z {
            continue;
        }
        let d2 = point_to_seg_dist_sq(x, z, r[0], r[1], r[2], r[3]);
        if d2 < best {
            best = d2;
        }
    }
    best
}

#[inline]
pub fn road_proximity_inner(x: f32, z: f32) -> i32 {
    let d2 = min_road_dist_sq(x, z);
    if d2 < 0.7225 {
        2
    } else if d2 < 19.36 {
        1
    } else {
        0
    }
}

#[inline]
pub fn terrain_height_inner(open_world: i32, x: f32, z: f32) -> f32 {
    if open_world == 0 {
        let r2 = x * x + z * z;
        if r2 <= 400.0 {
            return 0.0;
        }
        let blend = if r2 >= 1444.0 {
            1.0
        } else {
            (fast_sqrt(r2) - 20.0) * (1.0 / 18.0)
        };
        let h = 1.4 * fast_sin(x * 0.055) * fast_cos(z * 0.055) + 0.7 * fast_cos((x - z) * 0.07);
        return h * blend;
    }

    /* Retail LAND active (open_world == 2): disable synthetic hub pad flattening & synthetic road cuts */
    let mut flat = 1.0f32;
    if open_world == 1 {
        for hub in MOJAVE_HUBS.iter() {
            let dx = x - hub.ax;
            let dz = z - hub.az;
            let d2 = dx * dx + dz * dz;
            let inner = if hub.is_settlement != 0 { 24.0 } else { 15.0 };
            let outer = inner + 16.0;
            if d2 >= outer * outer {
                continue;
            }
            if d2 <= inner * inner {
                return 0.0;
            }
            let f = (fast_sqrt(d2) - inner) * (1.0 / 16.0);
            if f < flat {
                flat = f;
            }
        }

        let rd2 = min_road_dist_sq(x, z);
        if rd2 <= 30.25 {
            return 0.0;
        }
        if rd2 < 182.25 {
            let rf = (fast_sqrt(rd2) - 5.5) * 0.125;
            if rf < flat {
                flat = rf;
            }
        }
    }

    let mut h = 2.65 * fast_sin(x * 0.015) * fast_cos(z * 0.014)
        + 1.35 * fast_sin((x + z) * 0.032)
        + 0.62 * fast_cos((x - z) * 0.054);
    if x < -240.0 && z < -300.0 {
        let ridge = ((-240.0 - x) * 0.012) + ((-300.0 - z) * 0.012);
        h += if ridge > 6.5 { 6.5 } else { ridge };
    }
    h * flat
}

/// Unified pointer-only ABI point evaluator for height, road proximity, and/or Pip-Boy map UV.
#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_eval_point_req")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_eval_point_req")]
pub extern "C" fn fnv_rs_eval_point_req(q: *const RsPointQuery, out: *mut RsPointResult) {
    if q.is_null() || out.is_null() {
        return;
    }
    let qr = unsafe { &*q };
    let res = unsafe { &mut *out };
    let retail_land = qr.open_world == 2 || (qr.flags & POINT_RETAIL_LAND) != 0;
    if (qr.flags & POINT_HEIGHT) != 0 {
        let mode = if retail_land { 2 } else { qr.open_world };
        res.height = terrain_height_inner(mode, qr.x, qr.z);
    }
    if (qr.flags & POINT_ROAD) != 0 {
        res.road = if retail_land { 0 } else { road_proximity_inner(qr.x, qr.z) };
    }
    if (qr.flags & POINT_MAPUV) != 0 {
        let (mx, my) = world_to_map_uv_inner(qr.x, qr.z);
        res.map_x = mx;
        res.map_y = my;
    }
}

/// Fill an entire `(tiles + 1) x (tiles + 1)` height grid and `tiles x tiles` road grid
/// in ONE compiled Rust pass (eliminating ~4,000 C->Rust FFI calls on terrain scroll!).
#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_eval_terrain_grid_req")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_eval_terrain_grid_req")]
pub extern "C" fn fnv_rs_eval_terrain_grid_req(req: *const RsTerrainGridReq) {
    if req.is_null() {
        return;
    }
    let r = unsafe { &*req };
    if r.out_heights.is_null() || r.out_roads.is_null() || r.tiles == 0 || r.tiles > 96 {
        return;
    }
    let verts = (r.tiles + 1) as usize;
    let t = r.tiles as usize;

    let mut gz = 0usize;
    while gz < verts {
        let wz = ((r.oz_cell + gz as i32) as f32) * r.step;
        let row = gz * verts;
        let mut gx = 0usize;
        while gx < verts {
            let wx = ((r.ox_cell + gx as i32) as f32) * r.step;
            let h = terrain_height_inner(r.open_world, wx, wz);
            unsafe {
                *r.out_heights.add(row + gx) = h;
            }
            gx += 1;
        }
        gz += 1;
    }

    let mut rz = 0usize;
    while rz < t {
        let mz = (((r.oz_cell + rz as i32) as f32) + 0.5) * r.step;
        let row = rz * t;
        let mut rx = 0usize;
        while rx < t {
            let mx = (((r.ox_cell + rx as i32) as f32) + 0.5) * r.step;
            let road = if r.open_world == 1 {
                road_proximity_inner(mx, mz) as u8
            } else {
                0
            };
            unsafe {
                *r.out_roads.add(row + rx) = road;
            }
            rx += 1;
        }
        rz += 1;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn fast_trig_and_sqrt_accuracy() {
        assert!((fast_sin(0.0)).abs() < 0.01);
        assert!((fast_sin(1.5707963) - 1.0).abs() < 0.01);
        assert!((fast_cos(0.0) - 1.0).abs() < 0.01);
        assert!((fast_sqrt(144.0) - 12.0).abs() < 0.001);
    }

    #[test]
    fn settlements_and_highways_flatten_cleanly() {
        assert!(terrain_height_inner(1, -440.0, 240.0).abs() < 0.001); // Goodsprings
        assert!(terrain_height_inner(1, 615.0, -355.0).abs() < 0.001); // Hoover Dam
        assert!(road_proximity_inner(-438.0, 300.0) > 0);
    }

    #[test]
    fn retail_land_active_disables_synthetic_hub_pad_flattening() {
        // When retail_land_active (open_world == 2 or POINT_RETAIL_LAND flag) is set,
        // Goodsprings (-440, 240) is NOT artificially flattened to 0.0 and synthetic road is disabled.
        let q = RsPointQuery { open_world: 2, flags: POINT_HEIGHT | POINT_ROAD, x: -440.0, z: 240.0 };
        let mut out = RsPointResult { height: 0.0, road: -1, map_x: 0, map_y: 0 };
        fnv_rs_eval_point_req(&q, &mut out);
        assert!(out.height.abs() > 0.01);
        assert_eq!(out.road, 0);
    }
}
