#define _POSIX_C_SOURCE 200809L
#include "fnvpsp_formats.h"
#include "fnv_decomp_bridge.h"
#include "engine_types.h"
#include "../pipeline_core/pipeline.h"

#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const DlcDescriptor kCccDlcs[] = {
    { "FalloutNV.esm", "Base", 22380, FNVPSP_DLC_BASE, 1 }
};
const DlcDescriptor *fnv_get_dlc_table(size_t *out_count) {
    if (out_count) *out_count = 1;
    return kCccDlcs;
}
void fnv_emit_log(const char *fmt, ...) { (void)fmt; }
uint64_t fs_file_size(const char *path) {
    struct stat st;
    return (path && stat(path, &st) == 0) ? (uint64_t)st.st_size : 0u;
}
int fs_mkdir_p(const char *path) {
    return (mkdir(path, 0755) == 0 || errno == EEXIST) ? 0 : -1;
}
int fs_str_ends_with_ci(const char *s, const char *suffix) {
    size_t sl = strlen(s), su = strlen(suffix);
    return (sl >= su && strcasecmp(s + sl - su, suffix) == 0) ? 1 : 0;
}

static void write_v3_pdlg_fixture(const char *data_dir) {
    const char *s0 = "Secret Mojave Speech Check Prompt";
    const char *s1 = "You really know your way around the Mojave, Courier Six!";
    uint32_t offs[2] = { 0u, (uint32_t)(strlen(s0) + 1u) };
    uint32_t blob_sz = offs[1] + (uint32_t)(strlen(s1) + 1u);

    char p[512];
    snprintf(p, sizeof(p), "%s/strings.ptxt", data_dir);
    FILE *ft = fopen(p, "wb"); assert(ft != NULL);
    FnvPspPtxtHeader th = { FNVPSP_MAGIC_PTXT, FNVPSP_FMT_VERSION, 2u, blob_sz };
    fwrite(&th, 1, sizeof(th), ft);
    fwrite(offs, sizeof(uint32_t), 2, ft);
    fwrite(s0, 1, strlen(s0) + 1u, ft);
    fwrite(s1, 1, strlen(s1) + 1u, ft);
    fclose(ft);

    snprintf(p, sizeof(p), "%s/dialogue.pdlg", data_dir);
    FILE *fd = fopen(p, "wb"); assert(fd != NULL);
    FnvPspPdlgHeader dh = { FNVPSP_MAGIC_PDLG, FNVPSP_FMT_VERSION, 1u, 1u, 0u, 1u, 0u };
    FnvPspDlgTopic tp; memset(&tp, 0, sizeof(tp));
    tp.form_id = 0x00900001u; tp.prompt_str_id = 0u; tp.first_line = 0u; tp.line_count = 1u;
    FnvPspDlgLine ln; memset(&ln, 0, sizeof(ln));
    ln.form_id = 0x00900002u; ln.topic_form_id = 0x00900001u;
    ln.speaker_form_id = 0x00104C00u; /* Doc Mitchell */
    ln.prompt_str_id = 0u; ln.text_str_id = 1u;
    ln.first_cond = 0u; ln.cond_count = 1u;
    FnvPspCtdaCond cc; memset(&cc, 0, sizeof(cc));
    cc.comp_op = FNVPSP_CTDA_OP_GE;
    cc.func_id = 14u; /* GetActorValue */
    cc.comp_val = 75.0f;
    cc.param1 = 45;   /* Speech */
    fwrite(&dh, 1, sizeof(dh), fd);
    fwrite(&tp, 1, sizeof(tp), fd);
    fwrite(&ln, 1, sizeof(ln), fd);
    fwrite(&cc, 1, sizeof(cc), fd);
    fclose(fd);
}

int main(void) {
    EngineState *s = (EngineState *)calloc(1, sizeof(EngineState));
    assert(s != NULL);
    engine_init_defaults(s);
    s->mode = MODE_PLAY;
    s->in_interior = 0;

    /* 1. Enemy 6-Limb Crippling: leg -> 0.5x chase speed, head -> 1.35x incoming dmg */
    {
        s->prop_count = 0;
        s->enemy_count = 1;
        s->player_pos = (Vec3){ 0.0f, 0.0f, 0.0f };
        s->player_stats.ap = 100; s->player_stats.ap_max = 100;
        s->player_stats.guns_skill = 100;
        s->player_stats.special[1] = 10;
        s->player_ammo = 20;
        s->weapon.base_damage = 60;
        s->weapon.condition = 100.0f;
        s->weapon.range_units = 50.0f;

        ActorEntity *e = &s->enemies[0];
        memset(e, 0, sizeof(*e));
        e->active = 1; e->is_hostile = 1;
        snprintf(e->name, sizeof(e->name), "GECKO HUNTER");
        e->pos = (Vec3){ 0.0f, 0.0f, -10.0f };
        e->stats.hp = 600; e->stats.hp_max = 600;
        fnv_limbs_init(&e->stats);

        /* Measure uncrippled chase step over 0.1s */
        InputState idle_in; memset(&idle_in, 0, sizeof(idle_in));
        float z_before_healthy = e->pos.z;
        engine_step_simulation(s, &idle_in, 0.1f);
        float dz_healthy = fabsf(e->pos.z - z_before_healthy);
        assert(dz_healthy > 0.25f);

        /* Reset position and shoot RIGHT LEG in V.A.T.S. until crippled */
        e->pos = (Vec3){ 0.0f, 0.0f, -10.0f };
        e->stagger_timer = 0.0f;
        s->vats.active = 0;
        s->vats.executing = 1;
        s->vats.queue_count = 3;
        s->vats.exec_cursor = 0;
        s->vats.exec_timer = 0.0f;
        for (int k = 0; k < 3; k++) {
            s->vats.queue[k] = (VatsQueuedShot){ 0, FNV_PART_R_LEG, 100, 10 };
        }
        for (int step = 0; step < 10; step++) engine_vats_update(s, 0.1f);
        assert(e->stats.limb_cnd[FNV_PART_R_LEG] == 0);
        assert(fnv_has_crippled_leg(&e->stats) == 1);

        /* Measure leg-crippled chase step: ~0.5x of healthy! */
        e->stagger_timer = 0.0f;
        float z_before_crip = e->pos.z;
        engine_step_simulation(s, &idle_in, 0.1f);
        float dz_crip = fabsf(e->pos.z - z_before_crip);
        assert(dz_crip > 0.05f && dz_crip < dz_healthy * 0.65f);

        /* Cripple HEAD and verify subsequent damage increases by ~1.35x */
        e->stats.hp = 600;
        e->stats.limb_cnd[FNV_PART_HEAD] = 100;
        s->vats.executing = 1; s->vats.queue_count = 1; s->vats.exec_cursor = 0; s->vats.exec_timer = 0.0f;
        s->vats.queue[0] = (VatsQueuedShot){ 0, FNV_PART_TORSO, 100, 5 };
        int hp0 = e->stats.hp;
        engine_vats_update(s, 0.1f);
        int dmg_normal = hp0 - e->stats.hp;

        e->stats.limb_cnd[FNV_PART_HEAD] = 0; /* Head crippled */
        e->stats.hp = 600;
        s->vats.executing = 1; s->vats.queue_count = 1; s->vats.exec_cursor = 0; s->vats.exec_timer = 0.0f;
        s->vats.queue[0] = (VatsQueuedShot){ 0, FNV_PART_TORSO, 100, 5 };
        engine_vats_update(s, 0.1f);
        int dmg_head_crip = 600 - e->stats.hp;
        assert(dmg_head_crip >= (int)(dmg_normal * 1.25f));
    }

    /* 2. True Light/Noise Stealth Evaluator */
    {
        s->game_hour = 1.0f; /* Midnight dark */
        s->player_crouching = 1;
        s->flashlight_on = 0;
        s->player_stats.sneak_skill = 65;
        s->cell_light_count = 0;
        s->player_pos = (Vec3){ 0.0f, 0.0f, 0.0f };
        s->enemies[0].active = 1; s->enemies[0].dying = 0; s->enemies[0].is_hostile = 1;
        s->enemies[0].pos = (Vec3){ 0.0f, 0.0f, -12.0f };
        s->enemies[0].yaw = 0.0f; /* Facing -Z (away from player at 0,0) */

        assert(world_eval_stealth_state(s, 0.0f) == 0); /* HIDDEN in the dark! */

        /* Place bright retail LIGH right over player + move -> spotted! */
        s->cell_light_count = 1;
        memset(&s->cell_lights[0], 0, sizeof(FnvPspPointLight));
        s->cell_lights[0].pos[0] = 0.0f; s->cell_lights[0].pos[1] = 2.0f; s->cell_lights[0].pos[2] = 0.0f;
        s->cell_lights[0].radius_m = 14.0f; s->cell_lights[0].color_abgr = 0xFFFFFFFFu; s->cell_lights[0].fade_q8 = 384u;
        assert(world_eval_stealth_state(s, 0.8f) >= 1); /* CAUTION or DANGER */

        /* Remove LIGH, turn on Pip-Boy flashlight -> spotted! */
        s->cell_light_count = 0;
        s->flashlight_on = 1;
        assert(world_eval_stealth_state(s, 0.5f) >= 1);

        /* Activate Stealth Boy -> restores HIDDEN! */
        assert(chem_use(s, CHEM_STEALTH_BOY) == 1);
        assert(world_eval_stealth_state(s, 0.5f) == 0);
        s->active_chems[CHEM_STEALTH_BOY].active = 0;
    }

    /* 3. Companion Gear Trade ([L] toggle inside Companion Wheel + auto-equip) */
    {
        companions_init(s);
        assert(companion_recruit(s, COMP_BOONE) == 0);
        int base_dt = s->companions[COMP_BOONE].dt;
        int base_dmg = s->companions[COMP_BOONE].base_dmg;

        companion_wheel_open(s, COMP_BOONE);
        s->comp_wheel.slice = 3;
        InputState tr_in; memset(&tr_in, 0, sizeof(tr_in));
        tr_in.vats_pressed = 1; /* [L] toggles Trade Gear! */
        companion_wheel_update(s, &tr_in);
        assert(s->comp_wheel.trade_mode == 1);
        assert(s->comp_wheel.slice == 3); /* Existing 8 slices untouched! */

        FnvInventoryItem t51; memset(&t51, 0, sizeof(t51));
        snprintf(t51.name, sizeof(t51.name), "T-51B POWER ARMOR");
        t51.kind = FNV_ITEM_ARMOR; t51.quantity = 1; t51.weight = 40.0f; t51.value = 2200; t51.effect_power = 13;
        int ar_idx = fnv_inv_add(&s->inventory, &t51);
        assert(ar_idx >= 0);

        FnvInventoryItem amr; memset(&amr, 0, sizeof(amr));
        snprintf(amr.name, sizeof(amr.name), "ANTI-MATERIEL RIFLE");
        amr.kind = FNV_ITEM_WEAPON; amr.quantity = 1; amr.weight = 20.0f; amr.value = 5600; amr.effect_power = 110;
        int wp_idx = fnv_inv_add(&s->inventory, &amr);
        assert(wp_idx >= 0);

        assert(companion_trade_give(s, COMP_BOONE, wp_idx) == 1);
        ar_idx = fnv_inv_find_kind(&s->inventory, FNV_ITEM_ARMOR, "T-51B");
        assert(ar_idx >= 0);
        assert(companion_trade_give(s, COMP_BOONE, ar_idx) == 1);

        assert(s->companions[COMP_BOONE].gear_count == 2);
        assert(s->companions[COMP_BOONE].equipped_armor_dt >= 25);
        assert(s->companions[COMP_BOONE].equipped_weap_dmg == 110);
        assert(s->companions[COMP_BOONE].dt > base_dt);
        assert(s->companions[COMP_BOONE].base_dmg > base_dmg);

        assert(companion_trade_take(s, COMP_BOONE, 0) == 1);
        assert(companion_trade_take(s, COMP_BOONE, 0) == 1);
        assert(s->companions[COMP_BOONE].gear_count == 0);
        assert(s->companions[COMP_BOONE].dt == base_dt);
        assert(s->companions[COMP_BOONE].base_dmg == base_dmg);
        assert(fnv_inv_find_kind(&s->inventory, FNV_ITEM_ARMOR, "T-51B") >= 0);
        assert(fnv_inv_find_kind(&s->inventory, FNV_ITEM_WEAPON, "ANTI-MATERIEL") >= 0);
    }

    /* 4. Review Focus #4: Runtime ESM CTDA Evaluator (all 10 opcodes, AND/OR precedence, unknown fail-open, pdlg v3) */
    {
        ActorEntity spk; memset(&spk, 0, sizeof(spk));
        spk.ref_form_id = 0x00104C00u;
        spk.base_form_id = 0x00104C00u;
        snprintf(spk.name, sizeof(spk.name), "DOC MITCHELL");

        s->player_stats.speech_skill = 65;
        s->player_stats.medicine_skill = 35;
        s->game_hour = 14.0f;
        s->star_caps = 12;
        s->quests[0].form_id = 0x0010A001u;
        s->quests[0].stage = 25;
        if (s->quest_count < 1) s->quest_count = 1;
        fnv_faction_add_rep(&s->player_stats, FNV_FAC_NCR, 60, 0);
        s->player_stats.owned_armor_mask |= (1u << 3);
        s->player_stats.equipped_armor = 3; /* NCR Trooper disguise */
        world_mem_mark_dead(s, 0x00DEAD01u, "BENNY");
        fnv_grant_perk(&s->player_stats, FNV_PERK_TERRIFYING_PRESENCE); /* bit 47 */

        FnvInventoryItem chip; memset(&chip, 0, sizeof(chip));
        chip.form_id = 0x001164FBu; snprintf(chip.name, sizeof(chip.name), "PLATINUM CHIP");
        chip.kind = FNV_ITEM_MISC; chip.quantity = 1;
        fnv_inv_add(&s->inventory, &chip);

        /* 14 GetActorValue (Speech >= 60) */
        FnvPspCtdaCond c14 = { FNVPSP_CTDA_OP_GE, 0, 14u, 60.0f, 45, 0 };
        assert(ctda_eval_conditions(s, &spk, &c14, 1) == 1);
        /* 494 GetPermActorValue (Medicine >= 40 -> false!) */
        FnvPspCtdaCond c494 = { FNVPSP_CTDA_OP_GE, 0, 494u, 40.0f, 39, 0 };
        assert(ctda_eval_conditions(s, &spk, &c494, 1) == 0);
        /* 47 GetItemCount (Platinum Chip == 1) */
        FnvPspCtdaCond c47 = { FNVPSP_CTDA_OP_EQ, 0, 47u, 1.0f, 0x001164FB, 0 };
        assert(ctda_eval_conditions(s, &spk, &c47, 1) == 1);
        /* 58 GetStage (0x0010A001 >= 20) */
        FnvPspCtdaCond c58 = { FNVPSP_CTDA_OP_GE, 0, 58u, 20.0f, 0x0010A001, 0 };
        assert(ctda_eval_conditions(s, &spk, &c58, 1) == 1);
        /* 46 GetDead (0x00DEAD01 == 1) */
        FnvPspCtdaCond c46 = { FNVPSP_CTDA_OP_EQ, 0, 46u, 1.0f, 0x00DEAD01, 0 };
        assert(ctda_eval_conditions(s, &spk, &c46, 1) == 1);
        /* 72 GetIsID (speaker 0x00104C00 == 1) */
        FnvPspCtdaCond c72 = { FNVPSP_CTDA_OP_EQ, 0, 72u, 1.0f, 0x00104C00, 0 };
        assert(ctda_eval_conditions(s, &spk, &c72, 1) == 1);
        /* 449 HasPerk (Terrifying Presence canonical FormID 0x00106099 == 1) */
        FnvPspCtdaCond c449_hp = { FNVPSP_CTDA_OP_EQ, 0, 449u, 1.0f, 0x00106099, 0 };
        assert(ctda_eval_conditions(s, &spk, &c449_hp, 1) == 1);
        /* 74 GetGlobalValue (GameHour 0x00000038 >= 12) */
        FnvPspCtdaCond c74 = { FNVPSP_CTDA_OP_GE, 0, 74u, 12.0f, 0x00000038, 0 };
        assert(ctda_eval_conditions(s, &spk, &c74, 1) == 1);
        /* 573 GetReputation (NCR 0x000F43DE >= 50) */
        FnvPspCtdaCond c573 = { FNVPSP_CTDA_OP_GE, 0, 573u, 50.0f, 0x000F43DE, 0 };
        assert(ctda_eval_conditions(s, &spk, &c573, 1) == 1);
        /* 73 GetFactionRank (NCR 0x000A46E7 >= 0 when wearing NCR armor) */
        FnvPspCtdaCond c73 = { FNVPSP_CTDA_OP_GE, 0, 73u, 0.0f, 0x000A46E7, 0 };
        assert(ctda_eval_conditions(s, &spk, &c73, 1) == 1);
        /* Unknown opcode 9999 fails open (1) */
        FnvPspCtdaCond cunk = { FNVPSP_CTDA_OP_EQ, 0, 9999u, 1.0f, 0, 0 };
        assert(ctda_eval_conditions(s, &spk, &cunk, 1) == 1);

        /* Mixed AND/OR precedence: (A OR B) AND C */
        FnvPspCtdaCond chain1[3] = {
            { FNVPSP_CTDA_OP_GE | FNVPSP_CTDA_FLAG_OR, 0, 14u, 99.0f, 45, 0 }, /* A = false (OR) */
            { FNVPSP_CTDA_OP_GE,                       0, 14u, 60.0f, 45, 0 }, /* B = true */
            { FNVPSP_CTDA_OP_EQ,                       0, 47u,  1.0f, 0x001164FB, 0 } /* C = true */
        };
        assert(ctda_eval_conditions(s, &spk, chain1, 3) == 1);
        chain1[1].comp_val = 99.0f; /* B = false -> (false OR false) AND true == 0 */
        assert(ctda_eval_conditions(s, &spk, chain1, 3) == 0);
        chain1[0].comp_val = 50.0f; /* A = true (OR), B = false, C = false -> 0 */
        chain1[2].comp_val = 5.0f;
        assert(ctda_eval_conditions(s, &spk, chain1, 3) == 0);

        /* Real dialogue.pdlg v3 filtering on Doc Mitchell */
        assert(system("rm -rf /tmp/fnv23_ccc_test && mkdir -p /tmp/fnv23_ccc_test/data") == 0);
        write_v3_pdlg_fixture("/tmp/fnv23_ccc_test/data");
        /* Register Doc Mitchell FormID in asset_map so dialogue_load_pdlg resolves speaker name */
        s->asset_map_count = 1;
        memset(&s->asset_map[0], 0, sizeof(AssetMapEntryRam));
        s->asset_map[0].form_id = 0x00104C00u;
        snprintf(s->asset_map[0].name, sizeof(s->asset_map[0].name), "DOC MITCHELL");

        /* Load strings + pdlg v3 */
        FILE *ft = fopen("/tmp/fnv23_ccc_test/data/strings.ptxt", "rb"); assert(ft != NULL);
        FnvPspPtxtHeader th; assert(fread(&th, 1, sizeof(th), ft) == sizeof(th));
        uint32_t *soffs = (uint32_t *)malloc(th.string_count * sizeof(uint32_t));
        uint8_t *sblob = (uint8_t *)malloc(th.blob_size);
        assert(fread(soffs, sizeof(uint32_t), th.string_count, ft) == th.string_count);
        assert(fread(sblob, 1, th.blob_size, ft) == th.blob_size);
        fclose(ft);
        dialogue_load_pdlg(s, "/tmp/fnv23_ccc_test/data/dialogue.pdlg", sblob, soffs, th.string_count, th.blob_size);
        free(soffs); free(sblob);

        s->enemy_count = 1;
        s->enemies[0] = spk;
        s->enemies[0].active = 1; s->enemies[0].is_doctor = 1;

        /* Speech 30 < 75 -> CTDA filters OUT secret retail line! */
        s->player_stats.speech_skill = 30;
        dialogue_open_for_actor(s, 0);
        int saw_secret = 0;
        for (int i = 0; i < s->dialogue.option_count; i++) {
            if (strstr(s->dialogue.options[i].prompt, "Secret Mojave Speech")) saw_secret = 1;
        }
        assert(saw_secret == 0);

        /* Speech 80 >= 75 -> CTDA passes and injects retail line! */
        s->player_stats.speech_skill = 80;
        dialogue_open_for_actor(s, 0);
        saw_secret = 0;
        for (int i = 0; i < s->dialogue.option_count; i++) {
            if (strstr(s->dialogue.options[i].prompt, "Secret Mojave Speech")) saw_secret = 1;
        }
        assert(saw_secret == 1);
    }

    engine_free_assets(s);
    free(s);
    printf("ALL V23 LIMB CRIPPLING, STEALTH, COMPANION TRADE & CTDA TESTS PASSED\n");
    return 0;
}
