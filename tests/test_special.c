/* Special units: carryall lifts, the sandworm, thumper, Devastator, Deviator,
   the repair pad, the Death Hand and the Fremen call (spec 7.1.1, 7.1.2,
   7.2.2). */
#include "core/building.h"
#include "core/combat.h"
#include "core/credits.h"
#include "core/movement.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/transport.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TANK = 0, HARVESTER = 1, CARRYALL = 2, WORM = 3, DEVASTATOR = 4, THUMPER = 5, DEVIATOR = 6, MISSILE = 7, ENGINEER = 8, SABOTEUR = 9,
       FREMEN = 10 };
enum { REFINERY = 0, PAD = 1, PALACE = 2 };
enum { GUN = 0, DEV_BULLET = 1, DEVIATOR_BULLET = 2, WARHEAD_BULLET = 3 };

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 11;
    for (int i = 0; i < 11; i++) {
        UnitTemplate *u = &t->units[i];
        u->house_mask = 0xff;
        u->type_id = (uint8_t)i;
        u->hit_points = 300;
        u->speed = 4 << 16;
        u->primary_weapon = 0xff;
        u->secondary_weapon = 0xff;
        u->cost = 400;
        u->factory_type = -1;
        u->second_dependency = -1;
        u->turret_element = -1;
        u->sight_range = 2;
        u->rate_of_fire = 8;
        u->death_explosion = 0xff;
        u->muzzle_explosion = 0xff;
        u->armour_class = 1;
    }
    t->units[TANK].primary_weapon = GUN;
    t->units[HARVESTER].special_kind = KIND_HARVESTER;
    t->units[CARRYALL].special_kind = KIND_CARRYALL;
    t->units[CARRYALL].speed = 8 << 16;
    t->units[WORM].special_kind = KIND_SANDWORM;
    t->units[WORM].hit_points = 1000;
    t->units[DEVASTATOR].special_kind = KIND_DEVASTATOR;
    t->units[THUMPER].special_kind = KIND_THUMPER;
    t->units[THUMPER].infantry = 1;
    t->units[DEVIATOR].special_kind = KIND_DEVIATOR;
    t->units[DEVIATOR].primary_weapon = DEVIATOR_BULLET;
    t->units[MISSILE].special_kind = KIND_DEATH_HAND;
    t->units[MISSILE].primary_weapon = WARHEAD_BULLET;
    t->units[MISSILE].speed = 491520;    /* 7.5 px, the retail DEATH_HAND (the trig tables stop at 16 px) */
    t->units[ENGINEER].special_kind = KIND_ENGINEER;
    t->units[ENGINEER].infantry = 1;
    t->units[SABOTEUR].special_kind = KIND_SABOTEUR;
    t->units[SABOTEUR].infantry = 1;
    t->units[FREMEN].special_kind = KIND_FREMEN;
    t->units[FREMEN].infantry = 1;
    t->units[FREMEN].factory_type = PALACE;           /* the palace's type id */
    t->units[FREMEN].factory_house_mask = 0xff;
    t->bullet_count = 4;
    for (int b = 0; b < 4; b++) {
        t->bullets[b].speed = 8 << 16;
        t->bullets[b].damage = 60;
        t->bullets[b].range = 4 * 32;
        t->bullets[b].hit_explosion = -1;
        t->bullet_facing_frames[b] = 1;
    }
    t->bullets[DEV_BULLET].damage = 1000;    /* 333 at the next tile with the falloff */
    t->bullets[DEVIATOR_BULLET].damage = 1;
    t->bullets[DEVIATOR_BULLET].flags = BULLET_DEVIATES;    /* bullet flag 0x40, as the shipped DEVIATOR gas */
    t->bullets[WARHEAD_BULLET].damage = 200;
    t->bullets[WARHEAD_BULLET].flags = 0x180;          /* dropped, as the shipped DHBOMB */
    t->bullets[WARHEAD_BULLET].speed = 6 << 16;
    t->building_count = 3;
    for (int i = 0; i < 3; i++) {
        BuildingTemplate *b = &t->buildings[i];
        memset(b, 0, sizeof *b);
        b->hit_points = 1000; b->house_mask = 0xff; b->footprint = 0x0333; b->solid_mask = 0x0333; b->height_px = 96; b->width_px = 96;
        b->prerequisite1 = -1; b->prerequisite2 = -1; b->death_explosion = 0xff; b->exit_x = 1; b->exit_y = 3; b->sight_range = 2;
        b->type_id = (uint8_t)i; b->initial_flags = BUILDING_REAL;
        for (int level = 0; level < 4; level++) { b->cost[level] = 1000; b->build_step[level] = 1000; }
    }
    t->buildings[REFINERY].kind = BUILDING_KIND_REFINERY;
    t->buildings[PAD].kind = BUILDING_KIND_REPAIR_PAD;
    t->buildings[PAD].footprint = 0x0777; t->buildings[PAD].solid_mask = 0x0777;
    t->buildings[PAD].exit_x = 1; t->buildings[PAD].exit_y = 1;
    t->buildings[PALACE].kind = BUILDING_KIND_PALACE_A;
    t->buildings[PALACE].exit2_x = 0; t->buildings[PALACE].exit2_y = 4;
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    t->special_ids[51] = DEV_BULLET;
    t->special_ids[19] = MISSILE;    /* 0x6cec2b: order 48 launches this template (0x486aeb) */
    t->special_ids[21] = FREMEN;     /* 0x6cec2d: the Fremen call adds this template (0x440680) */
    t->special_ids[11] = PALACE;     /* 0x6cec23: 0x42ab00 sends this type id to the kind-17 palace first */
    for (int w = 0; w < 30; w++) {
        for (int c = 0; c < 12; c++) data->armour.percent[w][c] = 100;
        data->armour.radius[w] = 48;
    }
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    data->vars.harvester_drive_distance = 16;
    data->vars.repair_drive_distance = 400;
    data->vars.unit_repair_value = 50;
    data->vars.sandworm_appetite = 3;
    data->vars.sandworm_initial_sleep = 0;
    data->vars.sandworm_fed_sleep = 2;
    data->vars.sandworm_shot_sleep = 2;
    data->vars.devastator_explode_delay = 5;
    data->vars.death_hand_accuracy = 0;
    data->vars.number_of_fremen = 2;    /* the shipped VARS.BIN byte 0x3c */
    data->vars.harvest_load_spice_delay = 2;
    data->vars.harvest_unload_delay = 1;
    data->vars.harvest_blob_value = 100;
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

static World *make_world(GameData *data, int size)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 21);
    world->map.width = size;
    world->map.height = size;
    for (int i = 0; i < size * size; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    for (int s = 0; s < SIDE_COUNT; s++) world->sides[s].starting_cash = 5000;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    return world;
}

static void run(World *world, int ticks)
{
    for (int i = 0; i < ticks; i++) world_tick(world);
}

static void test_carryall_lift(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 48);
    Side *side = &world->sides[0];
    uint16_t refinery = building_spawn(world, 0, REFINERY, 4, 4, true, true, true);
    map_cell(&world->map, 40, 40)->flags |= 4u << CELL_SPICE_SHIFT;
    uint16_t carryall = unit_spawn(world, 0, CARRYALL, 20, 20, 20, 20, 0, 0);
    uint16_t harvester = unit_spawn(world, 0, HARVESTER, 5, 7, 5, 7, 0, 0);
    Unit *unit = &side_object(side, harvester)->as.unit;
    Unit *carrier = &side_object(side, carryall)->as.unit;
    EXPECT(side->request_count == 1 && unit->refinery_index == refinery);
    int ticks = 0;
    bool lifted = false;
    while (ticks < 1500) {
        world_tick(world);
        ticks++;
        if (unit->flags & UNIT_CARRIED) lifted = true;
        if (lifted && !(unit->flags & UNIT_CARRIED)) break;
    }
    EXPECT(lifted && ticks < 1500);
    EXPECT(abs(unit->tile_x - 40) <= 2 && abs(unit->tile_y - 40) <= 2);      /* set down near the spice */
    EXPECT(!(carrier->flags & UNIT_CARRIED) && (unit->flags & UNIT_CARRIED) == 0);
    EXPECT(map_cell(&world->map, unit->tile_x, unit->tile_y)->flags & CELL_VEHICLE_OR_BUILDING);
    run(world, 200);
    EXPECT(unit->cargo > 0 || unit->state == UNIT_STATE_HARVEST || unit->state == UNIT_STATE_HARVESTER_DRIVE || unit->state == UNIT_STATE_WAIT_CARRYALL || unit->state == 19);
    free(world);
    free(data);
}

static void test_sandworm_and_thumper(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 32);
    uint16_t worm = unit_spawn(world, 7, WORM, 2, 2, 2, 2, 0, 0);
    uint16_t tank = unit_spawn(world, 0, TANK, 20, 20, 20, 20, 0, 0);
    Unit *worm_unit = &side_object(&world->sides[7], worm)->as.unit;
    EXPECT(worm_unit->state == UNIT_STATE_WORM_SLEEP && (worm_unit->flags & UNIT_NOT_DRAWN));
    int ticks = 0, most_specks = 0;
    while (ticks < 4000 && world->sides[0].lists[OBJECT_UNIT].count > 0) {
        world_tick(world);
        ticks++;
        if (world->particles.count > most_specks) most_specks = world->particles.count;
    }
    EXPECT(world->sides[0].lists[OBJECT_UNIT].count == 0 && ticks < 4000);    /* the vehicle on sand was eaten */
    EXPECT(most_specks > 0);    /* the hunting worm threw up sand (0x4459b0) */
    run(world, 200);
    EXPECT(world->particles.count < PARTICLE_COUNT);
    EXPECT(worm_unit->cargo == 1 && world->sides[0].units_lost == 1);
    (void)tank;
    /* a thumper on sand attracts the worm ahead of a vehicle */
    uint16_t thumper = unit_spawn(world, 0, THUMPER, 28, 4, 28, 4, 0, 0);
    uint16_t far_tank = unit_spawn(world, 0, TANK, 4, 28, 4, 28, 0, 0);
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_SPECIAL_ACTION;
    order.count = 1;
    order.list[0] = (int16_t)thumper;
    order_execute(world, &order);
    EXPECT(side_object(&world->sides[0], thumper)->as.unit.state == UNIT_STATE_THUMPER);
    run(world, 200);
    EXPECT(worm_unit->destination_x == 28 && worm_unit->destination_y == 4);
    (void)far_tank;
    free(world);
    free(data);
}

static void test_devastator_deviator_repair(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    uint16_t devastator = unit_spawn(world, 0, DEVASTATOR, 10, 10, 10, 10, 0, 0);
    uint16_t victim = unit_spawn(world, 1, TANK, 11, 10, 11, 10, 0, 0);
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_SPECIAL_ACTION;
    order.count = 1;
    order.list[0] = (int16_t)devastator;
    order_execute(world, &order);
    EXPECT(side_object(side, devastator)->as.unit.state == UNIT_STATE_SELF_DESTRUCT);
    run(world, 30);
    EXPECT(side->lists[OBJECT_UNIT].count == 0 && world->sides[1].units_lost == 1);
    (void)victim;
    /* the Deviator turns an enemy tank for 240 ticks */
    uint16_t deviator = unit_spawn(world, 0, DEVIATOR, 5, 5, 5, 5, 0, 0);
    uint16_t enemy = unit_spawn(world, 1, TANK, 7, 5, 7, 5, 0, 0);
    data->templates.units[TANK].primary_weapon = 0xff;      /* keep the target quiet */
    unit_order_attack(world, side, side_object(side, deviator), 1, enemy, OBJECT_UNIT);
    int ticks = 0;
    while (ticks < 400 && side->lists[OBJECT_UNIT].count < 2) {
        world_tick(world);
        ticks++;
    }
    /* the old record stays, invisible and used up, for its dying delay (0x456478) */
    const Unit *old_record = &side_object(&world->sides[1], enemy)->as.unit;
    EXPECT(side->lists[OBJECT_UNIT].count == 2 && old_record->state == UNIT_STATE_DYING
           && (old_record->flags & (UNIT_NOT_DRAWN | UNIT_CONSUMED)) == (UNIT_NOT_DRAWN | UNIT_CONSUMED));
    Unit *turned = NULL;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        if (side_object(side, i)->as.unit.template_index == TANK) turned = &side_object(side, i)->as.unit;
    }
    EXPECT(turned != NULL && (turned->flags & UNIT_DEVIATED) && turned->original_side == 1);
    side_object(side, deviator)->as.unit.target_index = NO_OBJECT;
    unit_order_move(world, side, side_object(side, deviator), 2, 2);
    run(world, 240 * 8 + 40);
    EXPECT(turned->flags & UNIT_DEVIATED);    /* a side with nothing left does not take it back (0x487d80) */
    /* the used-up old record died without freeing the cell its copy holds (0x4820f2) */
    EXPECT(map_cell(&world->map, turned->tile_x, turned->tile_y)->flags & CELL_VEHICLE_OR_BUILDING);
    uint16_t home_guard = unit_spawn(world, 1, TANK, 28, 28, 28, 28, 0, 0);
    run(world, 240 * 8 + 400);    /* the side status (0x43cd00) is refreshed one side at a time */
    EXPECT(world->sides[1].lists[OBJECT_UNIT].count == 2);      /* it went home */
    (void)home_guard;
    /* the repair pad: a damaged tank drives on, pays and is repaired */
    building_spawn(world, 1, PAD, 20, 20, true, false, true);
    uint16_t damaged = unit_spawn(world, 1, TANK, 24, 24, 24, 24, 0, 0);
    Unit *tank = &side_object(&world->sides[1], damaged)->as.unit;
    tank->hit_points = 100;
    memset(&order, 0, sizeof order);
    order.type = ORDER_REPAIR_UNIT;
    order.side = 1;
    order.count = 1;
    order.list[0] = (int16_t)damaged;
    order.target_index = NO_OBJECT;
    order_execute(world, &order);
    EXPECT(tank->state == UNIT_STATE_GO_TO_REPAIR);
    int32_t before = credits_total(&world->sides[1]);
    ticks = 0;
    while (ticks < 1500 && tank->hit_points < 300) {
        world_tick(world);
        ticks++;
    }
    EXPECT(tank->hit_points == 300 && credits_total(&world->sides[1]) < before && ticks < 1500);
    run(world, 100);
    EXPECT(tank->state != UNIT_STATE_REPAIRING);
    free(world);
    free(data);
}

/* RemoveUnitTileData 0x435dd0: an airborne unit clears bit 3 like a
   vehicle and leaves bit 23; soldiers left on the cell give it their
   side back (bits 25..27); an infantry unit clears its slot bits in both
   cells while bit 28 holds, and keeps bit 28. */
static void test_remove_unit_tile_data(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    Side *side = &world->sides[0];
    uint16_t flyer = unit_spawn(world, 0, TANK, 3, 3, 3, 3, 0, 0);
    GameObject *flyer_object = side_object(side, flyer);
    flyer_object->as.unit.flags |= UNIT_AIR;
    MapCell *cell = map_cell(&world->map, 3, 3);
    cell->flags |= 0x800000u | 0x40u | (5u << CELL_INFANTRY_SIDE_SHIFT);    /* bit 23, a soldier of side 5 */
    unit_remove_tile_data(world, flyer_object);
    EXPECT(!(cell->flags & CELL_VEHICLE_OR_BUILDING) && (cell->flags & 0x800000u) && (cell->flags & 7u) == 5);
    uint16_t soldier = unit_spawn(world, 0, ENGINEER, 8, 8, 8, 8, 0, 0);
    GameObject *soldier_object = side_object(side, soldier);
    Unit *unit = &soldier_object->as.unit;
    unit->next_tile_x = 9;
    unit->next_tile_y = 8;
    unit->slot_next = 2;
    unit->flags |= UNIT_BLOCK_TO_MARKED;
    map_cell(&world->map, 9, 8)->flags |= 0x20u << 2;
    unit_remove_tile_data(world, soldier_object);
    EXPECT(!(map_cell(&world->map, 8, 8)->flags & 0x3e0u) && !(map_cell(&world->map, 9, 8)->flags & 0x3e0u));
    EXPECT(unit->flags & UNIT_BLOCK_TO_MARKED);
    free(world);
    free(data);
}

/* Orders 21 (0x43f6c8) for unarmed infantry: the engineer walks into a
   building it may capture and the building changes sides (0x4565f0); the
   saboteur walks in and destroys it (0x482423). Both are used up. */
static void test_engineer_and_saboteur(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    Side *enemy = &world->sides[1];
    uint16_t refinery = building_spawn(world, 1, REFINERY, 10, 10, true, false, true);
    side_object(enemy, refinery)->as.building.flags |= BUILDING_CAPTURABLE;
    uint16_t engineer = unit_spawn(world, 0, ENGINEER, 6, 11, 6, 11, 0, 0);
    EXPECT(unit_order_attack(world, side, side_object(side, engineer), 1, refinery, OBJECT_BUILDING));
    run(world, 300);
    EXPECT(enemy->lists[OBJECT_BUILDING].count == 0 && side->lists[OBJECT_BUILDING].count == 1);
    EXPECT(side->lists[OBJECT_UNIT].count == 0 && side->buildings_created == 2 && enemy->buildings_lost == 1);
    uint16_t pad = building_spawn(world, 1, PAD, 20, 20, true, false, true);
    uint16_t saboteur = unit_spawn(world, 0, SABOTEUR, 17, 21, 17, 21, 0, 0);
    EXPECT(unit_order_attack(world, side, side_object(side, saboteur), 1, pad, OBJECT_BUILDING));
    run(world, 300);
    EXPECT(enemy->lists[OBJECT_BUILDING].count == 0 && side->lists[OBJECT_UNIT].count == 0);
    EXPECT(enemy->buildings_lost == 2);
    free(world);
    free(data);
}

/* Palace items charge on their own (0x42e550) and, once charged, wait in
   the queue for order 48 instead of leaving the palace (0x42ee36). */
static void test_palace_item_charges_and_waits(void)
{
    GameData *data = make_data();
    data->templates.units[MISSILE].build_step = 0x5a00 / 4;
    data->templates.units[MISSILE].factory_type = PALACE;           /* the palace's type id */
    data->templates.units[MISSILE].factory_house_mask = 0xff;
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    building_spawn(world, 0, PALACE, 2, 2, true, false, true);
    side->buildable_unit[data->templates.units[MISSILE].type_id] = MISSILE;
    run(world, 1);
    EXPECT(side->unit_queue[0].type == MISSILE);         /* picked without a click */
    run(world, 40);
    EXPECT(side->unit_queue[0].type == MISSILE && side->unit_queue[0].progress >= PROGRESS_COMPLETE);
    EXPECT(side->lists[OBJECT_UNIT].count == 0);         /* it stays ready, nothing left the palace */
    free(world);
    free(data);
}

static void test_death_hand(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    building_spawn(world, 0, PALACE, 2, 2, true, false, true);
    uint16_t target = unit_spawn(world, 1, TANK, 20, 20, 20, 20, 0, 0);
    side->unit_queue[0].type = MISSILE;
    side->unit_queue[0].progress = PROGRESS_COMPLETE;
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_SPECIAL_WEAPON;
    order.count = 1;
    order.list[0] = KIND_DEATH_HAND;
    order.tile_x = 20;
    order.tile_y = 20;
    order_execute(world, &order);
    EXPECT(side->unit_queue[0].type == -1 && side->lists[OBJECT_UNIT].count == 1);
    (void)target;
    const Unit *missile = &side_object(side, side_first(side, OBJECT_UNIT))->as.unit;
    EXPECT((missile->flags & UNIT_NOT_DRAWN) && missile->cargo == 20);    /* hidden at launch (0x486be4) */
    int ticks = 0;
    while (ticks < 2000 && side->lists[OBJECT_BULLET].count == 0) {
        world_tick(world);
        ticks++;
    }
    /* the burst over the target tile's top-left corner: 40 bombs at once (0x47d1c1) */
    EXPECT(side->lists[OBJECT_BULLET].count == 40 && ticks < 2000);
    run(world, 100);
    EXPECT(side->lists[OBJECT_BULLET].count == 0);  /* every bomb has landed */
    EXPECT(side->lists[OBJECT_UNIT].count == 0);    /* the missile is gone */
    free(world);
    free(data);
}

static bool launch_announced(World *world)
{
    bool announced = false;
    for (GameMessage m = world_next_message(world); m != MESSAGE_NONE; m = world_next_message(world)) {
        announced = announced || m == MESSAGE_DEATH_LAUNCHED;
    }
    return announced;
}

static void send_death_hand(World *world, Side *side, int x, int y)
{
    side->unit_queue[0].type = MISSILE;
    side->unit_queue[0].progress = PROGRESS_COMPLETE;
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_SPECIAL_WEAPON;
    order.side = (uint8_t)side->index;
    order.count = 1;
    order.list[0] = KIND_DEATH_HAND;
    order.tile_x = (uint16_t)x;    /* +0x1a / +0x1c, as ProcessOrder reads them (0x440529) */
    order.tile_y = (uint16_t)y;
    order.building_x = 1;          /* +0x14 / +0x18 are not the target */
    order.building_y = 1;
    order_execute(world, &order);
}

/* Death Hand target and palace (0x440506 .. 0x440584, 0x486ae0): each axis
   is target - rand % (2a) + a, x drawn first; the missile leaves only from
   the kind-17 primary palace, and without it nothing is launched or
   announced, though the item is spent and the rand values are drawn. */
static void test_death_hand_target_and_palace(void)
{
    GameData *data = make_data();
    data->vars.death_hand_accuracy = 3;
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    uint16_t palace = building_spawn(world, 0, PALACE, 2, 2, true, false, true);
    EXPECT(palace != NO_OBJECT);
    launch_announced(world);
    Rng model = world->rng;
    int expected_x = 20 - rng_next(&model) % 6 + 3;
    int expected_y = 20 - rng_next(&model) % 6 + 3;
    send_death_hand(world, side, 20, 20);
    EXPECT(side->lists[OBJECT_UNIT].count == 1 && launch_announced(world));
    const Unit *missile = &side_object(side, side_first(side, OBJECT_UNIT))->as.unit;
    EXPECT(missile->destination_x == expected_x && missile->destination_y == expected_y);
    EXPECT(side_object(side, palace)->as.building.flags & BUILDING_ONE_SHOT_ACTIVITY);
    free(world);
    /* only a kind-18 palace: no missile, no announcement */
    data->templates.buildings[PALACE].kind = BUILDING_KIND_PALACE_B;
    world = make_world(data, 32);
    side = &world->sides[0];
    EXPECT(building_spawn(world, 0, PALACE, 2, 2, true, false, true) != NO_OBJECT);
    launch_announced(world);
    model = world->rng;
    rng_next(&model);
    rng_next(&model);
    send_death_hand(world, side, 20, 20);
    EXPECT(side->unit_queue[0].type == -1 && side->lists[OBJECT_UNIT].count == 0 && !launch_announced(world));
    EXPECT(world->rng.seed == model.seed);
    free(world);
    free(data);
}

/* Sends order 48 for the Fremen with a ready Fremen item in queue slot 0. */
static void call_fremen(World *world, Side *side)
{
    side->unit_queue[0].type = FREMEN;
    side->unit_queue[0].progress = PROGRESS_COMPLETE;
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_SPECIAL_WEAPON;
    order.side = (uint8_t)side->index;
    order.count = 1;
    order.list[0] = KIND_FREMEN;
    order_execute(world, &order);
}

/* The Fremen call (order 48 kind 12, 0x44065e .. 0x4406e4): the palace is
   found once and NumberOfFremen Fremen are added on its one exit tile,
   each in its own infantry sub-slot, all walking to the waypoint. */
static void test_fremen_call(int number_of_fremen)
{
    GameData *data = make_data();
    data->vars.number_of_fremen = (uint8_t)number_of_fremen;
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    uint16_t palace = building_spawn(world, 0, PALACE, 2, 2, true, false, true);
    EXPECT(palace != NO_OBJECT);
    const Building *building = &side_object(side, palace)->as.building;
    int exit_x = building_tile_x(building) + 1, exit_y = building_tile_y(world, building) + 3;
    int waypoint_x = building_tile_x(building), waypoint_y = building_tile_y(world, building) + 4;
    call_fremen(world, side);
    EXPECT(side->unit_queue[0].type == -1);
    EXPECT(side->lists[OBJECT_UNIT].count == number_of_fremen);
    unsigned slots_seen = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        EXPECT(unit->template_index == FREMEN && unit->tile_x == exit_x && unit->tile_y == exit_y);
        EXPECT(unit->destination_x == waypoint_x && unit->destination_y == waypoint_y);
        EXPECT(unit->state == UNIT_STATE_MOVE_TO_TILE && (unit->flags & UNIT_CAN_CLOAK));
        EXPECT(!(slots_seen & (1u << unit->slot_current)));    /* a distinct sub-slot each */
        slots_seen |= 1u << unit->slot_current;
    }
    free(world);
    free(data);
}

/* Order 48's slot handling (0x4404c2 .. 0x4404f6): every queue slot of the
   kind is emptied, ready or not, and the call goes ahead regardless; with
   the exit tile taken (0x42ab00 with its spawn flag) no Fremen come and
   the charge is lost. */
static void test_fremen_call_slots_and_blocked_exit(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    uint16_t palace = building_spawn(world, 0, PALACE, 2, 2, true, false, true);
    const Building *building = &side_object(side, palace)->as.building;
    int exit_x = building_tile_x(building) + 1, exit_y = building_tile_y(world, building) + 3;
    side->unit_queue[3].type = FREMEN;    /* a second, unfinished slot of the kind */
    side->unit_queue[3].progress = 10;
    side->unit_queue[3].launched = 1;
    call_fremen(world, side);
    EXPECT(side->unit_queue[0].type == -1 && side->unit_queue[3].type == -1 && side->unit_queue[3].launched == 0);
    EXPECT(side->lists[OBJECT_UNIT].count == 2);
    /* the two Fremen now stand on the exit tile, so the next call finds no exit */
    EXPECT(map_cell(&world->map, exit_x, exit_y)->flags & 0x3e8u);
    call_fremen(world, side);
    EXPECT(side->unit_queue[0].type == -1 && side->lists[OBJECT_UNIT].count == 2);
    free(world);
    free(data);
}

/* 0x42ab00 keys the factory on the unit's factory type id through the
   special ids: a palace type tries the palace primaries in its own order
   (0x42abb4 .. 0x42ac42), and a type no special id names has no factory,
   even when the side owns a building of that type (0x42ac44). */
static void test_factory_lookup_by_type_id(void)
{
    enum { PALACE_KIND_19 = 3, PALACE_KIND_18 = 4, OTHER = 5 };
    GameData *data = make_data();
    Templates *t = &data->templates;
    t->building_count = 6;
    for (int i = PALACE_KIND_19; i <= OTHER; i++) {
        t->buildings[i] = t->buildings[PALACE];
        t->buildings[i].type_id = (uint8_t)i;
    }
    t->buildings[PALACE_KIND_19].kind = BUILDING_KIND_PALACE_C;
    t->buildings[PALACE_KIND_18].kind = BUILDING_KIND_PALACE_B;
    t->buildings[OTHER].kind = BUILDING_KIND_BARRACKS;
    t->special_ids[10] = PALACE_KIND_19;    /* 0x6cec22: kinds 19, 17, 18 */
    t->special_ids[12] = PALACE_KIND_18;    /* 0x6cec24: kinds 18, 17, 19 */
    World *world = make_world(data, 40);
    Side *side = &world->sides[0];
    uint16_t palace_17 = building_spawn(world, 0, PALACE, 2, 2, true, false, true);
    uint16_t palace_18 = building_spawn(world, 0, PALACE_KIND_18, 10, 2, true, false, true);
    uint16_t barracks = building_spawn(world, 0, OTHER, 18, 2, true, false, true);
    EXPECT(palace_17 != NO_OBJECT && palace_18 != NO_OBJECT && barracks != NO_OBJECT);
    t->units[FREMEN].factory_type = PALACE_KIND_19;    /* no kind-19 palace: the kind-17 one serves before 18 */
    EXPECT(production_find_factory(world, side, FREMEN, false, NULL) == palace_17);
    t->units[FREMEN].factory_type = PALACE_KIND_18;
    EXPECT(production_find_factory(world, side, FREMEN, false, NULL) == palace_18);
    t->units[FREMEN].factory_type = OTHER;              /* like FR NON STEALTH's Fremen barracks */
    EXPECT(production_find_factory(world, side, FREMEN, false, NULL) == NO_OBJECT);
    free(world);
    free(data);
}

/* Crate pick-up (0x486e70): only the unit crate answers true, the
   explosive crate blasts its tile with the crate bullet (0x6cec2f), the
   cash crate pays, and every crate is used up. */
static void test_crates(void)
{
    GameData *data = make_data();
    data->templates.special_ids[23] = GUN;    /* the crate bullet */
    data->vars.crate_cash = 700;
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    uint16_t picker = unit_spawn(world, 0, TANK, 5, 5, 5, 5, 0, 0);
    uint16_t bystander = unit_spawn(world, 1, TANK, 6, 6, 6, 6, 0, 0);
    Unit *victim = &side_object(&world->sides[1], bystander)->as.unit;
    int32_t cash = side->cash_drip;
    specials_add(world, 6, 5, 100, CRATE_CASH, 0, 0);
    EXPECT(!specials_enter_cell(world, 0, picker, 6, 5) && side->cash_drip == cash + 700);
    EXPECT(!(map_cell(&world->map, 6, 5)->flags & CELL_SPECIAL));
    specials_add(world, 6, 6, 100, CRATE_EXPLODE, 0, 0);
    EXPECT(!specials_enter_cell(world, 0, picker, 6, 6));
    EXPECT(victim->hit_points == 300 - 60 && victim->attacker_side == 0 && victim->attacker_index == NO_OBJECT);
    int units = side->lists[OBJECT_UNIT].count;
    data->templates.unit_type_name_count = 11;
    specials_add(world, 4, 4, 100, CRATE_UNIT, 0, 0);
    EXPECT(specials_enter_cell(world, 0, picker, 4, 4));
    int arrived = side->lists[OBJECT_UNIT].count - units;
    EXPECT(arrived == 1 || arrived == 5);
    /* the hide crate (0x487016) sets every shroud byte to 1, then the
       side's units see again (0x487730) */
    specials_add(world, 20, 20, 100, CRATE_HIDE, 0, 0);
    EXPECT(!specials_enter_cell(world, 0, picker, 20, 20));
    EXPECT(map_cell(&world->map, 31, 31)->shroud == 1 && map_cell(&world->map, 5, 5)->shroud == 0);
    /* the draw is rand % the unit group count (0x4870f8), not % the
       template count: with one group only its unit comes */
    data->templates.unit_type_name_count = 1;
    units = side->lists[OBJECT_UNIT].count;
    specials_add(world, 8, 8, 100, CRATE_UNIT, 0, 0);
    EXPECT(specials_enter_cell(world, 0, picker, 8, 8));
    EXPECT(side->lists[OBJECT_UNIT].count == units + 1);
    EXPECT(side_object(side, side_first(side, OBJECT_UNIT))->as.unit.template_index == TANK);
    /* nothing there: false, and so for a worm */
    EXPECT(!specials_enter_cell(world, 0, picker, 4, 4));
    free(world);
    free(data);
}

/* Sandworm choice (state 28, 0x4831e2) and sleep (state 29, 0x48334d). */
static void test_sandworm_rules(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 32);
    uint16_t worm = unit_spawn(world, 7, WORM, 2, 2, 2, 2, 0, 0);
    GameObject *worm_object = side_object(&world->sides[7], worm);
    Unit *worm_unit = &worm_object->as.unit;
    uint16_t tank = unit_spawn(world, 0, TANK, 20, 20, 20, 20, 0, 0);
    /* a fed worm that sees a vehicle sleeps; the meal count stays */
    worm_unit->state = UNIT_STATE_WORM_TARGET;
    worm_unit->countdown = 0;
    worm_unit->cargo = data->vars.sandworm_appetite;
    world_tick(world);
    EXPECT(worm_unit->state == UNIT_STATE_WORM_SLEEP && worm_unit->countdown == data->vars.sandworm_fed_sleep);
    /* the countdown drops every 101 ticks and the worm wakes on the tick
       after it reaches 0, still hidden and still fed */
    for (int i = 0; i < 2 * 101 && worm_unit->state == UNIT_STATE_WORM_SLEEP; i++) world_tick(world);
    EXPECT(worm_unit->countdown == 0 && worm_unit->state == UNIT_STATE_WORM_SLEEP);
    world_tick(world);
    EXPECT(worm_unit->state == UNIT_STATE_WORM_HUNT && (worm_unit->flags & UNIT_HIDDEN)
           && worm_unit->cargo == data->vars.sandworm_appetite);
    /* a thumper wins, but a vehicle within 4 tiles of it on both axes is taken instead */
    uint16_t thumper = unit_spawn(world, 0, THUMPER, 16, 16, 16, 16, 0, 0);
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_SPECIAL_ACTION;
    order.count = 1;
    order.list[0] = (int16_t)thumper;
    order_execute(world, &order);
    world_tick(world);
    worm_unit->state = UNIT_STATE_WORM_TARGET;
    worm_unit->countdown = 0;
    world_tick(world);
    EXPECT(worm_unit->state == UNIT_STATE_WORM_HUNT && worm_unit->destination_x == 20 && worm_unit->destination_y == 20);
    Unit *tank_unit = &side_object(&world->sides[0], tank)->as.unit;
    unit_order_move(world, &world->sides[0], side_object(&world->sides[0], tank), 26, 20);
    for (int i = 0; i < 300 && tank_unit->tile_x != 26; i++) world_tick(world);
    worm_unit->state = UNIT_STATE_WORM_TARGET;
    worm_unit->countdown = 0;
    world_tick(world);
    EXPECT(worm_unit->destination_x == 16 && worm_unit->destination_y == 16);
    free(world);
    free(data);
}

/* The prologue keeps a forced attack on an own unit (0x480063), and an
   MCV (state 30, 0x4833d9) hands its share of hit points to the yard,
   is used up and, dying, leaves the yard's centre cell alone (0x4820f2). */
static void test_forced_attack_and_mcv(void)
{
    GameData *data = make_data();
    data->templates.units[HARVESTER].special_kind = KIND_MCV;
    data->templates.buildings[PALACE].kind = BUILDING_KIND_CONSTRUCTION_YARD;
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    uint16_t tank = unit_spawn(world, 0, TANK, 4, 4, 4, 4, 0, 0);
    uint16_t friend_tank = unit_spawn(world, 0, TANK, 8, 4, 8, 4, 0, 0);
    Unit *attacker = &side_object(side, tank)->as.unit;
    attacker->target_side = 0;
    attacker->target_index = friend_tank;
    world_tick(world);
    EXPECT(attacker->target_index == friend_tank);
    uint16_t mcv = unit_spawn(world, 0, HARVESTER, 16, 16, 16, 16, 0, 0);
    GameObject *mcv_object = side_object(side, mcv);
    mcv_object->as.unit.hit_points = 150;    /* half of 300 */
    EXPECT(unit_set_state(world, mcv_object, UNIT_STATE_MCV_DEPLOY));
    for (int i = 0; i < 60 && side->lists[OBJECT_BUILDING].count == 0; i++) world_tick(world);
    EXPECT(side->lists[OBJECT_BUILDING].count == 1);
    const Building *yard = &side_object(side, side_first(side, OBJECT_BUILDING))->as.building;
    EXPECT(yard->hit_points == 500 && !(yard->flags & (BUILDING_HAS_SKIRT | BUILDING_NO_CONCRETE)));
    EXPECT(mcv_object->as.unit.flags & UNIT_CONSUMED);
    run(world, 40);
    EXPECT(mcv_object->kind == OBJECT_FREE && (map_cell(&world->map, 16, 16)->flags & CELL_BUILDING));
    free(world);
    free(data);
}

/* ModelAddUnit's carryall branch (0x43d5ed): a new carryall enters from
   the map edge nearest to its destination argument and flies to its tile;
   a leaving delivery carrier steers to its zero-extended exit (0x47d3cf),
   so an exit of -4 (252) takes it east across the map until it passes
   width + 4; an assigned request expires too (0x45618b). */
static void test_carryall_edges_and_requests(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    uint16_t carryall = unit_spawn(world, 0, CARRYALL, 16, 16, 16, 16, 0, 0);
    Unit *unit = &side_object(side, carryall)->as.unit;
    EXPECT(unit->state == UNIT_STATE_TRAVEL && unit->y == -4 * (1 << 21) && unit->x == 16 * (1 << 21));
    EXPECT(unit->facing == 16 && unit->destination_x == 16 && unit->destination_y == 16);
    EXPECT(side->carryalls_in_requests == 1);
    /* a leaving delivery carrier near the west edge flies east */
    unit->x = 3 * (1 << 21);
    unit->y = 10 * (1 << 21);
    unit->facing = unit->turret_facing = 8;
    unit->tile_x = unit->next_tile_x = 3;
    unit->tile_y = unit->next_tile_y = 10;
    unit->flags |= UNIT_DELIVERY_FLIGHT | UNIT_LEAVING;
    unit->destination_x = (uint8_t)-4;
    unit->destination_y = 10;
    int32_t start_x = unit->x;
    for (int i = 0; i < 40; i++) world_tick(world);
    EXPECT(unit->x > start_x);
    for (int i = 0; i < 2000 && unit->state != UNIT_STATE_DYING; i++) world_tick(world);
    EXPECT(unit->state == UNIT_STATE_DYING && unit->next_tile_x >= 32 + 4);
    /* an assigned request expires after 80 passes and the unit resumes */
    uint16_t second = unit_spawn(world, 0, CARRYALL, 16, 16, 16, 16, 0, 0);
    uint16_t tank = unit_spawn(world, 0, TANK, 4, 4, 4, 4, 0, 0);
    GameObject *tank_object = side_object(side, tank);
    tank_object->as.unit.destination_x = 28;
    tank_object->as.unit.destination_y = 28;
    EXPECT(transport_request(world, side, tank_object, UNIT_STATE_TRAVEL, TRANSPORT_KIND_UNIT));
    unit_set_state(world, tank_object, UNIT_STATE_WAIT_CARRYALL);    /* as UpdateUnit does (0x482a49) */
    CarryallRequest *request = NULL;
    for (int i = 0; i < side->request_count; i++) {
        if (side->requests[i].unit == tank && side->requests[i].status == REQUEST_PENDING) request = &side->requests[i];
    }
    EXPECT(request != NULL);
    request->status = REQUEST_ASSIGNED;
    request->carrier = second;
    request->age = 79;
    transport_manage_requests(world, side);
    EXPECT(request->status == REQUEST_CANCELLED && tank_object->as.unit.state == UNIT_STATE_TRAVEL);
    free(world);
    free(data);
}

int main(void)
{
    test_carryall_lift();
    test_palace_item_charges_and_waits();
    test_sandworm_and_thumper();
    test_devastator_deviator_repair();
    test_death_hand();
    test_engineer_and_saboteur();
    test_remove_unit_tile_data();
    test_fremen_call(2);
    test_fremen_call(5);
    test_fremen_call(0);
    test_fremen_call_slots_and_blocked_exit();
    test_factory_lookup_by_type_id();
    test_death_hand_target_and_palace();
    test_crates();
    test_sandworm_rules();
    test_forced_attack_and_mcv();
    test_carryall_edges_and_requests();
    return 0;
}
