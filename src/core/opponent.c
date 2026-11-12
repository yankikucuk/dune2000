#include "core/opponent.h"
#include "core/building.h"
#include "core/combat.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/transport.h"
#include "core/trig.h"
#include "core/unit.h"
#include "core/world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Parameter offsets of the record (spec 3.5 / 9.5). */
enum {
    P_UNIT_SPREAD = 0x0a, P_SQUISH_RANGE = 0x14, P_SQUISH_INFANTRY = 0x1c, P_DEFEND_AREA_FLAG = 0x1d, P_BESERK = 0x1e,
    P_ENABLE_PRACTICE = 0x03, P_BUY_UNITS = 0x04, P_UPGRADE_BUILDINGS = 0x05, P_DONT_SELL = 0x07,
    P_FREE_PERCENTAGE = 0xf0d, P_FIRST_ATTACK_DELAY = 0xf10, P_TIME_BETWEEN_ATTACKS = 0xf14,
    P_EMERGENCY_BUILD_RATE = 0xf28, P_ATTACK_BUILDING_STRENGTH = 0xf3d, P_PROTECT_STRENGTH = 0xf3e,
    P_DEFEND_STRENGTH = 0xf3f, P_GUARD_PERCENT = 0xf40, P_MAX_ATTACK_UNIT_GROUPS = 0xf41,
    P_MAX_ATTACK_BUILDING_GROUPS = 0xf42, P_MAX_PROTECT_GROUPS = 0xf43, P_MAX_GUARD_GROUPS = 0xf45, P_ATTACK_CHANCE = 0xf47,
    P_MIN_BASE_STRENGTH = 0xf48, P_MAX_BASE_STRENGTH = 0xf4c, P_BASE_DEFENCE_RADIUS = 0xf50,
    P_GUARD_BUILDINGS = 0xf56, P_GUARD_GROUP_SIZE = 0xf5c, P_ATTACK_BUILDING_RANDOM = 0xf6c,
    P_BUILD_UNIT_RANDOM = 0xf6d, P_TIMING_RANDOM = 0xf6e, P_GROUP_SIZE_RANDOM = 0xf6f,
    P_SPEED_WEIGHT = 0xf70, P_HP_WEIGHT = 0xfbc, P_FIRE_POWER_WEIGHT = 0x1008, P_CASH_STASH = 0x1054,
    P_MORALE = 0x1078, P_DEFEND_BUILDING_PRIORITY = 0x108c, P_ATTACK_BUILDING_PRIORITY = 0x121c,
    P_BUILDING_REPAIR_VALUE = 0x13ac, P_TIME_BEFORE_REBUILDING = 0x153c, P_BUILD_RATIO = 0x16cc,
    P_MAX_BUILDINGS = 0x185c, P_ATTACK_SIDE_PRIORITY = 0x19ed, P_UNIT_BUILD_PRIORITY = 0x19f8,
    P_UNIT_REPAIR_VALUE = 0x1ae8, P_PROTECT_UNIT = 0x1cc8, P_HARVESTERS_PER_REFINERY = 0x1d04,
    P_CARRYALLS_PER_REFINERY = 0x1d05, P_BUILDING_REPAIR_TICKS = 0x1d0c, P_UNIT_REPAIR_TICKS = 0x1d10,
    P_REPAIR_UNITS = 0x1d14, P_REPAIR_GUARDING_UNITS = 0x1d15, P_SPECIAL_WEAPON_DELAY = 0x1d18,
    P_MORALE_MODIFIER = 0x1d1c, P_MIN_MORALE = 0x1d1e, P_USE_MAX_BASE_STRENGTH = 0x1d20, P_AIRLIFT_PERCENTAGE = 0x1d1f, P_UNIT_BUILD_RATE = 0x1d2c,
    P_PROTECT_TICKS = 0x1d34, P_DEFEND_TICKS = 0x1d38, P_AIRLIFT_AND_ATTACK = 0x1d44, P_REBUILD_BUILDINGS = 0x1d45,
    P_DEFEND_AREA_COUNT = 0x1d51, P_DEFEND_AREAS = 0x1d54, P_UNUSED_DELAY = 0xf1c,
    P_PRACTICE_CLEARED = 0x19ec
};

/* Maximum units per group purpose (0x4bb310). */
static const int MAX_GROUP_UNITS[OPPONENT_PURPOSES] = {200, 400, 60, 30, 30, 20, 30, 30, 60, 60, 40, 20, 60, 60, 20, 500, 20, 10, 10};

#define SPECIAL_ID_CARRYALL_TYPE 0
#define SPECIAL_ID_REFINERY_TYPE 7
#define SPECIAL_ID_SCENERY_TYPE 9
#define SPECIAL_ID_MCV_TYPE 15
#define SPECIAL_ID_HARVESTER_TEMPLATE 16
#define PASS_TICKS 16
#define RAMPAGE_BUDGET 10000

int32_t opponent_param_i32(const Opponent *opponent, int offset)
{
    const uint8_t *p = opponent->params + offset;
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

uint8_t opponent_param_u8(const Opponent *opponent, int offset)
{
    return opponent->params[offset];
}

float opponent_param_f32(const Opponent *opponent, int offset)
{
    float value;
    memcpy(&value, opponent->params + offset, sizeof value);
    return value;
}

static void put_i32(Opponent *opponent, int offset, int32_t value)
{
    uint8_t *p = opponent->params + offset;
    p[0] = (uint8_t)value; p[1] = (uint8_t)(value >> 8); p[2] = (uint8_t)(value >> 16); p[3] = (uint8_t)(value >> 24);
}

static void put_f32(Opponent *opponent, int offset, float value)
{
    memcpy(opponent->params + offset, &value, sizeof value);
}

void opponent_init(Opponent *opponent, uint8_t side)
{
    memset(opponent, 0, sizeof *opponent);
    opponent->side = side;
    opponent->params[0] = side;
    for (int i = 0; i < OPPONENT_PURPOSES; i++) {
        put_f32(opponent, P_SPEED_WEIGHT + i * 4, 1.0f);
        put_f32(opponent, P_HP_WEIGHT + i * 4, 1.0f);
        put_f32(opponent, P_FIRE_POWER_WEIGHT + i * 4, 1.0f);
        opponent->params[P_MORALE + i] = 100;
    }
    for (int i = 0; i < 9; i++) put_i32(opponent, P_CASH_STASH + i * 4, 1800);
    for (int i = 0; i < 100; i++) {
        put_f32(opponent, P_BUILDING_REPAIR_VALUE + i * 4, 0.66f);
        put_i32(opponent, P_TIME_BEFORE_REBUILDING + i * 4, 850);
        put_f32(opponent, P_BUILD_RATIO + i * 4, 1.0f);
        put_i32(opponent, P_MAX_BUILDINGS + i * 4, 1);
        put_f32(opponent, P_ATTACK_BUILDING_PRIORITY + i * 4, 1.0f);
        put_f32(opponent, P_DEFEND_BUILDING_PRIORITY + i * 4, 1.0f);
    }
    for (int i = 0; i < 60; i++) {
        put_f32(opponent, P_UNIT_BUILD_PRIORITY + i * 4, 1.0f);
        put_f32(opponent, P_UNIT_REPAIR_VALUE + i * 4, 0.5f);
    }
    put_i32(opponent, P_UNIT_BUILD_RATE, 1000);
    opponent->params[P_AIRLIFT_PERCENTAGE] = 25;
    put_i32(opponent, P_FIRST_ATTACK_DELAY, 6000);
    put_i32(opponent, P_TIME_BETWEEN_ATTACKS, 5000);
    put_i32(opponent, P_BUILDING_REPAIR_TICKS, 8);
    put_i32(opponent, P_UNIT_REPAIR_TICKS, 32);
    put_i32(opponent, P_PROTECT_TICKS, 4);
    put_i32(opponent, P_DEFEND_TICKS, 25);
    put_i32(opponent, P_BASE_DEFENCE_RADIUS, 64);
    opponent->params[P_ATTACK_BUILDING_STRENGTH] = 15;
    opponent->params[P_PROTECT_STRENGTH] = 15;
    opponent->params[P_DEFEND_STRENGTH] = 15;
    opponent->params[P_GUARD_PERCENT] = 15;
    opponent->params[P_MAX_ATTACK_UNIT_GROUPS] = 2;
    opponent->params[P_MAX_ATTACK_BUILDING_GROUPS] = 2;
    opponent->params[0xf43] = 2;
    opponent->params[0xf44] = 2;
    opponent->params[P_MAX_GUARD_GROUPS] = 2;
    opponent->params[P_ATTACK_CHANCE] = 10;
    opponent->params[P_MIN_MORALE] = 25;
    opponent->params[P_HARVESTERS_PER_REFINERY] = 2;
    opponent->params[P_CARRYALLS_PER_REFINERY] = 1;
    opponent->params[P_ATTACK_BUILDING_RANDOM] = 50;
    opponent->params[P_BUILD_UNIT_RANDOM] = 50;
    opponent->params[P_TIMING_RANDOM] = 25;
    opponent->params[P_GROUP_SIZE_RANDOM] = 20;
    put_i32(opponent, P_SQUISH_RANGE, 9);
    put_i32(opponent, P_GUARD_GROUP_SIZE, 1000);
    put_i32(opponent, P_EMERGENCY_BUILD_RATE, 1);
    opponent->params[P_UPGRADE_BUILDINGS] = 1;
    opponent->params[P_REBUILD_BUILDINGS] = 1;
    opponent->params[P_SQUISH_INFANTRY] = 1;
    opponent->params[P_REPAIR_UNITS] = 1;
    opponent->params[P_FREE_PERCENTAGE] = 0;
    opponent->base_group = NO_GROUP;
    opponent->guard_group = NO_GROUP;
    opponent->base_area = NO_GROUP;
    opponent->cached_target_side = NO_SIDE;
    opponent->pending_template = -1;
    opponent->repair_pad_type = -1;
}

void opponent_load_parameters(Opponent *opponent, const MissionFile *mission)
{
    memcpy(opponent->params, mission->opponent[opponent->side], OPPONENT_RECORD_SIZE);
    opponent->active = opponent->params[1] != 0;
}

/* ---- helpers ---- */

static Side *own_side(World *world, const Opponent *opponent)
{
    return &world->sides[opponent->side];
}

/* The spread GetBestBuilding (0x402690) applies to the attack priorities;
   that routine is not yet matched with the original (docs/KNOWN-DIFFERENCES.md). */
static int percent_random(World *world, int value, int percent)
{
    if (percent <= 0) return value;
    int spread = value * percent / 100;
    return value - spread + (spread > 0 ? rng_next(&world->rng) % (2 * spread + 1) : 0);
}

/* 0.01 as the float constant 0x4bb37c, which the spreads below multiply by. */
#define ONE_PERCENT ((double)0.01f)

/* The random offset k = R - rand % 2R of a spread percentage R (spec 9.1).
   R = 0 divides by zero in the original (docs/KNOWN-DIFFERENCES.md); here
   no number is drawn and the offset is 0. */
static int32_t spread_offset(World *world, int spread)
{
    if (spread == 0) return 0;
    return (int32_t)((uint32_t)spread - rng_next(&world->rng) % ((uint32_t)spread * 2u));
}

/* value x (k x 0.01 + 1), truncated: the attack timer reload (0x40342f)
   and the strength of a splinter group (0x403559). */
static int32_t spread_around(World *world, int32_t value, int spread)
{
    if (spread == 0) return value;
    double factor = (double)spread_offset(world, spread) * ONE_PERCENT + 1.0;
    return (int32_t)(factor * (double)value);
}

/* (100 + k) x 0.01 x value, truncated: the delays of ActivateAI (0x401dfe, 0x401e58). */
static int32_t spread_activation(World *world, int32_t value, int spread)
{
    if (spread == 0) return value;
    double factor = (double)(100 + spread_offset(world, spread)) * ONE_PERCENT;
    return (int32_t)(factor * (double)value);
}

static bool hostile_to(const World *world, const Opponent *opponent, int side)
{
    return side != opponent->side && world->diplomacy[opponent->side][side] == 1 && world->sides[side].active;
}

/* GetUnitStrength (0x403650): the template's hit points and its speed
   (whole part) weighted for the purpose, each product truncated on its
   own; a dying unit counts 0. Damage does not lower it. */
static int32_t unit_strength(const World *world, const Opponent *opponent, const Unit *unit, int purpose)
{
    if (unit->state == UNIT_STATE_DYING) return 0;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    float hp_weight = opponent_param_f32(opponent, P_HP_WEIGHT + purpose * 4);
    float speed_weight = opponent_param_f32(opponent, P_SPEED_WEIGHT + purpose * 4);
    int32_t hit_points = (int32_t)((double)template->hit_points * hp_weight);
    int32_t speed = (int32_t)((double)((uint32_t)template->speed >> 16) * speed_weight);
    return hit_points + speed;
}

/* GetGroupStrength (0x402e20): the strength of the group's units for `purpose`. */
static int32_t group_strength_for(World *world, const Opponent *opponent, int group, int purpose)
{
    Side *side = own_side(world, opponent);
    int32_t total = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == group) total += unit_strength(world, opponent, unit, purpose);
    }
    return total;
}

static int32_t group_strength(World *world, const Opponent *opponent, int group)
{
    return group_strength_for(world, opponent, group, opponent->groups[group].purpose);
}

static int group_unit_count(World *world, const Opponent *opponent, int group)
{
    Side *side = own_side(world, opponent);
    int count = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == group && unit->state != UNIT_STATE_DYING) count++;
    }
    return count;
}

static int free_group(const Opponent *opponent)
{
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        if (!opponent->groups[g].active) return g;
    }
    return -1;
}

static void group_reset(OpponentGroup *group, int purpose)
{
    memset(group, 0, sizeof *group);
    group->purpose = (uint8_t)purpose;
    group->target_index = NO_OBJECT;
    group->target_side = NO_SIDE;
    group->defend_area = NO_GROUP;
    group->active = true;
}

/* Queue an order with every unit of a group (the generators 0x440df0 ..). */
static void group_order(World *world, const Opponent *opponent, int group, int type, int tile_x, int tile_y,
                        int target_side, uint16_t target_index)
{
    Side *side = own_side(world, opponent);
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = opponent->side;
    order.tile_x = (uint16_t)tile_x;
    order.tile_y = (uint16_t)tile_y;
    order.target_side = (uint8_t)target_side;
    order.target_index = target_index;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && order.count < ORDER_MAX_ENTRIES; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == group && unit->state != UNIT_STATE_DYING) order.list[order.count++] = (int16_t)i;
    }
    if (order.count > 0) orders_queue(world, &order);
}

static void unit_order(World *world, const Opponent *opponent, uint16_t unit, int type, int tile_x, int tile_y,
                       int target_side, uint16_t target_index)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = opponent->side;
    order.tile_x = (uint16_t)tile_x;
    order.tile_y = (uint16_t)tile_y;
    order.target_side = (uint8_t)target_side;
    order.target_index = target_index;
    order.count = 1;
    order.list[0] = (int16_t)unit;
    orders_queue(world, &order);
}

static void parameter_order(World *world, const Opponent *opponent, int type, int parameter, int x, int y)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = opponent->side;
    order.count = 1;
    order.list[0] = (int16_t)parameter;
    order.building_x = (uint8_t)x;
    order.building_y = (uint8_t)y;
    orders_queue(world, &order);
}

/* GetBestBasePosition (0x404c60): the primary construction yard, else the remembered spot. */
static void base_position(World *world, Opponent *opponent, int *x, int *y)
{
    Side *side = own_side(world, opponent);
    uint16_t yard = side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)];
    if (yard != NO_OBJECT) {
        const Building *building = &side_object(side, yard)->as.building;
        opponent->remembered_x = building->origin_x + 1;
        opponent->remembered_y = building->origin_y + 1;
    }
    *x = opponent->remembered_x;
    *y = opponent->remembered_y;
}

/* The side's base box (side + 0x262e8..): the bounding box of its buildings. */
static void base_box(World *world, const Opponent *opponent, int *x1, int *y1, int *x2, int *y2)
{
    Side *side = own_side(world, opponent);
    *x1 = world->map.width; *y1 = world->map.height; *x2 = 0; *y2 = 0;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        if (building->origin_x < *x1) *x1 = building->origin_x;
        if (building->origin_y < *y1) *y1 = building->origin_y;
        if (building->far_x > *x2) *x2 = building->far_x;
        if (building->far_y > *y2) *y2 = building->far_y;
    }
    if (*x2 < *x1) { *x1 = *x2 = opponent->base_x; *y1 = *y2 = opponent->base_y; }
}

/* GetAveragePositionOfGroup. */
static bool group_average(World *world, const Opponent *opponent, int group, int *x, int *y)
{
    Side *side = own_side(world, opponent);
    int sum_x = 0, sum_y = 0, count = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != group || unit->state == UNIT_STATE_DYING) continue;
        sum_x += unit->tile_x;
        sum_y += unit->tile_y;
        count++;
    }
    if (count == 0) return false;
    *x = sum_x / count;
    *y = sum_y / count;
    return true;
}

/* GetNearestHostileThing (0x4071e0). */
static bool nearest_hostile(World *world, const Opponent *opponent, int *x, int *y, uint16_t *index, int *side_out,
                            ObjectKind *kind)
{
    const Templates *templates = &world->data->templates;
    int scenery_type = templates->special_ids[SPECIAL_ID_SCENERY_TYPE];
    int64_t best = INT64_MAX;
    bool found = false;
    *kind = OBJECT_FREE;
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (!hostile_to(world, opponent, s)) continue;
        Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
            const Building *building = &side_object(side, i)->as.building;
            const BuildingTemplate *template = &templates->buildings[building->template_index];
            if (building->state == BUILDING_STATE_DYING || template->kind == BUILDING_KIND_WALL || template->type_id == scenery_type) continue;
            int64_t dx = building->origin_x - *x, dy = building->origin_y - *y;
            if (dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                *index = i; *side_out = s; *kind = OBJECT_BUILDING; found = true;
            }
        }
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            const Unit *unit = &side_object(side, i)->as.unit;
            if (unit->state == UNIT_STATE_DYING || (unit->flags & (UNIT_CONSUMED | UNIT_CARRIED | UNIT_AIR | UNIT_HIDDEN))) continue;
            if (templates->units[unit->template_index].special_kind == KIND_SANDWORM) continue;
            int64_t dx = unit->tile_x - *x, dy = unit->tile_y - *y;
            if (dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                *index = i; *side_out = s; *kind = OBJECT_UNIT; found = true;
            }
        }
    }
    if (found && *kind == OBJECT_UNIT) {
        const Unit *unit = &side_object(&world->sides[*side_out], *index)->as.unit;
        *x = unit->tile_x;
        *y = unit->tile_y;
    }
    return found;
}

/* GetBestBuilding (0x402690): priority with a random spread plus a distance bonus. */
static uint16_t best_building(World *world, const Opponent *opponent, int target_side, int x, int y, float weight)
{
    Side *side = &world->sides[target_side];
    const Templates *templates = &world->data->templates;
    float best = -1.0f;
    uint16_t best_index = NO_OBJECT;
    int random_percent = opponent_param_u8(opponent, P_ATTACK_BUILDING_RANDOM);
    int max_distance = world->map.width + world->map.height;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        if (building->state == BUILDING_STATE_DYING || template->kind == BUILDING_KIND_WALL || template->kind == BUILDING_KIND_CONCRETE) continue;
        float priority = opponent_param_f32(opponent, P_ATTACK_BUILDING_PRIORITY + building->template_index * 4);
        priority = (float)percent_random(world, (int)(priority * 100.0f), random_percent) / 100.0f;
        int distance = abs(building->origin_x - x) + abs(building->origin_y - y);
        float score = priority + (float)(max_distance - distance) * weight * 0.0f;   /* +0xf64 reads as ~0 (spec 9.5 quirk) */
        if (score > best) {
            best = score;
            best_index = i;
        }
    }
    return best_index;
}

/* RecalculateSideToAttack (0x403930) with the 25-call cache of GetBestSideToAttack. */
static int best_side_to_attack(World *world, Opponent *opponent)
{
    if (opponent->cached_target_side != NO_SIDE && opponent->cached_target_age++ < 25
        && hostile_to(world, opponent, opponent->cached_target_side)) {
        return opponent->cached_target_side;
    }
    int best_side = -1;
    int64_t best_score = -1;
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (!hostile_to(world, opponent, s)) continue;
        const Side *side = &world->sides[s];
        int64_t score = side->lists[OBJECT_BUILDING].count + 3 * side->lists[OBJECT_UNIT].count;
        int bx = 0, by = 0, ox = opponent->base_x, oy = opponent->base_y;
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            bx = side_object_const(side, i)->as.building.origin_x;
            by = side_object_const(side, i)->as.building.origin_y;
            break;
        }
        int distance = (abs(bx - ox) + abs(by - oy)) / 128 + 1;
        score = score * (80 + rng_next(&world->rng) % 40) / 100 / distance;
        if (s == world->local_side) score *= 4;
        if (score > best_score) {
            best_score = score;
            best_side = s;
        }
    }
    opponent->cached_target_side = (uint8_t)(best_side < 0 ? NO_SIDE : best_side);
    opponent->cached_target_age = 0;
    return best_side;
}

/* CreateSplinterGroup (0x403540): base-group units move into
   `destination` until their strength - weighted for the destination's
   current purpose - reaches `strength` spread by GroupSizeRandomPercentage.
   Units moving to a tile (state 8), harvesters and carryalls stay. The
   destination becomes active and forming with that strength even when
   nothing moved; the strength moved is returned. */
static int32_t splinter_into(World *world, Opponent *opponent, int source, int destination, int32_t strength)
{
    uint32_t wanted = (uint32_t)spread_around(world, strength, opponent_param_u8(opponent, P_GROUP_SIZE_RANDOM));
    OpponentGroup *record = &opponent->groups[destination];
    int purpose = record->purpose < OPPONENT_PURPOSES ? record->purpose : 0;
    Side *side = own_side(world, opponent);
    uint32_t moved = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && moved < wanted; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != source || unit->state == UNIT_STATE_MOVE_TO_TILE) continue;
        int kind = world->data->templates.units[unit->template_index].special_kind;
        if (kind == KIND_HARVESTER || kind == KIND_CARRYALL) continue;
        unit->group = (uint8_t)destination;
        moved += (uint32_t)unit_strength(world, opponent, unit, purpose);
    }
    record->strength = (int32_t)moved;
    record->initial_strength = (int32_t)moved;
    record->passes = 0;
    record->active = true;
    record->stage = STAGE_FORMING;
    return (int32_t)moved;
}

/* A splinter group with a fresh record of `purpose` in the first free
   group, as DoProtection and the oversize split of MonitorGroups use it
   here (those callers are not yet matched with the original); -1 when no
   group is free or nothing moved. */
static int create_splinter_group(World *world, Opponent *opponent, int source, int purpose, int32_t strength)
{
    int destination = free_group(opponent);
    if (destination < 0 || strength <= 0) return -1;
    group_reset(&opponent->groups[destination], purpose);
    if (splinter_into(world, opponent, source, destination, strength) == 0) {
        opponent->groups[destination].active = false;
        return -1;
    }
    return destination;
}

/* ReturnToBase (0x404e20). */
static void return_to_base(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    int x, y;
    base_position(world, opponent, &x, &y);
    record->purpose = PURPOSE_RETURNING;
    record->stage = STAGE_AT_BASE;
    record->point_x = (uint8_t)x;
    record->point_y = (uint8_t)y;
    record->target_index = NO_OBJECT;
    group_order(world, opponent, group, ORDER_MOVE, x, y, 0, NO_OBJECT);
}

/* AttackObject (0x406af0). */
static void attack_object(World *world, const Opponent *opponent, uint16_t unit_index, int target_side, uint16_t target_index,
                          ObjectKind kind)
{
    Side *side = own_side(world, opponent);
    Unit *unit = &side_object(side, unit_index)->as.unit;
    unit->attacker_side = (uint8_t)target_side;
    unit->attacker_index = target_index;
    if (kind == OBJECT_BUILDING) {
        unit_order(world, opponent, unit_index, ORDER_ATTACK_BUILDING, 0, 0, target_side, target_index);
        unit->flags |= UNIT_OPPONENT_ATTACK_ORDER;
        return;
    }
    const Unit *target = &side_object(&world->sides[target_side], target_index)->as.unit;
    if (target->flags & UNIT_AIR) return;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    const UnitTemplate *target_template = &world->data->templates.units[target->template_index];
    if (opponent_param_u8(opponent, P_SQUISH_INFANTRY) && template->crusher && target_template->infantry
        && abs(target->tile_x - unit->tile_x) + abs(target->tile_y - unit->tile_y) <= opponent_param_i32(opponent, P_SQUISH_RANGE)) {
        unit_order(world, opponent, unit_index, ORDER_MOVE, target->tile_x, target->tile_y, target_side, target_index);
    } else {
        unit_order(world, opponent, unit_index, ORDER_ATTACK_UNIT, 0, 0, target_side, target_index);
    }
    unit->flags |= UNIT_OPPONENT_ATTACK_ORDER;
}

/* AttackBestBuilding (0x4069c0): false when the side has nothing left. */
static bool attack_best_building(World *world, Opponent *opponent, int group, int target_side)
{
    OpponentGroup *record = &opponent->groups[group];
    int x, y;
    if (!group_average(world, opponent, group, &x, &y)) base_position(world, opponent, &x, &y);
    uint16_t target = target_side >= 0 ? best_building(world, opponent, target_side, x, y, 1.0f) : NO_OBJECT;
    if (target == NO_OBJECT) {
        record->purpose = PURPOSE_RAMPAGING;
        record->budget = RAMPAGE_BUDGET;
        return false;
    }
    const Building *building = &side_object(&world->sides[target_side], target)->as.building;
    record->purpose = PURPOSE_ATTACK_BUILDING;
    record->stage = STAGE_MOVING;
    record->target_side = (uint8_t)target_side;
    record->target_index = target;
    record->point_x = building->origin_x;
    record->point_y = building->origin_y;
    group_order(world, opponent, group, ORDER_ATTACK_BUILDING, 0, 0, target_side, target);
    return true;
}

/* CommenceOperation (0x406760). */
static void commence_operation(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    switch (record->purpose) {
    case PURPOSE_ATTACK_BUILDING:
    case PURPOSE_STRIKE:
    case PURPOSE_SABOTEUR:
        if (record->stage == STAGE_ADVANCING || record->stage == STAGE_WAYPOINT_REACHED) {
            group_order(world, opponent, group, ORDER_MOVE, record->point_x, record->point_y, 0, NO_OBJECT);
        } else if (record->target_index != NO_OBJECT) {
            group_order(world, opponent, group, ORDER_ATTACK_BUILDING, 0, 0, record->target_side, record->target_index);
        }
        break;
    case PURPOSE_ATTACK_UNIT:
        if (record->target_index != NO_OBJECT) {
            group_order(world, opponent, group, ORDER_ATTACK_UNIT, 0, 0, record->target_side, record->target_index);
        }
        break;
    case PURPOSE_RAMPAGING: {
        int x, y;
        if (!group_average(world, opponent, group, &x, &y)) break;
        uint16_t index;
        int target_side;
        ObjectKind kind;
        if (nearest_hostile(world, opponent, &x, &y, &index, &target_side, &kind)) {
            record->target_side = (uint8_t)target_side;
            record->target_index = index;
            group_order(world, opponent, group, kind == OBJECT_UNIT ? ORDER_ATTACK_UNIT : ORDER_ATTACK_BUILDING, 0, 0,
                        target_side, index);
        }
        break;
    }
    case PURPOSE_RETURNING: {
        int x, y;
        base_position(world, opponent, &x, &y);
        group_order(world, opponent, group, ORDER_MOVE, x, y, 0, NO_OBJECT);
        break;
    }
    default:
        break;
    }
}

/* MoraleCheck (0x404f00): true while the losses are acceptable. */
static bool morale_holds(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    record->strength = group_strength(world, opponent, group);
    int morale = opponent_param_u8(opponent, P_MORALE + record->purpose) + opponent_param_u8(opponent, P_MORALE_MODIFIER);
    return record->initial_strength - record->strength <= (int64_t)record->initial_strength * morale / 100;
}

/* 0x404d00: no unit of the group has moved recently. */
static bool group_stable(World *world, const Opponent *opponent, int group)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == group && unit->ticks_stationary < 10) return false;
    }
    return true;
}

/* DoStopStartStuff (0x406150): re-target the units of a group; true when any unit was busy. */
static bool stop_start_stuff(World *world, Opponent *opponent, int group, int divisor, bool allow_retarget)
{
    Side *side = own_side(world, opponent);
    bool busy = false;
    int jobless = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != group || unit->state == UNIT_STATE_DYING) continue;
        const UnitTemplate *template = &world->data->templates.units[unit->template_index];
        if (unit->flags & UNIT_OPPONENT_ATTACK_ORDER) {
            if (unit->target_index == NO_OBJECT) {
                unit->flags &= ~(uint32_t)UNIT_OPPONENT_ATTACK_ORDER;
            } else {
                busy = true;
                continue;
            }
        }
        bool recently_hit = unit->ticks_since_hit < 12 && unit->attacker_index != NO_OBJECT
                         && unit->attacker_side < SIDE_COUNT && hostile_to(world, opponent, unit->attacker_side)
                         && unit->state != UNIT_STATE_HUNT;
        if (recently_hit) {
            if (template->primary_weapon == 0xff) {
                int x, y;
                if (find_free_neighbour_of(world, side_object(side, i), opponent->side, &x, &y)) {
                    unit_order(world, opponent, i, ORDER_MOVE, x, y, 0, NO_OBJECT);
                }
            } else {
                GameObject *attacker = side_object(&world->sides[unit->attacker_side], unit->attacker_index);
                if (attacker->kind == OBJECT_UNIT && !(attacker->as.unit.flags & UNIT_AIR)) {
                    attack_object(world, opponent, i, unit->attacker_side, unit->attacker_index, OBJECT_UNIT);
                } else if (attacker->kind == OBJECT_BUILDING) {
                    attack_object(world, opponent, i, unit->attacker_side, unit->attacker_index, OBJECT_BUILDING);
                }
            }
            busy = true;
            continue;
        }
        if (unit->ticks_since_shot > 10 && unit->ticks_stationary > 10) {
            if (allow_retarget && template->primary_weapon != 0xff && (rng_next(&world->rng) % divisor) == (i % divisor)) {
                /* FindMostAppropriateTarget: a busy comrade's target */
                for (uint16_t j = side_first(side, OBJECT_UNIT); j != NO_OBJECT; j = side_object(side, j)->next) {
                    const Unit *other = &side_object(side, j)->as.unit;
                    if (other->group != group || other->target_index == NO_OBJECT || other->target_side == opponent->side) continue;
                    int dx = other->tile_x - unit->tile_x, dy = other->tile_y - unit->tile_y;
                    if (dx * dx + dy * dy > 0xfff) continue;
                    GameObject *target = side_object(&world->sides[other->target_side], other->target_index);
                    if (target->kind == OBJECT_UNIT && !(target->as.unit.flags & UNIT_AIR)) {
                        attack_object(world, opponent, i, other->target_side, other->target_index, OBJECT_UNIT);
                        break;
                    }
                    if (target->kind == OBJECT_BUILDING) {
                        attack_object(world, opponent, i, other->target_side, other->target_index, OBJECT_BUILDING);
                        break;
                    }
                }
            }
            if (!(unit->flags & UNIT_OPPONENT_ATTACK_ORDER)) jobless++;
        }
    }
    if (jobless > 0) commence_operation(world, opponent, group);
    return busy;
}

/* ---- activation ---- */

static void group_new_units(World *world, Opponent *opponent, int group, bool force);

#define DEFEND_AREA_RECORD 20                       /* +0x1d54 + area * 20 */
#define BASE_AREA_REQUIRED_STRENGTH 1000            /* 0x40203c */
#define BASE_AREA_PERIOD 100                        /* 0x402059 */

/* GetInitialBuildingPositions (0x405400), skipped in practice games: every
   non-wall building of the starting base is recorded (top-left tile from
   its image position, 0x405481..0x4054e9) and MaxBuildings becomes the
   number of starting buildings of each type, so the opponent rebuilds up
   to its starting base and no further. */
static void gather_initial_buildings(World *world, Opponent *opponent)
{
    if (opponent_param_u8(opponent, P_ENABLE_PRACTICE)) return;
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    for (int type = 0; type < TYPE_COUNT; type++) put_i32(opponent, P_MAX_BUILDINGS + type * 4, 0);
    opponent->initial_count = 0;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        if (template->kind == BUILDING_KIND_WALL) continue;
        /* the original reports "Too many initial buildings" at 150 and writes on */
        if (opponent->initial_count >= OPPONENT_INITIAL_BUILDINGS) break;
        InitialBuilding *record = &opponent->initial[opponent->initial_count++];
        record->template_index = building->template_index;
        record->x = (uint8_t)((building->x / 65536) / TILE_PIXELS);
        record->y = (uint8_t)((building->y / 65536) / TILE_PIXELS - (template->height_px >> 5));
        record->index = i;
        record->alive = true;
        record->rebuild_delay = 0;
        int type = template->type_id;
        put_i32(opponent, P_MAX_BUILDINGS + type * 4, opponent_param_i32(opponent, P_MAX_BUILDINGS + type * 4) + 1);
    }
}

/* Clear the 32 group records as 0x401eda does; target sides, budgets,
   points and initial strengths keep their values. */
static void clear_groups(Opponent *opponent)
{
    for (int g = 0; g < OPPONENT_GROUPS; g++) {
        OpponentGroup *record = &opponent->groups[g];
        record->active = false;
        record->purpose = PURPOSE_NONE;
        record->strength = 0;
        record->idle_passes = 0;
        record->stage = STAGE_FORMING;
        record->flags = 0;
        record->passes = 0;
        record->target_index = NO_OBJECT;
    }
    opponent->groups[0].active = true;
}

/* DoUnitFacings (0x407760): with a construction yard, every unit of the
   side turns body and turret along the line between it and the retreat
   point (0x457310), the angle of 0x4863e0 in 32 steps. */
static void do_unit_facings(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    int point_x = 0, point_y = 0;
    building_retreat_point(world, side, &point_x, &point_y);
    if (side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)] == NO_OBJECT) return;
    int32_t pixel_x = (int32_t)((uint32_t)(uint8_t)point_x << 21), pixel_y = (int32_t)((uint32_t)(uint8_t)point_y << 21);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        int angle = trig_angle((pixel_x - unit->x) / 65536, (unit->y - pixel_y) / 65536);
        uint8_t facing = (uint8_t)(angle / 128);
        unit->facing = facing;
        unit->turret_facing = facing;
        unit->wanted_turret_facing = facing;
    }
}

/* The defend areas of the mission record (+0x1d51 count, +0x1d54 records),
   and with DefendArea (+0x1d) the side's base box appended as one more
   area with strength 1000 and period 100 (0x401fd1..0x402082). */
static void load_defend_areas(World *world, Opponent *opponent)
{
    int count = opponent_param_u8(opponent, P_DEFEND_AREA_COUNT);
    opponent->area_count = 0;
    for (int n = 0; n < count && n < OPPONENT_DEFEND_AREAS; n++) {
        int offset = P_DEFEND_AREAS + n * DEFEND_AREA_RECORD;
        DefendArea *area = &opponent->areas[n];
        area->x1 = opponent->params[offset];
        area->x2 = opponent->params[offset + 1];
        area->y1 = opponent->params[offset + 2];
        area->y2 = opponent->params[offset + 3];
        area->required_strength = opponent_param_i32(opponent, offset + 8);
        area->period = opponent_param_i32(opponent, offset + 12);
        area->third_value = opponent_param_i32(opponent, offset + 16);
        area->group = NO_GROUP;
        opponent->area_count = n + 1;
    }
    opponent->base_area = NO_GROUP;
    if (!opponent_param_u8(opponent, P_DEFEND_AREA_FLAG) || opponent->area_count >= OPPONENT_DEFEND_AREAS) return;
    int x1, y1, x2, y2;
    base_box(world, opponent, &x1, &y1, &x2, &y2);
    DefendArea *area = &opponent->areas[opponent->area_count];
    area->x1 = (uint8_t)x1; area->x2 = (uint8_t)x2; area->y1 = (uint8_t)y1; area->y2 = (uint8_t)y2;
    area->required_strength = BASE_AREA_REQUIRED_STRENGTH;
    area->period = BASE_AREA_PERIOD;
    area->third_value = -1;
    area->group = NO_GROUP;
    opponent->base_area = (uint8_t)opponent->area_count;
    opponent->area_count++;
}

/* ActivateAI (0x401d30), in the original's order: the starport price
   factor, the repair pad type, the first attack delay and the unused
   +0xf24 delay (each a random draw), the hard-difficulty build rate, the
   starting base, the Guarding group that takes the starting units in
   single-player games (with a guard order) and their facings, the empty
   Base group, the base centre and the defend areas. */
void opponent_activate(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    opponent->active = true;
    opponent->starport_factor = (float)((double)(60 + rng_next(&world->rng) % 30) * ONE_PERCENT);
    for (int i = 0; i < world->data->templates.building_count; i++) {
        if (world->data->templates.buildings[i].kind == BUILDING_KIND_REPAIR_PAD) opponent->repair_pad_type = world->data->templates.buildings[i].type_id;
    }
    int timing_random = opponent_param_u8(opponent, P_TIMING_RANDOM);
    opponent->attack_timer = spread_activation(world, opponent_param_i32(opponent, P_FIRST_ATTACK_DELAY), timing_random);
    (void)spread_activation(world, opponent_param_i32(opponent, P_UNUSED_DELAY), timing_random);   /* +0xf24, never read */
    if (world->difficulty == 2) put_i32(opponent, P_UNIT_BUILD_RATE, opponent_param_i32(opponent, P_UNIT_BUILD_RATE) * 3 / 4);
    gather_initial_buildings(world, opponent);
    clear_groups(opponent);
    int guard = free_group(opponent);
    opponent->guard_group = (uint8_t)guard;
    opponent->groups[guard].purpose = PURPOSE_GUARDING;
    if (world->game_type == GAME_CAMPAIGN) group_new_units(world, opponent, guard, true);
    do_unit_facings(world, opponent);
    opponent->groups[guard].strength = group_strength_for(world, opponent, guard, PURPOSE_BASE);
    opponent->groups[guard].initial_strength = opponent->groups[guard].strength;
    opponent->groups[guard].active = true;
    int base = free_group(opponent);
    opponent->base_group = (uint8_t)base;
    opponent->groups[base].purpose = PURPOSE_BASE;
    opponent->groups[base].strength = 0;
    opponent->groups[base].initial_strength = 0;
    opponent->groups[base].active = true;
    if (opponent_param_u8(opponent, P_ENABLE_PRACTICE)) opponent->params[P_PRACTICE_CLEARED] = 0;
    building_retreat_point(world, side, &opponent->base_x, &opponent->base_y);
    opponent->params[P_GUARD_BUILDINGS] = 0;
    if (opponent_param_i32(opponent, P_GUARD_GROUP_SIZE) == 0) opponent->params[P_DEFEND_AREA_FLAG] = 0;
    load_defend_areas(world, opponent);
    /* FreePercentage (+0xf0d) would now split the guard group into group
       255, a write past the group table; not reproduced
       (docs/KNOWN-DIFFERENCES.md, awaiting decision) */
    opponent->has_sidebar = side->buildings_of_type[0] > 0;
}

/* ---- the per-tick routines ---- */

static int refinery_count(World *world, const Opponent *opponent)
{
    int type = world->data->templates.special_ids[SPECIAL_ID_REFINERY_TYPE];
    return type != 0xff ? own_side(world, opponent)->buildings_of_type[type] : 0;
}

/* FindGroupForDelivery (0x406f60): the Deploying group whose stage holds
   the delivery slot (the last such one), else the first free group, which
   is then set up for it; -1 when every group is taken. */
static int find_group_for_delivery(Opponent *opponent, int slot)
{
    int found = -1;
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        const OpponentGroup *record = &opponent->groups[g];
        if (!record->active && found < 0) found = g;
        if (record->active && record->purpose == PURPOSE_DEPLOYING && record->stage == slot) found = g;
    }
    if (found < 0) return -1;
    OpponentGroup *record = &opponent->groups[found];
    if (!record->active) {
        record->active = true;
        record->stage = (uint8_t)slot;
        record->purpose = PURPOSE_DEPLOYING;
        record->strength = 100;
        record->target_index = NO_OBJECT;
    }
    return found;
}

void opponent_delivery_landed(World *world, int side, int slot)
{
    Opponent *opponent = &world->opponents[side];
    if (!opponent->active || slot < 0 || slot >= DELIVERY_SLOTS) return;
    int group = find_group_for_delivery(opponent, slot);
    if (group < 0) return;
    opponent->groups[group].flags |= GROUP_DELIVERY_LANDED;
    opponent->groups[group].delivery_action = world->sides[side].deliveries[slot].action;
}

/* MergeGroups (0x4081f0): the units of `from` join `into`, `from` is freed. */
static void merge_groups(World *world, Opponent *opponent, int from, int into)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == from) unit->group = (uint8_t)into;
    }
    opponent->groups[from].active = false;
}

/* SetGroupToGuard (0x404f70 -> SetUnitToGuard 0x406980): each living unit
   of the group guards where it stands (order 24). */
static void set_group_to_guard(World *world, Opponent *opponent, int group)
{
    group_order(world, opponent, group, ORDER_GUARD, 0, 0, 0, NO_OBJECT);
}

/* Turn a group into a Rampaging one with the full budget (0x4031e9 / 0x40336c). */
static void make_rampaging(OpponentGroup *record)
{
    record->purpose = PURPOSE_RAMPAGING;
    record->budget = RAMPAGE_BUDGET;
    record->stage = STAGE_IDLE;
    record->active = true;
    record->passes = 0;
    record->target_index = NO_OBJECT;
}

/* The special infantry raid of DoSaboteur (0x4093e0) and DoFremen
   (0x409560): the gathered units become a group that goes for the best
   building of the side to attack; with no building to go for they join the
   base group. */
static void send_raid(World *world, Opponent *opponent, int group, int purpose)
{
    int target_side = best_side_to_attack(world, opponent);
    int x, y;
    if (!group_average(world, opponent, group, &x, &y)) base_position(world, opponent, &x, &y);
    uint16_t target = target_side >= 0 ? best_building(world, opponent, target_side, x, y, 0.25f) : NO_OBJECT;
    if (target == NO_OBJECT) {
        merge_groups(world, opponent, group, opponent->base_group);
        return;
    }
    const Building *building = &side_object(&world->sides[target_side], target)->as.building;
    OpponentGroup *record = &opponent->groups[group];
    record->purpose = (uint8_t)purpose;
    record->target_index = target;
    record->target_side = (uint8_t)target_side;
    record->point_x = (uint8_t)((building->x >> 16) / TILE_PIXELS);
    record->point_y = (uint8_t)((building->y >> 16) / TILE_PIXELS);
    record->stage = STAGE_MOVING;
    record->idle_passes = 0;
    record->active = true;
    record->strength = purpose == PURPOSE_SABOTEUR ? 100 : group_strength(world, opponent, group);
    commence_operation(world, opponent, group);
}

/* DoSaboteur (0x4093e0): one ungrouped saboteur with a full stealth meter
   forms a Saboteur group (purpose 18). */
static void do_saboteur(World *world, Opponent *opponent, bool force)
{
    if (force) return;
    int group = free_group(opponent);
    if (group < 0) return;
    Side *side = own_side(world, opponent);
    bool found = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && !found; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != NO_GROUP || world->data->templates.units[unit->template_index].special_kind != KIND_SABOTEUR) continue;
        if (unit->cargo < SABOTEUR_STEALTH_FULL) continue;
        unit->group = (uint8_t)group;
        found = true;
    }
    if (found) send_raid(world, opponent, group, PURPOSE_SABOTEUR);
}

/* DoFremen (0x409560): every ungrouped Fremen forms one attack group. */
static void do_fremen(World *world, Opponent *opponent, bool force)
{
    if (force) return;
    int group = free_group(opponent);
    if (group < 0) return;
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == NO_GROUP && world->data->templates.units[unit->template_index].special_kind == KIND_FREMEN) {
            unit->group = (uint8_t)group;
        }
    }
    send_raid(world, opponent, group, PURPOSE_ATTACK_BUILDING);
}

/* GroupNewUnits (0x402ec0), on the side's own 32nd of the ticks or when
   forced: ungrouped units find a group.
   - Under berserk every ungrouped unit joins the first free group, which
     then rampages.
   - Otherwise harvesters, carryalls, MCVs and aircraft stay out; saboteurs
     and Fremen are counted for DoSaboteur / DoFremen; units still leaving
     a factory, carried, stepping aside or mid-step wait for the next pass;
     a deviated unit gets a Rampaging group of its own (a Devastator may
     blow itself up); a fresh frigate delivery joins `group`, a fresh
     reinforcement the Deploying group of its delivery; everything else
     joins `group` and is told to guard where it stands (order 24).
   - With nobody waiting, a Deploying group whose carrier has landed
     starts its delivery action. */
static void group_new_units(World *world, Opponent *opponent, int group, bool force)
{
    if (!force && (world->ticks & 31) != opponent->side) return;
    int berserk_group = free_group(opponent);
    if (berserk_group < 0) return;
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    int berserk = opponent_param_u8(opponent, P_BESERK);
    int pending = 0, saboteurs = 0, fremen = 0;
    uint16_t last = NO_OBJECT;
    Order guard;
    memset(&guard, 0, sizeof guard);
    guard.type = ORDER_GUARD;
    guard.side = opponent->side;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        Unit *unit = &object->as.unit;
        last = i;
        if (berserk > 2) continue;
        if (unit->group != NO_GROUP && !opponent->groups[unit->group].active) unit->group = NO_GROUP;
        if (unit->group != NO_GROUP || (unit->flags & (UNIT_AIR | UNIT_DELIVERY_FLIGHT))) continue;
        int kind = templates->units[unit->template_index].special_kind;
        if (berserk != 0) {
            if (unit->steps_left > 0) continue;
            unit->group = (uint8_t)berserk_group;
            if (unit->state == UNIT_STATE_HUNT) unit_set_state(world, object, UNIT_STATE_IDLE);
            pending++;
            continue;
        }
        if (kind == KIND_HARVESTER || kind == KIND_CARRYALL || kind == KIND_MCV) continue;
        if (kind == KIND_SABOTEUR) { saboteurs++; continue; }
        if (kind == KIND_FREMEN) { fremen++; continue; }
        if (unit->state == UNIT_STATE_MOVE_TO_TILE || unit->state == 20 || unit->state == UNIT_STATE_STEP_ASIDE
            || unit->steps_left > 0) {
            pending++;
            continue;
        }
        if (unit->flags & (UNIT_RETURNED_FROM_DEVIATION | UNIT_DEVIATED)) {
            int own = free_group(opponent);
            if (own < 0) continue;
            unit->group = (uint8_t)own;
            OpponentGroup *record = &opponent->groups[own];
            group_reset(record, PURPOSE_RAMPAGING);
            record->budget = 2;
            record->stage = STAGE_IDLE;
            record->strength = group_strength(world, opponent, own);
            unit->flags &= ~(uint32_t)UNIT_RETURNED_FROM_DEVIATION;
            if (kind == KIND_DEVASTATOR && (rng_next(&world->rng) & 1)) {
                unit_order(world, opponent, i, ORDER_SPECIAL_ACTION, unit->tile_x, unit->tile_y, 0, NO_OBJECT);
            }
            continue;
        }
        if (unit->flags & UNIT_FRESH_DELIVERY) {
            unit->flags &= ~(uint32_t)UNIT_FRESH_DELIVERY;
            int slot = unit->deviation_timer;    /* +0x2e: the delivery slot */
            int deployed = slot < DELIVERY_SLOTS && side->deliveries[slot].kind != DELIVERY_FRIGATE
                         ? find_group_for_delivery(opponent, slot) : -1;
            if (deployed < 0) {
                unit->group = (uint8_t)group;
            } else {
                unit->group = (uint8_t)deployed;
                opponent->groups[deployed].flags |= GROUP_DELIVERY;
            }
            continue;
        }
        unit->group = (uint8_t)group;
        if (unit->state == UNIT_STATE_DYING) continue;
        if (guard.count < ORDER_MAX_ENTRIES) guard.list[guard.count++] = (int16_t)i;
    }
    opponent->groups[group].strength = group_strength(world, opponent, group);
    int landed = -1;
    if (pending == 0) {
        for (int g = 1; g < OPPONENT_GROUPS && landed < 0; g++) {
            if (opponent->groups[g].flags & GROUP_DELIVERY_LANDED) {
                opponent->groups[g].flags &= ~(uint32_t)GROUP_DELIVERY_LANDED;
                landed = g;
            }
        }
    }
    if (landed >= 0) {
        OpponentGroup *record = &opponent->groups[landed];
        switch (record->delivery_action) {
        case 0: set_group_to_guard(world, opponent, landed); break;
        case 1:
            if (last != NO_OBJECT) {
                const Unit *unit = &side_object(side, last)->as.unit;
                record->point_x = (uint8_t)((unit->x >> 16) / TILE_PIXELS);
                record->point_y = (uint8_t)((unit->y >> 16) / TILE_PIXELS);
                record->target_side = 0;
                make_rampaging(record);
            }
            break;
        case 2: return_to_base(world, opponent, landed); break;
        default: break;
        }
        commence_operation(world, opponent, landed);
    }
    if (berserk == 1 && pending > 0) {
        OpponentGroup *record = &opponent->groups[berserk_group];
        make_rampaging(record);
        record->strength = group_strength(world, opponent, berserk_group);
        commence_operation(world, opponent, berserk_group);
    }
    if (fremen >= 5 && berserk == 0) do_fremen(world, opponent, force);
    if (saboteurs > 0 && berserk == 0) do_saboteur(world, opponent, force);
    if (guard.count > 0) orders_queue(world, &guard);
}

/* 0x40a330, on the side's own eighth of the ticks in practice games: a
   computer side that has lost too much goes berserk (record +0x1e) - no
   refinery, no construction yard (nor an MCV) and little money; or no
   factory and no yard; or little money and no refinery or no harvester. */
static void berserk_check(World *world, Opponent *opponent)
{
    if ((world->ticks & 7) != opponent->side) return;
    if (opponent_param_u8(opponent, P_BESERK) != 0 || opponent_param_u8(opponent, P_ENABLE_PRACTICE) == 0) return;
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    bool no_refinery = refinery_count(world, opponent) == 0;
    bool no_harvesters = side->live_harvesters == 0;
    int mcv = templates->special_ids[SPECIAL_ID_MCV_TYPE];    /* read as a template index here (0x40a3b0) */
    bool no_yard = side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)] == NO_OBJECT
                && (mcv == 0xff || side->live_units_per_template[mcv] == 0);
    static const int FACTORIES[7] = {BUILDING_KIND_STARPORT, BUILDING_KIND_LIGHT_FACTORY, BUILDING_KIND_HEAVY_FACTORY,
                                     BUILDING_KIND_BARRACKS, BUILDING_KIND_PALACE_A, BUILDING_KIND_PALACE_B,
                                     BUILDING_KIND_PALACE_C};
    bool no_factory = true;
    for (int k = 0; k < 7; k++) {
        if (side->primary[building_primary_slot(FACTORIES[k])] != NO_OBJECT) no_factory = false;
    }
    bool poor = credits_total(side) < 400;
    if ((no_refinery && no_yard && poor) || (no_factory && no_yard) || (poor && (no_harvesters || no_refinery))) {
        opponent->params[P_BESERK] = 1;
    }
}

/* 0x402224: a berserk side sells each of its buildings (walls excepted)
   with chance 1/32 a tick, and the group of the tick rampages. */
static void berserk_tick(World *world, Opponent *opponent)
{
    int berserk = opponent_param_u8(opponent, P_BESERK);
    if (berserk != 1 && berserk != 2) return;
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION | BUILDING_OPPONENT_SOLD)) continue;
        if ((rng_next(&world->rng) & 0x1f) != 0) continue;
        if (templates->buildings[building->template_index].kind == BUILDING_KIND_WALL) continue;
        building_sell(world, side, side_object(side, i));
        building->flags |= BUILDING_OPPONENT_SOLD;
    }
    int g = (int)(world->ticks & 0x1f);
    OpponentGroup *record = &opponent->groups[g];
    if (record->purpose == PURPOSE_RAMPAGING || !record->active) return;
    int x, y;
    bool placed = group_average(world, opponent, g, &x, &y);
    record->target_side = 0;
    make_rampaging(record);
    if (placed) {
        record->point_x = (uint8_t)x;
        record->point_y = (uint8_t)y;
    }
}

/* DoMCVs (0x408c20, every 64 ticks): deploy idle MCVs, walking to a free spot first. */
static void do_mcvs(World *world, Opponent *opponent)
{
    if ((world->ticks & 63) != 0) return;
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (world->data->templates.units[unit->template_index].special_kind != KIND_MCV) continue;
        if (unit->state != UNIT_STATE_IDLE && unit->state != UNIT_STATE_HUNT) continue;
        if (building_mcv_area_free(world, unit->tile_x, unit->tile_y)) {
            unit_order(world, opponent, i, ORDER_SPECIAL_ACTION, unit->tile_x, unit->tile_y, 0, NO_OBJECT);
            continue;
        }
        /* DealWithMCV: a spiral outwards for a deployable spot (west first) */
        static const int DX[4] = {-1, 0, 1, 0};
        static const int DY[4] = {0, 1, 0, -1};
        int x = unit->tile_x, y = unit->tile_y, leg = 1, direction = 0;
        bool sent = false;
        for (int ring = 0; ring < 28 && !sent; ring++) {
            for (int step = 0; step < leg && !sent; step++) {
                x += DX[direction];
                y += DY[direction];
                if (x < 2 || y < 2 || x >= world->map.width - 2 || y >= world->map.height - 2) continue;
                if (building_mcv_area_free(world, x, y)) {
                    unit_order(world, opponent, i, ORDER_MOVE, x, y, 0, NO_OBJECT);
                    sent = true;
                }
            }
            if (direction == 1 || direction == 3) leg++;
            direction = (direction + 1) & 3;
        }
    }
}

/* DoRepairs (0x4029e0): the repair flag on damaged real buildings. */
static void do_repairs(World *world, Opponent *opponent)
{
    int ticks = opponent_param_i32(opponent, P_BUILDING_REPAIR_TICKS);
    if (ticks <= 0 || world->ticks % (uint32_t)ticks != 0) return;
    Side *side = own_side(world, opponent);
    if (credits_total(side) <= 10) return;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
        if (!(template->initial_flags & BUILDING_REAL) || (building->flags & BUILDING_REPAIR_ON)) continue;
        float value = opponent_param_f32(opponent, P_BUILDING_REPAIR_VALUE + building->template_index * 4);
        if (building->hit_points < template->hit_points * value) building->flags |= BUILDING_REPAIR_ON;
    }
}


/* ---- DoProtection and DoSpecialWeapons (9.6) ---- */

static int groups_with_purpose(const Opponent *opponent, int purpose)
{
    int count = 0;
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        if (opponent->groups[g].active && opponent->groups[g].purpose == purpose) count++;
    }
    return count;
}

/* DoProtection (0x402b50): a ProtectUnit template hit within ProtectTicks
   is flagged once; with probability AirliftPercentage a carryall lifts it
   home, otherwise (or with AirliftAndAttack as well) a splinter group of
   ProtectStrength percent of the base goes rampaging at its tile. */
static void do_protection(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    int protect_ticks = opponent_param_i32(opponent, P_PROTECT_TICKS);
    if (protect_ticks <= 0) return;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        Unit *unit = &object->as.unit;
        if ((int)(world->ticks % (uint32_t)protect_ticks) != (int)(i % (uint16_t)protect_ticks)) continue;
        if (opponent_param_u8(opponent, P_PROTECT_UNIT + unit->template_index) == 0) continue;
        if (groups_with_purpose(opponent, PURPOSE_PROTECT) >= opponent_param_u8(opponent, P_MAX_PROTECT_GROUPS)) return;
        if (unit->ticks_since_hit >= protect_ticks) continue;
        if ((unit->flags & UNIT_PROTECTION_DONE) || unit->state == UNIT_STATE_WAIT_CARRYALL) continue;
        unit->flags |= UNIT_PROTECTION_DONE;
        bool airlifted = false;
        if (rng_next(&world->rng) % 100 <= opponent_param_u8(opponent, P_AIRLIFT_PERCENTAGE)) {
            int x, y;
            base_position(world, opponent, &x, &y);
            unit->destination_x = (uint8_t)x;
            unit->destination_y = (uint8_t)y;
            airlifted = transport_request(world, side, object, unit->state);
        }
        if (airlifted && opponent_param_u8(opponent, P_AIRLIFT_AND_ATTACK) == 0) continue;
        int group = create_splinter_group(world, opponent, opponent->base_group, PURPOSE_RAMPAGING,
                                          group_strength(world, opponent, opponent->base_group) *
                                              opponent_param_u8(opponent, P_PROTECT_STRENGTH) / 100);
        if (group < 0) continue;
        OpponentGroup *record = &opponent->groups[group];
        record->budget = RAMPAGE_BUDGET;
        record->stage = STAGE_IDLE;
        record->target_index = NO_OBJECT;
        record->point_x = unit->tile_x;
        record->point_y = unit->tile_y;
    }
}

/* ItemReady (0x409210): the unit queue slot of a special kind that is complete; -1 when none. */
static int item_ready(const World *world, const Side *side, int kind)
{
    const Templates *templates = &world->data->templates;
    bool buildable = false;
    for (int t = 0; t < TYPE_COUNT; t++) {
        int template_index = side->buildable_unit[t];
        if (template_index >= 0 && templates->units[template_index].special_kind == kind) buildable = true;
    }
    if (!buildable) return -1;
    int slot = -1;
    for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) {
        int type = side->unit_queue[q].type;
        if (type >= 0 && templates->units[type].special_kind == kind) slot = q;
    }
    if (slot < 0 || side->unit_queue[slot].progress < PROGRESS_COMPLETE) return -1;
    return slot;
}

/* GetBestTarget (0x4092e0): a random building (walls excluded)
   of the target side, else a random ground unit; the odds depend on the weapon. */
static GameObject *best_target(World *world, int target_side, int kind, int *out_x, int *out_y)
{
    if (target_side < 0) return NULL;
    Side *side = &world->sides[target_side];
    int building_odds = 5, unit_odds = 5;
    if (kind == KIND_ORNITHOPTER) { building_odds = 10; unit_odds = 5; }
    if (kind == KIND_DEATH_HAND) { building_odds = 15; unit_odds = 1; }
    const Templates *templates = &world->data->templates;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        if (templates->buildings[object->as.building.template_index].kind == BUILDING_KIND_WALL) continue;
        if ((rng_next(&world->rng) & 0x7f) < building_odds) {
            *out_x = object->as.building.origin_x;
            *out_y = object->as.building.origin_y;
            return object;
        }
    }
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        Unit *unit = &object->as.unit;
        if ((rng_next(&world->rng) & 0x7f) >= unit_odds) continue;
        if (unit->flags & (UNIT_AIR | UNIT_CARRIED | UNIT_CONSUMED)) continue;
        if (templates->units[unit->template_index].special_kind == KIND_SANDWORM) continue;
        *out_x = unit->tile_x;
        *out_y = unit->tile_y;
        return object;
    }
    return NULL;
}

/* Phase 0 of DoSpecialWeapons: an engineer of the base group with up to
   seven random armed infantry forms a strike group against the best building. */
static void do_engineer_strike(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    Unit *engineer = NULL;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (templates->units[unit->template_index].special_kind == KIND_ENGINEER && unit->group == opponent->base_group) {
            engineer = unit;
            break;
        }
    }
    if (engineer == NULL) return;
    int group = free_group(opponent);
    if (group < 0) return;
    group_reset(&opponent->groups[group], PURPOSE_STRIKE);
    engineer->group = (uint8_t)group;
    int escorts = rng_next(&world->rng) & 7;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && escorts > 0; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        const UnitTemplate *template = &templates->units[unit->template_index];
        if (!template->infantry || unit->group != opponent->base_group || template->primary_weapon == 0xff) continue;
        unit->group = (uint8_t)group;
        escorts--;
    }
    OpponentGroup *record = &opponent->groups[group];
    record->strength = record->initial_strength = group_strength(world, opponent, group);
    int x, y;
    if (!group_average(world, opponent, group, &x, &y)) {
        return_to_base(world, opponent, group);
        return;
    }
    int target_side = best_side_to_attack(world, opponent);
    uint16_t target = target_side >= 0 ? best_building(world, opponent, target_side, x, y, 2.0f) : NO_OBJECT;
    if (target == NO_OBJECT) {
        return_to_base(world, opponent, group);
        return;
    }
    const Building *building = &side_object(&world->sides[target_side], target)->as.building;
    record->target_side = (uint8_t)target_side;
    record->target_index = target;
    record->point_x = building->origin_x;
    record->point_y = building->origin_y;
    record->stage = STAGE_MOVING;
    commence_operation(world, opponent, group);
}

/* DoSpecialWeapons (0x408d50): every 32 ticks after SpecialWeaponDelay,
   one weapon per pass: engineers, saboteur, fremen, ornithopters, Death Hand. */
static void do_special_weapons(World *world, Opponent *opponent)
{
    if ((world->ticks & 31) != 0 || world->ticks < (uint32_t)opponent_param_i32(opponent, P_SPECIAL_WEAPON_DELAY)) return;
    Side *side = own_side(world, opponent);
    int phase = (int)(((world->ticks + opponent->side) >> 5) & 7);
    if (phase == 0) {
        do_engineer_strike(world, opponent);
        return;
    }
    static const int KINDS[5] = {0, KIND_SABOTEUR, KIND_FREMEN, KIND_ORNITHOPTER, KIND_DEATH_HAND};
    if (phase > 4) return;
    int kind = KINDS[phase];
    int slot = item_ready(world, side, kind);
    if (slot < 0 || side->unit_queue[slot].launched) return;
    int x = 0, y = 0;
    if (kind == KIND_ORNITHOPTER || kind == KIND_DEATH_HAND) {
        if (best_target(world, best_side_to_attack(world, opponent), kind, &x, &y) == NULL) return;
    }
    parameter_order(world, opponent, ORDER_SPECIAL_WEAPON, kind, x, y);
    side->unit_queue[slot].launched = 1;
}

/* MonitorHarvesters (0x408a80, every 32 ticks). */
static void monitor_harvesters(World *world, Opponent *opponent)
{
    if ((world->ticks & 31) != 0) return;
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        const UnitTemplate *template = &world->data->templates.units[unit->template_index];
        if (template->special_kind != KIND_HARVESTER) continue;
        if (unit->ticks_since_hit < 2 && unit->hit_points < template->hit_points / 4 && unit->state != UNIT_STATE_RETURN_TO_REFINERY) {
            unit_order(world, opponent, i, ORDER_HARVESTER_TO_REFINERY, 0, 0, opponent->side, unit->refinery_index);
        } else if (unit->state == UNIT_STATE_IDLE) {
            int x, y;
            if (harvester_find_spice(world, side, unit, &x, &y)) unit_order(world, opponent, i, ORDER_MOVE, x, y, 0, NO_OBJECT);
        }
    }
}

/* DoOverrides (0x409700, every 8 ticks): broke / storage flags, emergency windtrap repair, emergency sale. */
static void do_overrides(World *world, Opponent *opponent)
{
    /* DoOverrides (0x409700): on the side's own eighth of the ticks. */
    if ((world->ticks & 7) != opponent->side || opponent_param_u8(opponent, P_DONT_SELL)) return;
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    /* storage exactly full: build without minding the stash */
    opponent->storage_full = opponent->pressure = side->spice == side->spice_capacity;
    bool can_build = false;
    for (int t = 0; t < TYPE_COUNT; t++) can_build |= side->buildable_building[t] >= 0;
    if (!can_build) return;
    /* 0x4097a9: with no money at all the side is broke and stops here while
       it owns a refinery or has no harvester left */
    int32_t credits = credits_total(side);
    if (credits == 0) {
        opponent->broke = true;
        if (refinery_count(world, opponent) > 0 || side->live_harvesters == 0) return;
    }
    opponent->broke = false;
    /* 0x4097c5: the rest only while the supply falls short of the demand */
    if (side->power_supply >= side->power_demand) return;
    bool repairing = false;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        if (template->power < 0 && building->hit_points < template->hit_points) {
            building->flags |= BUILDING_REPAIR_ON;
            repairing = true;
        }
    }
    opponent->pressure = true;
    if (repairing || credits >= 400) return;
    /* the emergency sale (0x40983f): a building that needs power (the large
       gun turret), else one below 10 % hp younger than 10, else the highest
       sell priority */
    uint16_t victim = NO_OBJECT;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT && victim == NO_OBJECT; i = side_object(side, i)->next) {
        if (templates->buildings[side_object(side, i)->as.building.template_index].needs_power) victim = i;
    }
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT && victim == NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        if ((float)building->hit_points < (float)template->hit_points * 0.1f && building->age < 10) victim = i;
    }
    int best_priority = 0;
    if (victim == NO_OBJECT) {
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
            int priority = templates->buildings[side_object(side, i)->as.building.template_index].sell_priority;
            if (priority > best_priority) {
                best_priority = priority;
                victim = i;
            }
        }
    }
    if (victim == NO_OBJECT) return;
    Building *building = &side_object(side, victim)->as.building;
    if (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION | BUILDING_REMOVE_NOW | BUILDING_OPPONENT_SOLD)) return;
    building_sell(world, side, side_object(side, victim));
    building->flags |= BUILDING_OPPONENT_SOLD;
}

/* GetPercentage (0x4050b0): `percent` of the group's stored strength, or
   of MaxBaseStrength when record byte +0x1d20 is set. */
static int32_t strength_share(const Opponent *opponent, int group, int percent)
{
    if (opponent_param_u8(opponent, P_USE_MAX_BASE_STRENGTH)) {
        return (int32_t)((uint32_t)opponent_param_i32(opponent, P_MAX_BASE_STRENGTH) * (uint32_t)percent / 100u);
    }
    return opponent->groups[group].strength * percent / 100;
}

static int group_target_side(const OpponentGroup *record)
{
    return record->target_side < SIDE_COUNT ? record->target_side : -1;
}

/* DoAttackBuildings (0x403400): when the timer runs out it is reloaded
   with TimeBetweenBuildingAttacks spread by TimingRandomPercentage, and
   the first free group takes AttackBuildingStrength percent of the base
   group, becomes an AttackBuilding group (purpose 5) and goes for the best
   building of the side to attack; AttackBestBuilding then runs a second
   time for the group's own target side (0x403518). There is no limit on
   the number of attack groups and no minimum strength. */
static void do_attack_buildings(World *world, Opponent *opponent)
{
    if (opponent->attack_timer-- > 0) return;
    opponent->attack_timer = spread_around(world, opponent_param_i32(opponent, P_TIME_BETWEEN_ATTACKS),
                                           opponent_param_u8(opponent, P_TIMING_RANDOM));
    int group = free_group(opponent);
    if (group < 0) return;
    int base = opponent->base_group;
    splinter_into(world, opponent, base, group,
                  strength_share(opponent, base, opponent_param_u8(opponent, P_ATTACK_BUILDING_STRENGTH)));
    opponent->groups[group].purpose = PURPOSE_ATTACK_BUILDING;
    attack_best_building(world, opponent, group, best_side_to_attack(world, opponent));
    attack_best_building(world, opponent, group, group_target_side(&opponent->groups[group]));
}

/* DoDefence (0x402d50): a building hit recently sends the nearest base unit at a ground attacker. */
static void do_defence(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    int defend_ticks = opponent_param_i32(opponent, P_DEFEND_TICKS);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        if (building->attacker_index == NO_OBJECT || building->attacker_side >= SIDE_COUNT) continue;
        if (!hostile_to(world, opponent, building->attacker_side)) continue;
        if ((int)(world->ticks % (uint32_t)(defend_ticks > 0 ? defend_ticks : 1)) != 0) continue;
        GameObject *attacker = side_object(&world->sides[building->attacker_side], building->attacker_index);
        if (attacker->kind != OBJECT_UNIT || (attacker->as.unit.flags & UNIT_AIR) || attacker->as.unit.state == UNIT_STATE_DYING) continue;
        opponent->emergency = true;
        uint16_t best = NO_OBJECT;
        int best_distance = 0x7fffffff;
        for (uint16_t u = side_first(side, OBJECT_UNIT); u != NO_OBJECT; u = side_object(side, u)->next) {
            const Unit *unit = &side_object(side, u)->as.unit;
            if (unit->group != opponent->base_group && unit->group != opponent->guard_group) continue;
            if (world->data->templates.units[unit->template_index].primary_weapon == 0xff || (unit->flags & UNIT_OPPONENT_ATTACK_ORDER)) continue;
            int distance = abs(unit->tile_x - attacker->as.unit.tile_x) + abs(unit->tile_y - attacker->as.unit.tile_y);
            if (distance < best_distance) {
                best_distance = distance;
                best = u;
            }
        }
        if (best != NO_OBJECT) attack_object(world, opponent, best, building->attacker_side, building->attacker_index, OBJECT_UNIT);
        return;
    }
    opponent->emergency = false;
}

/* MonitorGroups, Saboteur purpose (0x403e3f): the group's first unit
   cloaks once its stealth meter is full and it was hit within the last 80
   ticks, is within 8 tiles of the group's target point, or has an enemy
   within 192 pixels. */
static void saboteur_group_stealth(World *world, Opponent *opponent, int group)
{
    Side *side = own_side(world, opponent);
    Unit *saboteur = NULL;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && saboteur == NULL; i = side_object(side, i)->next) {
        if (side_object(side, i)->as.unit.group == group) saboteur = &side_object(side, i)->as.unit;
    }
    if (saboteur == NULL) return;
    const OpponentGroup *record = &opponent->groups[group];
    int dx = saboteur->tile_x - record->point_x, dy = saboteur->tile_y - record->point_y;
    bool reason = saboteur->ticks_since_hit < 10 || dx * dx + dy * dy < 64;
    if (!reason) {
        TargetSearch found;
        reason = combat_find_enemy_unit(world, opponent->side, saboteur->x >> 16, saboteur->y >> 16, 0xc0, 9, 0xff,
                                        true, &found);
    }
    if (reason && saboteur->cargo == SABOTEUR_STEALTH_FULL) saboteur->flags |= UNIT_CAN_CLOAK;
}

/* MonitorGroups (0x403b50): the per-group state machine, one group per call. */
static void monitor_groups(World *world, Opponent *opponent, int tick_offset)
{
    int g = (int)((tick_offset + world->ticks) & 0x1f);
    if (g == 0) {
        for (int group = 1; group < OPPONENT_GROUPS; group++) {
            OpponentGroup *record = &opponent->groups[group];
            if (!record->active) continue;
            int count = group_unit_count(world, opponent, group);
            if (count == 0 && group != opponent->base_group && group != opponent->guard_group
                && record->purpose != PURPOSE_DEFEND_AREA) {
                record->active = false;
                continue;
            }
            int purpose = record->purpose < OPPONENT_PURPOSES ? record->purpose : 0;
            if (count > MAX_GROUP_UNITS[purpose]) {
                int clone = create_splinter_group(world, opponent, group, purpose, group_strength(world, opponent, group) / 2);
                if (clone >= 0) {
                    opponent->groups[clone].target_side = record->target_side;
                    opponent->groups[clone].target_index = record->target_index;
                    opponent->groups[clone].point_x = record->point_x;
                    opponent->groups[clone].point_y = record->point_y;
                    commence_operation(world, opponent, clone);
                }
            }
        }
    }
    for (int group = 1; group < OPPONENT_GROUPS; group++) {
        OpponentGroup *record = &opponent->groups[group];
        if (!record->active || record->target_index == NO_OBJECT || record->target_side >= SIDE_COUNT) continue;
        GameObject *target = side_object(&world->sides[record->target_side], record->target_index);
        bool gone = target->kind == OBJECT_FREE
                 || (target->kind == OBJECT_UNIT && (target->as.unit.state == UNIT_STATE_DYING || (target->as.unit.flags & UNIT_AIR)
                     || world->data->templates.units[target->as.unit.template_index].special_kind == KIND_SANDWORM))
                 || (target->kind == OBJECT_BUILDING && target->as.building.state == BUILDING_STATE_DYING)
                 || !hostile_to(world, opponent, record->target_side);
        if (gone) {
            record->target_index = NO_OBJECT;
            record->stage = STAGE_IDLE;
        }
    }
    if (g == 0) return;
    OpponentGroup *record = &opponent->groups[g];
    if (!record->active) return;
    if (opponent->berserk && g == opponent->base_group) {
        record->purpose = PURPOSE_RAMPAGING;
        record->budget = RAMPAGE_BUDGET;
    }
    record->passes++;
    int count = group_unit_count(world, opponent, g);
    if (count == 0 && g != opponent->base_group && g != opponent->guard_group) {
        record->active = false;
        return;
    }
    if (record->purpose == PURPOSE_SABOTEUR) saboteur_group_stealth(world, opponent, g);
    switch (record->purpose) {
    case PURPOSE_ATTACK_BUILDING:
    case PURPOSE_STRIKE:
    case PURPOSE_SABOTEUR:
    case PURPOSE_ATTACK_UNIT:
        if (!morale_holds(world, opponent, g)) {
            return_to_base(world, opponent, g);
            return;
        }
        if (stop_start_stuff(world, opponent, g, 8, true)) {
            record->idle_passes = 0;
            if (record->passes > 10 && record->purpose == PURPOSE_ATTACK_BUILDING && (rng_next(&world->rng) & 63) == 0) {
                record->purpose = PURPOSE_RAMPAGING;
                record->budget = RAMPAGE_BUDGET;
            }
            return;
        }
        if (record->stage == STAGE_IDLE || record->target_index == NO_OBJECT) {
            record->idle_passes++;
            if (record->idle_passes >= 3) {
                record->idle_passes = 0;
                int target_side = record->target_side < SIDE_COUNT && hostile_to(world, opponent, record->target_side)
                                ? record->target_side : best_side_to_attack(world, opponent);
                if (record->purpose == PURPOSE_ATTACK_UNIT) {
                    int x, y;
                    uint16_t index;
                    int side_found;
                    ObjectKind kind;
                    if (group_average(world, opponent, g, &x, &y) && nearest_hostile(world, opponent, &x, &y, &index, &side_found, &kind)
                        && kind == OBJECT_UNIT) {
                        record->target_side = (uint8_t)side_found;
                        record->target_index = index;
                        record->stage = STAGE_MOVING;
                        group_order(world, opponent, g, ORDER_ATTACK_UNIT, 0, 0, side_found, index);
                    } else {
                        return_to_base(world, opponent, g);
                    }
                } else {
                    attack_best_building(world, opponent, g, target_side);
                }
            }
        }
        break;
    case PURPOSE_PROTECT:
    case PURPOSE_DEFEND:
        if (!morale_holds(world, opponent, g)) {
            return_to_base(world, opponent, g);
            return;
        }
        stop_start_stuff(world, opponent, g, 8, true);
        if (record->stage == STAGE_FORMING && group_stable(world, opponent, g)) record->stage = STAGE_AT_BASE;
        break;
    case PURPOSE_RETURNING: {
        Side *side = own_side(world, opponent);
        int x1, y1, x2, y2;
        base_box(world, opponent, &x1, &y1, &x2, &y2);
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            Unit *unit = &side_object(side, i)->as.unit;
            if (unit->group == g && unit->tile_x >= x1 - 2 && unit->tile_x <= x2 + 2 && unit->tile_y >= y1 - 2 && unit->tile_y <= y2 + 2) {
                unit->group = 0xff;
            }
        }
        break;
    }
    case PURPOSE_REPAIR: {
        Side *side = own_side(world, opponent);
        bool all_full = true;
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            const Unit *unit = &side_object(side, i)->as.unit;
            if (unit->group == g && unit->hit_points < world->data->templates.units[unit->template_index].hit_points) all_full = false;
        }
        if (all_full) return_to_base(world, opponent, g);
        break;
    }
    case PURPOSE_RAMPAGING:
        if (record->budget <= 0) {
            return_to_base(world, opponent, g);
            return;
        }
        if (!stop_start_stuff(world, opponent, g, 8, true)) {
            int x, y;
            uint16_t index;
            int target_side;
            ObjectKind kind;
            if (group_average(world, opponent, g, &x, &y) && nearest_hostile(world, opponent, &x, &y, &index, &target_side, &kind)) {
                record->target_side = (uint8_t)target_side;
                record->target_index = index;
                group_order(world, opponent, g, kind == OBJECT_UNIT ? ORDER_ATTACK_UNIT : ORDER_ATTACK_BUILDING, 0, 0, target_side, index);
                record->budget--;
            }
        }
        break;
    case PURPOSE_DEFEND_AREA: {
        if (record->defend_area >= opponent->area_count) break;
        const DefendArea *area = &opponent->areas[record->defend_area];
        Side *side = own_side(world, opponent);
        for (int s = 0; s < SIDE_COUNT; s++) {
            if (!hostile_to(world, opponent, s)) continue;
            Side *enemy = &world->sides[s];
            for (uint16_t i = side_first(enemy, OBJECT_UNIT); i != NO_OBJECT; i = side_object(enemy, i)->next) {
                const Unit *unit = &side_object(enemy, i)->as.unit;
                if (unit->state == UNIT_STATE_DYING || (unit->flags & UNIT_AIR)) continue;
                if (unit->tile_x < area->x1 - 4 || unit->tile_x > area->x2 + 4 || unit->tile_y < area->y1 - 4 || unit->tile_y > area->y2 + 4) continue;
                int wanted = 2;
                int sent = 0;
                for (uint16_t u = side_first(side, OBJECT_UNIT); u != NO_OBJECT && sent < wanted; u = side_object(side, u)->next) {
                    Unit *mine = &side_object(side, u)->as.unit;
                    if (mine->group != g || (mine->flags & UNIT_OPPONENT_ATTACK_ORDER)) continue;
                    attack_object(world, opponent, u, s, i, OBJECT_UNIT);
                    sent++;
                }
                if (sent > 0) return;
            }
        }
        stop_start_stuff(world, opponent, g, 8, false);
        break;
    }
    default:
        stop_start_stuff(world, opponent, g, 8, false);
        break;
    }
}

/* ---- base rebuilding (spec 9.6) ---- */

#define CELL_OCCUPIED_BITS 0x3f8u           /* vehicle, building and infantry slots */
#define CELL_BLOCKED_BITS 0x13f8u           /* occupied or a crate / bloom entry */
#define OWN_BUILDING_NEAR 1u                /* marks of MarkOwnCell (0x410410) */
#define OWN_CONCRETE_NEAR 2u
#define CONCRETE_QUADRANTS 4
#define ALTERNATIVE_RANDOM_ATTEMPTS 8
#define FAILED_PLACEMENTS_BEFORE_MOVE 50    /* 0x405ff4 */
#define KICK_SEARCH_RADIUS 8                /* GetPlaceToMoveTo leg limit 2 * 8 + 2 (0x409d3e) */

/* Quadrant bits of +0x1d50 and their tile offsets: TL, TR, BL, BR (0x405ac8..0x405e4f). */
static const uint8_t QUADRANT_BIT[CONCRETE_QUADRANTS] = {1, 2, 4, 8};
static const int QUADRANT_DX[CONCRETE_QUADRANTS] = {0, 2, 0, 2};
static const int QUADRANT_DY[CONCRETE_QUADRANTS] = {0, 0, 2, 2};

static uint32_t cell_flags_at(const World *world, int x, int y)
{
    return world->map.cells[y * world->map.width + x].flags;
}

static int clamp_low(int value)
{
    return value > 0 ? value : 0;
}

/* 0x410410: note whether (x, y) holds one of `side`'s buildings (bit 1)
   or its concrete (bit 2). Row 0 and cells off the map count for nothing. */
static void mark_own_cell(const World *world, int x, int y, int side, uint8_t *marks)
{
    if (x < 0 || x >= world->map.width || y < 1 || y >= world->map.height) return;
    uint32_t flags = cell_flags_at(world, x, y);
    if ((flags & CELL_BUILDING) && (int)(flags & CELL_OCCUPANT_SIDE_MASK) == side) *marks |= OWN_BUILDING_NEAR;
    if ((flags & CELL_CONCRETE) && (int)((flags >> CELL_CONCRETE_SIDE_SHIFT) & 7u) == side) *marks |= OWN_CONCRETE_NEAR;
}

/* The 5 x 5 window around a cell, clipped to the map (0x407bb3..0x407bef). */
static void window_around(const World *world, int x, int y, int *x1, int *y1, int *x2, int *y2)
{
    *x1 = clamp_low(x - 2);
    *y1 = clamp_low(y - 2);
    *x2 = x + 3 < world->map.width ? x + 3 : world->map.width;
    *y2 = y + 3 < world->map.height ? y + 3 : world->map.height;
}

/* CanAIPlaceBuilding (0x407ae0): 0 when `template_index` cannot stand at
   (x, y) - a footprint cell off the map or in row / column 0, no building
   of the side within two cells, or a cell that is blocked or not build-on.
   Otherwise 1 + the number of cells without a building in the 5 x 5
   windows of the footprint cells: the opponent prefers open ground. */
static int can_place_building(const World *world, const Opponent *opponent, int template_index, int x, int y)
{
    uint32_t footprint = world->data->templates.buildings[template_index].footprint;
    uint8_t marks = 0;
    bool outside = false;
    int score = 0;
    for (int bit = 0; bit < 16; bit++) {
        if (!((footprint >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cx <= 0 || cy >= world->map.height || cy <= 0) {
            outside = true;
            continue;
        }
        int x1, y1, x2, y2;
        window_around(world, cx, cy, &x1, &y1, &x2, &y2);
        for (int wy = y1; wy < y2; wy++) {
            for (int wx = x1; wx < x2; wx++) {
                mark_own_cell(world, wx, wy, opponent->side, &marks);
                if (!(cell_flags_at(world, wx, wy) & CELL_BUILDING)) score++;
            }
        }
    }
    if (!(marks & OWN_BUILDING_NEAR) || outside) return 0;
    score++;
    for (int bit = 0; bit < 16; bit++) {
        if (!((footprint >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cy >= world->map.height) continue;
        uint32_t flags = cell_flags_at(world, cx, cy);
        if ((flags & CELL_BLOCKED_BITS) || !(flags & CELL_BUILD_ON) || cy < 1) return 0;
    }
    return score;
}

/* CanAIPlaceConcrete (0x407d80): some cell of the slab's solid mask is
   build-on, not yet concrete and not in row 0, and a building or concrete
   of the side lies within two cells of the slab. */
static bool can_place_concrete(const World *world, const Opponent *opponent, int template_index, int x, int y)
{
    uint32_t solid = world->data->templates.buildings[template_index].solid_mask;
    uint8_t marks = 0;
    for (int bit = 0; bit < 16; bit++) {
        if (!((solid >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cy >= world->map.height) continue;
        int x1, y1, x2, y2;
        window_around(world, cx, cy, &x1, &y1, &x2, &y2);
        for (int wy = y1; wy < y2; wy++) {
            for (int wx = x1; wx < x2; wx++) mark_own_cell(world, wx, wy, opponent->side, &marks);
        }
    }
    if (marks == 0) return false;
    bool placeable = false;
    for (int bit = 0; bit < 16; bit++) {
        if (!((solid >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cy >= world->map.height) continue;
        uint32_t flags = cell_flags_at(world, cx, cy);
        if (!(flags & CELL_CONCRETE) && (flags & CELL_BUILD_ON) && cy >= 1) placeable = true;
    }
    return placeable;
}

/* ConcreteAlready (0x408570): the 2 x 2 cells at (x, y) are all concrete;
   false within two cells of the right or bottom edge. */
static bool concrete_already(const World *world, int x, int y)
{
    if (x >= world->map.width - 2 || y >= world->map.height - 2) return false;
    for (int row = y; row < y + 2; row++) {
        for (int column = x; column < x + 2; column++) {
            if (!(cell_flags_at(world, column, row) & CELL_CONCRETE)) return false;
        }
    }
    return true;
}

/* NoFriendlyUnits (0x409fe0): no build-on cell of the slab is occupied by
   something of the side itself. */
static bool no_friendly_units(const World *world, const Opponent *opponent, int template_index, int x, int y)
{
    uint32_t solid = world->data->templates.buildings[template_index].solid_mask;
    for (int bit = 0; bit < 16; bit++) {
        if (!((solid >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cy >= world->map.height) continue;
        uint32_t flags = cell_flags_at(world, cx, cy);
        if ((flags & CELL_BUILD_ON) && (flags & CELL_OCCUPIED_BITS)
            && (int)(flags & CELL_OCCUPANT_SIDE_MASK) == opponent->side) return false;
    }
    return true;
}

/* FindRandomBuildingPosition (0x407970), used in practice games only:
   `attempts` random cells of the base box grown by 4 to the top-left and
   2 to the bottom-right (exclusive), the best CanAIPlaceBuilding score
   wins. A box of zero width or height divides by zero in the original
   (recorded in docs/KNOWN-DIFFERENCES.md); here nothing is found. */
static bool random_building_position(World *world, const Opponent *opponent, int template_index, int attempts,
                                     int *out_x, int *out_y)
{
    Side *side = own_side(world, opponent);
    if (side_first(side, OBJECT_BUILDING) == NO_OBJECT) return false;
    int x1, y1, x2, y2;
    base_box(world, opponent, &x1, &y1, &x2, &y2);
    int low_x = clamp_low(x1 - 4), low_y = clamp_low(y1 - 4);
    int high_x = x2 + 2 < world->map.width - 1 ? x2 + 2 : world->map.width - 1;
    int high_y = y2 + 2 < world->map.height - 1 ? y2 + 2 : world->map.height - 1;
    uint32_t span_x = (uint32_t)(uint8_t)high_x - (uint32_t)(uint8_t)low_x;
    uint32_t span_y = (uint32_t)(uint8_t)high_y - (uint32_t)(uint8_t)low_y;
    if (span_x == 0 || span_y == 0) return false;
    int best = 0;
    for (int attempt = 0; attempt < attempts; attempt++) {
        int x = (uint8_t)(rng_next(&world->rng) % span_x + (uint32_t)low_x);
        int y = (uint8_t)(rng_next(&world->rng) % span_y + (uint32_t)low_y);
        int score = can_place_building(world, opponent, template_index, x, y);
        if (score > best) {
            best = score;
            *out_x = x;
            *out_y = y;
        }
    }
    return best != 0;
}

/* FindAlternativePlace (0x408640): the last cell, in reading order, of the
   3 x 3 cells from (x - 1, y - 1) that is unoccupied and drivable. The
   position moves even when the building will not fit there. */
static void find_alternative_place(const World *world, int *x, int *y)
{
    int low_y = clamp_low(*y - 1), low_x = clamp_low(*x - 1);
    int high_y = *y + 2 < world->map.height - 1 ? *y + 2 : world->map.height - 1;
    int high_x = *x + 2 < world->map.width - 1 ? *x + 2 : world->map.width - 1;
    for (int row = low_y; row < high_y; row++) {
        for (int column = low_x; column < high_x; column++) {
            uint32_t flags = cell_flags_at(world, column, row);
            if (!(flags & CELL_OCCUPIED_BITS) && (flags & CELL_DRIVE_ON)) {
                *x = column;
                *y = row;
            }
        }
    }
}

/* FindNewPositonForBuilding (0x408430): the spot of the last dead initial
   building of this very template where it fits again; else, walking the
   same records, a FindAlternativePlace step from the previous position
   (the walk starts at the last such record and carries on from wherever
   the previous step ended), the last one that fits. */
static bool find_new_position(World *world, const Opponent *opponent, int template_index, int *out_x, int *out_y)
{
    if (side_first(own_side(world, opponent), OBJECT_BUILDING) == NO_OBJECT) return false;
    bool found = false;
    int x = 0, y = 0;
    for (int i = 0; i < opponent->initial_count; i++) {
        const InitialBuilding *record = &opponent->initial[i];
        if (record->alive || record->template_index != template_index) continue;
        x = record->x;
        y = record->y;
        if (can_place_building(world, opponent, template_index, x, y) != 0) {
            *out_x = x;
            *out_y = y;
            found = true;
        }
    }
    if (found) return true;
    for (int i = 0; i < opponent->initial_count; i++) {
        const InitialBuilding *record = &opponent->initial[i];
        if (record->alive || record->template_index != template_index) continue;
        find_alternative_place(world, &x, &y);
        if (can_place_building(world, opponent, template_index, x, y) != 0) {
            *out_x = x;
            *out_y = y;
            found = true;
        }
    }
    return found;
}

/* GetPlaceToMoveTo (0x409d00): a square spiral from (x, y) - west, south,
   east, north with legs 1, 1, 2, 2, 3, ... - for a drivable, walkable and
   unoccupied cell outside the box (x1, y1)-(x2, y2); legs stop at 2 *
   radius + 2. */
static bool place_to_move_to(const World *world, int x1, int y1, int x2, int y2, int radius, int *x, int *y)
{
    static const int STEP_X[4] = {-1, 0, 1, 0};      /* 0x4e710c */
    static const int STEP_Y[4] = {0, 1, 0, -1};      /* 0x4e7110 */
    static const int LEG_GROWTH[4] = {0, 1, 0, 1};   /* 0x4e7114 */
    int limit = 2 * radius + 2;
    int cx = *x, cy = *y, direction = 0, leg = 1, steps_left = 1;
    while (leg < limit) {
        cx += STEP_X[direction];
        cy += STEP_Y[direction];
        bool on_map = cx >= 0 && cy >= 0 && cx < world->map.width && cy < world->map.height;
        bool outside_box = cx < x1 || cy < y1 || cx > x2 || cy > y2;
        if (on_map && outside_box
            && (cell_flags_at(world, cx, cy) & (CELL_OCCUPIED_BITS | CELL_DRIVE_ON | CELL_WALK_ON)) == (CELL_DRIVE_ON | CELL_WALK_ON)) {
            *x = cx;
            *y = cy;
            return true;
        }
        if (--steps_left == 0) {
            leg = (uint8_t)(leg + LEG_GROWTH[direction]);
            direction = (direction + 1) & 3;
            steps_left = leg;
        }
    }
    return false;
}

/* KickUnitsOutofArea (0x409be0): the first unit of the side standing in
   the pending building's box that may be displaced and is idle or hunting
   (states 2 and 3) is sent to the nearest free cell outside the box, so
   that the slabs and the building can go down. One unit per pass. */
static void kick_units_out_of_area(World *world, const Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        const Unit *unit = &object->as.unit;
        int tile_x = (uint8_t)((unit->x / 32) / 65536), tile_y = (uint8_t)((unit->y / 32) / 65536);
        if (tile_x < opponent->box_x1 || tile_x > opponent->box_x2 || tile_y < opponent->box_y1 || tile_y > opponent->box_y2) continue;
        if (!unit_can_be_displaced(world, object, false)) continue;
        if (unit->state != UNIT_STATE_IDLE && unit->state != UNIT_STATE_HUNT) continue;
        int x = tile_x, y = tile_y;
        /* the result is ignored: without a free cell the unit is sent to its own tile */
        place_to_move_to(world, (uint8_t)(opponent->box_x1 - 1), (uint8_t)(opponent->box_y1 - 1),
                         (uint8_t)(opponent->box_x2 + 1), (uint8_t)(opponent->box_y2 + 1), KICK_SEARCH_RADIUS, &x, &y);
        unit_order(world, opponent, i, ORDER_MOVE, x, y, 0, NO_OBJECT);
        return;
    }
}

/* MonitorBuildings (0x405590), on the side's own eighth of the ticks: a
   captured building is sold at once and marked as sold by the opponent;
   an initial building whose pool record is dying is recorded as dead. */
static void monitor_buildings(World *world, Opponent *opponent)
{
    if ((world->ticks & 7) != opponent->side) return;
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (!(building->flags & BUILDING_CAPTURED) || (building->flags & BUILDING_OPPONENT_SOLD)) continue;
        building->flags &= ~(uint32_t)BUILDING_CAPTURED;
        building_sell(world, side, side_object(side, i));
        building->flags |= BUILDING_OPPONENT_SOLD;
    }
    for (int i = 0; i < opponent->initial_count; i++) {
        InitialBuilding *record = &opponent->initial[i];
        const GameObject *object = side_object(side, record->index);
        if (object->kind != OBJECT_BUILDING || object->as.building.state != BUILDING_STATE_DYING || !record->alive) continue;
        record->alive = false;
        /* +8 receives TimeBeforeRebuilding, which nothing reads (0x405672) */
        record->rebuild_delay = opponent_param_i32(opponent, P_TIME_BEFORE_REBUILDING + record->template_index * 4);
    }
}

/* The template of the first entry of the side's building icon list
   (+0x260bc), the concrete slab in every shipped game; -1 when the list
   is empty. The original lists the house versions in template order; the
   templates are sorted by type, so the lowest buildable type comes first. */
static int first_building_icon(const Side *side)
{
    for (int type = 0; type < TYPE_COUNT; type++) {
        if (side->buildable_building[type] >= 0) return side->buildable_building[type];
    }
    return -1;
}

static int building_type_of(const World *world, int template_index)
{
    return world->data->templates.buildings[template_index].type_id;
}

/* NeedBuilding (0x4083c0): a dead initial building of this type. */
static bool needs_building(const World *world, const Opponent *opponent, int type)
{
    for (int i = 0; i < opponent->initial_count; i++) {
        const InitialBuilding *record = &opponent->initial[i];
        if (!record->alive && building_type_of(world, record->template_index) == type) return true;
    }
    return false;
}

/* GetBestBuildingToBuild (0x407830): over the icon list, the type with the
   lowest (owned + 1) / BuildRatio, below MaxBuildings, not concrete and -
   outside practice games - with a dead initial building (NeedBuilding
   0x4083c0). Money only gates: credits above CashStash[BuildBuildings]
   (unsigned, 0x4078c9) or pressure; the price is not part of the test. */
static int best_building_to_build(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    uint32_t credits = (uint32_t)credits_total(side);
    uint32_t stash = (uint32_t)opponent_param_i32(opponent, P_CASH_STASH + JOB_BUILD_BUILDINGS * 4);
    bool practice = opponent_param_u8(opponent, P_ENABLE_PRACTICE) != 0;
    int best_type = -1;
    float best_score = 100000.0f;   /* 0x407858 */
    for (int type = 0; type < TYPE_COUNT; type++) {
        if (side->buildable_building[type] < 0) continue;
        int owned = side->buildings_of_type[type];
        float score = (float)(owned + 1) / opponent_param_f32(opponent, P_BUILD_RATIO + type * 4);
        if (!(credits > stash) && !opponent->pressure) continue;
        if (!(score < best_score)) continue;
        if ((uint32_t)owned >= (uint32_t)opponent_param_i32(opponent, P_MAX_BUILDINGS + type * 4)) continue;
        int version = building_house_version(world, side, type);
        if (version >= 0 && world->data->templates.buildings[version].kind == BUILDING_KIND_CONCRETE) continue;
        if (!practice && !needs_building(world, opponent, type)) continue;
        best_score = score;
        best_type = type;
    }
    return best_type;
}

/* 0x4060a0: while the build slot stays empty, count the passes; after 10 x
   the order latency (at least 10) the pending building is given up. */
static bool give_up_pending_building(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    if (side->building_build.type != -1) {
        opponent->empty_slot_passes = 0;
        return false;
    }
    uint32_t latency = world->order_latency > 1 ? (uint32_t)world->order_latency : 1u;
    if ((uint32_t)++opponent->empty_slot_passes <= latency * 10) return false;
    opponent->placement_pending = false;
    parameter_order(world, opponent, ORDER_BUILD_CANCEL, 0xff, 0, 0);   /* the empty slot's -1 as a byte */
    opponent->concrete_mask = 0;
    opponent->empty_slot_passes = 0;
    return true;
}

static void quadrant_position(const Opponent *opponent, int quadrant, int *x, int *y)
{
    *x = (uint8_t)(opponent->pending_x + QUADRANT_DX[quadrant]);
    *y = (uint8_t)(opponent->pending_y + QUADRANT_DY[quadrant]);
}

/* The slab steps of 0x405a10: the first quadrant still wanted where a slab
   may go (or already lies) and no own unit stands gets the finished slab
   (order 38) unless it is concrete already; its bit is cleared and the
   next item is to be picked. Without a placement under way, the first
   wanted quadrant where concrete cannot go is dropped; with none left the
   slab is cancelled (order 37). */
static void place_concrete_step(World *world, Opponent *opponent, int concrete_template)
{
    Side *side = own_side(world, opponent);
    int concrete_type = building_type_of(world, concrete_template);
    for (int q = 0; q < CONCRETE_QUADRANTS; q++) {
        if (!(opponent->concrete_mask & QUADRANT_BIT[q])) continue;
        int x, y;
        quadrant_position(opponent, q, &x, &y);
        bool spot = can_place_concrete(world, opponent, concrete_template, x, y) || concrete_already(world, x, y);
        if (!spot || !no_friendly_units(world, opponent, concrete_template, x, y)) continue;
        if (!concrete_already(world, x, y) && !side->building_build.placement_pending) {
            parameter_order(world, opponent, ORDER_PLACE_BUILDING, concrete_type, x, y);
            side->building_build.placement_pending = 1;
        }
        opponent->concrete_mask &= (uint8_t)~QUADRANT_BIT[q];
        opponent->pick_next = true;
        break;
    }
    if (side->building_build.placement_pending) return;
    for (int q = 0; q < CONCRETE_QUADRANTS; q++) {
        if (!(opponent->concrete_mask & QUADRANT_BIT[q])) continue;
        int x, y;
        quadrant_position(opponent, q, &x, &y);
        if (can_place_concrete(world, opponent, concrete_template, x, y)) continue;
        opponent->concrete_mask &= (uint8_t)~QUADRANT_BIT[q];
        if (opponent->concrete_mask == 0) parameter_order(world, opponent, ORDER_BUILD_CANCEL, concrete_type, 0, 0);
        return;
    }
}

/* The building step of 0x405a10: where the building fits it is placed
   (order 38) and the slot cancelled behind it (order 37, refunding a
   building that could not go down after all); after 50 failed passes a
   random spot near the base replaces the pending one. */
static void place_building_step(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    ProductionRecord *build = &side->building_build;
    int template_index = opponent->pending_template;
    if (can_place_building(world, opponent, template_index, opponent->pending_x, opponent->pending_y) == 0) {
        if (++opponent->failed_attempts > FAILED_PLACEMENTS_BEFORE_MOVE) {
            int x, y;
            if (random_building_position(world, opponent, template_index, ALTERNATIVE_RANDOM_ATTEMPTS, &x, &y)) {
                opponent->pending_x = x;
                opponent->pending_y = y;
            }
        }
        return;
    }
    if (build->type == building_type_of(world, template_index) && !build->placement_pending) {
        parameter_order(world, opponent, ORDER_PLACE_BUILDING, build->type, opponent->pending_x, opponent->pending_y);
        build->placement_pending = 1;
    }
    opponent->placement_pending = false;
    parameter_order(world, opponent, ORDER_BUILD_CANCEL, build->type, 0, 0);
    opponent->concrete_mask = 0;
    opponent->pick_next = false;
}

/* 0x406040: the next item for the pending building - another slab while
   quadrants are wanted, else the building itself (order 36). */
static void pick_next_item(World *world, Opponent *opponent, int concrete_template)
{
    int template_index = opponent->concrete_mask != 0 ? concrete_template : opponent->pending_template;
    parameter_order(world, opponent, ORDER_BUILD_PICK, building_type_of(world, template_index), 0, 0);
    opponent->pick_next = false;
}

/* Start a pending building at (x, y): the slab is picked first (order 36)
   and the quadrants it needs are noted, TL always, TR / BL / BR for a
   template wider and / or taller than 64 pixels (0x40588a..0x4059f9). */
static void start_pending_building(World *world, Opponent *opponent, int template_index, int x, int y,
                                   int concrete_template)
{
    const BuildingTemplate *template = &world->data->templates.buildings[template_index];
    opponent->pending_x = x;
    opponent->pending_y = y;
    opponent->pending_template = template_index;
    opponent->placement_pending = true;
    opponent->failed_attempts = 0;
    parameter_order(world, opponent, ORDER_BUILD_PICK, building_type_of(world, concrete_template), 0, 0);
    opponent->concrete_mask = QUADRANT_BIT[0];
    opponent->box_x1 = x;
    opponent->box_x2 = x + 2;
    opponent->box_y1 = y;
    opponent->box_y2 = y + 2;
    if (template->width_px > 64) {
        opponent->concrete_mask |= QUADRANT_BIT[1];
        opponent->box_x2 += 2;
    }
    if (template->height_px > 64) {
        opponent->concrete_mask |= QUADRANT_BIT[2];
        opponent->box_y2 += 2;
        if (template->width_px > 64) opponent->concrete_mask |= QUADRANT_BIT[3];
    }
}

/* RebuildBuildings (0x4056a0), on the side's own sixteenth of the ticks
   while the side has building icons: with credits above the stash the
   pressure flag drops. A pending building keeps its box clear of own
   units, is given up when the slot stays empty too long, has its slabs
   and then itself placed as they finish, and picks the next item once
   the previous one went down. Otherwise GetBestBuildingToBuild chooses a
   type, FindNewPositonForBuilding (FindRandomBuildingPosition in practice
   games) a spot, and the slab is picked. */
static void rebuild_buildings(World *world, Opponent *opponent)
{
    if (((world->ticks + opponent->side) & 15) != 0) return;
    Side *side = own_side(world, opponent);
    int concrete_template = first_building_icon(side);
    if (concrete_template < 0) return;
    ProductionRecord *build = &side->building_build;
    if ((uint32_t)credits_total(side) > (uint32_t)opponent_param_i32(opponent, P_CASH_STASH + JOB_BUILD_BUILDINGS * 4)) {
        opponent->pressure = false;
    }
    if (opponent->placement_pending) {
        kick_units_out_of_area(world, opponent);
        if (give_up_pending_building(world, opponent)) return;
        if (build->type != -1 && build->progress == PROGRESS_COMPLETE && !build->placement_pending) {
            if (opponent->concrete_mask != 0) {
                place_concrete_step(world, opponent, concrete_template);
            } else {
                place_building_step(world, opponent);
            }
        }
        if (opponent->pick_next && build->type == -1) pick_next_item(world, opponent, concrete_template);
        return;
    }
    opponent->pick_next = false;
    int type = best_building_to_build(world, opponent);
    if (type < 0) return;
    int template_index = building_house_version(world, side, type);
    if (template_index < 0) return;
    int x = 0, y = 0;
    bool found = opponent_param_u8(opponent, P_ENABLE_PRACTICE)
               ? random_building_position(world, opponent, template_index, ALTERNATIVE_RANDOM_ATTEMPTS, &x, &y)
               : find_new_position(world, opponent, template_index, &x, &y);
    if (!found || build->type != -1) return;
    start_pending_building(world, opponent, template_index, x, y, concrete_template);
}

/* UpgradeBuildings (0x408720, every 64 ticks). */
static void upgrade_buildings(World *world, Opponent *opponent)
{
    if ((world->ticks & 63) != 0 || !opponent_param_u8(opponent, P_UPGRADE_BUILDINGS)) return;
    Side *side = own_side(world, opponent);
    if (side->upgrade_build.type != -1) return;
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int type = side->starport_upgrades[slot];
        if (type == 0xff || side->buildings_of_type[type] == 0 || side->upgrade_level[type] >= 3) continue;
        int template_index = building_house_version(world, side, type);
        if (template_index < 0) continue;
        const BuildingTemplate *template = &world->data->templates.buildings[template_index];
        int level = side->upgrade_level[type] + 1;
        if (template->tech_level[level] > side->tech_level || template->cost[level] <= 0) continue;
        parameter_order(world, opponent, ORDER_UPGRADE_PICK, type, 0, 0);
        return;
    }
}

#define UNIT_TEMPLATE_SLOTS 60     /* the unit priority table (+0x19f8, 60 floats) */
#define UNIT_CHOICE_SENTINEL 100000.0f  /* 0x4bb38c */

/* ShouldIBuildNow (0x402980): the counter climbs once per tick and fires
   at the build rate (EmergencyBuildRate in an emergency), compared
   unsigned, so a negative rate never fires. */
static bool should_build_now(Opponent *opponent)
{
    int32_t rate = opponent->emergency ? opponent_param_i32(opponent, P_EMERGENCY_BUILD_RATE)
                                       : opponent_param_i32(opponent, P_UNIT_BUILD_RATE);
    opponent->unit_build_counter++;
    if ((uint32_t)opponent->unit_build_counter < (uint32_t)rate) return false;
    opponent->unit_build_counter = 0;
    return true;
}

/* InIconList (0x409940): the template sits in the side's unit icon list,
   which holds the side's version of each buildable unit type. */
static bool unit_in_icon_list(const World *world, const Side *side, int template_index)
{
    if (template_index < 0 || template_index >= world->data->templates.unit_count) return false;
    int type = world->data->templates.units[template_index].type_id;
    return type < TYPE_COUNT && side->buildable_unit[type] == template_index;
}

/* CanBuildUnit (0x402330): the factory takes it (0x42afb0), the price is
   at most the credits and the template is in the unit icon list. */
static bool can_build_unit(World *world, const Opponent *opponent, int template_index)
{
    Side *side = own_side(world, opponent);
    if (!unit_in_icon_list(world, side, template_index)) return false;
    if (!production_can_build_unit(world, side, template_index)) return false;
    return (uint32_t)production_unit_cost(world, side, template_index) <= (uint32_t)credits_total(side);
}

/* ShouldIBuildUnit (0x406e30): credits above CashStash[BuildUnits] plus
   the price, or storage full, or an emergency. */
static bool should_build_unit(World *world, const Opponent *opponent, int template_index)
{
    Side *side = own_side(world, opponent);
    uint32_t threshold = (uint32_t)opponent_param_i32(opponent, P_CASH_STASH + JOB_BUILD_UNITS * 4)
                       + (uint32_t)production_unit_cost(world, side, template_index);
    return (uint32_t)credits_total(side) > threshold || opponent->storage_full || opponent->emergency;
}

/* The general unit choice of FindBestUnitToBuild (0x4024de..0x402628):
   over the icon-list templates in template order, the lowest
   live share / priority share x (100 + rand % spread) x 0.01, where a zero
   priority share scores 100000 and the comparison is a strict "below"
   starting at 100000. With no live unit at all the live share is 0 / 0, a
   NaN that wins every comparison, so the last candidate is chosen
   (kept as the original). A zero spread byte (+0x0a) divides by zero in the
   original; here the factor is then 100. -1 when nothing scores. */
static int best_general_unit(World *world, const Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    bool listed[UNIT_TEMPLATE_SLOTS];
    float total_priority = 0.0f;
    int32_t total_live = 0;
    for (int t = 0; t < UNIT_TEMPLATE_SLOTS; t++) {
        listed[t] = unit_in_icon_list(world, side, t);
        if (!listed[t]) continue;
        total_priority += opponent_param_f32(opponent, P_UNIT_BUILD_PRIORITY + t * 4);
        total_live += side->live_units_per_template[t];
    }
    uint32_t spread = opponent_param_u8(opponent, P_UNIT_SPREAD);
    int best = -1;
    float best_score = UNIT_CHOICE_SENTINEL;
    for (int t = 0; t < UNIT_TEMPLATE_SLOTS; t++) {
        if (!listed[t]) continue;
        float priority_share = opponent_param_f32(opponent, P_UNIT_BUILD_PRIORITY + t * 4) / total_priority;
        float live_share = (float)((double)side->live_units_per_template[t] / (double)total_live);
        double score;
        if (priority_share == 0.0f || isnan(priority_share)) {
            score = UNIT_CHOICE_SENTINEL;
        } else {
            uint32_t roll = rng_next(&world->rng);
            int bonus = spread != 0 ? (uint8_t)(roll % spread) : 0;
            score = (double)live_share / (double)priority_share * (double)(100 + bonus) * ONE_PERCENT;
        }
        if (!((double)best_score <= score)) {     /* x87 fcom: an unordered compare counts as below */
            best_score = (float)score;
            best = t;
        }
    }
    return best;
}

/* FindBestUnitToBuild (0x4023f0): a harvester first while there are fewer
   than refineries x HarvestersPerRefinery and it can be built (the cash
   stash does not apply); in practice games without a construction yard
   and without an MCV, an MCV one time in eight; otherwise the general
   choice, which needs ShouldIBuildUnit and, while harvesters are short,
   CanBuildUnit as well. -1 for nothing. */
static int find_best_unit_to_build(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    int harvester = templates->special_ids[SPECIAL_ID_HARVESTER_TEMPLATE];
    bool harvesters_short = side->live_harvesters < refinery_count(world, opponent) * opponent_param_u8(opponent, P_HARVESTERS_PER_REFINERY);
    if (harvesters_short && can_build_unit(world, opponent, harvester)) return harvester;
    int mcv = templates->special_ids[SPECIAL_ID_MCV_TYPE];
    if (opponent_param_u8(opponent, P_ENABLE_PRACTICE)
        && side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)] == NO_OBJECT
        && mcv != 0xff && side->live_units_per_template[mcv] == 0
        && (rng_next(&world->rng) & 7) == 1) {
        return mcv;
    }
    int best = best_general_unit(world, opponent);
    if (best < 0 || !should_build_unit(world, opponent, best)) return -1;
    if (harvesters_short && !can_build_unit(world, opponent, best)) return -1;
    return best;
}

/* DoBuildUnits (0x402ac0): at the build rate, the chosen unit is picked
   (order 39) when CanBuildUnit and a factory (0x42ab00) take it. */
static void do_build_units(World *world, Opponent *opponent)
{
    if (!should_build_now(opponent)) return;
    int wanted = find_best_unit_to_build(world, opponent);
    if (wanted < 0 || !can_build_unit(world, opponent, wanted)) return;
    Side *side = own_side(world, opponent);
    if (production_factory_for(world, side, wanted, false, NULL) == NO_OBJECT) return;
    parameter_order(world, opponent, ORDER_UNIT_PICK, wanted, 0, 0);
}

/* DoBuildCarryalls (0x406eb0), every tick: with credits at or above
   CashStash[BuildCarryalls] (the price is not added) and fewer carryalls
   than refineries x CarryallsPerRefinery, the side's carryall is picked
   when CanBuildUnit takes it and a harvester exists (ShouldIBuildCarryall
   0x406e00). */
static void do_build_carryalls(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    if ((uint32_t)credits_total(side) < (uint32_t)opponent_param_i32(opponent, P_CASH_STASH + JOB_BUILD_CARRYALLS * 4)) return;
    int wanted = refinery_count(world, opponent) * opponent_param_u8(opponent, P_CARRYALLS_PER_REFINERY);
    if ((uint8_t)side->live_carryalls >= wanted) return;
    int carryall_type = world->data->templates.special_ids[SPECIAL_ID_CARRYALL_TYPE];
    int template_index = unit_house_version(world, side, carryall_type);
    if (!can_build_unit(world, opponent, template_index)) return;
    if (side->live_harvesters == 0) return;
    parameter_order(world, opponent, ORDER_UNIT_PICK, template_index, 0, 0);
}

/* BuyUnitsFromStarport (0x4087d0, every 128 ticks). */
static void buy_units_from_starport(World *world, Opponent *opponent)
{
    if ((world->ticks & 127) != 0 || !opponent_param_u8(opponent, P_BUY_UNITS)) return;
    Side *side = own_side(world, opponent);
    if (side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == NO_OBJECT || side->starport_order_pending) return;
    int32_t stash = opponent_param_i32(opponent, P_CASH_STASH + JOB_STARPORT * 4);
    bool picked = false;
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int template_index = side->starport_offers[slot];
        if (template_index == 0xff || side->starport_stock[template_index] <= 0) continue;
        const UnitTemplate *template = &world->data->templates.units[template_index];
        float factor = opponent->starport_factor;
        if (opponent->storage_full) factor = 5.0f;
        bool wanted = template->primary_weapon != 0xff
                   || (template->special_kind == KIND_HARVESTER && side->live_harvesters < refinery_count(world, opponent) * opponent_param_u8(opponent, P_HARVESTERS_PER_REFINERY));
        if (!wanted) continue;
        int32_t price = side->starport_price[template_index];
        if ((float)price > (float)production_unit_cost(world, side, template_index) * factor) continue;
        if (credits_total(side) - price <= stash) continue;
        parameter_order(world, opponent, ORDER_STARPORT_PICK, template_index, 0, 0);
        picked = true;
    }
    if (picked) parameter_order(world, opponent, ORDER_STARPORT_PURCHASE, 0, 0, 0);
}

void opponent_tick(World *world, Opponent *opponent)
{
    if (!opponent->active) return;
    Side *side = own_side(world, opponent);
    if (!side->active) return;
    do_mcvs(world, opponent);
    group_new_units(world, opponent, opponent->base_group, false);
    do_repairs(world, opponent);
    monitor_harvesters(world, opponent);
    do_build_units(world, opponent);
    do_overrides(world, opponent);
    do_attack_buildings(world, opponent);
    do_protection(world, opponent);
    do_special_weapons(world, opponent);
    do_defence(world, opponent);
    monitor_groups(world, opponent, 0);
    monitor_groups(world, opponent, 16);
    monitor_buildings(world, opponent);
    /* DoDefendChecks (0x407f80) runs here in the original (docs/KNOWN-DIFFERENCES.md) */
    do_build_carryalls(world, opponent);
    if (opponent_param_u8(opponent, P_REBUILD_BUILDINGS)) rebuild_buildings(world, opponent);
    upgrade_buildings(world, opponent);
    buy_units_from_starport(world, opponent);
    berserk_check(world, opponent);
    berserk_tick(world, opponent);
    opponent->berserk = opponent_param_u8(opponent, P_BESERK) != 0;
}
