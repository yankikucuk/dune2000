#include "core/delivery.h"
#include "core/transport.h"
#include "core/building.h"
#include "core/credits.h"
#include "core/production.h"
#include "core/unit.h"
#include "core/world.h"

#include <stdio.h>
#include <string.h>

#define SPECIAL_ID_FRIGATE_TEMPLATE 14     /* 0x6cec26 */
#define SPECIAL_ID_CARRYALL_TEMPLATE 17    /* 0x6cec29 */
#define CARRYALL_UNLOAD_INTERVAL 4
#define FRIGATE_UNLOAD_INTERVAL 8
#define CARRYALL_RELOCATE_TRIES 40
#define CARRYALL_GIVE_UP_TRIES 80
#define OCCUPANCY_MASK 0x3f8u
#define FRIGATE_OCCUPANCY_MASK 0x3e8u

/* 0x486510: the cell a unit just set down by a carryall drives to. The
   3 x 3 box around (x, y), clipped to the map, is scanned row by row and
   the last cell that is unoccupied (0x3f8) and drivable wins, which
   favours the lower right. With none, the last drivable cell whose
   occupant side bits are the side's and that does not hold a building
   alone (0x3f8 == 0x10) is written, but the scan still reports failure. */
static bool landing_cell(const World *world, int side, int *x, int *y)
{
    int first_x = *x - 1 > 0 ? *x - 1 : 0;
    int first_y = *y - 1 > 0 ? *y - 1 : 0;
    int end_x = *x + 2 < world->map.width ? *x + 2 : world->map.width;
    int end_y = *y + 2 < world->map.height ? *y + 2 : world->map.height;
    bool found = false;
    for (int row = first_y; row < end_y; row++) {
        for (int column = first_x; column < end_x; column++) {
            uint32_t flags = world->map.cells[row * world->map.width + column].flags;
            if ((flags & OCCUPANCY_MASK) == 0 && (flags & CELL_DRIVE_ON)) {
                *x = column;
                *y = row;
                found = true;
            }
        }
    }
    if (found) return true;
    for (int row = first_y; row < end_y; row++) {
        for (int column = first_x; column < end_x; column++) {
            uint32_t flags = world->map.cells[row * world->map.width + column].flags;
            if ((int)(flags & CELL_OCCUPANT_SIDE_MASK) == side && (flags & OCCUPANCY_MASK) != 0x10
                && (flags & CELL_DRIVE_ON)) {
                *x = column;
                *y = row;
            }
        }
    }
    return false;
}

bool delivery_add(World *world, Side *side, int x, int y, int kind, int action, const uint8_t *units, int32_t due_tick)
{
    (void)world;
    for (int i = 0; i < DELIVERY_SLOTS; i++) {
        Delivery *delivery = &side->deliveries[i];
        if (delivery->active) continue;
        uint8_t previous_action = delivery->action;
        memset(delivery, 0, sizeof *delivery);
        delivery->active = 1;
        delivery->x = (uint8_t)x;
        delivery->y = (uint8_t)y;
        delivery->kind = (uint8_t)kind;
        delivery->action = action == DELIVERY_ACTION_UNCHANGED ? previous_action : (uint8_t)action;
        delivery->due_tick = due_tick;
        int n = 0;
        while (n < DELIVERY_UNITS - 1 && units[n] != DELIVERY_END) {
            delivery->units[n] = units[n];
            n++;
        }
        delivery->units[n] = DELIVERY_END;
        return true;
    }
    return false;
}

int delivery_map_edge(const World *world, int *x, int *y, int margin)
{
    int width = world->map.width, height = world->map.height;
    int offset = margin + 4;
    /* compared unsigned (0x486983): a coordinate already outside the map,
       whose distance is negative, never counts as the nearer one */
    uint32_t distance_x = (uint32_t)(*x > width / 2 ? width - *x : *x);
    uint32_t distance_y = (uint32_t)(*y > height / 2 ? height - *y : *y);
    if (distance_x < distance_y) {
        if (*x > width / 2) {
            *x = width + offset;
            return 24;
        }
        *x = -offset;
        return 8;
    }
    if (*y > height / 2) {
        *y = height + offset;
        return 0;
    }
    *y = -offset;
    return 16;
}

bool delivery_starport_dock(const World *world, const Side *side, int *x, int *y)
{
    (void)world;
    uint16_t starport = side->primary[building_primary_slot(BUILDING_KIND_STARPORT)];
    if (starport == NO_OBJECT) return false;
    const Building *building = &side_object_const(side, starport)->as.building;
    *x = building_tile_x(building) + 1;
    *y = (building->y >> 16) / TILE_PIXELS - 2;
    return true;
}

/* 0x457297: the listed units, counted over the first 0x28 entries up to
   the first 0xff (delivered ones included). */
static int listed_units(const Delivery *delivery)
{
    int count = 0;
    for (int i = 0; i < DELIVERY_UNITS && delivery->units[i] != DELIVERY_END; i++) count++;
    return count;
}

/* Create the transport at the map edge and send it to the drop tile
   (0x457001..0x4572c4). Returns false when ModelAddUnit refuses; the
   caller decides what that means for the entry. */
static bool launch(World *world, Side *side, Delivery *delivery, int slot, int template_index, int target_x, int target_y)
{
    int entry_x = target_x, entry_y = target_y;
    int facing = delivery_map_edge(world, &entry_x, &entry_y, 0);
    uint16_t index = unit_spawn(world, side->index, template_index, entry_x, entry_y, entry_x, entry_y, 0, 0);
    if (index == NO_OBJECT) return false;
    /* transports do not count as built (0x457057..); the carryall leaves
       the class-2 count too, the frigate does not (0x457192) */
    side->units_created--;
    side->units_created_per_template[template_index]--;
    if (delivery->kind == DELIVERY_CARRYALL) side->live_carryalls--;
    Unit *unit = &side_object(side, index)->as.unit;
    unit->destination_x = (uint8_t)target_x;
    unit->destination_y = (uint8_t)target_y;
    unit->x = entry_x << 21;
    unit->y = entry_y << 21;
    unit->facing = unit->turret_facing = (uint8_t)facing;
    if (side->index == world->local_side && delivery->kind == DELIVERY_CARRYALL && delivery->action != 4) {
        world_announce(world, side->index, MESSAGE_REINFORCE);
    }
    if (delivery->kind == DELIVERY_FRIGATE) side->starport_order_pending = true;    /* +0x262a5, 0x45726d */
    unit->ticks_stationary = (uint8_t)slot;         /* +0x2c: delivery slot */
    unit->flags |= UNIT_CARRIED | UNIT_HEADING_TO_PICKUP | UNIT_DELIVERY_FLIGHT | UNIT_DELIVERY_CARRIER;    /* 0x8000b00 */
    if (listed_units(delivery) == 1 && delivery->kind == DELIVERY_CARRYALL) unit->flags |= UNIT_SINGLE_DELIVERY;
    unit_set_state(world, side_object(side, index), UNIT_STATE_TRAVEL);
    return true;
}

/* 0x456e61: every tick while a frigate is due, the voice for the quarter of
   StarportFrigateDelay that is left (FRIGATEIN5 .. FRIGATEIN2, FRIGATEIN1
   once it is due), unique and spaced by half the delay, so each one is
   heard once on the way down. */
static void frigate_countdown(World *world, Side *side, const Delivery *delivery)
{
    uint32_t delay = (uint32_t)world->data->vars.starport_frigate_delay;
    uint32_t now = world->ticks;
    int number;
    if ((uint32_t)delivery->due_tick <= now) {
        number = 1;
    } else {
        uint32_t remaining = (uint32_t)delivery->due_tick - now;
        number = remaining < delay / 4 ? 2 : remaining < delay / 2 ? 3 : remaining < delay * 3 / 4 ? 4 : 5;
    }
    static const char PREFIX[3] = {'S', 'H', 'O'};
    char key[24];
    snprintf(key, sizeof key, "%c_FRIGATEIN%d", PREFIX[side->house < 3 ? side->house : 0], number);
    int interval = (int)(delay / 2 > 32767 ? 32767 : delay / 2);
    world_voice(world, side->index, uib_find_key(&world->data->samples, key), true, interval, 0);
}

/* DeliveryTick (0x456e10) for one side, every eighth tick: the countdown
   speech of a waiting frigate, then every due entry is dispatched (f_2 = 1)
   and its carrier created. A carryall that cannot be created ends the
   whole tick and its entry is never tried again; a frigate waits while one
   is still alive (the entry goes back to waiting), refunds the open order
   total and ends the tick without a primary starport (the entry stays
   dispatched), and is lost when it cannot be created. A carrier kind other
   than 1 or 2 ends the tick. */
void delivery_tick(World *world, Side *side)
{
    const Templates *templates = &world->data->templates;
    for (int slot = 0; slot < DELIVERY_SLOTS; slot++) {
        Delivery *delivery = &side->deliveries[slot];
        if (!delivery->active || delivery->launched) continue;
        if (side->index == world->local_side && delivery->kind == DELIVERY_FRIGATE) frigate_countdown(world, side, delivery);
        if ((uint32_t)delivery->due_tick > world->ticks) continue;
        delivery->launched = 1;
        if (delivery->kind == DELIVERY_CARRYALL) {
            int carryall = templates->special_ids[SPECIAL_ID_CARRYALL_TEMPLATE];
            if (carryall == 0xff) continue;    /* the shipped data names it */
            if (!launch(world, side, delivery, slot, carryall, delivery->x, delivery->y)) return;    /* 0x457051 */
            continue;
        }
        if (delivery->kind != DELIVERY_FRIGATE) return;    /* 0x45711e */
        int frigate = templates->special_ids[SPECIAL_ID_FRIGATE_TEMPLATE];
        if (frigate == 0xff) continue;
        if (side->live_units_per_template[frigate] != 0) {
            delivery->launched = 0;    /* 0x4572fa: wait while one is alive */
            continue;
        }
        int target_x, target_y;
        if (!delivery_starport_dock(world, side, &target_x, &target_y)) {
            /* 0x4572eb: RefundStarportOrder 0x4579e0 pays the open order
               total back and the pass ends here */
            production_starport_refund(world, side);
            return;
        }
        launch(world, side, delivery, slot, frigate, target_x, target_y);    /* refused: the order is lost */
    }
}

bool delivery_unload(World *world, Side *side, GameObject *carrier)
{
    Unit *unit = &carrier->as.unit;
    int slot = unit->ticks_stationary;
    if (slot < 0 || slot >= DELIVERY_SLOTS) return false;
    Delivery *delivery = &side->deliveries[slot];
    int interval = delivery->kind == DELIVERY_FRIGATE ? FRIGATE_UNLOAD_INTERVAL : CARRYALL_UNLOAD_INTERVAL;
    if (world->ticks % (uint32_t)interval != 0) return true;
    int x = unit->next_tile_x, y = unit->next_tile_y;
    if (!map_contains(&world->map, x, y)) {
        delivery->active = 0;
        return false;
    }
    uint32_t flags = map_cell(&world->map, x, y)->flags;
    bool blocked = delivery->kind == DELIVERY_CARRYALL ? (flags & OCCUPANCY_MASK) != 0 : (flags & FRIGATE_OCCUPANCY_MASK) != 0;
    if (blocked) {
        unit->ticks_since_shot++;    /* +0x2b: blocked-drop wait */
        if (unit->ticks_since_shot > CARRYALL_RELOCATE_TRIES && delivery->kind == DELIVERY_CARRYALL) {
            unit_set_state(world, carrier, UNIT_STATE_RISE);
            return true;
        }
        if (unit->ticks_since_shot > CARRYALL_GIVE_UP_TRIES) {
            delivery->active = 0;
            return false;
        }
        return true;
    }
    unit->ticks_since_shot = 0;
    int entry = 0;
    while (entry < DELIVERY_UNITS && delivery->units[entry] == DELIVERY_UNIT_DELIVERED) entry++;
    if (entry >= DELIVERY_UNITS || delivery->units[entry] == DELIVERY_END) {
        delivery->active = 0;
        return false;
    }
    int template_index = delivery->units[entry];
    bool skip = world->difficulty == 0 && (entry & 1) && world->diplomacy[side->index][world->local_side] != 0;
    if (!skip) {
        uint16_t index = unit_spawn(world, side->index, template_index, x, y, x, y, 0, 0);
        if (index != NO_OBJECT) {
            GameObject *object = side_object(side, index);
            Unit *fresh = &object->as.unit;
            fresh->facing = unit->facing;
            const UnitTemplate *template = &world->data->templates.units[template_index];
            /* 0x48683e: a harvester heads for spice afterwards; one set
               down by a carryall belongs to the refinery nearest the drop
               tile (0x4a2b80) and first drives next to that refinery's
               dock, a frigate's to the least used refinery (unit_spawn,
               0x4a2a80) */
            int landing_x = x, landing_y = y;
            if (template->special_kind == KIND_HARVESTER) {
                fresh->state = UNIT_STATE_HARVESTER_DRIVE;
                fresh->previous_state = UNIT_STATE_HARVESTER_DRIVE;
                if (delivery->kind == DELIVERY_CARRYALL) {
                    uint16_t refinery = unit_nearest_refinery(world, side, x, y);
                    if (refinery != NO_OBJECT) {
                        const Building *building = &side_object(side, refinery)->as.building;
                        const BuildingTemplate *dock = &world->data->templates.buildings[building->template_index];
                        fresh->refinery_index = refinery;
                        landing_x = building->origin_x + dock->exit_x;
                        landing_y = building->origin_y + dock->exit_y;
                    }
                }
            } else {
                fresh->previous_state = UNIT_STATE_IDLE;
            }
            if (delivery->kind == DELIVERY_CARRYALL) {
                landing_cell(world, side->index, &landing_x, &landing_y);
                fresh->destination_x = (uint8_t)landing_x;
                fresh->destination_y = (uint8_t)landing_y;
                unit_set_state(world, object, UNIT_STATE_TRAVEL);
            } else if (template->special_kind != KIND_CARRYALL) {
                unit_set_state(world, object, UNIT_STATE_LEAVE_PAD);
            }
            fresh->flags |= UNIT_FRESH_DELIVERY;
            if (entry + 1 >= DELIVERY_UNITS || delivery->units[entry + 1] == DELIVERY_END) {
                fresh->flags |= UNIT_LAST_OF_DELIVERY;
            }
            fresh->deviation_timer = (uint8_t)slot;
        }
    }
    delivery->units[entry] = DELIVERY_UNIT_DELIVERED;
    return true;
}

bool delivery_landing_cell(const World *world, int side, int *x, int *y)
{
    return landing_cell(world, side, x, y);
}
