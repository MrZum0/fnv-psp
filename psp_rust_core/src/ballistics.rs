//! Authentic Fallout: New Vegas ballistics, ammo subtype modifiers, weapon condition curve,
//! DT/DR mitigation, and V.A.T.S. probability math in `no_std` Rust.
//!
//! Architectural inspiration: `slaterain/nv-rs` typed weapon/combat domain separation.

/// Ammo subtype IDs selectable live during gameplay (inspired by retail FNV ammo swapping).
#[repr(u8)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum AmmoSubtype {
    Standard = 0,      // 1.00x DMG,  0 DT mod
    HollowPoint = 1,   // 1.75x DMG, +3x target DT (devastating vs unarmored wildlife/fiends!)
    ArmorPiercing = 2, // 0.95x DMG, -15 target DT (shreds NCR/Legion/Power Armor/Robots!)
    OverCharge = 3,    // 1.25x DMG, -2 target DT, 1.5x CND wear
    MaxCharge = 4,     // 1.50x DMG, -10 target DT, 2.5x CND wear
}

impl AmmoSubtype {
    #[inline]
    pub fn from_u32(v: u32) -> Self {
        match v {
            1 => Self::HollowPoint,
            2 => Self::ArmorPiercing,
            3 => Self::OverCharge,
            4 => Self::MaxCharge,
            _ => Self::Standard,
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct RsCombatInput {
    pub weapon_base_dmg: f32,
    pub weapon_cnd: f32,       // 0.0 .. 100.0
    pub attacker_skill: u8,    // 0 .. 100 (Guns / Energy / Melee / Unarmed / Explosives)
    pub attacker_luck: u8,     // 1 .. 10
    pub ammo_subtype: u8,      // AmmoSubtype
    pub body_part: u8,         // 0=Head, 1=Torso, 2=LArm, 3=RArm, 4=LLeg, 5=RLeg
    pub is_sneak_crit: u8,     // 1 = Sneak Attack Critical (2.0x)
    pub is_vats: u8,           // 1 = V.A.T.S. (+5% crit bonus)
    pub has_better_crits: u8,  // 1 = +50% crit damage
    pub has_bloody_mess: u8,   // 1 = +5% flat damage
    pub target_dt: f32,
    pub target_dr: f32,        // 0.0 .. 0.85
    pub crit_roll_0_99: u8,    // deterministic RNG 0..99
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct RsCombatResult {
    pub final_damage: i32,
    pub limb_damage: i32,
    pub was_crit: u8,
    pub armor_blocked: u8,     // 1 = DT reduced damage to 20% shield floor (shows shield icon!)
    pub cnd_wear_x100: u16,    // Condition wear in 0.01% units
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct RsVatsInput {
    pub skill: u8,
    pub perception: u8,
    pub body_part: u8,
    pub has_commando: u8,
    pub weapon_spread: f32,
    pub weapon_range: f32,
    pub distance: f32,
}

/// Exact Fallout: New Vegas Weapon Condition multiplier:
/// 100% effective damage from 75%..100% CND; scales linearly down to 50% at 0% CND.
#[inline]
pub fn weapon_condition_mult(cnd: f32) -> f32 {
    let c = if cnd < 0.0 {
        0.0
    } else if cnd > 100.0 {
        100.0
    } else {
        cnd
    };
    if c >= 75.0 {
        1.0
    } else {
        0.5 + 0.5 * (c / 75.0)
    }
}

/// Exact Fallout: New Vegas Skill damage multiplier (0.5x at skill 0 -> 1.0x at skill 100).
#[inline]
pub fn skill_damage_mult(skill: u8) -> f32 {
    let s = if skill > 100 { 100 } else { skill } as f32;
    0.5 + 0.5 * (s / 100.0)
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_ammo_name")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_ammo_name")]
pub extern "C" fn fnv_rs_ammo_name(subtype: u32) -> *const u8 {
    match AmmoSubtype::from_u32(subtype) {
        AmmoSubtype::Standard => b"STD\0".as_ptr(),
        AmmoSubtype::HollowPoint => b"HP (1.75X)\0".as_ptr(),
        AmmoSubtype::ArmorPiercing => b"AP (-15DT)\0".as_ptr(),
        AmmoSubtype::OverCharge => b"OC (1.25X)\0".as_ptr(),
        AmmoSubtype::MaxCharge => b"MC (1.5X/-10DT)\0".as_ptr(),
    }
}

#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_calc_combat_damage")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_calc_combat_damage")]
pub extern "C" fn fnv_rs_calc_combat_damage(inp: *const RsCombatInput, out: *mut RsCombatResult) {
    if inp.is_null() || out.is_null() {
        return;
    }
    let i = unsafe { &*inp };
    let ammo = AmmoSubtype::from_u32(i.ammo_subtype as u32);

    let (ammo_dmg_mult, dt_mult, dt_flat, wear_x100) = match ammo {
        AmmoSubtype::Standard => (1.0f32, 1.0f32, 0.0f32, 100u16),
        AmmoSubtype::HollowPoint => (1.75f32, 3.0f32, 0.0f32, 110u16),
        AmmoSubtype::ArmorPiercing => (0.95f32, 1.0f32, -15.0f32, 125u16),
        AmmoSubtype::OverCharge => (1.25f32, 1.0f32, -2.0f32, 150u16),
        AmmoSubtype::MaxCharge => (1.50f32, 1.0f32, -10.0f32, 250u16),
    };

    let part_mult = match i.body_part {
        0 => 2.0f32,  // Headshot 2.0x
        1 => 1.0f32,  // Torso 1.0x
        _ => 0.75f32, // Limbs 0.75x HP (but high cripple!)
    };

    let base = i.weapon_base_dmg * skill_damage_mult(i.attacker_skill) * weapon_condition_mult(i.weapon_cnd);
    let mut dmg = base * ammo_dmg_mult * part_mult;
    if i.has_bloody_mess != 0 {
        dmg *= 1.05;
    }

    let mut crit_chance = (i.attacker_luck as i32) + if i.is_vats != 0 { 5 } else { 0 };
    if crit_chance > 85 {
        crit_chance = 85;
    }
    let is_crit = i.is_sneak_crit != 0 || (i.crit_roll_0_99 as i32) < crit_chance;
    if is_crit {
        let crit_bonus = i.weapon_base_dmg * if i.has_better_crits != 0 { 1.5 } else { 1.0 };
        dmg += crit_bonus;
        if i.is_sneak_crit != 0 {
            dmg *= 2.0;
        }
    }

    // Authentic FNV DR -> DT mitigation with 85% DR cap and 20% minimum bleed-through floor
    let dr = if i.target_dr < 0.0 {
        0.0
    } else if i.target_dr > 0.85 {
        0.85
    } else {
        i.target_dr
    };
    let after_dr = dmg * (1.0 - dr);

    let mut eff_dt = i.target_dt * dt_mult + dt_flat;
    if eff_dt < 0.0 {
        eff_dt = 0.0;
    }
    let floor_dmg = after_dr * 0.20;
    let raw_after_dt = after_dr - eff_dt;
    let (mitigated, blocked) = if raw_after_dt < floor_dmg {
        (floor_dmg, 1u8)
    } else {
        (raw_after_dt, 0u8)
    };

    let mut final_i = (mitigated + 0.5) as i32;
    if final_i < 1 {
        final_i = 1;
    }
    let limb_i = match i.body_part {
        0 => (final_i * 12) / 10,
        1 => final_i / 2,
        _ => (final_i * 13) / 10,
    };

    unsafe {
        (*out) = RsCombatResult {
            final_damage: final_i,
            limb_damage: if limb_i < 1 { 1 } else { limb_i },
            was_crit: if is_crit { 1 } else { 0 },
            armor_blocked: blocked,
            cnd_wear_x100: wear_x100,
        };
    }
}

/// Fast deterministic V.A.T.S. hit percentage (5..95%) using FNV skill, perception, distance & part penalty.
#[cfg_attr(target_os = "psp", export_name = "__fnv_rs_o32_calc_vats_hit_req")]
#[cfg_attr(not(target_os = "psp"), export_name = "fnv_rs_calc_vats_hit_req")]
pub extern "C" fn fnv_rs_calc_vats_hit_req(inp: *const RsVatsInput) -> i32 {
    if inp.is_null() {
        return 5;
    }
    let v = unsafe { &*inp };
    let range = if v.weapon_range < 4.0 { 4.0 } else { v.weapon_range };
    let dist_ratio = v.distance / range;
    let base = 42.0
        + (v.skill as f32) * 0.52
        + (v.perception as f32) * 2.2
        - v.weapon_spread * 8.5
        - dist_ratio * dist_ratio * 34.0;

    let part_mod = match v.body_part {
        0 => -26.0, // Head
        1 => 14.0,  // Torso
        2 | 3 => -10.0,
        _ => -8.0,
    };
    let perk_mod = if v.has_commando != 0 { 15.0 } else { 0.0 };
    let mut pct = (base + part_mod + perk_mod + 0.5) as i32;
    if pct < 5 {
        pct = 5;
    }
    if pct > 95 {
        pct = 95;
    }
    pct
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ammo_ap_beats_hp_against_heavy_dt() {
        let mut res_hp = RsCombatResult { final_damage: 0, limb_damage: 0, was_crit: 0, armor_blocked: 0, cnd_wear_x100: 0 };
        let mut res_ap = res_hp;
        let inp_hp = RsCombatInput {
            weapon_base_dmg: 24.0, weapon_cnd: 90.0, attacker_skill: 80, attacker_luck: 5,
            ammo_subtype: AmmoSubtype::HollowPoint as u8, body_part: 1, is_sneak_crit: 0,
            is_vats: 0, has_better_crits: 0, has_bloody_mess: 0, target_dt: 18.0, target_dr: 0.0, crit_roll_0_99: 90,
        };
        let mut inp_ap = inp_hp;
        inp_ap.ammo_subtype = AmmoSubtype::ArmorPiercing as u8;
        fnv_rs_calc_combat_damage(&inp_hp, &mut res_hp);
        fnv_rs_calc_combat_damage(&inp_ap, &mut res_ap);
        assert_eq!(res_hp.armor_blocked, 1);
        assert!(res_ap.final_damage > res_hp.final_damage);
    }

    #[test]
    fn weapon_cnd_curve_and_vats_hit() {
        assert!((weapon_condition_mult(100.0) - 1.0).abs() < 1e-5);
        assert!((weapon_condition_mult(75.0) - 1.0).abs() < 1e-5);
        assert!((weapon_condition_mult(0.0) - 0.5).abs() < 1e-5);
        let vi = RsVatsInput {
            skill: 65, perception: 7, body_part: 1, has_commando: 0,
            weapon_spread: 1.5, weapon_range: 35.0, distance: 12.0,
        };
        let hit = fnv_rs_calc_vats_hit_req(&vi);
        assert!(hit >= 70 && hit <= 95);
    }
}
