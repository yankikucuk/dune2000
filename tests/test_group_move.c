/* Route following and group moves (GetNextSquare 0x47b9d0, MoveUnit
   0x47c580, orders 19 and 28, spec 10.5 and 7.2): the re-plan and give-up
   rules of a blocked unit, the release of every cell reservation, and a
   mixed group sent through a gap in a wall on a synthetic map. */
#include "core/movement.h"
#include "core/orders.h"
#include "core/route_finder.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TRIKE = 0, INFANTRY = 1, TANK = 2 };
#define MAP_SIZE 24

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 3;
    for (int i = 0; i < t->unit_count; i++) {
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
    t->units[INFANTRY].speed = 2 << 16;
    t->units[TANK].crusher = 1;
    t->units[TANK].primary_weapon = 0;
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    return data;
}

static World *make_world(GameData *data)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 3);
    world->map.width = MAP_SIZE;
    world->map.height = MAP_SIZE;
    for (int i = 0; i < MAP_SIZE * MAP_SIZE; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    return world;
}

static void block_cell(World *world, int x, int y)
{
    map_cell(&world->map, x, y)->flags &= ~(uint32_t)(CELL_DRIVE_ON | CELL_WALK_ON);
}

static GameObject *spawn(World *world, int side, int template_index, int x, int y)
{
    uint16_t index = unit_spawn(world, side, template_index, x, y, x, y, 0, 0);
    EXPECT(index != NO_OBJECT);
    return side_object(&world->sides[side], index);
}

/* Prepare a travelling unit whose route holds one waypoint. */
static void give_route(World *world, GameObject *object, int to_x, int to_y, int waypoint_x, int waypoint_y)
{
    Unit *unit = &object->as.unit;
    EXPECT(unit_set_state(world, object, UNIT_STATE_TRAVEL));
    unit->destination_x = (uint8_t)to_x;
    unit->destination_y = (uint8_t)to_y;
    unit->waypoint_count = 1;
    unit->waypoint_x[0] = (uint8_t)waypoint_x;
    unit->waypoint_y[0] = (uint8_t)waypoint_y;
}

/* Every cell's unit bits (bit 3 and the infantry slots) must be exactly
   the ones the side's units stand on or have reserved (blockTo). */
static bool reservations_consistent(const World *world, int side)
{
    static uint32_t expected[MAP_SIZE * MAP_SIZE];
    memset(expected, 0, sizeof expected);
    const Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(owner, i)->next) {
        const Unit *unit = &side_object_const(owner, i)->as.unit;
        bool infantry = world->data->templates.units[unit->template_index].infantry != 0;
        expected[unit->tile_y * MAP_SIZE + unit->tile_x] |= infantry ? 0x20u << unit->slot_current : 0x8u;
        if (unit->flags & UNIT_BLOCK_TO_MARKED) {
            expected[unit->next_tile_y * MAP_SIZE + unit->next_tile_x] |= infantry ? 0x20u << unit->slot_next : 0x8u;
        }
    }
    for (int i = 0; i < MAP_SIZE * MAP_SIZE; i++) {
        if ((world->map.cells[i].flags & 0x3e8u) != expected[i]) return false;
    }
    return true;
}

/* An empty route whose search finds no node: the failures count in the
   route mode with waits of 8 + (index & 7); an unarmed unit gives up at
   mode 3, an armed one past it (0x47bf5c..0x47bfc3). */
static void test_failed_searches_give_up(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) block_cell(world, 2 + dx, 2 + dy);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) block_cell(world, 2 + dx, 8 + dy);
    GameObject *trike = spawn(world, 0, TRIKE, 2, 2);
    GameObject *tank = spawn(world, 0, TANK, 2, 8);
    GameObject *units[2] = {trike, tank};
    for (int k = 0; k < 2; k++) {
        GameObject *object = units[k];
        Unit *unit = &object->as.unit;
        EXPECT(unit_set_state(world, object, UNIT_STATE_TRAVEL));
        unit->destination_x = 12;
        unit->destination_y = unit->tile_y;
        int give_up_mode = k == 0 ? 3 : 4;
        for (int mode = 1; mode < give_up_mode; mode++) {
            get_next_square(world, &world->sides[0], object);
            EXPECT(unit->route_mode == mode && unit->route_wait == 8 + (object->index & 7));
            EXPECT(unit->destination_x == 12 && unit->route_blocked == 0);
            EXPECT(unit->next_tile_x == unit->tile_x && unit->next_tile_y == unit->tile_y);
            unit->route_wait = 0;
        }
        get_next_square(world, &world->sides[0], object);
        EXPECT(unit->route_mode == 0 && unit->waypoint_count == 0);
        EXPECT(unit->destination_x == unit->tile_x && unit->destination_y == unit->tile_y);
        EXPECT(unit->route_wait == 0x50 + (object->index & 0xf));
    }
    free(world);
    free(data);
}

/* A friendly unit on the next waypoint while the destination is out of
   reach (0x47bb75..0x47bcb3): the first time the failed re-plan sets the
   long wait 0x320 + (index & 0x3f), which needs the 16-bit field; once
   blocked in mode 2 the unit gives up its destination. */
static void test_blocked_by_friend(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    block_cell(world, 12, 2);
    GameObject *tank = spawn(world, 0, TANK, 2, 2);
    GameObject *friend = spawn(world, 0, TRIKE, 3, 2);
    Unit *unit = &tank->as.unit;
    give_route(world, tank, 12, 2, 3, 2);
    unit->route_mode = ROUTE_ATTACK_MOVE;
    get_next_square(world, &world->sides[0], tank);
    EXPECT(unit->route_wait == 0x320 + (tank->index & 0x3f) && unit->route_wait > 0xff);
    EXPECT(unit->route_blocked == 1 && unit->route_mode == ROUTE_ATTACK_MOVE && unit->waypoint_count == 1);
    EXPECT(unit->next_tile_x == 2 && unit->next_tile_y == 2);
    EXPECT(friend->as.unit.state == UNIT_STATE_STEP_ASIDE);    /* asked to scatter (0x47fdc0) */
    unit->route_wait = 0;
    get_next_square(world, &world->sides[0], tank);
    EXPECT(unit->destination_x == 2 && unit->destination_y == 2 && unit->waypoint_count == 0);
    EXPECT(unit->route_mode == 0 && unit->route_wait == 0x50 + (tank->index & 0xf));
    free(world);
    free(data);
}

/* A free waypoint is taken; the mode is reset only when the unit was
   blocked before (0x47bea3..0x47bedd). A longer re-plan while blocked
   with a budget below 10 empties the route (0x47bc67). */
static void test_step_and_budget(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    GameObject *trike = spawn(world, 0, TRIKE, 2, 2);
    Unit *unit = &trike->as.unit;
    give_route(world, trike, 6, 2, 3, 2);
    unit->route_mode = 1;
    unit->route_budget = 4;
    get_next_square(world, &world->sides[0], trike);
    EXPECT(unit->next_tile_x == 3 && unit->waypoint_count == 0 && unit->route_mode == 1 && unit->route_budget == 3);
    give_route(world, trike, 6, 2, 3, 2);
    unit->route_mode = ROUTE_ATTACK_MOVE;
    unit->route_blocked = 1;
    get_next_square(world, &world->sides[0], trike);
    EXPECT(unit->next_tile_x == 3 && unit->route_mode == 0 && unit->route_blocked == 0);

    /* a moving friend on the waypoint is tolerated in mode 1; the strict
       re-plan round it is complete but not shorter than budget 0 + 10 */
    GameObject *friend = spawn(world, 0, TRIKE, 3, 6);
    EXPECT(unit_set_state(world, friend, UNIT_STATE_TRAVEL));
    GameObject *runner = spawn(world, 0, TRIKE, 2, 6);
    Unit *walker = &runner->as.unit;
    give_route(world, runner, 16, 6, 3, 6);
    walker->route_mode = 1;
    walker->route_blocked = 1;
    get_next_square(world, &world->sides[0], runner);
    EXPECT(walker->waypoint_count == 0 && walker->route_mode == 1);
    EXPECT(walker->route_wait == 0x50 + (runner->index & 0xf) && walker->route_blocked == 1);
    free(world);
    free(data);
}

static void order_units(World *world, int type, const GameObject *const *units, int count, int x, int y)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = 0;
    order.tile_x = (uint16_t)x;
    order.tile_y = (uint16_t)y;
    order.target_index = NO_OBJECT;
    order.count = (uint16_t)count;
    for (int i = 0; i < count; i++) order.list[i] = (int16_t)units[i]->index;
    order_execute(world, &order);
}

/* Orders 19 and 28: a unit waiting for a carryall still takes a move
   (0x487700 is asked with 1); the follow-up state is idle; a stop half
   way through a step ends on the next tile (0x43f0d0) and leaves no
   reservation behind. */
static void test_move_and_stop_orders(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    GameObject *trike = spawn(world, 0, TRIKE, 2, 2);
    Unit *unit = &trike->as.unit;
    unit->state = UNIT_STATE_WAIT_CARRYALL;
    unit->previous_state = UNIT_STATE_HUNT;
    const GameObject *list[1] = {trike};
    order_units(world, ORDER_MOVE, list, 1, 9, 2);
    EXPECT(unit->state == UNIT_STATE_TRAVEL && unit->previous_state == 1 && unit->destination_x == 9);
    int ticks = 0;
    while (!(unit->flags & UNIT_BLOCK_TO_MARKED) && ticks++ < 200) world_tick(world);
    EXPECT(unit->steps_left > unit->half_step);
    int stop_x = unit->next_tile_x, stop_y = unit->next_tile_y;
    order_units(world, ORDER_STOP_UNITS, list, 1, 0, 0);
    EXPECT(unit->destination_x == stop_x && unit->destination_y == stop_y);
    for (ticks = 0; unit->state != UNIT_STATE_IDLE && ticks < 200; ticks++) {
        world_tick(world);
        EXPECT(reservations_consistent(world, 0));
    }
    EXPECT(unit->state == UNIT_STATE_IDLE && unit->tile_x == stop_x && unit->tile_y == stop_y);
    EXPECT(!(unit->flags & UNIT_BLOCK_TO_MARKED));
    free(world);
    free(data);
}

/* A mixed group of nine (four soldiers in one cell, three trikes, two
   tanks) sent to one tile beyond a wall with a gap: every unit arrives
   at the tile or stops next to it, and at no tick does a cell keep a
   reservation of a unit that is not there. */
static void test_group_through_gap(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    for (int y = 0; y < MAP_SIZE; y++) {
        if (y >= 14 && y <= 15) continue;      /* the gap */
        block_cell(world, 11, y);
    }
    GameObject *group[9];
    int count = 0;
    for (int i = 0; i < 4; i++) group[count++] = spawn(world, 0, INFANTRY, 4, 6);
    group[count++] = spawn(world, 0, TRIKE, 5, 6);
    group[count++] = spawn(world, 0, TRIKE, 4, 7);
    group[count++] = spawn(world, 0, TRIKE, 5, 7);
    group[count++] = spawn(world, 0, TANK, 3, 6);
    group[count++] = spawn(world, 0, TANK, 3, 7);
    order_units(world, ORDER_MOVE, (const GameObject *const *)group, count, 17, 6);
    int ticks;
    for (ticks = 0; ticks < 6000; ticks++) {
        world_tick(world);
        EXPECT(reservations_consistent(world, 0));
        bool all_idle = true;
        for (int i = 0; i < count; i++) all_idle = all_idle && group[i]->as.unit.state == UNIT_STATE_IDLE;
        if (all_idle) break;
    }
    EXPECT(ticks < 6000);
    for (int i = 0; i < count; i++) {
        const Unit *unit = &group[i]->as.unit;
        EXPECT(abs(unit->tile_x - 17) <= 2 && abs(unit->tile_y - 6) <= 2);
        EXPECT(unit->steps_left == 0 && !(unit->flags & UNIT_BLOCK_TO_MARKED));
    }
    free(world);
    free(data);
}

int main(void)
{
    test_failed_searches_give_up();
    test_blocked_by_friend();
    test_step_and_budget();
    test_move_and_stop_orders();
    test_group_through_gap();
    return 0;
}
