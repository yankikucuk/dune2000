#include "core/campaign.h"
#include "core/building.h"
#include "core/combat.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/movement.h"
#include "core/opponent.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"

#include <string.h>

/* The ratio of CASUALTIES is compared after a multiplication by the float
   constant at 0x4c63a4 (0.01f). */
#define CASUALTIES_RATIO_SCALE 0.01f

/* Special id 15 (0x6cec27): the MCV, unarmed but counted like an armed
   vehicle by the side category (0x43cdd7), as it can still found a base. */
#define SPECIAL_ID_MCV 15

/* Category mask values of the skirmish stalemate test (0x43bae8, 0x43bb0b):
   every surviving side holds only unarmed infantry, or only unarmed
   vehicles. */
#define STALEMATE_ONLY_UNARMED_INFANTRY 0xfd
#define STALEMATE_ONLY_UNARMED_VEHICLES 0xfe

void campaign_load_mission(Campaign *campaign, const MissionFile *mission)
{
    memset(campaign, 0, sizeof *campaign);
    memcpy(campaign->events, mission->events, sizeof campaign->events);
    memcpy(campaign->conditions, mission->conditions, sizeof campaign->conditions);
    campaign->event_count = mission->event_count;
    campaign->condition_count = mission->condition_count;
    campaign->human_alive = true;    /* 0x430461 */
    for (int i = 0; i < 8; i++) campaign->elimination_order[i] = 0xff;
}

/* The unit half of 0x43cd00 (0x43cd1e..0x43ce05): every non-air,
   non-sandworm unit makes the side "have units" and clears category bits
   while the side has no base; a side with a base gets category 0. */
static void refresh_units(World *world, int side_index)
{
    Side *side = &world->sides[side_index];
    Campaign *campaign = &world->campaign;
    const Templates *templates = &world->data->templates;
    uint8_t category = CATEGORY_NO_FIGHTING_VEHICLE | CATEGORY_NO_FIGHTING_INFANTRY;
    bool units = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->flags & UNIT_AIR) continue;
        const UnitTemplate *template = &templates->units[unit->template_index];
        if (template->special_kind == KIND_SANDWORM) continue;
        units = true;
        if (campaign->has_base[side_index]) {
            category = 0;
        } else if (template->infantry) {
            category &= (uint8_t)~CATEGORY_NO_FIGHTING_VEHICLE;
            if (template->primary_weapon != 0xff) category &= (uint8_t)~CATEGORY_NO_FIGHTING_INFANTRY;
        } else {
            category &= (uint8_t)~CATEGORY_NO_FIGHTING_INFANTRY;
            if (template->primary_weapon != 0xff || unit->template_index == templates->special_ids[SPECIAL_ID_MCV]) {
                category &= (uint8_t)~CATEGORY_NO_FIGHTING_VEHICLE;
            }
        }
    }
    campaign->category[side_index] = category;
    campaign->has_units[side_index] = units;
}

/* The building half of 0x43cd00 (0x43ce06..0x43ce4c): any building that
   is not a wall is a base. */
static void refresh_base(World *world, int side_index)
{
    Side *side = &world->sides[side_index];
    const Templates *templates = &world->data->templates;
    bool base = false;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT && !base; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        base = templates->buildings[building->template_index].kind != BUILDING_KIND_WALL;
    }
    world->campaign.has_base[side_index] = base;
}

void campaign_refresh_side_status(World *world, int side, bool units)
{
    if (units) refresh_units(world, side);
    else refresh_base(world, side);
}

void campaign_refresh_all(World *world)
{
    /* 0x437390: i = 0..15 calls 0x43cd00(i >> 1, i & 1), the base first */
    for (int i = 0; i < 2 * SIDE_COUNT; i++) campaign_refresh_side_status(world, i >> 1, (i & 1) != 0);
}

/* INTERVAL (0x43b70b): a running counter only counts down; the condition
   fires on the tick after it reached 0, so the period is timer + 1. */
static bool interval_condition(MissionCondition *condition)
{
    if (condition->timer_copy != 0) {
        condition->timer_copy--;
        return false;
    }
    if (condition->value == 0) return false;
    condition->value--;
    condition->timer_copy = condition->timer;
    return true;
}

/* TIMER (0x43b80f): the count goes up every tick and is compared unsigned
   through the operator table 0x43bb64. The original divides by a timer of
   0 (a crash); the port answers false there. */
static bool timer_condition(MissionCondition *condition)
{
    condition->timer_copy++;
    uint32_t count = (uint32_t)condition->timer_copy, timer = (uint32_t)condition->timer;
    switch (condition->unit_or_operator) {
    case TIMER_GREATER: return count > timer;
    case TIMER_LESS: return count < timer;
    case TIMER_EQUAL: return count == timer;
    case TIMER_DIVISIBLE: return timer != 0 && count % timer == 0;
    default: return false;
    }
}

/* CASUALTIES (0x43b799): more units lost than the value, and the integer
   percentage lost * 100 / killed, scaled by 0.01, strictly above the
   float; with nothing killed the lost count itself is compared. */
static bool casualties_condition(const Side *side, const MissionCondition *condition)
{
    uint32_t lost = (uint32_t)side->units_lost;
    if (lost <= (uint32_t)condition->value) return false;
    uint32_t killed = (uint32_t)side->enemy_units_destroyed;
    double ratio = killed != 0 ? (double)(lost * 100u / killed) * (double)CASUALTIES_RATIO_SCALE : (double)lost;
    return ratio > (double)condition->percentage;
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
    case CONDITION_INTERVAL: return interval_condition(condition);
    case CONDITION_TIMER: return timer_condition(condition);
    case CONDITION_CASUALTIES: return casualties_condition(side, condition);
    case CONDITION_BASE_DESTROYED: return !world->campaign.has_base[condition->side & 7];
    case CONDITION_UNITS_DESTROYED: return !world->campaign.has_units[condition->side & 7];
    case CONDITION_REVEALED:
        /* 0x43b8bb: the whole shroud byte of the cell must be 0 */
        if (condition->value == 0 || !map_contains(&world->map, condition->x, condition->y)) return false;
        if (map_cell(&world->map, condition->x, condition->y)->shroud != 0) return false;
        condition->value--;
        return true;
    case CONDITION_HARVESTED: {
        const Side *local = &world->sides[world->local_side];
        return (uint32_t)local->spice + (uint32_t)local->cash >= (uint32_t)condition->value;
    }
    case CONDITION_FLAG: return condition->value != 0;
    default: return false;
    }
}

/* DEPLOY / REINFORCE (0x43bbba): the first free delivery entry of the
   event side gets the event cell, the tick, the event's deploy action,
   the carrier and the `+0xe` unit templates, then the 0xff end mark. A
   REINFORCE of a side without a primary starport is dropped (0x43bbab).
   The original copies `+0xe` templates without a bound and ends the
   program when all ten entries are in use ("Too many deliveries",
   0x43bbe8); the port copies at most the 21 slots of the event record and
   drops the delivery (docs/KNOWN-DIFFERENCES.md). */
static void queue_event_delivery(World *world, const MissionEvent *event, int kind)
{
    if (event->side >= SIDE_COUNT) return;
    Side *side = &world->sides[event->side];
    if (kind == DELIVERY_FRIGATE && side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == NO_OBJECT) return;
    uint8_t units[DELIVERY_UNITS];
    int count = 0;
    for (int i = 0; i < event->unit_count && i < EVENT_UNIT_SLOTS && count < DELIVERY_UNITS - 1; i++) units[count++] = event->unit[i];
    units[count] = DELIVERY_END;
    delivery_add(world, side, event->x & 0xff, event->y & 0xff, kind, event->deploy_action, units, (int32_t)world->ticks);
}

/* 0x457a20: every unit and building of `side` aiming at `target_side`
   forgets its target (ALLEGIANCE to friendly or neutral). */
static void drop_targets_on_side(World *world, int side_index, int target_side)
{
    Side *side = &world->sides[side_index];
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->target_side != target_side || unit->target_index == NO_OBJECT) continue;
        unit->target_side = NO_SIDE;
        unit->target_index = NO_OBJECT;
    }
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (building->target_side != target_side || building->target_index == NO_OBJECT) continue;
        building->target_side = NO_SIDE;
        building->target_index = NO_OBJECT;
    }
}

/* ALLEGIANCE (0x43bd43): one direction of the diplomacy table; a new value
   of friendly or neutral also drops the targets on the other side. */
static void set_allegiance(World *world, const MissionEvent *event)
{
    if (event->side >= SIDE_COUNT || event->second_side >= SIDE_COUNT) return;
    world->diplomacy[event->side][event->second_side] = event->allegiance;
    if (event->allegiance == 0 || event->allegiance == 2) drop_targets_on_side(world, event->side, event->second_side);
}

/* SHOWMESSAGE (0x43be6f): the S_CHATMSG effect through the voice queue
   (0x458760(id, 0, 0, 0)), then the text line of the id at +0x44. */
static void show_message(World *world, const MissionEvent *event)
{
    int chat = uib_find_key(&world->data->samples, "S_CHATMSG");
    world_voice(world, world->local_side, chat, false, 0, 0);
    world_announce_text(world, event->message_id);
}

static void write_opponent_dword(World *world, int side, int offset, int32_t value)
{
    uint8_t *p = world->opponents[side].params + offset;
    p[0] = (uint8_t)value; p[1] = (uint8_t)(value >> 8); p[2] = (uint8_t)(value >> 16); p[3] = (uint8_t)(value >> 24);
}

/* ADDUNITS (0x43bcc6): every unit starts the search at the event cell and
   takes the next free walk-and-drive cell spiralling outward up to 12
   tiles (FindCellSpiral 0x4a2ce0, the event cell itself is never tested);
   when none is free it is added on the event cell, as the original ignores
   the result. The count `+0xe` is bounded by the 21 template slots. */
static void add_units(World *world, const MissionEvent *event)
{
    if (event->side >= SIDE_COUNT) return;
    for (int i = 0; i < event->unit_count && i < EVENT_UNIT_SLOTS; i++) {
        int x = event->x & 0xff, y = event->y & 0xff;
        movement_free_cell_spiral(world, &x, &y, 12);
        unit_spawn(world, event->side, event->unit[i], x, y, x, y, 0, 0);
    }
}

void campaign_execute_event(World *world, const MissionEvent *event)
{
    bool side_ok = event->side < SIDE_COUNT;
    switch (event->action) {
    case ACTION_DEPLOY: queue_event_delivery(world, event, DELIVERY_CARRYALL); break;
    case ACTION_REINFORCE: queue_event_delivery(world, event, DELIVERY_FRIGATE); break;
    case ACTION_ALLEGIANCE: set_allegiance(world, event); break;
    case ACTION_BESERK:
        if (side_ok) world->opponents[event->side].params[0x1e] = 1;
        break;
    case ACTION_SET_BUILD_RATE:
        if (side_ok) write_opponent_dword(world, event->side, 0x1d2c, event->value);
        break;
    case ACTION_SET_ATTACK_BUILDING_RATE:
        if (side_ok) write_opponent_dword(world, event->side, 0xf14, event->value);
        break;
    case ACTION_SET_CASH:
        /* 0x43bdee: the mission's starting-cash table 0x6b1330, not the side's money */
        if (side_ok) world->sides[event->side].starting_cash = event->value;
        break;
    case ACTION_SET_TECH:
        if (side_ok) world->sides[event->side].tech_level = (uint8_t)event->value;    /* 0x6b1328 */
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
    case ACTION_SHOW_MESSAGE: show_message(world, event); break;
    case ACTION_ADD_UNITS: add_units(world, event); break;
    case ACTION_SET_FLAG:
        /* 0x43bec2: condition[side byte +0x0f].value = event value +0x08 */
        if (event->side < MAX_CONDITIONS) world->campaign.conditions[event->side].value = event->value;
        break;
    default:
        break;    /* LEAVE, PLAYSOUND, BLOXFILE, ATTRIBFILE ("Unknown event type"), none */
    }
}

/* The campaign half of CheckEvents (0x43b646..0x43b9bf): every condition
   is evaluated first into a result byte, then every event fires whose
   condition slots all hold a result different from their negate byte
   (`result[k] == negate` clears the event, 0x43b987). The slot holds a
   signed byte (movsx, 0x43b97f). The original reads an index outside
   0 .. count - 1 from uninitialised stack bytes; the port reads 0 there
   (no shipped event does it, docs/KNOWN-DIFFERENCES.md). */
static void run_mission_script(World *world)
{
    Campaign *campaign = &world->campaign;
    uint8_t results[MAX_CONDITIONS] = {0};
    int condition_count = campaign->condition_count < MAX_CONDITIONS ? campaign->condition_count : MAX_CONDITIONS;
    for (int i = 0; i < condition_count; i++) {
        results[i] = campaign_condition(world, &campaign->conditions[i]) ? 1 : 0;
    }
    for (int e = 0; e < campaign->event_count && e < MAX_EVENTS; e++) {
        const MissionEvent *event = &campaign->events[e];
        bool fire = true;
        for (int c = 0; c < event->condition_count && c < EVENT_CONDITION_SLOTS; c++) {
            int index = event->condition[c];
            uint8_t result = (index >= 0 && index < condition_count) ? results[index] : 0;
            if (result == event->negate[c]) fire = false;
        }
        if (fire) campaign_execute_event(world, event);
    }
}

static bool side_alive(const Campaign *campaign, int side)
{
    return campaign->has_units[side] || campaign->has_base[side];
}

/* The automatic outcome of skirmish and network games (0x43b9c0..0x43bb3b).
   refreshed_side is the side CheckEvents refreshed this tick; the
   stalemate test compares it with the local side (original behaviour). */
static void decide_skirmish(World *world, int refreshed_side)
{
    Campaign *campaign = &world->campaign;
    bool enemies_left = false, side_with_base = false;
    uint8_t mask = 0xff;
    campaign->human_alive = false;
    for (int s = 0; s < SIDE_COUNT; s++) {
        uint8_t category = campaign->category[s];
        if (category == 0 || campaign->has_base[s]) side_with_base = true;
        else if (campaign->has_units[s]) mask &= (uint8_t)~category;
        if (!side_alive(campaign, s)) continue;
        for (int o = 0; o < SIDE_COUNT; o++) {
            if (side_alive(campaign, o) && (world->diplomacy[s][o] != 0 || world->diplomacy[o][s] != 0)) enemies_left = true;
        }
        if (!world->opponents[s].active) campaign->human_alive = true;
    }
    if (!enemies_left) campaign->decided = true;
    int local = world->local_side;
    if (!side_alive(campaign, local)) {
        if (!world->won) world->lost = true;
    } else if (campaign->decided && !world->lost) {
        world->won = true;
    }
    if (side_with_base || world->crate_limit != 0 || campaign->decided) return;
    if (mask == STALEMATE_ONLY_UNARMED_INFANTRY || mask == STALEMATE_ONLY_UNARMED_VEHICLES) {
        campaign->decided = true;
        if (local == refreshed_side) world->won = true;
        else world->lost = true;
    }
}

void campaign_check_events(World *world)
{
    int phase = (int)(world->ticks & 15);
    int refreshed_side = phase >> 1;
    campaign_refresh_side_status(world, refreshed_side, (phase & 1) != 0);
    if (world->game_type == GAME_SKIRMISH) {
        decide_skirmish(world, refreshed_side);
    } else {
        run_mission_script(world);
    }
}

void campaign_expose_cloaked_remnant(World *world)
{
    int side_index = (int)(world->ticks & 7);
    if (world->campaign.has_base[side_index]) return;
    Side *side = &world->sides[side_index];
    Unit *first_cloaked = NULL;
    bool any_visible = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->flags & UNIT_AIR) continue;
        if (world->data->templates.units[unit->template_index].special_kind == KIND_SANDWORM) continue;
        if (!(unit->flags & UNIT_HIDDEN)) any_visible = true;
        else if (first_cloaked == NULL) first_cloaked = unit;
    }
    if (first_cloaked != NULL && !any_visible) unit_decloak(first_cloaked);
}

void campaign_arm_end_countdown(World *world)
{
    if (world->won || world->lost) return;
    world->campaign.end_countdown = world->data->vars.single_player_delay * (int32_t)world->measured_ticks_per_second;
}

void campaign_record_eliminations(World *world)
{
    Campaign *campaign = &world->campaign;
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (side_alive(campaign, s) || campaign->elimination_order[s] != 0xff) continue;
        campaign->elimination_order[s] = campaign->eliminated_count++;    /* 0x4342b0 */
    }
}

/* One pass of the countdown after the outcome (0x431b09, 0x431d35):
   counting down, or the end when it is already 0. A lost skirmish ends at
   once when the game is decided or no human side is left. */
static void count_down(World *world, bool loss)
{
    Campaign *campaign = &world->campaign;
    if (campaign->end_countdown == 0) {
        campaign->ended = true;
        return;
    }
    campaign->end_countdown--;
    if (loss && (campaign->decided || !campaign->human_alive)) campaign->end_countdown = 0;
}

void campaign_handle_outcome(World *world)
{
    Campaign *campaign = &world->campaign;
    if (world->won) {
        if (!campaign->outcome_announced) {
            campaign->outcome_announced = true;
            world_announce(world, world->local_side, MESSAGE_MISSION_WON);
        }
        count_down(world, false);
    }
    if (world->lost) {
        if (!campaign->outcome_announced) {
            campaign->outcome_announced = true;
            world_announce(world, world->local_side, MESSAGE_MISSION_FAILED);
        }
        count_down(world, true);
    }
}
