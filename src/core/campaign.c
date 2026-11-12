#include "core/campaign.h"
#include "core/building.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/movement.h"
#include "core/opponent.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"

#include <string.h>

#define STATUS_REFRESH_TICKS 16
#define MODEL_TICKS_PER_SECOND 25

void campaign_load_mission(Campaign *campaign, const MissionFile *mission)
{
    memset(campaign, 0, sizeof *campaign);
    memcpy(campaign->events, mission->events, sizeof campaign->events);
    memcpy(campaign->conditions, mission->conditions, sizeof campaign->conditions);
    campaign->event_count = mission->event_count;
    campaign->condition_count = mission->condition_count;
    campaign->end_countdown = -1;
    for (int i = 0; i < 8; i++) campaign->elimination_order[i] = 0xff;
}

void campaign_refresh_side_status(World *world, int side_index)
{
    Side *side = &world->sides[side_index];
    const Templates *templates = &world->data->templates;
    bool units = false, base = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->state == UNIT_STATE_DYING || (unit->flags & UNIT_AIR)) continue;
        if (templates->units[unit->template_index].special_kind == KIND_SANDWORM) continue;
        units = true;
        break;
    }
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        if (building->state == BUILDING_STATE_DYING) continue;
        if (templates->buildings[building->template_index].kind == BUILDING_KIND_WALL) continue;
        base = true;
        break;
    }
    world->campaign.has_units[side_index] = units;
    world->campaign.has_base[side_index] = base;
}

bool campaign_condition(World *world, MissionCondition *condition)
{
    Side *side = condition->side < SIDE_COUNT ? &world->sides[condition->side] : &world->sides[0];
    switch (condition->type) {
    case CONDITION_BUILDING_EXISTS:
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
            if (side_object(side, i)->as.building.template_index == condition->building) return true;
        }
        return false;
    case CONDITION_UNIT_EXISTS:
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            if (side_object(side, i)->as.unit.template_index == condition->unit_or_operator) return true;
        }
        return false;
    case CONDITION_INTERVAL:
        if (condition->timer_copy > 0) condition->timer_copy--;
        if (condition->timer_copy == 0 && condition->value > 0) {
            condition->value--;
            condition->timer_copy = condition->timer;
            return true;
        }
        return false;
    case CONDITION_TIMER:
        condition->timer_copy++;
        switch (condition->unit_or_operator) {
        case TIMER_LESS: return condition->timer_copy < condition->timer;
        case TIMER_EQUAL: return condition->timer_copy == condition->timer;
        case TIMER_GREATER: return condition->timer_copy > condition->timer;
        default: return condition->timer > 0 && condition->timer_copy % condition->timer == 0;
        }
    case CONDITION_CASUALTIES: {
        int32_t destroyed = side->enemy_units_destroyed > 0 ? side->enemy_units_destroyed : 1;
        return side->units_lost > condition->value && (float)(side->units_lost * 100) / (float)destroyed >= condition->percentage;
    }
    case CONDITION_BASE_DESTROYED: return !world->campaign.has_base[condition->side];
    case CONDITION_UNITS_DESTROYED: return !world->campaign.has_units[condition->side];
    case CONDITION_REVEALED:
        if (condition->value == 0 || !map_contains(&world->map, condition->x, condition->y)) return false;
        if (shroud_is_revealed(map_cell(&world->map, condition->x, condition->y))) {
            condition->value--;
            return true;
        }
        return false;
    case CONDITION_HARVESTED: {
        const Side *local = &world->sides[world->local_side];
        return local->spice + local->cash >= condition->value;
    }
    case CONDITION_FLAG: return condition->value != 0;
    default: return false;
    }
}

static void queue_event_delivery(World *world, const MissionEvent *event, int kind)
{
    if (event->side >= SIDE_COUNT) return;
    uint8_t units[DELIVERY_UNITS];
    int count = 0;
    for (int i = 0; i < event->unit_count && i < 20 && count < DELIVERY_UNITS - 1; i++) units[count++] = event->unit[i];
    units[count] = DELIVERY_END;
    delivery_add(world, &world->sides[event->side], event->x, event->y, kind, event->deploy_action, units, (int32_t)world->ticks);
}

void campaign_execute_event(World *world, const MissionEvent *event)
{
    switch (event->action) {
    case ACTION_DEPLOY: queue_event_delivery(world, event, DELIVERY_CARRYALL); break;
    case ACTION_REINFORCE: queue_event_delivery(world, event, DELIVERY_FRIGATE); break;
    case ACTION_ALLEGIANCE:
        if (event->side < SIDE_COUNT && event->second_side < SIDE_COUNT) {
            world->diplomacy[event->side][event->second_side] = event->allegiance_or_message;
        }
        break;
    case ACTION_BESERK:
        if (event->side < SIDE_COUNT) world->opponents[event->side].params[0x1e] = 1;
        break;
    case ACTION_SET_BUILD_RATE:
        if (event->side < SIDE_COUNT) {
            uint8_t *p = world->opponents[event->side].params + 0x1d2c;
            p[0] = (uint8_t)event->value; p[1] = (uint8_t)(event->value >> 8); p[2] = (uint8_t)(event->value >> 16); p[3] = (uint8_t)(event->value >> 24);
        }
        break;
    case ACTION_SET_ATTACK_BUILDING_RATE:
        if (event->side < SIDE_COUNT) {
            uint8_t *p = world->opponents[event->side].params + 0xf14;
            p[0] = (uint8_t)event->value; p[1] = (uint8_t)(event->value >> 8); p[2] = (uint8_t)(event->value >> 16); p[3] = (uint8_t)(event->value >> 24);
        }
        break;
    case ACTION_SET_CASH:
        if (event->side < SIDE_COUNT) world->sides[event->side].cash = event->value;
        break;
    case ACTION_SET_TECH:
        if (event->side < SIDE_COUNT) world->sides[event->side].tech_level = (uint8_t)event->value;
        break;
    case ACTION_WIN:
        if (!world->lost) world->won = true;
        break;
    case ACTION_LOSE:
        if (!world->won) world->lost = true;
        break;
    case ACTION_REVEAL:
        shroud_reveal_circle(&world->map, &world->data->circles, event->x, event->y, event->unit_count, &world->radar);
        break;
    case ACTION_SHOW_TIMER: world->mission_timer = event->value; break;
    case ACTION_HIDE_TIMER: world->mission_timer = -1; break;
    case ACTION_SHOW_MESSAGE:
        world_announce_text(world, event->allegiance_or_message);
        break;
    case ACTION_ADD_UNITS:
        if (event->side < SIDE_COUNT) {
            /* 0x43bcc6: every unit starts the search at the event cell and
               takes the next free walk-and-drive cell spiralling outward up
               to 12 tiles (0x4a2ce0, the event cell itself is never
               tested); when none is free it is added on the event cell,
               as the original ignores the result */
            for (int i = 0; i < event->unit_count && i < 20; i++) {
                int x = event->x, y = event->y;
                movement_free_cell_spiral(world, &x, &y, 12);
                unit_spawn(world, event->side, event->unit[i], x, y, x, y, 0, 0);
            }
        }
        break;
    case ACTION_SET_FLAG:
        /* the flag condition index travels in the x field (assumption: the
           parser's slot for the {condition} argument is not documented) */
        if (event->x >= 0 && event->x < MAX_CONDITIONS) world->campaign.conditions[event->x].value = event->value;
        break;
    default:
        break;    /* LEAVE, PLAYSOUND, BLOXFILE, ATTRIBFILE, none */
    }
}

/* The automatic outcome of 6.11 / 3.7. */
static void evaluate_outcome(World *world)
{
    Campaign *campaign = &world->campaign;
    int local = world->local_side;
    if (world->won || world->lost) return;
    if (!campaign->has_units[local] && !campaign->has_base[local]) {
        world->lost = true;
        return;
    }
    bool any_hostile = false, all_dead = true;
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (s == local || !world->sides[s].active || world->diplomacy[local][s] != 1) continue;
        if (world->game_type == GAME_CAMPAIGN && !world->opponents[s].active) continue;
        any_hostile = true;
        if (campaign->has_units[s] || campaign->has_base[s]) {
            all_dead = false;
            campaign->hostile_seen = true;
        }
    }
    if (any_hostile && all_dead && campaign->hostile_seen) world->won = true;
}

void campaign_check_events(World *world)
{
    Campaign *campaign = &world->campaign;
    int refresh_side = (int)((world->ticks / STATUS_REFRESH_TICKS) & 7);
    if (world->ticks % STATUS_REFRESH_TICKS == 0) campaign_refresh_side_status(world, refresh_side);
    if (world->ticks < 8 * STATUS_REFRESH_TICKS) {
        for (int s = 0; s < SIDE_COUNT; s++) campaign_refresh_side_status(world, s);
    }
    if (world->game_type == GAME_CAMPAIGN) {
        bool results[MAX_CONDITIONS];
        for (int i = 0; i < campaign->condition_count && i < MAX_CONDITIONS; i++) {
            results[i] = campaign_condition(world, &campaign->conditions[i]);
        }
        for (int e = 0; e < campaign->event_count && e < MAX_EVENTS; e++) {
            const MissionEvent *event = &campaign->events[e];
            bool match = true;
            for (int c = 0; c < event->condition_count && c < 14 && match; c++) {
                int index = event->condition[c];
                bool value = index < campaign->condition_count ? results[index] : false;
                if (value == (event->negate[c] != 0)) match = false;
            }
            if (match) campaign_execute_event(world, event);
        }
    }
    /* elimination order (0x4342b0) */
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (world->sides[s].active && campaign->elimination_order[s] == 0xff && !campaign->has_units[s] && !campaign->has_base[s]
            && (world->sides[s].lists[OBJECT_UNIT].count > 0 || world->sides[s].lists[OBJECT_BUILDING].count > 0 || world->ticks > 8 * STATUS_REFRESH_TICKS)) {
            if (world->ticks > 8 * STATUS_REFRESH_TICKS) campaign->elimination_order[s] = campaign->eliminated_count++;
        }
    }
    evaluate_outcome(world);
    if ((world->won || world->lost) && !campaign->result_announced) {
        campaign->result_announced = true;
        campaign->end_countdown = world->data->vars.single_player_delay * MODEL_TICKS_PER_SECOND;
        world_announce(world, world->local_side, world->won ? MESSAGE_MISSION_WON : MESSAGE_MISSION_FAILED);
        if (world->won) shroud_reveal_all(&world->map, &world->radar);
    } else if (campaign->end_countdown > 0) {
        campaign->end_countdown--;
    }
}
