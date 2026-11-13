#include "core/transport.h"
#include "core/combat.h"
#include "core/delivery.h"
#include "core/movement.h"
#include "core/opponent.h"
#include "core/unit.h"
#include "core/world.h"

#include <stdlib.h>

#define AIR_ALTITUDE (60 << 16)
#define LANDING_ALTITUDE (10 << 16)
#define DESCENT_STEP (1 << 16)       /* one pixel per tick down to 10 (0x4808a1, 0x480aae) */
#define UNIT_FLAG_26 0x4000000u      /* cleared on the carrier at the pick-up (0x480d43); nothing else uses it */

static const UnitTemplate *template_of(const World *world, const Unit *unit)
{
    return &world->data->templates.units[unit->template_index];
}

/* The carrier's request slot +0x29, read as a signed byte (movsx,
   0x4809ae); NULL outside the table. */
static CarryallRequest *request_of(Side *side, const Unit *carrier)
{
    int slot = (int8_t)carrier->cargo;
    return slot >= 0 && slot < CARRYALL_REQUEST_SLOTS ? &side->requests[slot] : NULL;
}

/* 0x455bc0: the first free request slot, or NO_REQUEST when the side has
   no carryall (+0x245c0) or every slot is taken. A unit that already
   waits (state 18) gets slot 0 (xor al, al at 0x455bcc), free or not;
   both callers test the state before, so the answer is never used. */
static int free_request_slot(const Side *side, const Unit *unit)
{
    if (unit->state == UNIT_STATE_WAIT_CARRYALL) return 0;
    if (side->live_carryalls == 0) return NO_REQUEST;
    for (int i = 0; i < side->request_count; i++) {
        if (side->requests[i].status == REQUEST_FREE) return i;
    }
    return NO_REQUEST;
}

int transport_free_request_slot(const Side *side, const Unit *unit)
{
    return free_request_slot(side, unit);
}

bool transport_request(World *world, Side *side, GameObject *object, int state, uint8_t kind)
{
    (void)world;
    Unit *unit = &object->as.unit;
    /* the slot is chosen first (0x455bc0); AddToQueue (0x455c20) then
       frees this unit's pending entries and gives up when one of them is
       further along, so an old pending entry of the unit is not reused */
    int slot = free_request_slot(side, unit);
    if (slot == NO_REQUEST) return false;
    for (int i = 0; i < side->request_count; i++) {
        CarryallRequest *request = &side->requests[i];
        if (request->unit != object->index || request->status == REQUEST_FREE) continue;
        if (request->status != REQUEST_PENDING) return false;
        request->status = REQUEST_FREE;
    }
    CarryallRequest *request = &side->requests[slot];
    request->status = REQUEST_PENDING;
    request->saved_state = state;
    request->age = 0;
    request->pickup_x = unit->tile_x;
    request->pickup_y = unit->tile_y;
    request->drop_x = unit->destination_x;
    request->drop_y = unit->destination_y;
    request->unit = object->index;
    request->kind = kind;    /* AddToQueue's byte argument (0x455d04) */
    return true;
}

/* UnitCellDistanceSquared (0x4082e0): the unit's cell from its 16.16
   position, divided toward zero, against a byte cell. */
static uint32_t unit_cell_distance_squared(const Unit *unit, int x, int y)
{
    int32_t dx = (unit->x / 32) / 65536 - (x & 0xff);
    int32_t dy = (unit->y / 32) / 65536 - (y & 0xff);
    return (uint32_t)(dx * dx + dy * dy);
}

int transport_find_request(World *world, Side *side, const GameObject *carrier)
{
    /* 0x455d20 / 0x455d90: the first waiting request for which no other
       idle carryall without a delivery flight is strictly nearer */
    const Unit *unit = &carrier->as.unit;
    for (int i = 0; i < side->request_count; i++) {
        const CarryallRequest *request = &side->requests[i];
        if (request->status != REQUEST_PENDING) continue;
        uint32_t mine = unit_cell_distance_squared(unit, request->pickup_x, request->pickup_y);
        bool nearest = true;
        for (uint16_t j = side_first(side, OBJECT_UNIT); j != NO_OBJECT; j = side_object(side, j)->next) {
            const Unit *other = &side_object(side, j)->as.unit;
            if (template_of(world, other)->special_kind != KIND_CARRYALL || other->state != UNIT_STATE_IDLE
                || (other->flags & UNIT_DELIVERY_FLIGHT)) continue;
            if (unit_cell_distance_squared(other, request->pickup_x, request->pickup_y) < mine) nearest = false;
        }
        if (nearest) return i;
    }
    return NO_REQUEST;
}

void transport_manage_requests(World *world, Side *side)
{
    /* 0x4560a0: the table shrinks by its last free slot while it is longer
       than the number of carryalls ever added and not removed (+0x2688d,
       delivery carriers included) */
    if (side->request_count > side->carryalls_in_requests && side->request_count > 0
        && side->requests[side->request_count - 1].status == REQUEST_FREE) {
        side->request_count--;
    }
    for (int i = 0; i < side->request_count; i++) {
        CarryallRequest *request = &side->requests[i];
        if (request->status == REQUEST_CANCELLED) request->status = REQUEST_FREE;
        if (request->status != REQUEST_FREE && request->unit != NO_OBJECT) {
            /* the record is read whatever it holds now, as the original does */
            GameObject *object = side_object(side, request->unit);
            Unit *unit = &object->as.unit;
            if (unit->state == UNIT_STATE_DYING) {
                request->status = REQUEST_CANCELLED;
                unit_set_state(world, object, request->saved_state);
            } else if (unit->state != UNIT_STATE_WAIT_CARRYALL && unit->state != 19) {
                request->status = REQUEST_CANCELLED;
            }
        }
        /* pending and assigned requests expire after 80 passes (0x45618b);
           the waiting unit gets its saved state back */
        if (request->status != REQUEST_PENDING && request->status != REQUEST_ASSIGNED) continue;
        if (++request->age < REQUEST_TIMEOUT_PASSES) continue;
        if (request->unit != NO_OBJECT) unit_set_state(world, side_object(side, request->unit), request->saved_state);
        request->status = REQUEST_CANCELLED;
    }
}

/* Idle with a delivery flight: leave over the map edge nearest to the
   next tile (0x4804d0); the edge byte of -4 is stored as 252. */
static void leave_map(World *world, GameObject *carrier)
{
    Unit *unit = &carrier->as.unit;
    int x = unit->next_tile_x, y = unit->next_tile_y;
    delivery_map_edge(world, &x, &y, 0);
    unit->destination_x = (uint8_t)x;
    unit->destination_y = (uint8_t)y;
    unit_set_state(world, carrier, UNIT_STATE_TRAVEL);
}

/* 0x480479..0x480634, the carrier part of the idle state. */
bool transport_carryall_idle(World *world, Side *side, GameObject *carrier)
{
    Unit *unit = &carrier->as.unit;
    if (unit->flags & UNIT_DELIVERY_FLIGHT) {
        if ((unit->flags & UNIT_CARRIED) && !(unit->flags & UNIT_LEAVING)) {
            /* 0x48049b: over the drop tile (next tile, +0x4c/+0x4d) the
               descent starts through SetUnitState (0x486130); not there
               yet, it travels on (0x481473). Both paths leave UpdateUnit's
               switch at once, without the idle target search */
            if (unit->next_tile_x == unit->destination_x && unit->next_tile_y == unit->destination_y) {
                unit_set_state(world, carrier, UNIT_STATE_CARRYALL_JOB);
            } else {
                unit_set_state(world, carrier, UNIT_STATE_TRAVEL);
            }
            return true;
        }
        if (!(unit->flags & UNIT_HEADING_TO_PICKUP)) leave_map(world, carrier);
        return false;
    }
    if (unit->flags & UNIT_CARRIED) {
        /* loaded: set down once the next tile is the drop tile, else fly there */
        const CarryallRequest *request = request_of(side, unit);
        if (request == NULL) return false;
        if (unit->next_tile_x == request->drop_x && unit->next_tile_y == request->drop_y) {
            unit_set_state(world, carrier, UNIT_STATE_CARRYALL_JOB);
        } else {
            unit->flags &= ~(uint32_t)UNIT_HEADING_TO_PICKUP;
            unit->destination_x = request->drop_x;
            unit->destination_y = request->drop_y;
            unit_set_state(world, carrier, UNIT_STATE_TRAVEL);
        }
        return false;
    }
    if (unit->flags & UNIT_HEADING_TO_PICKUP) {
        unit_set_state(world, carrier, UNIT_STATE_CARRYALL_JOB);    /* arrived over the waiting unit */
        return false;
    }
    int slot = transport_find_request(world, side, carrier);
    if (slot == NO_REQUEST) {
        /* circle: the heading creeps round on the phase tick (0x4805b7) */
        if ((world->ticks & 7) == (uint32_t)(carrier->index & 7)) unit->turret_facing = (uint8_t)((unit->turret_facing + 1) & 31);
        unit_fly_to_target(world, side, carrier, true);
        return false;
    }
    CarryallRequest *request = &side->requests[slot];
    unit->destination_x = request->pickup_x;
    unit->destination_y = request->pickup_y;
    unit->target_index = request->unit;
    /* 0x48060d: +0x26 takes the low byte of the request's saved state
       (entry +0x10); the passenger gets it as its state at the drop */
    unit->target_side = (uint8_t)request->saved_state;
    unit->cargo = (uint8_t)slot;
    request->status = REQUEST_ASSIGNED;
    request->carrier = carrier->index;
    unit_set_state(world, carrier, UNIT_STATE_TRAVEL);
    unit->flags |= UNIT_HEADING_TO_PICKUP;
    return false;
}

/* Lower the carrier; true when it reached the landing altitude. */
bool transport_descend(Unit *unit)
{
    if (unit->altitude > LANDING_ALTITUDE) {
        unit->altitude -= DESCENT_STEP;
        if (unit->altitude < LANDING_ALTITUDE) unit->altitude = LANDING_ALTITUDE;
        return false;
    }
    return true;
}

/* State 21 of a delivery carrier (0x4806ef .. 0x4809a9). */
static void delivery_job(World *world, Side *side, GameObject *carrier)
{
    Unit *unit = &carrier->as.unit;
    const UnitTemplate *template = &world->data->templates.units[unit->template_index];
    if (template->special_kind == KIND_FRIGATE && !(unit->flags & UNIT_LEAVING)) {
        int dock_x, dock_y;
        if (!delivery_starport_dock(world, side, &dock_x, &dock_y)) {
            /* the starport is gone: climb and leave (0x48072f) */
            unit->flags = (unit->flags & ~(uint32_t)UNIT_HEADING_TO_PICKUP) | UNIT_LEAVING;
            unit->step = template->speed;
            unit_set_state(world, carrier, UNIT_STATE_RISE);
            return;
        }
        if (unit->next_tile_x != dock_x || unit->next_tile_y != dock_y) {
            /* another starport became the primary: climb and fly there (0x480810) */
            unit_set_state(world, carrier, UNIT_STATE_RISE);
            unit->step = template->speed;
            unit->destination_x = (uint8_t)dock_x;
            unit->destination_y = (uint8_t)dock_y;
            return;
        }
    }
    /* 0x48083e: a carryall whose drop tile filled up while it came down moves
       the drop to the nearest free cell within 8 and climbs again */
    if (unit->altitude != LANDING_ALTITUDE && template->special_kind == KIND_CARRYALL
        && !can_unit_use_square(world, unit->destination_x, unit->destination_y, carrier, side->index, ROUTE_STRICT)) {
        int x = unit->destination_x, y = unit->destination_y;
        movement_free_cell_spiral(world, &x, &y, 8);
        unit->destination_x = (uint8_t)x;
        unit->destination_y = (uint8_t)y;
        unit_set_state(world, carrier, UNIT_STATE_RISE);
        return;
    }
    if (!transport_descend(unit)) return;
    if (delivery_unload(world, side, carrier)) return;
    if (template->special_kind == KIND_FRIGATE) {
        /* 0x4808da: the starport takes orders again */
        side->starport_order_pending = false;
        side->starport_order_total = 0;
    }
    /* 0x4808f1: climb back to 60 pixels, then idle sends it off the map */
    unit_set_state(world, carrier, UNIT_STATE_RISE);
    unit->flags = (unit->flags & ~(uint32_t)(UNIT_CARRIED | UNIT_HEADING_TO_PICKUP)) | UNIT_LEAVING;
    opponent_delivery_landed(world, side->index, unit->ticks_stationary);    /* 0x480920 */
}

/* 0x480a6a..0x480d82 at 10 pixels, loaded: the cargo is set down and gets
   its saved state; its tile becomes a vehicle cell of the side and, for
   a soldier, the infantry side bits as well (the original marks no
   infantry slot); the slot is freed at once and the carrier climbs. */
static void set_cargo_down(World *world, Side *side, GameObject *carrier, GameObject *cargo)
{
    Unit *unit = &carrier->as.unit;
    Unit *load = &cargo->as.unit;
    load->flags &= ~(uint32_t)UNIT_CARRIED;
    load->altitude = 0;
    unit_set_state(world, cargo, unit->target_side);    /* 0x480b26: the state kept in +0x26 */
    if (map_contains(&world->map, load->tile_x, load->tile_y)) {
        MapCell *cell = map_cell(&world->map, load->tile_x, load->tile_y);
        cell->flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | (uint32_t)side->index | CELL_VEHICLE_OR_BUILDING;
    }
    if (template_of(world, load)->infantry && map_contains(&world->map, unit->tile_x, unit->tile_y)) {
        MapCell *cell = map_cell(&world->map, unit->tile_x, unit->tile_y);
        cell->flags = (cell->flags & ~(7u << CELL_INFANTRY_SIDE_SHIFT)) | ((uint32_t)side->index << CELL_INFANTRY_SIDE_SHIFT);
    }
    /* 0x480be2: the entry of +0x29 read unsigned (movzx) is freed */
    side->requests[unit->cargo & 0x1f].status = REQUEST_FREE;
    unit->flags &= ~(uint32_t)UNIT_CARRIED;
    unit_set_state(world, carrier, UNIT_STATE_RISE);
}

/* 0x480c28..0x480d7a at 10 pixels, empty: a cargo that is carried or no
   longer waiting (state 18) sends the carrier up and away; otherwise its
   cell loses the vehicle bit (infantry side bits restored), the carrier
   is loaded, the cargo turns 19 and the request is marked picked up. */
static void pick_cargo_up(World *world, GameObject *carrier, GameObject *cargo, CarryallRequest *request)
{
    Unit *unit = &carrier->as.unit;
    Unit *load = &cargo->as.unit;
    if ((load->flags & UNIT_CARRIED) || load->state != UNIT_STATE_WAIT_CARRYALL) {
        unit->flags = (unit->flags & ~(uint32_t)UNIT_HEADING_TO_PICKUP) | UNIT_LEAVING;
        unit_set_state(world, carrier, UNIT_STATE_RISE);
        return;
    }
    if (map_contains(&world->map, load->tile_x, load->tile_y)) {
        MapCell *cell = map_cell(&world->map, load->tile_x, load->tile_y);
        cell->flags &= ~(uint32_t)CELL_VEHICLE_OR_BUILDING;
        if (cell->flags & CELL_INFANTRY_SLOTS) {
            uint32_t infantry_side = (cell->flags >> CELL_INFANTRY_SIDE_SHIFT) & 7;
            cell->flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | infantry_side;
        }
    }
    unit->flags = (unit->flags & ~UNIT_FLAG_26) | UNIT_CARRIED;
    load->flags |= UNIT_CARRIED;
    load->selected = 0;
    unit_set_state(world, cargo, 19);    /* being carried */
    if (request != NULL) request->status = REQUEST_PICKED_UP;
    unit_set_state(world, carrier, UNIT_STATE_RISE);
}

/* State 21 of a carryall on a request (0x4809ae..0x480d9e). */
void transport_carryall_job(World *world, Side *side, GameObject *carrier)
{
    Unit *unit = &carrier->as.unit;
    if (unit->flags & UNIT_DELIVERY_FLIGHT) {
        delivery_job(world, side, carrier);
        return;
    }
    CarryallRequest *request = request_of(side, unit);
    /* a request called off before the pick-up sends the carrier up */
    if (request != NULL && request->status == REQUEST_CANCELLED && !(unit->flags & UNIT_CARRIED)) {
        unit->flags &= ~(uint32_t)UNIT_HEADING_TO_PICKUP;
        unit_set_state(world, carrier, UNIT_STATE_RISE);
        return;
    }
    /* 0x480a05: a drop tile that has filled up is moved to the nearest
       free cell within 8 (0x4a2ce0), written back into the request, and
       the carrier climbs again; idle then flies it there */
    if ((unit->flags & UNIT_CARRIED)
        && !can_unit_use_square(world, unit->destination_x, unit->destination_y, carrier, side->index, ROUTE_STRICT)) {
        int x = unit->destination_x, y = unit->destination_y;
        movement_free_cell_spiral(world, &x, &y, 8);
        unit->destination_x = (uint8_t)x;
        unit->destination_y = (uint8_t)y;
        if (request != NULL) {
            request->drop_x = (uint8_t)x;
            request->drop_y = (uint8_t)y;
        }
        unit_set_state(world, carrier, UNIT_STATE_RISE);
        return;
    }
    if (unit->target_index == NO_OBJECT) return;    /* "EnemyIndex out of range" */
    GameObject *cargo = side_object(side, unit->target_index);
    /* empty at cruising height: turn to the cargo's facing first (0x480a94) */
    if (unit->altitude == AIR_ALTITUDE && !(unit->flags & UNIT_CARRIED)
        && !unit_turn_aircraft(world, unit, cargo->as.unit.facing)) {
        return;
    }
    if (!transport_descend(unit)) return;
    if (unit->flags & UNIT_CARRIED) {
        set_cargo_down(world, side, carrier, cargo);
        return;
    }
    pick_cargo_up(world, carrier, cargo, request);
}

void transport_wait_for_lift(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    /* 0x482383: any request of this unit with a non-zero status at its
       tile keeps it waiting, a called-off one included until the manager
       frees it */
    bool found = false;
    for (int i = 0; i < side->request_count; i++) {
        const CarryallRequest *request = &side->requests[i];
        if (request->unit == object->index && request->status != REQUEST_FREE
            && request->pickup_x == unit->tile_x && request->pickup_y == unit->tile_y) {
            found = true;
        }
    }
    /* 0x4823a4: without its request the unit falls back to idle but still
       runs the rest of the tick. A waiting unit shows itself (0x487800)
       and, like an idle one, guards only when not hidden or fading. */
    if (!found) unit_set_state(world, object, UNIT_STATE_IDLE);
    unit->ticks_stationary = 0;
    if (unit_is_hidden(unit)) unit_decloak(unit);
    if ((world->ticks & 7) != (uint32_t)(object->index & 7) && unit->target_index == NO_OBJECT) return;
    if (unit_is_hidden(unit)) return;
    unit_guard_fire(world, side, object);
}
