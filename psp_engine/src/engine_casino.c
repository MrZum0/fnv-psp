#include "engine_types.h"
#include <stdio.h>
#include <string.h>

/*
 * ============================================================================
 * Fallout: New Vegas PSP — Casino Gambling & 3-Lane Caravan Card Game (v0.14.0)
 * ============================================================================
 * Authentic Mojave Gambling & Caravan Rules:
 *   1. BLACKJACK (Vikki & Vance, Atomic Wrangler, The Tops, Gomorrah, Ultra-Luxe):
 *      - Hit, Stand, Double Down, 3:2 Natural Blackjack, Dealer hits soft 17.
 *      - Authentic FNV Luck mechanic: Luck >= 7 noticeably nudges winning draws!
 *      - Tracks net casino winnings -> grants comp rewards & authentic casino bans!
 *   2. ROULETTE: Red/Black (1:1), Even/Odd (1:1), 1-12 Dozen (2:1), Single # (35:1).
 *   3. SLOTS: 3-Reel Mojave Slot Machine (Cherry, Orange, Bell, Cap, BAR, 777).
 *   4. CARAVAN (3-Lane Mojave Card Game):
 *      - Build 3 parallel caravans to 21..26 using Aces(1)..10s + face cards:
 *          Jack(11): Removes opponent's last card / trims lane!
 *          Queen(12): Reverses ascending/descending direction!
 *          King(13): Doubles the last card's value on the selected caravan!
 *      - First to win >= 2 of 3 lanes (each 21..26 and beating opponent) wins the pot!
 * ============================================================================
 */

static uint32_t g_cas_rng = 0x7771337Bu;

static uint32_t cas_rand(void) {
    g_cas_rng = g_cas_rng * 1664525u + 1013904223u;
    return (g_cas_rng >> 8);
}

static const int32_t kCasinoBanLimits[MAX_CASINOS] = {
    2500,  /* 0: Vikki & Vance */
    5000,  /* 1: Atomic Wrangler */
    10000, /* 2: The Tops */
    9000,  /* 3: Gomorrah */
    15000  /* 4: Ultra-Luxe */
};

static void casino_record_net(EngineState *s, int delta_caps) {
    int cid = s->casino.casino_id;
    if (cid < 0 || cid >= MAX_CASINOS || s->casino.kind == CASINO_CARAVAN) return;
    s->casino_winnings[cid] += delta_caps;
    if (s->casino_winnings[cid] >= kCasinoBanLimits[cid] && !s->casino_banned[cid]) {
        s->casino_banned[cid] = 1;
        FnvInventoryItem stim;
        memset(&stim, 0, sizeof(stim));
        stim.form_id = 0x00015169u;
        snprintf(stim.name, sizeof(stim.name), "STIMPAK");
        stim.kind = FNV_ITEM_AID;
        stim.quantity = 3;
        stim.value = 50;
        fnv_inv_add(&s->inventory, &stim);
        snprintf(s->rep_toast, sizeof(s->rep_toast), "BANNED: %.24s (+3 STIM)", s->casino.venue_name);
        s->rep_toast_timer = 4.2f;
    }
}

void casino_open(EngineState *s, CasinoGameKind kind, int casino_id, const char *venue) {
    if (!s) return;
    if (casino_id < 0 || casino_id >= MAX_CASINOS) casino_id = 0;
    if (kind != CASINO_CARAVAN && s->casino_banned[casino_id]) {
        snprintf(s->rep_toast, sizeof(s->rep_toast), "FLOOR MANAGER: YOU'RE BANNED AT %s!", venue ? venue : "CASINO");
        s->rep_toast_timer = 3.2f;
        return;
    }
    memset(&s->casino, 0, sizeof(s->casino));
    s->casino.active = 1;
    s->casino.kind = (int)kind;
    s->casino.casino_id = casino_id;
    snprintf(s->casino.venue_name, sizeof(s->casino.venue_name), "%.31s", venue ? venue : "MOJAVE CASINO");
    s->casino.bet = (s->player_stats.caps >= 25) ? 25 : (s->player_stats.caps > 0 ? s->player_stats.caps : 10);
    s->casino.phase = 0;
    s->casino.roulette_pick_num = 7;

    if (kind == CASINO_BLACKJACK) {
        snprintf(s->casino.banner, sizeof(s->casino.banner), "PLACE BET [UP/DN] & PRESS [X] TO DEAL");
    } else if (kind == CASINO_ROULETTE) {
        snprintf(s->casino.banner, sizeof(s->casino.banner), "CHOOSE BET TYPE [L/R] & PRESS [X] TO SPIN");
    } else if (kind == CASINO_SLOTS) {
        snprintf(s->casino.banner, sizeof(s->casino.banner), "PULL HANDLE [X] - LUCK %d BOOST ACTIVE!", s->player_stats.special[6]);
    } else if (kind == CASINO_CARAVAN) {
        casino_caravan_start(s);
    }
    audio_play_sfx(SFX_UI_TICK);
}

/* ---------------- 1. BLACKJACK ---------------- */

int casino_bj_hand_value(const uint8_t *cards, int cnt) {
    int tot = 0, aces = 0;
    for (int i = 0; i < cnt; i++) {
        uint8_t r = cards[i]; /* 1=A, 2..10, 11=J, 12=Q, 13=K */
        if (r == 1) { tot += 11; aces++; }
        else if (r >= 10) tot += 10;
        else tot += (int)r;
    }
    while (tot > 21 && aces > 0) { tot -= 10; aces--; }
    return tot;
}

static uint8_t bj_draw_card(int luck, int cur_total) {
    uint8_t r = (uint8_t)((cas_rand() % 13u) + 1u);
    /* Authentic FNV Luck mechanic: Luck >= 7 nudges away from busts or toward 20/21! */
    if (luck >= 7 && cur_total >= 11 && cur_total <= 18) {
        int val = (r == 1) ? 1 : (r >= 10 ? 10 : (int)r);
        if (cur_total + val > 21 && (int)(cas_rand() % 10u) < (luck - 5) * 2) {
            int need = 21 - cur_total;
            if (need >= 1 && need <= 10) r = (uint8_t)need;
        }
    }
    return r;
}

int casino_bj_start_round(EngineState *s) {
    if (!s || s->player_stats.caps < s->casino.bet) {
        snprintf(s->casino.banner, sizeof(s->casino.banner), "NOT ENOUGH CAPS FOR THIS BET!");
        return -1;
    }
    int luck = s->player_stats.special[6];
    s->player_stats.caps -= s->casino.bet;
    s->casino.p_cnt = 0;
    s->casino.d_cnt = 0;
    s->casino.p_cards[s->casino.p_cnt++] = bj_draw_card(luck, 0);
    s->casino.d_cards[s->casino.d_cnt++] = bj_draw_card(5, 0);
    s->casino.p_cards[s->casino.p_cnt++] = bj_draw_card(luck, casino_bj_hand_value(s->casino.p_cards, 1));
    s->casino.d_cards[s->casino.d_cnt++] = bj_draw_card(5, 0);
    s->casino.phase = 1;

    int pv = casino_bj_hand_value(s->casino.p_cards, s->casino.p_cnt);
    if (pv == 21) {
        int win = (s->casino.bet * 5) / 2; /* 3:2 natural Blackjack! */
        s->player_stats.caps += win;
        casino_record_net(s, win - s->casino.bet);
        s->casino.phase = 2;
        audio_play_sfx(SFX_LEVELUP);
        snprintf(s->casino.banner, sizeof(s->casino.banner), "NATURAL BLACKJACK! WON +%d CAPS!", win - s->casino.bet);
    } else {
        snprintf(s->casino.banner, sizeof(s->casino.banner), "HAND %d | [X]HIT [SQ]STAND [TRI]DOUBLE", pv);
    }
    return 0;
}

void casino_bj_hit(EngineState *s) {
    if (!s || s->casino.phase != 1 || s->casino.p_cnt >= 8) return;
    int cur = casino_bj_hand_value(s->casino.p_cards, s->casino.p_cnt);
    s->casino.p_cards[s->casino.p_cnt++] = bj_draw_card(s->player_stats.special[6], cur);
    int pv = casino_bj_hand_value(s->casino.p_cards, s->casino.p_cnt);
    audio_play_sfx(SFX_UI_TICK);
    if (pv > 21) {
        s->casino.phase = 2;
        casino_record_net(s, -s->casino.bet);
        snprintf(s->casino.banner, sizeof(s->casino.banner), "BUST (%d)! LOST %d CAPS. [X] AGAIN", pv, s->casino.bet);
    } else if (pv == 21) {
        casino_bj_stand(s);
    } else {
        snprintf(s->casino.banner, sizeof(s->casino.banner), "HAND %d | [X]HIT [SQ]STAND", pv);
    }
}

void casino_bj_stand(EngineState *s) {
    if (!s || s->casino.phase != 1) return;
    int pv = casino_bj_hand_value(s->casino.p_cards, s->casino.p_cnt);
    while (casino_bj_hand_value(s->casino.d_cards, s->casino.d_cnt) < 17 && s->casino.d_cnt < 8) {
        s->casino.d_cards[s->casino.d_cnt++] = bj_draw_card(5, 0);
    }
    int dv = casino_bj_hand_value(s->casino.d_cards, s->casino.d_cnt);
    s->casino.phase = 2;
    if (dv > 21 || pv > dv) {
        s->player_stats.caps += s->casino.bet * 2;
        casino_record_net(s, s->casino.bet);
        audio_play_sfx(SFX_LEVELUP);
        snprintf(s->casino.banner, sizeof(s->casino.banner), "YOU WIN (%d vs %d)! +%d CAPS!", pv, dv, s->casino.bet);
    } else if (pv == dv) {
        s->player_stats.caps += s->casino.bet;
        snprintf(s->casino.banner, sizeof(s->casino.banner), "PUSH (%d vs %d). BET RETURNED.", pv, dv);
    } else {
        casino_record_net(s, -s->casino.bet);
        snprintf(s->casino.banner, sizeof(s->casino.banner), "DEALER WINS (%d vs %d). -%d CAPS.", dv, pv, s->casino.bet);
    }
}

/* ---------------- 2. ROULETTE ---------------- */

static int roulette_is_red(int n) {
    if (n <= 0 || n > 36) return 0;
    static const uint8_t kRed[18] = { 1,3,5,7,9,12,14,16,18,19,21,23,25,27,30,32,34,36 };
    for (int i = 0; i < 18; i++) if (kRed[i] == (uint8_t)n) return 1;
    return 0;
}

int casino_roulette_spin(EngineState *s) {
    if (!s || s->player_stats.caps < s->casino.bet) {
        snprintf(s->casino.banner, sizeof(s->casino.banner), "NOT ENOUGH CAPS!");
        return -1;
    }
    s->player_stats.caps -= s->casino.bet;
    int res = (int)(cas_rand() % 37u);
    int luck = s->player_stats.special[6];
    int bt = s->casino.roulette_bet_type;

    int won = 0, mult = 0;
    if (bt == 0)      { won = roulette_is_red(res); mult = 2; }
    else if (bt == 1) { won = (res > 0 && !roulette_is_red(res)); mult = 2; }
    else if (bt == 2) { won = (res > 0 && (res & 1) == 0); mult = 2; }
    else if (bt == 3) { won = (res > 0 && (res & 1) == 1); mult = 2; }
    else if (bt == 4) { won = (res >= 1 && res <= 12); mult = 3; }
    else              { won = (res == s->casino.roulette_pick_num); mult = 36; }

    /* High Luck reroll chance on even-money bets! */
    if (!won && luck >= 8 && bt <= 3 && (int)(cas_rand() % 10u) < (luck - 6)) {
        res = (bt == 0) ? 7 : ((bt == 1) ? 8 : ((bt == 2) ? 10 : 11));
        won = 1;
    }

    s->casino.roulette_result = res;
    s->casino.phase = 2;
    if (won) {
        int pay = s->casino.bet * mult;
        s->player_stats.caps += pay;
        casino_record_net(s, pay - s->casino.bet);
        audio_play_sfx(SFX_LEVELUP);
        snprintf(s->casino.banner, sizeof(s->casino.banner), "BALL: %d (%s)! WON +%d CAPS!",
                 res, res == 0 ? "GREEN" : (roulette_is_red(res) ? "RED" : "BLK"), pay - s->casino.bet);
    } else {
        casino_record_net(s, -s->casino.bet);
        audio_play_sfx(SFX_UI_TICK);
        snprintf(s->casino.banner, sizeof(s->casino.banner), "BALL: %d (%s). LOST %d CAPS.",
                 res, res == 0 ? "GREEN" : (roulette_is_red(res) ? "RED" : "BLK"), s->casino.bet);
    }
    return won;
}

/* ---------------- 3. SLOTS ---------------- */

int casino_slots_spin(EngineState *s) {
    if (!s || s->player_stats.caps < s->casino.bet) {
        snprintf(s->casino.banner, sizeof(s->casino.banner), "NOT ENOUGH CAPS!");
        return -1;
    }
    s->player_stats.caps -= s->casino.bet;
    int luck = s->player_stats.special[6];
    for (int i = 0; i < 3; i++) s->casino.reels[i] = (uint8_t)(cas_rand() % 6u);
    if (luck >= 7 && s->casino.reels[0] != s->casino.reels[1] && (int)(cas_rand() % 10u) < (luck - 4)) {
        s->casino.reels[1] = s->casino.reels[0];
        if ((int)(cas_rand() % 10u) < (luck - 5)) s->casino.reels[2] = s->casino.reels[0];
    }
    uint8_t a = s->casino.reels[0], b = s->casino.reels[1], c = s->casino.reels[2];
    int mult = 0;
    if (a == b && b == c) {
        static const int kJackpot[6] = { 4, 6, 8, 12, 16, 25 };
        mult = kJackpot[a];
    } else if (a == b || b == c || a == c) {
        mult = 2;
    }
    s->casino.phase = 2;
    if (mult > 0) {
        int pay = s->casino.bet * mult;
        s->player_stats.caps += pay;
        casino_record_net(s, pay - s->casino.bet);
        audio_play_sfx(SFX_LEVELUP);
        snprintf(s->casino.banner, sizeof(s->casino.banner), "%s! WON +%d CAPS!",
                 (mult >= 16) ? "MOJAVE JACKPOT" : "WINNER", pay - s->casino.bet);
    } else {
        casino_record_net(s, -s->casino.bet);
        audio_play_sfx(SFX_UI_TICK);
        snprintf(s->casino.banner, sizeof(s->casino.banner), "NO MATCH. -%d CAPS. [X] SPIN AGAIN", s->casino.bet);
    }
    return mult;
}

/* ---------------- 4. 3-LANE CARAVAN CARD GAME ---------------- */

static uint8_t caravan_draw_card(void) {
    uint32_t r = cas_rand() % 13u;
    return (uint8_t)(r + 1u); /* 1..10 = number cards, 11=J, 12=Q, 13=K */
}

int casino_caravan_start(EngineState *s) {
    if (!s) return -1;
    s->casino.kind = CASINO_CARAVAN;
    s->casino.phase = 1;
    if (s->casino.bet < 15) s->casino.bet = 25;
    if (s->player_stats.caps < s->casino.bet) s->casino.bet = s->player_stats.caps;
    s->player_stats.caps -= s->casino.bet;
    s->casino.p_hand_cnt = 5;
    for (int i = 0; i < 5; i++) s->casino.p_hand[i] = caravan_draw_card();
    /* Ensure player opens with at least 3 number cards */
    for (int i = 0; i < 3; i++) {
        if (s->casino.p_hand[i] > 10) s->casino.p_hand[i] = (uint8_t)((cas_rand() % 9u) + 2u);
    }
    for (int l = 0; l < 3; l++) {
        s->casino.p_lane_val[l] = 0;
        s->casino.p_lane_dir[l] = 0;
        s->casino.p_lane_last[l] = 0;
        s->casino.ai_lane_val[l] = 0;
        s->casino.ai_lane_last[l] = 0;
    }
    s->casino.p_cursor = 0;
    s->casino.p_lane_sel = 0;
    snprintf(s->casino.banner, sizeof(s->casino.banner), "CARAVAN: BUILD 2+ LANES TO 21-26! [L/R]CARD [U/D]LANE [X]PLAY");
    return 0;
}

static void caravan_check_winner(EngineState *s) {
    int p_sold = 0, ai_sold = 0, settled = 0;
    for (int l = 0; l < 3; l++) {
        int pv = s->casino.p_lane_val[l];
        int av = s->casino.ai_lane_val[l];
        int p_ok = (pv >= 21 && pv <= 26);
        int a_ok = (av >= 21 && av <= 26);
        if (p_ok && (!a_ok || pv > av)) { p_sold++; settled++; }
        else if (a_ok && (!p_ok || av > pv)) { ai_sold++; settled++; }
    }
    if (settled == 3 || (p_sold >= 2 && ai_sold == 0) || (ai_sold >= 2 && p_sold == 0)) {
        s->casino.phase = 2;
        if (p_sold > ai_sold) {
            int pot = s->casino.bet * 2;
            s->player_stats.caps += pot;
            s->caravan_wins++;
            fnv_award_xp(&s->player_stats, 60);
            audio_play_sfx(SFX_LEVELUP);
            snprintf(s->casino.banner, sizeof(s->casino.banner),
                     "CARAVAN VICTORY (%d-%d)! WON +%d CAPS! (WINS:%d)", p_sold, ai_sold, s->casino.bet, s->caravan_wins);
        } else {
            snprintf(s->casino.banner, sizeof(s->casino.banner),
                     "OPPONENT TAKES THE CARAVAN (%d-%d). -%d CAPS.", ai_sold, p_sold, s->casino.bet);
        }
    }
}

int casino_caravan_play_card(EngineState *s, int hand_idx, int lane_idx) {
    if (!s || s->casino.phase != 1) return -1;
    if (hand_idx < 0 || hand_idx >= s->casino.p_hand_cnt || lane_idx < 0 || lane_idx >= 3) return -1;

    uint8_t card = s->casino.p_hand[hand_idx];
    if (card <= 10) {
        /* Number card (Ace=1..10): enforce ascending/descending Caravan track direction */
        int last = s->casino.p_lane_last[lane_idx];
        int dir  = s->casino.p_lane_dir[lane_idx];
        if (last > 0 && card == last) {
            snprintf(s->casino.banner, sizeof(s->casino.banner), "CANNOT PLAY SAME NUMBER TWICE! PICK ANOTHER LANE.");
            return -1;
        }
        if (dir > 0 && card < last) {
            snprintf(s->casino.banner, sizeof(s->casino.banner), "LANE %d IS ASCENDING (>%d)! USE QUEEN OR OTHER LANE.", lane_idx + 1, last);
            return -1;
        }
        if (dir < 0 && card > last) {
            snprintf(s->casino.banner, sizeof(s->casino.banner), "LANE %d IS DESCENDING (<%d)! USE QUEEN OR OTHER LANE.", lane_idx + 1, last);
            return -1;
        }
        if (last > 0 && dir == 0) s->casino.p_lane_dir[lane_idx] = (card > last) ? 1 : -1;
        s->casino.p_lane_val[lane_idx] += (int)card;
        s->casino.p_lane_last[lane_idx] = (int)card;
    } else if (card == 11) {
        /* Jack: Sabotage opponent's caravan lane (remove their top card!) */
        int rem = (s->casino.ai_lane_last[lane_idx] > 0) ? s->casino.ai_lane_last[lane_idx] : 6;
        s->casino.ai_lane_val[lane_idx] -= rem;
        if (s->casino.ai_lane_val[lane_idx] < 0) s->casino.ai_lane_val[lane_idx] = 0;
        snprintf(s->casino.banner, sizeof(s->casino.banner), "JACK REMOVED %d FROM OPPONENT LANE %d!", rem, lane_idx + 1);
    } else if (card == 12) {
        /* Queen: Reverse lane direction! */
        s->casino.p_lane_dir[lane_idx] = (int8_t)(-s->casino.p_lane_dir[lane_idx]);
        snprintf(s->casino.banner, sizeof(s->casino.banner), "QUEEN REVERSED LANE %d DIRECTION!", lane_idx + 1);
    } else if (card == 13) {
        /* King: Double the last card value on selected caravan lane! */
        int add = (s->casino.p_lane_last[lane_idx] > 0) ? s->casino.p_lane_last[lane_idx] : 5;
        s->casino.p_lane_val[lane_idx] += add;
        snprintf(s->casino.banner, sizeof(s->casino.banner), "KING DOUBLED LANE %d (+%d)!", lane_idx + 1, add);
    }

    /* Refill hand slot */
    s->casino.p_hand[hand_idx] = caravan_draw_card();
    audio_play_sfx(SFX_UI_TICK);

    /* Opponent AI turn: build toward 21..26 on an unsettled lane */
    int best_l = -1;
    for (int l = 0; l < 3; l++) {
        if (s->casino.ai_lane_val[l] < 21) { best_l = l; break; }
    }
    if (best_l >= 0) {
        int need = 24 - s->casino.ai_lane_val[best_l];
        int play_v = (int)((cas_rand() % 8u) + 3u);
        if (need >= 2 && need <= 10 && (cas_rand() & 1u)) play_v = need;
        s->casino.ai_lane_val[best_l] += play_v;
        s->casino.ai_lane_last[best_l] = play_v;
    }

    caravan_check_winner(s);
    return 0;
}

void casino_update(EngineState *s, const InputState *in) {
    if (!s || !s->casino.active) return;

    if (in->reload_pressed || in->pause_pressed || in->pipboy_pressed) {
        s->casino.active = 0;
        audio_play_sfx(SFX_UI_TICK);
        return;
    }

    if (s->casino.kind == CASINO_BLACKJACK) {
        if (s->casino.phase != 1) {
            if (in->part_prev && s->casino.bet < 200 && s->casino.bet + 10 <= s->player_stats.caps) s->casino.bet += 10;
            if (in->part_next && s->casino.bet > 10) s->casino.bet -= 10;
            if (in->interact_pressed) casino_bj_start_round(s);
        } else {
            if (in->interact_pressed) casino_bj_hit(s);
            else if (in->swap_weapon_pressed) casino_bj_stand(s);
            else if (in->jump_pressed && s->player_stats.caps >= s->casino.bet) {
                s->player_stats.caps -= s->casino.bet;
                s->casino.bet *= 2;
                casino_bj_hit(s);
                if (s->casino.phase == 1) casino_bj_stand(s);
            }
        }
    } else if (s->casino.kind == CASINO_ROULETTE) {
        if (in->target_next) s->casino.roulette_bet_type = (s->casino.roulette_bet_type + 1) % 6;
        if (in->target_prev) s->casino.roulette_bet_type = (s->casino.roulette_bet_type + 5) % 6;
        if (in->part_prev) {
            if (s->casino.roulette_bet_type == 5) s->casino.roulette_pick_num = (s->casino.roulette_pick_num + 1) % 37;
            else if (s->casino.bet < 200) s->casino.bet += 10;
        }
        if (in->part_next) {
            if (s->casino.roulette_bet_type == 5) s->casino.roulette_pick_num = (s->casino.roulette_pick_num + 36) % 37;
            else if (s->casino.bet > 10) s->casino.bet -= 10;
        }
        if (in->interact_pressed) casino_roulette_spin(s);
    } else if (s->casino.kind == CASINO_SLOTS) {
        if (in->part_prev && s->casino.bet < 100) s->casino.bet += 10;
        if (in->part_next && s->casino.bet > 10) s->casino.bet -= 10;
        if (in->interact_pressed) casino_slots_spin(s);
    } else if (s->casino.kind == CASINO_CARAVAN) {
        if (s->casino.phase == 2) {
            if (in->interact_pressed) casino_caravan_start(s);
            return;
        }
        if (in->target_next) s->casino.p_cursor = (s->casino.p_cursor + 1) % s->casino.p_hand_cnt;
        if (in->target_prev) s->casino.p_cursor = (s->casino.p_cursor + s->casino.p_hand_cnt - 1) % s->casino.p_hand_cnt;
        if (in->part_next)   s->casino.p_lane_sel = (s->casino.p_lane_sel + 1) % 3;
        if (in->part_prev)   s->casino.p_lane_sel = (s->casino.p_lane_sel + 2) % 3;
        if (in->swap_weapon_pressed) {
            /* Discard & draw fresh card or disband busted lane! */
            if (s->casino.p_lane_val[s->casino.p_lane_sel] > 26) {
                s->casino.p_lane_val[s->casino.p_lane_sel] = 0;
                s->casino.p_lane_dir[s->casino.p_lane_sel] = 0;
                s->casino.p_lane_last[s->casino.p_lane_sel] = 0;
                snprintf(s->casino.banner, sizeof(s->casino.banner), "DISBANDED BUSTED LANE %d!", s->casino.p_lane_sel + 1);
            } else {
                s->casino.p_hand[s->casino.p_cursor] = caravan_draw_card();
                snprintf(s->casino.banner, sizeof(s->casino.banner), "DREW REPLACEMENT CARD!");
            }
            audio_play_sfx(SFX_UI_TICK);
        }
        if (in->interact_pressed) {
            casino_caravan_play_card(s, s->casino.p_cursor, s->casino.p_lane_sel);
        }
    }
}
