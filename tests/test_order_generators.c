/* The order generators 0x440df0 .. 0x441dd0
   (engine-spec-v2/09-interface-ingame/order-generators.md). */
#include "core/building.h"
#include "core/order_generators.h"
#include "core/orders.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TRIKE = 0, HARVESTER = 1, ENGINEER = 2, MCV = 3, UNARMED = 4 };
enum { YARD = 0, TURRET = 1 };

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 5;
    for (int i = 0; i < t->unit_count; i++) {
        UnitTemplate *u = &t->units[i];
        u->house_mask = 0xff;
        u->type_id = (uint8_t)i;
        u->hit_points = 100;
        u->speed = 4 << 16;
        u->primary_weapon = 0;
        u->secondary_weapon = 0xff;
        u->turret_element = -1;
        u->factory_type = -1;
        u->second_dependency = -1;
        u->death_explosion = 0xff;
        u->sight_range = 2;
    }
    t->units[HARVESTER].special_kind = KIND_HARVESTER;
    t->units[ENGINEER].special_kind = KIND_ENGINEER;
    t->units[ENGINEER].infantry = 1;
    t->units[MCV].special_kind = KIND_MCV;
    t->units[UNARMED].primary_weapon = 0xff;
    t->building_count = 2;
    for (int i = 0; i < t->building_count; i++) {
        BuildingTemplate *b = &t->buildings[i];
        b->hit_points = 1000;
        b->house_mask = 0xff;
        b->type_id = (uint8_t)i;
        b->footprint = 0x0033;
        b->solid_mask = 0x0033;
        b->height_px = 64;
        b->width_px = 64;
        b->prerequisite1 = -1;
        b->prerequisite2 = -1;
        b->death_explosion = 0xff;
        b->sight_range = 2;
        b->turret_element = -1;
        b->initial_flags = BUILDING_REAL;
    }
    t->buildings[YARD].kind = BUILDING_KIND_CONSTRUCTION_YARD;
    t->buildings[TURRET].kind = BUILDING_KIND_TURRET;
    t->buildings[TURRET].turret_element = 3;
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    return data;
}

static World *make_world(GameData *data)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 5);
    world->map.width = 32;
    world->map.height = 32;
    for (int i = 0; i < 32 * 32; i++) world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    return world;
}

static GameObject *object(World *world, int side, uint16_t index)
{
    return side_object(&world->sides[side], index);
}

static const Order *last_order(const World *world)
{
    return world->orders.count > 0 ? &world->orders.orders[world->orders.count - 1] : NULL;
}

/* The selection generators take the selected, living units in list order
   and filter by their own rules; nothing is queued for an empty list. */
static void test_selection_generators(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    uint16_t trike = unit_spawn(world, 0, TRIKE, 2, 2, 2, 2, 0, 0);
    uint16_t harvester = unit_spawn(world, 0, HARVESTER, 3, 2, 3, 2, 0, 0);
    uint16_t engineer = unit_spawn(world, 0, ENGINEER, 4, 2, 4, 2, 0, 0);
    uint16_t unarmed = unit_spawn(world, 0, UNARMED, 5, 2, 5, 2, 0, 0);
    uint16_t enemy = unit_spawn(world, 1, TRIKE, 20, 20, 20, 20, 0, 0);
    uint16_t own_yard = building_spawn(world, 0, YARD, 10, 10, true, false, true);
    generate_unit_guard_order(world, 0);
    EXPECT(world->orders.count == 0);    /* nothing selected */
    uint16_t picked[] = {trike, harvester, engineer, unarmed};
    for (int i = 0; i < 4; i++) object(world, 0, picked[i])->as.unit.selected = 1;
    /* the guard order: armed units only (template +0xc != 0xff) */
    generate_unit_guard_order(world, 0);
    const Order *order = last_order(world);
    EXPECT(order->type == ORDER_GUARD && order->count == 3);
    for (int i = 0; i < order->count; i++) EXPECT(order->list[i] != (int16_t)unarmed);
    /* a dying unit is left out (state 0x11) */
    object(world, 0, trike)->as.unit.state = UNIT_STATE_DYING;
    generate_unit_scatter_order(world, 0);
    EXPECT(last_order(world)->type == ORDER_SCATTER && last_order(world)->count == 3);
    object(world, 0, trike)->as.unit.state = UNIT_STATE_IDLE;
    /* the attack on an own building: no harvester, MCV or thumper, no
       engineer or saboteur either (0x4411f1 .. 0x44122e) */
    generate_unit_attack_building_order(world, 0, 0, own_yard);
    order = last_order(world);
    EXPECT(order->type == ORDER_ATTACK_BUILDING && order->count == 2 && order->target_index == own_yard && order->target_side == 0);
    /* against another side's building the engineer takes part */
    generate_unit_attack_building_order(world, 0, 1, 7);
    EXPECT(last_order(world)->count == 3);
    /* the attack on a unit refuses a target that is not a unit (fatal in the original) */
    int orders = world->orders.count;
    generate_unit_attack_unit_order(world, 0, 1, 5);
    EXPECT(world->orders.count == orders);
    generate_unit_attack_unit_order(world, 0, 1, enemy);
    EXPECT(last_order(world)->type == ORDER_ATTACK_UNIT && last_order(world)->count == 3);
    /* the repair order takes non-infantry; the pad slot as the target */
    generate_unit_repair_order(world, 0, 0xffff);
    EXPECT(last_order(world)->type == ORDER_REPAIR_UNIT && last_order(world)->count == 3 && last_order(world)->target_index == 0xffff);
    /* the move order: only the low byte of the cell counts, outside the map nothing */
    orders = world->orders.count;
    generate_unit_move_order(world, 0, 0x105, 3);
    EXPECT(last_order(world)->type == ORDER_MOVE && last_order(world)->tile_x == 5 && last_order(world)->count == 4);
    generate_unit_move_order(world, 0, 40, 3);
    EXPECT(world->orders.count == orders + 1);
    free(world);
    free(data);
}

/* 0x4415e0: one counter for both records, so selected units alone give
   two orders and the building record lists the units first. */
static void test_stop_order(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    uint16_t trike = unit_spawn(world, 0, TRIKE, 2, 2, 2, 2, 0, 0);
    uint16_t turret = building_spawn(world, 0, TURRET, 10, 10, true, false, true);
    object(world, 0, trike)->as.unit.selected = 1;
    generate_stop_order(world, 0);
    EXPECT(world->orders.count == 2);
    EXPECT(world->orders.orders[0].type == ORDER_STOP_UNITS && world->orders.orders[0].count == 1);
    EXPECT(world->orders.orders[1].type == ORDER_STOP_BUILDINGS && world->orders.orders[1].count == 1);
    object(world, 0, turret)->as.building.selected = 1;
    generate_stop_order(world, 0);
    const Order *buildings = last_order(world);
    EXPECT(buildings->type == ORDER_STOP_BUILDINGS && buildings->count == 2);
    EXPECT(buildings->list[0] == (int16_t)trike && buildings->list[1] == (int16_t)turret);
    /* only buildings: the unit record stays empty and is not queued */
    object(world, 0, trike)->as.unit.selected = 0;
    int orders = world->orders.count;
    generate_stop_order(world, 0);
    EXPECT(world->orders.count == orders + 1 && last_order(world)->type == ORDER_STOP_BUILDINGS);
    free(world);
    free(data);
}

/* 0x441840 lists every selected building; 0x4416c0 only those with a turret. */
static void test_building_generators(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    uint16_t yard = building_spawn(world, 0, YARD, 2, 2, true, false, true);
    uint16_t turret = building_spawn(world, 0, TURRET, 10, 10, true, false, true);
    object(world, 0, yard)->as.building.selected = 1;
    object(world, 0, turret)->as.building.selected = 1;
    generate_set_primary_order(world, 0);
    const Order *order = last_order(world);
    EXPECT(order->type == ORDER_SET_PRIMARY && order->count == 2);
    generate_building_attack_unit_order(world, 0, 1, 4);
    order = last_order(world);
    EXPECT(order->type == ORDER_BUILDING_ATTACK_UNIT && order->count == 1 && order->list[0] == (int16_t)turret);
    free(world);
    free(data);
}

/* 0x441c40 queues one purchase until ProcessOrder runs it; 0x4414f0
   picks the first other side with a selection and stops once the mission
   is lost; 0x441b40 refuses the local side's sale then. */
static void test_one_shot_generators(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    generate_starport_purchase_order(world, 0);
    generate_starport_purchase_order(world, 0);
    EXPECT(world->orders.count == 1 && world->sides[0].purchase_queued);
    generate_starport_purchase_order(world, 1);
    EXPECT(world->orders.count == 2);
    uint16_t enemy = unit_spawn(world, 3, TRIKE, 20, 20, 20, 20, 0, 0);
    building_spawn(world, 2, YARD, 25, 25, true, false, true);
    generate_ally_order(world, 0);
    EXPECT(world->orders.count == 2);    /* no other side has a selection */
    object(world, 3, enemy)->as.unit.selected = 1;
    generate_ally_order(world, 0);
    EXPECT(last_order(world)->type == ORDER_ALLY && last_order(world)->list[0] == 3);
    uint16_t yard = side_first(&world->sides[2], OBJECT_BUILDING);
    object(world, 2, yard)->as.building.selected = 1;
    generate_ally_order(world, 0);
    EXPECT(last_order(world)->list[0] == 2);    /* the lowest side wins */
    world->lost = true;
    int orders = world->orders.count;
    generate_ally_order(world, 0);
    generate_sell_order(world, 0, 5);
    EXPECT(world->orders.count == orders);
    generate_sell_order(world, 2, yard);
    EXPECT(last_order(world)->type == ORDER_SELL && (uint16_t)last_order(world)->list[0] == yard);
    free(world);
    free(data);
}

/* 0x441970: the building record's type only (fatal otherwise); the cell's low bytes. */
static void test_place_order(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    world->sides[0].building_build.type = 1;
    generate_build_place_building_order(world, 0, 0, 4, 5);
    EXPECT(world->orders.count == 0);
    generate_build_place_building_order(world, 0, 0x101, 0x104, 5);
    const Order *order = last_order(world);
    EXPECT(order->type == ORDER_PLACE_BUILDING && order->list[0] == 1 && order->building_x == 4 && order->building_y == 5);
    generate_special_weapon_order(world, 0, KIND_ORNITHOPTER, 7, 8);
    order = last_order(world);
    /* GenerateSpecialWeaponOrder (0x441dd0) fills the cell words +0x1a / +0x1c only */
    EXPECT(order->type == ORDER_SPECIAL_WEAPON && order->list[0] == KIND_ORNITHOPTER && order->tile_x == 7 && order->tile_y == 8);
    EXPECT(order->building_x == 0 && order->building_y == 0);
    free(world);
    free(data);
}

int main(void)
{
    test_selection_generators();
    test_stop_order();
    test_building_generators();
    test_one_shot_generators();
    test_place_order();
    return 0;
}
