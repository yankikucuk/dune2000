/* Combat (spec 8): weapon choice, target search, firing, damage, deaths,
   turrets, homing missiles, crushing and cloaking. */
#include "core/building.h"
#include "core/bullet.h"
#include "core/explosion.h"
#include "core/combat.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TANK = 0, INFANTRY = 1, FREMEN = 2, LAUNCHER = 3 };
enum { GUN = 0, MISSILE = 1, SMALL_GUN = 2 };
enum { TURRET = 0 };

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 4;
    for (int i = 0; i < 4; i++) {
        UnitTemplate *u = &t->units[i];
        u->house_mask = 0xff;
        u->hit_points = 100;
        u->speed = 2 << 16;
        u->primary_weapon = 0xff;
        u->secondary_weapon = 0xff;
        u->turret_element = -1;
        u->factory_type = -1;
        u->second_dependency = -1;
        u->death_explosion = 0xff;
        u->rate_of_fire = 10;
        u->sight_range = 3;
        u->muzzle_explosion = 0xff;
        for (int f = 0; f < 32; f++) u->facing_frame[f] = (uint8_t)f;
    }
    t->units[TANK].primary_weapon = GUN;
    t->units[TANK].crusher = 1;
    t->units[TANK].armour_class = 2;
    t->units[TANK].hit_points = 400;
    t->units[INFANTRY].infantry = 1;
    t->units[INFANTRY].primary_weapon = SMALL_GUN;
    t->units[INFANTRY].armour_class = 0;
    t->units[INFANTRY].speed = 1 << 16;
    t->units[FREMEN].infantry = 1;
    t->units[FREMEN].special_kind = KIND_FREMEN;
    t->units[FREMEN].primary_weapon = SMALL_GUN;
    t->units[LAUNCHER].primary_weapon = MISSILE;
    t->units[LAUNCHER].armour_class = 2;
    t->bullet_count = 3;
    t->bullets[GUN].speed = 8 << 16;
    t->bullets[GUN].damage = 60;
    t->bullets[GUN].range = 5 * 32;
    t->bullets[GUN].warhead = 0;
    t->bullets[GUN].hit_explosion = -1;
    t->bullets[MISSILE].speed = 4 << 16;
    t->bullets[MISSILE].damage = 120;
    t->bullets[MISSILE].range = 8 * 32;
    t->bullets[MISSILE].warhead = 1;
    t->bullets[MISSILE].flags = BULLET_HOMING;
    t->bullets[MISSILE].hit_explosion = -1;
    t->bullet_facing_frames[MISSILE] = 32;
    t->bullets[SMALL_GUN].speed = 8 << 16;
    t->bullets[SMALL_GUN].damage = 10;
    t->bullets[SMALL_GUN].range = 3 * 32;
    t->bullets[SMALL_GUN].hit_explosion = -1;
    t->bullet_facing_frames[GUN] = 1;
    t->bullet_facing_frames[SMALL_GUN] = 1;
    t->building_count = 1;
    BuildingTemplate *b = &t->buildings[TURRET];
    b->hit_points = 500;
    b->house_mask = 0xff;
    b->kind = BUILDING_KIND_TURRET;
    b->type_id = 8;
    b->is_turret = 1;
    b->primary_weapon = GUN;
    b->secondary_weapon = 0xff;
    b->rate_of_fire = 10;
    b->footprint = 1;
    b->solid_mask = 1;
    b->height_px = 32;
    b->width_px = 32;
    b->armour_class = 1;
    b->death_explosion = 0xff;
    b->needs_power = 1;
    b->prerequisite1 = -1;
    b->prerequisite2 = -1;
    b->initial_flags = BUILDING_SPECIAL_KIND;
    for (int w = 0; w < 30; w++) {
        for (int c = 0; c < 12; c++) data->armour.percent[w][c] = 100;
        data->armour.radius[w] = 24;
    }
    data->armour.percent[0][2] = 50;      /* the gun does half damage to heavy armour */
    data->armour.percent[1][0] = 10;      /* the missile is poor against infantry */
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

static World *make_world(GameData *data, int size)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 11);
    world->map.width = size;
    world->map.height = size;
    for (int i = 0; i < size * size; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    return world;
}

static void run(World *world, int ticks)
{
    for (int i = 0; i < ticks; i++) world_tick(world);
}

static void test_weapon_choice_and_range(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24);
    uint16_t tank = unit_spawn(world, 0, TANK, 5, 5, 5, 5, 0, 0);
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 8, 5, 8, 5, 0, 0);
    GameObject *tank_object = side_object(&world->sides[0], tank);
    EXPECT(combat_in_range(0, 0, 3, 4, 5) && !combat_in_range(0, 0, 3, 4, 4));
    EXPECT(unit_can_attack_tile(world, tank_object, 8, 5, false) && !unit_can_attack_tile(world, tank_object, 11, 5, false));
    EXPECT(combat_best_bullet(world, GUN, MISSILE, 4 * 32 * 4 * 32, 1, foot, OBJECT_UNIT) == GUN);        /* in the gun's range the better value wins */
    EXPECT(combat_best_bullet(world, GUN, MISSILE, 7 * 32 * 7 * 32, 1, foot, OBJECT_UNIT) == MISSILE);    /* out of the gun's range */
    TargetSearch found;
    EXPECT(combat_find_enemy_unit(world, 0, 5 * 32 + 16, 5 * 32 + 16, 0, GUN, 0xff, true, &found));
    EXPECT(found.index == foot && found.side == 1 && found.kind == OBJECT_UNIT);
    EXPECT(!combat_find_enemy_unit(world, 1, 20 * 32, 20 * 32, 0, SMALL_GUN, 0xff, true, &found));
    world->diplomacy[0][1] = 0;    /* allies are not targets */
    EXPECT(!combat_find_enemy_unit(world, 0, 5 * 32 + 16, 5 * 32 + 16, 0, GUN, 0xff, true, &found));
    free(world);
    free(data);
}

static void test_fire_and_damage(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24);
    Side *attacker = &world->sides[0];
    Side *victim = &world->sides[1];
    uint16_t tank = unit_spawn(world, 0, TANK, 5, 5, 5, 5, 0, 0);
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 8, 5, 8, 5, 0, 0);
    GameObject *tank_object = side_object(attacker, tank);
    EXPECT(tank_object->as.unit.state == UNIT_STATE_IDLE);
    int ticks = 0;
    bool saw_bullet = false;
    while (ticks < 400 && victim->lists[OBJECT_UNIT].count > 0) {
        world_tick(world);
        ticks++;
        if (attacker->lists[OBJECT_BULLET].count > 0) saw_bullet = true;
    }
    EXPECT(saw_bullet && victim->lists[OBJECT_UNIT].count == 0 && ticks < 400);
    EXPECT(victim->units_lost == 1 && victim->units_lost_per_template[INFANTRY] == 1 && attacker->enemy_units_destroyed == 1);
    EXPECT(tank_object->as.unit.target_index == NO_OBJECT);
    (void)foot;
    /* half damage against heavy armour: a tank needs more hits */
    uint16_t enemy_tank = unit_spawn(world, 1, TANK, 8, 7, 8, 7, 0, 0);
    Unit *enemy = &side_object(victim, enemy_tank)->as.unit;
    int hits = 0;
    int32_t hp = enemy->hit_points;
    for (int i = 0; i < 300 && enemy->state != UNIT_STATE_DYING; i++) {
        world_tick(world);
        if (enemy->hit_points < hp) {
            EXPECT(hp - enemy->hit_points > 0 && hp - enemy->hit_points <= 30);    /* 30 at most: the splash falls off */
            hp = enemy->hit_points;
            hits++;
        }
    }
    EXPECT(hits >= 2);
    free(world);
    free(data);
}

static void test_turret(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24);
    uint16_t turret = building_spawn(world, 0, TURRET, 10, 10, true, true, true);
    EXPECT(turret != NO_OBJECT);
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 13, 10, 13, 10, 0, 0);
    (void)foot;
    run(world, 200);
    EXPECT(world->sides[1].lists[OBJECT_UNIT].count == 0 && world->sides[0].enemy_units_destroyed == 1);
    free(world);
    free(data);
}

/* BuildingShootTarget's muzzle flash (0x47e539) sits at the building's
   position plus the template offset (+0x60, +0x61) and plus / minus half
   the turret frame's UNCROPPED width (TImage +0x1a), not its cropped
   width (rig, H5V1 tick 2100). */
static void test_building_muzzle_uses_full_width(void)
{
    GameData *data = make_data();
    static ResourceImage frame;
    frame.width = 20;          /* the cropped picture */
    frame.full_width = 36;     /* the frame before cropping */
    data->sprites.images = &frame;
    data->sprites.count = 1;
    BuildingTemplate *b = &data->templates.buildings[TURRET];
    b->turret_element = 0;
    for (int f = 0; f < 32; f++) b->turret_facing_frame[f] = 0;
    data->sprite_index.building_frame[0][0] = 0;
    b->muzzle_explosion = 0;
    b->exit_x = 3;
    b->exit_y = -2;
    b->needs_power = 0;
    World *world = make_world(data, 24);
    uint16_t index = building_spawn(world, 0, TURRET, 10, 10, true, true, true);
    GameObject *turret = side_object(&world->sides[0], index);
    int target_x = (turret->as.building.x >> 16) + 200, target_y = turret->as.building.y >> 16;
    const Side *side = &world->sides[0];
    /* each call turns the turret one step until it faces the target, then fires */
    for (int call = 0; call < 40 && side->lists[OBJECT_EXPLOSION].count == 0; call++) {
        building_shoot(world, &world->sides[0], turret, target_x, target_y, NO_OBJECT, 1, OBJECT_UNIT);
    }
    bool found = false;
    for (uint16_t i = side_first(side, OBJECT_EXPLOSION); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const Explosion *e = &side_object_const(side, i)->as.explosion;
        int x0 = turret->as.building.x / 65536, y0 = turret->as.building.y / 65536;
        found |= e->x >> 16 == x0 + 3 + 18 && e->y >> 16 == y0 - 2 - 18;
    }
    EXPECT(found);
    data->sprites.images = NULL;
    data->sprites.count = 0;
    free(world);
    free(data);
}

/* An enemy turret firing out of the shroud at the local side uncovers its
   own cell (ShootTarget argument 6 is the target side, 0x47e644). */
static void test_shot_from_shroud(void)
{
    GameData *data = make_data();
    data->templates.units[INFANTRY].sight_range = 0;    /* the victim cannot see the turret itself */
    World *world = make_world(data, 24);
    building_spawn(world, 1, TURRET, 10, 10, true, true, true);
    unit_spawn(world, 0, INFANTRY, 13, 10, 13, 10, 0, 0);
    EXPECT(!shroud_is_revealed(map_cell(&world->map, 10, 10)));
    int ticks = 0;
    while (ticks < 200 && world->sides[1].lists[OBJECT_BULLET].count == 0 && world->sides[0].units_lost == 0) {
        world_tick(world);
        ticks++;
    }
    EXPECT(ticks < 200 && shroud_is_revealed(map_cell(&world->map, 10, 10)));
    free(world);
    free(data);
}

static void test_homing_missile(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 32);
    uint16_t launcher = unit_spawn(world, 0, LAUNCHER, 4, 4, 4, 4, 0, 0);
    uint16_t target = unit_spawn(world, 1, TANK, 9, 4, 9, 4, 0, 0);
    GameObject *target_object = side_object(&world->sides[1], target);
    unit_order_move(world, &world->sides[1], target_object, 9, 12);    /* the target drives away */
    unit_order_attack(world, &world->sides[0], side_object(&world->sides[0], launcher), 1, target, OBJECT_UNIT);
    int ticks = 0;
    while (ticks < 600 && target_object->as.unit.hit_points == 400) {
        world_tick(world);
        ticks++;
    }
    EXPECT(target_object->as.unit.hit_points < 400 && target_object->as.unit.hit_points >= 400 - 120 && ticks < 600);
    free(world);
    free(data);
}

/* ModelAddBullet 0x43e6d8: +0x44, +0x45 and +0x46 hold dir / (32 /
   frames), so a missile of 8 frames fired south starts on frame 4 and the
   homing turn (0x484379), which works in frames, keeps it there. */
static void test_bullet_direction_frames(void)
{
    GameData *data = make_data();
    data->templates.bullet_facing_frames[MISSILE] = 8;
    World *world = make_world(data, 32);
    Side *side = &world->sides[0];
    uint16_t index = bullet_spawn(world, 0, MISSILE, 0, NO_OBJECT, 100, 100, 100, 300, NO_OBJECT, NO_SIDE);
    EXPECT(index != NO_OBJECT);
    GameObject *object = side_object(side, index);
    const Bullet *bullet = &object->as.bullet;
    EXPECT(bullet->frame == 4 && bullet->facing == 4 && bullet->previous_facing == 4);
    EXPECT(bullet_tick(world, side, object));
    EXPECT(bullet->frame == 4 && bullet->facing == 4 && bullet->previous_facing == 4);
    free(world);
    free(data);
}

static void test_crush_and_cloak(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 6, 6, 6, 6, 0, 0);
    uint16_t tank = unit_spawn(world, 0, TANK, 4, 6, 4, 6, 0, 0);
    data->templates.units[TANK].primary_weapon = 0xff;    /* only the tracks hurt */
    unit_order_move(world, &world->sides[0], side_object(&world->sides[0], tank), 8, 6);
    run(world, 200);
    EXPECT(world->sides[1].lists[OBJECT_UNIT].count == 0 && world->sides[1].units_lost == 1);
    /* 0x487baa: the crusher's table, index crusher side + template * 8 */
    EXPECT(world->sides[0].units_killed_per_victim[0 + INFANTRY * SIDE_COUNT] == 1);
    EXPECT(world->sides[0].units_killed_per_victim[1 + INFANTRY * SIDE_COUNT] == 0);
    (void)foot;
    uint16_t fremen = unit_spawn(world, 1, FREMEN, 12, 12, 12, 12, 0, 0);
    Unit *unit = &side_object(&world->sides[1], fremen)->as.unit;
    EXPECT(unit->flags & UNIT_CAN_CLOAK);
    /* a unit of a side other than the local one starts hunting outside a
       network game (ModelAddUnit 0x43d708); this one is to stand still */
    EXPECT(unit->state == UNIT_STATE_HUNT);
    unit_set_state(world, side_object(&world->sides[1], fremen), UNIT_STATE_IDLE);
    run(world, 60);
    EXPECT(unit_is_hidden(unit));
    /* an enemy vehicle next door neither uncovers it (0x487990 counts
       infantry and armed turret cells only) nor draws its fire: a hidden
       unit never opens fire on its own (0x4806b2) */
    uint16_t neighbour = unit_spawn(world, 0, TANK, 11, 12, 11, 12, 0, 0);
    const Unit *vehicle = &side_object(&world->sides[0], neighbour)->as.unit;
    run(world, 60);
    EXPECT((unit->flags & UNIT_HIDDEN) && vehicle->hit_points == data->templates.units[TANK].hit_points);
    unit_spawn(world, 0, INFANTRY, 13, 12, 13, 12, 0, 0);     /* an enemy soldier next door */
    run(world, 30);
    EXPECT(!(unit->flags & UNIT_HIDDEN));
    free(world);
    free(data);
}

/* Ground wear (DamageTiles 0x485ece..0x485fbb): percent against armour
   class 0 times damage / 100 / 40 into the cell's wear byte. */
static void hit_cell(World *world, int x, int y, int32_t height, int bullet, int times)
{
    for (int i = 0; i < times; i++) {
        combat_damage_tiles(world, x * 32 + 16, y * 32 + 16, height, bullet, 1, NO_OBJECT);
    }
}

static void test_ground_wear(void)
{
    GameData *data = make_data();
    data->armour.percent[0][1] = 0;    /* class 0 counts, not the wall class */
    World *world = make_world(data, 16);
    const uint32_t slab = CELL_CONCRETE | CELL_BUILD_ON;
    MapCell *concrete = map_cell(&world->map, 10, 10);
    concrete->flags |= slab;
    concrete->tile = 7;
    hit_cell(world, 10, 10, 0, GUN, 16);    /* 60 * 100 / 100 / 40 = 1 per hit */
    EXPECT(concrete->concrete_damage == 16 && (concrete->flags & CELL_CONCRETE) && concrete->tile == 7);
    hit_cell(world, 10, 10, 0, GUN, 1);
    EXPECT(concrete->concrete_damage == 17 && !(concrete->flags & CELL_CONCRETE) && (concrete->flags & CELL_BUILD_ON));
    EXPECT(concrete->tile >= 552 && concrete->tile <= 574);
    /* bare walk-on ground collects wear as well; air bursts and cliffs do not */
    MapCell *sand = map_cell(&world->map, 3, 3);
    hit_cell(world, 3, 3, 0, GUN, 5);
    EXPECT(sand->concrete_damage == 5);
    hit_cell(world, 3, 3, 7 << 16, GUN, 5);
    EXPECT(sand->concrete_damage == 5);
    MapCell *cliff = map_cell(&world->map, 5, 12);
    cliff->flags &= ~(uint32_t)(CELL_WALK_ON | CELL_DRIVE_ON);
    hit_cell(world, 5, 12, 0, GUN, 3);
    EXPECT(cliff->concrete_damage == 0);
    /* concrete that is not build-on wears but keeps its slab */
    MapCell *unbuildable = map_cell(&world->map, 12, 3);
    unbuildable->flags |= CELL_CONCRETE;
    unbuildable->flags &= ~(uint32_t)CELL_BUILD_ON;
    hit_cell(world, 12, 3, 0, GUN, 20);
    EXPECT(unbuildable->concrete_damage == 20 && (unbuildable->flags & CELL_CONCRETE));
    /* reaching 255 stores 0xff and nothing else: the slab stays for good */
    MapCell *heavy = map_cell(&world->map, 12, 12);
    heavy->flags |= slab;
    heavy->concrete_damage = 250;
    data->templates.bullets[GUN].damage = 400;    /* wear 10 */
    hit_cell(world, 12, 12, 0, GUN, 3);
    EXPECT(heavy->concrete_damage == 0xff && (heavy->flags & CELL_CONCRETE));
    free(world);
    free(data);
}

/* DamageTiles splash (0x485729, 0x485ad5): square pre-test, then the
   Euclidean distance d < r and trunc(base * (r - d) / r). Radius 24, the
   gun's base 60 against armour class 0. */
static int32_t splash_on_soldier(int dx, int dy)
{
    GameData *data = make_data();
    data->templates.units[INFANTRY].hit_points = 1000;
    World *world = make_world(data, 24);
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 8, 8, 8, 8, 0, 0);
    Unit *unit = &side_object(&world->sides[1], foot)->as.unit;
    combat_damage_tiles(world, (unit->x >> 16) + dx, (unit->y >> 16) + dy, 0, GUN, 0, NO_OBJECT);
    int32_t damage = 1000 - unit->hit_points;
    free(world);
    free(data);
    return damage;
}

static void test_splash_falloff(void)
{
    EXPECT(splash_on_soldier(0, 0) == 60);
    EXPECT(splash_on_soldier(12, 0) == 30);
    EXPECT(splash_on_soldier(0, -18) == 15);
    EXPECT(splash_on_soldier(10, 10) == 24);     /* d = 14.14: 60 * 9.86 / 24 = 24.6 */
    EXPECT(splash_on_soldier(20, 20) == 0);      /* inside the square, outside the circle */
    EXPECT(splash_on_soldier(24, 0) == 0);
    EXPECT(splash_on_soldier(23, 0) == 2);
}

/* ClosestBuildingTile (0x4853c0): a building is measured from the centre
   of its solid cell nearest to the hit tile, not from its picture. */
static void test_building_splash_from_nearest_solid_cell(void)
{
    GameData *data = make_data();
    BuildingTemplate *b = &data->templates.buildings[TURRET];
    b->footprint = 0x33;
    b->solid_mask = 0x02;    /* only the top right cell of the 2 x 2 is solid */
    b->width_px = 64;
    b->height_px = 64;
    b->primary_weapon = 0xff;
    World *world = make_world(data, 24);
    uint16_t index = building_spawn(world, 1, TURRET, 10, 10, true, true, true);
    Building *building = &side_object(&world->sides[1], index)->as.building;
    combat_damage_tiles(world, 10 * 32 + 16, 11 * 32 + 16, 0, GUN, 0, NO_OBJECT);    /* the bottom left cell */
    EXPECT(building->hit_points == 500);    /* the solid cell lies 32 * sqrt 2 away */
    combat_damage_tiles(world, 11 * 32 + 16, 10 * 32 + 16 + 12, 0, GUN, 0, NO_OBJECT);
    EXPECT(building->hit_points == 470);
    EXPECT(building->attacker_side == 0 && building->attacker_index == NO_OBJECT);
    free(world);
    free(data);
}

/* A worm brought to 0 hit points keeps 1 (0x485c35); the firer is
   credited all the same. */
static void test_worm_survives_damage(void)
{
    GameData *data = make_data();
    data->templates.units[LAUNCHER].special_kind = KIND_SANDWORM;
    data->templates.units[LAUNCHER].hit_points = 10;
    World *world = make_world(data, 24);
    uint16_t worm = unit_spawn(world, 1, LAUNCHER, 8, 8, 8, 8, 0, 0);
    Unit *unit = &side_object(&world->sides[1], worm)->as.unit;
    combat_damage_tiles(world, unit->x >> 16, unit->y >> 16, 0, MISSILE, 0, 7);
    EXPECT(unit->hit_points == 1 && unit->state != UNIT_STATE_DYING);
    EXPECT(world->sides[0].enemy_units_destroyed == 1 && world->sides[1].units_lost == 0);
    EXPECT(unit->attacker_side == 0 && unit->attacker_index == 7);
    free(world);
    free(data);
}

/* A ground burst on a mature bloom sets it off and hurts nothing; an
   immature bloom does not stop the damage. */
static void test_burst_on_bloom(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24);
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 8, 8, 8, 8, 0, 0);
    Unit *unit = &side_object(&world->sides[1], foot)->as.unit;
    int entry = specials_add(world, 8, 8, 100, BLOOM_FIRST_STAGE + 1, 0, 0);
    combat_damage_tiles(world, unit->x >> 16, unit->y >> 16, 0, GUN, 0, NO_OBJECT);
    EXPECT(unit->hit_points == 100 && !world->specials.entries[entry].active);
    entry = specials_add(world, 8, 8, 100, BLOOM_FIRST_STAGE, 0, 0);
    combat_damage_tiles(world, unit->x >> 16, unit->y >> 16, 0, GUN, 0, NO_OBJECT);
    EXPECT(unit->hit_points == 40 && world->specials.entries[entry].active);
    free(world);
    free(data);
}

/* The neutral side turns hostile when the local player hits it, with
   the NeutralBecomeHostile text of the victim's house (0x487ad8). */
static void test_neutral_becomes_hostile(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24);
    world->diplomacy[0][1] = world->diplomacy[1][0] = 2;
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 8, 8, 8, 8, 0, 0);
    Unit *unit = &side_object(&world->sides[1], foot)->as.unit;
    combat_damage_tiles(world, unit->x >> 16, unit->y >> 16, 0, SMALL_GUN, 0, NO_OBJECT);
    EXPECT(world->diplomacy[0][1] == 1 && world->diplomacy[1][0] == 1);
    free(world);
    free(data);
}

/* The sandworm pass of EnemyUnitInRange (0x4a1979): a surfaced hunting
   worm of any side, friendly or not, is found without an explicit range
   and only then. */
static void test_worm_pass(void)
{
    GameData *data = make_data();
    data->templates.units[LAUNCHER].special_kind = KIND_SANDWORM;
    World *world = make_world(data, 24);
    world->diplomacy[0][1] = world->diplomacy[1][0] = 0;
    uint16_t worm = unit_spawn(world, 1, LAUNCHER, 8, 5, 8, 5, 0, 0);
    Unit *unit = &side_object(&world->sides[1], worm)->as.unit;
    unit->state = UNIT_STATE_WORM_HUNT;
    unit->flags &= ~(uint32_t)UNIT_HIDDEN;
    map_cell(&world->map, 8, 5)->flags |= CELL_SANDWORM;    /* as MoveUnit marks a moving worm */
    TargetSearch found;
    EXPECT(combat_find_enemy_unit(world, 0, 5 * 32 + 16, 5 * 32 + 16, 0, GUN, 0xff, true, &found));
    EXPECT(found.index == worm && found.side == 1);
    EXPECT(!combat_find_enemy_unit(world, 0, 5 * 32 + 16, 5 * 32 + 16, 0xc0, GUN, 0xff, true, &found));
    unit->flags |= UNIT_HIDDEN;
    EXPECT(!combat_find_enemy_unit(world, 0, 5 * 32 + 16, 5 * 32 + 16, 0, GUN, 0xff, true, &found));
    free(world);
    free(data);
}

/* ModelAddBullet (0x43e4b7..0x43e650) keeps the target as 16-bit words and
   measures from them: a target 5 pixels left of the map's edge is x 65531,
   the squares wrap in 32 bits, the wrapped negative sum has no root and
   __ftol makes the distance 0, so a gun bullet is refused (its slot leaks)
   and a dropped
   bomb (flag 1) is made standing (no steps, no velocity: the Death Hand's
   bombs at the top edge); a target 39994 pixels away fits the square but
   not distance << 16, so the steps come out negative. */
static void test_bullet_target_words(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24);
    Side *side = &world->sides[0];
    /* the refused bullet's slot was taken first and leaks (0x43e4a8,
       0x43e76f): one record fewer on the free list, none on any list */
    int free_before = side->free_count;
    uint16_t top_before = side->free_stack[side->free_count - 1];
    EXPECT(bullet_spawn(world, 0, GUN, 0, NO_OBJECT, 64, 6, -5, 6, NO_OBJECT, NO_SIDE) == NO_OBJECT);
    EXPECT(side->free_count == free_before - 1 && side_object(side, top_before)->kind == OBJECT_FREE);
    EXPECT(side->lists[OBJECT_BULLET].count == 0);
    uint32_t gun_flags = data->templates.bullets[GUN].flags;
    data->templates.bullets[GUN].flags = BULLET_DROPPED;
    uint16_t bomb = bullet_spawn(world, 0, GUN, 0, NO_OBJECT, 64, 6, 64, -2, NO_OBJECT, NO_SIDE);
    EXPECT(bomb != NO_OBJECT);
    const Bullet *dropped = &side_object(side, bomb)->as.bullet;
    EXPECT(dropped->target_y == 65534 && dropped->steps == 0 && dropped->velocity_x == 0 && dropped->velocity_y == 0);
    data->templates.bullets[GUN].flags = gun_flags;
    uint16_t far = bullet_spawn(world, 0, GUN, 0, NO_OBJECT, 64, 6, 64, 40000, NO_OBJECT, NO_SIDE);
    EXPECT(far != NO_OBJECT);
    const Bullet *bullet = &side_object(side, far)->as.bullet;
    int32_t distance = 40000 - 6;
    /* speed * dy is a 32-bit product too (0x43e64a) */
    EXPECT(bullet->velocity_x == 0 && bullet->velocity_y == (int32_t)((uint32_t)(8 << 16) * (uint32_t)distance) / distance);
    EXPECT(bullet->steps == (int32_t)((uint32_t)distance << 16) / (8 << 16) && bullet->steps < 0);
    free(world);
    free(data);
}

/* The bullet tick (0x4840f0): a straight bullet with N steps lands on tick
   N + 1 without moving that tick, its hit explosion at about height 0
   (the height in pixels passed as 16.16); a homing missile against a
   ground target keeps its 6 pixels (0x484701). The muzzle flash shows
   on the set bits of its pattern (0x486065). */
static void test_bullet_timing_and_heights(void)
{
    GameData *data = make_data();
    data->templates.bullets[GUN].hit_explosion = 0;
    data->templates.explosion_frames[0] = 4;
    World *world = make_world(data, 24);
    Side *side = &world->sides[0];
    uint16_t index = bullet_spawn(world, 0, GUN, 0, NO_OBJECT, 100, 100, 100 + 32, 100, NO_OBJECT, NO_SIDE);
    GameObject *object = side_object(side, index);
    int32_t steps = object->as.bullet.steps;
    EXPECT(steps == 4);    /* 32 pixels at 8 a tick */
    int ticks = 0;
    while (bullet_tick(world, side, object)) ticks++;
    EXPECT(ticks == steps);    /* alive for N ticks, landing on tick N + 1 */
    uint16_t blast = side_first(side, OBJECT_EXPLOSION);
    EXPECT(blast != NO_OBJECT && side_object(side, blast)->as.explosion.height == 6);
    /* a homing missile at a ground unit does not sink */
    uint16_t target = unit_spawn(world, 1, TANK, 12, 3, 12, 3, 0, 0);
    uint16_t missile = bullet_spawn(world, 0, MISSILE, 0, NO_OBJECT, 3 * 32 + 16, 3 * 32 + 16, 12 * 32 + 16, 3 * 32 + 16,
                                    target, 1);
    GameObject *missile_object = side_object(side, missile);
    for (int i = 0; i < 3; i++) EXPECT(bullet_tick(world, side, missile_object));
    EXPECT(missile_object->as.bullet.height == 6 << 16);
    /* ModelAddBullet 0x43e657 / 0x43e6c8: a ballistic homing shell takes
       its fall speed from the single step count; only then are the steps
       doubled */
    uint32_t missile_flags = data->templates.bullets[MISSILE].flags;
    data->templates.bullets[MISSILE].flags = BULLET_BALLISTIC | BULLET_HOMING;
    uint16_t shell = bullet_spawn(world, 0, MISSILE, 0, NO_OBJECT, 100, 200, 100 + 32, 200, NO_OBJECT, NO_SIDE);
    const Bullet *shell_bullet = &side_object(side, shell)->as.bullet;
    int32_t single = (int32_t)((32 << 16) / data->templates.bullets[MISSILE].speed);
    EXPECT(shell_bullet->steps == 2 * single && shell_bullet->vertical_velocity == -((single << 13) >> 1));
    data->templates.bullets[MISSILE].flags = missile_flags;
    /* muzzle flash: pattern 0x05 shows on beats 0 and 2 */
    data->templates.explosion_default_flags[1] = EXPLOSION_MUZZLE_PATTERN;
    data->templates.explosions[1].frame_mask = 0x05;
    uint16_t flash = explosion_spawn(world, 0, 1, 100 << 16, 100 << 16, 0, 0, 0, 0, 0);
    GameObject *flash_object = side_object(side, flash);
    EXPECT(explosion_tick(world, side, flash_object) && !(flash_object->as.explosion.flags & EXPLOSION_MUZZLE_HIDDEN));
    EXPECT(explosion_tick(world, side, flash_object) && (flash_object->as.explosion.flags & EXPLOSION_MUZZLE_HIDDEN));
    EXPECT(explosion_tick(world, side, flash_object) && !(flash_object->as.explosion.flags & EXPLOSION_MUZZLE_HIDDEN));
    for (int i = 3; i < 7; i++) EXPECT(explosion_tick(world, side, flash_object));
    EXPECT(!explosion_tick(world, side, flash_object));
    free(world);
    free(data);
}


/* InRange (0x47f3d0) works on the low 16 bits of every argument, and
   CanUnitAttackTile takes the target cell as a byte. */
static void test_range_test_widths(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24);
    EXPECT(combat_in_range(0x10000, 0, 0, 0, 1));             /* x is 0 in 16 bits */
    EXPECT(combat_in_range(0, 0, 3, 4, 0x10005) && !combat_in_range(0, 0, 3, 4, 0x10004));
    uint16_t tank = unit_spawn(world, 0, TANK, 5, 5, 5, 5, 0, 0);
    GameObject *tank_object = side_object(&world->sides[0], tank);
    EXPECT(unit_can_attack_tile(world, tank_object, 256 + 8, 5, false));    /* cell 264 is cell 8 */
    free(world);
    free(data);
}

/* NewBestBullet (0x486c50): with equal ranges out of reach the primary
   wins (0x486dfe), and a kind-2 target is read as a building whatever
   its slot holds: a unit counts by the building template its low x byte
   names, never as an aircraft. */
static void test_best_bullet_rules(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24);
    data->templates.bullets[MISSILE].range = data->templates.bullets[GUN].range;
    EXPECT(combat_best_bullet(world, GUN, MISSILE, 200 * 200, 0xff, NO_OBJECT, OBJECT_FREE) == GUN);
    EXPECT(combat_best_bullet(world, MISSILE, GUN, 200 * 200, 0xff, NO_OBJECT, OBJECT_FREE) == MISSILE);
    /* in reach, the larger percent * damage wins (armour 0: 60 * 100
       against 120 * 10); a tie goes to the secondary */
    EXPECT(combat_best_bullet(world, MISSILE, GUN, 4 * 4, 0xff, NO_OBJECT, OBJECT_FREE) == GUN);
    data->armour.percent[1][0] = 50;
    EXPECT(combat_best_bullet(world, GUN, MISSILE, 4 * 4, 0xff, NO_OBJECT, OBJECT_FREE) == MISSILE);
    data->armour.percent[1][0] = 10;
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 8, 5, 8, 5, 0, 0);
    Unit *unit = &side_object(&world->sides[1], foot)->as.unit;
    unit->flags |= UNIT_AIR;
    data->templates.bullets[GUN].anti_air = 1;
    /* kind 1: the aircraft asks for the anti-air gun */
    EXPECT(combat_best_bullet(world, MISSILE, GUN, 4 * 4, 1, foot, OBJECT_UNIT) == GUN);
    /* kind 2: no air test; the armour of building template (x & 0xff) */
    data->templates.buildings[TURRET].armour_class = 3;
    data->armour.percent[1][3] = 0;    /* the missile does nothing to class 3 */
    unit->x = (8 * 32 + 16) << 16;     /* low byte 0: building template 0 */
    EXPECT(combat_best_bullet(world, MISSILE, GUN, 4 * 4, 1, foot, OBJECT_BUILDING) == GUN);
    data->armour.percent[1][3] = 100;
    data->armour.percent[0][3] = 0;
    EXPECT(combat_best_bullet(world, GUN, MISSILE, 4 * 4, 1, foot, OBJECT_BUILDING) == MISSILE);
    free(world);
    free(data);
}

/* EnemyBuildingInRange (0x4a1bd0) tests the start cell first, skips
   walls (class 0xe), with class_only takes turrets (class 0x10) only, and
   still answers a dying building. */
static void test_building_search(void)
{
    GameData *data = make_data();
    data->templates.building_count = 2;
    data->templates.buildings[1] = data->templates.buildings[TURRET];
    data->templates.buildings[1].kind = BUILDING_KIND_WALL;
    World *world = make_world(data, 24);
    uint16_t turret = building_spawn(world, 1, TURRET, 10, 10, true, true, true);
    building_spawn(world, 1, 1, 11, 10, true, true, true);
    TargetSearch found;
    EXPECT(combat_find_enemy_building(world, 0, 10 * 32 + 16, 10 * 32 + 16, GUN, 0xff, true, &found));
    EXPECT(found.index == turret && found.x == 10 * 32 + 16 && found.y == 10 * 32 + 16);
    /* from the wall's cell the wall is never answered; the dying turret is */
    side_object(&world->sides[1], turret)->as.building.state = BUILDING_STATE_DYING;
    EXPECT(combat_find_enemy_building(world, 0, 11 * 32 + 16, 10 * 32 + 16, GUN, 0xff, false, &found));
    EXPECT(found.index == turret);
    data->templates.buildings[TURRET].kind = BUILDING_KIND_REFINERY;
    EXPECT(!combat_find_enemy_building(world, 0, 11 * 32 + 16, 10 * 32 + 16, GUN, 0xff, true, &found));
    EXPECT(combat_find_enemy_building(world, 0, 11 * 32 + 16, 10 * 32 + 16, GUN, 0xff, false, &found));
    free(world);
    free(data);
}

/* ShootTarget (0x47deb0): no shot at the unit's own pixel; without a
   turret image (+0x18 == -1) the flash takes the body facing even for a
   unit that aims with its turret. */
static void test_shot_details(void)
{
    GameData *data = make_data();
    data->templates.units[TANK].has_turret = 1;
    data->templates.units[TANK].turret_element = -1;
    data->templates.units[TANK].muzzle_explosion = 1;
    data->templates.explosion_frames[1] = 4;
    World *world = make_world(data, 24);
    Side *side = &world->sides[0];
    uint16_t tank = unit_spawn(world, 0, TANK, 5, 5, 5, 5, 0, 0);
    GameObject *object = side_object(side, tank);
    Unit *unit = &object->as.unit;
    unit->reload_countdown = 0;
    unit_shoot(world, side, object, unit->x / 65536, unit->y / 65536, NO_OBJECT, 0xff, OBJECT_FREE);
    EXPECT(side->lists[OBJECT_BULLET].count == 0 && unit->reload_countdown == 0);
    int target_x = 8 * 32 + 16, target_y = 5 * 32 + 16;
    unit->turret_facing = (uint8_t)facing_towards(unit->x / 65536, unit->y / 65536, target_x, target_y);
    unit->facing = 3;
    unit_shoot(world, side, object, target_x, target_y, NO_OBJECT, 0xff, OBJECT_FREE);
    EXPECT(side->lists[OBJECT_BULLET].count == 1 && side->lists[OBJECT_EXPLOSION].count == 1);
    uint16_t flash = side_first(side, OBJECT_EXPLOSION);
    EXPECT(side_object(side, flash)->as.explosion.frame == 3);
    free(world);
    free(data);
}

/* AttackUnit (0x47ede0) tests the ground range even for an aircraft and
   gives the target up when its next cell is off the map; AttackBuilding
   (0x47eff0) aims at the nearest solid cell by squared distance and sets
   the destination to its own blockTo cell when it fires. */
static void test_attack_decisions(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 24);
    Side *side = &world->sides[0];
    uint16_t tank = unit_spawn(world, 0, TANK, 5, 5, 5, 5, 0, 0);
    GameObject *object = side_object(side, tank);
    Unit *unit = &object->as.unit;
    uint16_t plane = unit_spawn(world, 1, INFANTRY, 8, 5, 8, 5, 0, 0);
    Unit *target = &side_object(&world->sides[1], plane)->as.unit;
    target->flags |= UNIT_AIR;    /* the gun is no anti-air weapon */
    unit->target_side = 1;
    unit->target_index = plane;
    unit->reload_countdown = 0;
    unit->facing = unit->turret_facing = (uint8_t)facing_towards(unit->x / 65536, unit->y / 65536, target->x / 65536,
                                                                 target->y / 65536);
    EXPECT(combat_unit_attack_unit(world, side, object));
    EXPECT(side->lists[OBJECT_BULLET].count == 1 && unit->reload_countdown != 0);
    target->next_tile_x = 30;    /* off the 24-cell map: gone */
    EXPECT(!combat_unit_attack_unit(world, side, object));
    free(world);
    free(data);

    data = make_data();
    data->templates.buildings[TURRET].solid_mask = 0x33;    /* 2 x 2 */
    data->templates.buildings[TURRET].height_px = 64;
    world = make_world(data, 24);
    side = &world->sides[0];
    uint16_t building = building_spawn(world, 1, TURRET, 10, 10, true, true, true);
    tank = unit_spawn(world, 0, TANK, 13, 11, 13, 11, 0, 0);
    object = side_object(side, tank);
    unit = &object->as.unit;
    unit->target_side = 1;
    unit->target_index = building;
    unit->reload_countdown = 0;
    int cell_x = -1, cell_y = -1;
    EXPECT(unit_can_attack_building(world, object, &side_object(&world->sides[1], building)->as.building, &cell_x, &cell_y));
    EXPECT(cell_x == 11 && cell_y == 11);
    unit->next_tile_x = 13;
    unit->next_tile_y = 12;
    unit->facing = unit->turret_facing = (uint8_t)facing_towards(unit->x / 65536, unit->y / 65536, 11 * 32 + 16, 11 * 32 + 16);
    EXPECT(combat_unit_attack_building(world, side, object));
    EXPECT(side->lists[OBJECT_BULLET].count == 1 && unit->destination_x == 13 && unit->destination_y == 12);
    free(world);
    free(data);
}

/* The building shot (0x47e330) picks its bullet for its own stored target
   with kind 2, and BuildingAutoTarget (0x47ea70) stores a new target only
   after that shot. */
static void test_building_shot_target(void)
{
    GameData *data = make_data();
    data->templates.buildings[TURRET].secondary_weapon = MISSILE;
    data->templates.buildings[TURRET].needs_power = 0;
    data->templates.bullets[MISSILE].range = data->templates.bullets[GUN].range;
    data->templates.bullets[MISSILE].flags = 0;
    data->templates.buildings[TURRET].armour_class = 3;
    data->armour.percent[0][3] = 0;    /* against template 0's armour the gun is useless */
    World *world = make_world(data, 24);
    Side *side = &world->sides[0];
    uint16_t turret = building_spawn(world, 0, TURRET, 10, 10, true, true, true);
    GameObject *object = side_object(side, turret);
    Building *building = &object->as.building;
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 12, 10, 12, 10, 0, 0);
    Unit *unit = &side_object(&world->sides[1], foot)->as.unit;
    building->turret_facing = (uint8_t)facing_towards(10 * 32 + 16, 10 * 32 + 16, unit->x / 65536, unit->y / 65536);
    building->reload_countdown = 0;
    /* no stored target yet: armour 0, the gun's 60 * 100 beats the
       missile's 120 * 10 */
    EXPECT(combat_building_auto_target(world, side, object));
    EXPECT(building->target_index == foot && building->target_side == 1);
    uint16_t first = side_first(side, OBJECT_BULLET);
    EXPECT(first != NO_OBJECT && side_object(side, first)->as.bullet.type == GUN);
    /* now the stored unit counts as building template 0 (armour 3), where
       the gun does nothing */
    building->reload_countdown = 0;
    EXPECT(combat_building_attack_unit(world, side, object));
    bool missile = false;
    for (uint16_t i = side_first(side, OBJECT_BULLET); i != NO_OBJECT; i = side_object(side, i)->next) {
        if (side_object(side, i)->as.bullet.type == MISSILE) missile = true;
    }
    EXPECT(missile);
    free(world);
    free(data);
}

/* RemoveSideObjects (0x4575d0): buildings go to the dying state with the
   no-survivor bit, units die except sandworms, the side is unused; a
   DamageTiles burst still reaches the removed side's worm, and kills are
   counted by victim side and template. */
static void test_remove_side(void)
{
    GameData *data = make_data();
    data->templates.units[FREMEN].special_kind = KIND_SANDWORM;
    data->templates.units[FREMEN].infantry = 0;
    World *world = make_world(data, 24);
    uint16_t turret = building_spawn(world, 1, TURRET, 10, 10, true, true, true);
    uint16_t foot = unit_spawn(world, 1, INFANTRY, 5, 5, 5, 5, 0, 0);
    uint16_t worm = unit_spawn(world, 1, FREMEN, 15, 15, 15, 15, 0, 0);
    combat_remove_side_objects(world, 1);
    Side *side = &world->sides[1];
    EXPECT(!side->active);
    const Building *building = &side_object(side, turret)->as.building;
    EXPECT(building->state == BUILDING_STATE_DYING && (building->flags & BUILDING_NO_SURVIVORS));
    EXPECT(side_object(side, foot)->as.unit.state == UNIT_STATE_DYING);
    Unit *sandworm = &side_object(side, worm)->as.unit;
    EXPECT(sandworm->state != UNIT_STATE_DYING);
    int32_t before = sandworm->hit_points;
    combat_damage_tiles(world, 15 * 32 + 16, 15 * 32 + 16, 0, GUN, 0, NO_OBJECT);
    EXPECT(sandworm->hit_points < before);
    unit_spawn(world, 2, INFANTRY, 3, 12, 3, 12, 0, 0);
    data->templates.bullets[GUN].damage = 1000;
    combat_damage_tiles(world, 3 * 32 + 16, 12 * 32 + 16, 0, GUN, 0, 7);
    EXPECT(world->sides[0].units_killed_per_victim[2 + INFANTRY * SIDE_COUNT] == 1);
    free(world);
    free(data);
}

/* KillUnit (0x485030) places its explosions on whole pixels; an
   explosion that ends resets its frame (0x4860dc); DestroyBuilding
   (0x484c70) runs again on a dying building and restarts its countdown. */
static void test_whole_pixel_explosions(void)
{
    GameData *data = make_data();
    data->templates.units[TANK].death_explosion = 2;
    data->templates.special_ids[58] = 3;    /* EX_WHITEN1 */
    data->templates.explosion_frames[2] = 2;
    data->templates.explosion_frames[3] = 2;
    World *world = make_world(data, 24);
    Side *side = &world->sides[0];
    uint16_t tank = unit_spawn(world, 0, TANK, 5, 5, 5, 5, 0, 0);
    Unit *unit = &side_object(side, tank)->as.unit;
    unit->x += 0x8000;    /* half a pixel */
    unit_kill(world, 0, tank);
    EXPECT(side->lists[OBJECT_EXPLOSION].count == 2);
    for (uint16_t i = side_first(side, OBJECT_EXPLOSION); i != NO_OBJECT; i = side_object(side, i)->next) {
        EXPECT((side_object(side, i)->as.explosion.x & 0xffff) == 0);
    }
    GameObject *flash = side_object(side, side_first(side, OBJECT_EXPLOSION));
    int ticks = 0;
    while (explosion_tick(world, side, flash) && ticks < 20) ticks++;
    EXPECT(flash->as.explosion.frame == 0 && ticks < 20);
    data->templates.buildings[TURRET].death_explosion = 2;
    uint16_t turret = building_spawn(world, 0, TURRET, 10, 10, true, true, true);
    Building *building = &side_object(side, turret)->as.building;
    building_destroy(world, 0, turret, false);
    int count = side->lists[OBJECT_EXPLOSION].count;
    building->death_countdown = 3;
    building_destroy(world, 0, turret, false);
    EXPECT(side->lists[OBJECT_EXPLOSION].count > count && building->death_countdown == 30);
    free(world);
    free(data);
}

/* ModelAddUnit 0x43d5b4: a Death Hand enters state 7 through SetUnitState,
   which marks the state as fresh (flag bit 31, 0x486130). */
static void test_death_hand_start_state(void)
{
    GameData *data = make_data();
    data->templates.units[TANK].special_kind = KIND_DEATH_HAND;
    World *world = make_world(data, 16);
    uint16_t index = unit_spawn(world, 0, TANK, 4, 4, 4, 4, 0, 0);
    const Unit *unit = &side_object(&world->sides[0], index)->as.unit;
    EXPECT(unit->state == UNIT_STATE_TRAVEL && (unit->flags & UNIT_FRESH_STATE) && (unit->flags & UNIT_AIR));
    EXPECT(unit->destination_x == 8 && unit->destination_y == 8);
    free(world);
    free(data);
}

/* UnitAtPoint 0x4a1e70: the side output. A cell without occupant bits
   and a vehicle cell without a match answer 0xff (0x4a2091); a skipped
   cloaked vehicle (0x4a1f82) and an infantry cell without a match
   (0x4a2072) keep the cell's side. */
static void test_unit_at_point_side(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    int side = 0;
    EXPECT(combat_unit_on_tile(world, 2 * 32, 2 * 32, false, &side) == NULL && side == NO_SIDE);
    map_cell(&world->map, 2, 2)->flags |= CELL_VEHICLE_OR_BUILDING | 3u;
    EXPECT(combat_unit_on_tile(world, 2 * 32, 2 * 32, false, &side) == NULL && side == NO_SIDE);
    map_cell(&world->map, 2, 2)->flags = 0x20u | 3u;    /* an infantry slot of side 3, nobody there */
    EXPECT(combat_unit_on_tile(world, 2 * 32, 2 * 32, false, &side) == NULL && side == 3);
    uint16_t tank = unit_spawn(world, 4, TANK, 6, 6, 6, 6, 0, 0);
    EXPECT(combat_unit_on_tile(world, 6 * 32, 6 * 32, true, &side) == side_object(&world->sides[4], tank) && side == 4);
    side_object(&world->sides[4], tank)->as.unit.flags |= UNIT_HIDDEN;
    EXPECT(combat_unit_on_tile(world, 6 * 32, 6 * 32, true, &side) == NULL && side == 4);
    free(world);
    free(data);
}

int main(void)
{
    test_bullet_target_words();
    test_unit_at_point_side();
    test_death_hand_start_state();
    test_weapon_choice_and_range();
    test_fire_and_damage();
    test_turret();
    test_building_muzzle_uses_full_width();
    test_shot_from_shroud();
    test_homing_missile();
    test_bullet_direction_frames();
    test_crush_and_cloak();
    test_ground_wear();
    test_splash_falloff();
    test_building_splash_from_nearest_solid_cell();
    test_worm_survives_damage();
    test_burst_on_bloom();
    test_neutral_becomes_hostile();
    test_worm_pass();
    test_bullet_timing_and_heights();
    test_range_test_widths();
    test_best_bullet_rules();
    test_building_search();
    test_shot_details();
    test_attack_decisions();
    test_building_shot_target();
    test_remove_side();
    test_whole_pixel_explosions();
    return 0;
}
