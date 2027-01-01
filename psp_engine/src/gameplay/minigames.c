#include "engine_v2.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static uint32_t mg_rng(EngineV2 *e) {
    uint32_t x = e->rng_state ? e->rng_state : 0x77201023u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    e->rng_state = x;
    return x;
}

static int word_likeness(const char *a, const char *b) {
    int matches = 0;
    for (int i = 0; a[i] && b[i]; i++) if (a[i] == b[i]) matches++;
    return matches;
}

/*
 * All 7 Real Interactive Fallout: New Vegas Minigames (#8):
 *   action: 0=quit, -1=left, -2=right, 1=primary([CROSS]), 2=secondary([SQUARE] stand/pass)
 */
void gameplay_start_minigame(EngineV2 *e, int kind, int diff, uint32_t ref_id) {
    if (!e || kind <= MG_NONE || kind > MG_CARAVAN) return;
    MinigameState *m = &e->minigame;
    memset(m, 0, sizeof(*m));
    m->kind = kind; m->active = 1;
    m->difficulty = diff > 0 ? diff : 1;
    m->attempts_left = 4;
    m->pin_durability = 3;
    m->bet_caps = (kind == MG_SLOTS) ? 10 : 25;
    m->sweet_spot = 0.2f + (float)(mg_rng(e) % 60u) * 0.01f;
    m->pin_angle = 0.5f;
    m->target_ref_id = ref_id;

    static const char *const kWords[4] = { "VAULT", "VALVE", "VENOM", "VEGAS" };
    for (int i = 0; i < 4; i++) snprintf(m->hack_words[i], sizeof(m->hack_words[i]), "%s", kWords[i]);
    m->secret_idx = (uint8_t)(mg_rng(e) & 3u);

    switch (kind) {
        case MG_LOCKPICK:  snprintf(m->status_msg, sizeof(m->status_msg), "LOCKPICK: [L/R] ANGLE  [X] TURN LOCK"); break;
        case MG_HACK:      snprintf(m->status_msg, sizeof(m->status_msg), "ROBCO HACK: [L/R] WORD (%s) [X] TRY", m->hack_words[0]); break;
        case MG_CRAFT:     snprintf(m->status_msg, sizeof(m->status_msg), "CRAFT: [L/R] RECIPE (STIMPAK 20C) [X] MAKE"); break;
        case MG_BLACKJACK: snprintf(m->status_msg, sizeof(m->status_msg), "BLACKJACK (%dC): [X] HIT  [SQ] STAND", m->bet_caps); break;
        case MG_ROULETTE:  snprintf(m->status_msg, sizeof(m->status_msg), "ROULETTE (%dC): [L/R] RED/BLK/GRN [X] SPIN", m->bet_caps); break;
        case MG_SLOTS:     snprintf(m->status_msg, sizeof(m->status_msg), "MOJAVE SLOTS (%dC): [X] PULL LEVER", m->bet_caps); break;
        case MG_CARAVAN:   snprintf(m->status_msg, sizeof(m->status_msg), "CARAVAN (21-26): [L/R] LANE [X] PLAY CARD"); break;
        default: break;
    }
    e->mode = MODE_MINIGAME;
}

void gameplay_minigame_input(EngineV2 *e, int action) {
    if (!e || !e->minigame.active) return;
    MinigameState *m = &e->minigame;
    if (action == 0) { m->active = 0; e->mode = MODE_PLAY; return; }

    /* Handle directional adjustment inputs (-1 = Left, -2 = Right) */
    if (action == -1 || action == -2) {
        int dir = (action == -1) ? -1 : 1;
        if (m->kind == MG_LOCKPICK) {
            m->pin_angle += (float)dir * 0.1f;
            if (m->pin_angle < 0.0f) m->pin_angle = 0.0f;
            if (m->pin_angle > 1.0f) m->pin_angle = 1.0f;
            snprintf(m->status_msg, sizeof(m->status_msg), "BOBBY PIN: %d%%  PINS:%d",
                     (int)(m->pin_angle * 100.0f), m->pin_durability);
        } else if (m->kind == MG_HACK) {
            m->cursor = (m->cursor + dir + 4) % 4;
            snprintf(m->status_msg, sizeof(m->status_msg), "ROBCO: > %s  (ATTEMPTS %d)",
                     m->hack_words[m->cursor], m->attempts_left);
        } else if (m->kind == MG_CRAFT || m->kind == MG_ROULETTE || m->kind == MG_CARAVAN) {
            m->cursor = (m->cursor + dir + 3) % 3;
            snprintf(m->status_msg, sizeof(m->status_msg), "SELECTED SLOT %d", m->cursor + 1);
        }
        return;
    }

    switch (m->kind) {
        case MG_LOCKPICK: {
            float tol = 0.22f - (float)m->difficulty * 0.025f;
            if (tol < 0.08f) tol = 0.08f;
            float err = fabsf(m->pin_angle - m->sweet_spot);
            if (err <= tol) {
                world_mem_set_flag(&e->world_mem, m->target_ref_id, 0x04u);
                e->stats.xp += 25u; m->result = 1; m->active = 0; e->mode = MODE_PLAY;
                snprintf(m->status_msg, sizeof(m->status_msg), "LOCK PICKED! (+25 XP)");
                engine_toast(e, m->status_msg);
            } else {
                m->pin_durability--;
                if (m->pin_durability <= 0) {
                    m->result = -1; m->active = 0; e->mode = MODE_PLAY;
                    snprintf(m->status_msg, sizeof(m->status_msg), "BOBBY PIN SNAPPED!");
                    engine_toast(e, m->status_msg);
                } else {
                    snprintf(m->status_msg, sizeof(m->status_msg), "RESISTANCE (%s) PINS:%d",
                             (m->pin_angle < m->sweet_spot) ? "TRY RIGHT" : "TRY LEFT", m->pin_durability);
                }
            }
            break;
        }
        case MG_HACK: {
            int pick = m->cursor & 3;
            if ((uint8_t)pick == m->secret_idx) {
                world_mem_set_flag(&e->world_mem, m->target_ref_id, 0x04u);
                e->stats.xp += 30u; m->result = 1; m->active = 0; e->mode = MODE_PLAY;
                snprintf(m->status_msg, sizeof(m->status_msg), "EXACT MATCH! TERMINAL UNLOCKED");
                engine_toast(e, m->status_msg);
            } else {
                m->word_tried[pick] = 1u;
                m->attempts_left--;
                int lk = word_likeness(m->hack_words[pick], m->hack_words[m->secret_idx]);
                if (m->attempts_left <= 0) {
                    m->result = -1; m->active = 0; e->mode = MODE_PLAY;
                    snprintf(m->status_msg, sizeof(m->status_msg), "TERMINAL LOCKED OUT");
                    engine_toast(e, m->status_msg);
                } else {
                    snprintf(m->status_msg, sizeof(m->status_msg), "DENIED: %s LIKENESS=%d/5 (%d LEFT)",
                             m->hack_words[pick], lk, m->attempts_left);
                }
            }
            break;
        }
        case MG_CRAFT: {
            int cost = (m->cursor == 0) ? 20 : ((m->cursor == 1) ? 35 : 15);
            if (e->stats.caps < cost) {
                snprintf(m->status_msg, sizeof(m->status_msg), "NEED %d CAPS FOR MATERIALS", cost);
                return;
            }
            e->stats.caps -= cost;
            if (m->cursor == 1) { e->weapon.condition_pct = 100.0f; snprintf(m->status_msg, sizeof(m->status_msg), "REPAIRED WEAPON TO 100%%"); }
            else { e->stats.stimpaks++; snprintf(m->status_msg, sizeof(m->status_msg), "CRAFTED STIMPAK (-%d CAPS)", cost); }
            m->result = 1; m->active = 0; e->mode = MODE_PLAY;
            engine_toast(e, m->status_msg);
            break;
        }
        case MG_BLACKJACK: {
            if (action == 1) {
                int card = 2 + (int)(mg_rng(e) % 10u);
                if (m->player_score == 0) {
                    m->player_score = card + 2 + (int)(mg_rng(e) % 9u);
                    m->dealer_score = 4 + (int)(mg_rng(e) % 7u);
                } else {
                    m->player_score += card;
                }
                if (m->player_score > 21) {
                    e->stats.caps -= m->bet_caps; m->result = -1; m->active = 0; e->mode = MODE_PLAY;
                    snprintf(m->status_msg, sizeof(m->status_msg), "BUST (%d)! -%d CAPS", m->player_score, m->bet_caps);
                    engine_toast(e, m->status_msg);
                } else {
                    snprintf(m->status_msg, sizeof(m->status_msg), "HAND:%d DEALER:%d  [X] HIT [SQ] STAND",
                             m->player_score, m->dealer_score);
                }
            } else if (action == 2) {
                while (m->dealer_score < 17) m->dealer_score += 2 + (int)(mg_rng(e) % 10u);
                if (m->dealer_score > 21 || m->player_score > m->dealer_score) {
                    e->stats.caps += m->bet_caps; m->result = 1;
                    snprintf(m->status_msg, sizeof(m->status_msg), "YOU WIN %d VS %d (+%dC)",
                             m->player_score, m->dealer_score, m->bet_caps);
                } else {
                    e->stats.caps -= m->bet_caps; m->result = -1;
                    snprintf(m->status_msg, sizeof(m->status_msg), "DEALER WINS %d VS %d (-%dC)",
                             m->dealer_score, m->player_score, m->bet_caps);
                }
                m->active = 0; e->mode = MODE_PLAY;
                engine_toast(e, m->status_msg);
            }
            break;
        }
        case MG_ROULETTE: {
            int spin = (int)(mg_rng(e) % 37u);
            int landed = (spin == 0) ? 2 : (spin & 1); /* 0=Red, 1=Black, 2=Green */
            if (landed == (m->cursor % 3)) {
                int win = (landed == 2) ? (m->bet_caps * 14) : m->bet_caps;
                e->stats.caps += win; m->result = 1;
                snprintf(m->status_msg, sizeof(m->status_msg), "ROULETTE %d WIN! (+%d CAPS)", spin, win);
            } else {
                e->stats.caps -= m->bet_caps; m->result = -1;
                snprintf(m->status_msg, sizeof(m->status_msg), "ROULETTE %d LOSS (-%d CAPS)", spin, m->bet_caps);
            }
            m->active = 0; e->mode = MODE_PLAY;
            engine_toast(e, m->status_msg);
            break;
        }
        case MG_SLOTS: {
            int r0 = (int)(mg_rng(e) % 6u), r1 = (int)(mg_rng(e) % 6u), r2 = (int)(mg_rng(e) % 6u);
            if (r0 == r1 && r1 == r2) {
                e->stats.caps += 100; m->result = 1;
                snprintf(m->status_msg, sizeof(m->status_msg), "JACKPOT %d-%d-%d! (+100 CAPS)", r0, r1, r2);
            } else if (r0 == r1 || r1 == r2 || r0 == r2) {
                e->stats.caps += 20; m->result = 1;
                snprintf(m->status_msg, sizeof(m->status_msg), "PAIR %d-%d-%d! (+20 CAPS)", r0, r1, r2);
            } else {
                e->stats.caps -= m->bet_caps; m->result = -1;
                snprintf(m->status_msg, sizeof(m->status_msg), "SLOTS %d-%d-%d (-%d CAPS)", r0, r1, r2, m->bet_caps);
            }
            m->active = 0; e->mode = MODE_PLAY;
            engine_toast(e, m->status_msg);
            break;
        }
        case MG_CARAVAN: {
            int lane = m->cursor % 3;
            int card = 4 + (int)(mg_rng(e) % 7u);
            m->caravan_lanes[lane] += card;
            if (m->opp_lanes[lane] < 22) m->opp_lanes[lane] += 3 + (int)(mg_rng(e) % 6u);
            int p_wins = 0, sold = 0;
            for (int l = 0; l < 3; l++) {
                int pv = m->caravan_lanes[l], ov = m->opp_lanes[l];
                int pok = (pv >= 21 && pv <= 26), ook = (ov >= 21 && ov <= 26);
                if (pok || ook) sold++;
                if (pok && (!ook || pv > ov)) p_wins++;
            }
            if (sold >= 3) {
                if (p_wins >= 2) { e->stats.caps += 75; m->result = 1; snprintf(m->status_msg, sizeof(m->status_msg), "CARAVAN WON! (+75 CAPS)"); }
                else { e->stats.caps -= 25; m->result = -1; snprintf(m->status_msg, sizeof(m->status_msg), "CARAVAN LOST (-25 CAPS)"); }
                m->active = 0; e->mode = MODE_PLAY;
                engine_toast(e, m->status_msg);
            } else {
                snprintf(m->status_msg, sizeof(m->status_msg), "CARAVAN LANES: %d/%d/%d VS %d/%d/%d",
                         m->caravan_lanes[0], m->caravan_lanes[1], m->caravan_lanes[2],
                         m->opp_lanes[0], m->opp_lanes[1], m->opp_lanes[2]);
            }
            break;
        }
        default: break;
    }
}
