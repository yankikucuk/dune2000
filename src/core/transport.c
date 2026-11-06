#include "core/transport.h"
#include "core/combat.h"
#include "core/delivery.h"
#include "core/movement.h"
#include "core/unit.h"
#include "core/world.h"

#include <stdlib.h>

#define AIR_ALTITUDE (60 << 16)
#define LANDING_ALTITUDE (10 << 16)
#define DESCENT_STEP (1 << 16)       /* one pixel per tick down to 10 (0x4808a1, 0x480aae) */

static const UnitTemplate *template_of(const World *world, const Unit *unit)
{
    return &world->data->templates.units[unit->template_index];
}

static int64_t tile_distance_squared(int ax, int ay, int bx, int by)
{
    int64_t dx = ax - bx, dy = ay - by;
    return dx * dx + dy * dy;
}

bool transport_request(World *world, Side *side, GameObject *object, int state)
{
    Unit *unit = &object->as.unit;
    if (unit->state == UNIT_STATE_WAIT_CARRYALL || side->live_carryalls <= 0 || side->request_count == 0) return false;
    int slot = NO_REQUEST;
    for (int i = 0; i < side->request_count; i++) {
        CarryallRequest *request = &side->requests[i];
        if (request->status != REQUEST_FREE && request->unit == object->index) {
            if (request->status == REQUEST_PENDING) request->status = REQUEST_FREE;
            else return false;
        }
    }
    for (int i = 0; i < side->request_count; i++) {
        if (side->requests[i].status == REQUEST_FREE) {
            slot = i;
            break;
        }
    }
    if (slot == NO_REQUEST) return false;
    CarryallRequest *request = &side->requests[slot];
    request->status = REQUEST_PENDING;
    request->saved_state = state;
    request->age = 0;
    request->pickup_x = unit->tile_x;
    request->pickup_y = unit->tile_y;
    request->drop_x = unit->destination_x;
    request->drop_y = unit->destination_y;
    request->unit = object->index;
    request->carrier = NO_OBJECT;
    request->kind = 100;
    unit_set_state(world, object, UNIT_STATE_WAIT_CARRYALL);
    (void)world;
    return true;
}

int transport_find_request(World *world, Side *side, const GameObject *carrier)
{
    const Unit *unit = &carrier->as.unit;
    for (int i = 0; i < side->request_count; i++) {
        const CarryallRequest *request = &side->requests[i];
        if (request->status != REQUEST_PENDING) continue;
        int64_t mine = tile_distance_squared(unit->tile_x, unit->tile_y, request->pickup_x, request->pickup_y);
        bool nearest = true;
        for (uint16_t j = side_first(side, OBJECT_UNIT); j != NO_OBJECT && nearest; j = side_object(side, j)->next) {
            if (j == carrier->index) continue;
            const Unit *other = &side_object(side, j)->as.unit;
            if (template_of(world, other)->special_kind != KIND_CARRYALL || other->state != UNIT_STATE_IDLE
                || (other->flags & UNIT_DELIVERY_FLIGHT)) continue;
            if (tile_distance_squared(other->tile_x, other->tile_y, request->pickup_x, request->pickup_y) < mine) nearest = false;
        }
        if (nearest) return i;
    }
    return NO_REQUEST;
}

void transport_manage_requests(World *world, Side *side)
{
    if (side->request_count > side->live_carryalls && side->request_count > 0
        && side->requests[side->request_count - 1].status == REQUEST_FREE) {
        side->request_count--;
    }
    for (int i = 0; i < side->request_count; i++) {
        CarryallRequest *request = &side->requests[i];
        if (request->status == REQUEST_CANCELLED) request->status = REQUEST_FREE;
        if (request->status == REQUEST_FREE || request->unit == NO_OBJECT) continue;
        GameObject *object = side_object(side, request->unit);
        Unit *unit = &object->as.unit;
        if (object->kind != OBJECT_UNIT || unit->state == UNIT_STATE_DYING) {
            request->status = REQUEST_CANCELLED;
            continue;
        }
        if (unit->state != UNIT_STATE_WAIT_CARRYALL && unit->state != 19) {
            request->status = REQUEST_CANCELLED;
            continue;
        }
        if (++request->age >= REQUEST_TIMEOUT_PASSES && request->status == REQUEST_PENDING) {
            unit_set_state(world, object, request->saved_state);
            request->status = REQUEST_CANCELLED;
        }
    }
}

static void leave_map(World *world, Side *side, GameObject *carrier)
{
    Unit *unit = &carrier->as.unit;
    int x = unit->tile_x, y = unit->tile_y;
    delivery_map_edge(world, &x, &y, 0);
    unit->destination_x = (uint8_t)x;
    unit->destination_y = (uint8_t)y;
    unit->flags |= UNIT_LEAVING;
    unit_set_state(world, carrier, UNIT_STATE_TRAVEL);
    (void)side;
}

bool transport_carryall_idle(World *world, Side *side, GameObject *carrier)
{
    Unit *unit = &carrier->as.unit;
    if (unit->flags & UNIT_DELIVERY_FLIGHT) {
        if ((unit->flags & UNIT_CARRIED) && !(unit->flags & UNIT_LEAVING)) {
            if (unit->tile_x == unit->destination_x && unit->tile_y == unit->destination_y) {
                unit->state = UNIT_STATE_CARRYALL_JOB;
            } else {
                unit_set_state(world, carrier, UNIT_STATE_TRAVEL);
            }
            return true;
        }
        if (!(unit->flags & UNIT_HEADING_TO_PICKUP)) leave_map(world, side, carrier);
        return true;
    }
    if (unit->flags & UNIT_CARRIED) {
        /* loaded: fly to the drop tile, set down when over it */
        int slot = unit->cargo;
        const CarryallRequest *request = slot < CARRYALL_REQUEST_SLOTS ? &side->requests[slot] : NULL;
        int drop_x = request ? request->drop_x : unit->destination_x;
        int drop_y = request ? request->drop_y : unit->destination_y;
        if (unit->tile_x == drop_x && unit->tile_y == drop_y) {
            unit->state = UNIT_STATE_CARRYALL_JOB;
        } else {
            unit->flags &= ~(uint32_t)UNIT_HEADING_TO_PICKUP;
            unit->destination_x = (uint8_t)drop_x;
            unit->destination_y = (uint8_t)drop_y;
            unit_set_state(world, carrier, UNIT_STATE_TRAVEL);
        }
        return true;
    }
    if (unit->flags & UNIT_HEADING_TO_PICKUP) {
        unit->state = UNIT_STATE_CARRYALL_JOB;      /* arrived over the waiting unit */
        return true;
    }
    int slot = transport_find_request(world, side, carrier);
    if (slot == NO_REQUEST) {
        if ((world->ticks & 7) == (uint32_t)(carrier->index & 7)) unit->turret_facing = (uint8_t)((unit->turret_facing + 1) & 31);
        unit_fly_to_target(world, side, carrier, true);
        return true;
    }
    CarryallRequest *request = &side->requests[slot];
    request->status = REQUEST_ASSIGNED;
    request->carrier = carrier->index;
    unit->destination_x = request->pickup_x;
    unit->destination_y = request->pickup_y;
    unit->target_index = request->unit;
    unit->target_side = side->index;
    unit->cargo = (uint8_t)slot;
    unit->flags |= UNIT_HEADING_TO_PICKUP;
    unit_set_state(world, carrier, UNIT_STATE_TRAVEL);
    return true;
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

void transport_carryall_job(World *world, Side *side, GameObject *carrier)
{
    Unit *unit = &carrier->as.unit;
    if (unit->flags & UNIT_DELIVERY_FLIGHT) {
        if (!delivery_unload(world, side, carrier)) leave_map(world, side, carrier);
        return;
    }
    GameObject *cargo = unit->target_index != NO_OBJECT ? side_object(side, unit->target_index) : NULL;
    int slot = unit->cargo;
    CarryallRequest *request = slot < CARRYALL_REQUEST_SLOTS ? &side->requests[slot] : NULL;
    if (cargo == NULL || cargo->kind != OBJECT_UNIT || cargo->as.unit.state == UNIT_STATE_DYING || request == NULL) {
        unit->flags &= ~(uint32_t)(UNIT_CARRIED | UNIT_HEADING_TO_PICKUP);
        unit->target_index = NO_OBJECT;
        unit->altitude = AIR_ALTITUDE;
        unit_set_state(world, carrier, UNIT_STATE_IDLE);
        return;
    }
    Unit *load = &cargo->as.unit;
    if (unit->flags & UNIT_CARRIED) {
        /* set the cargo down when the cell below is free for it */
        if (!can_unit_use_square(world, unit->tile_x, unit->tile_y, cargo, side->index, ROUTE_STRICT)) {
            int x, y;
            if (find_free_neighbour_of(world, carrier, side->index, &x, &y)) {
                unit->destination_x = (uint8_t)x;
                unit->destination_y = (uint8_t)y;
                unit->altitude = AIR_ALTITUDE;
                unit_set_state(world, carrier, UNIT_STATE_TRAVEL);
            }
            return;
        }
        if (!transport_descend(unit)) return;
        load->flags &= ~(uint32_t)UNIT_CARRIED;
        load->altitude = 0;
        load->x = (unit->tile_x * TILE_PIXELS + 16) << 16;
        load->y = (unit->tile_y * TILE_PIXELS + 16) << 16;
        load->tile_x = load->next_tile_x = unit->tile_x;
        load->tile_y = load->next_tile_y = unit->tile_y;
        load->steps_left = 0;
        load->flags &= ~(uint32_t)UNIT_BLOCK_TO_MARKED;
        unit_claim_cells(world, cargo, side->index);
        load->state = request->saved_state;
        load->previous_state = 1;
        if (template_of(world, load)->special_kind == KIND_HARVESTER && load->state == UNIT_STATE_WAIT_CARRYALL) {
            load->state = UNIT_STATE_HARVESTER_DRIVE;
        }
        request->status = REQUEST_CANCELLED;
        unit->flags &= ~(uint32_t)(UNIT_CARRIED | UNIT_HEADING_TO_PICKUP);
        unit->target_index = NO_OBJECT;
        unit_set_state(world, carrier, UNIT_STATE_RISE);
        return;
    }
    /* picking up: the unit must still be waiting under the carrier */
    if (load->state != UNIT_STATE_WAIT_CARRYALL || load->tile_x != unit->tile_x || load->tile_y != unit->tile_y) {
        unit->flags &= ~(uint32_t)UNIT_HEADING_TO_PICKUP;
        unit->target_index = NO_OBJECT;
        request->status = REQUEST_CANCELLED;
        unit_set_state(world, carrier, UNIT_STATE_IDLE);
        return;
    }
    /* turn to the cargo's facing first, then come down (0x480a94) */
    if (unit_turn_body(world, unit, load->facing)) return;
    if (!transport_descend(unit)) return;
    unit_release_cells(world, cargo, side->index);
    load->flags |= UNIT_CARRIED;
    load->selected = 0;
    load->state = 19;                       /* being carried */
    unit->flags |= UNIT_CARRIED;
    unit->flags &= ~(uint32_t)UNIT_HEADING_TO_PICKUP;
    unit->destination_x = request->drop_x;
    unit->destination_y = request->drop_y;
    unit_set_state(world, carrier, UNIT_STATE_RISE);
}

void transport_wait_for_lift(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    bool found = false;
    for (int i = 0; i < side->request_count; i++) {
        const CarryallRequest *request = &side->requests[i];
        if (request->unit == object->index && request->status != REQUEST_FREE && request->status != REQUEST_CANCELLED
            && request->pickup_x == unit->tile_x && request->pickup_y == unit->tile_y) {
            found = true;
        }
    }
    if (!found) {
        unit_set_state(world, object, UNIT_STATE_IDLE);
        return;
    }
    unit->ticks_stationary = 0;
    if ((world->ticks & 7) == (uint32_t)(object->index & 7) || unit->target_index != NO_OBJECT) {
        unit_guard_fire(world, side, object);
    }
}
