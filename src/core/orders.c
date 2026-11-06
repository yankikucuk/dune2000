#include "core/orders.h"
#include "core/building.h"
#include "core/delivery.h"
#include "core/combat.h"
#include "core/movement.h"
#include "core/production.h"
#include "core/unit.h"
#include "core/world.h"

#include <string.h>

bool orders_queue(World *world, const Order *order)
{
    OrderQueue *queue = &world->orders;
    if (queue->count >= ORDER_QUEUE_SIZE) return false;
    Order copy = *order;
    copy.execute_tick = world->ticks + (uint32_t)world->order_latency;
    copy.sequence = queue->next_sequence++;
    queue->orders[queue->count++] = copy;
    return true;
}

void orders_process(World *world)
{
    OrderQueue *queue = &world->orders;
    int kept = 0;
    for (int i = 0; i < queue->count; i++) {
        Order *order = &queue->orders[i];
        if (order->execute_tick <= world->ticks) {
            order_execute(world, order);
        } else {
            queue->orders[kept++] = *order;
        }
    }
    queue->count = kept;
}

/* 0x487700(unit, 1): units that cannot take an order right now. */
static bool unit_accepts_orders(const World *world, const GameObject *object)
{
    (void)world;
    if (object->kind != OBJECT_UNIT) return false;
    const Unit *unit = &object->as.unit;
    if (unit->state == UNIT_STATE_MOVE_TO_TILE || unit->state == UNIT_STATE_WAIT_CARRYALL || unit->state == 20) return false;
    return !(unit->flags & (UNIT_CONSUMED | UNIT_CARRIED | UNIT_AIR));
}

static void for_each_unit(World *world, const Order *order, void (*action)(World *, Side *, GameObject *, const Order *))
{
    Side *side = &world->sides[order->side];
    for (int i = 0; i < order->count && i < ORDER_MAX_ENTRIES; i++) {
        int index = order->list[i];
        if (index < 0 || index >= SIDE_POOL_SIZE) continue;      /* "fUnitArray index check failed" */
        GameObject *object = side_object(side, (uint16_t)index);
        if (!unit_accepts_orders(world, object)) continue;
        action(world, side, object, order);
    }
}

static void do_move(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    if (template->special_kind == KIND_HARVESTER && map_contains(&world->map, order->tile_x, order->tile_y)
        && map_spice_level(map_cell(&world->map, order->tile_x, order->tile_y)) > 0) {
        /* the targets change only when the harvester takes the drive state
           (0x43f318: not while docking or unloading) */
        if (unit_set_state(world, object, UNIT_STATE_HARVESTER_DRIVE)) {
            unit->destination_x = unit->saved_destination_x = (uint8_t)order->tile_x;
            unit->destination_y = unit->saved_destination_y = (uint8_t)order->tile_y;
        }
        return;
    }
    unit_order_move(world, side, object, order->tile_x, order->tile_y);
}

static void do_attack_unit(World *world, Side *side, GameObject *object, const Order *order)
{
    if (order->target_side == side->index && order->target_index == object->index) return;
    unit_order_attack(world, side, object, order->target_side, order->target_index, OBJECT_UNIT);
}

static void do_attack_building(World *world, Side *side, GameObject *object, const Order *order)
{
    unit_order_attack(world, side, object, order->target_side, order->target_index, OBJECT_BUILDING);
}

static void do_attack_tile(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)side;
    if (world->data->templates.units[unit->template_index].primary_weapon == 0xff) return;
    /* destination only, the pending step is kept (order 22, 0x43f78f) */
    unit->destination_x = (uint8_t)order->tile_x;
    unit->destination_y = (uint8_t)order->tile_y;
    unit_set_state(world, object, UNIT_STATE_ATTACK_TILE);
}

static void do_to_refinery(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)side;
    if (world->data->templates.units[unit->template_index].special_kind != KIND_HARVESTER) return;
    unit->refinery_index = order->target_index;
    unit_set_state(world, object, UNIT_STATE_RETURN_TO_REFINERY);
}

static void do_guard(World *world, Side *side, GameObject *object, const Order *order)
{
    (void)order;
    unit_order_guard(world, side, object);
}

static void do_scatter(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)order;
    if (unit->state == UNIT_STATE_STEP_ASIDE || unit->state == 19 || unit->state == UNIT_STATE_ENTER_BUILDING
        || unit->state == UNIT_STATE_REPAIRING || unit->state == UNIT_STATE_LEAVE_PAD) return;
    int x, y;
    if (find_free_neighbour(world, object, side->index, &x, &y)) {
        unit_order_move(world, side, object, x, y);
    }
}

static void do_stop(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)order;
    unit_order_move(world, side, object, unit->tile_x, unit->tile_y);
}

static void do_retreat(World *world, Side *side, GameObject *object, const Order *order)
{
    /* order 26 (0x43fa49): only units that may be moved now (0x487700, a
       unit waiting for a carryall included); a harvester of a side with a
       refinery heads home to unload (state 13), every other unit travels
       (state 7) to the retreat point, its saved destination untouched */
    Unit *unit = &object->as.unit;
    if (!unit_can_be_displaced(world, object, true)) return;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    int refinery = world->data->templates.special_ids[7];    /* 0x6cec1f */
    if (template->special_kind == KIND_HARVESTER && refinery != 0xff && side->buildings_of_type[refinery] > 0) {
        unit_set_state(world, object, UNIT_STATE_RETURN_TO_REFINERY);
        return;
    }
    if (!unit_set_state(world, object, UNIT_STATE_TRAVEL)) return;
    unit->destination_x = (uint8_t)order->tile_x;
    unit->destination_y = (uint8_t)order->tile_y;
}

static void do_repair_unit(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    (void)side;
    if (world->data->templates.units[unit->template_index].infantry) return;
    unit->repair_pad_index = order->target_index;
    unit_set_state(world, object, UNIT_STATE_GO_TO_REPAIR);
}

static void do_special_action(World *world, Side *side, GameObject *object, const Order *order)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    (void)side;
    (void)order;
    switch (template->special_kind) {
    case KIND_MCV: unit_set_state(world, object, UNIT_STATE_MCV_DEPLOY); break;
    case KIND_DEVASTATOR:
        unit->cargo = world->data->vars.devastator_explode_delay;
        unit_set_state(world, object, UNIT_STATE_SELF_DESTRUCT);
        break;
    case KIND_THUMPER: unit_set_state(world, object, UNIT_STATE_THUMPER); break;
    case KIND_SABOTEUR: unit->flags |= UNIT_CAN_CLOAK; break;
    default: break;
    }
}

static GameObject *building_of(World *world, int side, uint16_t index)
{
    if (side < 0 || side >= SIDE_COUNT || index >= SIDE_POOL_SIZE) return NULL;
    GameObject *object = side_object(&world->sides[side], index);
    return object->kind == OBJECT_BUILDING ? object : NULL;
}

void order_execute(World *world, const Order *order)
{
    if (order->side >= SIDE_COUNT) return;    /* "Invalid side" */
    Side *side = &world->sides[order->side];
    switch (order->type) {
    case ORDER_MOVE: for_each_unit(world, order, do_move); break;
    case ORDER_ATTACK_UNIT: for_each_unit(world, order, do_attack_unit); break;
    case ORDER_ATTACK_BUILDING: for_each_unit(world, order, do_attack_building); break;
    case ORDER_ATTACK_TILE: for_each_unit(world, order, do_attack_tile); break;
    case ORDER_HARVESTER_TO_REFINERY: for_each_unit(world, order, do_to_refinery); break;
    case ORDER_GUARD: for_each_unit(world, order, do_guard); break;
    case ORDER_SCATTER: for_each_unit(world, order, do_scatter); break;
    case ORDER_RETREAT: for_each_unit(world, order, do_retreat); break;
    case ORDER_STOP_UNITS: for_each_unit(world, order, do_stop); break;
    case ORDER_REPAIR_UNIT: for_each_unit(world, order, do_repair_unit); break;
    case ORDER_SPECIAL_ACTION: for_each_unit(world, order, do_special_action); break;
    case ORDER_ALLY:
        if (order->target_side < SIDE_COUNT && order->target_side != order->side) {
            uint8_t *mine = &world->diplomacy[order->side][order->target_side];
            if (*mine == 0) {
                *mine = 1;
                world->diplomacy[order->target_side][order->side] = 1;
            } else {
                *mine = 0;
            }
        }
        break;
    case ORDER_STOP_BUILDINGS:
    case ORDER_BUILDING_ATTACK_UNIT:
    case ORDER_BUILDING_ATTACK_BUILDING:
        for (int i = 0; i < order->count && i < ORDER_MAX_ENTRIES; i++) {
            GameObject *object = building_of(world, order->side, (uint16_t)order->list[i]);
            if (object == NULL || object->as.building.state == BUILDING_STATE_DYING) continue;
            Building *building = &object->as.building;
            if (order->type == ORDER_STOP_BUILDINGS) {
                building->state = BUILDING_STATE_IDLE;
                building->target_index = NO_OBJECT;
            } else if (world->data->templates.buildings[building->template_index].is_turret) {
                building->target_side = order->target_side;
                building->target_index = order->target_index;
                building->state = order->type == ORDER_BUILDING_ATTACK_UNIT ? BUILDING_STATE_ATTACK_UNIT
                                                                            : BUILDING_STATE_ATTACK_BUILDING;
            }
        }
        break;
    case ORDER_SET_PRIMARY: {
        GameObject *object = building_of(world, order->side, order->target_index);
        if (object == NULL) break;
        int kind = world->data->templates.buildings[object->as.building.template_index].kind;
        int slot = building_primary_slot(kind);
        if (slot < 0) break;
        if (side->primary[slot] != NO_OBJECT) {
            side_object(side, side->primary[slot])->as.building.flags &= ~(uint32_t)BUILDING_PRIMARY;
        }
        side->primary[slot] = order->target_index;
        object->as.building.flags |= BUILDING_PRIMARY;
        break;
    }
    case ORDER_TOGGLE_REPAIR: {
        GameObject *object = building_of(world, order->side, order->target_index);
        if (object != NULL) object->as.building.flags ^= BUILDING_REPAIR_ON;
        break;
    }
    case ORDER_SELL: {
        GameObject *object = building_of(world, order->side, order->target_index);
        if (object != NULL) {
            building_sell(world, side, object);
            if (world->data->templates.buildings[object->as.building.template_index].kind != BUILDING_KIND_WALL) {
                world_announce(world, order->side, MESSAGE_SELL);
            }
        }
        break;
    }
    case ORDER_BUILD_PICK: production_pick_building(world, side, order->list[0]); break;
    case ORDER_BUILD_CANCEL: production_cancel_building(world, side, order->list[0]); break;
    case ORDER_PLACE_BUILDING:
        side->building_build.placement_pending = 0;
        production_place_building(world, side, order->list[0], order->building_x, order->building_y);
        break;
    case ORDER_UNIT_PICK: production_pick_unit(world, side, order->list[0]); break;
    case ORDER_UNIT_CANCEL: production_cancel_unit(world, side, order->list[0]); break;
    case ORDER_STARPORT_PICK: production_starport_pick(world, side, order->list[0]); break;
    case ORDER_STARPORT_UNPICK: production_starport_unpick(world, side, order->list[0]); break;
    case ORDER_STARPORT_PURCHASE: production_starport_purchase(world, side); break;
    case ORDER_STARPORT_CANCEL: production_starport_cancel(world, side); break;
    case ORDER_UPGRADE_PICK: production_pick_upgrade(world, side, order->list[0]); break;
    case ORDER_UPGRADE_CANCEL: production_cancel_upgrade(world, side, order->list[0]); break;
    case ORDER_SPECIAL_WEAPON: {
        int kind = order->list[0];
        const Templates *templates = &world->data->templates;
        int slot = -1;
        for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) {
            int type = side->unit_queue[q].type;
            if (type >= 0 && templates->units[type].special_kind == kind && side->unit_queue[q].progress >= PROGRESS_COMPLETE) slot = q;
        }
        if (slot < 0) break;
        int template_index = side->unit_queue[slot].type;
        memset(&side->unit_queue[slot], 0, sizeof side->unit_queue[slot]);
        side->unit_queue[slot].type = -1;
        if (kind == KIND_DEATH_HAND) {
            uint16_t palace = NO_OBJECT;
            for (int k = BUILDING_KIND_PALACE_A; k <= BUILDING_KIND_PALACE_C && palace == NO_OBJECT; k++) {
                int primary = building_primary_slot(k);
                if (primary >= 0) palace = side->primary[primary];
            }
            int x = order->building_x, y = order->building_y;
            int accuracy = world->data->vars.death_hand_accuracy;
            if (accuracy > 0) {
                x += rng_next(&world->rng) % (2 * accuracy) - accuracy;
                y += rng_next(&world->rng) % (2 * accuracy) - accuracy;
            }
            /* 0x486ae0: from the palace's tile (x >> 21, y >> 21) with the
               template's pixel offset (+0x62, +0x63); the palace plays its
               launch animation (flag 0x20) */
            int sx = x, sy = y, offset_x = 0, offset_y = 0;
            if (palace != NO_OBJECT) {
                Building *building = &side_object(side, palace)->as.building;
                const BuildingTemplate *palace_template = &world->data->templates.buildings[building->template_index];
                sx = building->x >> 21;
                sy = building->y >> 21;
                if (sx >= world->map.width) sx = world->map.width - 1;
                if (sy >= world->map.height) sy = world->map.height - 1;
                offset_x = palace_template->exit2_x;
                offset_y = palace_template->exit2_y;
                building->flags |= BUILDING_ONE_SHOT_ACTIVITY;
            }
            world_announce_everyone(world, MESSAGE_DEATH_LAUNCHED);
            uint16_t missile = unit_spawn(world, order->side, template_index, sx, sy, sx, sy, offset_x, offset_y);
            if (missile != NO_OBJECT) {
                Unit *unit = &side_object(side, missile)->as.unit;
                unit->destination_x = (uint8_t)(x < 0 ? 0 : x >= world->map.width ? world->map.width - 1 : x);
                unit->destination_y = (uint8_t)(y < 0 ? 0 : y >= world->map.height ? world->map.height - 1 : y);
                unit->flags &= ~(uint32_t)UNIT_TURRET_LOCKED;
                unit->flags |= UNIT_NOT_DRAWN;    /* hidden for 20 ticks (0x486be4) */
                unit->cargo = 20;
                unit->state = UNIT_STATE_TRAVEL;
            }
        } else if (kind == KIND_ORNITHOPTER) {
            for (int i = 0; i < 3; i++) {
                int ex = order->building_x, ey = order->building_y;
                int facing = delivery_map_edge(world, &ex, &ey, i * 3);    /* 3 tiles apart (0x486a62) */
                uint16_t bird = unit_spawn(world, order->side, template_index, ex, ey, ex, ey, 0, 0);
                if (bird == NO_OBJECT) continue;
                Unit *unit = &side_object(side, bird)->as.unit;
                unit->x = ex << 21;
                unit->y = ey << 21;
                unit->facing = unit->turret_facing = (uint8_t)facing;
                unit->destination_x = order->building_x;
                unit->destination_y = order->building_y;
                unit->cargo = 12;
                unit->flags |= UNIT_STRIKE | UNIT_DELIVERY_FLIGHT;
                unit_set_state(world, side_object(side, bird), UNIT_STATE_TRAVEL);
            }
        } else {
            uint16_t unit;
            production_factory_for(world, side, template_index, true, &unit);
            if (unit != NO_OBJECT && kind == KIND_FREMEN) {
                for (int i = 1; i < world->data->vars.number_of_fremen; i++) {
                    production_factory_for(world, side, template_index, true, &unit);
                }
            }
        }
        break;
    }
    case ORDER_PLAYER_LEFT:
        side->active = false;
        break;
    default:
        break;    /* "Invalid Order Type" */
    }
}
