/* The computer opponent (spec 9): activation, grouping, base building,
   unit production and attack groups. */
#include "core/building.h"
#include "core/credits.h"
#include "core/opponent.h"
#include "core/production.h"
#include "core/save_game.h"
#include "core/shroud.h"
#include "core/trig.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TANK = 0, HARVESTER = 1, INFANTRY = 2, SABOTEUR = 3, FREMEN = 4 };
enum { YARD = 0, WINDTRAP = 1, REFINERY = 2, FACTORY = 3, CONCRETE = 4, WALL = 5 };
enum { TYPE_YARD = 0, TYPE_CONCRETE = 1, TYPE_WALL = 6, TYPE_WINDTRAP = 3, TYPE_REFINERY = 7, TYPE_FACTORY = 13 };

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
    t->building_count = 6;
    define_building(t, YARD, BUILDING_KIND_CONSTRUCTION_YARD, TYPE_YARD, 2000, 30, 0x0333, -1);
    t->buildings[YARD].tech_level[0] = 9;      /* as in the game: tech 9 marks a yard (0x454e44), no first dependency keeps it off the sidebar */
    define_building(t, CONCRETE, BUILDING_KIND_CONCRETE, TYPE_CONCRETE, 20, 0, 0x0033, TYPE_YARD);
    t->buildings[CONCRETE].height_px = 32;
    t->buildings[CONCRETE].width_px = 32;
    define_building(t, WALL, BUILDING_KIND_WALL, TYPE_WALL, 50, 0, 0x0001, TYPE_YARD);
    define_building(t, WINDTRAP, 101, TYPE_WINDTRAP, 300, -100, 0x0033, TYPE_YARD);
    define_building(t, REFINERY, BUILDING_KIND_REFINERY, TYPE_REFINERY, 1500, 30, 0x0333, TYPE_WINDTRAP);
    define_building(t, FACTORY, BUILDING_KIND_LIGHT_FACTORY, TYPE_FACTORY, 500, 20, 0x0033, TYPE_WINDTRAP);
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    t->special_ids[16] = HARVESTER;
    t->special_ids[7] = TYPE_REFINERY;
    t->special_ids[3] = TYPE_FACTORY;    /* 0x6cec1b: 0x42ab00 sends this type id to the light factory */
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

static World *make_world_of(GameData *data, int32_t cash, GameType type)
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
    world_start(world, NULL, 0, type, 1);
    world->sides[1].tech_level = 9;
    return world;
}

static World *make_world(GameData *data, int32_t cash)
{
    return make_world_of(data, cash, GAME_SKIRMISH);
}

static void run(World *world, int ticks)
{
    for (int i = 0; i < ticks; i++) world_tick(world);
}

static int queued_orders(const World *world, int type)
{
    int count = 0;
    for (int i = 0; i < world->orders.count; i++) count += world->orders.orders[i].type == type;
    return count;
}

static void put_param_i32(Opponent *opponent, int offset, int32_t value)
{
    for (int i = 0; i < 4; i++) opponent->params[offset + i] = (uint8_t)((uint32_t)value >> (8 * i));
}

/* ActivateAI (0x401d30) in a campaign: the starting units join the
   Guarding group with a guard order (GroupNewUnits 0x402ec0) and face the
   line to the retreat point (0x407760); GetInitialBuildingPositions
   (0x405400) skips walls and sets MaxBuildings to the starting counts. */
static void test_defaults_and_activation(void)
{
    GameData *data = make_data();
    World *world = make_world_of(data, 5000, GAME_CAMPAIGN);
    Opponent *opponent = &world->opponents[1];
    EXPECT(opponent_param_i32(opponent, 0x1d2c) == 1000 && opponent_param_u8(opponent, 0x1d04) == 2);
    EXPECT(opponent_param_f32(opponent, 0xfbc) == 1.0f && opponent_param_i32(opponent, 0x1054 + 6 * 4) == 1800);
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    building_spawn(world, 1, WINDTRAP, 24, 20, true, false, true);
    building_spawn(world, 1, WINDTRAP, 24, 24, true, false, true);
    building_spawn(world, 1, WALL, 18, 18, true, false, true);
    uint16_t tank = unit_spawn(world, 1, TANK, 18, 24, 18, 24, 0, 0);
    world->orders.count = 0;
    world_activate_opponent(world, 1);
    EXPECT(opponent->active && opponent->initial_count == 3 && opponent->initial[0].template_index == YARD);
    EXPECT(opponent->initial[0].x == 20 && opponent->initial[0].y == 20 && opponent->initial[1].x == 24);
    EXPECT(opponent_param_i32(opponent, 0x185c + TYPE_WINDTRAP * 4) == 2);
    EXPECT(opponent_param_i32(opponent, 0x185c + TYPE_YARD * 4) == 1);
    EXPECT(opponent_param_i32(opponent, 0x185c + TYPE_WALL * 4) == 0);
    EXPECT(opponent_param_i32(opponent, 0x185c + TYPE_REFINERY * 4) == 0);
    EXPECT(opponent->groups[opponent->guard_group].active && opponent->groups[opponent->base_group].active);
    EXPECT(opponent->guard_group == 1 && opponent->base_group == 2);
    const Unit *unit = &side_object(&world->sides[1], tank)->as.unit;
    EXPECT(unit->group == opponent->guard_group && queued_orders(world, ORDER_GUARD) == 1);
    EXPECT(opponent->groups[opponent->guard_group].strength == 200 + 4);
    int x = 0, y = 0;
    EXPECT(building_retreat_point(world, &world->sides[1], &x, &y));
    EXPECT(opponent->base_x == x && opponent->base_y == y);
    int facing = trig_angle(((x << 21) - unit->x) / 65536, (unit->y - (y << 21)) / 65536) / 128;
    EXPECT(unit->facing == facing && unit->turret_facing == facing);
    free(world);
    free(data);

    /* skirmish: the units wait for the Base group; practice keeps MaxBuildings */
    data = make_data();
    world = make_world(data, 5000);
    opponent = &world->opponents[1];
    opponent->params[0x03] = 1;
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    tank = unit_spawn(world, 1, TANK, 18, 24, 18, 24, 0, 0);
    world_activate_opponent(world, 1);
    EXPECT(side_object(&world->sides[1], tank)->as.unit.group == NO_GROUP);
    EXPECT(opponent->initial_count == 0 && opponent_param_i32(opponent, 0x185c + TYPE_WINDTRAP * 4) == 1);
    free(world);
    free(data);
}

/* ActivateAI 0x402091: FreePercentage 100 splits the whole guard group off
   to "group 0xff" (no group): one random draw for the spread (here 0, so
   the target is the whole strength) and the units leave every group; group
   0xff's record lies in the next side's record (decision 19), which gets
   the five writes of 0x403629..0x40363a over its initial building records
   138 to 140. */
static void test_free_percentage_release(void)
{
    uint32_t seeds[2];
    for (int run = 0; run < 2; run++) {
        GameData *data = make_data();
        World *world = make_world_of(data, 5000, GAME_CAMPAIGN);
        Opponent *opponent = &world->opponents[1];
        opponent->params[0xf0d] = run == 0 ? 0 : 100;
        building_spawn(world, 1, YARD, 20, 20, true, false, true);
        uint16_t tank = unit_spawn(world, 1, TANK, 18, 24, 18, 24, 0, 0);
        world_activate_opponent(world, 1);
        uint8_t group = side_object(&world->sides[1], tank)->as.unit.group;
        EXPECT(run == 0 ? group == opponent->guard_group : group == NO_GROUP);
        /* CreateSplinterGroup writes only the destination's record */
        EXPECT(opponent->groups[opponent->guard_group].strength == 200 + 4);
        const Opponent *next = &world->opponents[2];
        if (run == 1) {
            /* strength +0xe54 and start strength +0xe58 over record 138's
               rebuild delay, template and alive byte; passes +0xe60; stage
               +0xe65 (record 139's delay byte 1); active +0xe6e (record
               140's index, low byte) */
            EXPECT(opponent_param_i32(next, 0xe54) == 204 && opponent_param_i32(next, 0xe58) == 204);
            EXPECT(next->initial[138].rebuild_delay == 204);
            EXPECT(next->initial[138].template_index == 204 && next->initial[138].alive == 0);
            EXPECT(opponent_param_i32(next, 0xe60) == 0 && next->params[0xe65] == 0);
            EXPECT(next->params[0xe6e] == 1 && next->initial[140].index == 1);
        } else {
            EXPECT(opponent_param_i32(next, 0xe54) == 0 && next->initial[140].index == 0);
        }
        seeds[run] = world->rng.seed;
        free(world);
        free(data);
    }
    Rng one_more = {seeds[0]};
    rng_next(&one_more);
    EXPECT(one_more.seed == seeds[1]);    /* exactly the spread's draw (0x403564) */
}

static void test_base_building_and_production(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 9000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x03] = 1;        /* EnablePractice: build without a dead initial building */
    opponent->params[0x1d45] = 1;      /* RebuildBuildings: Init (0x401bc7) leaves it off, the missions set it */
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
    /* DoSpecialWeapons runs when (tick + side) & 31 is 0 (0x408d7f) and phase
       ((tick + side) >> 5) & 7 == 4 is the Death Hand: the opponent sees
       tick 127 for side 1 (world_tick counts first), every 256 ticks;
       GetBestTarget picks at random, so a pass may find no target */
    uint32_t pass = 126;
    int launches = 0;
    for (int attempt = 0; attempt < 32 && launches == 0; attempt++, pass += 256) {
        side->unit_queue[0].type = 3;        /* re-armed: without a palace the slot is dropped */
        side->unit_queue[0].progress = PROGRESS_COMPLETE;
        world->ticks = pass;
        world->orders.count = 0;
        world_tick(world);
        for (int i = 0; i < world->orders.count; i++) {
            if (world->orders.orders[i].type == ORDER_SPECIAL_WEAPON && world->orders.orders[i].list[0] == KIND_DEATH_HAND) launches++;
        }
    }
    EXPECT(launches == 1 && side->unit_queue[0].launched == 1);
    /* the next pass of the same phase comes 256 ticks later: by then the order
       has run (latency 2) and consumed the slot, so nothing is queued again */
    world->ticks = pass;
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

/* A campaign base of a yard and two windtraps for the rebuild tests; the
   side has spice storage so that DoOverrides does not raise the pressure
   flag (storage exactly full). */
static World *make_rebuild_world(GameData *data, int32_t cash)
{
    World *world = make_world_of(data, cash, GAME_CAMPAIGN);
    world->opponents[1].params[0x1d45] = 1;    /* RebuildBuildings, as every mission sets it */
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    building_spawn(world, 1, WINDTRAP, 23, 20, true, false, true);
    building_spawn(world, 1, WINDTRAP, 24, 24, true, false, true);
    world_activate_opponent(world, 1);
    world->opponents[1].params[0x05] = 0;           /* UpgradeBuildings off: keep the money for the rebuild */
    world->sides[1].spice_capacity = 1000;
    /* bare ground: on a site still fully concreted a 2 x 2 building is
       never placed (the finished slab is cancelled, 0x405fc3) */
    for (int y = 0; y < 40; y++) {
        for (int x = 0; x < 40; x++) world->map.cells[y * 40 + x].flags &= ~(uint32_t)CELL_CONCRETE;
    }
    return world;
}

static uint16_t building_at(World *world, int side, int x, int y)
{
    Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(owner, i)->next) {
        const Building *building = &side_object(owner, i)->as.building;
        if (building->origin_x == x && building->origin_y == y && building->state != BUILDING_STATE_DYING) return i;
    }
    return NO_OBJECT;
}

static void keep_capacity(World *world, int ticks)
{
    for (int i = 0; i < ticks; i++) {
        world->sides[1].spice_capacity = 1000;
        world_tick(world);
    }
}

/* F1 / F2 / F3 / F4: a destroyed starting windtrap is rebuilt on its own
   spot with credits just above CashStash[BuildBuildings] (0x4078c9, the
   price is not part of the test), without the TimeBeforeRebuilding wait
   (0x405672 is never read), its record stays dead (no pool[0xffff]), and
   MaxBuildings (the starting count, 0x405534) stops a third windtrap. */
static void test_rebuild_limit_reserve_and_timing(void)
{
    GameData *data = make_data();
    World *world = make_rebuild_world(data, 1801);
    Opponent *opponent = &world->opponents[1];
    Side *side = &world->sides[1];
    uint16_t victim = building_at(world, 1, 23, 20);
    EXPECT(victim != NO_OBJECT);
    keep_capacity(world, 8);
    building_destroy(world, 1, victim, true);
    int ticks = 0;
    while (ticks < 400 && !opponent->placement_pending) { keep_capacity(world, 1); ticks++; }
    /* the site frees when the wreck goes (30 ticks); the next 16-tick pass
       picks the slab - no 850-tick TimeBeforeRebuilding wait */
    EXPECT(opponent->placement_pending && ticks <= 30 + 8 + 16);
    EXPECT(opponent->pending_x == 23 && opponent->pending_y == 20 && opponent->pending_template == WINDTRAP);
    ticks = 0;
    while (ticks < 4000 && building_at(world, 1, 23, 20) == NO_OBJECT) { keep_capacity(world, 1); ticks++; }
    EXPECT(building_at(world, 1, 23, 20) != NO_OBJECT && side->buildings_of_type[TYPE_WINDTRAP] == 2);
    EXPECT(!opponent->initial[1].alive && opponent->initial[1].index == victim);   /* never revived */
    side->cash += 20000;
    keep_capacity(world, 3000);
    EXPECT(side->buildings_of_type[TYPE_WINDTRAP] == 2);       /* MaxBuildings: the starting two */
    free(world);
    free(data);

    /* credits equal to the stash: no rebuild without pressure */
    data = make_data();
    world = make_rebuild_world(data, 1800);
    opponent = &world->opponents[1];
    keep_capacity(world, 8);
    building_destroy(world, 1, building_at(world, 1, 23, 20), true);
    keep_capacity(world, 600);
    EXPECT(!opponent->placement_pending && world->sides[1].buildings_of_type[TYPE_WINDTRAP] == 1);
    free(world);
    free(data);
}

/* F5: FindBestUnitToBuild (0x4023f0) takes a missing harvester whenever
   CanBuildUnit does (price within the credits); the cash stash is not asked. */
static void test_harvester_replacement(void)
{
    GameData *data = make_data();
    World *world = make_world_of(data, 400, GAME_CAMPAIGN);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    building_spawn(world, 1, WINDTRAP, 24, 20, true, false, true);
    building_spawn(world, 1, REFINERY, 20, 26, true, true, true);
    building_spawn(world, 1, FACTORY, 26, 26, true, false, true);
    world_activate_opponent(world, 1);
    put_param_i32(opponent, 0x1d2c, 1);                 /* UnitBuildRate: every tick */
    Side *side = &world->sides[1];
    EXPECT(side->live_harvesters == 0 && side->buildable_unit[HARVESTER] == HARVESTER);
    world->orders.count = 0;
    world_tick(world);
    bool picked = false;
    for (int i = 0; i < world->orders.count; i++) {
        const Order *order = &world->orders.orders[i];
        if (order->type == ORDER_UNIT_PICK && order->list[0] == HARVESTER) picked = true;
    }
    EXPECT(picked);
    free(world);
    free(data);
}

/* F6: DoAttackBuildings (0x403400) forms a group whenever the timer runs
   out and a group is free - however many attack groups exist and however
   weak the base group is (the group is activated even when empty). */
static void test_attack_without_port_gates(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 2000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    building_spawn(world, 0, WINDTRAP, 4, 4, true, false, true);
    world_activate_opponent(world, 1);
    opponent->params[0xf42] = 0;                        /* MaxAttackBuildingGroups */
    put_param_i32(opponent, 0xf48, 100000);             /* MinBaseStrength */
    opponent->attack_timer = 0;
    world_tick(world);
    int attack_groups = 0, attack = -1;
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        if (opponent->groups[g].active && opponent->groups[g].purpose == PURPOSE_ATTACK_BUILDING) {
            attack = g;
            attack_groups++;
        }
    }
    EXPECT(attack_groups == 1 && attack >= 0);
    /* reloaded: the unsigned spread (0x40345e) may wrap to any 32-bit value */
    EXPECT(opponent->groups[attack].target_side == 0 && opponent->attack_timer != -1);
    free(world);
    free(data);
}

/* F13: the saved difficulty comes back with the game (0x429abf); main.c
   then writes it into gDifficultyLevel for the next missions. */
static void test_saved_difficulty(void)
{
    GameData *data = make_data();
    World *world = make_world_of(data, 2000, GAME_CAMPAIGN);
    world->difficulty = 2;
    const char *path = "dune2000-opponent-test.sav";
    SaveHeader header;
    memset(&header, 0, sizeof header);
    EXPECT(save_game_write(path, world, &header));
    World *copy = calloc(1, sizeof *copy);
    EXPECT(save_game_read(path, copy, &header) && copy->difficulty == 2);
    remove(path);
    free(copy);
    free(world);
    free(data);
}

/* Count the queued orders of `type` given by `side`. */
static int queued_orders_of(const World *world, int side, int type)
{
    int count = 0;
    for (int i = 0; i < world->orders.count; i++) {
        count += world->orders.orders[i].type == type && world->orders.orders[i].side == side;
    }
    return count;
}

/* Run until the opponent of side 1 has seen a tick for which `phase`
   holds, at most `limit` ticks; world_tick counts the tick first. */
static void run_to_phase(World *world, uint32_t modulus, uint32_t phase, int limit)
{
    for (int i = 0; i < limit && (world->ticks + 1) % modulus != phase; i++) world_tick(world);
    world_tick(world);
}

/* GetSelected / ClearUnits / ResetSelected (0x403700, 0x403890, 0x403770):
   the marks DoAI sets on its units are gone after the pass, while a unit
   the human selected keeps its selection. */
static void test_marks_and_human_selection(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    building_spawn(world, 0, WINDTRAP, 4, 4, true, false, true);
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    uint16_t watched = unit_spawn(world, 1, TANK, 26, 34, 26, 34, 0, 0);
    for (int i = 0; i < 4; i++) unit_spawn(world, 1, TANK, 27 + i, 34, 27 + i, 34, 0, 0);
    side_object(side, watched)->as.unit.selected = 1;
    for (int t = 0; t < 200; t++) {
        world_tick(world);
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            EXPECT(side_object(side, i)->as.unit.selected == (i == watched));
        }
    }
    free(world);
    free(data);
}

/* DoDefence (0x402d50): a building hit within DefendTicks only lifts the
   cash stash (+0x08); it does not raise the emergency build rate and,
   without DefendArea, orders nobody to attack. */
static void test_defence_lifts_the_stash(void)
{
    GameData *data = make_data();
    World *world = make_world_of(data, 5000, GAME_CAMPAIGN);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d] = 0;                         /* DefendArea off */
    uint16_t yard = building_spawn(world, 1, YARD, 30, 30, true, false, true);
    uint16_t raider = unit_spawn(world, 0, TANK, 26, 30, 26, 30, 0, 0);
    world_activate_opponent(world, 1);
    Building *building = &side_object(&world->sides[1], yard)->as.building;
    bool lifted = false;
    for (int t = 0; t < 30 && !lifted; t++) {
        building->age = 0;
        building->attacker_side = 0;
        building->attacker_index = raider;
        world->orders.count = 0;
        world_tick(world);
        lifted = opponent->ignore_stash;
        EXPECT(!opponent->emergency && queued_orders_of(world, 1, ORDER_ATTACK_UNIT) == 0);
    }
    EXPECT(lifted);
    free(world);
    free(data);
}

/* MonitorHarvesters (0x408a80): on the side's own 32nd of the ticks an
   idle harvester is put to work (state 11) and one hit recently below a
   quarter of its hit points heads home (state 13). */
static void test_monitor_harvesters(void)
{
    GameData *data = make_data();
    World *world = make_world_of(data, 5000, GAME_CAMPAIGN);
    world->opponents[1].params[0x1d45] = 0;
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    building_spawn(world, 1, REFINERY, 24, 30, true, false, true);
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    uint16_t idle = unit_spawn(world, 1, HARVESTER, 20, 20, 20, 20, 0, 0);
    uint16_t hurt = unit_spawn(world, 1, HARVESTER, 22, 20, 22, 20, 0, 0);
    Unit *worker = &side_object(side, idle)->as.unit;
    Unit *wounded = &side_object(side, hurt)->as.unit;
    unit_set_state(world, side_object(side, idle), UNIT_STATE_IDLE);
    unit_set_state(world, side_object(side, hurt), UNIT_STATE_IDLE);
    run_to_phase(world, 32, 31, 64);                    /* (tick + 1) & 31 == 0 for side 1 */
    wounded->hit_points = 20;
    wounded->ticks_since_hit = 0;
    run_to_phase(world, 32, 31, 64);
    EXPECT(worker->state != UNIT_STATE_IDLE);
    EXPECT(wounded->state == UNIT_STATE_RETURN_TO_REFINERY);
    free(world);
    free(data);
}

/* DoRepairUnits (0x405130): with RepairUnits and a repair pad, a damaged
   idle vehicle of the base group that has neither been hit nor fired for
   more than 12 counts joins a Repair group, which gets order 33. */
static void test_repair_units(void)
{
    GameData *data = make_data();
    Templates *t = &data->templates;
    t->building_count = 7;
    define_building(t, 6, BUILDING_KIND_REPAIR_PAD, 20, 700, 20, 0x0033, -1);
    World *world = make_world(data, 9000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    opponent->params[0x1d14] = 1;                       /* RepairUnits */
    opponent->params[0x1d15] = 1;                       /* RepairGuardingUnits: the guard order made it hunt */
    put_param_i32(opponent, 0x1d10, 1);                 /* UnitRepairTicks */
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    building_spawn(world, 1, 6, 26, 26, true, false, true);
    world_activate_opponent(world, 1);
    uint16_t tank = unit_spawn(world, 1, TANK, 20, 34, 20, 34, 0, 0);
    run(world, 40);                                     /* GroupNewUnits: the tank joins the base group */
    Unit *unit = &side_object(&world->sides[1], tank)->as.unit;
    EXPECT(unit->group == opponent->base_group);
    unit->hit_points = 50;
    unit->ticks_since_hit = 20;
    unit->ticks_since_shot = 20;
    world->orders.count = 0;
    world_tick(world);
    EXPECT(unit->group != opponent->base_group && opponent->groups[unit->group].purpose == PURPOSE_REPAIR);
    EXPECT(queued_orders_of(world, 1, ORDER_REPAIR_UNIT) == 1);
    free(world);
    free(data);
}

/* ActivateAI appends the base box as a defend area (0x401fd1) and
   DoDefendChecks (0x407f80) gives it a DefendArea group (purpose 15) of
   base-group units on its period of 100 ticks. */
static void test_base_defend_area(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    world_activate_opponent(world, 1);
    EXPECT(opponent_param_u8(opponent, 0x1d51) == 1 && opponent_param_u8(opponent, 0x1d52) == 0);
    EXPECT(opponent_param_i32(opponent, 0x1d54 + 8) == 1000 && opponent_param_i32(opponent, 0x1d54 + 12) == 100);
    for (int i = 0; i < 6; i++) unit_spawn(world, 1, TANK, 24 + i, 36, 24 + i, 36, 0, 0);
    run(world, 40);
    run_to_phase(world, 100, 0, 200);
    int defenders = 0;
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        const OpponentGroup *record = &opponent->groups[g];
        if (record->active && record->purpose == PURPOSE_DEFEND_AREA && record->defend_area == 0) defenders++;
    }
    EXPECT(defenders == 1);
    free(world);
    free(data);
}

/* MonitorGroups, Returning (0x40436e): units inside the side's base box
   (Side.base_*) leave the group; a unit one cell outside it stays. */
static void test_returning_release(void)
{
    GameData *data = make_data();
    World *world = make_world_of(data, 5000, GAME_CAMPAIGN);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    opponent->params[0x1d] = 0;
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    uint16_t inside = unit_spawn(world, 1, TANK, 30, 33, 30, 33, 0, 0);
    uint16_t outside = unit_spawn(world, 1, TANK, 31, 33, 31, 33, 0, 0);
    int g = 5;
    OpponentGroup *record = &opponent->groups[g];
    memset(record, 0, sizeof *record);
    record->active = true;
    record->purpose = PURPOSE_RETURNING;
    record->stage = STAGE_AT_BASE;
    record->strength = 100;
    record->target_index = NO_OBJECT;
    Unit *in_unit = &side_object(side, inside)->as.unit;
    Unit *out_unit = &side_object(side, outside)->as.unit;
    /* the box BuildableSet (0x454d70) keeps on the side */
    int x2 = side->base_right, y = side->base_top;
    in_unit->tile_x = (uint8_t)x2;
    in_unit->tile_y = (uint8_t)y;
    out_unit->tile_x = (uint8_t)(x2 + 1);
    out_unit->tile_y = (uint8_t)y;
    in_unit->group = (uint8_t)g;
    out_unit->group = (uint8_t)g;
    run_to_phase(world, 32, (uint32_t)g, 64);
    EXPECT(in_unit->group == NO_GROUP && out_unit->group == g);
    free(world);
    free(data);
}

/* DoSpecialWeapons (0x408d50) does nothing while the side is berserk. */
static void test_special_weapons_berserk_gate(void)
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
    opponent->params[0x1e] = 2;                         /* BESERK */
    Side *side = &world->sides[1];
    side->buildable_unit[24] = 3;
    int launches = 0;
    for (uint32_t pass = 126; pass < 126 + 256 * 16; pass += 256) {
        side->unit_queue[0].type = 3;
        side->unit_queue[0].progress = PROGRESS_COMPLETE;
        world->ticks = pass;
        world->orders.count = 0;
        world_tick(world);
        launches += queued_orders_of(world, 1, ORDER_SPECIAL_WEAPON);
    }
    EXPECT(launches == 0);
    free(world);
    free(data);
}

/* The skirmish set-up (0x452cb5): every computer side runs on a copy of
   record 0 of _PRAC.MIS whose side byte is its own. */
static void test_opponent_record_copy(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    Opponent *source = &world->opponents[0];
    put_param_i32(source, 0x24, 7);                     /* a working field travels with the record */
    source->params[0xf6c] = 33;
    opponent_copy_record(&world->opponents[3], source);
    EXPECT(world->opponents[3].params[0] == 3 && world->opponents[3].params[0xf6c] == 33);
    EXPECT(world->opponents[3].remembered_x == 7);
    free(world);
    free(data);
}

/* ActivateAI's base centre (0x401fb0) without buildings: the retreat
   point of 0x457310 falls back to the first ground unit's tile. */
static void test_base_centre_without_buildings(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    uint16_t tank = unit_spawn(world, 1, TANK, 12, 17, 12, 17, 0, 0);
    world_activate_opponent(world, 1);
    const Unit *unit = &side_object(&world->sides[1], tank)->as.unit;
    EXPECT(world->opponents[1].base_x == unit->x / 65536 / 32 && world->opponents[1].base_y == unit->y / 65536 / 32);
    free(world);
    free(data);
}

/* InitAI (0x401a30) writes the fields nothing reads as well (+0xf1c 6000,
   +0xf20 5000, +0xf3c 15, +0x1d22 0xffff) and both distance factors 1.0;
   ActivateAI stores the spread +0xf1c delay at +0xf24 (0x401e44) and takes
   the repair pad's type from the first repair pad template whose house
   mask has the bit of the side index (0x4a2c70). */
static void test_record_defaults_and_repair_pad_group(void)
{
    Opponent fresh;
    opponent_init(&fresh, 2);
    EXPECT(opponent_param_i32(&fresh, 0xf1c) == 6000 && opponent_param_i32(&fresh, 0xf20) == 5000);
    EXPECT(opponent_param_u8(&fresh, 0xf3c) == 15 && fresh.params[0x1d22] == 0xff && fresh.params[0x1d23] == 0xff);
    EXPECT(opponent_param_f32(&fresh, 0xf60) == 1.0f && opponent_param_f32(&fresh, 0xf64) == 1.0f);
    EXPECT(fresh.base_group == 0 && fresh.repair_pad_group == 0);

    GameData *data = make_data();
    Templates *t = &data->templates;
    t->building_count = 8;
    define_building(t, 6, BUILDING_KIND_REPAIR_PAD, 20, 700, 30, 0x0033, TYPE_YARD);
    t->buildings[6].house_mask = 0x01;           /* side 0 only: not side 1 */
    define_building(t, 7, BUILDING_KIND_REPAIR_PAD, 21, 700, 30, 0x0033, TYPE_YARD);
    t->buildings[7].house_mask = 0x02;
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0xf6e] = 0;                 /* no spread: +0xf24 is +0xf1c */
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    world_activate_opponent(world, 1);
    EXPECT(opponent->repair_pad_group == 21);
    EXPECT(opponent_param_i32(opponent, 0xf24) == 6000);
    free(world);
    free(data);

    data = make_data();
    t = &data->templates;
    t->building_count = 7;
    define_building(t, 6, BUILDING_KIND_REPAIR_PAD, 20, 700, 30, 0x0033, TYPE_YARD);
    t->buildings[6].house_mask = 0x01;
    world = make_world(data, 5000);
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    world_activate_opponent(world, 1);
    EXPECT(world->opponents[1].repair_pad_group == NO_GROUP);
    free(world);
    free(data);
}

/* The mission record carries the groups (+0x2c) and the initial building
   list (+0x5ac, count +0xf0c) as well; the copy of the skirmish set-up
   brings them along like every other working field. */
static void test_record_groups_travel(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    Opponent *source = &world->opponents[0];
    source->params[0x2c + 3 * 0x2c + 0x1c] = PURPOSE_DEFEND_AREA;
    source->params[0x2c + 3 * 0x2c + 0x26] = 1;
    source->params[0x2c + 3 * 0x2c + 0x28] = 2;
    put_param_i32(source, 0x2c + 3 * 0x2c + 0x0c, 777);
    source->params[0xf0c] = 1;
    source->params[0x5ac + 0x0c] = WINDTRAP;
    source->params[0x5ac + 0x0d] = 1;
    source->params[0x1d50] = 6;
    opponent_copy_record(&world->opponents[2], source);
    const Opponent *copy = &world->opponents[2];
    EXPECT(copy->groups[3].purpose == PURPOSE_DEFEND_AREA && copy->groups[3].active && copy->groups[3].defend_area == 2);
    EXPECT(copy->groups[3].strength == 777);
    EXPECT(copy->initial_count == 1 && copy->initial[0].template_index == WINDTRAP && copy->initial[0].alive);
    EXPECT(copy->concrete_mask == 6);
    free(world);
    free(data);
}

/* Every money test of the opponent reads spice + cash only (CheckBerserk
   0x40a408, DoOverrides 0x409794, CanBuildUnit 0x40237e, ...): money
   still dripping in does not count, so a practice side without a
   refinery and with all its money in the drip goes berserk. */
static void test_money_without_drips(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 0);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x03] = 1;                  /* EnablePractice */
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    side->cash = 0;
    side->spice = 0;
    side->cash_drip = 5000;
    world->ticks = 64;
    world_tick(world);                           /* the opponent sees tick 65: 65 & 7 == side 1 */
    EXPECT(opponent_param_u8(opponent, 0x1e) == 1);
    free(world);
    free(data);
}

/* DoOverrides' emergency sale (0x409881) compares the hit points with
   maxHp x 0.1f at x87 precision: 1000 x 0.1f is a little above 100, so a
   building at 100 of 1000 hit points that was hit recently is sold. */
static void test_override_sale_precision(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 100);
    Opponent *opponent = &world->opponents[1];
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    uint16_t factory = building_spawn(world, 1, FACTORY, 26, 20, true, false, true);
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    Building *building = &side_object(side, factory)->as.building;
    side->cash = 100;
    side->spice = 0;
    side->power_supply = 0;
    side->power_demand = 50;
    building->hit_points = 100;
    building->age = 0;
    world->ticks = 65;                           /* DoOverrides runs when (tick & 7) == side */
    opponent_tick(world, opponent);
    EXPECT(opponent_param_u8(opponent, 0x07) == 0 && (building->flags & BUILDING_OPPONENT_SOLD));
    free(world);
    free(data);
}

/* DoProtection (0x402b50) asks for a pickup slot (0x455bc0) before it
   touches the unit: without a carryall the airlift draw changes nothing,
   the unit keeps its destination and the escort is formed. */
static void test_protection_airlift_needs_a_slot(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    for (int i = 0; i < 4; i++) unit_spawn(world, 1, TANK, 26 + i, 34, 26 + i, 34, 0, 0);
    run(world, 40);
    uint16_t victim = unit_spawn(world, 1, TANK, 20, 20, 20, 20, 0, 0);
    run(world, 40);
    Unit *unit = &side_object(side, victim)->as.unit;
    opponent->params[0x1cc8 + TANK] = 1;        /* ProtectUnit[TANK] */
    opponent->params[0x1d1f] = 99;              /* AirliftPercentage: every draw lifts */
    opponent->params[0xf3e] = 100;
    opponent->params[0xf43] = 4;
    unit->destination_x = 11;
    unit->destination_y = 12;
    unit->ticks_since_hit = 0;
    for (int t = 0; t < 8 && !(unit->flags & UNIT_PROTECTION_DONE); t++) {
        world->ticks++;
        opponent_tick(world, opponent);
    }
    EXPECT(unit->flags & UNIT_PROTECTION_DONE);
    EXPECT(unit->destination_x == 11 && unit->destination_y == 12 && unit->state != UNIT_STATE_WAIT_CARRYALL);
    int rampaging = 0;
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        rampaging += opponent->groups[g].active && opponent->groups[g].purpose == PURPOSE_RAMPAGING;
    }
    EXPECT(rampaging == 1);
    free(world);
    free(data);
}

/* The DefendArea patrol (0x40461d) with record byte +0x0b set refuses a
   cell inside the build box's columns at or below its top row, or else
   any cell at or above its bottom row (0x404778..0x404796): a box whose
   columns cover the area and whose rows lie below it refuses every
   patrol cell. Without the byte the unit patrols. */
static void test_patrol_box_refusal(void)
{
    for (int avoid = 0; avoid < 2; avoid++) {
        GameData *data = make_data();
        World *world = make_world(data, 5000);
        Opponent *opponent = &world->opponents[1];
        opponent->params[0x1d51] = 1;                    /* one defend area, index 0 */
        uint8_t *area = &opponent->params[0x1d54];
        area[0] = 5; area[1] = 30; area[2] = 10; area[3] = 20;   /* left, right, top, bottom */
        put_param_i32(opponent, 0x1d54 + 8, 1000);
        put_param_i32(opponent, 0x1d54 + 0xc, 1u << 30);        /* DoDefendChecks never runs */
        building_spawn(world, 1, YARD, 30, 30, true, false, true);
        uint16_t index = unit_spawn(world, 1, TANK, 8, 8, 8, 8, 0, 0);
        world_activate_opponent(world, 1);
        opponent->params[0x0b] = (uint8_t)avoid;
        opponent->box_x1 = 0; opponent->box_x2 = 39;           /* every column */
        opponent->box_y1 = 30; opponent->box_y2 = 35;          /* rows below the area */
        OpponentGroup *group = &opponent->groups[5];
        group->active = true;
        group->purpose = PURPOSE_DEFEND_AREA;
        group->defend_area = 0;
        group->strength = 200;
        Unit *unit = &side_object(&world->sides[1], index)->as.unit;
        unit->group = 5;
        for (int y = 10; y < 20; y++) {
            for (int x = 5; x < 30; x++) world->map.cells[y * 40 + x].flags &= ~(uint32_t)CELL_SAND;   /* patrols go to rock */
        }
        int moves = 0;
        for (int visit = 0; visit < 24; visit++) {
            unit->ticks_stationary = 250;                       /* stood long enough to move */
            unit->ticks_since_hit = 0xff;
            unit->ticks_since_shot = 0xff;
            unit->state = UNIT_STATE_IDLE;
            world->orders.count = 0;
            world->ticks = 5 + 32u * (uint32_t)(visit + 1);    /* MonitorGroups visits group 5 */
            opponent_tick(world, opponent);
            moves += queued_orders_of(world, 1, ORDER_MOVE);
        }
        EXPECT(avoid ? moves == 0 : moves > 0);
        free(world);
        free(data);
    }
}

/* GetBestBuildingToBuild (0x407830) divides at x87 precision and an
   unordered comparison counts as "below": a NaN BuildRatio makes its type
   the choice over a lower ratio met before it. */
static void test_building_choice_with_nan_ratio(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 9000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x03] = 1;                          /* practice: no NeedBuilding */
    opponent->params[0x1d45] = 1;                        /* RebuildBuildings */
    float half = 0.5f, nan_ratio = NAN;
    memcpy(&opponent->params[0x16cc + TYPE_WINDTRAP * 4], &half, 4);      /* ratio 2 */
    memcpy(&opponent->params[0x16cc + TYPE_WALL * 4], &nan_ratio, 4);    /* ratio NaN */
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    world_activate_opponent(world, 1);
    for (int t = 0; t < 64 && !opponent->placement_pending; t++) {
        world->ticks++;
        opponent_tick(world, opponent);
    }
    EXPECT(opponent->placement_pending && opponent->pending_template == WALL);
    free(world);
    free(data);
}

/* GetBestBuildingToBuild stores each ratio as a float before it compares
   (0x4078d6, 0x4078e3): two types with BuildRatio 2.06 tie at
   float(1 / 2.06), so the earlier icon (the windtrap) stays the choice; the
   unrounded quotient lies below its float and would let the later one win
   (the rig's sk-6play1-war, tick 18414). */
static void test_building_choice_ties_in_float(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 9000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x03] = 1;                          /* practice: no NeedBuilding */
    opponent->params[0x1d45] = 1;                        /* RebuildBuildings */
    float ratio = 2.06f;
    memcpy(&opponent->params[0x16cc + TYPE_WINDTRAP * 4], &ratio, 4);
    memcpy(&opponent->params[0x16cc + TYPE_WALL * 4], &ratio, 4);
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    world_activate_opponent(world, 1);
    for (int t = 0; t < 64 && !opponent->placement_pending; t++) {
        world->ticks++;
        opponent_tick(world, opponent);
    }
    EXPECT(opponent->placement_pending && opponent->pending_template == WINDTRAP);
    free(world);
    free(data);
}

/* GetBestUnit (0x402890) takes a unit whose priority is NaN (the x87
   compare is unordered): an AttackUnit group idle for three visits gets
   that unit as its target instead of going home. */
static void test_best_unit_with_nan_priority(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    float nan_priority = NAN;
    memcpy(&opponent->params[0x1bd8 + INFANTRY * 4], &nan_priority, 4);
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    uint16_t own = unit_spawn(world, 1, TANK, 30, 25, 30, 25, 0, 0);
    uint16_t enemy = unit_spawn(world, 0, INFANTRY, 5, 5, 5, 5, 0, 0);
    world_activate_opponent(world, 1);
    OpponentGroup *group = &opponent->groups[6];
    group->active = true;
    group->purpose = PURPOSE_ATTACK_UNIT;
    group->stage = STAGE_IDLE;
    group->idle_passes = 2;
    group->strength = group->initial_strength = 204;
    group->target_side = 0;
    Unit *unit = &side_object(&world->sides[1], own)->as.unit;
    unit->group = 6;
    unit->ticks_since_hit = 0xff;
    unit->ticks_since_shot = 0xff;
    world->ticks = 6 + 64;                               /* MonitorGroups visits group 6 */
    opponent_tick(world, opponent);
    EXPECT(group->purpose == PURPOSE_ATTACK_UNIT && group->target_index == enemy && group->stage == STAGE_MOVING);
    free(world);
    free(data);
}

/* DoStopStartStuff (0x406150) drops an opponent attack order on a unit
   target out of weapon range (0x40624c). An unarmed unit reads its range
   from bullet index -1 (0x40620a), the heap pointer 0x027876e2 of the
   rig's Wine runs (decision 20): reach 0x13c3b7, its square wrapped to
   0xa2ca4cd1 in 32 bits, so the far target is kept; an armed unit of
   range 4 drops it. */
static void test_unarmed_unit_keeps_its_chase(void)
{
    for (int unarmed = 0; unarmed < 2; unarmed++) {
        GameData *data = make_data();
        if (unarmed) data->templates.units[TANK].primary_weapon = 0xff;
        World *world = make_world(data, 5000);
        Opponent *opponent = &world->opponents[1];
        building_spawn(world, 1, YARD, 30, 30, true, false, true);
        uint16_t own = unit_spawn(world, 1, TANK, 35, 35, 35, 35, 0, 0);
        uint16_t enemy = unit_spawn(world, 0, INFANTRY, 2, 2, 2, 2, 0, 0);
        world_activate_opponent(world, 1);
        OpponentGroup *group = &opponent->groups[6];
        group->active = true;
        group->purpose = PURPOSE_TEMP_GUARD;     /* MonitorGroups' default: DoStopStartStuff */
        group->strength = group->initial_strength = 204;
        Unit *unit = &side_object(&world->sides[1], own)->as.unit;
        unit->group = 6;
        unit->flags |= UNIT_OPPONENT_ATTACK_ORDER;
        unit->target_side = 0;
        unit->target_index = enemy;
        unit->ticks_stationary = 0;              /* moving: the idle step 4 leaves the order */
        world->ticks = 6 + 64;                   /* MonitorGroups visits group 6 */
        opponent_tick(world, opponent);
        EXPECT(((unit->flags & UNIT_OPPONENT_ATTACK_ORDER) != 0) == (unarmed != 0));
        free(world);
        free(data);
    }
}

/* DoFremen (0x409560) selects the raid with SelectedGroup(g, 1): Fremen
   still carrying the opponent attack bit get the attack order too. */
static void test_fremen_raid_takes_busy_units(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 2000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    building_spawn(world, 0, WINDTRAP, 4, 4, true, false, true);
    world_activate_opponent(world, 1);
    Side *side = &world->sides[1];
    for (int i = 0; i < 5; i++) {
        uint16_t index = unit_spawn(world, 1, FREMEN, 26 + i, 36, 26 + i, 36, 0, 0);
        side_object(side, index)->as.unit.flags |= UNIT_OPPONENT_ATTACK_ORDER;
    }
    world->orders.count = 0;
    world->ticks = 33;                           /* GroupNewUnits runs when (tick & 31) == side 1 */
    opponent_tick(world, opponent);
    EXPECT(queued_orders_of(world, 1, ORDER_ATTACK_BUILDING) == 1);
    free(world);
    free(data);
}

/* UpgradeBuildings (0x408720) asks CanUpgrade (0x42b0b0) only: a building
   type whose next level costs nothing is picked like any other. */
static void test_upgrade_ignores_the_price(void)
{
    GameData *data = make_data();
    data->templates.buildings[FACTORY].cost[1] = 0;
    data->templates.buildings[YARD].tech_level[1] = 0xff;     /* the yard has no upgrade */
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    building_spawn(world, 1, FACTORY, 26, 30, true, false, true);
    world_activate_opponent(world, 1);
    world_tick(world);                           /* the icon lists, upgrade icons included */
    world->orders.count = 0;
    world->ticks = 63;
    world_tick(world);                           /* tick 64: UpgradeBuildings */
    EXPECT(queued_orders_of(world, 1, ORDER_UPGRADE_PICK) == 1);
    for (int i = 0; i < world->orders.count; i++) {
        if (world->orders.orders[i].type == ORDER_UPGRADE_PICK) EXPECT(world->orders.orders[i].list[0] == TYPE_FACTORY);
    }
    free(world);
    free(data);
}

/* DoAttackApproachers (0x406fe0) runs only while GuardBuildings (+0xf56)
   is set, which ActivateAI clears; set afterwards, a hostile unit within
   BaseDefenceRadius of the base centre on its side's tick gets a
   GuardBuilding group split off the base group with an attack order. */
static void test_attack_approachers(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    opponent->params[0xf56] = 1;
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    for (int i = 0; i < 4; i++) unit_spawn(world, 1, TANK, 16 + i, 26, 16 + i, 26, 0, 0);
    uint16_t intruder = unit_spawn(world, 0, TANK, 22, 22, 22, 22, 0, 0);
    world_activate_opponent(world, 1);
    EXPECT(opponent_param_u8(opponent, 0xf56) == 0);        /* cleared at activation (0x401fb2) */
    opponent->params[0xf56] = 1;
    opponent->params[0xf40] = 100;                          /* the whole base group */
    world->ticks = 33;
    opponent_tick(world, opponent);                         /* GroupNewUnits: the tanks join the base group */
    world->orders.count = 0;
    world->ticks = 40;                                      /* tick & 7 == 0: side 0 is looked at */
    opponent_tick(world, opponent);
    int guard = -1;
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        if (opponent->groups[g].active && opponent->groups[g].purpose == PURPOSE_GUARD_BUILDING) guard = g;
    }
    EXPECT(guard > 0 && opponent->groups[guard].target_index == intruder && opponent->groups[guard].target_side == 0);
    EXPECT(queued_orders_of(world, 1, ORDER_ATTACK_UNIT) == 1);
    free(world);
    free(data);
}

/* The stage-7 branch of MonitorGroups' attack-building part (0x403fa9),
   which nothing in the original enters: a stable group past 10 passes
   attacks the best building of GetBestSideToAttack's side, goes to stage
   8 and moves to GetEnemyBaseWaypoint's cell, 11 cells back from that
   building along the line from the group (0x407600). */
static void test_attack_stage_seven(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    opponent->params[0x1d45] = 0;
    opponent->params[0xf47] = 0;                            /* directAttackPercent: 1 in 100 direct */
    building_spawn(world, 1, YARD, 30, 30, true, false, true);
    building_spawn(world, 0, WINDTRAP, 4, 30, true, false, true);
    uint16_t tank = unit_spawn(world, 1, TANK, 30, 25, 30, 25, 0, 0);
    world_activate_opponent(world, 1);
    OpponentGroup *group = &opponent->groups[7];
    group->active = true;
    group->purpose = PURPOSE_ATTACK_BUILDING;
    group->stage = STAGE_ADVANCING;
    group->passes = 11;
    group->strength = group->initial_strength = 204;
    Unit *unit = &side_object(&world->sides[1], tank)->as.unit;
    unit->group = 7;
    unit->ticks_stationary = 20;
    unit->ticks_since_hit = 0xff;
    unit->ticks_since_shot = 0xff;
    world->orders.count = 0;
    world->ticks = 7 + 64;                                  /* MonitorGroups visits group 7 */
    opponent_tick(world, opponent);
    EXPECT(group->stage == STAGE_WAYPOINT_REACHED && group->passes == 0 && group->target_side == 0);
    /* from the windtrap's cell the point steps 11 cells back along the line
       towards the group's mean cell (30, 25), turned two facings */
    const Building *windtrap = &side_object(&world->sides[0], group->target_index)->as.building;
    int bx = windtrap->x / 65536 / 32, by = windtrap->y / 65536 / 32;
    int angle = trig_angle(30 - bx, by - 25);
    int direction = (uint8_t)(((angle + 0x40) % 0x1000) / 128 - 2) & 0x1f;
    int expect_x = (uint8_t)(bx - world->trig.sine[direction][0x160] / 0x10000);
    int expect_y = (uint8_t)(by - world->trig.cosine[direction][0x160] / 0x10000);
    if (expect_x > 0xc0) expect_x = 0;
    if (expect_y > 0xc0) expect_y = 0;
    EXPECT(group->point_x == expect_x && group->point_y == expect_y);
    /* the last order is SendGroupToPoint's move (DoStopStartStuff's
       CommenceOperation moved the group to its stage-7 point before) */
    const Order *last = &world->orders.orders[world->orders.count - 1];
    EXPECT(last->type == ORDER_MOVE && last->tile_x == expect_x && last->tile_y == expect_y);
    free(world);
    free(data);
}

/* FindGroupForDelivery (0x406f60) with all 31 groups taken uses "group
   -1", the record's own bytes +0x00..+0x2b, and sets them up as a
   Deploying group when byte +0x26 is 0 (an original defect, kept). */
static void test_delivery_group_minus_one(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 5000);
    Opponent *opponent = &world->opponents[1];
    building_spawn(world, 1, YARD, 20, 20, true, false, true);
    world_activate_opponent(world, 1);
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        opponent->groups[g].active = true;
        opponent->groups[g].purpose = PURPOSE_BASE;
    }
    opponent->remembered_x = 21;
    opponent_delivery_landed(world, 1, 3);
    EXPECT(opponent->remembered_x == 21 + 0x10000 && opponent->params[0x1d] == 3 && opponent->params[0x1c] == PURPOSE_DEPLOYING);
    EXPECT(opponent->empty_slot_passes == 100 && opponent->cached_target_side == 0xff && opponent->params[0x03] == 0xff);
    free(world);
    free(data);
}

int main(void)
{
    test_enter_output_directory();
    test_defaults_and_activation();
    test_free_percentage_release();
    test_unarmed_unit_keeps_its_chase();
    test_base_building_and_production();
    test_attack_group();
    test_special_weapons_and_protection();
    test_fremen_and_saboteur_raids();
    test_rebuild_limit_reserve_and_timing();
    test_harvester_replacement();
    test_attack_without_port_gates();
    test_saved_difficulty();
    test_marks_and_human_selection();
    test_defence_lifts_the_stash();
    test_monitor_harvesters();
    test_repair_units();
    test_base_defend_area();
    test_returning_release();
    test_special_weapons_berserk_gate();
    test_opponent_record_copy();
    test_base_centre_without_buildings();
    test_record_defaults_and_repair_pad_group();
    test_record_groups_travel();
    test_money_without_drips();
    test_override_sale_precision();
    test_protection_airlift_needs_a_slot();
    test_patrol_box_refusal();
    test_building_choice_with_nan_ratio();
    test_building_choice_ties_in_float();
    test_best_unit_with_nan_priority();
    test_fremen_raid_takes_busy_units();
    test_upgrade_ignores_the_price();
    test_attack_approachers();
    test_attack_stage_seven();
    test_delivery_group_minus_one();
    return 0;
}
