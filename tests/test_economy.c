/* Buildings, production and economy held against engine-spec-v2 area 5
   (05-buildings-production-economy): the building tick, walls, selling,
   build rules, money, the production tick and its orders, the buildable
   set, the starport and the spice mounds. Synthetic fixtures only. */
#include "core/building.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/specials.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TRIKE = 0, HARVESTER = 1, CARRYALL = 2, FRIGATE = 3, INFANTRY = 4, ORNITHOPTER = 5 };
enum { YARD = 0, WINDTRAP = 1, REFINERY = 2, LIGHT_FACTORY = 3, STARPORT = 4, WALL = 5, HIGH_TECH = 6, AT_HIGH_TECH = 7 };
enum {
    TYPE_YARD = 0, TYPE_WINDTRAP = 3, TYPE_REFINERY = 7, TYPE_LIGHT_FACTORY = 13, TYPE_STARPORT = 16, TYPE_WALL = 20,
    TYPE_HIGH_TECH = 21, TYPE_AT_HIGH_TECH = 22
};

static void define_building(Templates *t, int i, int kind, int type, int cost, int step, int power, uint32_t footprint,
                            int height)
{
    BuildingTemplate *b = &t->buildings[i];
    memset(b, 0, sizeof *b);
    b->hit_points = 1000;
    b->house_mask = 0xff;
    b->kind = (uint8_t)kind;
    b->type_id = (uint8_t)type;
    for (int level = 0; level < 4; level++) {
        b->cost[level] = cost + level;
        b->build_step[level] = step + level;
    }
    b->power = power;
    b->footprint = footprint;
    b->solid_mask = footprint;
    b->height_px = (uint8_t)height;
    b->width_px = 64;
    b->prerequisite1 = TYPE_YARD;
    b->prerequisite1_houses = 0xff;
    b->prerequisite2 = -1;
    b->exit_x = 1;
    b->exit_y = 2;
    b->exit2_x = 1;
    b->exit2_y = 3;
    b->death_explosion = 0xff;
    b->primary_weapon = 0xff;
    b->sight_range = 3;
    b->initial_flags = BUILDING_REAL;
    b->tech_level[1] = 0xff;
}

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 6;
    for (int i = 0; i < 6; i++) {
        UnitTemplate *u = &t->units[i];
        u->house_mask = 0xff;
        u->type_id = (uint8_t)i;
        u->hit_points = 100;
        u->speed = 4 << 16;
        u->primary_weapon = 0xff;
        u->cost = 300;
        u->build_step = 2304;
        u->factory_type = TYPE_LIGHT_FACTORY;
        u->factory_house_mask = 0xff;
        u->second_dependency = -1;
        u->turret_element = -1;
        u->sight_range = 1;
        for (int f = 0; f < 32; f++) u->facing_frame[f] = (uint8_t)f;
    }
    t->units[HARVESTER].special_kind = KIND_HARVESTER;
    t->units[CARRYALL].special_kind = KIND_CARRYALL;
    t->units[FRIGATE].special_kind = KIND_FRIGATE;
    t->units[INFANTRY].infantry = 1;
    t->units[ORNITHOPTER].special_kind = KIND_ORNITHOPTER;
    t->units[TRIKE].starport = 1;
    t->building_count = 8;
    define_building(t, YARD, BUILDING_KIND_CONSTRUCTION_YARD, TYPE_YARD, 2000, 100, 30, 0x0333, 96);
    t->buildings[YARD].tech_level[0] = 9;
    t->buildings[YARD].prerequisite1 = -1;
    define_building(t, WINDTRAP, 3, TYPE_WINDTRAP, 300, 2304, -100, 0x0033, 64);
    define_building(t, REFINERY, BUILDING_KIND_REFINERY, TYPE_REFINERY, 1500, 1152, 30, 0x0333, 96);
    define_building(t, LIGHT_FACTORY, BUILDING_KIND_LIGHT_FACTORY, TYPE_LIGHT_FACTORY, 500, 2304, 20, 0x0033, 64);
    define_building(t, STARPORT, BUILDING_KIND_STARPORT, TYPE_STARPORT, 1000, 2304, 50, 0x0333, 96);
    define_building(t, WALL, BUILDING_KIND_WALL, TYPE_WALL, 20, 2304, 0, 0x0001, 32);
    define_building(t, HIGH_TECH, BUILDING_KIND_HIGH_TECH, TYPE_HIGH_TECH, 800, 2304, 20, 0x0033, 64);
    define_building(t, AT_HIGH_TECH, BUILDING_KIND_ATREIDES_HIGH_TECH, TYPE_AT_HIGH_TECH, 800, 2304, 20, 0x0033, 64);
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    t->special_ids[16] = HARVESTER;
    t->special_ids[17] = CARRYALL;
    t->special_ids[14] = FRIGATE;
    t->special_ids[3] = TYPE_LIGHT_FACTORY;
    t->special_ids[5] = TYPE_HIGH_TECH;       /* 0x6cec1d */
    t->special_ids[6] = TYPE_AT_HIGH_TECH;    /* 0x6cec1e */
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    data->vars.starport_frigate_delay = 40;
    data->vars.starport_update_delay = 8;
    data->vars.starport_stock_increase_delay = 8;
    data->vars.starport_stock_increase_prob = 100;
    data->vars.starport_cost_variation_percent = 20;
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

static void release(World *world, GameData *data)
{
    free(world);
    free(data);
}

/* ---- UpdateBuilding 0x483a80 ---- */

/* 0x483d80..0x483e3c: the smoke explosion sits at the emitter offset from
   the whole-pixel position, lifted by the uncropped picture height (TImage
   +0x19), not by the cropped one. */
static void test_smoke_uses_full_height(void)
{
    GameData *data = make_data();
    ResourceImage image = {0};
    image.width = 10;
    image.height = 12;
    image.full_height = 40;
    static const uint8_t pixel = 1;
    image.pixels = &pixel;
    data->sprites.images = &image;
    data->sprites.count = 1;
    data->templates.buildings[WINDTRAP].element = 2;
    data->sprite_index.building_frame[2][0] = 0;
    data->smoke[WINDTRAP].count = 1;
    data->smoke[WINDTRAP].x[0] = -3;
    data->smoke[WINDTRAP].y[0] = 5;
    data->smoke[WINDTRAP].period[0] = 1;
    data->smoke[WINDTRAP].explosion[0] = 1;
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    uint16_t index = building_spawn(world, 0, WINDTRAP, 6, 6, true, false, true);
    Building *building = &side_object(side, index)->as.building;
    building->smoke_timer = 100;
    building->smoke_emitters = 1;
    building->hit_points = 100;
    building->x += 0x8000;    /* a fraction is dropped by the whole-pixel sum */
    building_update(world, side, side_object(side, index));
    uint16_t puff = side_first(side, OBJECT_EXPLOSION);
    EXPECT(puff != NO_OBJECT);
    const Explosion *explosion = &side_object(side, puff)->as.explosion;
    EXPECT(explosion->x == (6 * 32 - 3) << 16);
    EXPECT(explosion->y == (6 * 32 + 64 + 5 - 40) << 16);
    data->sprites.images = NULL;
    release(world, data);
}

/* ---- walls 0x436210 / 0x436360 and the sale 0x43e910 ---- */

static void test_walls_and_sale_counter(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    uint16_t left = building_spawn(world, 0, WALL, 5, 5, true, false, true);
    EXPECT(side_object(side, left)->as.building.frame == 0);    /* alone */
    uint16_t right = building_spawn(world, 0, WALL, 6, 5, true, false, true);
    /* the new piece gets its own frame (mask 4: left) and the neighbour is re-framed (mask 8: right) */
    EXPECT(side_object(side, right)->as.building.frame == 2);
    EXPECT(side_object(side, left)->as.building.frame == 1);
    uint16_t below = building_spawn(world, 0, WALL, 6, 6, true, false, true);
    EXPECT(side_object(side, below)->as.building.frame == 3);   /* up */
    EXPECT(side_object(side, right)->as.building.frame == 0xd); /* down and left */
    /* a sale without a build-up animation stores the counter 0 too (0x43e94a) */
    Building *wall = &side_object(side, left)->as.building;
    wall->build_up_counter = 77;
    building_sell(world, side, side_object(side, left));
    EXPECT(wall->build_up_counter == 0 && (wall->flags & BUILDING_REMOVE_NOW));
    release(world, data);
}

/* GroundFreeAround 0x42b130: the row test is &row[y] >= &row[1], so a box
   touching row 0 fails. */
static void test_ground_free_around_row_quirk(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    EXPECT(!building_mcv_area_free(world, 5, 1));
    EXPECT(building_mcv_area_free(world, 5, 2));
    EXPECT(!building_mcv_area_free(world, 0, 5));
    release(world, data);
}

/* ---- costs and build speeds 0x42a840 .. 0x42aac0 ---- */

/* UnitBuildSpeed 0x42a8e0: an AT_HIGH_TECH unit also counts HIGH_TECH
   factories, a HIGH_TECH unit does not count AT_HIGH_TECH ones. */
static void test_unit_speed_high_tech_one_way(void)
{
    GameData *data = make_data();
    data->templates.units[TRIKE].factory_type = TYPE_HIGH_TECH;
    data->templates.units[INFANTRY].factory_type = TYPE_AT_HIGH_TECH;
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[1];
    building_spawn(world, 1, WINDTRAP, 2, 2, true, false, true);
    building_spawn(world, 1, AT_HIGH_TECH, 6, 2, true, false, true);
    production_update_power(world, side);
    EXPECT(production_unit_factor(world, side, TRIKE) == 0);
    EXPECT(production_unit_factor(world, side, INFANTRY) == 100);
    building_spawn(world, 1, HIGH_TECH, 10, 2, true, false, true);
    production_update_power(world, side);
    EXPECT(production_unit_factor(world, side, TRIKE) == 100);
    EXPECT(production_unit_factor(world, side, INFANTRY) == 150);
    release(world, data);
}

/* BuildingCost 0x42aac0 reads the dword +0x1c + index * 4 unchecked: index
   4 is the first build step. The handicap byte 0 / 1 / other gives 75 /
   100 / 125 % (0x42a890). */
static void test_building_cost_dword(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[1];
    EXPECT(production_building_cost(world, side, YARD, 3) == 2003);
    EXPECT(production_building_cost(world, side, YARD, 4) == 100);
    EXPECT(credits_cost_percent(5) == 125 && credits_speed_percent(5) == 75);
    release(world, data);
}

/* ---- money 0x455640 ---- */

/* Spend 0x455640: a negative price is booked on the spice drip while the
   spice covers it; a price equal to spice + drip takes the second path. */
static void test_spend_paths(void)
{
    Side side;
    memset(&side, 0, sizeof side);
    side.spice = 100;
    side.cash = 50;
    EXPECT(credits_take(&side, -5) && side.spice_drip == 5 && side.cash_drip == 0);
    side.spice_drip = 0;
    EXPECT(credits_take(&side, 100) && side.spice_drip == -100 && side.cash_drip == 0);
    side.spice_drip = 0;
    EXPECT(credits_take(&side, 130) && side.spice_drip == -100 && side.cash_drip == -30);
    EXPECT(!credits_take(&side, 21) && credits_take(&side, 20));
}

/* ---- DoIconBuild 0x42e650 and the production orders ---- */

/* 0x42e6ad: a step of 0 is not skipped; the charge is the truncated float
   total minus the whole credits paid, here negative, and is booked. */
static void test_building_step_zero_pays(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 0);
    Side *side = &world->sides[1];
    side->cash = 1000;
    EXPECT(production_pick_building(world, side, TYPE_WINDTRAP));    /* no yard: speed 0 */
    ProductionRecord *record = &side->building_build;
    record->paid = 5;
    record->paid_running_total = 3.5f;
    production_tick(world, side);
    EXPECT(record->paid == 3 && side->spice_drip == 2 && record->progress == 0);
    release(world, data);
}

/* 0x42eef6: a held entry clears its factory's busy flag; a finished unit
   whose exit is blocked keeps its entry and, on the later ticks, leaves
   the busy flag alone (0x42ee56). */
static void test_unit_entry_flags(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 0);
    Side *side = &world->sides[1];
    building_spawn(world, 1, YARD, 2, 2, true, false, true);
    uint16_t factory_index = building_spawn(world, 1, LIGHT_FACTORY, 8, 8, true, false, true);
    Building *factory = &side_object(side, factory_index)->as.building;
    EXPECT(production_pick_unit(world, side, TRIKE));    /* no money: on hold */
    ProductionRecord *record = &side->unit_queue[0];
    EXPECT(record->type == TRIKE && record->on_hold);
    factory->flags |= BUILDING_FACTORY_BUSY;
    production_tick(world, side);
    EXPECT(!(factory->flags & BUILDING_FACTORY_BUSY));
    /* block the exit (tile + exit 1, 2) and finish the unit */
    map_cell(&world->map, 9, 10)->flags |= CELL_VEHICLE_OR_BUILDING;
    side->cash = 5000;
    record->on_hold = 0;
    record->progress = PROGRESS_COMPLETE - 1;
    production_tick(world, side);
    EXPECT(record->type == TRIKE && record->progress == PROGRESS_COMPLETE);
    EXPECT(!(factory->flags & BUILDING_FACTORY_BUSY));    /* cleared on the finishing tick */
    factory->flags |= BUILDING_FACTORY_BUSY;
    production_tick(world, side);
    EXPECT(record->type == TRIKE && (factory->flags & BUILDING_FACTORY_BUSY));
    map_cell(&world->map, 9, 10)->flags &= ~(uint32_t)CELL_VEHICLE_OR_BUILDING;
    production_tick(world, side);
    EXPECT(record->type == -1 && side_first(side, OBJECT_UNIT) != NO_OBJECT);
    release(world, data);
}

/* 0x42eaed: the upgrade's integer total adds the low 16 bits of the
   charge, the progress is not clamped, and only the type is cleared. */
static void test_upgrade_record(void)
{
    GameData *data = make_data();
    data->templates.buildings[LIGHT_FACTORY].tech_level[1] = 1;
    data->templates.buildings[LIGHT_FACTORY].build_step[1] = 0x6000;    /* one step past 0x5a00 */
    World *world = make_world(data, 24, 0);
    Side *side = &world->sides[1];
    side->cash = 5000;
    side->tech_level = 9;
    building_spawn(world, 1, LIGHT_FACTORY, 8, 8, true, false, true);
    EXPECT(production_pick_upgrade(world, side, TYPE_LIGHT_FACTORY));
    ProductionRecord *record = &side->upgrade_build;
    production_tick(world, side);
    EXPECT(record->type == -1 && side->upgrade_level[TYPE_LIGHT_FACTORY] == 1);
    EXPECT((uint16_t)record->progress == 0x6000);
    EXPECT(record->paid == production_building_cost(world, side, LIGHT_FACTORY, 1));
    release(world, data);
}

/* ---- BuildableSet 0x454d70 and ISideList 0x4576c0 ---- */

/* The icon lists follow the template order, not the group order. */
static void test_icon_lists_in_template_order(void)
{
    GameData *data = make_data();
    data->templates.buildings[WALL].type_id = 1;    /* a group below the windtrap's */
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    EXPECT(side->building_icon_count == 7);
    EXPECT(side->building_icons[0] == WINDTRAP && side->building_icons[4] == WALL);
    EXPECT(side->buildable_building[1] == WALL && side->buildable_building[TYPE_WINDTRAP] == WINDTRAP);
    release(world, data);
}

/* ISideList: a group is listed when any of its templates is sold at the
   starport, with the side's own version of it, which need not be sold. */
static void test_starport_list_by_group(void)
{
    GameData *data = make_data();
    Templates *t = &data->templates;
    t->unit_count = 7;
    t->units[6] = t->units[ORNITHOPTER];
    t->units[ORNITHOPTER].special_kind = KIND_NONE;
    t->units[ORNITHOPTER].house_mask = 0x01;
    t->units[6].special_kind = KIND_NONE;
    t->units[6].house_mask = 0xfe;
    t->units[6].starport = 1;
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[0];
    side->house = 0;
    side->starport_stock[TRIKE] = 3;
    production_starport_offers(world, side);
    EXPECT(side->starport_offers[0] == TRIKE && side->starport_offers[1] == ORNITHOPTER);
    EXPECT(side->starport_offers[2] == 0xff && side->starport_stock[TRIKE] == 0);
    release(world, data);
}

/* ---- the starport market and DeliveryTick ---- */

/* ModelStarportPick 0x43ea20 counts only the eight offered types. */
static void test_starport_pick_counts_offers(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[1];
    side->cash = 5000;
    side->starport_ordered[INFANTRY] = 6;    /* not offered */
    side->starport_stock[TRIKE] = 2;
    side->starport_price[TRIKE] = 250;
    EXPECT(production_starport_pick(world, side, TRIKE));
    EXPECT(side->starport_ordered[TRIKE] == 1 && side->starport_stock[TRIKE] == 1 && side->starport_order_total == 250);
    release(world, data);
}

/* 0x457051: a carryall that cannot be created ends the whole tick; its
   entry stays dispatched and the later entries wait. */
static void test_delivery_carryall_refused(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24, 5000);
    Side *side = &world->sides[1];
    while (side_allocate(side, OBJECT_EXPLOSION) != NO_OBJECT) {
    }
    uint8_t units[2] = {TRIKE, DELIVERY_END};
    EXPECT(delivery_add(world, side, 5, 5, DELIVERY_CARRYALL, 0, units, 0));
    EXPECT(delivery_add(world, side, 6, 6, DELIVERY_CARRYALL, 0, units, 0));
    delivery_tick(world, side);
    EXPECT(side->deliveries[0].active && side->deliveries[0].launched);
    EXPECT(side->deliveries[1].active && !side->deliveries[1].launched);
    release(world, data);
}

/* ---- EruptSpiceMound 0x436ba0 ---- */

/* The bullet owner counter starts at side 0, not at the local side. */
static void test_spice_mound_owner_starts_at_zero(void)
{
    GameData *data = make_data();
    data->templates.special_ids[SPECIAL_ID_SPICE_BULLET] = 1;
    World *world = make_world(data, 24, 5000);
    int expected = world_next_active_side(world, 0);
    EXPECT(expected != world_next_active_side(world, world->local_side) || world->local_side == 0);
    specials_spread_spice(world, 10, 10, 1);    /* distance rand % 1 = 0: the bloom cell itself */
    EXPECT(side_first(&world->sides[expected], OBJECT_BULLET) != NO_OBJECT);
    release(world, data);
}

int main(void)
{
    test_smoke_uses_full_height();
    test_walls_and_sale_counter();
    test_ground_free_around_row_quirk();
    test_unit_speed_high_tech_one_way();
    test_building_cost_dword();
    test_spend_paths();
    test_building_step_zero_pays();
    test_unit_entry_flags();
    test_upgrade_record();
    test_icon_lists_in_template_order();
    test_starport_list_by_group();
    test_starport_pick_counts_offers();
    test_delivery_carryall_refused();
    test_spice_mound_owner_starts_at_zero();
    return 0;
}
