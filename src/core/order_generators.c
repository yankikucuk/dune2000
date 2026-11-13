#include "core/order_generators.h"
#include "core/building.h"
#include "core/orders.h"
#include "core/unit.h"
#include "core/world.h"

#include <string.h>

/* The most slots one record carries (the 0x40 tests of every walk). */
#define GENERATOR_SLOT_LIMIT 0x40

/* Unit template classes (+0x2d) the building attack order leaves out
   (0x4411a0). */
#define CLASS_HARVESTER 1
#define CLASS_ENGINEER 3
#define CLASS_SABOTEUR 4
#define CLASS_MCV 6
#define CLASS_THUMPER 0xe

/* The record every generator starts from: kind and ordering side
   (the low byte of the argument). The creation tick (o.due_8) is stamped
   by orders_queue. */
static Order new_order(int kind, int side)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)kind;
    order.side = (uint8_t)side;
    order.target_index = NO_OBJECT;
    return order;
}

/* Which selected units a selection generator takes besides the common
   "selected and not dying" test. */
typedef bool (*UnitFilter)(const World *world, const Unit *unit, const void *context);

static bool any_unit(const World *world, const Unit *unit, const void *context)
{
    (void)world;
    (void)unit;
    (void)context;
    return true;
}

/* Template +0xc is the first bullet type, 0xff for an unarmed unit. */
static bool armed_unit(const World *world, const Unit *unit, const void *context)
{
    (void)context;
    return world->data->templates.units[unit->template_index].primary_weapon != 0xff;
}

/* Template +0x11 is non-zero for infantry. */
static bool not_infantry(const World *world, const Unit *unit, const void *context)
{
    (void)context;
    return world->data->templates.units[unit->template_index].infantry == 0;
}

/* 0x4411f1 .. 0x44123e: the classes that may attack the building. The
   context holds "the target is the ordering side's own". */
static bool may_attack_building(const World *world, const Unit *unit, const void *context)
{
    bool own_target = *(const bool *)context;
    uint8_t class_id = world->data->templates.units[unit->template_index].special_kind;
    if (class_id == CLASS_HARVESTER || class_id == CLASS_MCV || class_id == CLASS_THUMPER) return false;
    return !own_target || (class_id != CLASS_ENGINEER && class_id != CLASS_SABOTEUR);
}

/* The unit walk of every selection generator (0x440e91 and the like):
   from the current count on, slots of the selected, not dying units the
   filter accepts, in list order, while fewer than 0x40 are listed. */
static void collect_selected_units(const World *world, int side, Order *order, UnitFilter filter, const void *context)
{
    const Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        if (order->count >= GENERATOR_SLOT_LIMIT) break;
        const Unit *unit = &side_object_const(owner, i)->as.unit;
        if (unit->selected == 0 || unit->state == UNIT_STATE_DYING) continue;
        if (!filter(world, unit, context)) continue;
        order->list[order->count++] = (int16_t)i;
    }
}

/* The building walk (0x441667 and the like); `turret_only` keeps the
   buildings whose template +0x18 (turret picture) is not -1. */
static void collect_selected_buildings(const World *world, int side, Order *order, bool turret_only)
{
    const Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        if (order->count >= GENERATOR_SLOT_LIMIT) break;
        const Building *building = &side_object_const(owner, i)->as.building;
        if (building->selected == 0 || building->state == BUILDING_STATE_DYING) continue;
        if (turret_only && world->data->templates.buildings[building->template_index].turret_element == -1) continue;
        order->list[order->count++] = (int16_t)i;
    }
}

/* Queues the record when it lists a slot (the `n != 0` test after every walk). */
static void queue_if_listed(World *world, const Order *order)
{
    if (order->count != 0) orders_queue(world, order);
}

/* A record of the selected units of the side that pass `filter`. */
static void queue_unit_selection(World *world, Order *order, UnitFilter filter, const void *context)
{
    collect_selected_units(world, order->side, order, filter, context);
    queue_if_listed(world, order);
}

/* A record with one parameter in the list (count 1), the shape of every
   production, starport, upgrade and single-object generator. */
static void queue_one_parameter(World *world, int kind, int side, uint16_t parameter)
{
    Order order = new_order(kind, side);
    order.count = 1;
    order.list[0] = (int16_t)parameter;
    orders_queue(world, &order);
}

void generate_unit_move_order(World *world, int side, uint32_t x, uint32_t y)
{
    /* 0x440e04 / 0x440e2a: the fatal 'Invalid targetX' / 'Invalid targetY'
       ends the original; the port queues nothing (docs/KNOWN-DIFFERENCES.md) */
    if ((int32_t)(x & 0xff) >= (int32_t)world->map.width) return;
    if ((int32_t)(y & 0xff) >= (int32_t)world->map.height) return;
    Order order = new_order(ORDER_MOVE, side);
    order.tile_x = (uint16_t)(uint8_t)x;
    order.tile_y = (uint16_t)(uint8_t)y;
    queue_unit_selection(world, &order, any_unit, NULL);
}

void generate_harvester_refinery_order(World *world, int side, uint16_t slot)
{
    Order order = new_order(ORDER_HARVESTER_TO_REFINERY, side);
    order.target_side = (uint8_t)side;
    order.target_index = slot;
    queue_unit_selection(world, &order, any_unit, NULL);
}

void generate_unit_repair_order(World *world, int side, uint16_t pad_slot)
{
    Order order = new_order(ORDER_REPAIR_UNIT, side);
    order.target_side = (uint8_t)side;
    order.target_index = pad_slot;
    queue_unit_selection(world, &order, not_infantry, NULL);
}

void generate_one_unit_repair_order(World *world, int side, uint16_t unit_slot)
{
    Order order = new_order(ORDER_REPAIR_UNIT, side);
    order.target_side = (uint8_t)side;
    order.target_index = 0xffff;    /* no pad */
    order.list[0] = (int16_t)unit_slot;
    order.count = 1;
    orders_queue(world, &order);
}

void generate_unit_attack_unit_order(World *world, int side, int target_side, uint16_t target_slot)
{
    /* 0x4410c3 / 0x4410e0: 'Enemy is not a valid unit' / 'Enemy is not a
       valid target unit' end the original; the port queues nothing */
    if (target_side < 0 || target_side >= SIDE_COUNT || target_slot >= SIDE_POOL_SIZE) return;
    const GameObject *target = side_object_const(&world->sides[target_side], target_slot);
    if (target->kind != OBJECT_UNIT) return;
    if (target->as.unit.flags & 0x400140u) return;
    Order order = new_order(ORDER_ATTACK_UNIT, side);
    order.target_side = (uint8_t)target_side;
    order.target_index = target_slot;
    queue_unit_selection(world, &order, armed_unit, NULL);
}

void generate_unit_attack_building_order(World *world, int side, int target_side, uint16_t target_slot)
{
    Order order = new_order(ORDER_ATTACK_BUILDING, side);
    order.target_side = (uint8_t)target_side;
    order.target_index = target_slot;
    bool own_target = (uint8_t)side == (uint8_t)target_side;
    queue_unit_selection(world, &order, may_attack_building, &own_target);
}

void generate_unit_attack_tile_order(World *world, int side, uint16_t x, uint16_t y)
{
    Order order = new_order(ORDER_ATTACK_TILE, side);
    order.tile_x = x;
    order.tile_y = y;
    queue_unit_selection(world, &order, armed_unit, NULL);
}

void generate_unit_guard_order(World *world, int side)
{
    Order order = new_order(ORDER_GUARD, side);
    queue_unit_selection(world, &order, armed_unit, NULL);
}

void generate_unit_scatter_order(World *world, int side)
{
    Order order = new_order(ORDER_SCATTER, side);
    queue_unit_selection(world, &order, any_unit, NULL);
}

void generate_unit_retreat_order(World *world, int side, uint32_t x, uint32_t y)
{
    Order order = new_order(ORDER_RETREAT, side);
    order.tile_x = (uint16_t)(uint8_t)x;
    order.tile_y = (uint16_t)(uint8_t)y;
    queue_unit_selection(world, &order, any_unit, NULL);
}

/* 0x441550 .. 0x44157d: the side owns a selected, living unit or building. */
static bool side_has_selection(const World *world, int side)
{
    const Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        const Unit *unit = &side_object_const(owner, i)->as.unit;
        if (unit->selected != 0 && unit->state != UNIT_STATE_DYING) return true;
    }
    for (uint16_t i = side_first(owner, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        const Building *building = &side_object_const(owner, i)->as.building;
        if (building->selected != 0 && building->state != BUILDING_STATE_DYING) return true;
    }
    return false;
}

void generate_ally_order(World *world, int side)
{
    if (world->lost) return;    /* gMissionLost_6b0dd8 */
    for (int other = 0; other < SIDE_COUNT; other++) {
        if (other == (side & 0xff)) continue;
        if (!side_has_selection(world, other)) continue;
        queue_one_parameter(world, ORDER_ALLY, side, (uint16_t)other);
        return;
    }
}

void generate_stop_order(World *world, int side)
{
    Order order = new_order(ORDER_STOP_UNITS, side);
    collect_selected_units(world, side, &order, any_unit, NULL);
    queue_if_listed(world, &order);
    /* 0x44165b: the count goes on, the building slots follow the unit slots */
    order.type = ORDER_STOP_BUILDINGS;
    collect_selected_buildings(world, side, &order, false);
    queue_if_listed(world, &order);
}

void generate_building_attack_unit_order(World *world, int side, int target_side, uint16_t target_slot)
{
    Order order = new_order(ORDER_BUILDING_ATTACK_UNIT, side);
    order.target_side = (uint8_t)target_side;
    order.target_index = target_slot;
    collect_selected_buildings(world, side, &order, true);
    queue_if_listed(world, &order);
}

void generate_building_attack_building_order(World *world, int side, int target_side, uint16_t target_slot)
{
    Order order = new_order(ORDER_BUILDING_ATTACK_BUILDING, side);
    order.target_side = (uint8_t)target_side;
    order.target_index = target_slot;
    collect_selected_buildings(world, side, &order, true);
    queue_if_listed(world, &order);
}

void generate_set_primary_order(World *world, int side)
{
    Order order = new_order(ORDER_SET_PRIMARY, side);
    collect_selected_buildings(world, side, &order, false);
    /* the port's ProcessOrder reads slots_26[0] from target_index */
    if (order.count != 0) order.target_index = (uint16_t)order.list[0];
    queue_if_listed(world, &order);
}

void generate_build_building_pick_order(World *world, int side, uint32_t type)
{
    queue_one_parameter(world, ORDER_BUILD_PICK, side, (uint16_t)(uint8_t)type);
}

void generate_build_building_cancel_order(World *world, int side, uint32_t type)
{
    queue_one_parameter(world, ORDER_BUILD_CANCEL, side, (uint16_t)(uint8_t)type);
}

void generate_build_place_building_order(World *world, int side, uint32_t type, uint32_t x, uint32_t y)
{
    uint16_t building_type = (uint16_t)(uint8_t)type;
    /* 0x4419a4: 'Invalid buildingType %s, since fBuildingBeingBuilt is %s'
       ends the original; the port queues nothing */
    if ((uint16_t)world->sides[side].building_build.type != building_type) return;
    Order order = new_order(ORDER_PLACE_BUILDING, side);
    order.building_x = (uint8_t)x;
    order.building_y = (uint8_t)y;
    order.count = 1;
    order.list[0] = (int16_t)building_type;
    orders_queue(world, &order);
}

void generate_build_unit_pick_order(World *world, int side, uint32_t type)
{
    queue_one_parameter(world, ORDER_UNIT_PICK, side, (uint16_t)(uint8_t)type);
}

void generate_build_unit_cancel_order(World *world, int side, uint32_t type)
{
    queue_one_parameter(world, ORDER_UNIT_CANCEL, side, (uint16_t)(uint8_t)type);
}

void generate_toggle_repair_order(World *world, int side, uint16_t slot)
{
    Order order = new_order(ORDER_TOGGLE_REPAIR, side);
    order.count = 1;
    order.list[0] = (int16_t)slot;
    order.target_index = slot;    /* read by the port's ProcessOrder */
    orders_queue(world, &order);
}

void generate_sell_order(World *world, int side, uint16_t slot)
{
    if (world->lost && (uint8_t)side == world->local_side) return;
    Order order = new_order(ORDER_SELL, side);
    order.count = 1;
    order.list[0] = (int16_t)slot;
    order.target_index = slot;    /* read by the port's ProcessOrder */
    orders_queue(world, &order);
}

void generate_starport_pick_order(World *world, int side, uint32_t type)
{
    queue_one_parameter(world, ORDER_STARPORT_PICK, side, (uint16_t)(uint8_t)type);
}

void generate_starport_unpick_order(World *world, int side, uint32_t type)
{
    queue_one_parameter(world, ORDER_STARPORT_UNPICK, side, (uint16_t)(uint8_t)type);
}

void generate_starport_purchase_order(World *world, int side)
{
    Side *owner = &world->sides[side];
    if (owner->purchase_queued) return;    /* +0x262a4 */
    owner->purchase_queued = true;
    Order order = new_order(ORDER_STARPORT_PURCHASE, side);
    orders_queue(world, &order);
}

void generate_starport_cancel_order(World *world, int side)
{
    Order order = new_order(ORDER_STARPORT_CANCEL, side);
    orders_queue(world, &order);
}

void generate_upgrade_pick_order(World *world, int side, uint32_t type)
{
    queue_one_parameter(world, ORDER_UPGRADE_PICK, side, (uint16_t)(uint8_t)type);
}

void generate_upgrade_cancel_order(World *world, int side, uint32_t type)
{
    queue_one_parameter(world, ORDER_UPGRADE_CANCEL, side, (uint16_t)(uint8_t)type);
}

void generate_unit_special_action_order(World *world, int side, uint16_t slot)
{
    queue_one_parameter(world, ORDER_SPECIAL_ACTION, side, slot);
}

void generate_special_weapon_order(World *world, int side, uint32_t class_id, uint32_t x, uint32_t y)
{
    Order order = new_order(ORDER_SPECIAL_WEAPON, side);
    order.tile_x = (uint16_t)(uint8_t)x;
    order.tile_y = (uint16_t)(uint8_t)y;
    order.building_x = (uint8_t)x;    /* the port's ProcessOrder reads the cell here */
    order.building_y = (uint8_t)y;
    order.count = 1;
    order.list[0] = (int16_t)(uint8_t)class_id;
    orders_queue(world, &order);
}
