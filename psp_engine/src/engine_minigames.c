#include "engine_types.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

/*
 * Fallout: New Vegas PSP v0.13.0 — Core RPG Depth & Minigames Module:
 *  1. Doc Mitchell Character Creation (40-pt S.P.E.C.I.A.L., 3 Tag Skills, 2 Traits)
 *  2. Lockpicking Minigame (Analog bobby-pin angle + R-Trigger torque + pin breaking)
 *  3. RobCo Terminal Hacking (Hex word table, LIKENESS=X/Y, bracket dud/try resets)
 *  4. Campfire, Workbench & Reloading Bench Crafting Stations
 *  5. 3-Slot Weapon Mod Attachment (Scope, Extended Mag, Silencer / Rifled Barrel)
 *  6. Thrown Explosives (parabolic grenades/dynamite + AoE blast) & Melee V.A.T.S.
 *  7. Crime, Karma Scale, Pickpocketing ("Shady Sands Shuffle") & Faction Disguises
 */

static uint32_t mg_hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static void inv_give(EngineState *s, const char *name, FnvItemKind kind, int qty, float wt, int val, int eff) {
    FnvInventoryItem it;
    memset(&it, 0, sizeof(it));
    snprintf(it.name, sizeof(it.name), "%.27s", name);
    it.kind = kind;
    it.quantity = qty;
    it.weight = wt;
    it.value = val;
    it.effect_power = eff;
    fnv_inv_add(&s->inventory, &it);
}

/* ============================================================================
 * 1. DOC MITCHELL FULL CHARACTER CREATION (VIT-O-MATIC VIGOR TESTER)
 * ============================================================================ */

void chargen_open(EngineState *s) {
    CharGenState *cg = &s->chargen;
    memset(cg, 0, sizeof(*cg));
    cg->active = 1;
    cg->page = 0;
    cg->cursor = 0;
    /* Authentic FNV 40-point S.P.E.C.I.A.L. allocator: starts 5 across all 7 + 5 spare points! */
    for (int i = 0; i < 7; i++) cg->temp_special[i] = 5;
    cg->points_left = 5;
    cg->temp_tag_mask = (1u << 0) | (1u << 1) | (1u << 8); /* Default: Guns, Speech, Lockpick */
    cg->temp_trait_mask = 0u;
    audio_play_sfx(SFX_UI_TICK);
}

static int popcount_u32(uint32_t m) {
    int c = 0;
    while (m) { c += (int)(m & 1u); m >>= 1; }
    return c;
}

void chargen_finalize(EngineState *s) {
    CharGenState *cg = &s->chargen;
    for (int i = 0; i < 7; i++) {
        s->player_stats.special[i] = cg->temp_special[i];
    }
    s->player_stats.tag_skill_mask = cg->temp_tag_mask;
    s->player_stats.trait_mask = cg->temp_trait_mask;
    s->player_stats.chargen_done = 1;

    /* Recompute authentic Fallout: New Vegas base skills from S.P.E.C.I.A.L. + Luck! */
    int str = s->player_stats.special[0], per = s->player_stats.special[1];
    int end = s->player_stats.special[2], cha = s->player_stats.special[3];
    int inl = s->player_stats.special[4], agi = s->player_stats.special[5];
    int lck = s->player_stats.special[6];
    int lbon = (lck + 1) / 2;

    uint8_t base[FNV_SKILL_COUNT];
    base[0]  = (uint8_t)(2 + 2 * agi + lbon); /* Guns */
    base[1]  = (uint8_t)(2 + 2 * cha + lbon); /* Speech */
    base[2]  = (uint8_t)(2 + 2 * inl + lbon); /* Medicine */
    base[3]  = (uint8_t)(2 + 2 * cha + lbon); /* Barter */
    base[4]  = (uint8_t)(2 + 2 * inl + lbon); /* Science */
    base[5]  = (uint8_t)(2 + 2 * inl + lbon); /* Repair */
    base[6]  = (uint8_t)(2 + 2 * per + lbon); /* Energy Weapons */
    base[7]  = (uint8_t)(2 + 2 * per + lbon); /* Explosives */
    base[8]  = (uint8_t)(2 + 2 * per + lbon); /* Lockpick */
    base[9]  = (uint8_t)(2 + 2 * str + lbon); /* Melee Weapons */
    base[10] = (uint8_t)(2 + 2 * agi + lbon); /* Sneak */
    base[11] = (uint8_t)(2 + 2 * end + lbon); /* Survival */
    base[12] = (uint8_t)(2 + 2 * end + lbon); /* Unarmed */

    for (int i = 0; i < FNV_SKILL_COUNT; i++) {
        int v = (int)base[i];
        if (cg->temp_tag_mask & (1u << (unsigned)i)) v += 15;
        if (fnv_has_trait(&s->player_stats, FNV_TRAIT_SKILLED)) v += 5;
        if (fnv_has_trait(&s->player_stats, FNV_TRAIT_GOOD_NATURED)) {
            if (i == 1 || i == 2 || i == 3 || i == 4 || i == 5) v += 5;
            if (i == 0 || i == 6 || i == 7 || i == 9 || i == 12) v -= 5;
        }
        if (v < 5) v = 5;
        if (v > 100) v = 100;
        uint8_t *sp = fnv_skill_ptr(&s->player_stats, i);
        if (sp) *sp = (uint8_t)v;
    }

    s->player_stats.hp_max = fnv_calc_max_hp(&s->player_stats);
    s->player_stats.hp = s->player_stats.hp_max;
    s->player_stats.ap_max = fnv_calc_max_ap(&s->player_stats);
    s->player_stats.ap = s->player_stats.ap_max;
    fnv_inv_recalc_weight(&s->inventory, &s->player_stats);

    cg->active = 0;
    quest_on_story_beat(s, STORY_DOC_SPECIALTY);
    audio_play_sfx(SFX_LEVELUP);
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
             "COURIER PROFILE LOCKED!%s",
             fnv_has_trait(&s->player_stats, FNV_TRAIT_WILD_WASTELAND) ? " [WILD WASTELAND]" : "");
    s->vats.banner_timer = 2.0f;
}

void chargen_update(EngineState *s, const InputState *in) {
    CharGenState *cg = &s->chargen;
    if (!cg->active) return;

    if (cg->page == 0) {
        /* Page 0: S.P.E.C.I.A.L. */
        if (in->part_next) { cg->cursor = (cg->cursor + 1) % 7; audio_play_sfx(SFX_UI_TICK); }
        if (in->part_prev) { cg->cursor = (cg->cursor + 6) % 7; audio_play_sfx(SFX_UI_TICK); }
        if (in->target_next && cg->points_left > 0 && cg->temp_special[cg->cursor] < 10) {
            cg->temp_special[cg->cursor]++;
            cg->points_left--;
            audio_play_sfx(SFX_UI_TICK);
        }
        if (in->target_prev && cg->temp_special[cg->cursor] > 1) {
            cg->temp_special[cg->cursor]--;
            cg->points_left++;
            audio_play_sfx(SFX_UI_TICK);
        }
        if (in->fire_pressed || in->interact_pressed) {
            if (cg->points_left == 0) {
                cg->page = 1;
                cg->cursor = 0;
                audio_play_sfx(SFX_UI_TICK);
            } else {
                /* Auto-assign remaining point to current stat on rapid confirm or proceed if 0 */
                if (cg->temp_special[cg->cursor] < 10) {
                    cg->temp_special[cg->cursor]++;
                    cg->points_left--;
                    audio_play_sfx(SFX_UI_TICK);
                }
            }
        }
        if (in->vats_pressed || in->pause_pressed) cg->active = 0;
    } else if (cg->page == 1) {
        /* Page 1: Rorschach / 3 Tag Skills (+15 each) */
        if (in->part_next) { cg->cursor = (cg->cursor + 1) % FNV_SKILL_COUNT; audio_play_sfx(SFX_UI_TICK); }
        if (in->part_prev) { cg->cursor = (cg->cursor + FNV_SKILL_COUNT - 1) % FNV_SKILL_COUNT; audio_play_sfx(SFX_UI_TICK); }
        if (in->interact_pressed || in->target_next || in->target_prev) {
            uint32_t bit = (1u << (unsigned)cg->cursor);
            if (cg->temp_tag_mask & bit) {
                cg->temp_tag_mask &= ~bit;
                audio_play_sfx(SFX_UI_TICK);
            } else if (popcount_u32(cg->temp_tag_mask) < 3) {
                cg->temp_tag_mask |= bit;
                audio_play_sfx(SFX_UI_TICK);
            }
        }
        if (in->fire_pressed && popcount_u32(cg->temp_tag_mask) == 3) {
            cg->page = 2;
            cg->cursor = 0;
            audio_play_sfx(SFX_UI_TICK);
        }
        if (in->vats_pressed) { cg->page = 0; cg->cursor = 0; audio_play_sfx(SFX_UI_TICK); }
    } else {
        /* Page 2: Choose up to 2 FNV Traits */
        if (in->part_next) { cg->cursor = (cg->cursor + 1) % FNV_TRAIT_COUNT; audio_play_sfx(SFX_UI_TICK); }
        if (in->part_prev) { cg->cursor = (cg->cursor + FNV_TRAIT_COUNT - 1) % FNV_TRAIT_COUNT; audio_play_sfx(SFX_UI_TICK); }
        if (in->interact_pressed || in->target_next || in->target_prev) {
            uint32_t bit = (1u << (unsigned)cg->cursor);
            if (cg->temp_trait_mask & bit) {
                cg->temp_trait_mask &= ~bit;
                audio_play_sfx(SFX_UI_TICK);
            } else if (popcount_u32(cg->temp_trait_mask) < 2) {
                cg->temp_trait_mask |= bit;
                audio_play_sfx(SFX_UI_TICK);
            }
        }
        if (in->fire_pressed || in->pause_pressed) {
            chargen_finalize(s);
        }
        if (in->vats_pressed) { cg->page = 1; cg->cursor = 0; audio_play_sfx(SFX_UI_TICK); }
    }
}

/* ============================================================================
 * 2. AUTHENTIC FALLOUT: NEW VEGAS LOCKPICKING MINIGAME
 * ============================================================================ */

static int lock_level_req(int lvl) {
    switch (lvl) {
        case 1: return 0;   /* Very Easy */
        case 2: return 25;  /* Easy */
        case 3: return 50;  /* Average */
        case 4: return 75;  /* Hard */
        case 5: return 100; /* Very Hard */
        default: return 0;
    }
}

int lockpick_open(EngineState *s, int prop_idx) {
    if (prop_idx < 0 || prop_idx >= s->prop_count) return 0;
    WorldProp *p = &s->props[prop_idx];
    int req = lock_level_req((int)p->lock_level);
    if ((int)s->player_stats.lockpick_skill < req) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                 "LOCKPICK %d REQUIRED (YOU HAVE %u)", req, (unsigned)s->player_stats.lockpick_skill);
        s->vats.banner_timer = 1.6f;
        audio_play_sfx(SFX_UI_TICK);
        return 0;
    }
    int pin_idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_MISC, "BOBBY PIN");
    if (pin_idx < 0) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "NEED BOBBY PIN TO PICK LOCK!");
        s->vats.banner_timer = 1.5f;
        return 0;
    }

    LockpickState *lp = &s->lockpick;
    memset(lp, 0, sizeof(*lp));
    lp->active = 1;
    lp->prop_idx = prop_idx;
    lp->lock_level = (int)p->lock_level;
    lp->skill_req = req;
    lp->pin_angle = 0.0f;
    uint32_t h = mg_hash((uint32_t)(prop_idx * 2654435761u) ^ (uint32_t)s->active_hub_idx ^ (uint32_t)s->current_interior * 97u);
    lp->sweet_spot = -72.0f + (float)(h % 145u);
    /* Higher Lockpick skill widens the forgiving sweet spot! */
    float extra = (float)((int)s->player_stats.lockpick_skill - req) * 0.22f;
    lp->sweet_width = 12.0f - (float)lp->lock_level * 1.4f + extra;
    if (lp->sweet_width < 6.0f) lp->sweet_width = 6.0f;
    if (lp->sweet_width > 24.0f) lp->sweet_width = 24.0f;
    lp->pin_hp = 1.0f;
    snprintf(lp->status_msg, sizeof(lp->status_msg), "NUB/L-R: ROTATE PIN   [R]: TURN LOCK");
    audio_play_sfx(SFX_UI_TICK);
    return 1;
}

void lockpick_update(EngineState *s, const InputState *in, float dt) {
    LockpickState *lp = &s->lockpick;
    if (!lp->active) return;
    if (lp->shake_timer > 0.0f) lp->shake_timer -= dt;

    if (in->vats_pressed || in->pipboy_pressed || in->pause_pressed) {
        lp->active = 0;
        return;
    }

    /* Rotate bobby pin with Analog Nub X or D-Pad Left/Right */
    float rot_in = in->move_x;
    if (in->target_next) rot_in += 0.9f;
    if (in->target_prev) rot_in -= 0.9f;
    if (!in->fire_held) {
        lp->pin_angle += rot_in * 115.0f * dt;
        if (lp->pin_angle < -90.0f) lp->pin_angle = -90.0f;
        if (lp->pin_angle >  90.0f) lp->pin_angle =  90.0f;
        lp->turn_progress -= dt * 2.5f;
        if (lp->turn_progress < 0.0f) lp->turn_progress = 0.0f;
    } else {
        /* Apply screwdriver tension! Max cylinder turn scales with distance from sweet spot */
        float diff = fabsf(lp->pin_angle - lp->sweet_spot);
        float max_turn = 1.0f;
        if (diff > lp->sweet_width) {
            float fall = (diff - lp->sweet_width) / 55.0f;
            max_turn = 0.92f - fall;
            if (max_turn < 0.08f) max_turn = 0.08f;
        }
        lp->turn_progress += dt * 1.45f;
        if (lp->turn_progress > max_turn) {
            lp->turn_progress = max_turn;
            lp->shake_timer = 0.14f;
            lp->pin_hp -= dt * (0.68f + (float)lp->lock_level * 0.12f);
            snprintf(lp->status_msg, sizeof(lp->status_msg), "PIN BINDING! ADJUST ANGLE...");
            if (lp->pin_hp <= 0.0f) {
                int pidx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_MISC, "BOBBY PIN");
                if (pidx >= 0) fnv_inv_consume(&s->inventory, pidx, 1);
                audio_play_sfx(SFX_HIT);
                if (fnv_inv_find_kind(&s->inventory, FNV_ITEM_MISC, "BOBBY PIN") < 0) {
                    lp->active = 0;
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "BOBBY PIN BROKE! NO PINS LEFT");
                    s->vats.banner_timer = 1.6f;
                    return;
                }
                lp->pin_hp = 1.0f;
                lp->turn_progress = 0.0f;
                snprintf(lp->status_msg, sizeof(lp->status_msg), "BOBBY PIN SNAPPED! NEW PIN LOADED");
            }
        }
        if (lp->turn_progress >= 0.99f) {
            /* UNLOCKED! */
            int xp = 10 + lp->lock_level * 10;
            fnv_award_xp(&s->player_stats, xp);
            if (lp->prop_idx >= 0 && lp->prop_idx < s->prop_count) {
                WorldProp *p = &s->props[lp->prop_idx];
                p->lock_level = 0;
                p->looted = 1;
                world_mem_mark_unlocked(s, p->persist_key);
                world_mem_mark_looted(s, p->persist_key);
                if (p->is_owned) crime_apply_karma(s, -25, "STOLE FROM OWNED SAFE");
                if (strstr(p->label, "JEANNIE MAY")) {
                    quest_on_story4_beat(s, STORY4_BOONE_BILL_OF_SALE);
                }
            }
            int caps = 35 + lp->lock_level * 22;
            s->player_stats.caps += caps;
            inv_give(s, "STIMPAK", FNV_ITEM_AID, 1, 0.0f, 50, 0);
            inv_give(s, "5.56MM ROUNDS", FNV_ITEM_AMMO, 15, 0.03f, 3, 0);
            inv_give(s, "SCRAP METAL", FNV_ITEM_MISC, 2, 1.0f, 12, 0);
            if (lp->lock_level >= 2) {
                inv_give(s, "WEAPON MOD: SCOPE", FNV_ITEM_MOD, 1, 0.5f, 180, (int)FNV_WMOD_SCOPE);
            }
            audio_play_sfx(SFX_LEVELUP);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                     "LOCK PICKED! +%dXP +%d CAPS +LOOT", xp, caps);
            s->vats.banner_timer = 1.8f;
            lp->active = 0;
        }
    }
}

/* ============================================================================
 * 3. AUTHENTIC ROBCO TERMINAL HACKING MINIGAME
 * ============================================================================ */

static const char *const kHackWords5[16] = {
    "VAULT", "LASER", "HOUSE", "PRIMM", "NOVAC", "GECKO", "STEEL", "POWER",
    "NCRCF", "STRIP", "CHIPS", "CAUSE", "WATER", "MOJAV", "SCOUT", "PULSE"
};
static const char *const kHackWords6[16] = {
    "ROBCO!", "MOJAVE", "HOOVER", "LEGION", "RANGER", "PIPB0Y", "HELIOS", "BOOMED",
    "CAESAR", "STIMPK", "YESMAN", "VICTOR", "TOPSNV", "GHOULS", "NUCLEA", "BIGHRN"
};

static int word_likeness(const char *a, const char *b, int len) {
    int m = 0;
    for (int i = 0; i < len; i++) {
        if (a[i] && b[i] && a[i] == b[i]) m++;
    }
    return m;
}

static void hack_push_log(HackState *h, const char *msg) {
    if (h->log_count < 4) {
        snprintf(h->log_lines[h->log_count++], 40, "%.39s", msg);
    } else {
        for (int i = 0; i < 3; i++) memcpy(h->log_lines[i], h->log_lines[i + 1], 40);
        snprintf(h->log_lines[3], 40, "%.39s", msg);
    }
}

int hack_open(EngineState *s, int prop_idx) {
    if (prop_idx < 0 || prop_idx >= s->prop_count) return 0;
    WorldProp *p = &s->props[prop_idx];
    int diff = (p->lock_level > 0) ? (int)p->lock_level : 1;
    int req = lock_level_req(diff);
    if ((int)s->player_stats.science_skill < req) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                 "SCIENCE %d REQUIRED (YOU HAVE %u)", req, (unsigned)s->player_stats.science_skill);
        s->vats.banner_timer = 1.6f;
        audio_play_sfx(SFX_UI_TICK);
        return 0;
    }

    HackState *h = &s->hack;
    memset(h, 0, sizeof(*h));
    h->active = 1;
    h->prop_idx = prop_idx;
    h->difficulty = diff;
    h->skill_req = req;
    h->tries_left = 4;
    h->cursor = 0;
    h->word_len = (diff >= 3) ? 6 : 5;
    uint32_t seed = mg_hash((uint32_t)(prop_idx * 1103515245u) ^ (uint32_t)(s->frame_count + 17));
    for (int i = 0; i < 8; i++) {
        int idx = (int)((seed + (uint32_t)i * 3u) % 16u);
        const char *w = (h->word_len == 6) ? kHackWords6[idx] : kHackWords5[idx];
        snprintf(h->words[i], sizeof(h->words[i]), "%s", w);
    }
    h->secret_idx = (int)(seed % 8u);
    snprintf(h->brackets[0], sizeof(h->brackets[0]), "(.$#)");
    snprintf(h->brackets[1], sizeof(h->brackets[1]), "[<^>]");
    snprintf(h->brackets[2], sizeof(h->brackets[2]), "{!@%%}");
    hack_push_log(h, "ROBCO TERMLINK READY.");
    hack_push_log(h, "ENTER PASSWORD OR BRACKET PAIR.");
    audio_play_sfx(SFX_UI_TICK);
    return 1;
}

void hack_update(EngineState *s, const InputState *in) {
    HackState *h = &s->hack;
    if (!h->active) return;

    if (in->vats_pressed || in->pipboy_pressed || in->pause_pressed) {
        h->active = 0;
        return;
    }
    if (in->part_next || in->target_next) {
        h->cursor = (h->cursor + 1) % 11;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->part_prev || in->target_prev) {
        h->cursor = (h->cursor + 10) % 11;
        audio_play_sfx(SFX_UI_TICK);
    }
    if (in->fire_pressed || in->interact_pressed) {
        if (h->cursor < 8) {
            if (h->removed[h->cursor]) return;
            if (h->cursor == h->secret_idx) {
                /* HACKED! */
                int xp = 20 + h->difficulty * 12;
                fnv_award_xp(&s->player_stats, xp);
                s->player_stats.caps += 45 + h->difficulty * 20;
                if (h->prop_idx >= 0 && h->prop_idx < s->prop_count) {
                    s->props[h->prop_idx].looted = 1;
                    s->props[h->prop_idx].lock_level = 0;
                    world_mem_mark_unlocked(s, s->props[h->prop_idx].persist_key);
                    world_mem_mark_looted(s, s->props[h->prop_idx].persist_key);
                }
                /* Bonus: unlock any nearby locked safe in the same room/area! */
                int unlocked_safe = 0;
                for (int i = 0; i < s->prop_count; i++) {
                    if (s->props[i].kind == 5 && s->props[i].lock_level > 0) {
                        s->props[i].lock_level = 0;
                        world_mem_mark_unlocked(s, s->props[i].persist_key);
                        unlocked_safe = 1;
                    }
                }
                inv_give(s, "MICROFUSION CELL", FNV_ITEM_AMMO, 18, 0.04f, 4, 0);
                audio_play_sfx(SFX_LEVELUP);
                snprintf(s->vats.last_banner, sizeof(s->vats.last_banner),
                         "TERMINAL HACKED! +%dXP%s", xp, unlocked_safe ? " (SAFE UNLOCKED!)" : "");
                s->vats.banner_timer = 2.0f;
                h->active = 0;
            } else {
                int lk = word_likeness(h->words[h->cursor], h->words[h->secret_idx], h->word_len);
                char msg[40];
                snprintf(msg, sizeof(msg), ">%s  ENTRY DENIED  LIKENESS=%d/%d", h->words[h->cursor], lk, h->word_len);
                hack_push_log(h, msg);
                h->tries_left--;
                audio_play_sfx(SFX_HIT);
                if (h->tries_left <= 0) {
                    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "TERMINAL LOCKED OUT! RETRY LATER");
                    s->vats.banner_timer = 1.6f;
                    h->active = 0;
                }
            }
        } else {
            int bi = h->cursor - 8;
            if (bi >= 0 && bi < 3 && !h->bracket_used[bi]) {
                h->bracket_used[bi] = 1;
                audio_play_sfx(SFX_UI_TICK);
                if (bi == 2) {
                    h->tries_left = 4;
                    hack_push_log(h, ">ALLOWANCE REPLENISHED! (4 TRIES)");
                } else {
                    int dud_removed = 0;
                    for (int wi = 0; wi < 8; wi++) {
                        if (wi != h->secret_idx && !h->removed[wi]) {
                            h->removed[wi] = 1;
                            dud_removed = 1;
                            break;
                        }
                    }
                    hack_push_log(h, dud_removed ? ">DUD REMOVED." : ">NO DUDS REMAINING.");
                }
            }
        }
    }
}

/* ============================================================================
 * 4. CAMPFIRE, WORKBENCH & RELOADING BENCH CRAFTING STATIONS
 * ============================================================================ */

typedef struct CraftRecipe {
    const char *name;
    const char *req_text;
    const char *ing_item;
    int         ing_qty;
    int         skill_id;  /* fnv_skill_ptr index: 11=Survival, 5=Repair, 4=Science */
    int         skill_req;
    const char *out_item;
    FnvItemKind out_kind;
    int         out_qty;
    float       out_wt;
    int         out_val;
    int         out_eff;
} CraftRecipe;

static const CraftRecipe kCampfireRecipes[5] = {
    { "GECKO STEAK (+35HP)",    "1X GECKO MEAT (SURV 0)",   "GECKO MEAT",    1, 11,  0, "GECKO STEAK",      FNV_ITEM_AID, 1, 1.0f, 24, 0 },
    { "HEALING POWDER (+36HP)", "1X BROC FLOWER (SURV 0)",  "BROC FLOWER",   1, 11,  0, "HEALING POWDER",   FNV_ITEM_AID, 2, 0.2f, 20, 0 },
    { "DESERT SALAD (+50HP)",   "1X XANDER ROOT (SURV 30)", "XANDER ROOT",   1, 11, 30, "DESERT SALAD",     FNV_ITEM_AID, 1, 0.5f, 45, 0 },
    { "HYDRA (LIMBS+HP)",       "2X BROC FLOWER (SURV 45)", "BROC FLOWER",   2, 11, 45, "DOCTOR'S BAG",     FNV_ITEM_AID, 1, 0.5f, 65, 0 },
    { "PURIFIED WATER (-H2O)",  "1X XANDER ROOT (SURV 20)", "XANDER ROOT",   1, 11, 20, "PURIFIED WATER",   FNV_ITEM_AID, 2, 1.0f, 20, 0 }
};

static const CraftRecipe kWorkbenchRecipes[5] = {
    { "WEAPON REPAIR KIT",      "1X SCRAP METAL (REP 30)",  "SCRAP METAL",   1,  5, 30, "WEAPON REPAIR KIT", FNV_ITEM_MISC, 1, 1.0f, 80, 0 },
    { "FRAG GRENADE (X2)",      "1X SCRAP METAL (EXP 25)",  "SCRAP METAL",   1,  7, 25, "FRAG GRENADE",      FNV_ITEM_AMMO, 2, 0.5f, 40, 0 },
    { "RECYCLE MAX CHARGE MFC", "1X SCRAP METAL (SCI 35)",  "SCRAP METAL",   1,  4, 35, "MICROFUSION CELL",  FNV_ITEM_AMMO,16, 0.04f, 4, 0 },
    { "FIELD DOCTOR'S BAG",     "1X DUCT TAPE (MED 30)",    "DUCT TAPE",     1,  2, 30, "DOCTOR'S BAG",      FNV_ITEM_AID,  1, 1.0f, 65, 0 },
    { "SILENCER / RIFLED MOD",  "2X SCRAP METAL (REP 50)",  "SCRAP METAL",   2,  5, 50, "WEAPON MOD: BARREL",FNV_ITEM_MOD,  1, 0.5f,220, (int)FNV_WMOD_BARREL }
};

static const CraftRecipe kReloadRecipes[5] = {
    { "9MM HOLLOW POINT (X20)", "1X EMPTY CASING (REP 0)",  "EMPTY CASING",  1,  5,  0, "9MM ROUNDS",        FNV_ITEM_AMMO,20, 0.02f, 2, 0 },
    { "5.56MM ARMOR PIERC(X20)","1X EMPTY CASING (REP 25)", "EMPTY CASING",  1,  5, 25, "5.56MM ROUNDS",     FNV_ITEM_AMMO,20, 0.03f, 3, 0 },
    { "20 GAUGE MAGNUM (X12)",  "1X EMPTY CASING (REP 20)", "EMPTY CASING",  1,  5, 20, "20 GAUGE SHELL",    FNV_ITEM_AMMO,12, 0.05f, 3, 0 },
    { "OVER CHARGE MFC (X20)",  "1X SCRAP METAL (SCI 25)",  "SCRAP METAL",   1,  4, 25, "MICROFUSION CELL",  FNV_ITEM_AMMO,20, 0.04f, 4, 0 },
    { "DYNAMITE BUNDLE (X2)",   "1X EMPTY CASING (EXP 20)", "EMPTY CASING",  1,  7, 20, "DYNAMITE",          FNV_ITEM_AMMO, 2, 0.5f, 35, 0 }
};

static const CraftRecipe *get_recipe_table(int station_kind, int *out_n) {
    if (out_n) *out_n = 5;
    if (station_kind == 3) return kCampfireRecipes;
    if (station_kind == 5) return kReloadRecipes;
    return kWorkbenchRecipes;
}

int craft_recipe_count(int station_kind) {
    int n = 0;
    get_recipe_table(station_kind, &n);
    return n;
}

void craft_recipe_info(int station_kind, int idx, char *out_name, size_t nsz,
                       char *out_req, size_t rsz, int *out_skill_id, int *out_skill_req) {
    int n = 0;
    const CraftRecipe *tbl = get_recipe_table(station_kind, &n);
    if (idx < 0 || idx >= n) return;
    if (out_name) snprintf(out_name, nsz, "%s", tbl[idx].name);
    if (out_req)  snprintf(out_req, rsz, "%s", tbl[idx].req_text);
    if (out_skill_id)  *out_skill_id = tbl[idx].skill_id;
    if (out_skill_req) *out_skill_req = tbl[idx].skill_req;
}

void craft_open(EngineState *s, int station_kind) {
    CraftState *c = &s->craft;
    memset(c, 0, sizeof(*c));
    c->active = 1;
    c->station_kind = (station_kind >= 3 && station_kind <= 5) ? station_kind : 4;
    c->cursor = 0;
    snprintf(c->status_msg, sizeof(c->status_msg), "[R/ACT] CRAFT ITEM   [L] EXIT STATION");
    audio_play_sfx(SFX_UI_TICK);
}

int craft_execute_recipe(EngineState *s, int recipe_idx) {
    CraftState *c = &s->craft;
    int n = 0;
    const CraftRecipe *tbl = get_recipe_table(c->station_kind, &n);
    if (recipe_idx < 0 || recipe_idx >= n) return 0;
    const CraftRecipe *r = &tbl[recipe_idx];

    const uint8_t *sk = fnv_skill_ptr(&s->player_stats, r->skill_id);
    if (sk && (int)(*sk) < r->skill_req) {
        snprintf(c->status_msg, sizeof(c->status_msg), "NEED %s %d (HAVE %u)",
                 fnv_skill_name(r->skill_id), r->skill_req, (unsigned)(*sk));
        return 0;
    }
    int iidx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_MISC, r->ing_item);
    if (iidx < 0 || s->inventory.items[iidx].quantity < r->ing_qty) {
        snprintf(c->status_msg, sizeof(c->status_msg), "MISSING %dX %s!", r->ing_qty, r->ing_item);
        return 0;
    }
    fnv_inv_consume(&s->inventory, iidx, r->ing_qty);
    inv_give(s, r->out_item, r->out_kind, r->out_qty, r->out_wt, r->out_val, r->out_eff);
    if (strstr(r->out_item, "FRAG GRENADE")) {
        engine_unlock_weapon_ex(s, 0x00004330u, "FRAG GRENADE", "FRAG GRENADE", 72, 24, 1, 22.0f, 0.85f, 10, FNV_WCLASS_EXPLOSIVE);
    } else if (strstr(r->out_item, "DYNAMITE")) {
        engine_unlock_weapon_ex(s, 0x000E5B17u, "DYNAMITE", "DYNAMITE", 64, 22, 1, 20.0f, 0.85f, 8, FNV_WCLASS_EXPLOSIVE);
    }
    fnv_award_xp(&s->player_stats, 12);
    audio_play_sfx(SFX_LEVELUP);
    snprintf(c->status_msg, sizeof(c->status_msg), "CRAFTED %dX %s (+12XP)!", r->out_qty, r->out_item);
    return 1;
}

void craft_update(EngineState *s, const InputState *in) {
    CraftState *c = &s->craft;
    if (!c->active) return;
    int n = craft_recipe_count(c->station_kind);
    if (in->part_next) { c->cursor = (c->cursor + 1) % n; audio_play_sfx(SFX_UI_TICK); }
    if (in->part_prev) { c->cursor = (c->cursor + n - 1) % n; audio_play_sfx(SFX_UI_TICK); }
    if (in->fire_pressed || in->interact_pressed) craft_execute_recipe(s, c->cursor);
    if (in->vats_pressed || in->pipboy_pressed || in->pause_pressed) c->active = 0;
}

/* ============================================================================
 * 5. 3-SLOT WEAPON MODS ATTACHMENT
 * ============================================================================ */

int engine_attach_next_weapon_mod(EngineState *s) {
    if (s->weapon.weapon_class == FNV_WCLASS_EXPLOSIVE || s->weapon.weapon_class == FNV_WCLASS_UNARMED) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "CANNOT MOD THIS WEAPON TYPE");
        s->vats.banner_timer = 1.1f;
        return 0;
    }
    for (int i = 0; i < s->inventory.count; i++) {
        if (s->inventory.items[i].kind != FNV_ITEM_MOD || s->inventory.items[i].quantity <= 0) continue;
        uint8_t bit = (uint8_t)(s->inventory.items[i].effect_power & 0x07);
        if (bit == 0) bit = FNV_WMOD_SCOPE;
        if (s->weapon.mod_mask & bit) continue;
        s->weapon.mod_mask |= bit;
        s->weapons[s->active_weapon_idx].mod_mask = s->weapon.mod_mask;
        fnv_inv_consume(&s->inventory, i, 1);
        audio_play_sfx(SFX_LEVELUP);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "MOD INSTALLED: %.28s", fnv_weapon_mod_name(bit));
        s->vats.banner_timer = 1.6f;
        return 1;
    }
    snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "NO COMPATIBLE WEAPON MODS IN INV");
    s->vats.banner_timer = 1.2f;
    return 0;
}

/* ============================================================================
 * 6. THROWN EXPLOSIVES (PARABOLIC GRENADES + AOE BLAST) & MELEE V.A.T.S.
 * ============================================================================ */

const char *vats_melee_special_name(const FnvWeaponDef *w, int move_idx) {
    if (w && w->weapon_class == FNV_WCLASS_UNARMED) {
        return (move_idx & 1) ? "RANGER TAKEDOWN (1.6X)" : "UPPERCUT (1.5X)";
    }
    return (move_idx & 1) ? "MAULER (1.8X)" : "BACK SLASH (1.5X)";
}

int engine_launch_grenade(EngineState *s) {
    if (fnv_inv_count_ammo(&s->inventory, s->weapon.ammo_name) <= 0) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "OUT OF %s!", s->weapon.ammo_name);
        s->vats.banner_timer = 1.0f;
        return 0;
    }
    for (int i = 0; i < MAX_GRENADES; i++) {
        if (s->grenades[i].active) continue;
        fnv_inv_take_ammo(&s->inventory, s->weapon.ammo_name, 1);
        ThrownGrenade *g = &s->grenades[i];
        memset(g, 0, sizeof(*g));
        g->active = 1;
        g->pos.x = s->player_pos.x + sinf(s->cam_yaw) * 0.6f;
        g->pos.y = s->player_pos.y + 1.45f;
        g->pos.z = s->player_pos.z - cosf(s->cam_yaw) * 0.6f;
        float spd = 12.5f;
        g->vel.x = sinf(s->cam_yaw) * spd;
        g->vel.y = 4.6f - sinf(s->cam_pitch) * 3.5f;
        g->vel.z = -cosf(s->cam_yaw) * spd;
        g->fuse_timer = 1.55f;
        g->base_dmg = fnv_calc_weapon_eff_damage(&s->weapon, &s->player_stats);
        g->is_plasma = (strstr(s->weapon.name, "PLASMA") != NULL);
        s->fire_cooldown = fnv_calc_weapon_eff_interval(&s->weapon, &s->player_stats);
        s->player_recoil = 0.85f;
        audio_play_sfx(SFX_UI_TICK);
        return 1;
    }
    return 0;
}

static void detonate_at(EngineState *s, Vec3 pos, int base_dmg) {
    audio_play_sfx(SFX_GUNSHOT);
    audio_play_sfx(SFX_HIT);
    int hits = 0;
    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying) continue;
        float d = engine_dist3(pos, e->pos);
        if (d <= 6.8f) {
            float falloff = 1.0f - (d / 7.5f);
            if (falloff < 0.25f) falloff = 0.25f;
            int dmg = fnv_calc_damage_after_dt_dr((int)((float)base_dmg * falloff), &e->stats, FNV_PART_TORSO, 0);
            e->stats.hp -= dmg;
            e->hit_flash_timer = 0.30f;
            e->stagger_timer = 0.65f;
            e->is_hostile = 1;
            hits++;
            if (e->stats.hp <= 0) {
                e->stats.hp = 0;
                e->dying = 1;
                e->death_timer = 0.0f;
                s->score_kills++;
                world_mem_mark_dead(s, e->persist_key, e->name);
                quest_on_named_kill(s, e->name);
            }
        }
    }
    if (hits > 0) {
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "BOOM! BLAST HIT %d TARGET%s!", hits, hits > 1 ? "S" : "");
        s->vats.banner_timer = 1.4f;
    }
}

void engine_update_grenades(EngineState *s, float dt) {
    /* Update thrown parabolic explosives */
    for (int i = 0; i < MAX_GRENADES; i++) {
        ThrownGrenade *g = &s->grenades[i];
        if (!g->active) continue;
        if (g->exploding) {
            g->blast_timer -= dt;
            if (g->blast_timer <= 0.0f) g->active = 0;
            continue;
        }
        g->vel.y -= 13.5f * dt;
        g->pos.x += g->vel.x * dt;
        g->pos.y += g->vel.y * dt;
        g->pos.z += g->vel.z * dt;
        float gy = world_terrain_height(s, g->pos.x, g->pos.z) + 0.14f;
        if (g->pos.y <= gy) {
            g->pos.y = gy;
            g->vel.y = -g->vel.y * 0.32f;
            g->vel.x *= 0.55f;
            g->vel.z *= 0.55f;
        }
        g->fuse_timer -= dt;
        if (g->fuse_timer <= 0.0f) {
            g->exploding = 1;
            g->blast_timer = 0.32f;
            s->blast_flash_timer = 0.22f;
            s->blast_flash_pos = g->pos;
            detonate_at(s, g->pos, g->base_dmg);
        }
    }

    /* Update "Shady Sands Shuffle" reverse-pickpocketed live bombs on NPCs! */
    for (int i = 0; i < s->enemy_count; i++) {
        ActorEntity *e = &s->enemies[i];
        if (!e->active || e->dying || e->planted_bomb_timer <= 0.0f) continue;
        e->planted_bomb_timer -= dt;
        if (e->planted_bomb_timer <= 0.0f) {
            e->planted_bomb_timer = 0.0f;
            s->blast_flash_timer = 0.22f;
            s->blast_flash_pos = e->pos;
            detonate_at(s, e->pos, 160);
            crime_apply_karma(s, -50, "SHADY SANDS SHUFFLE");
        }
    }
}

/* ============================================================================
 * 7. CRIME, KARMA, PICKPOCKETING ("SHADY SANDS SHUFFLE") & FACTION DISGUISES
 * ============================================================================ */

int crime_apply_karma(EngineState *s, int delta, const char *reason) {
    s->player_stats.karma += delta;
    if (s->player_stats.karma < -1000) s->player_stats.karma = -1000;
    if (s->player_stats.karma >  1000) s->player_stats.karma =  1000;
    if (reason && reason[0]) {
        snprintf(s->rep_toast, sizeof(s->rep_toast), "KARMA %+d (%s)", delta, fnv_karma_title(s->player_stats.karma));
        s->rep_toast_timer = 2.0f;
    }
    return s->player_stats.karma;
}

int crime_active_disguise_faction(const EngineState *s) {
    if (!s) return -1;
    return fnv_armor_disguise_faction(s->player_stats.equipped_armor);
}

void pickpocket_open(EngineState *s, int actor_idx) {
    if (actor_idx < 0 || actor_idx >= s->enemy_count) return;
    PickpocketState *pp = &s->pickpocket;
    memset(pp, 0, sizeof(*pp));
    pp->active = 1;
    pp->actor_idx = actor_idx;
    pp->cursor = 0;
    int ch = 25 + (int)s->player_stats.sneak_skill / 2 + (int)s->player_stats.special[5] * 2;
    if (ch > 90) ch = 90;
    pp->chance_pct = ch;
    snprintf(pp->status_msg, sizeof(pp->status_msg), "SNEAK %u -> %d%% SUCCESS CHANCE",
             (unsigned)s->player_stats.sneak_skill, ch);
    audio_play_sfx(SFX_UI_TICK);
}

int pickpocket_attempt(EngineState *s, int option_idx) {
    PickpocketState *pp = &s->pickpocket;
    if (!pp->active || pp->actor_idx < 0 || pp->actor_idx >= s->enemy_count) return 0;
    ActorEntity *e = &s->enemies[pp->actor_idx];
    if (!e->active || e->dying) { pp->active = 0; return 0; }

    int roll = (int)(mg_hash((uint32_t)(s->frame_count * 73 + option_idx * 19 + pp->actor_idx)) % 100u);
    if (option_idx == 3) {
        /* Iconic Fallout "SHADY SANDS SHUFFLE": Reverse-pickpocket live Frag Grenade / Dynamite! */
        int gidx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AMMO, "FRAG GRENADE");
        if (gidx < 0) gidx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_AMMO, "DYNAMITE");
        if (gidx < 0) {
            snprintf(pp->status_msg, sizeof(pp->status_msg), "NEED FRAG GRENADE OR DYNAMITE!");
            return 0;
        }
        fnv_inv_consume(&s->inventory, gidx, 1);
        e->planted_bomb_timer = 2.2f;
        pp->active = 0;
        audio_play_sfx(SFX_UI_TICK);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "LIVE EXPLOSIVE PLANTED ON %s! RUN!", e->name);
        s->vats.banner_timer = 2.0f;
        return 1;
    }

    if (e->pickpocketed) {
        snprintf(pp->status_msg, sizeof(pp->status_msg), "POCKETS ALREADY EMPTY!");
        return 0;
    }

    if (roll < pp->chance_pct) {
        e->pickpocketed = 1;
        crime_apply_karma(s, -15, "PICKPOCKET");
        if (option_idx == 0) {
            s->player_stats.caps += 32;
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "PICKPOCKETED +32 CAPS FROM %s", e->name);
        } else if (option_idx == 1) {
            inv_give(s, "STIMPAK", FNV_ITEM_AID, 1, 0.0f, 50, 0);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "PICKPOCKETED STIMPAK FROM %s", e->name);
        } else {
            inv_give(s, "9MM ROUNDS", FNV_ITEM_AMMO, 14, 0.02f, 2, 0);
            snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "PICKPOCKETED 14X 9MM FROM %s", e->name);
        }
        s->vats.banner_timer = 1.6f;
        audio_play_sfx(SFX_UI_TICK);
        pp->active = 0;
        return 1;
    } else {
        /* Caught red-handed! */
        e->is_hostile = 1;
        crime_apply_karma(s, -25, "CAUGHT STEALING");
        audio_play_sfx(SFX_HIT);
        snprintf(s->vats.last_banner, sizeof(s->vats.last_banner), "CAUGHT PICKPOCKETING %s!", e->name);
        s->vats.banner_timer = 1.8f;
        pp->active = 0;
        return 0;
    }
}

void pickpocket_update(EngineState *s, const InputState *in) {
    PickpocketState *pp = &s->pickpocket;
    if (!pp->active) return;
    if (in->part_next) { pp->cursor = (pp->cursor + 1) % 4; audio_play_sfx(SFX_UI_TICK); }
    if (in->part_prev) { pp->cursor = (pp->cursor + 3) % 4; audio_play_sfx(SFX_UI_TICK); }
    if (in->fire_pressed || in->interact_pressed) pickpocket_attempt(s, pp->cursor);
    if (in->vats_pressed || in->pipboy_pressed || in->pause_pressed) pp->active = 0;
}
