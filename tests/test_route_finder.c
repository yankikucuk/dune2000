/* The route finder (FindPath 0x447030 and the clean-up pass 0x448200,
   spec 10.5) on synthetic maps. Every expected route below was worked out
   by hand by stepping through the original's instructions: the Bresenham
   walk of 0x448280 / 0x448360, the exit points of 0x446ea0, the lockstep
   followers of 0x4468f0 and the clean-up helpers 0x447eb0, 0x447f50 and
   0x448040. */
#include "core/movement.h"
#include "core/route_finder.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TRIKE = 0, INFANTRY = 1 };

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 2;
    for (int i = 0; i < t->unit_count; i++) {
        UnitTemplate *u = &t->units[i];
        u->hit_points = 100;
        u->speed = 4 << 16;
        u->primary_weapon = 0xff;
        u->secondary_weapon = 0xff;
        u->sight_range = 2;
        u->turret_element = -1;
        u->death_explosion = 0xff;
    }
    t->units[INFANTRY].infantry = 1;
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    return data;
}

static World *make_world(GameData *data)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 5);
    world->map.width = 16;
    world->map.height = 16;
    for (int i = 0; i < 16 * 16; i++) {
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

static GameObject *spawn(World *world, int template_index, int x, int y)
{
    uint16_t index = unit_spawn(world, 0, template_index, x, y, x, y, 0, 0);
    EXPECT(index != NO_OBJECT);
    return side_object(&world->sides[0], index);
}

/* A found route: FindPath, then (when asked) the clean-up pass. */
typedef struct Route {
    uint8_t status;
    uint32_t remaining;
    uint32_t length;
    PathNode *nodes;
} Route;

static Route find(World *world, const GameObject *object, int fx, int fy, int tx, int ty, bool clean)
{
    Route route = {0, 0xdead, 0, NULL};
    route.nodes = route_find_path(world, fx, fy, tx, ty, object, 0, &route.status, &route.remaining, &route.length,
                                  ROUTE_STRICT);
    if (clean) route.nodes = route_clean_path(world, fx, fy, object, 0, route.nodes, &route.length, ROUTE_STRICT);
    return route;
}

static bool route_is(const Route *route, const int (*expected)[2], uint32_t count)
{
    if (route->length != count) return false;
    for (uint32_t i = 0; i < count; i++) {
        if (route->nodes[i].x != expected[i][0] || route->nodes[i].y != expected[i][1]) return false;
    }
    return true;
}

/* Open ground: the Bresenham walk of 0x448360 takes the diagonal while
   its error is not negative, so (2,2) -> (8,5) starts diagonally. */
static void test_open_line(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    GameObject *trike = spawn(world, TRIKE, 2, 2);
    static const int expected[][2] = {{3, 3}, {4, 3}, {5, 4}, {6, 4}, {7, 5}, {8, 5}};
    Route route = find(world, trike, 2, 2, 8, 5, true);
    EXPECT(route.status == PATH_COMPLETE && route.remaining == 0);
    EXPECT(route_is(&route, expected, 6));
    EXPECT(route_best_angle(4, 2, 5, 2) == 8 && route_best_angle(4, 2, 5, 3) == 12);
    EXPECT(route_best_angle(4, 2, 3, 1) == 28 && route_best_angle(4, 2, 4, 6) == 16);
    EXPECT(route_best_angle(4, 2, 4, 2) == 4);    /* "Invalid parameters" still returns 4 */
    free(world);
    free(data);
}

/* A wall at x = 5, rows 0..4, across the line (2,2) -> (8,2). The exit
   point (6,2) is the sub-target; follower A (clockwise, first probe
   south-east) goes round the south end and reaches it on the fifth step
   while B is still climbing north. The clean-up pass then drops (4,2)
   and (6,2), whose neighbours touch. */
static void test_wall_detour(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    for (int y = 0; y <= 4; y++) block_cell(world, 5, y);
    GameObject *trike = spawn(world, TRIKE, 2, 2);
    static const int raw[][2] = {{3, 2}, {4, 2}, {4, 3}, {4, 4}, {5, 5}, {6, 4}, {6, 3}, {6, 2}, {7, 2}, {8, 2}};
    Route route = find(world, trike, 2, 2, 8, 2, false);
    EXPECT(route.status == PATH_COMPLETE && route.remaining == 0);
    EXPECT(route_is(&route, raw, 10));
    static const int cleaned[][2] = {{3, 2}, {4, 3}, {4, 4}, {5, 5}, {6, 4}, {6, 3}, {7, 2}, {8, 2}};
    route = find(world, trike, 2, 2, 8, 2, true);
    EXPECT(route_is(&route, cleaned, 8));
    free(world);
    free(data);
}

/* The destination itself is blocked: the route ends at the node closest
   to it (0x447ab9); both lists are equal, so B is returned, status 4. */
static void test_blocked_destination(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    block_cell(world, 8, 2);
    GameObject *trike = spawn(world, TRIKE, 2, 2);
    static const int expected[][2] = {{3, 2}, {4, 2}, {5, 2}, {6, 2}, {7, 2}};
    Route route = find(world, trike, 2, 2, 8, 2, true);
    EXPECT(route.status == PATH_PARTIAL && route.remaining == 1);
    EXPECT(route_is(&route, expected, 5));
    free(world);
    free(data);
}

/* Walled in: neither follower finds a neighbour (eight probes each), so
   FindPath reports a dead end with no node and node 0 = the start tile
   (0x447c64). A unit of another class sees no wall and walks straight. */
static void test_dead_end(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) map_cell(&world->map, 2 + dx, 2 + dy)->flags &= ~(uint32_t)CELL_DRIVE_ON;
    GameObject *trike = spawn(world, TRIKE, 2, 2);
    Route route = find(world, trike, 2, 2, 8, 2, true);
    EXPECT(route.status == PATH_DEAD_END && route.length == 0 && route.remaining == 6);
    EXPECT(route.nodes[0].x == 2 && route.nodes[0].y == 2);
    GameObject *foot = spawn(world, INFANTRY, 2, 2);
    route = find(world, foot, 2, 2, 8, 2, true);
    EXPECT(route.status == PATH_COMPLETE && route.length == 6);
    free(world);
    free(data);
}

/* One blocked cell (5,2) on the line (2,2) -> (8,2): follower A's first
   probe (south-east) is free and already touches the exit point (6,2). */
static void test_single_cell_obstacle(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    block_cell(world, 5, 2);
    GameObject *trike = spawn(world, TRIKE, 2, 2);
    static const int raw[][2] = {{3, 2}, {4, 2}, {5, 3}, {6, 2}, {7, 2}, {8, 2}};
    Route route = find(world, trike, 2, 2, 8, 2, false);
    EXPECT(route.status == PATH_COMPLETE);
    EXPECT(route_is(&route, raw, 6));
    /* clean-up: (5,3) sits between (4,2) and (6,2), two apart on x in
       the same row, but the straight tile (5,2) is blocked, so it stays;
       (3,2) stays as (4,2) is two tiles from the start */
    route = find(world, trike, 2, 2, 8, 2, true);
    EXPECT(route_is(&route, raw, 6));
    free(world);
    free(data);
}

/* The clean-up helpers on hand-made routes from (2,2). */
static void test_clean_pass(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    GameObject *trike = spawn(world, TRIKE, 2, 2);
    static const int straight[][2] = {{3, 2}, {4, 2}, {5, 2}};
    /* 0x447eb0: the first repeated node closes a loop; the nodes before
       it move up and the route starts two nodes later */
    PathNode loop[] = {{3, 2}, {4, 2}, {4, 3}, {4, 2}, {5, 2}};
    Route route = {PATH_COMPLETE, 0, 5, loop};
    route.nodes = route_clean_path(world, 2, 2, trike, 0, loop, &route.length, ROUTE_STRICT);
    EXPECT(route.nodes == &loop[2] && route_is(&route, straight, 3));
    /* 0x447f50: node 0 goes when node 1 already touches the unit */
    PathNode corner[] = {{3, 3}, {3, 2}, {4, 2}, {5, 2}};
    route = (Route){PATH_COMPLETE, 0, 4, corner};
    route.nodes = route_clean_path(world, 2, 2, trike, 0, corner, &route.length, ROUTE_STRICT);
    EXPECT(route_is(&route, straight, 3));
    /* 0x448040: the unit's tile and node 1 lie two apart in one row, so
       node 0 moves onto that row when the tile between is free */
    PathNode dogleg[] = {{3, 3}, {4, 2}, {5, 2}};
    route = (Route){PATH_COMPLETE, 0, 3, dogleg};
    route.nodes = route_clean_path(world, 2, 2, trike, 0, dogleg, &route.length, ROUTE_STRICT);
    EXPECT(route_is(&route, straight, 3));
    PathNode kept[] = {{3, 3}, {4, 2}, {5, 2}};
    block_cell(world, 3, 2);
    route = (Route){PATH_COMPLETE, 0, 3, kept};
    route.nodes = route_clean_path(world, 2, 2, trike, 0, kept, &route.length, ROUTE_STRICT);
    EXPECT(route.length == 3 && route.nodes[0].x == 3 && route.nodes[0].y == 3);
    free(world);
    free(data);
}

int main(void)
{
    test_clean_pass();
    test_open_line();
    test_wall_detour();
    test_blocked_destination();
    test_dead_end();
    test_single_cell_obstacle();
    return 0;
}
