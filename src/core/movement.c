#include "core/movement.h"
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

/* UnitOnTile (0x4a1e70): the unit of `side` standing on or reserving (x, y). */
GameObject *movement_unit_on_tile(World *world, int side, int x, int y)
{
    Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
        GameObject *object = side_object(owner, i);
        const Unit *unit = &object->as.unit;
        if ((unit->tile_x == x && unit->tile_y == y)
            || ((unit->flags & UNIT_BLOCK_TO_MARKED) && unit->next_tile_x == x && unit->next_tile_y == y)) {
            return object;
        }
    }
    return NULL;
}

/* 0x4863c0: a blocker counts as moving when a step, a route or a flight is in progress. */
static bool blocker_is_moving(World *world, int occupant, int x, int y)
{
    const GameObject *blocker = movement_unit_on_tile(world, occupant, x, y);
    if (blocker == NULL) {
        return false;
    }
    const Unit *unit = &blocker->as.unit;
    return unit->steps_left != 0 || unit->waypoint_count != 0 || unit->state == STATE_TRAVEL;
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

/* The state rules of CanUnitUseSquare (0x445fb2..0x44609d, spec 10.4
   rule 4). Each one only ever grants a cell; when it does not apply the
   general rules decide, exactly as the original falls through to
   0x4460a2 instead of refusing. */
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
        /* 0x44603b: a cell farther than one tile that holds the target
           unit; spec 10.4 has this rule as a refusal, which it is not */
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

/* Route mode 1 (0x446147): as mode 0, but a friendly occupant that is on
   the move does not block the plan. Bit 3 is not tested for infantry
   joining own infantry (0x446176). */
static bool planning_square(World *world, int x, int y, uint32_t flags, bool infantry, bool crusher, int side)
{
    int occupant = (int)(flags & CELL_OCCUPANT_SIDE_MASK);
    bool hostile = is_hostile(world, side, occupant);
    if (flags & CELL_BUILDING) return false;
    if (!(flags & OCCUPANCY_MASK)) return true;
    if (infantry && (flags & INFANTRY_SLOT_MASK) && occupant == side && free_infantry_slot_mask(flags) != 0) {
        return true;
    }
    if (!hostile) return blocker_is_moving(world, occupant, x, y);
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
        /* a vehicle may drive onto the drive-on cells of its own buildings
           (repair pad ring, factory exits). The original skips this rule
           for infantry (0x445f81 `test dl, dl; jne`, dl = template +0x11);
           spec 10.4 rule 3 has it the wrong way round. Without it a
           vehicle leaving the light factory never reached the exit
           waypoint (2, 1) and blocked the factory for good. */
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

/* ---- FindPath (0x447030): line walk with left / right edge following ---- */

typedef struct Walker {
    int x[PATH_MAX_NODES];
    int y[PATH_MAX_NODES];
    int count;
} Walker;

static int chebyshev(int ax, int ay, int bx, int by)
{
    int dx = abs(ax - bx);
    int dy = abs(ay - by);
    return dx > dy ? dx : dy;
}

/* GetBestAngle (0x446620): dominant axis, diagonals on ties. */
static int best_angle(int x, int y, int tx, int ty)
{
    int dx = tx - x;
    int dy = ty - y;
    if (dx == 0 && dy == 0) return 0;
    if (abs(dx) == abs(dy)) {
        if (dx > 0) return dy < 0 ? 4 : 12;
        return dy < 0 ? 28 : 20;
    }
    if (abs(dx) > abs(dy)) return dx > 0 ? 8 : 24;
    return dy > 0 ? 16 : 0;
}

/* Bresenham step towards the target (0x448360, 8-connected). */
typedef struct LineWalk {
    int x, y, tx, ty;
    int dx, dy, sx, sy, error;
} LineWalk;

static void line_start(LineWalk *line, int x, int y, int tx, int ty)
{
    line->x = x;
    line->y = y;
    line->tx = tx;
    line->ty = ty;
    line->dx = abs(tx - x);
    line->dy = abs(ty - y);
    line->sx = tx > x ? 1 : tx < x ? -1 : 0;
    line->sy = ty > y ? 1 : ty < y ? -1 : 0;
    line->error = line->dx - line->dy;
}

static bool line_step(LineWalk *line)
{
    if (line->x == line->tx && line->y == line->ty) {
        return false;
    }
    int doubled = 2 * line->error;
    if (doubled > -line->dy) {
        line->error -= line->dy;
        line->x += line->sx;
    }
    if (doubled < line->dx) {
        line->error += line->dx;
        line->y += line->sy;
    }
    return true;
}

static bool walker_push(Walker *walker, int x, int y)
{
    if (walker->count >= PATH_MAX_NODES) {
        return false;
    }
    walker->x[walker->count] = x;
    walker->y[walker->count] = y;
    walker->count++;
    return true;
}

typedef struct PathSearch {
    World *world;
    const GameObject *object;
    int side;
    int route_mode;
    int start_x, start_y;
} PathSearch;

static bool passable(const PathSearch *search, int x, int y)
{
    if (x == search->start_x && y == search->start_y) {
        return true;
    }
    return can_unit_use_square(search->world, x, y, search->object, search->side, search->route_mode);
}

/* One edge follower (0x4468f0): probes rotate clockwise (direction +1) or
   counter-clockwise (-1); after a step the probe angle turns back 135
   degrees towards the wall. Returns 2 when the sub-target was reached,
   3 with no passable neighbour, 4 when stuck or the list is full. */
static int follow_edge(const PathSearch *search, Walker *walker, int direction, int angle,
                       int target_x, int target_y, int max_steps)
{
    int x = walker->x[walker->count - 1];
    int y = walker->y[walker->count - 1];
    int origin_x = x;
    int origin_y = y;
    int near_origin = 0;
    for (int step = 0; step < max_steps; step++) {
        bool moved = false;
        for (int probe = 0; probe < 8; probe++) {
            int nx, ny;
            next_square_in_direction(x, y, angle, &nx, &ny);
            if (passable(search, nx, ny)) {
                x = nx;
                y = ny;
                moved = true;
                break;
            }
            angle = (angle + direction * 4 + 32) % 32;
        }
        if (!moved) {
            return 3;
        }
        if (!walker_push(walker, x, y)) {
            return 4;
        }
        if (chebyshev(x, y, target_x, target_y) <= 1) {
            if (x == target_x && y == target_y) {
                return 2;
            }
            if (!passable(search, target_x, target_y)) {
                return 4;
            }
            walker_push(walker, target_x, target_y);
            return 2;
        }
        if (chebyshev(x, y, origin_x, origin_y) <= 1 && ++near_origin > 8) {
            return 4;
        }
        angle = (angle - direction * 12 + 32) % 32;   /* turn back 135 degrees towards the wall */
    }
    return 4;
}

static void find_path_raw(PathSearch *search, int from_x, int from_y, int to_x, int to_y, PathResult *out)
{
    static Walker main_walk;      /* the static node lists of the original (0x6ca468 / 0x6cc3b0) */
    static Walker follow_a, follow_b;
    main_walk.count = 0;
    out->status = 4;
    out->length = 0;
    out->remaining = chebyshev(from_x, from_y, to_x, to_y);

    /* Pre-pass (0x446ea0): the exit tile after every obstacle on the line. */
    int exit_x[64], exit_y[64];
    int exit_count = 0;
    {
        LineWalk line;
        line_start(&line, from_x, from_y, to_x, to_y);
        bool inside_obstacle = false;
        while (line_step(&line)) {
            bool ok = passable(search, line.x, line.y);
            if (!ok) {
                inside_obstacle = true;
            } else if (inside_obstacle) {
                inside_obstacle = false;
                if (exit_count < 64) {
                    exit_x[exit_count] = line.x;
                    exit_y[exit_count] = line.y;
                    exit_count++;
                }
            }
        }
    }

    int next_exit = 0;
    int cursor_x = from_x;
    int cursor_y = from_y;
    for (int round = 0; round < 64; round++) {
        LineWalk line;
        line_start(&line, cursor_x, cursor_y, to_x, to_y);
        bool blocked = false;
        int blocked_x = 0, blocked_y = 0;
        while (line_step(&line)) {
            if (!passable(search, line.x, line.y)) {
                blocked = true;
                blocked_x = line.x;
                blocked_y = line.y;
                break;
            }
            if (!walker_push(&main_walk, line.x, line.y)) {
                goto finish_partial;
            }
        }
        if (!blocked) {
            out->status = 1;
            out->remaining = 0;
            break;
        }
        if (blocked_x == to_x && blocked_y == to_y) {
            goto finish_partial;
        }
        /* sub-target: the next exit point or the destination */
        int sub_x = to_x, sub_y = to_y;
        while (next_exit < exit_count) {
            int candidate = next_exit++;
            if (chebyshev(exit_x[candidate], exit_y[candidate], to_x, to_y)
                < chebyshev(blocked_x, blocked_y, to_x, to_y)) {
                sub_x = exit_x[candidate];
                sub_y = exit_y[candidate];
                break;
            }
        }
        int last_x = main_walk.count > 0 ? main_walk.x[main_walk.count - 1] : cursor_x;
        int last_y = main_walk.count > 0 ? main_walk.y[main_walk.count - 1] : cursor_y;
        follow_a.count = 0;
        follow_b.count = 0;
        walker_push(&follow_a, last_x, last_y);
        walker_push(&follow_b, last_x, last_y);
        int angle = best_angle(last_x, last_y, blocked_x, blocked_y);
        int status_a = follow_edge(search, &follow_a, 1, angle, sub_x, sub_y, 200);
        int status_b = follow_edge(search, &follow_b, -1, angle, sub_x, sub_y, 200);
        const Walker *winner = NULL;
        if (status_a == 2 && status_b == 2) {
            winner = follow_a.count <= follow_b.count ? &follow_a : &follow_b;
        } else if (status_a == 2) {
            winner = &follow_a;
        } else if (status_b == 2) {
            winner = &follow_b;
        }
        if (winner == NULL) {
            goto finish_partial;    /* "Problem with routefind" / "Error with route - full" */
        }
        for (int i = 1; i < winner->count; i++) {   /* node 0 repeats the last main node */
            if (!walker_push(&main_walk, winner->x[i], winner->y[i])) {
                goto finish_partial;
            }
        }
        cursor_x = sub_x;
        cursor_y = sub_y;
        if (cursor_x == to_x && cursor_y == to_y) {
            out->status = 1;
            out->remaining = 0;
            break;
        }
    }
    goto finish;

finish_partial:
    {
        /* truncate at the closest approach (0x446dd0) */
        int best = -1;
        int best_distance = out->remaining;
        for (int i = 0; i < main_walk.count; i++) {
            int distance = chebyshev(main_walk.x[i], main_walk.y[i], to_x, to_y);
            if (distance < best_distance) {
                best_distance = distance;
                best = i;
            }
        }
        main_walk.count = best + 1;
        out->remaining = best_distance;
        out->status = main_walk.count == 0 ? 3 : 4;
    }
finish:
    out->length = main_walk.count;
    memcpy(out->x, main_walk.x, sizeof(int) * (size_t)main_walk.count);
    memcpy(out->y, main_walk.y, sizeof(int) * (size_t)main_walk.count);
}

static bool adjacent(int ax, int ay, int bx, int by)
{
    return chebyshev(ax, ay, bx, by) <= 1;
}

/* The clean-up pass 0x448200 over the first 12 nodes. */
static void clean_path(PathSearch *search, int from_x, int from_y, PathResult *path)
{
    bool changed = true;
    while (changed && path->length > 0) {
        changed = false;
        int limit = path->length < ROUTE_MAX_WAYPOINTS ? path->length : ROUTE_MAX_WAYPOINTS;
        /* 0x447eb0: remove the first loop */
        for (int i = 0; i < limit && !changed; i++) {
            for (int j = i + 1; j < limit; j++) {
                if (path->x[i] == path->x[j] && path->y[i] == path->y[j]) {
                    memmove(&path->x[i], &path->x[j], sizeof(int) * (size_t)(path->length - j));
                    memmove(&path->y[i], &path->y[j], sizeof(int) * (size_t)(path->length - j));
                    path->length -= j - i;
                    changed = true;
                    break;
                }
            }
        }
        if (changed) continue;
        /* 0x447f50: node 0 is redundant when node 1 touches the unit */
        if (path->length > 1 && adjacent(from_x, from_y, path->x[1], path->y[1])) {
            memmove(&path->x[0], &path->x[1], sizeof(int) * (size_t)(path->length - 1));
            memmove(&path->y[0], &path->y[1], sizeof(int) * (size_t)(path->length - 1));
            path->length--;
            changed = true;
            continue;
        }
        for (int i = 1; i + 1 < limit; i++) {
            if (adjacent(path->x[i - 1], path->y[i - 1], path->x[i + 1], path->y[i + 1])) {
                memmove(&path->x[i], &path->x[i + 1], sizeof(int) * (size_t)(path->length - i - 1));
                memmove(&path->y[i], &path->y[i + 1], sizeof(int) * (size_t)(path->length - i - 1));
                path->length--;
                changed = true;
                break;
            }
        }
        if (changed) continue;
        /* 0x448040: straighten a two-tile dogleg when the corner tile is free */
        for (int i = 1; i + 1 < limit; i++) {
            int ax = path->x[i - 1], ay = path->y[i - 1];
            int cx = path->x[i + 1], cy = path->y[i + 1];
            if (abs(ax - cx) == 2 && abs(ay - cy) == 2) {
                int mid_x = (ax + cx) / 2, mid_y = (ay + cy) / 2;
                if ((path->x[i] != mid_x || path->y[i] != mid_y)
                    && can_unit_use_square(search->world, mid_x, mid_y, search->object, search->side, ROUTE_STRICT)) {
                    path->x[i] = mid_x;
                    path->y[i] = mid_y;
                    changed = true;
                    break;
                }
            }
        }
    }
}

void find_path(World *world, const GameObject *object, int side, int from_x, int from_y, int to_x, int to_y,
               int route_mode, PathResult *out)
{
    PathSearch search = {world, object, side, route_mode, from_x, from_y};
    find_path_raw(&search, from_x, from_y, to_x, to_y, out);
    clean_path(&search, from_x, from_y, out);
}

/* ---- GetNextSquare (0x47b9d0) ---- */

static void store_route(Unit *unit, const PathResult *path, int first_node, int budget)
{
    int count = path->length - first_node;
    if (count > ROUTE_MAX_WAYPOINTS) {
        count = ROUTE_MAX_WAYPOINTS;
    }
    if (count < 0) {
        count = 0;
    }
    /* waypoint i (1-based, counted down) holds node first_node + count - i */
    for (int i = 1; i <= count; i++) {
        unit->waypoint_x[i - 1] = (uint8_t)path->x[first_node + count - i];
        unit->waypoint_y[i - 1] = (uint8_t)path->y[first_node + count - i];
    }
    unit->waypoint_count = (uint8_t)count;
    unit->route_budget = (uint8_t)(budget > 255 ? 255 : budget);
}

static void drop_route(Unit *unit)
{
    unit->waypoint_count = 0;
}

/* GetNextSquare 0x47bd0a..0x47bd62 (spec 10.5): a hostile occupant blocks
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

void get_next_square(World *world, Side *side, GameObject *object, int random_word)
{
    Unit *unit = &object->as.unit;
    static PathResult path;
    if (unit->route_wait > 0) {
        unit->route_wait--;
    }
    if (unit->tile_x == unit->destination_x && unit->tile_y == unit->destination_y) {
        unit->waypoint_count = 0;
        unit->route_mode = 0;
        unit->next_tile_x = unit->tile_x;
        unit->next_tile_y = unit->tile_y;
        return;
    }
    if (unit->route_mode >= ROUTE_ATTACK_MOVE && unit->state == STATE_TRAVEL
        && chebyshev(unit->tile_x, unit->tile_y, unit->destination_x, unit->destination_y) <= 2) {
        drop_route(unit);
        unit->destination_x = unit->tile_x;
        unit->destination_y = unit->tile_y;
        unit->next_tile_x = unit->tile_x;
        unit->next_tile_y = unit->tile_y;
        return;
    }
    if (unit->waypoint_count > 0) {
        int top = unit->waypoint_count - 1;
        int nx = unit->waypoint_x[top];
        int ny = unit->waypoint_y[top];
        if (can_unit_use_square(world, nx, ny, object, side->index, ROUTE_STRICT)) {
            unit->waypoint_count--;
            unit->route_wait = 0;
            if (unit->route_budget > 0) unit->route_budget--;
            unit->route_blocked = 0;
            if (unit->route_mode != 1) unit->route_mode = 0;
            unit->next_tile_x = (uint8_t)nx;
            unit->next_tile_y = (uint8_t)ny;
            return;
        }
        bool tolerated = can_unit_use_square(world, nx, ny, object, side->index, unit->route_mode);
        if (tolerated) {
            if (unit->route_wait == 0 && unit->state != STATE_ATTACK_TILE_ON_ROUTE) {
                find_path(world, object, side->index, unit->tile_x, unit->tile_y,
                          unit->destination_x, unit->destination_y, 0, &path);
                if (path.status == 1 && path.length > 0 && path.length < unit->route_budget + 10) {
                    store_route(unit, &path, 0, path.length);
                } else if (path.status == 1 && unit->route_blocked) {
                    if (unit->route_budget >= 10) unit->route_budget -= 10;
                } else if (path.status != 1) {
                    unit->route_mode++;
                    if (unit->route_mode >= ROUTE_ATTACK_MOVE && unit->state != STATE_RETURN_TO_REFINERY) {
                        drop_route(unit);
                    }
                    if (!unit->route_blocked) {
                        unit->route_wait = (uint8_t)(0x50 + (random_word & 0xf));
                    }
                }
            }
            const MapCell *cell = cell_at(world, nx, ny);
            if (unit->route_mode >= ROUTE_ATTACK_MOVE && (cell->flags & OCCUPANCY_MASK)) {
                int occupant = (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK);
                if (world->diplomacy[side->index][occupant] == 1) {
                    attack_blocker_on_route(world, object, nx, ny);
                } else {
                    unit_scatter_on_tile(world, side, object, nx, ny);
                }
            }
            if (unit->route_wait == 0) {
                unit->route_wait = (uint8_t)(0x50 + (random_word & 0xf));
            }
            unit->route_blocked = 1;
        } else {
            if (unit->route_mode == 0) {
                find_path(world, object, side->index, unit->tile_x, unit->tile_y,
                          unit->destination_x, unit->destination_y, 0, &path);
                if (path.status == 1 && path.length > 0 && path.length < unit->route_budget + 10) {
                    store_route(unit, &path, 0, path.length);
                } else {
                    unit->route_mode = 1;
                    drop_route(unit);
                }
            } else {
                drop_route(unit);
            }
        }
        unit->next_tile_x = unit->tile_x;
        unit->next_tile_y = unit->tile_y;
        return;
    }
    /* route empty */
    if (unit->route_wait > 0) {
        unit->next_tile_x = unit->tile_x;
        unit->next_tile_y = unit->tile_y;
        return;
    }
    find_path(world, object, side->index, unit->tile_x, unit->tile_y, unit->destination_x, unit->destination_y,
              unit->route_mode, &path);
    if (path.length == 0) {
        unit->route_mode++;
        unit->route_wait = (uint8_t)(8 + (random_word & 7));
        unit->route_blocked++;
        int give_up = template_of(world, unit)->primary_weapon == 0xff ? 3 : 4;
        if (unit->route_blocked >= give_up) {
            unit->route_blocked = 0;
            unit->route_mode = 0;
            unit->destination_x = unit->tile_x;
            unit->destination_y = unit->tile_y;
            unit->route_wait = (uint8_t)(0x50 + (random_word & 0xf));
        }
        unit->next_tile_x = unit->tile_x;
        unit->next_tile_y = unit->tile_y;
        return;
    }
    if (can_unit_use_square(world, path.x[0], path.y[0], object, side->index, ROUTE_STRICT)) {
        unit->next_tile_x = (uint8_t)path.x[0];
        unit->next_tile_y = (uint8_t)path.y[0];
        store_route(unit, &path, 1, path.length);
    } else {
        unit->next_tile_x = unit->tile_x;
        unit->next_tile_y = unit->tile_y;
        store_route(unit, &path, 0, path.length);
    }
}

/* ---- speed ---- */

int32_t unit_step_speed(const World *world, const Unit *unit, bool scale_for_damage)
{
    const UnitTemplate *template = template_of(world, unit);
    const MapCell *cell = map_cell((Map *)&world->map, unit->tile_x, unit->tile_y);
    double speed;
    if (cell->flags & CELL_CONCRETE) {
        speed = (double)template->speed * 1.1;
    } else {
        unsigned terrain = cell->flags >> CELL_SPEED_TYPE_SHIFT;
        unsigned class = template->movement_class < 4 ? template->movement_class : 0;
        speed = (double)template->speed * world->data->speed.factor[terrain][class];
    }
    if (scale_for_damage && template->infantry == 0) {
        if (unit->hit_points < template->hit_points / 3) {
            speed *= 0.85;
        } else if (unit->hit_points < template->hit_points / 2) {
            speed *= 0.66;
        }
    }
    int32_t step = (int32_t)speed;       /* template speed is already 16.16 pixels per tick (65536 = 1 px) */
    if (scale_for_damage && template->infantry != 0 && unit->animation_id == 5) {
        step /= 2;                       /* crawling infantry */
    }
    return step;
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
        /* only the slot bit goes (spec 10.3 step 4) */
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
            cell_at(world, unit->tile_x, unit->tile_y)->flags &= ~(uint32_t)CELL_DEATH_MARK;
        }
        return;
    }
    release_cell(world, unit, template, unit->tile_x, unit->tile_y, unit->slot_current);
    if (unit->flags & UNIT_BLOCK_TO_MARKED) {
        release_cell(world, unit, template, unit->next_tile_x, unit->next_tile_y, unit->slot_next);
        unit->flags &= ~(uint32_t)UNIT_BLOCK_TO_MARKED;
    }
}

/* Reserve the next tile (MoveUnit step 3 / MoveUnitSimple step 2, 3). */
static void reserve_next_tile(World *world, Side *side, Unit *unit, const UnitTemplate *template, int32_t step)
{
    MapCell *cell = cell_at(world, unit->next_tile_x, unit->next_tile_y);
    int dest_x, dest_y;
    if (template->infantry) {
        unsigned keep = 0x20u << unit->slot_current;
        unsigned mask = (cell->flags & keep) ? free_infantry_slot_mask(cell->flags) : keep;
        if (mask == 0) {
            mask = 0x20;   /* "Can't find a free slot for a soldier" */
        }
        unit->slot_next = (uint8_t)slot_of_mask(mask);
        dest_x = unit->next_tile_x * TILE_PIXELS + SLOT_OFFSET_X[unit->slot_next];
        dest_y = unit->next_tile_y * TILE_PIXELS + SLOT_OFFSET_Y[unit->slot_next];
    } else {
        dest_x = unit->next_tile_x * TILE_PIXELS + 16;
        dest_y = unit->next_tile_y * TILE_PIXELS + 16;
    }
    unit->step_x = dest_x << 16;
    unit->step_y = dest_y << 16;
    unit->step = step;
    int32_t dx = abs((dest_x << 16) - unit->x);
    int32_t dy = abs((dest_y << 16) - unit->y);
    int32_t longest = dx > dy ? dx : dy;
    int steps = step > 0 ? (int)(longest / step) : 0;
    if (steps > 255) steps = 255;
    if (steps < 1) steps = 1;
    unit->steps_left = (uint8_t)steps;
    unit->half_step = (uint8_t)(steps / 2);
    claim_cell(world, unit, template, side->index, unit->next_tile_x, unit->next_tile_y, unit->slot_next);
    unit->flags |= UNIT_BLOCK_TO_MARKED;
}

/* Advance along the current step; hands the tile over at the half step. */
/* One tick of a tile step. MoveUnit hands the tile over only once the next
   cell has been marked for the unit (flag bit 28); MoveUnitSimple
   (0x47dd62..0x47de66, `simple`) hands it over unconditionally mid-step and
   clears the half-way mark, so a unit walking into a building (state 23,
   no blockTo) still arrives on the building cell. */
static void advance_step(World *world, Side *side, GameObject *object, int32_t step, bool unblock_from, bool simple)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    int32_t half = step / 2;
    if (unit->x < unit->step_x - half) unit->x += step;
    else if (unit->x > unit->step_x + half) unit->x -= step;
    if (unit->y < unit->step_y - half) unit->y += step;
    else if (unit->y > unit->step_y + half) unit->y -= step;
    if (unit->steps_left > 0) {
        unit->steps_left--;
    }
    bool handed_over = unit->tile_x == unit->next_tile_x && unit->tile_y == unit->next_tile_y;
    if (unit->steps_left < unit->half_step || unit->steps_left == 0) {
        if (simple) unit->half_step = 0;
        if (simple ? !handed_over : (unit->flags & UNIT_BLOCK_TO_MARKED) != 0) {
            if (unblock_from) {
                release_cell(world, unit, template, unit->tile_x, unit->tile_y, unit->slot_current);
            }
            unit->slot_current = unit->slot_next;
            unit->tile_x = unit->next_tile_x;
            unit->tile_y = unit->next_tile_y;
            unit->flags &= ~(uint32_t)UNIT_BLOCK_TO_MARKED;
            if (cell_at(world, unit->tile_x, unit->tile_y)->flags & CELL_SPECIAL) {
                specials_enter_cell(world, side->index, object->index, unit->tile_x, unit->tile_y);
            }
        }
        if (unit->steps_left == 0) {
            unit->x = unit->step_x;
            unit->y = unit->step_y;
        }
    }
}

bool move_unit(World *world, Side *side, GameObject *object, int random_word)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    /* 0x47c713: a unit waiting for its route (+0x78) fires back on its
       phase tick or at its target, unless it is hidden or fading, attacking
       a tile on its route (state 10) or a sandworm */
    if (unit->steps_left == 0 && unit->route_wait != 0
        && ((world->ticks & 7) == (uint32_t)(object->index & 7) || unit->target_index != NO_OBJECT)
        && !unit_is_hidden(unit) && unit->state != STATE_ATTACK_TILE_ON_ROUTE && template->special_kind != KIND_SANDWORM) {
        unit_guard_fire(world, side, object);
    }
    if (unit->steps_left == 0) {
        if (unit->tile_x == unit->next_tile_x && unit->tile_y == unit->next_tile_y) {
            if (unit->tile_x == unit->destination_x && unit->tile_y == unit->destination_y) {
                unit->flags &= ~(uint32_t)UNIT_TURNING;
                return false;
            }
            get_next_square(world, side, object, random_word);
            if (unit->state == STATE_DYING) {
                return true;
            }
            if (unit->tile_x == unit->next_tile_x && unit->tile_y == unit->next_tile_y) {
                return true;
            }
        }
        int wanted = facing_between_tiles(unit->tile_x, unit->tile_y, unit->next_tile_x, unit->next_tile_y);
        int diff = (unit->facing - wanted + 32) & 31;
        if (diff >= BIG_TURN_LOW && diff <= BIG_TURN_HIGH) {
            unit->flags |= UNIT_TURNING;
            if (unit->flags & UNIT_FRESH_STATE) {
                unit->flags = (unit->flags & ~UNIT_FRESH_STATE) | UNIT_ROUTE_REVALIDATE;
            }
            unit_turn_body(world, unit, wanted);
            return true;
        }
        unit->flags &= ~(uint32_t)UNIT_TURNING;
        if (!(unit->flags & UNIT_BLOCK_TO_MARKED)) {
            bool revalidate_ok = true;
            if (unit->flags & UNIT_ROUTE_REVALIDATE) {
                for (int i = 0; i < unit->waypoint_count && revalidate_ok; i++) {
                    revalidate_ok = can_unit_use_square(world, unit->waypoint_x[i], unit->waypoint_y[i], object,
                                                        side->index, ROUTE_STRICT);
                }
                unit->route_mode = revalidate_ok ? 0 : 1;
                unit->flags &= ~(uint32_t)UNIT_ROUTE_REVALIDATE;
            }
            if (!revalidate_ok
                || !can_unit_use_square(world, unit->next_tile_x, unit->next_tile_y, object, side->index, ROUTE_STRICT)) {
                if (revalidate_ok) {
                    unit->route_mode = 1;
                }
                drop_route(unit);
                unit->next_tile_x = unit->tile_x;
                unit->next_tile_y = unit->tile_y;
                return true;
            }
            reserve_next_tile(world, side, unit, template, unit_step_speed(world, unit, true));
        }
    }
    int wanted = facing_between_tiles(unit->tile_x, unit->tile_y, unit->next_tile_x, unit->next_tile_y);
    if (unit->tile_x == unit->next_tile_x && unit->tile_y == unit->next_tile_y) {
        wanted = unit->facing;
    }
    bool turning = unit_turn_body(world, unit, wanted);
    if (template->has_turret) {
        unit_turn_turret(world, unit, wanted);
    }
    if (turning && (unit->flags & UNIT_TURNING)) {
        return true;
    }
    unit->flags &= ~(UNIT_ROUTE_REVALIDATE | UNIT_FRESH_STATE);
    if (template->infantry) {
        unit_set_animation(world, unit, 1);
    }
    advance_step(world, side, object, unit->step, true, false);
    return true;
}

bool move_unit_simple(World *world, Side *side, GameObject *object, bool unblock_from, bool block_to)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    if (unit->steps_left == 0) {
        if (unit->tile_x == unit->destination_x && unit->tile_y == unit->destination_y) {
            return false;
        }
        if (unit->state != 23 && !can_unit_use_square(world, unit->destination_x, unit->destination_y, object,
                                                      side->index, ROUTE_STRICT)) {
            return true;
        }
        int nx, ny;
        next_square_on_line(unit->tile_x, unit->tile_y, unit->destination_x, unit->destination_y, &nx, &ny);
        unit->next_tile_x = (uint8_t)nx;
        unit->next_tile_y = (uint8_t)ny;
        int32_t step = template->speed;
        if (block_to) {
            reserve_next_tile(world, side, unit, template, step);
        } else {
            unit->step = step;
            unit->step_x = (nx * TILE_PIXELS + 16) << 16;
            unit->step_y = (ny * TILE_PIXELS + 16) << 16;
            int32_t dx = abs(unit->step_x - unit->x);
            int32_t dy = abs(unit->step_y - unit->y);
            int steps = (int)((dx > dy ? dx : dy) / step);
            if (steps > 100) steps = 100;
            if (steps < 1) steps = 1;
            unit->steps_left = (uint8_t)steps;
            unit->half_step = (uint8_t)(steps / 2);
        }
    }
    int wanted = facing_between_tiles(unit->tile_x, unit->tile_y, unit->next_tile_x, unit->next_tile_y);
    /* 0x47dc2b: once the tile has been handed over (tile == next tile, the
       second half of the step) the unit keeps its facing; without this it
       turned north before finishing every step */
    if (unit->tile_x == unit->next_tile_x && unit->tile_y == unit->next_tile_y) {
        wanted = unit->facing;
    }
    if (unit->facing != wanted) {
        unit_turn_body(world, unit, wanted);
        if (template->has_turret) {
            unit_turn_turret(world, unit, wanted);
        }
        return true;
    }
    if (template->has_turret) {
        unit_turn_turret(world, unit, wanted);
    }
    if (template->infantry) {
        unit_set_animation(world, unit, 1);
    }
    advance_step(world, side, object, unit->step, unblock_from, true);
    return true;
}
