#include "engine_types.h"
#include <stdio.h>
#include <string.h>

/*
 * Expanded Fallout: New Vegas RPG Systems (v0.10.0):
 *  - Original FNV Armor, Headgear & Iconic Weapon Vendors (Chet, Lacey, Cliff, Mick & Ralph, Vendortron)
 *  - Full 13-Skill Level-Up Allocation & Perk Selection
 *  - Difficulty Scaling (Normal / Hard / Very Hard) + Hardcore Mode support
 *  - Faction Reputation Fame/Infamy notifications, Limb Crippling, Radiation, Repair
 */

static void add_stock(BarterState *b, const char *name, FnvItemKind kind,
                      int qty, float wt, int val, int effect_id) {
    if (b->stock_count >= MAX_VENDOR_STOCK) return;
    FnvInventoryItem *it = &b->stock[b->stock_count++];
    memset(it, 0, sizeof(*it));
    snprintf(it->name, sizeof(it->name), "%.27s", name);
    it->kind = kind;
    it->quantity = qty;
    it->weight = wt;
    it->value = val;
    it->effect_power = effect_id;
}

void rpg_open_barter(EngineState *s, const char *vendor_name) {
    BarterState *b = &s->barter;
    memset(b, 0, sizeof(*b));
    b->active = 1;
    snprintf(b->vendor_name, sizeof(b->vendor_name), "%.27s", vendor_name ? vendor_name : "CHET");
    b->vendor_caps = 950;

    if (vendor_name && strstr(vendor_name, "CLIFF")) {
        add_stock(b, "THAT GUN (5.56)",      FNV_ITEM_WEAPON, 1,  4.5f, 180, 1);
        add_stock(b, "METAL ARMOR (DT 12)",  FNV_ITEM_ARMOR,  1, 30.0f, 340, 4);
        add_stock(b, "NCR TROOPER HELM",     FNV_ITEM_HELM,   1,  3.0f, 120, 3);
        add_stock(b, "WEAPON MOD: SCOPE",    FNV_ITEM_MOD,    1,  0.5f, 160, (int)FNV_WMOD_SCOPE);
    } else if (vendor_name && strstr(vendor_name, "VENDORTRON")) {
        add_stock(b, "COWBOY REPEATER",      FNV_ITEM_WEAPON, 1,  5.0f, 220, 2);
        add_stock(b, "ANTI-MATERIEL RIFLE",  FNV_ITEM_WEAPON, 1, 20.0f, 680, 5);
        add_stock(b, "POWER FIST (UNARMED)", FNV_ITEM_WEAPON, 1,  6.0f, 320, 8);
        add_stock(b, "COMBAT ARMOR MK II",   FNV_ITEM_ARMOR,  1, 25.0f, 580, 5);
        add_stock(b, "NCR RANGER ARMOR",     FNV_ITEM_ARMOR,  1, 30.0f, 950, 6);
        add_stock(b, "RANGER RIOT HELM",     FNV_ITEM_HELM,   1,  4.0f, 420, 4);
        add_stock(b, "T-45D POWER ARMOR",    FNV_ITEM_ARMOR,  1, 45.0f,1400, 7);
        add_stock(b, "WEAPON MOD: SILENCER", FNV_ITEM_MOD,    1,  0.5f, 220, (int)FNV_WMOD_BARREL);
    } else if (vendor_name && strstr(vendor_name, "MICK")) {
        add_stock(b, "SERVICE RIFLE (5.56)", FNV_ITEM_WEAPON, 1,  8.5f, 280, 3);
        add_stock(b, "LASER RIFLE (MFC)",    FNV_ITEM_WEAPON, 1,  8.0f, 360, 4);
        add_stock(b, "NCR TROOPER ARMOR",    FNV_ITEM_ARMOR,  1, 20.0f, 260, 3);
        add_stock(b, "RANGER RIOT HELM",     FNV_ITEM_HELM,   1,  4.0f, 420, 4);
        add_stock(b, "WEAPON MOD: EXT. MAG", FNV_ITEM_MOD,    1,  0.5f, 150, (int)FNV_WMOD_EXTMAG);
    } else if (vendor_name && strstr(vendor_name, "LACEY")) {
        add_stock(b, "SERVICE RIFLE (5.56)", FNV_ITEM_WEAPON, 1,  8.5f, 260, 3);
        add_stock(b, "NCR TROOPER ARMOR",    FNV_ITEM_ARMOR,  1, 20.0f, 240, 3);
        add_stock(b, "NCR TROOPER HELM",     FNV_ITEM_HELM,   1,  3.0f, 110, 3);
    } else {
        /* Chet's General Store in Goodsprings */
        add_stock(b, ".357 MAGNUM REVOLVER", FNV_ITEM_WEAPON, 1,  2.5f, 130, 6);
        add_stock(b, "MACHETE (MELEE)",      FNV_ITEM_WEAPON, 1,  2.0f,  85, 7);
        add_stock(b, "LEATHER ARMOR (DT 6)", FNV_ITEM_ARMOR,  1, 15.0f, 160, 1);
        add_stock(b, "POWDER GUARD ARMOR",   FNV_ITEM_ARMOR,  1, 14.0f, 120, 2);
        add_stock(b, "MOJAVE COWBOY HAT",    FNV_ITEM_HELM,   1,  1.0f,  60, 1);
        add_stock(b, "WEAPON MOD: EXT. MAG", FNV_ITEM_MOD,    1,  0.5f, 110, (int)FNV_WMOD_EXTMAG);
        add_stock(b, "WEAPON MOD: SCOPE",    FNV_ITEM_MOD,    1,  0.5f, 140, (int)FNV_WMOD_SCOPE);
    }

    add_stock(b, "STIMPAK",             FNV_ITEM_AID,    4,  0.0f,  50, 0);
    add_stock(b, "BOBBY PIN",           FNV_ITEM_MISC,   5,  0.0f,   5, 0);
    add_stock(b, "FRAG GRENADE",        FNV_ITEM_AMMO,   3,  0.5f,  40, 0);
    add_stock(b, "PURIFIED WATER",      FNV_ITEM_AID,    4,  1.0f,  20, 0);
    add_stock(b, "9MM ROUNDS",          FNV_ITEM_AMMO,  30,  0.02f,  2, 0);
    add_stock(b, "5.56MM ROUNDS",       FNV_ITEM_AMMO,  24,  0.03f,  3, 0);
    add_stock(b, "MICROFUSION CELL",    FNV_ITEM_AMMO,  20,  0.04f,  4, 0);
    audio_play_sfx(SFX_UI_TICK);
}

int rpg_barter_buy_selected(EngineState *s) {
    BarterState *b = &s->barter;
    if (!b->active || b->cursor < 0 || b->cursor >= b->stock_count) return 0;
    FnvInventoryItem *it = &b->stock[b->cursor];
    if (it->quantity <= 0) return 0;

    int batch = (it->kind == FNV_ITEM_AMMO) ? (it->quantity >= 10 ? 10 : it->quantity) : 1;
    int price = fnv_calc_barter_buy_price(it->value * batch, &s->player_stats);
    if (s->player_stats.caps < price) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "NEED %d CAPS (HAVE %d)", price, (int)s->player_stats.caps);
        s->vats.banner_timer = 1.1f;
        return 0;
    }

    s->player_stats.caps -= price;
    b->vendor_caps += price;
    if (it->kind == FNV_ITEM_WEAPON) {
        if (strstr(it->name, "THAT GUN")) {
            engine_unlock_weapon(s, 0x000E2C86u, "THAT GUN (5.56)", "5.56MM ROUNDS", 32, 18, 5, 42.0f, 0.28f, 24);
        } else if (strstr(it->name, "COWBOY")) {
            engine_unlock_weapon(s, 0x0008F21Au, "COWBOY REPEATER", "5.56MM ROUNDS", 36, 20, 7, 50.0f, 0.34f, 16);
        } else if (strstr(it->name, "SERVICE")) {
            engine_unlock_weapon(s, 0x000E9C3Bu, "SERVICE RIFLE",   "5.56MM ROUNDS", 26, 16, 20, 52.0f, 0.20f, 12);
        } else if (strstr(it->name, "LASER")) {
            engine_unlock_weapon(s, 0x00004336u, "LASER RIFLE",     "MICROFUSION CELL", 34, 17, 24, 54.0f, 0.26f, 22);
        } else if (strstr(it->name, "ANTI-MATERIEL")) {
            engine_unlock_weapon(s, 0x0008F21Cu, "ANTI-MATERIEL",   "5.56MM ROUNDS", 88, 32, 8, 65.0f, 0.92f, 28);
        } else if (strstr(it->name, ".357")) {
            engine_unlock_weapon(s, 0x0008F218u, ".357 MAGNUM",     "9MM ROUNDS", 28, 19, 6, 40.0f, 0.34f, 16);
        } else if (strstr(it->name, "MACHETE")) {
            engine_unlock_weapon_ex(s, 0x0008F221u, "MACHETE",      "MELEE", 34, 18, 1, 3.4f, 0.38f, 15, FNV_WCLASS_MELEE);
        } else if (strstr(it->name, "POWER FIST")) {
            engine_unlock_weapon_ex(s, 0x00004347u, "POWER FIST",   "UNARMED", 48, 22, 1, 3.2f, 0.45f, 20, FNV_WCLASS_UNARMED);
        }
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "BOUGHT %s (-%d CAPS)", it->name, price);
    } else if (it->kind == FNV_ITEM_ARMOR) {
        uint8_t aid = (uint8_t)(it->effect_power < FNV_ARMOR_COUNT ? it->effect_power : 1);
        s->player_stats.owned_armor_mask |= (1u << aid);
        s->player_stats.equipped_armor = aid;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "EQUIPPED %s (DT %d)",
                 fnv_get_armor(aid)->name, (int)fnv_calc_effective_dt(&s->player_stats));
    } else if (it->kind == FNV_ITEM_HELM) {
        uint8_t hid = (uint8_t)(it->effect_power < FNV_HELM_COUNT ? it->effect_power : 1);
        s->player_stats.owned_helm_mask |= (1u << hid);
        s->player_stats.equipped_helm = hid;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "EQUIPPED %s (DT %d)",
                 fnv_get_helm(hid)->name, (int)fnv_calc_effective_dt(&s->player_stats));
    } else {
        FnvInventoryItem bought = *it;
        bought.quantity = batch;
        fnv_inv_add(&s->inventory, &bought);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "BOUGHT %dX %s (-%d CAPS)", batch, it->name, price);
    }
    it->quantity -= batch;
    audio_play_sfx(SFX_UI_TICK);
    s->vats.banner_timer = 1.3f;
    return 1;
}

void rpg_barter_update(EngineState *s, const InputState *in) {
    BarterState *b = &s->barter;
    if (!b->active) return;
    if (in->part_next && b->stock_count > 0) {
        b->cursor = (b->cursor + 1) % b->stock_count;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->part_prev && b->stock_count > 0) {
        b->cursor = (b->cursor + b->stock_count - 1) % b->stock_count;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->fire_pressed || in->interact_pressed) {
        rpg_barter_buy_selected(s);
    }
    if (in->vats_pressed || in->pipboy_pressed || in->pause_pressed) {
        b->active = 0;
    }
}

void rpg_open_levelup(EngineState *s) {
    if (s->player_stats.pending_skill_pts == 0 && s->player_stats.pending_perk_picks == 0) return;
    s->levelup.active = 1;
    s->levelup.page = (s->player_stats.pending_skill_pts > 0) ? 0 : 1;
    s->levelup.cursor = 0;
    audio_play_sfx(SFX_LEVELUP);
}

int rpg_levelup_spend_skill(EngineState *s, int skill_idx) {
    if (s->player_stats.pending_skill_pts == 0) return 0;
    uint8_t *slot = fnv_skill_ptr(&s->player_stats, skill_idx);
    if (!slot || *slot >= 100) return 0;
    int add = (s->player_stats.pending_skill_pts >= 3) ? 3 : s->player_stats.pending_skill_pts;
    if (*slot + add > 100) add = 100 - *slot;
    *slot = (uint8_t)(*slot + add);
    s->player_stats.pending_skill_pts = (uint16_t)(s->player_stats.pending_skill_pts - add);
    audio_play_sfx(SFX_UI_TICK);
    if (s->player_stats.pending_skill_pts == 0) {
        if (s->player_stats.pending_perk_picks > 0) {
            s->levelup.page = 1;
            s->levelup.cursor = 0;
        } else {
            s->levelup.active = 0;
            save_autosave(s);
        }
    }
    return 1;
}

int rpg_levelup_pick_perk(EngineState *s, FnvPerkId perk) {
    if (s->player_stats.pending_perk_picks == 0) return 0;
    if (!fnv_grant_perk(&s->player_stats, perk)) return 0;
    s->player_stats.pending_perk_picks--;
    audio_play_sfx(SFX_LEVELUP);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "PERK ADDED: %s", fnv_perk_name(perk));
    s->vats.banner_timer = 1.6f;
    if (s->player_stats.pending_perk_picks == 0) {
        s->levelup.active = 0;
        save_autosave(s);
    }
    return 1;
}

void rpg_levelup_update(EngineState *s, const InputState *in) {
    if (!s->levelup.active) return;
    int count = (s->levelup.page == 0) ? FNV_SKILL_COUNT : FNV_PERK_COUNT;
    if (in->part_next) { s->levelup.cursor = (s->levelup.cursor + 1) % count; audio_play_sfx(SFX_UI_TICK); }
    if (in->part_prev) { s->levelup.cursor = (s->levelup.cursor + count - 1) % count; audio_play_sfx(SFX_UI_TICK); }
    if (in->fire_pressed || in->interact_pressed) {
        if (s->levelup.page == 0) rpg_levelup_spend_skill(s, s->levelup.cursor);
        else rpg_levelup_pick_perk(s, (FnvPerkId)s->levelup.cursor);
    }
    if (in->vats_pressed || in->pipboy_pressed) s->levelup.active = 0;
}

void rpg_add_faction_rep(EngineState *s, FnvFactionId fac, int fame, int infamy) {
    fnv_faction_add_rep(&s->player_stats, fac, fame, infamy);
    const char *title = fnv_faction_rep_title(&s->player_stats.factions[fac]);
    snprintf(s->rep_toast, sizeof(s->rep_toast), "%s: %s", fnv_faction_name(fac), title);
    s->rep_toast_timer = 2.4f;
}

void rpg_damage_player(EngineState *s, int raw_damage, FnvBodyPart part) {
    /* Scale incoming Mojave damage by Difficulty (Normal 1.0x / Hard 1.35x / Very Hard 1.75x) */
    float mult = (s->player_stats.difficulty == 2) ? 1.75f :
                 ((s->player_stats.difficulty == 1) ? 1.35f : 1.0f);
    int scaled = (int)((float)raw_damage * mult + 0.5f);
    FnvActorStats eff_st = s->player_stats;
    if (companion_has_perk(s, COMP_CASS)) eff_st.dt += 2; /* Cass Whiskey Rose +2 DT! */
    eff_st.dt += chem_dt_bonus(s);
    if (eff_st.dt < 0) eff_st.dt = 0;
    eff_st.dr += chem_dr_bonus(s);
    if (eff_st.dr < 0.0f) eff_st.dr = 0.0f;
    if (eff_st.dr > 0.85f) eff_st.dr = 0.85f;
    int dmg = fnv_calc_damage_after_dt_dr(scaled, &eff_st, part, 0);
    s->player_stats.hp -= dmg;
    s->player_hurt_flash = 0.28f;
    int limb_dmg = dmg * 2;
    if (fnv_has_perk(&s->player_stats, FNV_PERK_ADAMANTIUM_SKELETON)) {
        limb_dmg = (limb_dmg + 1) / 2;
    }
    int crippled = fnv_apply_limb_damage(&s->player_stats, part, limb_dmg);
    if (crippled) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "%s CRIPPLED!", fnv_body_part_name(part));
        s->vats.banner_timer = 1.6f;
    }
    if (s->player_stats.hp <= 0) {
        /* On defeat, lose a small caps penalty & wake up back at Doc Mitchell's care in Goodsprings */
        s->player_stats.hp = s->player_stats.hp_max;
        fnv_heal_all_limbs(&s->player_stats);
        if (s->player_stats.caps > 25) s->player_stats.caps -= 25;
        engine_enter_interior_id(s, INT_DOC_MITCHELL, "DOC MITCHELL'S HOUSE");
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "DOC MITCHELL PATCHED YOU UP (-25 CAPS)");
        s->vats.banner_timer = 2.2f;
    }
}

void rpg_damage_player_explosive(EngineState *s, int raw_damage) {
    if (!s || raw_damage <= 0) return;
    /* Hit the Deck! perk grants +25 DT against explosive blasts! */
    int32_t saved_dt = s->player_stats.dt;
    if (fnv_has_perk(&s->player_stats, FNV_PERK_HIT_THE_DECK)) {
        s->player_stats.dt += 25;
    }
    rpg_damage_player(s, raw_damage, FNV_PART_TORSO);
    s->player_stats.dt = saved_dt;
}

int rpg_use_or_equip_inventory_item(EngineState *s, int inv_idx) {
    if (!s || inv_idx < 0 || inv_idx >= s->inventory.count) return 0;
    FnvInventoryItem it = s->inventory.items[inv_idx];
    if (it.quantity <= 0) return 0;

    if (it.kind == FNV_ITEM_ARMOR) {
        uint8_t aid = (uint8_t)((it.effect_power >= 0 && it.effect_power < FNV_ARMOR_COUNT) ? it.effect_power : 1);
        s->player_stats.owned_armor_mask |= (1u << aid);
        s->player_stats.equipped_armor = aid;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "EQUIPPED %s (DT %d)",
                 fnv_get_armor(aid)->name, (int)fnv_calc_effective_dt(&s->player_stats));
        s->vats.banner_timer = 1.4f;
        audio_play_sfx(SFX_UI_TICK);
        return 1;
    }
    if (it.kind == FNV_ITEM_AMMO || it.kind == FNV_ITEM_WEAPON) {
        if (fnv_str_contains_ci(it.name, "BOTTLECAP MINE")) return mine_place(s, MINE_BOTTLECAP);
        if (fnv_str_contains_ci(it.name, "PULSE MINE"))     return mine_place(s, MINE_PULSE);
        if (fnv_str_contains_ci(it.name, "FRAG MINE"))      return mine_place(s, MINE_FRAG);
    }
    if (it.kind == FNV_ITEM_AID) {
        if (fnv_str_contains_ci(it.name, "STIMPAK"))   return engine_use_stimpak(s);
        if (fnv_str_contains_ci(it.name, "RADAWAY"))   return engine_use_radaway(s);
        if (fnv_str_contains_ci(it.name, "DOCTOR"))    return engine_use_doctors_bag(s);
        int cid = -1;
        if (fnv_str_contains_ci(it.name, "STEALTH BOY")) cid = CHEM_STEALTH_BOY;
        else if (fnv_str_contains_ci(it.name, "FIXER"))  cid = CHEM_FIXER;
        else if (fnv_str_contains_ci(it.name, "TURBO"))  cid = CHEM_TURBO;
        else if (fnv_str_contains_ci(it.name, "PSYCHO")) cid = CHEM_PSYCHO;
        else if (fnv_str_contains_ci(it.name, "BUFFOUT"))cid = CHEM_BUFFOUT;
        else if (fnv_str_contains_ci(it.name, "MED-X"))  cid = CHEM_MEDX;
        else if (fnv_str_contains_ci(it.name, "MENTAT")) cid = CHEM_MENTATS;
        else if (fnv_str_contains_ci(it.name, "HYDRA"))  cid = CHEM_HYDRA;
        else if (fnv_str_contains_ci(it.name, "JET"))    cid = CHEM_JET;
        if (cid >= 0) {
            fnv_inv_consume(&s->inventory, inv_idx, 1);
            if (s->pipboy_cursor >= s->inventory.count && s->pipboy_cursor > 0) s->pipboy_cursor--;
            return chem_use(s, (FnvChemId)cid);
        }
    }
    return 0;
}
