//! ReSA-PSP-DX & `nv-rs` inspired Vast Open-World Spatial Sector Streamer (1,400m x 1,400m Mojave!).
//!
//! Architecture:
//! - **28 Connected Mojave Wasteland Hubs** spanning `-650m .. +650m` on X and Z (from Mojave
//!   Outpost & Cottonwood Cove in the South to Hoover Dam in the East, Jacobstown & Red Rock
//!   Canyon in the NW, and Nellis AFB & New Vegas Strip in the North!).
//! - **Multi-Ring Streaming Planner (`fnv_rs_plan_stream_req`):**
//!   - Ring 0 (Active Sector): nearest hub streams full buildings, actors & interiors
//!   - Ring 1 (Neighbor Ring): up to 2 adjacent hubs within `135m` pre-stream seamlessly
//!   - Ring 2 (Distant Horizon Skyline LODs): iconic Mojave mega-landmarks (Lucky 38 Tower,
//!     HELIOS One Spire, Dinky the T-Rex, Hoover Dam Monolith, Black Mountain Tower, Ranger
//!     Unification Statues, REPCONN Rocket Dome) stay visible up to `480m` across the desert!
//! - **O(1) Spatial Grid Cell Hashing:** Maps `(x, z)` to `(gx, gz)` sector coordinates like
//!   `nv-rs`'s exterior `OFST` cell grid so streaming updates trigger ZERO per-frame allocation.

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsHubMeta {
    pub id: u8,
    pub zone_id: u8,
    pub is_settlement: u8,
    pub landmark_kind: u8, // 0=none, 1=Lucky38, 2=Helios, 3=Dinky, 4=HooverDam, 5=RangerStatues, 6=BlackMtn, 7=Repconn
    pub ax: f32,
    pub az: f32,
    pub map_x: u8,
    pub map_y: u8,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsStreamReq {
    pub px: f32,
    pub pz: f32,
    pub neighbor_dist: f32,
    pub horizon_dist: f32,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct RsStreamPlan {
    pub primary_hub: i32,
    pub neighbor_a: i32,
    pub neighbor_b: i32,
    pub sector_gx: i16,
    pub sector_gz: i16,
    pub primary_dist: f32,
    pub landmark_count: u8,
    pub landmark_hubs: [u8; 8],
}

// ZoneId constants matching psp_engine/src/engine_types.h
const Z_GOODSPRINGS: u8 = 0;
const Z_PRIMM: u8 = 1;
const Z_NOVAC: u8 = 2;
const Z_BOULDER: u8 = 3;
const Z_STRIP: u8 = 4;
const Z_GUNRUNNERS: u8 = 9;

pub const MOJAVE_HUB_COUNT: usize = 32;
pub const MOJAVE_ROAD_COUNT: usize = 35;
pub const MOJAVE_WORLD_HALF: f32 = 3600.0;
pub const GAMEBRYO_CELL_M: f32 = 4096.0 / 70.0; /* 58.514286 m per retail FNV exterior cell */

#[inline]
fn floor_i16(v: f32) -> i16 {
    let i = v as i32;
    let f = if (i as f32) > v { i - 1 } else { i };
    f as i16
}

/// 32 connected Mojave Wasteland locations across a vast 2,400m x 2,400m continuous desert (v0.15.0)!
pub static MOJAVE_HUBS: [RsHubMeta; MOJAVE_HUB_COUNT] = [
    // 0..15: Core Act I/II Mojave loop (expanded 1.7x to vast 2.4km regional scale!)
    RsHubMeta { id:  0, zone_id: Z_GOODSPRINGS, is_settlement: 1, landmark_kind: 0, ax: -440.0, az:  240.0, map_x: 21, map_y: 62 }, // Goodsprings
    RsHubMeta { id:  1, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 0, ax: -435.0, az:  360.0, map_x: 21, map_y: 68 }, // Goodsprings Source
    RsHubMeta { id:  2, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 0, ax: -390.0, az:  500.0, map_x: 24, map_y: 75 }, // Jean Sky Diving
    RsHubMeta { id:  3, zone_id: Z_PRIMM,       is_settlement: 1, landmark_kind: 5, ax: -560.0, az:  750.0, map_x: 14, map_y: 88 }, // Mojave Outpost (NCR)
    RsHubMeta { id:  4, zone_id: Z_PRIMM,       is_settlement: 1, landmark_kind: 0, ax: -330.0, az:  665.0, map_x: 27, map_y: 84 }, // Primm (I-15)
    RsHubMeta { id:  5, zone_id: Z_PRIMM,       is_settlement: 0, landmark_kind: 0, ax:  -60.0, az:  655.0, map_x: 43, map_y: 83 }, // Nipton Hwy 95
    RsHubMeta { id:  6, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 0, ax:  160.0, az:  520.0, map_x: 56, map_y: 76 }, // Wolfhorn Ranch
    RsHubMeta { id:  7, zone_id: Z_NOVAC,       is_settlement: 1, landmark_kind: 3, ax:  350.0, az:  330.0, map_x: 68, map_y: 66 }, // Novac (Dinky)
    RsHubMeta { id:  8, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 7, ax:  180.0, az:  245.0, map_x: 57, map_y: 62 }, // REPCONN Test Site
    RsHubMeta { id:  9, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 2, ax:  340.0, az:  110.0, map_x: 67, map_y: 55 }, // HELIOS One
    RsHubMeta { id: 10, zone_id: Z_BOULDER,     is_settlement: 0, landmark_kind: 0, ax:  325.0, az:  -75.0, map_x: 66, map_y: 45 }, // El Dorado Substation
    RsHubMeta { id: 11, zone_id: Z_BOULDER,     is_settlement: 1, landmark_kind: 0, ax:  400.0, az: -265.0, map_x: 71, map_y: 35 }, // Boulder City
    RsHubMeta { id: 12, zone_id: Z_GUNRUNNERS,  is_settlement: 1, landmark_kind: 0, ax:  180.0, az: -400.0, map_x: 58, map_y: 28 }, // Gun Runners Kiosk
    RsHubMeta { id: 13, zone_id: Z_STRIP,       is_settlement: 0, landmark_kind: 0, ax:   75.0, az: -470.0, map_x: 52, map_y: 24 }, // Freeside East Gate
    RsHubMeta { id: 14, zone_id: Z_STRIP,       is_settlement: 1, landmark_kind: 1, ax:    0.0, az: -570.0, map_x: 47, map_y: 19 }, // New Vegas Strip
    RsHubMeta { id: 15, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 0, ax: -230.0, az:   25.0, map_x: 34, map_y: 50 }, // Sloan / Quarry Junction
    // 16..27: Frontier Mojave Hubs (scaled to 2.4km)
    RsHubMeta { id: 16, zone_id: Z_PRIMM,       is_settlement: 0, landmark_kind: 0, ax:  215.0, az:  750.0, map_x: 60, map_y: 88 }, // Camp Searchlight
    RsHubMeta { id: 17, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 0, ax:  500.0, az:  655.0, map_x: 77, map_y: 83 }, // Cottonwood Cove
    RsHubMeta { id: 18, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 0, ax:  545.0, az:  300.0, map_x: 79, map_y: 65 }, // Nelson (Legion Outpost)
    RsHubMeta { id: 19, zone_id: Z_BOULDER,     is_settlement: 0, landmark_kind: 0, ax:  525.0, az:   75.0, map_x: 78, map_y: 53 }, // Camp Forlorn Hope
    RsHubMeta { id: 20, zone_id: Z_BOULDER,     is_settlement: 1, landmark_kind: 4, ax:  615.0, az: -355.0, map_x: 84, map_y: 30 }, // Hoover Dam
    RsHubMeta { id: 21, zone_id: Z_BOULDER,     is_settlement: 0, landmark_kind: 0, ax:  760.0, az: -265.0, map_x: 92, map_y: 35 }, // The Fort (Caesar's Camp)
    RsHubMeta { id: 22, zone_id: Z_GUNRUNNERS,  is_settlement: 0, landmark_kind: 0, ax:  350.0, az: -495.0, map_x: 68, map_y: 23 }, // Camp Golf (NCR Rangers)
    RsHubMeta { id: 23, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 6, ax: -110.0, az:  -95.0, map_x: 41, map_y: 44 }, // Black Mountain Radio
    RsHubMeta { id: 24, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 0, ax:   60.0, az:   75.0, map_x: 51, map_y: 53 }, // Hidden Valley (BoS)
    RsHubMeta { id: 25, zone_id: Z_STRIP,       is_settlement: 1, landmark_kind: 0, ax:   45.0, az: -300.0, map_x: 50, map_y: 33 }, // Camp McCarran (NCR)
    RsHubMeta { id: 26, zone_id: Z_STRIP,       is_settlement: 1, landmark_kind: 0, ax:  325.0, az: -775.0, map_x: 67, map_y:  8 }, // Nellis AFB (Boomers)
    RsHubMeta { id: 27, zone_id: Z_GOODSPRINGS, is_settlement: 1, landmark_kind: 0, ax: -500.0, az: -605.0, map_x: 18, map_y: 17 }, // Red Rock & Jacobstown
    // 28..31: 4 NEW Authentic In-Between Mojave Landmarks (v0.15.0)!
    RsHubMeta { id: 28, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 0, ax: -435.0, az:  130.0, map_x: 21, map_y: 56 }, // Goodsprings Cemetery
    RsHubMeta { id: 29, zone_id: Z_PRIMM,       is_settlement: 0, landmark_kind: 0, ax: -115.0, az:  515.0, map_x: 40, map_y: 76 }, // Primm Pass (Shortcut)
    RsHubMeta { id: 30, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 0, ax:  330.0, az:  220.0, map_x: 66, map_y: 60 }, // Gibson Scrap Yard
    RsHubMeta { id: 31, zone_id: Z_BOULDER,     is_settlement: 1, landmark_kind: 0, ax:  310.0, az: -175.0, map_x: 65, map_y: 40 }, // 188 Trading Post
];

pub static MOJAVE_ROADS: [[f32; 4]; MOJAVE_ROAD_COUNT] = [
    [-440.0,  240.0, -435.0,  360.0], // Goodsprings -> Goodsprings Source
    [-435.0,  360.0, -390.0,  500.0], // Source -> Jean Sky Diving
    [-390.0,  500.0, -330.0,  665.0], // Jean -> Primm
    [-330.0,  665.0, -560.0,  750.0], // Primm -> Mojave Outpost
    [-330.0,  665.0,  -60.0,  655.0], // Primm -> Nipton
    [ -60.0,  655.0,  215.0,  750.0], // Nipton -> Camp Searchlight
    [ 215.0,  750.0,  500.0,  655.0], // Searchlight -> Cottonwood Cove
    [ -60.0,  655.0,  160.0,  520.0], // Nipton -> Wolfhorn Ranch
    [ 160.0,  520.0,  350.0,  330.0], // Wolfhorn -> Novac
    [ 350.0,  330.0,  180.0,  245.0], // Novac -> REPCONN
    [ 350.0,  330.0,  545.0,  300.0], // Novac -> Nelson
    [ 545.0,  300.0,  525.0,   75.0], // Nelson -> Camp Forlorn Hope
    [ 350.0,  330.0,  330.0,  220.0], // Novac -> Gibson Scrap Yard
    [ 330.0,  220.0,  340.0,  110.0], // Gibson -> HELIOS One
    [ 340.0,  110.0,  525.0,   75.0], // HELIOS -> Forlorn Hope
    [ 340.0,  110.0,  325.0,  -75.0], // HELIOS -> El Dorado
    [ 325.0,  -75.0,  310.0, -175.0], // El Dorado -> 188 Trading Post
    [ 310.0, -175.0,  400.0, -265.0], // 188 Trading Post -> Boulder City
    [ 400.0, -265.0,  615.0, -355.0], // Boulder City -> Hoover Dam
    [ 615.0, -355.0,  760.0, -265.0], // Hoover Dam -> The Fort
    [ 400.0, -265.0,  350.0, -495.0], // Boulder City -> Camp Golf
    [ 400.0, -265.0,  180.0, -400.0], // Boulder City -> Gun Runners
    [ 180.0, -400.0,   75.0, -470.0], // Gun Runners -> Freeside
    [  75.0, -470.0,    0.0, -570.0], // Freeside -> New Vegas Strip
    [ 180.0, -400.0,  325.0, -775.0], // Gun Runners -> Nellis AFB
    [  75.0, -470.0,   45.0, -300.0], // Freeside -> Camp McCarran
    [  45.0, -300.0, -110.0,  -95.0], // McCarran -> Black Mountain
    [-110.0,  -95.0,   60.0,   75.0], // Black Mountain -> Hidden Valley
    [  60.0,   75.0,  180.0,  245.0], // Hidden Valley -> REPCONN
    [-440.0,  240.0, -435.0,  130.0], // Goodsprings -> Goodsprings Cemetery
    [-435.0,  130.0, -230.0,   25.0], // Goodsprings Cemetery -> Sloan / Quarry
    [-230.0,   25.0,    0.0, -570.0], // Sloan -> New Vegas Strip (Deathclaw Shortcut!)
    [   0.0, -570.0, -500.0, -605.0], // Strip -> Red Rock & Jacobstown
    [-330.0,  665.0, -115.0,  515.0], // Primm -> Primm Pass
    [-115.0,  515.0,  160.0,  520.0], // Primm Pass -> Wolfhorn / Novac
];

#[inline]
pub fn world_to_map_uv_inner(x: f32, z: f32) -> (i32, i32) {
    let mut u = ((x + 680.0) / 1540.0) * 86.0 + 7.0;
    let mut v = ((z + 860.0) / 1720.0) * 86.0 + 7.0;
    if u < 5.0 { u = 5.0; }
    if u > 95.0 { u = 95.0; }
    if v < 5.0 { v = 5.0; }
    if v > 95.0 { v = 95.0; }
    ((u + 0.5) as i32, (v + 0.5) as i32)
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_hub_count")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_hub_count")]
pub extern "C" fn fnv_rs_hub_count() -> u32 {
    MOJAVE_HUB_COUNT as u32
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_get_hub_meta")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_get_hub_meta")]
pub extern "C" fn fnv_rs_get_hub_meta(hub_idx: u32, out: *mut RsHubMeta) -> i32 {
    if out.is_null() || (hub_idx as usize) >= MOJAVE_HUB_COUNT {
        return -1;
    }
    unsafe {
        *out = *MOJAVE_HUBS.as_ptr().add(hub_idx as usize);
    }
    0
}

/// ReSA-PSP-DX-inspired O(1) sector & multi-ring horizon streaming planner.
/// Picks the active primary hub, up to 2 adjacent streaming neighbors within `neighbor_dist`,
/// and up to 8 visible distant Mojave mega-landmarks within `horizon_dist` (e.g. 480m).
#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_plan_stream_req")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_plan_stream_req")]
pub extern "C" fn fnv_rs_plan_stream_req(req: *const RsStreamReq, out: *mut RsStreamPlan) {
    if req.is_null() || out.is_null() {
        return;
    }
    let r = unsafe { &*req };
    let px = r.px;
    let pz = r.pz;

    let mut best_i = 0i32;
    let mut best_d2 = 1e12f32;
    let mut nb_a = -1i32;
    let mut nb_a_d2 = 1e12f32;
    let mut nb_b = -1i32;
    let mut nb_b_d2 = 1e12f32;

    let nb_lim2 = r.neighbor_dist * r.neighbor_dist;
    let hz_lim2 = r.horizon_dist * r.horizon_dist;

    let mut lm_list = [0u8; 8];
    let mut lm_n = 0usize;

    let mut idx = 0usize;
    while idx < MOJAVE_HUB_COUNT {
        let h = unsafe { *MOJAVE_HUBS.as_ptr().add(idx) };
        let dx = px - h.ax;
        let dz = pz - h.az;
        let d2 = dx * dx + dz * dz;

        if d2 < best_d2 {
            nb_b = nb_a;
            nb_b_d2 = nb_a_d2;
            nb_a = best_i;
            nb_a_d2 = best_d2;
            best_i = idx as i32;
            best_d2 = d2;
        } else if d2 < nb_a_d2 {
            nb_b = nb_a;
            nb_b_d2 = nb_a_d2;
            nb_a = idx as i32;
            nb_a_d2 = d2;
        } else if d2 < nb_b_d2 {
            nb_b = idx as i32;
            nb_b_d2 = d2;
        }

        if h.landmark_kind != 0 && d2 > 1600.0 && d2 <= hz_lim2 && lm_n < 8 {
            unsafe {
                *lm_list.as_mut_ptr().add(lm_n) = idx as u8;
            }
            lm_n += 1;
        }
        idx += 1;
    }

    if nb_a_d2 > nb_lim2 {
        nb_a = -1;
    }
    if nb_b_d2 > nb_lim2 {
        nb_b = -1;
    }

    // True Gamebryo exterior cell grid coordinates (4096 / 70 = 58.514286m per cell, matching FalloutNV.esm XCLC)
    let gx = floor_i16(px / GAMEBRYO_CELL_M);
    let gz = floor_i16(-pz / GAMEBRYO_CELL_M);

    unsafe {
        *out = RsStreamPlan {
            primary_hub: best_i,
            neighbor_a: nb_a,
            neighbor_b: nb_b,
            sector_gx: gx,
            sector_gz: gz,
            primary_dist: crate::terrain::fast_sqrt(best_d2),
            landmark_count: lm_n as u8,
            landmark_hubs: lm_list,
        };
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stream_plan_selects_active_hub_and_distant_horizon_landmarks() {
        let req = RsStreamReq { px: -440.0, pz: 240.0, neighbor_dist: 240.0, horizon_dist: 960.0 };
        let mut plan = RsStreamPlan {
            primary_hub: -1, neighbor_a: -1, neighbor_b: -1,
            sector_gx: 0, sector_gz: 0, primary_dist: 0.0,
            landmark_count: 0, landmark_hubs: [0; 8],
        };
        fnv_rs_plan_stream_req(&req, &mut plan);
        assert_eq!(plan.primary_hub, 0);
        assert_eq!(plan.neighbor_a, 28); // Goodsprings Cemetery (110m north)
        assert_eq!(plan.neighbor_b, 1);  // Goodsprings Source (120m south)
        assert!(plan.landmark_count >= 2);
    }

    #[test]
    fn stream_plan_computes_gamebryo_58m_cells_up_to_3600m() {
        assert!(MOJAVE_WORLD_HALF >= 3599.0);
        let cell_m: f32 = 4096.0 / 70.0; // 58.514286m
        let req = RsStreamReq {
            px: -16.5 * cell_m,
            pz:  10.5 * cell_m,
            neighbor_dist: 240.0,
            horizon_dist: 960.0,
        };
        let mut plan = RsStreamPlan {
            primary_hub: -1, neighbor_a: -1, neighbor_b: -1,
            sector_gx: 0, sector_gz: 0, primary_dist: 0.0,
            landmark_count: 0, landmark_hubs: [0; 8],
        };
        fnv_rs_plan_stream_req(&req, &mut plan);
        assert_eq!(plan.sector_gx, -17);
        assert_eq!(plan.sector_gz, -11);

        let far = RsStreamReq { px: 3400.0, pz: -3400.0, neighbor_dist: 240.0, horizon_dist: 960.0 };
        fnv_rs_plan_stream_req(&far, &mut plan);
        assert_eq!(plan.sector_gx, 58);
        assert_eq!(plan.sector_gz, 58);
    }
}
