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

pub const MOJAVE_HUB_COUNT: usize = 28;
pub const MOJAVE_ROAD_COUNT: usize = 30;
pub const MOJAVE_WORLD_HALF: f32 = 660.0;

/// 28 connected Mojave Wasteland locations across a vast 1,400m x 1,400m continuous desert!
pub static MOJAVE_HUBS: [RsHubMeta; MOJAVE_HUB_COUNT] = [
    // 0..15: Core Act I/II Mojave loop (expanded to true regional scale!)
    RsHubMeta { id:  0, zone_id: Z_GOODSPRINGS, is_settlement: 1, landmark_kind: 0, ax: -260.0, az:  140.0, map_x: 22, map_y: 62 }, // Goodsprings
    RsHubMeta { id:  1, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 0, ax: -255.0, az:  210.0, map_x: 22, map_y: 68 }, // Goodsprings Source
    RsHubMeta { id:  2, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 0, ax: -230.0, az:  295.0, map_x: 25, map_y: 75 }, // Jean Sky Diving
    RsHubMeta { id:  3, zone_id: Z_PRIMM,       is_settlement: 1, landmark_kind: 5, ax: -330.0, az:  440.0, map_x: 15, map_y: 88 }, // Mojave Outpost (NCR)
    RsHubMeta { id:  4, zone_id: Z_PRIMM,       is_settlement: 1, landmark_kind: 0, ax: -195.0, az:  390.0, map_x: 28, map_y: 84 }, // Primm (I-15)
    RsHubMeta { id:  5, zone_id: Z_PRIMM,       is_settlement: 0, landmark_kind: 0, ax:  -35.0, az:  385.0, map_x: 44, map_y: 83 }, // Nipton Hwy 95
    RsHubMeta { id:  6, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 0, ax:   95.0, az:  305.0, map_x: 57, map_y: 76 }, // Wolfhorn Ranch
    RsHubMeta { id:  7, zone_id: Z_NOVAC,       is_settlement: 1, landmark_kind: 3, ax:  205.0, az:  195.0, map_x: 68, map_y: 66 }, // Novac (Dinky)
    RsHubMeta { id:  8, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 7, ax:  105.0, az:  145.0, map_x: 58, map_y: 62 }, // REPCONN Test Site
    RsHubMeta { id:  9, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 2, ax:  200.0, az:   65.0, map_x: 68, map_y: 55 }, // HELIOS One
    RsHubMeta { id: 10, zone_id: Z_BOULDER,     is_settlement: 0, landmark_kind: 0, ax:  190.0, az:  -45.0, map_x: 67, map_y: 45 }, // El Dorado Substation
    RsHubMeta { id: 11, zone_id: Z_BOULDER,     is_settlement: 1, landmark_kind: 0, ax:  235.0, az: -155.0, map_x: 71, map_y: 35 }, // Boulder City
    RsHubMeta { id: 12, zone_id: Z_GUNRUNNERS,  is_settlement: 1, landmark_kind: 0, ax:  105.0, az: -235.0, map_x: 58, map_y: 28 }, // Gun Runners Kiosk
    RsHubMeta { id: 13, zone_id: Z_STRIP,       is_settlement: 0, landmark_kind: 0, ax:   45.0, az: -275.0, map_x: 52, map_y: 24 }, // Freeside East Gate
    RsHubMeta { id: 14, zone_id: Z_STRIP,       is_settlement: 1, landmark_kind: 1, ax:    0.0, az: -335.0, map_x: 48, map_y: 19 }, // New Vegas Strip
    RsHubMeta { id: 15, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 0, ax: -135.0, az:   15.0, map_x: 34, map_y: 50 }, // Sloan / Quarry Junction
    // 16..27: 12 NEW Frontier & In-Between Mojave Locations (ReSA-PSP-DX vast open world!)
    RsHubMeta { id: 16, zone_id: Z_PRIMM,       is_settlement: 0, landmark_kind: 0, ax:  125.0, az:  440.0, map_x: 60, map_y: 88 }, // Camp Searchlight
    RsHubMeta { id: 17, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 0, ax:  295.0, az:  385.0, map_x: 77, map_y: 83 }, // Cottonwood Cove
    RsHubMeta { id: 18, zone_id: Z_NOVAC,       is_settlement: 0, landmark_kind: 0, ax:  320.0, az:  175.0, map_x: 80, map_y: 65 }, // Nelson (Legion Outpost)
    RsHubMeta { id: 19, zone_id: Z_BOULDER,     is_settlement: 0, landmark_kind: 0, ax:  310.0, az:   45.0, map_x: 79, map_y: 53 }, // Camp Forlorn Hope
    RsHubMeta { id: 20, zone_id: Z_BOULDER,     is_settlement: 1, landmark_kind: 4, ax:  360.0, az: -210.0, map_x: 84, map_y: 30 }, // Hoover Dam
    RsHubMeta { id: 21, zone_id: Z_BOULDER,     is_settlement: 0, landmark_kind: 0, ax:  445.0, az: -155.0, map_x: 92, map_y: 35 }, // The Fort (Caesar's Camp)
    RsHubMeta { id: 22, zone_id: Z_GUNRUNNERS,  is_settlement: 0, landmark_kind: 0, ax:  205.0, az: -290.0, map_x: 68, map_y: 23 }, // Camp Golf (NCR Rangers)
    RsHubMeta { id: 23, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 6, ax:  -65.0, az:  -55.0, map_x: 41, map_y: 44 }, // Black Mountain Radio
    RsHubMeta { id: 24, zone_id: Z_GOODSPRINGS, is_settlement: 0, landmark_kind: 0, ax:   35.0, az:   45.0, map_x: 51, map_y: 53 }, // Hidden Valley (BoS)
    RsHubMeta { id: 25, zone_id: Z_STRIP,       is_settlement: 1, landmark_kind: 0, ax:   25.0, az: -175.0, map_x: 50, map_y: 33 }, // Camp McCarran (NCR)
    RsHubMeta { id: 26, zone_id: Z_STRIP,       is_settlement: 1, landmark_kind: 0, ax:  190.0, az: -455.0, map_x: 67, map_y:  8 }, // Nellis AFB (Boomers)
    RsHubMeta { id: 27, zone_id: Z_GOODSPRINGS, is_settlement: 1, landmark_kind: 0, ax: -295.0, az: -355.0, map_x: 18, map_y: 17 }, // Red Rock & Jacobstown
];

pub static MOJAVE_ROADS: [[f32; 4]; MOJAVE_ROAD_COUNT] = [
    [-260.0,  140.0, -255.0,  210.0], // Goodsprings -> Goodsprings Source
    [-255.0,  210.0, -230.0,  295.0], // Source -> Jean Sky Diving
    [-230.0,  295.0, -195.0,  390.0], // Jean -> Primm
    [-195.0,  390.0, -330.0,  440.0], // Primm -> Mojave Outpost
    [-195.0,  390.0,  -35.0,  385.0], // Primm -> Nipton
    [ -35.0,  385.0,  125.0,  440.0], // Nipton -> Camp Searchlight
    [ 125.0,  440.0,  295.0,  385.0], // Searchlight -> Cottonwood Cove
    [ -35.0,  385.0,   95.0,  305.0], // Nipton -> Wolfhorn Ranch
    [  95.0,  305.0,  205.0,  195.0], // Wolfhorn -> Novac
    [ 205.0,  195.0,  105.0,  145.0], // Novac -> REPCONN
    [ 205.0,  195.0,  320.0,  175.0], // Novac -> Nelson
    [ 320.0,  175.0,  310.0,   45.0], // Nelson -> Camp Forlorn Hope
    [ 205.0,  195.0,  200.0,   65.0], // Novac -> HELIOS One
    [ 200.0,   65.0,  310.0,   45.0], // HELIOS -> Forlorn Hope
    [ 200.0,   65.0,  190.0,  -45.0], // HELIOS -> El Dorado
    [ 190.0,  -45.0,  235.0, -155.0], // El Dorado -> Boulder City
    [ 235.0, -155.0,  360.0, -210.0], // Boulder City -> Hoover Dam
    [ 360.0, -210.0,  445.0, -155.0], // Hoover Dam -> The Fort
    [ 235.0, -155.0,  205.0, -290.0], // Boulder City -> Camp Golf
    [ 235.0, -155.0,  105.0, -235.0], // Boulder City -> Gun Runners
    [ 105.0, -235.0,   45.0, -275.0], // Gun Runners -> Freeside
    [  45.0, -275.0,    0.0, -335.0], // Freeside -> New Vegas Strip
    [ 105.0, -235.0,  190.0, -455.0], // Gun Runners -> Nellis AFB
    [  45.0, -275.0,   25.0, -175.0], // Freeside -> Camp McCarran
    [  25.0, -175.0,  -65.0,  -55.0], // McCarran -> Black Mountain
    [ -65.0,  -55.0,   35.0,   45.0], // Black Mountain -> Hidden Valley
    [  35.0,   45.0,  105.0,  145.0], // Hidden Valley -> REPCONN
    [-260.0,  140.0, -135.0,   15.0], // Goodsprings -> Sloan / Quarry
    [-135.0,   15.0,    0.0, -335.0], // Sloan -> New Vegas Strip (Deathclaw Shortcut!)
    [   0.0, -335.0, -295.0, -355.0], // Strip -> Red Rock & Jacobstown
];

#[inline]
pub fn world_to_map_uv_inner(x: f32, z: f32) -> (i32, i32) {
    let mut u = ((x + 410.0) / 920.0) * 86.0 + 7.0;
    let mut v = ((z + 500.0) / 1020.0) * 86.0 + 7.0;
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

    // Spatial 64m exterior cell grid coordinates (mirrors FalloutNV.esm XCLC grid)
    let gx = ((px / 64.0) + if px >= 0.0 { 0.5 } else { -0.5 }) as i16;
    let gz = ((-pz / 64.0) + if -pz >= 0.0 { 0.5 } else { -0.5 }) as i16;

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
        let req = RsStreamReq { px: -260.0, pz: 140.0, neighbor_dist: 130.0, horizon_dist: 560.0 };
        let mut plan = RsStreamPlan {
            primary_hub: -1, neighbor_a: -1, neighbor_b: -1,
            sector_gx: 0, sector_gz: 0, primary_dist: 0.0,
            landmark_count: 0, landmark_hubs: [0; 8],
        };
        fnv_rs_plan_stream_req(&req, &mut plan);
        assert_eq!(plan.primary_hub, 0);
        assert_eq!(plan.neighbor_a, 1); // Goodsprings Source (70m away)
        assert!(plan.landmark_count >= 2);
    }
}
