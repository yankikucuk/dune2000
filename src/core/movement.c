#include "core/movement.h"
#include "core/route_finder.h"
#include "core/building.h"
#include "core/combat.h"
#include "core/specials.h"
#include "core/unit.h"
#include "core/world.h"

#include <stdlib.h>
#include <string.h>

#define OCCUPANCY_MASK 0x3f8u          /* bits 3..9: vehicle / building and infantry slots */
#define INFANTRY_SLOT_MASK 0x3e0u
#define UNIT_OCCUPANCY_MASK 0x3e8u     /* bit 3 and the infantry slots: units, not buildings */
#define SLOT_COUNT 5
#define STATE_TRAVEL 7
#define STATE_ATTACK_UNIT 4
#define STATE_ATTACK_BUILDING 5
#define STATE_ATTACK_TILE_ON_ROUTE 10
#define STATE_RETURN_TO_REFINERY 13
#define STATE_DYING 17
#define STATE_REPAIR_PAD 24
#define BIG_TURN_LOW 7
#define BIG_TURN_HIGH 24

/* Pixel offsets of the five infantry slots inside a tile (table 0x4d4090). */
static const int SLOT_OFFSET_X[SLOT_COUNT] = {16, 23, 23, 7, 7};
static const int SLOT_OFFSET_Y[SLOT_COUNT] = {21, 14, 26, 26, 14};

static MapCell *cell_at(World *world, int x, int y)
{
    return map_cell(&world->map, x, y);
}

static bool is_hostile(const World *world, int side, int occupant)
{
    return world->diplomacy[side][occupant] != 0;
}

static const UnitTemplate *template_of(const World *world, const Unit *unit)
{
    return &world->data->templates.units[unit->template_index];
}

unsigned free_infantry_slot_mask(uint32_t cell_flags)
{
    for (unsigned mask = 0x200; mask >= 0x20; mask >>= 1) {
        if ((cell_flags & mask) == 0) {
            return mask;
        }
    }
    return 0;
}

static int slot_of_mask(unsigned mask)
{
    for (int slot = 0; slot < SLOT_COUNT; slot++) {
        if (mask == (0x20u << slot)) {
            return slot;
        }
    }
    return 0;
}

bool movement_free_cell_spiral(const World *world, int *x, int *y, int radius)
{
    static const int DX[4] = {-1, 0, 1, 0};        /* 0x4e710c */
    static const int DY[4] = {0, 1, 0, -1};        /* 0x4e7110 */
    static const int GROWTH[4] = {0, 1, 0, 1};     /* 0x4e7114 */
    int cx = *x, cy = *y;
    int limit = radius * 2 + 2, leg = 1, left = 1, direction = 0;
    while (leg < limit) {
        cx += DX[direction];
        cy += DY[direction];
        if (cx >= 0 && cy >= 0 && cx < world->map.width - 1 && cy < world->map.height - 1) {
            uint32_t flags = world->map.cells[cy * world->map.width + cx].flags;
            if ((flags & 0x63f8u) == (CELL_DRIVE_ON | CELL_WALK_ON)) {
                *x = cx;
                *y = cy;
                return true;
            }
        }
        if (--left == 0) {
            leg += GROWTH[direction];
            direction = (direction + 1) & 3;
            left = leg;
        }
    }
    return false;
}

/* 0x4863c0: the unit is about to leave its cell: a step is under way
   (+0x4f), a route is stored (+0x74) or it travels (state 7). */
static bool unit_is_on_its_way(const Unit *unit)
{
    return unit->steps_left != 0 || unit->waypoint_count != 0 || unit->state == STATE_TRAVEL;
}

/* 0x4461b9 / 0x446233: the unit UnitAtPoint (0x4a1e70) finds at the
   top-left pixel of the cell (on an infantry cell the soldier nearest to
   that corner) must be on its way; no unit there refuses the cell. */
static bool occupant_is_on_its_way(World *world, int x, int y)
{
    int found_side;
    const GameObject *occupant = combat_unit_on_tile(world, x << 5, y << 5, false, &found_side);
    return occupant != NULL && unit_is_on_its_way(&occupant->as.unit);
}

/* GetUnit (0x4a12a0): the record `index` of `side` when it holds a unit.
   The original reads the record without a bounds check; an index outside
   the pool (never seen for a live target) is treated as no unit here. */
static const GameObject *live_unit(const World *world, int side, uint16_t index)
{
    if (side < 0 || side >= SIDE_COUNT || index >= SIDE_POOL_SIZE) return NULL;
    const GameObject *object = side_object_const(&world->sides[side], index);
    return object->kind == OBJECT_UNIT ? object : NULL;
}

/* GetBuilding (0x4a1330): the record `index` of an active `side` when it
   holds a building; NULL for NO_OBJECT. */
static const GameObject *live_building(const World *world, int side, uint16_t index)
{
    if (index == NO_OBJECT || side < 0 || side >= SIDE_COUNT || index >= SIDE_POOL_SIZE) return NULL;
    const Side *owner = &world->sides[side];
    if (!owner->active) return NULL;
    const GameObject *object = side_object_const(owner, index);
    return object->kind == OBJECT_BUILDING ? object : NULL;
}

/* UnitCoversTile (0x4a1e00): the unit stands on (x, y) or has reserved it
   (flag bit 28); never for carryalls, frigates, ornithopters, the Death
   Hand, sandworms, nor for aircraft, carried or consumed units
   (flags 0x400140). */
static bool unit_covers_tile(const World *world, const Unit *unit, int x, int y)
{
    bool on_tile = unit->tile_x == x && unit->tile_y == y;
    bool reserved = (unit->flags & UNIT_BLOCK_TO_MARKED) && unit->next_tile_x == x && unit->next_tile_y == y;
    if (!on_tile && !reserved) return false;
    int kind = template_of(world, unit)->special_kind;
    if (kind == KIND_CARRYALL || kind == KIND_FRIGATE || kind == KIND_ORNITHOPTER || kind == KIND_DEATH_HAND
        || kind == KIND_SANDWORM) {
        return false;
    }
    return (unit->flags & (UNIT_AIR | UNIT_CARRIED | UNIT_CONSUMED)) == 0;
}

/* BuildingCoversTile (0x4a2170): (x, y) lies inside the building's box
   (+0x16..+0x19) and on a cell of its template's solid mask (+0x54). */
static bool building_covers_tile(const World *world, const Building *building, int x, int y)
{
    if (x < building->origin_x || y < building->origin_y || x > building->far_x || y > building->far_y) {
        return false;
    }
    uint32_t solid = world->data->templates.buildings[building->template_index].solid_mask;
    int column = x - building->origin_x, row = y - building->origin_y;
    if (column >= 4 || row >= 4) return false;
    return (solid >> (row * 4 + column)) & 1u;
}

/* The state rules of CanUnitUseSquare (0x445fb2..0x44609d). Each one
   only ever grants a cell; when it does not apply the general rules
   decide, as the original falls through to 0x4460a2 instead of
   refusing. */
static bool state_grants_square(const World *world, const Unit *unit, int x, int y, uint32_t flags, int side)
{
    int occupant = (int)(flags & CELL_OCCUPANT_SIDE_MASK);
    if (unit->state == STATE_REPAIR_PAD) {
        /* 0x445fba: a free cell of an own building, covered by the very
           building the unit is heading for (+0x5a) */
        if ((flags & UNIT_OCCUPANCY_MASK) || !(flags & CELL_BUILDING) || occupant != side) return false;
        const GameObject *building = live_building(world, side, unit->repair_pad_index);
        return building != NULL && building_covers_tile(world, &building->as.building, x, y);
    }
    if (unit->state == STATE_ATTACK_BUILDING) {
        /* 0x44600a: a cell covered by the target building */
        if (!(flags & CELL_BUILDING)) return false;
        const GameObject *target = live_building(world, unit->target_side, unit->target_index);
        return target != NULL && building_covers_tile(world, &target->as.building, x, y);
    }
    if (unit->state == STATE_ATTACK_UNIT) {
        /* 0x446036: a cell farther than one tile that holds the target
           unit */
        if (abs(x - unit->tile_x) <= 1 && abs(y - unit->tile_y) <= 1) return false;
        if (!(flags & UNIT_OCCUPANCY_MASK)) return false;
        const GameObject *target = live_unit(world, unit->target_side, unit->target_index);
        return target != NULL && unit_covers_tile(world, &target->as.unit, x, y);
    }
    return false;
}

/* Route mode 0 (0x4460ae): free cells, or infantry joining own infantry
   with a slot left, or a crusher rolling over hostile infantry. */
static bool strict_square(uint32_t flags, bool infantry, bool crusher, bool own, bool hostile)
{
    if (flags & (CELL_VEHICLE_OR_BUILDING | CELL_BUILDING)) return false;
    if (!(flags & INFANTRY_SLOT_MASK)) return true;
    if (infantry) return own && free_infantry_slot_mask(flags) != 0;
    return crusher && hostile;
}

/* Route mode 1 (0x44613e): as mode 0, but a friendly occupant that is on
   its way does not block the plan. Bit 3 is not tested for infantry
   joining own infantry (0x446176); a hostile occupant takes the crusher
   test of mode 2 (0x4462ea). The second `occupied == 0` test of the
   original (0x44622b) can never be taken and has no counterpart. */
static bool planning_square(World *world, int x, int y, uint32_t flags, bool infantry, bool crusher, int side)
{
    int occupant = (int)(flags & CELL_OCCUPANT_SIDE_MASK);
    bool hostile = is_hostile(world, side, occupant);
    if (flags & CELL_BUILDING) return false;
    if (!(flags & OCCUPANCY_MASK)) return true;
    if (infantry && (flags & INFANTRY_SLOT_MASK) && occupant == side && free_infantry_slot_mask(flags) != 0) {
        return true;
    }
    if (!hostile) return occupant_is_on_its_way(world, x, y);
    if (infantry) return false;
    return !(flags & CELL_VEHICLE_OR_BUILDING) && (flags & INFANTRY_SLOT_MASK) && crusher;
}

/* Route mode 2 (0x44627b): friendly occupants are ignored. */
static bool attack_move_square(uint32_t flags, bool infantry, bool crusher, bool hostile)
{
    if (flags & CELL_BUILDING) return false;
    if (!(flags & OCCUPANCY_MASK) || !hostile) return true;
    if (infantry) return false;
    return !(flags & CELL_VEHICLE_OR_BUILDING) && (flags & INFANTRY_SLOT_MASK) && crusher;
}

/* Route mode 3 (0x44630c): units are ignored altogether; a wall or turret
   origin (bit 10) passes only when its side is hostile, any other building
   cell is refused. */
static bool give_up_square(uint32_t flags, bool hostile)
{
    if (flags & CELL_WALL_ORIGIN) return hostile;
    return !(flags & CELL_BUILDING);
}

bool can_unit_use_square(World *world, int x, int y, const GameObject *object, int side, int route_mode)
{
    if (!map_contains(&world->map, x, y)) {
        return false;
    }
    const Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    uint32_t flags = cell_at(world, x, y)->flags;
    int occupant = (int)(flags & CELL_OCCUPANT_SIDE_MASK);
    bool infantry = template->infantry != 0;
    bool crusher = template->crusher != 0;

    if (template->special_kind == KIND_SANDWORM) {
        return (flags & CELL_SAND) && !(flags & CELL_SANDWORM);
    }
    if (!infantry && !(flags & UNIT_OCCUPANCY_MASK) && (flags & CELL_BUILDING) && (flags & CELL_BUILDING_DRIVE_ON)
        && occupant == side) {
        /* 0x445f79: a vehicle may drive onto the free bit-28 cells of
           its own buildings (repair pad ring, factory exits); infantry
           never takes this rule */
        return true;
    }
    if (state_grants_square(world, unit, x, y, flags, side)) {
        return true;
    }
    /* the terrain bit by class: walk-on for infantry, drive-on for every
       other ground unit (0x4460b2 / 0x4460f8 and the same pair per mode) */
    uint32_t terrain = infantry ? CELL_WALK_ON : CELL_DRIVE_ON;
    if (!(flags & terrain)) {
        return false;
    }
    bool hostile = is_hostile(world, side, occupant);
    switch (route_mode) {
    case ROUTE_STRICT: return strict_square(flags, infantry, crusher, occupant == side, hostile);
    case ROUTE_PLANNING: return planning_square(world, x, y, flags, infantry, crusher, side);
    case ROUTE_ATTACK_MOVE: return attack_move_square(flags, infantry, crusher, hostile);
    case ROUTE_GIVE_UP: return give_up_square(flags, hostile);
    default: return false;    /* "Invalid routeMode %d" (0x446351) */
    }
}

void next_square_in_direction(int x, int y, int facing, int *out_x, int *out_y)
{
    int next_x = x;
    int next_y = y;
    if (facing == 0 || facing == 4 || facing == 28) next_y--;
    if (facing == 4 || facing == 8 || facing == 12) next_x++;
    if (facing == 12 || facing == 16 || facing == 20) next_y++;
    if (facing == 20 || facing == 24 || facing == 28) next_x--;
    *out_x = next_x;
    *out_y = next_y;
}

int facing_between_tiles(int x, int y, int tx, int ty)
{
    return facing_towards(x, y, tx, ty) & 0x1c;
}

void next_square_on_line(int x, int y, int tx, int ty, int *out_x, int *out_y)
{
    if (x == tx && y == ty) {
        *out_x = x;
        *out_y = y;
        return;
    }
    next_square_in_direction(x, y, facing_between_tiles(x, y, tx, ty), out_x, out_y);
}

bool find_free_neighbour_in_mode(World *world, const GameObject *object, int side, int route_mode, int *out_x,
                                 int *out_y)
{
    const Unit *unit = &object->as.unit;
    int base = unit->facing & 0x1c;
    next_square_in_direction(unit->tile_x, unit->tile_y, base, out_x, out_y);
    if (can_unit_use_square(world, *out_x, *out_y, object, side, route_mode)) {
        return true;
    }
    int clockwise = base;
    int counter = base;
    for (int attempt = 0; attempt < 4; attempt++) {
        clockwise = (clockwise + 4) % 32;
        next_square_in_direction(unit->tile_x, unit->tile_y, clockwise, out_x, out_y);
        if (can_unit_use_square(world, *out_x, *out_y, object, side, route_mode)) {
            return true;
        }
        counter -= 4;
        if (counter < 0) {
            counter = 28;
        }
        next_square_in_direction(unit->tile_x, unit->tile_y, counter, out_x, out_y);
        if (can_unit_use_square(world, *out_x, *out_y, object, side, route_mode)) {
            return true;
        }
    }
    return false;
}

bool find_free_neighbour(World *world, const GameObject *object, int side, int *out_x, int *out_y)
{
    return find_free_neighbour_in_mode(world, object, side, ROUTE_STRICT, out_x, out_y);
}

/* ---- GetNextSquare (0x47b9d0) ----

   The original's third argument is the unit's record index (UpdateUnit
   0x4408b5 passes +0x8c down through MoveUnit); it only spreads the
   waits of a crowd, so units blocked together do not re-plan on the
   same tick. */

/* The route is stored top-down: waypoint i (1-based) at +0x5b + i, the
   next tile at the top. */
static void top_waypoint(const Unit *unit, int *x, int *y)
{
    *x = unit->waypoint_x[unit->waypoint_count - 1];
    *y = unit->waypoint_y[unit->waypoint_count - 1];
}

/* Copy nodes path[first] .. into the route, the first one on top, at
   most twelve: min(length - 1, 12) computed without sign, so a length of
   0 stores twelve stale nodes of the static list, as in the original. */
static void store_waypoints(Unit *unit, const PathNode *path, uint32_t first, uint32_t length)
{
    uint32_t count = length - 1u;
    if (count >= ROUTE_MAX_WAYPOINTS) count = ROUTE_MAX_WAYPOINTS;
    unit->waypoint_count = (uint8_t)count;
    for (uint32_t i = 0; i < count; i++) {
        unit->waypoint_x[count - 1 - i] = (uint8_t)path[first + i].x;
        unit->waypoint_y[count - 1 - i] = (uint8_t)path[first + i].y;
    }
}

/* 0x47bbfe / 0x47be12: a re-planned route replaces the stored one from
   its node 0, so its last node (the destination) is left for the next
   search; mode 0, budget = node count. */
static void store_replanned_route(Unit *unit, const PathNode *path, uint32_t length)
{
    unit->route_mode = 0;
    unit->route_budget = (uint16_t)length;
    store_waypoints(unit, path, 0, length);
}

/* FindPath in route mode 0 followed by the clean-up pass, as both
   re-plans of a blocked route do (0x47bba9, 0x47bdc1). The clean-up runs
   only after a complete search. */
static PathNode *replan_strict(World *world, const GameObject *object, int side, uint8_t *status, uint32_t *length)
{
    const Unit *unit = &object->as.unit;
    uint32_t remaining = 0;
    PathNode *path = route_find_path(world, unit->tile_x, unit->tile_y, unit->destination_x, unit->destination_y,
                                     object, side, status, &remaining, length, ROUTE_STRICT);
    if (*status != PATH_COMPLETE) return path;
    return route_clean_path(world, unit->tile_x, unit->tile_y, object, side, path, length, ROUTE_STRICT);
}

/* 0x47bb75..0x47bcb3: the next waypoint is held by an occupant the route
   mode tolerates. Unless the unit waits or attacks a tile on its route, a
   strict re-plan shorter than the budget + 10 replaces the route; a
   longer one costs a blocked unit 10 of its budget (or the route, below
   10). A failed re-plan raises the mode of a unit already blocked, or in
   mode 2 and more gives up the destination (outside state 13); a unit
   not blocked before waits 0x320 + (index & 0x3f) ticks. */
static void replan_around_occupant(World *world, GameObject *object, int side)
{
    Unit *unit = &object->as.unit;
    if (unit->route_wait != 0 || unit->state == STATE_ATTACK_TILE_ON_ROUTE) return;
    uint8_t status;
    uint32_t length;
    PathNode *path = replan_strict(world, object, side, &status, &length);
    if (status == PATH_COMPLETE) {
        if (length < (uint32_t)unit->route_budget + 10u) {
            store_replanned_route(unit, path, length);
        } else if (unit->route_blocked) {
            if (unit->route_budget >= 10) unit->route_budget -= 10;
            else unit->waypoint_count = 0;
        }
        return;
    }
    if (!unit->route_blocked) {
        unit->route_wait = (uint16_t)(0x320 + (object->index & 0x3f));
    } else if (unit->route_mode < ROUTE_ATTACK_MOVE) {
        unit->route_mode++;
    } else if (unit->state != STATE_RETURN_TO_REFINERY) {
        unit->waypoint_count = 0;
        unit->route_mode = 0;
        unit->destination_x = unit->tile_x;
        unit->destination_y = unit->tile_y;
    } else {
        unit->route_mode = 0;
    }
}

/* GetNextSquare 0x47bd0a..0x47bd62: a hostile occupant blocks
   the next waypoint in route mode 2 or 3, so the unit turns on it. The
   destination is parked in +0x50 / +0x51, the blocked tile becomes the
   destination, the old state goes to +0x14 and the unit enters state 10
   (esAttackTileOnRoute), which fires at the tile and later restores both.
   Unarmed templates only log a warning in the original; SetUnitState
   then refuses state 10 for them. */
static void attack_blocker_on_route(World *world, GameObject *object, int x, int y)
{
    Unit *unit = &object->as.unit;
    unit->saved_destination_x = unit->destination_x;
    unit->saved_destination_y = unit->destination_y;
    unit->destination_x = (uint8_t)x;
    unit->destination_y = (uint8_t)y;
    unit->previous_state = unit->state;
    unit_set_state(world, object, STATE_ATTACK_TILE_ON_ROUTE);
}

/* 0x47bb75..0x47bd92: the occupant of the next waypoint is tolerated by
   the unit's route mode. After the re-plan, in mode 2 and above a hostile
   occupant is attacked and the units of any other side asked to step
   aside (ScatterUnitsOnTile 0x47fdc0, the side read from the cell); the
   unit then
   waits 0x50 + (index & 0xf) ticks unless already waiting. */
static void wait_for_occupant(World *world, Side *side, GameObject *object, int x, int y)
{
    Unit *unit = &object->as.unit;
    replan_around_occupant(world, object, side->index);
    uint32_t flags = cell_at(world, x, y)->flags;
    if (unit->route_mode >= ROUTE_ATTACK_MOVE && (flags & OCCUPANCY_MASK)) {
        int occupant = (int)(flags & CELL_OCCUPANT_SIDE_MASK);
        if (world->diplomacy[side->index][occupant] == 1) {
            attack_blocker_on_route(world, object, x, y);
        } else {
            unit_scatter_on_tile(world, side, object, x, y);
        }
    }
    if (unit->route_wait == 0) unit->route_wait = (uint16_t)(0x50 + (object->index & 0xf));
    unit->route_blocked = 1;
}

/* 0x47bd97..0x47be8a: the next waypoint is impassable even under the
   route mode. Only in mode 0 a strict re-plan is tried: shorter than the
   budget + 10 it replaces the route, longer it keeps the old route and
   sets mode 1; a failed search or any other mode empties the route. */
static void replan_around_obstacle(World *world, GameObject *object, int side)
{
    Unit *unit = &object->as.unit;
    if (unit->route_mode != 0) {
        unit->waypoint_count = 0;
        return;
    }
    uint8_t status;
    uint32_t length;
    PathNode *path = replan_strict(world, object, side, &status, &length);
    if (status != PATH_COMPLETE) {
        unit->waypoint_count = 0;
    } else if (length < (uint32_t)unit->route_budget + 10u) {
        store_replanned_route(unit, path, length);
    } else {
        unit->route_mode = 1;
    }
}

/* 0x47bac3..0x47bedd: the route holds waypoints. A free top waypoint is
   taken (budget - 1, wait cleared; a unit blocked before is no longer
   blocked and leaves modes 2 and 3). Otherwise the unit stays where it is
   and handles the occupant or the obstacle. */
static void follow_stored_route(World *world, Side *side, GameObject *object, int *next_x, int *next_y)
{
    Unit *unit = &object->as.unit;
    int x, y;
    top_waypoint(unit, &x, &y);
    if (can_unit_use_square(world, x, y, object, side->index, ROUTE_STRICT)) {
        unit->waypoint_count--;
        unit->route_wait = 0;
        if (unit->route_budget > 0) unit->route_budget--;
        if (unit->route_blocked) {
            unit->route_blocked = 0;
            if (unit->route_mode != 1) unit->route_mode = 0;
        }
        *next_x = x;
        *next_y = y;
        return;
    }
    if (can_unit_use_square(world, x, y, object, side->index, unit->route_mode)) {
        wait_for_occupant(world, side, object, x, y);
    } else {
        replan_around_obstacle(world, object, side->index);
    }
}

/* 0x47bf5c..0x47bfc3: a search found no node at all. The failures are
   counted in the route mode itself (which the next search then uses);
   past mode 3 (mode 3 already for unarmed templates) the destination is
   given up and the unit waits 0x50 + (index & 0xf) ticks. */
static void count_failed_search(World *world, GameObject *object)
{
    Unit *unit = &object->as.unit;
    unit->route_mode++;
    unit->route_wait = (uint16_t)(8 + (object->index & 7));
    bool unarmed = template_of(world, unit)->primary_weapon == 0xff;
    if (unit->route_mode > ROUTE_GIVE_UP || (unit->route_mode == ROUTE_GIVE_UP && unarmed)) {
        unit->waypoint_count = 0;
        unit->route_mode = 0;
        unit->destination_x = unit->tile_x;
        unit->destination_y = unit->tile_y;
        unit->route_wait = (uint16_t)(0x50 + (object->index & 0xf));
    }
}

/* 0x47bee2..0x47c11d: the route is empty. Unless the unit waits, FindPath
   runs in the unit's route mode followed by the clean-up pass; node 0 is
   the next tile and the following nodes (at most 12) become the route,
   the budget the node count. Partial routes are used like complete ones.
   A node 0 the unit may not enter now becomes the top waypoint instead
   (the original steps its node pointer back by one, 0x47bfec) and the
   unit stays on its tile. */
static void plan_route(World *world, Side *side, GameObject *object, int *next_x, int *next_y)
{
    Unit *unit = &object->as.unit;
    if (unit->route_wait != 0) return;
    uint8_t status;
    uint32_t remaining = 0, length;
    PathNode *path = route_find_path(world, unit->tile_x, unit->tile_y, unit->destination_x, unit->destination_y,
                                     object, side->index, &status, &remaining, &length, unit->route_mode);
    path = route_clean_path(world, unit->tile_x, unit->tile_y, object, side->index, path, &length, unit->route_mode);
    uint32_t first = 1;
    *next_x = path[0].x;
    *next_y = path[0].y;
    if (status != PATH_COMPLETE && length == 0) {
        *next_x = unit->tile_x;
        *next_y = unit->tile_y;
        count_failed_search(world, object);
    } else if (length != 0 && !can_unit_use_square(world, path[0].x, path[0].y, object, side->index, ROUTE_STRICT)) {
        *next_x = unit->tile_x;
        *next_y = unit->tile_y;
        length++;
        first = 0;
    }
    unit->route_budget = (uint16_t)length;
    if (length != 0) store_waypoints(unit, path, first, length);
}

void get_next_square(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->route_wait != 0) unit->route_wait--;
    if (unit->tile_x == unit->destination_x && unit->tile_y == unit->destination_y) {
        unit->waypoint_count = 0;
        unit->route_mode = 0;
        return;
    }
    /* 0x47ba6b: in mode 2 or 3 a travelling unit within two tiles of its
       destination is close enough and stops there */
    if (unit->route_mode >= ROUTE_ATTACK_MOVE && unit->state == STATE_TRAVEL
        && abs(unit->destination_x - unit->tile_x) <= 2 && abs(unit->destination_y - unit->tile_y) <= 2) {
        unit->waypoint_count = 0;
        unit->route_mode = 0;
        unit->destination_x = unit->tile_x;
        unit->destination_y = unit->tile_y;
        return;
    }
    int next_x = unit->tile_x, next_y = unit->tile_y;
    if (unit->waypoint_count != 0) {
        follow_stored_route(world, side, object, &next_x, &next_y);
    } else {
        plan_route(world, side, object, &next_x, &next_y);
    }
    unit->next_tile_x = (uint8_t)next_x;
    unit->next_tile_y = (uint8_t)next_y;
}

/* ---- speed ---- */

/* GetSpeed (0x487610): the template speed (+0x08) times 1.1 on a road
   cell (bit 11), otherwise times the SPEED.BIN factor of the cell's
   terrain type (bits 29..31) and the template's movement class (+0xa9),
   truncated. */
static int32_t terrain_speed(const World *world, const Unit *unit)
{
    const UnitTemplate *template = template_of(world, unit);
    const MapCell *cell = map_cell((Map *)&world->map, unit->tile_x, unit->tile_y);
    if (cell->flags & CELL_CONCRETE) {
        return (int32_t)((double)template->speed * 1.1);
    }
    unsigned terrain = cell->flags >> CELL_SPEED_TYPE_SHIFT;
    /* the original reports a class of 4 or more through 0x412d70, which
       ends the program; the port uses class 0 then (no template has one) */
    unsigned class = template->movement_class < 4 ? template->movement_class : 0;
    return (int32_t)((double)template->speed * (double)world->data->speed.factor[terrain][class]);
}

int32_t unit_step_speed(const World *world, const Unit *unit, bool scale_for_damage)
{
    const UnitTemplate *template = template_of(world, unit);
    int32_t speed = terrain_speed(world, unit);
    if (!scale_for_damage) return speed;
    if (template->infantry) {
        /* 0x47c9a9: crawling infantry (animation 5) at half speed */
        return unit->animation_id == 5 ? (int32_t)((uint32_t)speed >> 1) : speed;
    }
    /* 0x47c9cb: damaged vehicles, compared as hit points * 3 and * 2
       against the template's (unsigned), scaled by the floats 0.85
       (0x4d4088) and 0.66 (0x4d408c) */
    uint32_t hit_points = (uint32_t)unit->hit_points;
    uint32_t full = (uint32_t)template->hit_points;
    if (hit_points * 3u < full) return (int32_t)((double)speed * (double)0.85f);
    if (hit_points * 2u < full) return (int32_t)((double)speed * (double)0.66f);
    return speed;
}

/* ---- cell occupancy ---- */

static void release_cell(World *world, Unit *unit, const UnitTemplate *template, int x, int y, int slot)
{
    if (!map_contains(&world->map, x, y)) {
        return;
    }
    MapCell *cell = cell_at(world, x, y);
    if (template->special_kind == KIND_SANDWORM) {
        cell->flags &= ~(uint32_t)CELL_SANDWORM;
    } else if (template->infantry) {
        /* only the slot bit goes (0x47cd48) */
        cell->flags &= ~(0x20u << slot);
    } else {
        /* bit 3 goes; the side bits are reloaded from bits 25..27 when
           infantry remain and are otherwise left alone, so a building's
           drive-on cell keeps its owner after a vehicle drove off it
           (clearing them made the building's cells ownerless, and the
           placement check then found no own building next to them) */
        cell->flags &= ~(uint32_t)CELL_VEHICLE_OR_BUILDING;
        if (cell->flags & INFANTRY_SLOT_MASK) {
            uint32_t infantry_side = (cell->flags >> CELL_INFANTRY_SIDE_SHIFT) & 7;
            cell->flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | infantry_side;
        }
    }
    (void)unit;
}

static void claim_cell(World *world, Unit *unit, const UnitTemplate *template, int side, int x, int y, int slot)
{
    MapCell *cell = cell_at(world, x, y);
    if (template->special_kind == KIND_SANDWORM) {
        cell->flags |= CELL_SANDWORM;
    } else if (template->infantry) {
        cell->flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | (uint32_t)side | (0x20u << slot);
        cell->flags = (cell->flags & ~(7u << CELL_INFANTRY_SIDE_SHIFT)) | ((uint32_t)side << CELL_INFANTRY_SIDE_SHIFT);
    } else {
        cell->flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | (uint32_t)side | CELL_VEHICLE_OR_BUILDING;
    }
    (void)unit;
}

void unit_claim_cells(World *world, GameObject *object, int side)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    if ((unit->flags & UNIT_AIR) || !map_contains(&world->map, unit->tile_x, unit->tile_y)) return;
    if (template->infantry) {
        unsigned mask = free_infantry_slot_mask(cell_at(world, unit->tile_x, unit->tile_y)->flags);
        unit->slot_current = unit->slot_next = (uint8_t)(mask ? slot_of_mask(mask) : 0);
    }
    claim_cell(world, unit, template, side, unit->tile_x, unit->tile_y, unit->slot_current);
}

void unit_release_cells(World *world, GameObject *object, int side)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    (void)side;
    if (unit->flags & UNIT_AIR) {
        if (map_contains(&world->map, unit->tile_x, unit->tile_y)) {
            cell_at(world, unit->tile_x, unit->tile_y)->flags &= ~(uint32_t)CELL_AIRCRAFT;
        }
        return;
    }
    release_cell(world, unit, template, unit->tile_x, unit->tile_y, unit->slot_current);
    if (unit->flags & UNIT_BLOCK_TO_MARKED) {
        release_cell(world, unit, template, unit->next_tile_x, unit->next_tile_y, unit->slot_next);
        unit->flags &= ~(uint32_t)UNIT_BLOCK_TO_MARKED;
    }
}

static void remove_vehicle_bit(World *world, int x, int y)
{
    if (!map_contains(&world->map, x, y)) return;
    MapCell *cell = cell_at(world, x, y);
    cell->flags &= ~(uint32_t)CELL_VEHICLE_OR_BUILDING;
    if (cell->flags & INFANTRY_SLOT_MASK) {
        cell->flags &= ~(uint32_t)CELL_OCCUPANT_SIDE_MASK;
        cell->flags |= (cell->flags >> CELL_INFANTRY_SIDE_SHIFT) & 7u;
    }
}

void unit_remove_tile_data(World *world, GameObject *object)
{
    const Unit *unit = &object->as.unit;
    bool next_marked = (unit->flags & UNIT_BLOCK_TO_MARKED) != 0;
    if (template_of(world, unit)->infantry) {
        if (map_contains(&world->map, unit->tile_x, unit->tile_y)) {
            cell_at(world, unit->tile_x, unit->tile_y)->flags &= ~(0x20u << unit->slot_current);
        }
        if (next_marked && map_contains(&world->map, unit->next_tile_x, unit->next_tile_y)) {
            cell_at(world, unit->next_tile_x, unit->next_tile_y)->flags &= ~(0x20u << unit->slot_next);
        }
        return;
    }
    remove_vehicle_bit(world, unit->tile_x, unit->tile_y);
    if (next_marked) remove_vehicle_bit(world, unit->next_tile_x, unit->next_tile_y);
}

/* ---- MoveUnit (0x47c580) ---- */

/* The infantry slot of the next cell (0x47c88f): the current slot when
   free there, else the highest free one. The original keeps shifting its
   mask into the vehicle and building bits when no slot is free ("Can't
   find a free slot for a soldier") and indexes its offset table with the
   resulting negative slot; the port takes slot 0 instead. */
static int slot_in_next_cell(uint32_t cell_flags, int current_slot)
{
    uint32_t busy = cell_flags & OCCUPANCY_MASK;
    if ((busy & (0x20u << current_slot)) == 0) return current_slot;
    unsigned mask = free_infantry_slot_mask(busy);
    return mask != 0 ? slot_of_mask(mask) : 0;
}

/* 0x47c87b..0x47cf42: reserve the next tile (blockTo): flag bit 28, the
   step destination (tile centre, or the infantry slot's spot), the speed
   of this tile and the step count, then the cell's occupant bits. The
   count is truncated to a byte as in the original. */
static void reserve_step(World *world, Side *side, Unit *unit, const UnitTemplate *template)
{
    MapCell *cell = cell_at(world, unit->next_tile_x, unit->next_tile_y);
    unit->flags |= UNIT_BLOCK_TO_MARKED;
    int dest_x, dest_y;
    if (template->infantry) {
        unit->slot_next = (uint8_t)slot_in_next_cell(cell->flags, unit->slot_current);
        dest_x = unit->next_tile_x * TILE_PIXELS + SLOT_OFFSET_X[unit->slot_next];
        dest_y = unit->next_tile_y * TILE_PIXELS + SLOT_OFFSET_Y[unit->slot_next];
    } else {
        dest_x = unit->next_tile_x * TILE_PIXELS + 16;
        dest_y = unit->next_tile_y * TILE_PIXELS + 16;
    }
    unit->step_x = dest_x << 16;
    unit->step_y = dest_y << 16;
    unit->step = unit_step_speed(world, unit, true);
    uint32_t dx = (uint32_t)abs(unit->x - unit->step_x);
    uint32_t dy = (uint32_t)abs(unit->y - unit->step_y);
    uint32_t longest = dx > dy ? dx : dy;
    /* GetSpeed never returns 0 for real templates ("theSpeed == 0"); the
       original would divide by zero */
    uint32_t steps = unit->step > 0 ? longest / (uint32_t)unit->step : 0;
    unit->steps_left = (uint8_t)steps;
    unit->half_step = (uint8_t)(unit->steps_left >> 1);
    claim_cell(world, unit, template, side->index, unit->next_tile_x, unit->next_tile_y, unit->slot_next);
}

/* 0x47cf47..0x47cfe7: the next tile cannot be reserved now. After a
   state change that needed a big turn (flag bit 30) every stored
   waypoint is checked again and the route mode becomes 1 when one fails
   (0 otherwise); without bit 30 the mode becomes 1. Either way the route
   is dropped and the unit stays, so the next call plans afresh. */
static void step_blocked(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->flags & UNIT_ROUTE_REVALIDATE) {
        unit->flags &= ~(uint32_t)UNIT_ROUTE_REVALIDATE;
        bool failed = false;
        for (int i = 0; i < unit->waypoint_count && !failed; i++) {
            failed = !can_unit_use_square(world, unit->waypoint_x[i], unit->waypoint_y[i], object, side->index,
                                          ROUTE_STRICT);
        }
        unit->route_mode = failed ? 1 : 0;
    } else {
        unit->route_mode = 1;
    }
    unit->steps_left = 0;
    unit->waypoint_count = 0;
    unit->next_tile_x = unit->tile_x;
    unit->next_tile_y = unit->tile_y;
}

/* 0x47c77e..0x47c7df: a unit standing on its next tile asks
   GetNextSquare for one. A crate or bloom on that tile (0x486e70) is
   picked up as soon as it is chosen; the route is then dropped and the
   unit asks again. False when the unit stays (dying, or no next tile). */
static bool choose_next_tile(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    get_next_square(world, side, object);
    bool picked = map_contains(&world->map, unit->next_tile_x, unit->next_tile_y)
               && (cell_at(world, unit->next_tile_x, unit->next_tile_y)->flags & CELL_SPECIAL)
               && specials_enter_cell(world, side->index, object->index, unit->next_tile_x, unit->next_tile_y);
    if (picked) {
        unit->waypoint_count = 0;
        get_next_square(world, side, object);
    } else if (unit->state == STATE_DYING) {
        return false;
    }
    if (unit->tile_x == unit->next_tile_x && unit->tile_y == unit->next_tile_y) return false;
    unit->flags &= ~(uint32_t)UNIT_BLOCK_TO_MARKED;
    return true;
}

/* The body facing difference (body - wanted) mod 32 of 0x47c81a. */
static int facing_difference(const Unit *unit, int wanted)
{
    return (unit->facing - wanted + 32) & 31;
}

static bool is_big_turn(int difference)
{
    return difference >= BIG_TURN_LOW && difference <= BIG_TURN_HIGH;
}

/* 0x47c6f8..0x47cb4e: no step in progress. A waiting unit fires back on
   its phase tick or at its target; then the next tile is chosen, and
   unless the unit is turning or must make a big turn first the tile is
   reserved. False when the unit stays on its tile this tick. */
static bool start_step(World *world, Side *side, GameObject *object, const UnitTemplate *template)
{
    Unit *unit = &object->as.unit;
    if (unit->route_wait != 0
        && ((world->ticks & 7) == (uint32_t)(object->index & 7) || unit->target_index != NO_OBJECT)
        && !unit_is_hidden(unit) && unit->state != STATE_ATTACK_TILE_ON_ROUTE
        && template->special_kind != KIND_SANDWORM) {
        unit_guard_fire(world, side, object);
    }
    if (unit->tile_x == unit->next_tile_x && unit->tile_y == unit->next_tile_y
        && !choose_next_tile(world, side, object)) {
        return false;
    }
    int difference = facing_difference(unit, facing_between_tiles(unit->tile_x, unit->tile_y, unit->next_tile_x,
                                                                    unit->next_tile_y));
    if (difference == 0) unit->flags &= ~(uint32_t)UNIT_TURNING;
    if ((unit->flags & UNIT_TURNING) || is_big_turn(difference)) return true;
    if (!can_unit_use_square(world, unit->next_tile_x, unit->next_tile_y, object, side->index, ROUTE_STRICT)
        || (unit->flags & UNIT_ROUTE_REVALIDATE)) {
        step_blocked(world, side, object);
        return false;
    }
    reserve_step(world, side, unit, template);
    return true;
}

/* 0x47ccc0 (one axis): the pixel coordinate, rounded towards zero, moves
   by the step while it lies outside dest +- step / 2 (computed without
   sign). */
static int32_t step_axis(int32_t position, int32_t destination, int32_t step)
{
    uint32_t half = (uint32_t)step >> 1;
    int32_t pixel = position / 65536;
    if (pixel < (int32_t)(((uint32_t)destination - half) >> 16)) return position + step;
    if (pixel > (int32_t)(((uint32_t)destination + half) >> 16)) return position - step;
    return position;
}

/* 0x47cd0f..0x47ce35: once the remaining count drops below the half-way
   count the unit hands its old cell over, once (the half-way count
   becomes 0): the infantry slot bit, the sandworm bit or the vehicle bit
   (the occupant side reloaded from bits 25..27 while infantry remain). */
static void hand_over_tile(World *world, GameObject *object, const UnitTemplate *template)
{
    Unit *unit = &object->as.unit;
    unit->half_step = 0;
    release_cell(world, unit, template, unit->tile_x, unit->tile_y, unit->slot_current);
    if (template->infantry) unit->slot_current = unit->slot_next;
    unit->tile_x = unit->next_tile_x;
    unit->tile_y = unit->next_tile_y;
    unit->flags &= ~(uint32_t)UNIT_BLOCK_TO_MARKED;
}

/* 0x47cb4e..0x47ce38: one movement tick. The body turns towards the next
   tile; a turreted unit turns its turret towards the destination. While
   turning in place (flag bit 5, set by a big turn; a state change still
   fresh, bit 31, becomes bit 30 then) nothing moves. */
static void movement_tick(World *world, GameObject *object, const UnitTemplate *template)
{
    Unit *unit = &object->as.unit;
    bool on_next = unit->tile_x == unit->next_tile_x && unit->tile_y == unit->next_tile_y;
    int wanted = on_next ? unit->facing
                         : facing_between_tiles(unit->tile_x, unit->tile_y, unit->next_tile_x, unit->next_tile_y);
    int difference = facing_difference(unit, wanted);
    if (difference == 0) unit->flags &= ~(uint32_t)UNIT_TURNING;
    bool may_move = !(unit->flags & UNIT_TURNING) && !is_big_turn(difference);
    if (!may_move) {
        if (unit->flags & UNIT_FRESH_STATE) {
            unit->flags = (unit->flags & 0x3fffffffu) | UNIT_ROUTE_REVALIDATE;
        }
        unit->flags |= UNIT_TURNING;
    }
    unit_turn_body(world, unit, wanted);
    if (template->has_turret
        && (unit->tile_x != unit->destination_x || unit->tile_y != unit->destination_y)) {
        unit_turn_turret(world, unit,
                         facing_between_tiles(unit->tile_x, unit->tile_y, unit->destination_x, unit->destination_y));
    }
    if (!may_move) return;
    unit->flags &= 0x3fffffffu;
    if (template->infantry) unit_set_animation(world, unit, 1);
    unit->x = step_axis(unit->x, unit->step_x, unit->step);
    unit->y = step_axis(unit->y, unit->step_y, unit->step);
    unit->steps_left--;
    if (unit->steps_left < unit->half_step) hand_over_tile(world, object, template);
}

bool move_unit(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    if (unit->steps_left == 0 && unit->tile_x == unit->destination_x && unit->tile_y == unit->destination_y) {
        return false;
    }
    if (unit->steps_left == 0 && !start_step(world, side, object, template)) return true;
    movement_tick(world, object, template);
    return true;
}

/* ---- MoveUnitSimple (0x47d880) ---- */

/* 0x47d971..0x47da63: an infantry step towards the slot spot of the next
   cell (its own slot when free there, else the highest free one). The
   count divides by the speed stored in +0x00, which MoveUnitSimple never
   writes: it is what the last MoveUnit left there. */
static void simple_infantry_step(World *world, Unit *unit, int side, bool mark_to)
{
    MapCell *cell = cell_at(world, unit->next_tile_x, unit->next_tile_y);
    int slot = slot_in_next_cell(cell->flags, unit->slot_current);
    unit->step_x = (unit->next_tile_x * TILE_PIXELS + SLOT_OFFSET_X[slot]) << 16;
    unit->step_y = (unit->next_tile_y * TILE_PIXELS + SLOT_OFFSET_Y[slot]) << 16;
    unit->slot_next = (uint8_t)slot;
    uint32_t dx = (uint32_t)abs(unit->x - unit->step_x);
    uint32_t dy = (uint32_t)abs(unit->y - unit->step_y);
    uint32_t longest = dx > dy ? dx : dy;
    /* a zero divisor would end the original with a division fault */
    uint32_t steps = unit->step != 0 ? longest / (uint32_t)unit->step : 0;
    unit->steps_left = (uint8_t)steps;
    unit->half_step = (uint8_t)(unit->steps_left >> 1);
    if (!mark_to) return;
    cell->flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | (0x20u << slot) | (uint32_t)side;
    cell->flags = (cell->flags & 0xf1ffffffu) | ((uint32_t)side << CELL_INFANTRY_SIDE_SHIFT);
    unit->flags |= UNIT_BLOCK_TO_MARKED;
}

/* 0x47db07..0x47dc24: a vehicle step towards the centre of the next cell,
   counted with the template speed. Every non-infantry unit takes this
   path, a sandworm too (bit 3, not bit 24). The count is truncated to a
   byte; the original reports "unit->pos.steps > 100" above 100, a fatal
   error the port does not reproduce. */
static void simple_vehicle_step(World *world, Unit *unit, const UnitTemplate *template, int side, bool mark_to)
{
    unit->step_x = (unit->next_tile_x * TILE_PIXELS + 16) << 16;
    unit->step_y = (unit->next_tile_y * TILE_PIXELS + 16) << 16;
    uint32_t dx = (uint32_t)abs(unit->x - unit->step_x);
    uint32_t dy = (uint32_t)abs(unit->y - unit->step_y);
    uint32_t longest = dx > dy ? dx : dy;
    uint32_t steps = template->speed != 0 ? longest / (uint32_t)template->speed : 0;
    unit->steps_left = (uint8_t)steps;
    unit->half_step = (uint8_t)(unit->steps_left >> 1);
    if (!mark_to) return;
    MapCell *cell = cell_at(world, unit->next_tile_x, unit->next_tile_y);
    cell->flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | (uint32_t)side | CELL_VEHICLE_OR_BUILDING;
    unit->flags |= UNIT_BLOCK_TO_MARKED;
}

/* 0x47dc91..0x47dd2e (one axis): the pixel, rounded towards zero, moves
   by the template speed while it lies outside (dest -+ speed / 2) / 65536,
   both divisions signed and rounded towards zero. */
static int32_t simple_step_axis(int32_t position, int32_t destination, int32_t speed)
{
    int32_t half = speed / 2;
    int32_t pixel = position / 65536;
    if (pixel < (destination - half) / 65536) return position + speed;
    if (pixel > (destination + half) / 65536) return position - speed;
    return position;
}

/* 0x47dd77..0x47de66: below the half-way count the unit enters the next
   cell. Only with unmark_from does it leave the old one: the infantry
   slot bit (and the slot index moves on), or bit 3 with the occupant
   side reloaded from bits 25..27 while infantry remain. */
static void simple_cross(World *world, Unit *unit, bool infantry, bool unmark_from)
{
    unit->half_step = 0;
    if (unmark_from) {
        MapCell *cell = cell_at(world, unit->tile_x, unit->tile_y);
        if (infantry) {
            cell->flags &= ~(0x20u << unit->slot_current);
            unit->slot_current = unit->slot_next;
        } else {
            cell->flags &= ~(uint32_t)CELL_VEHICLE_OR_BUILDING;
            if (cell->flags & INFANTRY_SLOT_MASK) {
                cell->flags &= ~(uint32_t)CELL_OCCUPANT_SIDE_MASK;
                cell->flags |= (cell->flags >> CELL_INFANTRY_SIDE_SHIFT) & 7;
            }
        }
    }
    unit->tile_x = unit->next_tile_x;
    unit->tile_y = unit->next_tile_y;
    unit->flags &= ~(uint32_t)UNIT_BLOCK_TO_MARKED;
}

bool move_unit_simple(World *world, Side *side, GameObject *object, bool unmark_from, bool mark_to)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    bool infantry = template->infantry != 0;
    if (unit->steps_left == 0) {
        if (unit->tile_x == unit->destination_x && unit->tile_y == unit->destination_y) return false;
        /* 0x47d917: the destination must be usable, except when entering
           a building (state 0x17); otherwise the unit waits */
        if (unit->state != UNIT_STATE_ENTER_BUILDING
            && !can_unit_use_square(world, unit->destination_x, unit->destination_y, object, side->index,
                                    ROUTE_STRICT)) {
            return true;
        }
        int next_x, next_y;
        next_square_on_line(unit->tile_x, unit->tile_y, unit->destination_x, unit->destination_y, &next_x, &next_y);
        unit->next_tile_x = (uint8_t)next_x;
        unit->next_tile_y = (uint8_t)next_y;
        if (infantry) {
            simple_infantry_step(world, unit, side->index, mark_to);
        } else {
            simple_vehicle_step(world, unit, template, side->index, mark_to);
        }
    }
    /* 0x47dc2b: the direction of the step; the current facing once the
       cell has been entered */
    int direction = unit->facing;
    if (unit->tile_x != unit->next_tile_x || unit->tile_y != unit->next_tile_y) {
        direction = facing_between_tiles(unit->tile_x, unit->tile_y, unit->next_tile_x, unit->next_tile_y);
    }
    if (unit->facing != direction) {
        /* 0x47de73: turn only, the turret along with the step direction */
        unit_turn_body(world, unit, direction);
        if (template->has_turret) unit_turn_turret(world, unit, direction);
        return true;
    }
    if (infantry) unit_set_animation(world, unit, 1);
    unit->x = simple_step_axis(unit->x, unit->step_x, template->speed);
    unit->y = simple_step_axis(unit->y, unit->step_y, template->speed);
    if (template->has_turret) unit_turn_turret(world, unit, direction);
    unit->steps_left--;
    if (unit->steps_left >= unit->half_step) return true;
    simple_cross(world, unit, infantry, unmark_from);
    return true;
}
