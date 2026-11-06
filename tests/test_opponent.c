/* The computer opponent (spec 9): activation, grouping, base building,
   unit production and attack groups. */
#include "core/building.h"
#include "core/credits.h"
#include "core/opponent.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TANK = 0, HARVESTER = 1, INFANTRY = 2, SABOTEUR = 3, FREMEN = 4 };
enum { YARD = 0, WINDTRAP = 1, REFINERY = 2, FACTORY = 3 };
enum { TYPE_YARD = 0, TYPE_WINDTRAP = 3, TYPE_REFINERY = 7, TYPE_FACTORY = 13 };

static void define_building(Templates *t, int i, int kind, int type, int cost, int power, uint32_t footprint, int prerequisite)
{
    BuildingTemplate *b = &t->buildings[i];
    memset(b, 0, sizeof *b);
    b->hit_points = 1000;
    b->house_mask = 0xff;
    b->kind = (uint8_t)kind;
    b->type_id = (uint8_t)type;
    for (int level = 0; level < 4; level++) { b->cost[level] = cost; b->build_step[level] = 2304; }
    b->power = power;
    b->footprint = footprint;
    b->solid_mask = footprint;
    b->height_px = 64;
    b->width_px = 64;
    b->prerequisite1 = prerequisite;
    b->prerequisite1_houses = 0xff;
    b->prerequisite2 = -1;
    b->exit_x = 1; b->exit_y = 2; b->exit2_x = 1; b->exit2_y = 3;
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
        u->hit_points = 200;
        u->speed = 4 << 16;
        u->primary_weapon = 0;
        u->secondary_weapon = 0xff;
        u->cost = 300;
        u->build_step = 2304;
        u->factory_type = TYPE_FACTORY;
        u->factory_house_mask = 0xff;
        u->second_dependency = -1;
        u->turret_element = -1;
        u->sight_range = 2;
        u->rate_of_fire = 10;
        u->death_explosion = 0xff;
        u->muzzle_explosion = 0xff;
    }
    t->units[HARVESTER].special_kind = KIND_HARVESTER;
    t->units[HARVESTER].primary_weapon = 0xff;
    t->units[INFANTRY].infantry = 1;
    /* palace infantry: never trained by the opponent's factory in these tests */
    t->units[SABOTEUR].special_kind = KIND_SABOTEUR;
    t->units[SABOTEUR].infantry = 1;
    t->units[SABOTEUR].factory_type = -1;
    t->units[FREMEN].special_kind = KIND_FREMEN;
    t->units[FREMEN].infantry = 1;
    t->units[FREMEN].factory_type = -1;
    t->bullet_count = 1;
    t->bullets[0].speed = 8 << 16;
    t->bullets[0].damage = 40;
    t->bullets[0].range = 4 * 32;
    t->bullets[0].hit_explosion = -1;
    t->bullet_facing_frames[0] = 1;
    t->building_count = 4;
    define_building(t, YARD, BUILDING_KIND_CONSTRUCTION_YARD, TYPE_YARD, 2000, 30, 0x0333, -1);
    define_building(t, WINDTRAP, 101, TYPE_WINDTRAP, 300, -100, 0x0033, -1);
    define_building(t, REFINERY, BUILDING_KIND_REFINERY, TYPE_REFINERY, 1500, 30, 0x0333, TYPE_WINDTRAP);
    define_building(t, FACTORY, BUILDING_KIND_LIGHT_FACTORY, TYPE_FACTORY, 500, 20, 0x0033, TYPE_WINDTRAP);
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    t->special_ids[16] = HARVESTER;
    t->special_ids[7] = TYPE_REFINERY;
    for (int w = 0; w < 30; w++) {
        for (int c = 0; c < 12; c++) data->armour.percent[w][c] = 100;
        data->armour.radius[w] = 24;
    }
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

static World *make_world(GameData *data, int32_t cash)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 17);
    world->map.width = 40;
    world->map.height = 40;
    for (int i = 0; i < 40 * 40; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    for (int s = 0; s < SIDE_COUNT; s++) world->sides[s].starting_cash = cash;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    world->sides[1].tech_level = 9;
    return world;
}

static void run(World *world, int ticks)
{
    for (int i = 0; i < ticks; i++) world_tick(world);
}

static void test_defaults_and_activation(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    EXPECT(opponent_param_i32(opponent, 0x1d2c) == 1000 && opponent_param_u8(opponent, 0x1d04) == 2);
    EXPECT(opponent_param_f32(opponent, 0xfbc) == 1.0f && opponent_param_i32(opponent, 0x1054 + 6 * 4) == 1800);
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    uint16_t tank = unit_spawn(world, 1, TANK, 18, 24, 18, 24, 0, 0);
    world_activate_opponent(world, 1);
    EXPECT(opponent->active && opponent->initial_count == 1 && opponent->initial[0].template_index == YARD);
    EXPECT(opponent->groups[opponent->guard_group].active && opponent->groups[opponent->base_group].active);
    EXPECT(side_object(&world->sides[1], tank)->as.unit.group == opponent->guard_group);
    EXPECT(opponent->groups[opponent->guard_group].strength == 200 + 4);
    EXPECT(opponent->base_x == 21 && opponent->base_y == 21);
    free(world);
    free(data);
}

static void test_base_building_and_production(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 9000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x03] = 1;        /* EnablePractice: build without a dead initial building */
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    building_spawn(world, 1, WINDTRAP, 24, 20, true, false, true);
    for (int type = 0; type < TYPE_COUNT; type++) {
        uint8_t *p = opponent->params + 0x185c + type * 4;
        p[0] = 3; p[1] = 0; p[2] = 0; p[3] = 0;    /* MaxBuildings 3 per type */
    }
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    int ticks = 0;
    while (ticks < 6000 && side->lists[OBJECT_BUILDING].count < 4) {
        world_tick(world);
        ticks++;
    }
    EXPECT(side->lists[OBJECT_BUILDING].count >= 4 && ticks < 6000);     /* it placed new buildings */
    bool factory = side->buildings_of_type[TYPE_FACTORY] > 0;
    bool refinery = side->buildings_of_type[TYPE_REFINERY] > 0;
    EXPECT(factory || refinery);
    /* with a factory the opponent trains units once the unit build counter reaches the rate */
    opponent->params[0x1d2c] = 100; opponent->params[0x1d2d] = 0;    /* UnitBuildRate 100 */
    side->cash += 5000;
    ticks = 0;
    while (ticks < 6000 && side->lists[OBJECT_UNIT].count == 0) {
        world_tick(world);
        ticks++;
        if (side->buildings_of_type[TYPE_FACTORY] == 0 && ticks > 5000) break;
    }
    EXPECT(side->buildings_of_type[TYPE_FACTORY] == 0 || side->lists[OBJECT_UNIT].count > 0);
    free(world);
    free(data);
}

static void test_attack_group(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 2000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;    /* no rebuilding, keep the test on the attack */
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    building_spawn(world, 0, WINDTRAP, 4, 4, true, false, true);
    uint16_t victim = unit_spawn(world, 0, INFANTRY, 6, 6, 6, 6, 0, 0);
    (void)victim;
    world_activate_opponent(world, 1);
    /* units that arrive after activation join the base group through GroupNewUnits */
    for (int i = 0; i < 6; i++) unit_spawn(world, 1, TANK, 26 + i, 34, 26 + i, 34, 0, 0);
    run(world, 40);    /* GroupNewUnits runs every 32 ticks */
    opponent->attack_timer = 10;
    opponent->params[0xf3d] = 100;   /* AttackBuildingStrength: the whole base group */
    uint8_t *min_strength = opponent->params + 0xf48;
    min_strength[0] = min_strength[1] = min_strength[2] = min_strength[3] = 0;
    run(world, 200);
    int attack_groups = 0;
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        if (opponent->groups[g].active && (opponent->groups[g].purpose == PURPOSE_ATTACK_BUILDING || opponent->groups[g].purpose == PURPOSE_RAMPAGING)) attack_groups++;
    }
    EXPECT(attack_groups >= 1);
    run(world, 3000);
    EXPECT(world->sides[0].lists[OBJECT_BUILDING].count == 0 || world->sides[0].buildings_lost > 0
           || side_object(&world->sides[0], side_first(&world->sides[0], OBJECT_BUILDING))->as.building.hit_points < 1000);
    free(world);
    free(data);
}


/* DoSpecialWeapons (0x408d50): a complete Death Hand slot sends one order 48
   at a target of the hostile side, and only once per slot. DoProtection
   (0x402b50): a protected template hit recently gets the flag and, without
   airlifts, a rampaging splinter group at its tile. */
static void test_special_weapons_and_protection(void)
{
    GameData *data = make_data();
    Templates *t = &data->templates;
    t->unit_count = 4;
    t->units[3] = t->units[TANK];
    t->units[3].special_kind = KIND_DEATH_HAND;
    t->units[3].type_id = 24;
    t->units[3].primary_weapon = 0xff;
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    building_spawn(world, 0, WINDTRAP, 4, 4, true, false, true);
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    side->buildable_unit[24] = 3;
    side->unit_queue[0].type = 3;
    side->unit_queue[0].progress = PROGRESS_COMPLETE;
    /* phase ((tick + side) >> 5) & 7 == 4 at tick 128 for side 1 */
    world->ticks = 127;
    world->orders.count = 0;
    world_tick(world);
    int launches = 0;
    for (int i = 0; i < world->orders.count; i++) {
        if (world->orders.orders[i].type == ORDER_SPECIAL_WEAPON && world->orders.orders[i].list[0] == KIND_DEATH_HAND) launches++;
    }
    EXPECT(launches == 1 && side->unit_queue[0].launched == 1);
    /* the next pass of the same phase comes 256 ticks later: by then the order
       has run (latency 2) and consumed the slot, so nothing is queued again */
    world->ticks = 127 + 256;
    world_tick(world);
    launches = 0;
    for (int i = 0; i < world->orders.count; i++) launches += world->orders.orders[i].type == ORDER_SPECIAL_WEAPON;
    EXPECT(launches == 0 && side->unit_queue[0].type == -1);

    /* protection: tanks in the base group, one protected template freshly hit */
    for (int i = 0; i < 4; i++) unit_spawn(world, 1, TANK, 26 + i, 34, 26 + i, 34, 0, 0);
    run(world, 40);
    uint16_t victim = unit_spawn(world, 1, TANK, 20, 20, 20, 20, 0, 0);
    run(world, 40);
    Unit *unit = &side_object(side, victim)->as.unit;
    opponent->params[0x1cc8 + TANK] = 1;        /* ProtectUnit[TANK] */
    opponent->params[0x1d1f] = 0;               /* AirliftPercentage 0: always the splinter group */
    opponent->params[0xf3e] = 100;              /* ProtectStrength */
    opponent->params[0xf43] = 4;                /* MaxProtectGroups */
    unit->ticks_since_hit = 0;
    run(world, 8);                              /* ProtectTicks (4) passes cover every unit index */
    EXPECT(unit->flags & UNIT_PROTECTION_DONE);
    int rampaging = 0;
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        if (opponent->groups[g].active && opponent->groups[g].purpose == PURPOSE_RAMPAGING &&
            opponent->groups[g].point_x == 20 && opponent->groups[g].point_y == 20) rampaging++;
    }
    EXPECT(rampaging == 1);
    free(world);
    free(data);
}

/* GroupNewUnits counts Fremen and saboteurs (0x403050): five Fremen raid
   the best building (DoFremen 0x409560), a saboteur only once its stealth
   meter is full (DoSaboteur 0x4093e0); the meter fills by one every 16
   ticks (0x47ff91). */
static void test_fremen_and_saboteur_raids(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 2000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    uint16_t target = building_spawn(world, 0, WINDTRAP, 4, 4, true, false, true);
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    uint16_t fremen[5];
    for (int i = 0; i < 5; i++) fremen[i] = unit_spawn(world, 1, FREMEN, 26 + i, 36, 26 + i, 36, 0, 0);
    uint16_t saboteur = unit_spawn(world, 1, SABOTEUR, 26, 38, 26, 38, 0, 0);
    run(world, 160);
    const Unit *spy = &side_object(side, saboteur)->as.unit;
    EXPECT(spy->cargo == 10 && spy->group == NO_GROUP);    /* meter at 10, no raid yet */
    int group = side_object(side, fremen[0])->as.unit.group;
    EXPECT(group != NO_GROUP && group != opponent->base_group);
    for (int i = 1; i < 5; i++) EXPECT(side_object(side, fremen[i])->as.unit.group == group);
    EXPECT(opponent->groups[group].purpose == PURPOSE_ATTACK_BUILDING && opponent->groups[group].target_index == target);
    side_object(side, saboteur)->as.unit.cargo = SABOTEUR_STEALTH_FULL;
    run(world, 40);
    int raid = spy->group;
    EXPECT(raid != NO_GROUP && opponent->groups[raid].purpose == PURPOSE_SABOTEUR && opponent->groups[raid].target_index == target);
    free(world);
    free(data);
}

int main(void)
{
    test_defaults_and_activation();
    test_base_building_and_production();
    test_attack_group();
    test_special_weapons_and_protection();
    test_fremen_and_saboteur_raids();
    return 0;
}
