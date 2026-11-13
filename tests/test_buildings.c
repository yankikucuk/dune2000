/* Buildings, production and deliveries (spec 6.5 .. 6.7, 7.3). */
#include "core/building.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TRIKE = 0, HARVESTER = 1, CARRYALL = 2, FRIGATE = 3, INFANTRY = 4 };
enum { YARD = 0, WINDTRAP = 1, REFINERY = 2, LIGHT_FACTORY = 3, STARPORT = 4, SILO = 5 };
enum { TYPE_YARD = 0, TYPE_WINDTRAP = 3, TYPE_REFINERY = 7, TYPE_LIGHT_FACTORY = 13, TYPE_STARPORT = 16, TYPE_SILO = 14 };

static void define_building(Templates *t, int i, int kind, int type, int cost, int step, int power, uint32_t footprint,
                            int height, int prerequisite)
{
    BuildingTemplate *b = &t->buildings[i];
    memset(b, 0, sizeof *b);
    b->hit_points = 1000;
    b->house_mask = 0xff;
    b->kind = (uint8_t)kind;
    b->type_id = (uint8_t)type;
    for (int level = 0; level < 4; level++) {
        b->cost[level] = cost;
        b->build_step[level] = step;
    }
    b->power = power;
    b->footprint = footprint;
    b->solid_mask = footprint;
    b->height_px = (uint8_t)height;
    b->width_px = 64;
    b->prerequisite1 = prerequisite;
    b->prerequisite1_houses = 0xff;
    b->prerequisite2 = -1;
    b->exit_x = 1;
    b->exit_y = 2;
    b->exit2_x = 1;
    b->exit2_y = 3;
    b->death_explosion = 0xff;
    b->sight_range = 3;
    b->initial_flags = BUILDING_REAL;
}

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 5;
    for (int i = 0; i < 5; i++) {
        UnitTemplate *u = &t->units[i];
        u->house_mask = 0xff;
        u->type_id = (uint8_t)i;
        u->hit_points = 100;
        u->speed = 4 << 16;
        u->primary_weapon = 0xff;
        u->cost = 300;
        u->build_step = 2304;      /* ten ticks at factor 100 */
        u->factory_type = TYPE_LIGHT_FACTORY;
        u->factory_house_mask = 0xff;
        u->second_dependency = -1;
        u->turret_element = -1;
        u->sight_range = 1;
        for (int f = 0; f < 32; f++) u->facing_frame[f] = (uint8_t)f;
    }
    t->units[HARVESTER].special_kind = KIND_HARVESTER;
    t->units[CARRYALL].special_kind = KIND_CARRYALL;
    t->units[CARRYALL].speed = 8 << 16;
    t->units[FRIGATE].special_kind = KIND_FRIGATE;
    t->units[FRIGATE].speed = 8 << 16;
    t->units[INFANTRY].infantry = 1;
    t->units[INFANTRY].cost = 50;
    t->units[TRIKE].starport = 1;
    t->building_count = 6;
    define_building(t, YARD, BUILDING_KIND_CONSTRUCTION_YARD, TYPE_YARD, 2000, 100, 30, 0x0333, 96, -1);
    t->buildings[YARD].tech_level[0] = 9;      /* a yard lets the side build (0x454e44) */
    define_building(t, WINDTRAP, 1 + 100, TYPE_WINDTRAP, 300, 2304, -100, 0x0033, 64, TYPE_YARD);
    define_building(t, REFINERY, BUILDING_KIND_REFINERY, TYPE_REFINERY, 1500, 1152, 30, 0x0333, 96, TYPE_WINDTRAP);
    define_building(t, LIGHT_FACTORY, BUILDING_KIND_LIGHT_FACTORY, TYPE_LIGHT_FACTORY, 500, 2304, 20, 0x0033, 64, TYPE_REFINERY);
    define_building(t, STARPORT, BUILDING_KIND_STARPORT, TYPE_STARPORT, 1000, 2304, 50, 0x0333, 96, TYPE_REFINERY);
    define_building(t, SILO, BUILDING_KIND_SILO, TYPE_SILO, 100, 2304, 5, 0x0033, 64, TYPE_REFINERY);
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    t->special_ids[16] = HARVESTER;
    t->special_ids[17] = CARRYALL;
    t->special_ids[14] = FRIGATE;
    t->special_ids[3] = TYPE_LIGHT_FACTORY;    /* 0x6cec1b: 0x42ab00 sends this type id to the light factory */
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    data->vars.harvest_load_spice_delay = 2;
    data->vars.harvest_unload_delay = 1;
    data->vars.harvest_blob_value = 100;
    data->vars.starport_frigate_delay = 40;
    data->vars.starport_update_delay = 8;
    data->vars.starport_stock_increase_delay = 8;
    data->vars.starport_stock_increase_prob = 100;
    data->vars.starport_cost_variation_percent = 20;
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

static World *make_world(GameData *data, int size, int32_t cash)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 3);
    world->map.width = size;
    world->map.height = size;
    for (int i = 0; i < size * size; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    for (int s = 0; s < SIDE_COUNT; s++) world->sides[s].starting_cash = cash;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    world->sides[0].tech_level = 9;
    return world;
}

static void run(World *world, int ticks)
{
    for (int i = 0; i < ticks; i++) world_tick(world);
}

static void test_placement_and_cells(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    uint16_t yard = building_spawn(world, 0, YARD, 4, 4, true, false, true);
    EXPECT(yard != NO_OBJECT);
    const Building *building = &side_object(side, yard)->as.building;
    EXPECT(building->hit_points == 1000 && !(building->flags & BUILDING_PARTIAL_CONCRETE));   /* pre-placed: concrete laid */
    EXPECT(map_cell(&world->map, 4, 4)->flags & CELL_CONCRETE);
    EXPECT((map_cell(&world->map, 5, 5)->flags & (CELL_BUILDING | CELL_BUILD_ON)) == CELL_BUILDING);
    EXPECT(side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)] == yard);
    EXPECT(side->buildings_of_type[TYPE_YARD] == 1 && side->buildable_building[TYPE_WINDTRAP] == WINDTRAP);
    EXPECT(side->buildable_building[TYPE_REFINERY] < 0);    /* needs a windtrap */
    EXPECT(!building_footprint_free(world, WINDTRAP, 4, 4) && building_footprint_free(world, WINDTRAP, 10, 10));
    EXPECT(building_tile_y(world, building) == 4 && building_tile_x(building) == 4);
    int owner;
    EXPECT(building_on_cell(world, 5, 4, &owner) == side_object(side, yard) && owner == 0);
    /* a placed (not pre-placed) windtrap on bare sand keeps half its hit points */
    uint16_t trap = building_spawn(world, 0, WINDTRAP, 10, 10, false, false, false);
    const Building *windtrap = &side_object(side, trap)->as.building;
    EXPECT(windtrap->hit_points == 500 && (windtrap->flags & BUILDING_PARTIAL_CONCRETE));
    EXPECT(side->buildable_building[TYPE_REFINERY] == REFINERY);
    EXPECT(shroud_is_revealed(map_cell(&world->map, 4, 4)));
    free(world);
    free(data);
}

static void test_production_and_power(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    run(world, 2);
    EXPECT(side->power_ratio == 0 && side->power_supply == 0);          /* no windtrap: no power */
    EXPECT(production_building_factor(world, side) == 100 / 8);        /* below 10 % power */
    EXPECT(production_pick_building(world, side, WINDTRAP));
    EXPECT(!production_pick_building(world, side, WINDTRAP));     /* record busy */
    int ticks = 0;
    while (side->building_build.progress < PROGRESS_COMPLETE && ticks < 5000) {
        world_tick(world);
        ticks++;
    }
    EXPECT(side->building_build.progress == PROGRESS_COMPLETE && side->building_build.paid == 300);
    EXPECT(credits_total(side) == 4700);
    EXPECT(!production_place_building(world, side, WINDTRAP, 2, 2));    /* footprint occupied */
    EXPECT(production_place_building(world, side, WINDTRAP, 8, 2));
    run(world, 2);
    EXPECT(side->building_build.type == -1 && side->buildings_of_type[TYPE_WINDTRAP] == 1);
    EXPECT(side->power_ratio == (100 / 2 + 200) * 100 / (30 + 200));           /* half hp producer, yard demand */
    GameMessage saw_ready = MESSAGE_NONE;
    GameMessage m;
    while ((m = world_next_message(world)) != MESSAGE_NONE) {
        if (m == MESSAGE_BUILD_READY) saw_ready = m;
    }
    EXPECT(saw_ready == MESSAGE_BUILD_READY);
    /* cancel refunds the progress */
    EXPECT(production_pick_building(world, side, WINDTRAP));
    run(world, 3);
    int32_t before = credits_total(side);
    int32_t paid = side->building_build.paid;
    production_cancel_building(world, side, YARD);       /* another template: ignored (0x43db52) */
    EXPECT(!side->building_build.on_hold);
    production_cancel_building(world, side, WINDTRAP);
    EXPECT(side->building_build.on_hold);
    /* a held record resumes from any building icon, but not without money (0x43dac8);
       the record holds templates (0x43da53) */
    int32_t cash = side->cash, spice = side->spice;
    side->cash = 0; side->spice = 0;
    EXPECT(!production_pick_building(world, side, REFINERY) && side->building_build.on_hold);
    side->cash = cash; side->spice = spice;
    EXPECT(production_pick_building(world, side, REFINERY) && !side->building_build.on_hold
           && side->building_build.type == WINDTRAP);
    production_cancel_building(world, side, WINDTRAP);
    EXPECT(side->building_build.on_hold);
    before = credits_total(side);
    paid = side->building_build.paid;
    production_cancel_building(world, side, WINDTRAP);
    EXPECT(side->building_build.type == -1 && credits_total(side) == before + paid);
    free(world);
    free(data);
}

/* Queue a one-parameter production order of side 0 and let it run (it is
   carried out ORDER_LATENCY_SINGLE ticks later). */
static void run_order(World *world, int type, int parameter, int x, int y)
{
    Order order = {.type = (uint8_t)type, .side = 0, .count = 1, .list = {(int16_t)parameter},
                   .building_x = (uint8_t)x, .building_y = (uint8_t)y};
    EXPECT(orders_queue(world, &order));
    run(world, ORDER_LATENCY_SINGLE + 1);
}

/* Orders 36 / 37 / 38 carry a building TEMPLATE index and the building
   record keeps it as is (ModelBuildBuildingPick 0x43da53, DoIconBuild
   0x42e6c6 indexing the templates with it, the place order 0x44018c); a
   type id in the order means another template (rig divergence D2). */
static void test_records_hold_templates(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    building_spawn(world, 0, WINDTRAP, 8, 2, true, false, true);
    run(world, 2);
    run_order(world, ORDER_BUILD_PICK, REFINERY, 0, 0);
    EXPECT(side->building_build.type == REFINERY);
    /* a cancel naming the refinery's type id is not for this record */
    run_order(world, ORDER_BUILD_CANCEL, TYPE_REFINERY, 0, 0);
    EXPECT(!side->building_build.on_hold);
    int ticks = 0;
    while (side->building_build.progress < PROGRESS_COMPLETE && ticks++ < 20000) world_tick(world);
    EXPECT(side->building_build.paid == 1500);    /* the refinery template's price */
    run_order(world, ORDER_PLACE_BUILDING, REFINERY, 12, 2);
    EXPECT(side->building_build.type == -1 && side->buildings_of_type[TYPE_REFINERY] == 1);
    free(world);
    free(data);
}

/* Orders 0x20 / 0x22 / 0x23 name their building in the first list word
   (ProcessOrder 0x44011c, 0x4402ac, 0x4402c5 read slots_26[0]); the word
   +0x1e is not theirs (GenerateSellOrder 0x441b40 leaves it unset). */
static void test_building_orders_read_the_list(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    uint16_t yard = building_spawn(world, 0, YARD, 2, 2, true, false, true);
    run(world, 2);
    run_order(world, ORDER_TOGGLE_REPAIR, yard, 0, 0);    /* run_order leaves +0x1e at 0 */
    EXPECT(side_object(side, yard)->as.building.flags & BUILDING_REPAIR_ON);
    free(world);
    free(data);
}

/* ModelStarportPurchase (0x43ebfc..0x43ec4e) fills a free delivery entry
   without writing its action byte +0x36, which keeps the value of the
   entry's previous use (rig, A7V1 tick 2000). */
static void test_purchase_keeps_the_action_byte(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    const uint8_t units[] = {TRIKE, 0xff};
    EXPECT(delivery_add(world, side, 3, 3, DELIVERY_CARRYALL, 4, units, 0));
    side->deliveries[0].active = 0;
    EXPECT(delivery_add(world, side, 0, 0, DELIVERY_FRIGATE, DELIVERY_ACTION_UNCHANGED, units, 0));
    EXPECT(side->deliveries[0].active && side->deliveries[0].action == 4 && side->deliveries[0].kind == DELIVERY_FRIGATE);
    free(world);
    free(data);
}

/* DestroyBuilding (0x484e7b) throws its debris from the building's top
   left plus half the UNCROPPED width and height of the body frame 0
   (image bytes +0x1a / +0x19), not of the cropped picture (rig, H5V1
   tick 2422). */
static void test_debris_from_the_uncropped_frame(void)
{
    GameData *data = make_data();
    static const uint8_t pixel = 1;
    static ResourceImage frame;
    frame.width = 20;
    frame.height = 10;
    frame.full_width = 40;
    frame.full_height = 30;
    frame.pixels = &pixel;
    data->sprites.images = &frame;
    data->sprites.count = 1;
    BuildingTemplate *b = &data->templates.buildings[WINDTRAP];
    b->death_explosion = 0;
    b->element = 0;
    data->sprite_index.building_frame[0][0] = 0;
    data->templates.explosion_count = 1;
    data->templates.bullet_count = 1;
    data->templates.bullets[0].flags = BULLET_DROPPED;    /* debris starts on its target */
    data->templates.special_ids[49] = 1;    /* one debris bullet type (0x6cec49) */
    data->templates.special_ids[25] = 0;    /* the first debris bullet (0x6cec31) */
    World *world = make_world(data, 24, 5000);
    uint16_t index = building_spawn(world, 0, WINDTRAP, 8, 2, true, false, true);
    const Building *building = &side_object(&world->sides[0], index)->as.building;
    int left = building->x / 65536, top = (uint16_t)(building->y / 65536 - b->height_px);
    building_destroy(world, 0, index, true);
    const Side *side = &world->sides[0];
    int debris = 0, misplaced = 0;
    for (uint16_t i = side_first(side, OBJECT_BULLET); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const Bullet *bullet = &side_object_const(side, i)->as.bullet;
        debris++;
        if (bullet->target_x != left + 20 || bullet->target_y != top + 15) misplaced++;
    }
    EXPECT(debris > 0 && misplaced == 0);
    data->sprites.images = NULL;
    data->sprites.count = 0;
    free(world);
    free(data);
}

/* One frame of GameLoop with no page open: the frame draw (whose power bar
   stores +0x245b4, 0x430ee7) before the tick. */
static void run_frames(World *world, int frames)
{
    for (int i = 0; i < frames; i++) {
        production_power_bar_drawn(&world->sides[world->local_side]);
        world_tick(world);
    }
}

/* 0x455920 / 0x4328c0 / 0x42ebf2: no buildings is 0 %, producers count by
   whole hp percent, the warnings start the moment power drops. */
static void test_power_details(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    run_frames(world, 2);
    /* 0x40d0c5 quirk: the unshown 0xffff counts as 0, so with no power the
       bar never stores and the ratio stays unshown */
    EXPECT(side->power_ratio == 0 && side->shown_power_ratio == POWER_RATIO_UNSHOWN);
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    uint16_t windtrap = building_spawn(world, 0, WINDTRAP, 8, 2, true, false, true);
    Building *trap = &side_object(side, windtrap)->as.building;
    trap->hit_points = data->templates.buildings[WINDTRAP].hit_points * 409 / 1000;   /* 40.9 % -> 40 % */
    run_frames(world, 1);
    EXPECT(side->power_supply == 40 + 200 && side->power_demand == 30 + 200 && side->power_ratio == 104);
    /* the tick only reads +0x245b4 (0x4328c0); the bar stores it in the
       next frame's draw (DrawPowerBar 0x40d070, GameLoop 0x430ee7) */
    EXPECT(side->shown_power_ratio == POWER_RATIO_UNSHOWN);
    run_frames(world, 1);
    bool up = false;
    GameMessage message;
    while ((message = world_next_message(world)) != MESSAGE_NONE) up |= message == MESSAGE_POWER_UP;
    EXPECT(!up && side->shown_power_ratio == 104);    /* the first rise from "unshown" is silent */
    trap->hit_points = 1;    /* below 1 %: nothing, the ratio collapses */
    run_frames(world, 1);
    bool down = false, low = false;
    GameMessage m;
    while ((m = world_next_message(world)) != MESSAGE_NONE) {
        down |= m == MESSAGE_POWER_DOWN;
        low |= m == MESSAGE_LOW_POWER;
    }
    EXPECT(side->power_supply == 0 && side->power_ratio == 0);
    EXPECT(down);          /* S_POWERDOWN on the drop */
    EXPECT(!low);          /* no supply at all: no LOWPOWER (0x42ec03) */
    EXPECT(side->shown_power_ratio == 104);    /* not drawn since the drop */
    run_frames(world, 1);
    EXPECT(side->shown_power_ratio == 0);
    free(world);
    free(data);
}

/* The retreat point (0x457310): the buildings within 10 tiles of the yard,
   each at (x >> 21, y >> 21); a far outpost does not pull it away. */
static void test_retreat_point(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    int x, y;
    /* no buildings (0x4574de): false, the point is the base box centre, or
       the tile of the first unit that does not fly */
    side->base_left = 3; side->base_right = 8; side->base_top = 10; side->base_bottom = 15;
    EXPECT(!building_retreat_point(world, side, &x, &y) && x == 5 && y == 12);
    uint16_t flyer = unit_spawn(world, 0, TRIKE, 16, 16, 16, 16, 0, 0);
    side_object(side, flyer)->as.unit.flags |= UNIT_AIR;
    uint16_t walker = unit_spawn(world, 0, TRIKE, 11, 13, 11, 13, 0, 0);
    const Unit *ground = &side_object(side, walker)->as.unit;
    EXPECT(!building_retreat_point(world, side, &x, &y) && x == ground->x / 65536 / 32 && y == ground->y / 65536 / 32);
    uint16_t yard = building_spawn(world, 0, YARD, 2, 2, true, false, true);
    uint16_t trap = building_spawn(world, 0, WINDTRAP, 8, 2, true, false, true);
    building_spawn(world, 0, WINDTRAP, 20, 20, true, false, true);
    const Building *a = &side_object(side, yard)->as.building, *b = &side_object(side, trap)->as.building;
    int ax = (a->x >> 16) / 32, ay = (a->y >> 16) / 32, bx = (b->x >> 16) / 32, by = (b->y >> 16) / 32;
    EXPECT(building_retreat_point(world, side, &x, &y));
    EXPECT(x == (ax + bx) / 2 && y == (ay + by) / 2);
    free(world);
    free(data);
}

static void test_unit_production_and_sale(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    building_spawn(world, 0, WINDTRAP, 8, 2, true, false, true);
    building_spawn(world, 0, WINDTRAP, 8, 6, true, false, true);
    uint16_t refinery = building_spawn(world, 0, REFINERY, 2, 8, true, true, true);
    uint16_t factory = building_spawn(world, 0, LIGHT_FACTORY, 12, 8, true, false, true);
    run(world, 2);
    EXPECT(side->power_ratio >= 100 && side->buildable_unit[TRIKE] == TRIKE);
    EXPECT(production_pick_unit(world, side, TRIKE));
    /* one unit per factory at a time (0x42afb0): a second click is refused */
    EXPECT(!production_pick_unit(world, side, TRIKE));
    EXPECT(!production_can_build_unit(world, side, TRIKE) && side->unit_queue[1].type == -1);
    int ticks = 0;
    while (side->lists[OBJECT_UNIT].count == 0 && ticks < 500) {
        world_tick(world);
        ticks++;
    }
    EXPECT(side->lists[OBJECT_UNIT].count == 1 && ticks < 40);
    const Unit *unit = &side_object(side, side->last_unit_added)->as.unit;
    EXPECT(unit->tile_x == 13 && unit->tile_y == 10 && unit->state == UNIT_STATE_MOVE_TO_TILE);
    EXPECT(credits_total(side) == 5000 - 300 && side->unit_queue[0].type == -1);
    EXPECT(!(side_object(side, factory)->as.building.flags & BUILDING_FACTORY_BUSY));
    EXPECT(production_can_build_unit(world, side, TRIKE));    /* the factory is free again */
    /* selling a refinery pays half of its cost minus a harvester's (0x4409b7) */
    int32_t before = credits_total(side);
    building_sell(world, side, side_object(side, refinery));
    run(world, 200);
    EXPECT(side->lists[OBJECT_BUILDING].count == 4 && side->buildings_of_type[TYPE_REFINERY] == 0);
    EXPECT(credits_total(side) == before + (1500 - 300) / 2);
    EXPECT(!(map_cell(&world->map, 2, 8)->flags & CELL_BUILDING) && (map_cell(&world->map, 2, 8)->flags & CELL_BUILD_ON));
    free(world);
    free(data);
}

static void test_refinery_delivery(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    uint16_t refinery = building_spawn(world, 0, REFINERY, 10, 10, true, false, true);
    EXPECT(refinery != NO_OBJECT && side->deliveries[0].active && side->deliveries[0].kind == DELIVERY_CARRYALL);
    EXPECT(side->deliveries[0].x == 12 && side->deliveries[0].y == 11 && side->deliveries[0].units[0] == HARVESTER);
    int ticks = 0;
    bool saw_carryall = false;
    while (ticks < 3000) {
        world_tick(world);
        ticks++;
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            if (side_object(side, i)->as.unit.template_index == CARRYALL) saw_carryall = true;
        }
        if (side->live_harvesters > 0 && !side->deliveries[0].active) break;
    }
    EXPECT(saw_carryall && side->live_harvesters == 1 && ticks < 3000);
    const Unit *harvester = NULL;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        if (side_object(side, i)->as.unit.template_index == HARVESTER) harvester = &side_object(side, i)->as.unit;
    }
    EXPECT(harvester != NULL && harvester->refinery_index == refinery);
    /* 0x486510 around the refinery dock (11, 12): the last free drivable
       cell of the 3 x 3 box, row by row */
    EXPECT(harvester->destination_x == 12 && harvester->destination_y == 13);
    EXPECT(abs(harvester->tile_x - 12) <= 1 && abs(harvester->tile_y - 11) <= 1);
    run(world, 600);
    /* the carryall has left the map and died; transports never count as built */
    EXPECT(side->lists[OBJECT_UNIT].count == 1 && side->units_created == 1 && side->live_carryalls == 0);
    free(world);
    free(data);
}

static void test_starport(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    building_spawn(world, 0, WINDTRAP, 8, 2, true, false, true);
    building_spawn(world, 0, REFINERY, 2, 8, true, true, true);
    uint16_t starport = building_spawn(world, 0, STARPORT, 12, 2, true, false, true);
    EXPECT(starport != NO_OBJECT && side->starport_offers[0] == TRIKE);
    run(world, 200);
    EXPECT(side->starport_stock[TRIKE] > 0 && side->starport_price[TRIKE] >= 240 && side->starport_price[TRIKE] < 300);
    int32_t price = side->starport_price[TRIKE];
    EXPECT(production_starport_pick(world, side, TRIKE) && production_starport_pick(world, side, TRIKE));
    EXPECT(side->starport_ordered[TRIKE] == 2 && credits_total(side) == 5000 - 2 * price);
    production_starport_unpick(world, side, TRIKE);
    EXPECT(side->starport_ordered[TRIKE] == 1 && credits_total(side) == 5000 - price);
    while (world_next_message(world) != MESSAGE_NONE) {}
    EXPECT(production_starport_purchase(world, side) && side->deliveries[0].kind == DELIVERY_FRIGATE);
    EXPECT(world_next_message(world) == MESSAGE_NONE);    /* order 43 is silent; S_PORTORDER is the button's (0x42c58d) */
    int ticks = 0;
    while (ticks < 3000 && side->live_units_per_template[TRIKE] == 0) {
        world_tick(world);
        ticks++;
    }
    EXPECT(side->live_units_per_template[TRIKE] == 1 && ticks < 3000);
    /* the frigate docked over the pad's centre (0x45714b) */
    const Building *pad = &side_object(side, starport)->as.building;
    int dock_x, dock_y;
    EXPECT(delivery_starport_dock(world, side, &dock_x, &dock_y));
    EXPECT(dock_x == building_tile_x(pad) + 1 && dock_y == building_tile_y(world, pad) + 1);
    run(world, 800);
    EXPECT(side->live_units_per_template[FRIGATE] == 0 && side->lists[OBJECT_UNIT].count == 1);
    /* the starport takes the next order (0x4808da) */
    EXPECT(!side->starport_order_pending && side->starport_order_total == 0);
    run(world, 200);
    EXPECT(production_starport_pick(world, side, TRIKE));
    free(world);
    free(data);
}

static void test_mcv_deploy(void)
{
    GameData *data = make_data();
    data->templates.units[TRIKE].special_kind = KIND_MCV;
    World *world = make_world(data, 16, 0);
    Side *side = &world->sides[0];
    uint16_t mcv = unit_spawn(world, 0, TRIKE, 6, 6, 6, 6, 0, 0);
    GameObject *object = side_object(side, mcv);
    EXPECT(unit_set_state(world, object, UNIT_STATE_MCV_DEPLOY));
    run(world, 120);
    EXPECT(side->lists[OBJECT_BUILDING].count == 1 && side->lists[OBJECT_UNIT].count == 0);
    const Building *yard = &side_object(side, side_first(side, OBJECT_BUILDING))->as.building;
    EXPECT(yard->origin_x == 5 && yard->origin_y == 5 && side->buildings_of_type[TYPE_YARD] == 1);
    free(world);
    free(data);
}

/* The skirt (0x436e40) covers the two bottom rows of the building's own
   area; removing the building (0x436f60) lays bare ground there and leaves
   the cells around untouched. */
static void test_skirt(void)
{
    GameData *data = make_data();
    BuildingTemplate *yard = &data->templates.buildings[YARD];
    yard->initial_flags |= BUILDING_HAS_SKIRT;
    yard->width_px = 96;
    yard->height_px = 96;
    World *world = make_world(data, 16, 5000);
    for (int i = 0; i < 16 * 16; i++) world->map.cells[i].tile = 7;
    uint16_t index = building_spawn(world, 0, YARD, 4, 4, true, false, true);
    EXPECT(index != NO_OBJECT);
    for (int column = 0; column < 3; column++) {
        for (int row = 0; row < 2; row++) {
            const MapCell *cell = map_cell(&world->map, 4 + column, 5 + row);
            int concrete = (cell->flags & CELL_CONCRETE) ? 0x20 : 0;
            EXPECT(cell->tile == 0x263 + concrete + row * 20 + column);
        }
        EXPECT(map_cell(&world->map, 4 + column, 7)->tile == 7);                       /* below the building: untouched */
    }
    building_destroy(world, 0, index, true);
    for (int t = 0; t < 400; t++) world_tick(world);
    const MapCell *skirt = map_cell(&world->map, 4, 6);
    EXPECT((skirt->flags & CELL_CONCRETE) ? skirt->tile == 0x28b : (skirt->tile >= 552 && skirt->tile <= 574));
    EXPECT(map_cell(&world->map, 4, 7)->tile == 7);
    free(world);
    free(data);
}

/* SpawnSurvivors (0x47fa70): every survivor stands on a solid footprint
   cell and walks to a free drive-on cell next to it (0x47fc70). */
static void test_survivors_walk_out(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    uint16_t yard = building_spawn(world, 0, YARD, 4, 4, true, false, true);
    Building *building = &side_object(side, yard)->as.building;
    building_spawn_survivors(world, side, building);    /* 2000 / 3 / 50 capped at 4 */
    EXPECT(building->flags & BUILDING_SURVIVORS_SPAWNED);
    int survivors = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->template_index != INFANTRY) continue;
        survivors++;
        EXPECT(unit->tile_x >= 4 && unit->tile_x <= 6 && unit->tile_y >= 4 && unit->tile_y <= 6);
        EXPECT(map_cell(&world->map, unit->tile_x, unit->tile_y)->flags & CELL_BUILDING);
        EXPECT(abs(unit->destination_x - unit->tile_x) <= 1 && abs(unit->destination_y - unit->tile_y) <= 1);
        uint32_t target = map_cell(&world->map, unit->destination_x, unit->destination_y)->flags;
        EXPECT((target & CELL_DRIVE_ON) && !(target & CELL_BUILDING));
        EXPECT(unit->state == UNIT_STATE_MOVE_TO_TILE);
    }
    EXPECT(survivors >= 1 && survivors <= 4);
    free(world);
    free(data);
}

/* The survivor loop's rand draws: one rand & 15 per try plus one rand & 1
   for each free drive-on candidate 0x47fc70 meets until one is kept; the
   20 tries are shared, and every soldier after they run out still makes
   one try. Only cell (3, 4) is drive-on, so a try finds a destination only
   from (4, 4) or (4, 5), the picks 0 and 4. */
static void test_survivor_rand_draws(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    uint16_t yard = building_spawn(world, 0, YARD, 4, 4, true, false, true);
    Building *building = &side_object(side, yard)->as.building;
    for (int i = 0; i < 24 * 24; i++) world->map.cells[i].flags &= ~(uint32_t)CELL_DRIVE_ON;
    map_cell(&world->map, 3, 4)->flags |= CELL_DRIVE_ON;
    /* expected run, worked out from the rules above */
    Rng model = world->rng;
    bool taken[2] = {false, false};    /* (4, 4) and (4, 5) */
    int expected_x[4], expected_y[4], expected_count = 0, attempts = 0;
    for (int n = 0; n < 4; n++) {
        bool found = false;
        int x = 0, y = 0;
        do {
            int pick = rng_next(&model) & 15;
            x = 4 + (pick & 3);
            y = 4 + (pick >> 2);
            bool has_exit = x == 4 && (y == 4 || y == 5);
            if (has_exit) rng_next(&model);
            attempts++;
            found = has_exit && !taken[y - 4];
        } while (!found && attempts < 20);
        if (attempts < 20) {
            taken[y - 4] = true;
            expected_x[expected_count] = x;
            expected_y[expected_count] = y;
            expected_count++;
        }
    }
    building_spawn_survivors(world, side, building);
    EXPECT(world->rng.seed == model.seed);
    EXPECT(side->lists[OBJECT_UNIT].count == expected_count && expected_count > 0);
    int n = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next, n++) {
        const Unit *unit = &side_object(side, i)->as.unit;
        EXPECT(unit->tile_x == expected_x[n] && unit->tile_y == expected_y[n]);
        EXPECT(unit->destination_x == 3 && unit->destination_y == 4);
    }
    /* with no destination anywhere every try fails: 20 draws for the first
       soldier and one more for each of the other three */
    building->flags &= ~(uint32_t)BUILDING_SURVIVORS_SPAWNED;
    map_cell(&world->map, 3, 4)->flags &= ~(uint32_t)CELL_DRIVE_ON;
    model = world->rng;
    for (int draw = 0; draw < 23; draw++) rng_next(&model);
    int before = side->lists[OBJECT_UNIT].count;
    building_spawn_survivors(world, side, building);
    EXPECT(world->rng.seed == model.seed && side->lists[OBJECT_UNIT].count == before);
    free(world);
    free(data);
}

/* The death countdown (0x483f96) spawns survivors at 25 unless the
   building is removed silently (0x10000); it does not test 0x80000, so a
   building whose sale already let its survivors out gets a second batch
   when it is destroyed (an original defect, kept). */
static void test_death_survivors_gate(void)
{
    for (int silent = 0; silent <= 1; silent++) {
        GameData *data = make_data();
        World *world = make_world(data, 24, 5000);
        Side *side = &world->sides[0];
        uint16_t yard = building_spawn(world, 0, YARD, 4, 4, true, false, true);
        Building *building = &side_object(side, yard)->as.building;
        building->flags |= BUILDING_SURVIVORS_SPAWNED;    /* as after the sale's batch (0x483c78) */
        if (silent) building->flags |= BUILDING_SILENT_REMOVAL;
        building_destroy(world, 0, yard, false);
        run(world, 10);    /* the countdown passes 25 */
        int survivors = 0;
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            survivors += side_object(side, i)->as.unit.template_index == INFANTRY;
        }
        EXPECT(silent ? survivors == 0 : survivors > 0);
        free(world);
        free(data);
    }
}

/* Unlink a building the way ModelTick does after its removal (0x440a06)
   and run BuildableSet (0x440a0d). */
static void remove_and_recompute(World *world, Side *side, uint16_t index)
{
    const Building *building = &side_object(side, index)->as.building;
    side->buildings_of_type[world->data->templates.buildings[building->template_index].type_id]--;
    side_release(side, index);
    production_recompute_buildable(world, side);
}

/* BuildableSet (0x454d70): building templates stay available while a yard
   stands (+0x24718), units are evaluated without a yard (0x4550c9), a
   build whose icon went away is refunded cost x progress / 0x5a00
   (0x4551c3..0x4552b2), NEWOPTIONS compares the icon counts once a tick
   (0x42eb8a) and the base box follows the buildings (0x454e27). */
static void test_buildable_set(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    uint16_t yard = building_spawn(world, 0, YARD, 4, 4, true, false, true);
    uint16_t windtrap = building_spawn(world, 0, WINDTRAP, 8, 2, true, false, true);
    building_spawn(world, 0, REFINERY, 3, 8, true, true, true);
    uint16_t factory = building_spawn(world, 0, LIGHT_FACTORY, 12, 8, true, false, true);
    world_begin_mission(world);
    EXPECT(side->buildable_building[TYPE_YARD] == -1);      /* no first dependency: never on the sidebar */
    EXPECT(side->buildable_building[TYPE_REFINERY] == REFINERY && side->buildable_unit[TRIKE] == TRIKE);
    EXPECT(side->building_icon_count == 5 && side->unit_icon_count == 5);
    /* the box: buildings widened by two tiles, clamped to the map */
    EXPECT(side->base_left == 1 && side->base_top == 0 && side->base_right == 16 && side->base_bottom == 13);

    /* the windtrap goes: the refinery it allowed stays available */
    remove_and_recompute(world, side, windtrap);
    EXPECT(side->buildable_building[TYPE_REFINERY] == REFINERY && side->buildable_building[TYPE_WINDTRAP] == WINDTRAP);

    /* a refinery under way and a trike in the queue */
    EXPECT(production_pick_building(world, side, REFINERY));
    side->building_build.progress = 0x2d00;              /* half done */
    side->unit_queue[3].type = TRIKE;
    side->unit_queue[3].progress = 0x1680;               /* a quarter */
    /* the yard goes: every building icon with it, the refinery's progress
       refunded at the level-0 cost; the units stay */
    int32_t drip = side->cash_drip;
    remove_and_recompute(world, side, yard);
    EXPECT(side->building_icon_count == 0 && side->building_available[REFINERY] == 0);
    EXPECT(side->building_build.type == -1 && side->cash_drip == drip + 1500 / 2);
    EXPECT(side->buildable_unit[TRIKE] == TRIKE && side->unit_queue[3].type == TRIKE);
    /* the factory goes: its units' icons and the queued trike, refunded */
    drip = side->cash_drip;
    remove_and_recompute(world, side, factory);
    EXPECT(side->unit_icon_count == 0 && side->unit_queue[3].type == -1 && side->cash_drip == drip + 300 / 4);

    /* NEWOPTIONS: more icons than in the last tick, heard once */
    run(world, 1);
    while (world_next_message(world) != MESSAGE_NONE) {}
    data->templates.special_ids[19] = INFANTRY;     /* stands in for the Death Hand (0x6cec2b) */
    building_spawn(world, 0, LIGHT_FACTORY, 12, 8, true, false, true);
    run(world, 2);
    int heard = 0, prepping = 0;
    GameMessage m;
    while ((m = world_next_message(world)) != MESSAGE_NONE) {
        heard += m == MESSAGE_NEW_OPTIONS;
        prepping += m == MESSAGE_DEATH_PREPPING;    /* 0x455328: its icon appeared */
    }
    EXPECT(heard == 1 && prepping == 1);
    free(world);
    free(data);
}

/* Starport prices stay frozen while an order is open (0x456cf7) and the
   stock draws a number only below 5 (0x456db4); a refused pick says
   LOWMONEY (0x43eab1); LOWMONEY at the end of ProductionTick looks at the
   real pools only, once (0x42eca4); DoRepairs tests the real pools and
   switches off at full health at once (0x4327d0). */
static void test_money_rules(void)
{
    GameData *data = make_data();
    data->vars.starport_cost_variation_percent = 20;
    data->vars.building_repair_value = 50;
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    side->starport_offers[0] = TRIKE;
    for (int i = 1; i < STARPORT_OFFERS; i++) side->starport_offers[i] = 0xff;
    side->starport_price[TRIKE] = 123;
    side->starport_ordered[TRIKE] = 1;
    side->starport_timer = 0;
    side->stock_timer = 0;
    uint32_t seed = world->rng.seed;
    production_starport_tick(world, side);
    EXPECT(side->starport_price[TRIKE] == 123 && side->stock_timer == 0 && world->rng.seed == seed);
    side->starport_ordered[TRIKE] = 0;
    side->starport_stock[TRIKE] = 5;
    production_starport_tick(world, side);
    EXPECT(side->starport_price[TRIKE] != 123 && side->starport_stock[TRIKE] == 5);
    Rng expected;
    expected.seed = seed;
    rng_next(&expected);                        /* the price; a full stock draws nothing */
    EXPECT(world->rng.seed == expected.seed);

    side->starport_stock[TRIKE] = 1;
    side->starport_price[TRIKE] = 9000;
    while (world_next_message(world) != MESSAGE_NONE) {}
    EXPECT(!production_starport_pick(world, side, TRIKE));
    EXPECT(world_next_message(world) == MESSAGE_LOW_MONEY_AT_ONCE);    /* no interval (0x43eab9) */

    /* money pending in a drip does not count: the real pools are 0 */
    side->cash = 0;
    side->spice = 0;
    side->cash_drip = 500;
    production_local_announcements(world);
    EXPECT(world_next_message(world) == MESSAGE_LOW_MONEY && side->low_money_announced);
    production_local_announcements(world);
    EXPECT(world_next_message(world) == MESSAGE_NONE);
    side->cash = 99;
    production_local_announcements(world);
    EXPECT(side->low_money_announced);          /* armed again only at 100 */
    side->cash = 100;
    production_local_announcements(world);
    EXPECT(!side->low_money_announced);

    uint16_t yard = building_spawn(world, 0, YARD, 2, 2, true, false, true);
    Building *building = &side_object(side, yard)->as.building;
    building->hit_points = 1000 - 30;
    building->flags |= BUILDING_REPAIR_ON;
    side->cash = 0;
    side->cash_drip = 5000;                     /* pending only: the repair stops */
    production_repairs(world, side);
    EXPECT(building->hit_points == 970 && !(building->flags & BUILDING_REPAIR_ON));
    side->cash = 5000;
    side->cash_drip = 0;
    building->flags |= BUILDING_REPAIR_ON;
    production_repairs(world, side);            /* 50 > 30 missing: full and off in the same pass */
    EXPECT(building->hit_points == 1000 && !(building->flags & BUILDING_REPAIR_ON));
    EXPECT(side->cash_drip == -(production_building_cost(world, side, YARD, 0) * 50 / 2 / 1000));
    free(world);
    free(data);
}

/* 0x435880: a new building takes over the foreign units standing on its
   solid cells, counted as lost by their side (0x456200). */
static void test_take_over_units(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    uint16_t trike = unit_spawn(world, 1, TRIKE, 3, 3, 3, 3, 0, 0);
    unit_spawn(world, 0, TRIKE, 10, 10, 10, 10, 0, 0);
    EXPECT(trike != NO_OBJECT && world->sides[0].lists[OBJECT_UNIT].count == 1);
    building_spawn(world, 0, WINDTRAP, 2, 2, true, false, true);
    EXPECT(world->sides[1].units_lost == 1 && world->sides[1].units_lost_per_template[TRIKE] == 1);
    EXPECT(world->sides[0].lists[OBJECT_UNIT].count == 2);
    const Unit *old = &side_object(&world->sides[1], trike)->as.unit;
    EXPECT(old->state == UNIT_STATE_DYING && (old->flags & UNIT_CONSUMED));
    EXPECT((map_cell(&world->map, 3, 3)->flags & CELL_OCCUPANT_SIDE_MASK) == 0);
    free(world);
    free(data);

    /* the gate is UnitOnTile (0x4a1e70): a carryall alone on the cell is
       not an answer, so nobody is taken over */
    data = make_data();
    world = make_world(data, 24, 5000);
    uint16_t carrier = unit_spawn(world, 1, TRIKE, 3, 3, 3, 3, 0, 0);
    side_object(&world->sides[1], carrier)->as.unit.template_index = CARRYALL;
    building_spawn(world, 0, WINDTRAP, 2, 2, true, false, true);
    EXPECT(world->sides[1].units_lost == 0 && world->sides[0].lists[OBJECT_UNIT].count == 0);
    EXPECT(!(side_object(&world->sides[1], carrier)->as.unit.flags & UNIT_CONSUMED));
    free(world);
    free(data);
}

/* Capture (0x4565f0): the victim's count goes at once (0x435b90), the
   copy keeps the old target but gets its own index and owner, a yard
   lays no concrete (no_extras, 0x43deb8), and a refinery's spice share
   moves through AddSpice / TakeCredits after a drip step. */
static void test_capture(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *victim = &world->sides[1];
    uint16_t yard = building_spawn(world, 1, YARD, 4, 4, false, true, true);
    uint16_t refinery = building_spawn(world, 1, REFINERY, 10, 4, true, true, true);
    Building *old = &side_object(victim, yard)->as.building;
    old->target_side = 0;
    old->target_index = 7;
    uint32_t concrete_before = map_cell(&world->map, 4, 4)->flags & CELL_CONCRETE;
    EXPECT(building_capture(world, 1, 0, yard));
    EXPECT(victim->buildings_of_type[TYPE_YARD] == 0 && world->sides[0].buildings_of_type[TYPE_YARD] == 1);
    uint16_t copy = world->sides[0].lists[OBJECT_BUILDING].tail;
    const Building *taken = &side_object(&world->sides[0], copy)->as.building;
    EXPECT(taken->own_index == copy && taken->owner_side == 0 && taken->target_index == 7);
    EXPECT(taken->state == BUILDING_STATE_IDLE && (taken->flags & BUILDING_CAPTURED));
    EXPECT((map_cell(&world->map, 4, 4)->flags & CELL_CONCRETE) == concrete_before);
    run(world, 3);
    EXPECT(victim->buildings_of_type[TYPE_YARD] == 0);    /* not counted down twice */

    /* 0x456760: a selected building clears every side's selection and
       stays the one selected object */
    uint16_t trike = unit_spawn(world, 0, TRIKE, 20, 20, 20, 20, 0, 0);
    side_object(&world->sides[0], trike)->as.unit.selected = 1;
    Building *selected_refinery = &side_object(victim, refinery)->as.building;
    selected_refinery->selected = 1;
    victim->spice = 1000;
    victim->spice_drip = 0;
    world->sides[0].spice_drip = 0;
    EXPECT(building_capture(world, 1, 0, refinery));
    const Building *taken_refinery = &side_object(&world->sides[0], world->sides[0].lists[OBJECT_BUILDING].tail)->as.building;
    EXPECT(taken_refinery->selected == 1 && selected_refinery->selected == 0);
    EXPECT(side_object(&world->sides[0], trike)->as.unit.selected == 0);
    /* capacity 2000 with the old record still listed: 1000 x 2000 / 2000 */
    EXPECT(world->sides[0].spice_drip == 1000 && victim->spice_drip == -1000);
    free(world);
    free(data);
}

/* 0x4568c0: the primary passes to the first other building of the same
   type id, a dying one too; losing the last starport refunds the stored
   order total (0x4579e0) and cancels every frigate delivery (0x456bae). */
static void test_primary_and_last_starport(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    uint16_t port = building_spawn(world, 0, STARPORT, 12, 2, true, false, true);
    uint16_t spare = building_spawn(world, 0, STARPORT, 12, 8, true, false, true);
    EXPECT(side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == port);
    side_object(side, spare)->as.building.state = BUILDING_STATE_DYING;
    building_reelect_primary(world, side, port, STARPORT);
    EXPECT(side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == spare);
    side->starport_order_total = 600;
    side->starport_order_pending = true;
    side->deliveries[2].active = 1;
    side->deliveries[2].kind = DELIVERY_FRIGATE;
    side->deliveries[3].active = 1;
    side->deliveries[3].kind = DELIVERY_CARRYALL;
    int32_t drip = side->cash_drip;
    building_reelect_primary(world, side, spare, STARPORT);
    EXPECT(side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == port);   /* the other one */
    building_reelect_primary(world, side, port, STARPORT);
    EXPECT(side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == spare);
    side_release(side, port);
    building_reelect_primary(world, side, spare, STARPORT);
    EXPECT(side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == NO_OBJECT);
    EXPECT(side->cash_drip == drip + 600 && side->starport_order_total == 0 && !side->starport_order_pending);
    EXPECT(!side->deliveries[2].active && side->deliveries[3].active);
    free(world);
    free(data);
}

/* The end of a sale (0x483cc7, 0x432fb0): state 17 and 0x20000, and the
   tick ends; the building goes in the next tick, or, when it was
   destroyed during the sale, when its death countdown runs out. State 4
   and 5 fall back to state 2 once their target is gone (0x483f66). */
static void test_sale_end_and_attack_states(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    uint16_t trap = building_spawn(world, 0, WINDTRAP, 8, 2, true, false, true);
    Building *building = &side_object(side, trap)->as.building;
    building_sell(world, side, side_object(side, trap));    /* no sell frames: flag 8 at once */
    run(world, 1);
    EXPECT(side_object(side, trap)->kind == OBJECT_BUILDING && building->state == BUILDING_STATE_DYING
           && (building->flags & BUILDING_SOLD));
    run(world, 1);
    EXPECT(side->buildings_of_type[TYPE_WINDTRAP] == 0);

    uint16_t silo = building_spawn(world, 0, SILO, 14, 2, true, false, true);
    building = &side_object(side, silo)->as.building;
    building_destroy(world, 0, silo, true);
    uint8_t countdown = building->death_countdown;
    building_sell(world, side, side_object(side, silo));
    building->flags |= BUILDING_REMOVE_NOW;    /* the sale ends while the countdown runs */
    run(world, 3);
    EXPECT(side->buildings_of_type[TYPE_SILO] == 1 && (building->flags & BUILDING_SOLD)
           && building->death_countdown == countdown - 2);

    uint16_t refinery = building_spawn(world, 0, REFINERY, 2, 8, true, true, true);
    building = &side_object(side, refinery)->as.building;
    building->state = BUILDING_STATE_ATTACK_UNIT;
    building->target_index = NO_OBJECT;
    run(world, 1);
    EXPECT(building->state == BUILDING_STATE_IDLE);
    building->state = BUILDING_STATE_ATTACK_BUILDING;
    building->target_side = 0;
    building->target_index = trap;             /* a free record by now */
    run(world, 1);
    EXPECT(building->state == BUILDING_STATE_IDLE && building->target_index == NO_OBJECT);
    free(world);
    free(data);
}

int main(void)
{
    test_survivors_walk_out();
    test_death_survivors_gate();
    test_buildable_set();
    test_money_rules();
    test_sale_end_and_attack_states();
    test_take_over_units();
    test_capture();
    test_primary_and_last_starport();
    test_survivor_rand_draws();
    test_skirt();
    test_placement_and_cells();
    test_production_and_power();
    test_records_hold_templates();
    test_debris_from_the_uncropped_frame();
    test_purchase_keeps_the_action_byte();
    test_building_orders_read_the_list();
    test_power_details();
    test_retreat_point();
    test_unit_production_and_sale();
    test_refinery_delivery();
    test_starport();
    test_mcv_deploy();
    return 0;
}
