/* Terrain classes and the special cases of the passability gate
   (CanUnitUseSquare 0x445ed0, spec 10.4): infantry-only cells, route
   mode 3, the attack and enter-building state rules, and the callers that
   depend on them (GetNextSquare 0x47b9d0, the scatter order 0x43efa0). */
#include "core/building.h"
#include "core/movement.h"
#include "core/route_finder.h"
#include "core/orders.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TRIKE = 0, INFANTRY = 1, TANK = 2, WORM = 3 };
enum { PAD = 0, WALL = 1 };

static void define_building(Templates *t, int i, int kind, uint32_t mask)
{
    BuildingTemplate *b = &t->buildings[i];
    b->hit_points = 1000;
    b->house_mask = 0xff;
    b->kind = (uint8_t)kind;
    b->footprint = mask;
    b->solid_mask = mask;
    b->height_px = 64;
    b->width_px = 64;
    b->prerequisite1 = -1;
    b->prerequisite2 = -1;
    b->death_explosion = 0xff;
    b->sight_range = 2;
    b->initial_flags = BUILDING_REAL;
}

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 4;
    for (int i = 0; i < 4; i++) {
        UnitTemplate *u = &t->units[i];
        u->hit_points = 100;
        u->speed = 4 << 16;
        u->primary_weapon = 0xff;
        u->secondary_weapon = 0xff;
        u->sight_range = 2;
        u->turret_element = -1;
        u->death_explosion = 0xff;
        for (int f = 0; f < 32; f++) u->facing_frame[f] = (uint8_t)f;
    }
    t->units[INFANTRY].infantry = 1;
    t->units[TANK].crusher = 1;
    t->units[TANK].primary_weapon = 0;
    t->units[WORM].special_kind = KIND_SANDWORM;
    t->building_count = 2;
    define_building(t, PAD, BUILDING_KIND_REPAIR_PAD, 0x0033);
    define_building(t, WALL, BUILDING_KIND_WALL, 0x0001);
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    int offset = 0;
    for (int r = 0; r < 8; r++) {
        data->circles.offset[r] = offset;
        int d = 2 * r + 1;
        for (int row = 0; row < d; row++)
            for (int col = 0; col < d; col++) {
                int dx = col - r, dy = row - r;
                data->circles.pixels[offset + row * d + col] = (dx * dx + dy * dy <= r * r) ? 0 : 0xff;
            }
        offset += d * d;
    }
    return data;
}

static World *make_world(GameData *data)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 11);
    world->map.width = 16;
    world->map.height = 16;
    for (int i = 0; i < 16 * 16; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    return world;
}

/* A rock cell infantry may cross and vehicles may not: walk-on set,
   drive-on clear (TILEATR bit 0x4000 without 0x2000). */
static void make_infantry_only(World *world, int x, int y)
{
    map_cell(&world->map, x, y)->flags &= ~(uint32_t)(CELL_DRIVE_ON | CELL_SAND | CELL_BUILD_ON);
}

static GameObject *spawn(World *world, int side, int template_index, int x, int y)
{
    uint16_t index = unit_spawn(world, side, template_index, x, y, x, y, 0, 0);
    EXPECT(index != NO_OBJECT);
    return side_object(&world->sides[side], index);
}

static void test_infantry_only_cell(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    GameObject *foot = spawn(world, 0, INFANTRY, 1, 1);
    GameObject *trike = spawn(world, 0, TRIKE, 1, 2);
    GameObject *tank = spawn(world, 0, TANK, 1, 3);
    GameObject *worm = spawn(world, 0, WORM, 1, 4);
    make_infantry_only(world, 5, 5);
    for (int mode = ROUTE_STRICT; mode <= ROUTE_GIVE_UP; mode++) {
        EXPECT(can_unit_use_square(world, 5, 5, foot, 0, mode));
        EXPECT(!can_unit_use_square(world, 5, 5, trike, 0, mode));
        EXPECT(!can_unit_use_square(world, 5, 5, tank, 0, mode));
        EXPECT(!can_unit_use_square(world, 5, 5, worm, 0, mode));    /* worms need sand */
    }
    /* a drive-on cell without walk-on is the other way round */
    map_cell(&world->map, 6, 6)->flags &= ~(uint32_t)CELL_WALK_ON;
    EXPECT(!can_unit_use_square(world, 6, 6, foot, 0, ROUTE_STRICT));
    EXPECT(can_unit_use_square(world, 6, 6, trike, 0, ROUTE_STRICT));

    /* a strip of infantry-only rock across column 8, open below row 12:
       the trike plans round it, the soldier walks straight through */
    for (int y = 0; y <= 12; y++) make_infantry_only(world, 8, y);
    uint8_t status;
    uint32_t remaining = 0, length;
    PathNode *path = route_find_path(world, 4, 2, 12, 2, trike, 0, &status, &remaining, &length, ROUTE_STRICT);
    path = route_clean_path(world, 4, 2, trike, 0, path, &length, ROUTE_STRICT);
    EXPECT(status == PATH_COMPLETE && length > 0);
    EXPECT(path[length - 1].x == 12 && path[length - 1].y == 2);
    for (uint32_t i = 0; i < length; i++) EXPECT(!(path[i].x == 8 && path[i].y <= 12));
    path = route_find_path(world, 4, 2, 12, 2, foot, 0, &status, &remaining, &length, ROUTE_STRICT);
    path = route_clean_path(world, 4, 2, foot, 0, path, &length, ROUTE_STRICT);
    EXPECT(status == PATH_COMPLETE);
    for (uint32_t i = 0; i < length; i++) EXPECT(path[i].y == 2);
    free(world);
    free(data);
}

static void test_route_mode_three(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    EXPECT(world->diplomacy[0][1] != 0 && world->diplomacy[0][0] == 0);
    GameObject *tank = spawn(world, 0, TANK, 1, 1);
    GameObject *foot = spawn(world, 0, INFANTRY, 1, 2);
    spawn(world, 1, TRIKE, 4, 4);
    spawn(world, 0, TRIKE, 5, 4);
    /* units do not count in mode 3 */
    EXPECT(!can_unit_use_square(world, 4, 4, tank, 0, ROUTE_ATTACK_MOVE));
    EXPECT(can_unit_use_square(world, 4, 4, tank, 0, ROUTE_GIVE_UP));
    EXPECT(can_unit_use_square(world, 5, 4, tank, 0, ROUTE_GIVE_UP));
    EXPECT(can_unit_use_square(world, 4, 4, foot, 0, ROUTE_GIVE_UP));
    /* a hostile wall passes, an own wall and any other building do not */
    EXPECT(building_spawn(world, 1, WALL, 8, 8, true, true, true) != NO_OBJECT);
    EXPECT(building_spawn(world, 0, WALL, 10, 10, true, true, true) != NO_OBJECT);
    EXPECT(building_spawn(world, 1, PAD, 12, 2, true, true, true) != NO_OBJECT);
    EXPECT(map_cell(&world->map, 8, 8)->flags & CELL_WALL_ORIGIN);
    EXPECT(can_unit_use_square(world, 8, 8, tank, 0, ROUTE_GIVE_UP));
    EXPECT(!can_unit_use_square(world, 8, 8, tank, 0, ROUTE_ATTACK_MOVE));
    EXPECT(!can_unit_use_square(world, 10, 10, tank, 0, ROUTE_GIVE_UP));
    EXPECT(!can_unit_use_square(world, 12, 2, tank, 0, ROUTE_GIVE_UP));
    /* the terrain still decides, and modes above 3 are invalid */
    make_infantry_only(world, 6, 6);
    EXPECT(!can_unit_use_square(world, 6, 6, tank, 0, ROUTE_GIVE_UP));
    EXPECT(can_unit_use_square(world, 6, 6, foot, 0, ROUTE_GIVE_UP));
    EXPECT(!can_unit_use_square(world, 7, 7, tank, 0, 4));
    free(world);
    free(data);
}

static void test_attack_unit_far_cell(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    GameObject *tank = spawn(world, 0, TANK, 2, 2);
    make_infantry_only(world, 7, 2);
    GameObject *target = spawn(world, 1, INFANTRY, 7, 2);
    spawn(world, 1, TRIKE, 7, 6);
    Unit *attacker = &tank->as.unit;
    attacker->state = UNIT_STATE_ATTACK_UNIT;
    attacker->target_side = 1;
    attacker->target_index = target->index;
    /* the target's cell far away passes even without drive-on (0x446085) */
    EXPECT(can_unit_use_square(world, 7, 2, tank, 0, ROUTE_STRICT));
    /* another unit's far cell is left to the general rules */
    EXPECT(!can_unit_use_square(world, 7, 6, tank, 0, ROUTE_STRICT));
    EXPECT(can_unit_use_square(world, 9, 9, tank, 0, ROUTE_STRICT));
    /* next to the attacker the general rules decide: the last step onto
       the infantry-only cell is refused */
    attacker->tile_x = 6;
    EXPECT(!can_unit_use_square(world, 7, 2, tank, 0, ROUTE_STRICT));
    free(world);
    free(data);
}

static void test_enter_and_attack_building(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    uint16_t pad = building_spawn(world, 0, PAD, 8, 8, true, true, true);
    uint16_t other_pad = building_spawn(world, 0, PAD, 12, 8, true, true, true);
    uint16_t enemy_pad = building_spawn(world, 1, PAD, 2, 10, true, true, true);
    uint16_t enemy_wall = building_spawn(world, 1, WALL, 5, 5, true, true, true);
    EXPECT(pad != NO_OBJECT && other_pad != NO_OBJECT && enemy_pad != NO_OBJECT && enemy_wall != NO_OBJECT);
    EXPECT(!(map_cell(&world->map, 9, 9)->flags & CELL_BUILDING_DRIVE_ON));    /* the pad's centre */
    GameObject *trike = spawn(world, 0, TRIKE, 1, 1);
    GameObject *foot = spawn(world, 0, INFANTRY, 1, 2);
    Unit *driver = &trike->as.unit;
    driver->state = UNIT_STATE_GO_TO_REPAIR;
    driver->repair_pad_index = pad;
    EXPECT(can_unit_use_square(world, 9, 9, trike, 0, ROUTE_STRICT));
    /* only the building the unit is heading for opens its cells */
    EXPECT(!can_unit_use_square(world, 13, 9, trike, 0, ROUTE_STRICT));
    driver->repair_pad_index = other_pad;
    EXPECT(!can_unit_use_square(world, 9, 9, trike, 0, ROUTE_STRICT));
    EXPECT(can_unit_use_square(world, 13, 9, trike, 0, ROUTE_STRICT));
    /* the rule holds for infantry too; the drive-on rule does not */
    foot->as.unit.state = UNIT_STATE_GO_TO_REPAIR;
    foot->as.unit.repair_pad_index = pad;
    EXPECT(can_unit_use_square(world, 8, 8, foot, 0, ROUTE_STRICT));
    foot->as.unit.repair_pad_index = other_pad;
    EXPECT(!can_unit_use_square(world, 8, 8, foot, 0, ROUTE_STRICT));
    /* a failed state rule falls through to the general rules: a hostile
       wall still passes in mode 3 */
    EXPECT(can_unit_use_square(world, 5, 5, trike, 0, ROUTE_GIVE_UP));
    /* state 5: the target building's solid cells, not another building's */
    driver->state = UNIT_STATE_ATTACK_BUILDING;
    driver->target_side = 1;
    driver->target_index = enemy_pad;
    EXPECT(can_unit_use_square(world, 3, 11, trike, 0, ROUTE_STRICT));
    EXPECT(!can_unit_use_square(world, 5, 5, trike, 0, ROUTE_STRICT));
    EXPECT(can_unit_use_square(world, 5, 5, trike, 0, ROUTE_GIVE_UP));
    free(world);
    free(data);
}

static void test_planning_joins_own_infantry(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    GameObject *foot = spawn(world, 0, INFANTRY, 1, 1);
    spawn(world, 0, INFANTRY, 4, 4);
    /* a vehicle shares the cell (a crusher entering): mode 1 still lets own
       infantry join while a slot is free (0x446176 does not test bit 3) */
    map_cell(&world->map, 4, 4)->flags |= CELL_VEHICLE_OR_BUILDING;
    EXPECT(!can_unit_use_square(world, 4, 4, foot, 0, ROUTE_STRICT));
    EXPECT(can_unit_use_square(world, 4, 4, foot, 0, ROUTE_PLANNING));
    /* a vehicle alone is no infantry to join: it blocks unless it moves */
    spawn(world, 0, TRIKE, 6, 6);
    EXPECT(!can_unit_use_square(world, 6, 6, foot, 0, ROUTE_PLANNING));
    EXPECT(can_unit_use_square(world, 6, 6, foot, 0, ROUTE_ATTACK_MOVE));
    free(world);
    free(data);
}

/* Route mode 1 on a cell held by a friendly side (0x4461b9 / 0x446233):
   the unit that decides is the one UnitAtPoint (0x4a1e70) finds at the
   cell's top-left pixel, on an infantry cell the soldier nearest to that
   corner, and it must be on its way (0x4863c0). */
static void test_planning_asks_the_nearest_soldier(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    world->diplomacy[0][1] = 0;
    world->diplomacy[1][0] = 0;
    GameObject *trike = spawn(world, 0, TRIKE, 1, 1);
    GameObject *a = spawn(world, 1, INFANTRY, 5, 5);
    GameObject *b = spawn(world, 1, INFANTRY, 5, 5);
    Side *owner = &world->sides[1];
    GameObject *first = side_object(owner, side_first(owner, OBJECT_UNIT));
    GameObject *second = first == a ? b : a;
    /* the first soldier in the list stands still far from the corner,
       the second one is on its way close to it */
    first->as.unit.x = (5 * 32 + 23) << 16;
    first->as.unit.y = (5 * 32 + 26) << 16;
    second->as.unit.x = (5 * 32 + 7) << 16;
    second->as.unit.y = (5 * 32 + 14) << 16;
    second->as.unit.steps_left = 3;
    EXPECT(can_unit_use_square(world, 5, 5, trike, 0, ROUTE_PLANNING));
    /* swapped, the nearest one stands still and the cell is refused */
    second->as.unit.steps_left = 0;
    first->as.unit.steps_left = 3;
    EXPECT(!can_unit_use_square(world, 5, 5, trike, 0, ROUTE_PLANNING));
    /* a vehicle bit with no vehicle that UnitAtPoint accepts: refused */
    map_cell(&world->map, 9, 9)->flags |= CELL_VEHICLE_OR_BUILDING | 1u;
    EXPECT(!can_unit_use_square(world, 9, 9, trike, 0, ROUTE_PLANNING));
    free(world);
    free(data);
}

/* A unit in route mode 3 whose next waypoint holds a hostile unit turns
   on it: state 10 with the destination parked (0x47bd0a); a friendly
   blocker is asked to step aside instead (0x47fdc0). */
static void test_attack_tile_on_route(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    GameObject *tank = spawn(world, 0, TANK, 2, 2);
    GameObject *blocker = spawn(world, 1, TRIKE, 3, 2);
    (void)blocker;
    Unit *unit = &tank->as.unit;
    unit->state = UNIT_STATE_TRAVEL;
    unit->destination_x = 9;
    unit->destination_y = 2;
    unit->waypoint_count = 1;
    unit->waypoint_x[0] = 3;
    unit->waypoint_y[0] = 2;
    unit->route_mode = ROUTE_GIVE_UP;
    unit->route_wait = 5;
    get_next_square(world, &world->sides[0], tank);
    EXPECT(unit->state == UNIT_STATE_ATTACK_TILE_ON_ROUTE && unit->previous_state == UNIT_STATE_TRAVEL);
    EXPECT(unit->destination_x == 3 && unit->destination_y == 2);
    EXPECT(unit->saved_destination_x == 9 && unit->saved_destination_y == 2);
    EXPECT(unit->next_tile_x == 2 && unit->next_tile_y == 2 && unit->route_blocked == 1);
    /* an unarmed unit is refused state 10 and keeps travelling, but the
       destination was already moved to the blocked tile (0x47bd0a writes
       it before SetUnitState 0x486130 refuses) */
    GameObject *trike = spawn(world, 0, TRIKE, 2, 6);
    spawn(world, 1, TRIKE, 3, 6);
    Unit *runner = &trike->as.unit;
    runner->state = UNIT_STATE_TRAVEL;
    runner->destination_x = 9;
    runner->destination_y = 6;
    runner->waypoint_count = 1;
    runner->waypoint_x[0] = 3;
    runner->waypoint_y[0] = 6;
    runner->route_mode = ROUTE_GIVE_UP;
    runner->route_wait = 5;
    get_next_square(world, &world->sides[0], trike);
    EXPECT(runner->state == UNIT_STATE_TRAVEL && runner->destination_x == 3 && runner->saved_destination_x == 9);
    /* a friendly blocker steps aside */
    GameObject *friend = spawn(world, 0, TRIKE, 3, 10);
    GameObject *mover = spawn(world, 0, TANK, 2, 10);
    Unit *walker = &mover->as.unit;
    walker->state = UNIT_STATE_TRAVEL;
    walker->destination_x = 9;
    walker->destination_y = 10;
    walker->waypoint_count = 1;
    walker->waypoint_x[0] = 3;
    walker->waypoint_y[0] = 10;
    walker->route_mode = ROUTE_GIVE_UP;
    walker->route_wait = 5;
    get_next_square(world, &world->sides[0], mover);
    EXPECT(walker->state == UNIT_STATE_TRAVEL && friend->as.unit.state == UNIT_STATE_STEP_ASIDE);
    free(world);
    free(data);
}

/* ScatterUnitsOnTile (0x47fdc0) takes the side from the cell: a unit of
   an allied side on the next waypoint of a unit in route mode 3 steps
   aside; a vehicle bit with no unit UnitAtPoint accepts asks no one. */
static void test_scatter_units_of_the_cell_side(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    world->diplomacy[0][1] = 0;
    world->diplomacy[1][0] = 0;
    GameObject *ally = spawn(world, 1, TRIKE, 3, 10);
    GameObject *mover = spawn(world, 0, TANK, 2, 10);
    Unit *walker = &mover->as.unit;
    walker->state = UNIT_STATE_TRAVEL;
    walker->destination_x = 9;
    walker->destination_y = 10;
    walker->waypoint_count = 1;
    walker->waypoint_x[0] = 3;
    walker->waypoint_y[0] = 10;
    walker->route_mode = ROUTE_GIVE_UP;
    walker->route_wait = 5;
    get_next_square(world, &world->sides[0], mover);
    EXPECT(ally->as.unit.state == UNIT_STATE_STEP_ASIDE);
    /* the record of the unit on (6, 12) says it stands on (7, 12):
       UnitAtPoint finds no vehicle for the bit, so nobody is asked */
    GameObject *stray = spawn(world, 1, TRIKE, 6, 12);
    stray->as.unit.tile_x = 7;
    stray->as.unit.next_tile_x = 7;
    unit_scatter_on_tile(world, &world->sides[0], mover, 6, 12);
    EXPECT(stray->as.unit.state == UNIT_STATE_IDLE);
    free(world);
    free(data);
}

static void order_scatter(World *world, uint16_t index)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_SCATTER;
    order.side = 0;
    order.target_index = NO_OBJECT;
    order.count = 1;
    order.list[0] = (int16_t)index;
    order_execute(world, &order);
}

/* The scatter order (0x43efa0): a free neighbour sends the unit there in
   state 7; with every neighbour taken by friends it steps aside through
   them (mode 2, state 9 then 7); with none usable nothing happens. */
static void test_scatter(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    GameObject *free_unit = spawn(world, 0, TRIKE, 2, 2);
    order_scatter(world, free_unit->index);
    Unit *unit = &free_unit->as.unit;
    EXPECT(unit->state == UNIT_STATE_TRAVEL);
    EXPECT(abs(unit->destination_x - 2) <= 1 && abs(unit->destination_y - 2) <= 1);
    EXPECT(unit->destination_x != 2 || unit->destination_y != 2);

    GameObject *crowded = spawn(world, 0, TRIKE, 8, 8);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx != 0 || dy != 0) spawn(world, 0, TRIKE, 8 + dx, 8 + dy);
    order_scatter(world, crowded->index);
    Unit *packed = &crowded->as.unit;
    EXPECT(packed->state == UNIT_STATE_STEP_ASIDE && packed->previous_state == UNIT_STATE_TRAVEL);
    EXPECT(abs(packed->destination_x - 8) <= 1 && abs(packed->destination_y - 8) <= 1);

    GameObject *walled = spawn(world, 0, TRIKE, 13, 13);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx != 0 || dy != 0) make_infantry_only(world, 13 + dx, 13 + dy);
    order_scatter(world, walled->index);
    EXPECT(walled->as.unit.state == UNIT_STATE_IDLE && walled->as.unit.destination_x == 13);

    /* units moving to a tile (state 8) ignore the order */
    GameObject *busy = spawn(world, 0, TRIKE, 2, 12);
    busy->as.unit.state = UNIT_STATE_MOVE_TO_TILE;
    order_scatter(world, busy->index);
    EXPECT(busy->as.unit.state == UNIT_STATE_MOVE_TO_TILE && busy->as.unit.destination_x == 2);
    free(world);
    free(data);
}

/* Building removal (0x435c10): a vehicle on a drive-on cell keeps its
   cell; a template with flag 0x400000 leaves its ground unbuildable. */
static void test_building_removal(void)
{
    GameData *data = make_data();
    data->templates.buildings[WALL].initial_flags |= BUILDING_NO_CONCRETE;
    World *world = make_world(data);
    uint16_t pad = building_spawn(world, 0, PAD, 8, 8, true, true, true);
    uint16_t barracks = building_spawn(world, 0, WALL, 3, 3, true, true, true);
    EXPECT(pad != NO_OBJECT && barracks != NO_OBJECT);
    GameObject *parked = spawn(world, 0, TRIKE, 8, 8);
    EXPECT(parked->as.unit.tile_x == 8 && (map_cell(&world->map, 8, 8)->flags & CELL_VEHICLE_OR_BUILDING));
    building_destroy(world, 0, pad, true);
    building_destroy(world, 0, barracks, true);
    for (int t = 0; t < 400; t++) world_tick(world);
    EXPECT(world->sides[0].lists[OBJECT_BUILDING].count == 0);
    const MapCell *occupied = map_cell(&world->map, 8, 8);
    EXPECT(!(occupied->flags & (CELL_BUILDING | CELL_BUILDING_DRIVE_ON)));
    EXPECT((occupied->flags & CELL_VEHICLE_OR_BUILDING) && (occupied->flags & CELL_OCCUPANT_SIDE_MASK) == 0);
    GameObject *other = spawn(world, 0, TRIKE, 1, 14);
    EXPECT(!can_unit_use_square(world, 8, 8, other, 0, ROUTE_STRICT));
    const MapCell *centre = map_cell(&world->map, 9, 9);
    EXPECT(!(centre->flags & (CELL_BUILDING | 0x3e8u)));
    EXPECT((centre->flags & (CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON)) == (CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON));
    const MapCell *ground = map_cell(&world->map, 3, 3);
    EXPECT(!(ground->flags & (CELL_BUILDING | CELL_WALL_ORIGIN | CELL_BUILD_ON)));
    free(world);
    free(data);
}

int main(void)
{
    test_infantry_only_cell();
    test_route_mode_three();
    test_attack_unit_far_cell();
    test_enter_and_attack_building();
    test_planning_joins_own_infantry();
    test_planning_asks_the_nearest_soldier();
    test_attack_tile_on_route();
    test_scatter_units_of_the_cell_side();
    test_scatter();
    test_building_removal();
    return 0;
}
