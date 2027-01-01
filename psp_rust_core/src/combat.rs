#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsHitIn {
    pub base_damage: f32,
    pub condition_01: f32,
    pub target_dt: f32,
    pub target_dr: f32,
    pub ammo_subtype: u8,
    pub is_crit: u8,
    pub has_better_crits: u8,
    pub limb: u8,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsHitOut {
    pub final_damage: f32,
    pub limb_damage: f32,
    pub dt_blocked: u32,
}

#[repr(C)]
#[derive(Copy, Clone)]
pub struct FnvRsVatsIn {
    pub skill: i32,
    pub dist_m: f32,
    pub limb: u8,
    pub has_sniper: u8,
    pub pad: [u8; 2],
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_combat_damage")]
#[cfg_attr(not(target_os = "psp"), no_mangle)]
pub extern "C" fn fnv_rs_combat_damage(inp: *const FnvRsHitIn, out: *mut FnvRsHitOut) {
    if inp.is_null() || out.is_null() {
        return;
    }
    let i = unsafe { &*inp };
    let cond = if i.condition_01 < 0.0f32 { 0.0f32 } else if i.condition_01 > 1.0f32 { 1.0f32 } else { i.condition_01 };
    let cond_mult = 0.5f32 + 0.5f32 * cond;
    let (ammo_mult, mut dt_eff) = match i.ammo_subtype {
        1 => (1.75f32, i.target_dt * 3.0f32),
        2 => (0.95f32, i.target_dt - 15.0f32),
        3 => (1.25f32, i.target_dt - 2.0f32),
        4 => (1.50f32, i.target_dt - 5.0f32),
        _ => (1.00f32, i.target_dt),
    };
    if dt_eff < 0.0f32 { dt_eff = 0.0f32; }

    let mut raw = i.base_damage * cond_mult * ammo_mult;
    if i.is_crit != 0 {
        raw += i.base_damage * if i.has_better_crits != 0 { 1.5f32 } else { 1.0f32 };
    }
    let dr = if i.target_dr < 0.0f32 { 0.0f32 } else if i.target_dr > 85.0f32 { 85.0f32 } else { i.target_dr };
    let after_dr = raw * (1.0f32 - dr * 0.01f32);
    let floor20 = after_dr * 0.20f32;
    let after_dt = after_dr - dt_eff;
    let (final_damage, dt_blocked) = if after_dt <= floor20 {
        (floor20, 1u32)
    } else {
        (after_dt, 0u32)
    };
    let limb_mult = match i.limb {
        0 => 2.0f32, /* Headshot bonus */
        2 | 3 => 1.15f32,
        4 => 1.25f32,
        _ => 1.0f32,
    };
    unsafe {
        *out = FnvRsHitOut {
            final_damage,
            limb_damage: final_damage * limb_mult,
            dt_blocked,
        };
    }
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_vats_hit")]
#[cfg_attr(not(target_os = "psp"), no_mangle)]
pub extern "C" fn fnv_rs_vats_hit(inp: *const FnvRsVatsIn) -> i32 {
    if inp.is_null() {
        return 5;
    }
    let i = unsafe { &*inp };
    let mut base = 42.0f32 + (i.skill as f32) * 0.58f32 - i.dist_m * 1.45f32;
    match i.limb {
        0 => {
            base -= 22.0f32;
            if i.has_sniper != 0 { base += 25.0f32; }
        }
        2 | 3 => base -= 10.0f32,
        4 => base -= 8.0f32,
        _ => {}
    }
    let mut pct = (base + 0.5f32) as i32;
    if pct < 5 { pct = 5; }
    if pct > 95 { pct = 95; }
    pct
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn enforces_fnv_20_percent_dt_floor_and_ammo_subtypes() {
        let mut out = FnvRsHitOut { final_damage: 0.0, limb_damage: 0.0, dt_blocked: 0 };
        let inp_floor = FnvRsHitIn {
            base_damage: 10.0, condition_01: 1.0, target_dt: 50.0, target_dr: 0.0,
            ammo_subtype: 0, is_crit: 0, has_better_crits: 0, limb: 1,
        };
        fnv_rs_combat_damage(&inp_floor, &mut out);
        assert!((out.final_damage - 2.0).abs() < 0.01);
        assert_eq!(out.dt_blocked, 1);

        let inp_ap = FnvRsHitIn {
            base_damage: 40.0, condition_01: 1.0, target_dt: 15.0, target_dr: 0.0,
            ammo_subtype: 2, is_crit: 0, has_better_crits: 0, limb: 0,
        };
        fnv_rs_combat_damage(&inp_ap, &mut out);
        assert!((out.final_damage - 38.0).abs() < 0.1);
        assert!(out.limb_damage > out.final_damage);

        let v = FnvRsVatsIn { skill: 80, dist_m: 10.0, limb: 0, has_sniper: 1, pad: [0; 2] };
        let pct = fnv_rs_vats_hit(&v);
        assert!(pct >= 60 && pct <= 95);
    }
}
