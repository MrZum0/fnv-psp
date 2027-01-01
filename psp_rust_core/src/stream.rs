#[repr(C)]
#[derive(Copy, Clone, Debug, PartialEq, Eq)]
pub struct FnvRsCellCoord {
    pub x: i32,
    pub y: i32,
    pub ring: u32,
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_stream_plan")]
#[cfg_attr(not(target_os = "psp"), no_mangle)]
pub extern "C" fn fnv_rs_stream_plan(
    cell_x: i32,
    cell_y: i32,
    out_cells: *mut FnvRsCellCoord,
) -> u32 {
    if out_cells.is_null() {
        return 0;
    }
    const OFFSETS: [(i32, i32, u32); 9] = [
        (0, 0, 0),
        (1, 0, 1),
        (-1, 0, 1),
        (0, 1, 1),
        (0, -1, 1),
        (1, 1, 1),
        (-1, 1, 1),
        (1, -1, 1),
        (-1, -1, 1),
    ];
    for (idx, &(dx, dy, ring)) in OFFSETS.iter().enumerate() {
        unsafe {
            *out_cells.add(idx) = FnvRsCellCoord {
                x: cell_x + dx,
                y: cell_y + dy,
                ring,
            };
        }
    }
    9
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn generates_3x3_ring_centered_on_player_cell() {
        let mut out = [FnvRsCellCoord { x: 0, y: 0, ring: 99 }; 9];
        let n = fnv_rs_stream_plan(-15, -14, out.as_mut_ptr());
        assert_eq!(n, 9);
        assert_eq!(out[0], FnvRsCellCoord { x: -15, y: -14, ring: 0 });
        assert!(out[1..].iter().all(|c| c.ring == 1));
        assert!(out.iter().any(|c| c.x == -16 && c.y == -13));
    }
}
