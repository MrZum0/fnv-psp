#include "engine_types.h"
#include <stdio.h>
#include <string.h>

/*
 * Core Fallout: New Vegas RPG Systems (v0.4.0):
 *  - Barter / Vendor trading (Chet's General Store, Trudy's Saloon)
 *  - Level-Up Skill Point allocation & Perk selection
 *  - Faction Reputation Fame/Infamy notifications
 *  - Limb crippling, Radiation, Doctor's Bag, RadAway, Weapon Repair
 */

static void add_stock(BarterState *b, const char *name, FnvItemKind kind,
                      int qty, float wt, int val) {
    if (b->stock_count >= MAX_VENDOR_STOCK) return;
    FnvInventoryItem *it = &b->stock[b->stock_count++];
    memset(it, 0, sizeof(*it));
    snprintf(it->name, sizeof(it->name), "%s", name);
    it->kind = kind;
    it->quantity = qty;
    it->weight = wt;
    it->value = val;
}

void rpg_open_barter(EngineState *s, const char *vendor_name) {
    BarterState *b = &s->barter;
    memset(b, 0, sizeof(*b));
    b->active = 1;
    snprintf(b->vendor_name, sizeof(b->vendor_name), "%.27s", vendor_name ? vendor_name : "CHET");
    b->vendor_caps = 550;
    if (vendor_name && strstr(vendor_name, "CLIFF")) {
        add_stock(b, "THAT GUN (5.56)",  FNV_ITEM_WEAPON, 1,  4.5f, 150);
    } else if (vendor_name && strstr(vendor_name, "VENDORTRON")) {
        add_stock(b, "COWBOY REPEATER",  FNV_ITEM_WEAPON, 1,  5.0f, 180);
    }
    add_stock(b, "STIMPAK",             FNV_ITEM_AID,    4,  0.0f,  50);
    add_stock(b, "SUNSET SARSAPARILLA", FNV_ITEM_AID,    4,  0.5f,  15);
    add_stock(b, "RADAWAY",             FNV_ITEM_AID,    3,  0.5f,  40);
    add_stock(b, "DOCTOR'S BAG",        FNV_ITEM_AID,    2,  1.0f,  65);
    add_stock(b, "9MM ROUNDS",          FNV_ITEM_AMMO,  30,  0.02f,  2);
    add_stock(b, "5.56MM ROUNDS",       FNV_ITEM_AMMO,  24,  0.03f,  3);
    add_stock(b, "20 GAUGE SHELL",      FNV_ITEM_AMMO,  16,  0.05f,  3);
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
            engine_unlock_weapon(s, 0x000E2C86u, "THAT GUN (5.56)", "5.56MM ROUNDS", 30, 18, 5, 42.0f, 0.28f, 22);
        } else if (strstr(it->name, "COWBOY")) {
            engine_unlock_weapon(s, 0x0008F21Au, "COWBOY REPEATER", "5.56MM ROUNDS", 34, 21, 7, 50.0f, 0.36f, 15);
        }
    } else {
        FnvInventoryItem bought = *it;
        bought.quantity = batch;
        fnv_inv_add(&s->inventory, &bought);
    }
    it->quantity -= batch;
    audio_play_sfx(SFX_UI_TICK);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "BOUGHT %dX %s (-%d CAPS)", batch, it->name, price);
    s->vats.banner_timer = 1.1f;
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
    uint8_t *slot = NULL;
    switch (skill_idx) {
        case 0: slot = &s->player_stats.guns_skill; break;
        case 1: slot = &s->player_stats.speech_skill; break;
        case 2: slot = &s->player_stats.medicine_skill; break;
        case 3: slot = &s->player_stats.barter_skill; break;
        case 4: slot = &s->player_stats.science_skill; break;
        case 5: slot = &s->player_stats.repair_skill; break;
        default: return 0;
    }
    if (*slot >= 100) return 0;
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
    if (s->player_stats.pending_perk_picks == 0) s->levelup.active = 0;
    return 1;
}

void rpg_levelup_update(EngineState *s, const InputState *in) {
    if (!s->levelup.active) return;
    int count = (s->levelup.page == 0) ? 6 : FNV_PERK_COUNT;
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
    int dmg = fnv_calc_damage_after_dt_dr(raw_damage, &s->player_stats, part, 0);
    s->player_stats.hp -= dmg;
    s->player_hurt_flash = 0.25f;
    int crippled = fnv_apply_limb_damage(&s->player_stats, part, dmg * 2);
    if (crippled) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "%s CRIPPLED!", fnv_body_part_name(part));
        s->vats.banner_timer = 1.6f;
    }
    if (s->player_stats.hp <= 0) {
        /* Respawn gently at Doc Mitchell's care in Goodsprings rather than hard-locking */
        s->player_stats.hp = s->player_stats.hp_max;
        fnv_heal_all_limbs(&s->player_stats);
        s->player_pos.x = 0.0f; s->player_pos.y = 0.0f; s->player_pos.z = 8.0f;
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "DOC MITCHELL PATCHED YOU UP");
        s->vats.banner_timer = 2.0f;
    }
}
