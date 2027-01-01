#include "engine_v2.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void world_cell_spawn_actors(EngineV2 *e) {
    if (!e) return;
    e->actor_count = 0u;
    for (uint32_t i = 0; i < e->cell_ref_count && e->actor_count < MAX_CELL_ACTORS; i++) {
        const Fnv2CellRef *rf = &e->cell_refs[i];
        if (rf->kind != FNV2_REF_NPC && rf->kind != FNV2_REF_CREATURE) continue;

        WorldActor *a = &e->actors[e->actor_count++];
        memset(a, 0, sizeof(*a));
        a->active = 1;
        a->form_id = rf->form_id;
        a->base_form_id = rf->base_form_id;
        a->model_id = rf->model_id;
        a->txst_override_id = rf->txst_override_id;
        memcpy(a->pos, rf->pos, sizeof(a->pos));
        memcpy(a->home_pos, rf->pos, sizeof(a->home_pos));
        a->yaw = rf->rot[1];
        a->max_hp = (rf->kind == FNV2_REF_CREATURE) ? 85.0f : 110.0f;
        a->hp = a->max_hp;
        a->dt = (rf->kind == FNV2_REF_CREATURE) ? 4.0f : 3.0f;
        a->hostile = (rf->flags & FNV2_REFF_HOSTILE) ? 1u : 0u;
        a->essential = (rf->flags & FNV2_REFF_ESSENTIAL) ? 1u : 0u;
        a->is_creature = (rf->kind == FNV2_REF_CREATURE) ? 1u : 0u;
        if (world_mem_get_flag(&e->world_mem, rf->form_id) & 0x01u) {
            a->dead = 1u; a->hp = 0.0f;
        }
        snprintf(a->name, sizeof(a->name), "%s", rf->label[0] ? rf->label : "Wastelander");

        /* Enrich voice type from catalog.pitm NPC records if matched */
        for (uint32_t ni = 0; ni < e->npc_count; ni++) {
            if (e->npcs[ni].form_id == rf->base_form_id || e->npcs[ni].form_id == rf->form_id) {
                a->voice_type_id = e->npcs[ni].voice_type_id;
                if (e->npcs[ni].name[0]) snprintf(a->name, sizeof(a->name), "%s", e->npcs[ni].name);
                break;
            }
        }
    }
}

void world_cell_scan_interact(EngineV2 *e) {
    if (!e) return;
    e->nearby_ref_idx = -1;
    e->nearby_actor_idx = -1;
    e->interact_prompt[0] = '\0';
    e->interact_is_steal = 0;

    float best_d2 = 9.0f; /* 3.0m interaction reach */
    for (uint32_t i = 0; i < e->actor_count; i++) {
        const WorldActor *a = &e->actors[i];
        if (!a->active || a->dead || a->hostile) continue;
        float dx = a->pos[0] - e->player_pos[0];
        float dy = a->pos[1] - e->player_pos[1];
        float dz = a->pos[2] - e->player_pos[2];
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best_d2) {
            best_d2 = d2;
            e->nearby_actor_idx = (int)i;
            snprintf(e->interact_prompt, sizeof(e->interact_prompt), "[X] TALK: %.40s", a->name);
        }
    }
    for (uint32_t i = 0; i < e->cell_ref_count; i++) {
        const Fnv2CellRef *rf = &e->cell_refs[i];
        if (rf->kind != FNV2_REF_DOOR && rf->kind != FNV2_REF_CONTAINER &&
            rf->kind != FNV2_REF_ACTIVATOR && rf->kind != FNV2_REF_ITEM) continue;
        float dx = rf->pos[0] - e->player_pos[0];
        float dy = rf->pos[1] - e->player_pos[1];
        float dz = rf->pos[2] - e->player_pos[2];
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best_d2) {
            best_d2 = d2;
            e->nearby_actor_idx = -1;
            e->nearby_ref_idx = (int)i;
            if (rf->flags & FNV2_REFF_HAS_XTEL) {
                snprintf(e->interact_prompt, sizeof(e->interact_prompt), "[X] ENTER: %.38s",
                         rf->label[0] ? rf->label : "DOOR");
            } else if ((rf->flags & FNV2_REFF_LOCKED) &&
                       !(world_mem_get_flag(&e->world_mem, rf->form_id) & 0x04u)) {
                snprintf(e->interact_prompt, sizeof(e->interact_prompt), "[X] PICK LOCK: %.34s",
                         rf->label[0] ? rf->label : "CONTAINER");
            } else if (rf->flags & FNV2_REFF_OWNED) {
                e->interact_is_steal = 1;
                snprintf(e->interact_prompt, sizeof(e->interact_prompt), "[X] STEAL: %.38s",
                         rf->label[0] ? rf->label : "ITEM");
            } else {
                snprintf(e->interact_prompt, sizeof(e->interact_prompt), "[X] USE: %.40s",
                         rf->label[0] ? rf->label : "OBJECT");
            }
        }
    }
}
