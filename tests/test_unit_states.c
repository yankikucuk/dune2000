/* UpdateUnit and its helpers checked against the engine-spec-v2
   transcription of area 3 (docs/coverage-v2/units.md): one test per
   behaviour that the comparison changed. Synthetic templates only. */
#include "core/building.h"
#include "core/combat.h"
#include "core/orders.h"
#include "core/side.h"
#include "core/specials.h"
#include "core/transport.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

#define TRIKE 0
#define INFANTRY 1
#define HARVESTER 2
#define CARRYALL 3
#define DEATH_HAND 4
#define BIRD 5
#define REFINERY_TEMPLATE 0

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 6;
    t->units[TRIKE].hit_points = 100;
    t->units[TRIKE].speed = 4 << 16;
    t->units[TRIKE].primary_weapon = 0xff;
    t->units[TRIKE].secondary_weapon = 0xff;
    t->units[TRIKE].turret_element = -1;
    t->units[INFANTRY] = t->units[TRIKE];
    t->units[INFANTRY].infantry = 1;
    t->units[INFANTRY].body_turn_delay = 3;
    t->units[HARVESTER] = t->units[TRIKE];
    t->units[HARVESTER].special_kind = KIND_HARVESTER;
    t->units[CARRYALL] = t->units[TRIKE];
    t->units[CARRYALL].special_kind = KIND_CARRYALL;
    t->units[DEATH_HAND] = t->units[TRIKE];
    t->units[DEATH_HAND].special_kind = KIND_DEATH_HAND;
    t->units[DEATH_HAND].death_explosion = 0xff;
    t->units[BIRD] = t->units[TRIKE];
    t->units[BIRD].special_kind = KIND_BIRD;
    for (int i = 0; i < 6; i++) {
        for (int f = 0; f < 32; f++) t->units[i].facing_frame[f] = (uint8_t)f;
    }
    t->building_count = 1;
    t->buildings[REFINERY_TEMPLATE].kind = 4;
    t->buildings[REFINERY_TEMPLATE].exit_x = 1;
    t->buildings[REFINERY_TEMPLATE].exit_y = 2;
    t->buildings[REFINERY_TEMPLATE].height_px = 64;
    t->buildings[REFINERY_TEMPLATE].rate_of_fire = 9;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    return data;
}

static World *make_world(GameData *data, int size)
{
    World *world = calloc(1, sizeof *world);
    world_init(world, data, 7);
    world->map.width = size;
    world->map.height = size;
    for (int i = 0; i < size * size; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
    }
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    return world;
}

static GameObject *spawn(World *world, int side, int template_index, int x, int y)
{
    uint16_t index = unit_spawn(world, side, template_index, x, y, x, y, 0, 0);
    EXPECT(index != NO_OBJECT);
    return side_object(&world->sides[side], index);
}

/* State 33 (0x481102): +0x29 counts down one per tick, then state 2. */
static void test_wait_state_counts_down(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 8);
    GameObject *object = spawn(world, 0, TRIKE, 3, 3);
    Unit *unit = &object->as.unit;
    unit->state = UNIT_STATE_WAIT;
    unit->cargo = 2;
    unit_update(world, &world->sides[0], object);
    EXPECT(unit->state == UNIT_STATE_WAIT && unit->cargo == 1);
    unit_update(world, &world->sides[0], object);
    EXPECT(unit->state == UNIT_STATE_WAIT && unit->cargo == 0);
    unit_update(world, &world->sides[0], object);
    EXPECT(unit->state == UNIT_STATE_IDLE);
    free(world);
    free(data);
}

/* AnimateInfantry 0x47c4b3: the fidget draw r of 0 or 1 picks sequence
   14 + r (not "current + 14"); a soldier facing below 8 turns with
   TurnBodyToward (0x47d7d0), which keeps the animation and reloads the
   body turn delay. */
static void test_infantry_fidget(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 8);
    GameObject *object = spawn(world, 0, INFANTRY, 3, 3);
    Unit *unit = &object->as.unit;
    /* a seed whose first draw is 1 modulo 400 */
    uint32_t seed = 0;
    for (;; seed++) {
        Rng probe = {seed};
        if (rng_next(&probe) % 400 == 1) break;
    }
    unit->facing = 12;
    unit->animation_id = 0;
    unit->animation_frame = 0;
    unit->countdown = 2;
    unit->ticks_since_hit = 0xff;
    unit->prone = 0;
    world->rng.seed = seed;
    unit->state = UNIT_STATE_WAIT;
    unit->cargo = 5;
    unit_update(world, &world->sides[0], object);
    EXPECT(unit->animation_id == 15 && unit->animation_frame == 22);
    /* facing 2: one counter-clockwise step towards 8 is clockwise here,
       the delay is reloaded from the template and the frame restarts */
    unit->facing = 2;
    unit->animation_id = 0;
    unit->animation_frame = 0;
    unit->countdown = 2;
    unit->body_turn_countdown = 0;
    world->rng.seed = seed;
    unit_update(world, &world->sides[0], object);
    EXPECT(unit->facing == 3 && unit->body_turn_countdown == 3 && unit->animation_id == 0 && unit->animation_frame == 0);
    free(world);
    free(data);
}

/* UpdateCloak 0x487850 with StartCloak 0x4877c0: a unit whose cloak
   permission is gone while its fade still runs does not cloak again when
   the fade ends. */
static void test_cloak_needs_permission(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 8);
    GameObject *object = spawn(world, 0, TRIKE, 3, 3);
    Unit *unit = &object->as.unit;
    unit->flags &= ~(uint32_t)(UNIT_CAN_CLOAK | UNIT_HIDDEN);
    unit->cloak_timer = 1;
    unit->ticks_since_hit = 0xff;
    unit->ticks_since_shot = 0xff;
    unit_cloak_tick(world, 0, unit, unit->tile_x, unit->tile_y);
    EXPECT(!(unit->flags & UNIT_HIDDEN) && unit->cloak_timer == 0);
    /* with the permission the same tick cloaks it and starts the fade */
    unit->flags |= UNIT_CAN_CLOAK;
    unit->cloak_timer = 1;
    unit_cloak_tick(world, 0, unit, unit->tile_x, unit->tile_y);
    EXPECT((unit->flags & UNIT_HIDDEN) && unit->cloak_timer == 22);
    free(world);
    free(data);
}

/* State 8 at 0x48137f..0x4813b1: a refused straight move sets state 2 and
   the standing test sets it again, so a state restored from +0x14 by the
   first call is replaced by state 2 by the second. */
static void test_move_to_tile_sets_end_state_twice(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 8);
    GameObject *object = spawn(world, 0, TRIKE, 3, 3);
    Unit *unit = &object->as.unit;
    EXPECT(unit_set_state(world, object, UNIT_STATE_MOVE_TO_TILE));
    unit->previous_state = UNIT_STATE_TRAVEL;
    unit->destination_x = 3;
    unit->destination_y = 3;
    unit_update(world, &world->sides[0], object);
    EXPECT(unit->state == UNIT_STATE_IDLE && unit->previous_state == 1);
    free(world);
    free(data);
}

/* 0x4a2a80: the refinery choice counts in each refinery's +0x37 byte. */
static void test_least_used_refinery_counts_in_record(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 12);
    Side *side = &world->sides[0];
    uint16_t first = side_allocate(side, OBJECT_BUILDING);
    uint16_t second = side_allocate(side, OBJECT_BUILDING);
    side_object(side, first)->as.building.template_index = REFINERY_TEMPLATE;
    side_object(side, second)->as.building.template_index = REFINERY_TEMPLATE;
    side_object(side, first)->as.building.reload_countdown = 77;
    GameObject *a = spawn(world, 0, HARVESTER, 2, 2);
    GameObject *b = spawn(world, 0, HARVESTER, 4, 4);
    GameObject *c = spawn(world, 0, HARVESTER, 6, 6);
    /* the list is walked from its head, the newest record first */
    uint16_t head = side_first(side, OBJECT_BUILDING);
    uint16_t other = head == first ? second : first;
    EXPECT(a->as.unit.refinery_index == head && b->as.unit.refinery_index == other && c->as.unit.refinery_index == head);
    EXPECT(side_object(side, head)->as.building.reload_countdown == 1
           && side_object(side, other)->as.building.reload_countdown == 1);
    free(world);
    free(data);
}

/* A carryall takes the request's saved state into +0x26 when it accepts
   the job (0x48060d) and gives that byte to its passenger at the drop
   (0x480b26), whatever the request holds by then. */
static void test_carryall_drop_state_from_target_side(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 12);
    Side *side = &world->sides[0];
    side->live_carryalls = 1;
    side->request_count = 1;
    GameObject *carrier = spawn(world, 0, CARRYALL, 2, 2);
    GameObject *tank = spawn(world, 0, TRIKE, 6, 6);
    tank->as.unit.destination_x = 9;
    tank->as.unit.destination_y = 9;
    /* the opponent's airlift (0x402c7f) books byte 1 and leaves the unit's
       state alone (rig, O9V1 tick 1466) */
    tank->as.unit.state = UNIT_STATE_TRAVEL;
    EXPECT(transport_request(world, side, tank, UNIT_STATE_TRAVEL, TRANSPORT_KIND_AIRLIFT));
    EXPECT(side->requests[0].kind == 1 && tank->as.unit.state == UNIT_STATE_TRAVEL);
    Unit *unit = &carrier->as.unit;
    EXPECT(!transport_carryall_idle(world, side, carrier));
    EXPECT(unit->target_side == UNIT_STATE_TRAVEL && unit->state == UNIT_STATE_TRAVEL);
    /* loaded over the drop cell at landing height */
    side->requests[0].saved_state = UNIT_STATE_IDLE;
    unit->flags |= UNIT_CARRIED;
    tank->as.unit.flags |= UNIT_CARRIED;
    tank->as.unit.state = 19;
    unit->altitude = 10 << 16;
    unit->tile_x = unit->next_tile_x = unit->destination_x = 5;
    unit->tile_y = unit->next_tile_y = unit->destination_y = 5;
    unit->state = UNIT_STATE_CARRYALL_JOB;
    transport_carryall_job(world, side, carrier);
    EXPECT(tank->as.unit.state == UNIT_STATE_TRAVEL && side->requests[0].status == REQUEST_FREE);
    free(world);
    free(data);
}

/* ModelAddUnit 0x43d5a5 puts the Death Hand in state 7 through
   SetUnitState (bit 31 set); FlyDeathHandMissile 0x47d1c1 draws its 40
   bombs' three random numbers even without a primary weapon. */
static void test_death_hand_spawn_and_burst(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    GameObject *object = spawn(world, 0, DEATH_HAND, 3, 3);
    Unit *unit = &object->as.unit;
    EXPECT(unit->state == UNIT_STATE_TRAVEL && (unit->flags & UNIT_FRESH_STATE) && unit->cargo == 8);
    unit->flags &= ~(uint32_t)UNIT_NOT_DRAWN;
    unit->facing = 16;
    unit->destination_y = 4;
    unit->y = (5 * 32) << 16;
    uint32_t seed = 12345;
    world->rng.seed = seed;
    unit_update(world, &world->sides[0], object);
    Rng expected = {seed};
    for (int i = 0; i < 120; i++) rng_next(&expected);
    EXPECT(unit->state == UNIT_STATE_DYING && world->rng.seed == expected.seed);
    free(world);
    free(data);
}

/* ModelAddUnit 0x43d7b3: a bird (class 15) marks its first cell like a
   vehicle; only classes 2, 8, 9, 10 and 5 leave the cell alone. */
static void test_bird_marks_its_cell(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 8);
    GameObject *object = spawn(world, 2, BIRD, 4, 5);
    EXPECT(object->as.unit.flags & UNIT_AIR);
    uint32_t flags = map_cell(&world->map, 4, 5)->flags;
    EXPECT((flags & CELL_VEHICLE_OR_BUILDING) && (flags & 7) == 2);
    free(world);
    free(data);
}

/* State 31 at 0x483630: EX_DEVDEATH is added at the whole pixel
   (0x43e820 takes 16-bit pixels), not at the 16.16 position. */
static void test_self_destruct_explosion_at_whole_pixel(void)
{
    GameData *data = make_data();
    data->templates.special_ids[84] = 3;
    World *world = make_world(data, 8);
    GameObject *object = spawn(world, 0, TRIKE, 3, 3);
    Unit *unit = &object->as.unit;
    unit->state = UNIT_STATE_SELF_DESTRUCT;
    unit->cargo = 0;
    unit->x += 0x8000;
    unit_update(world, &world->sides[0], object);
    EXPECT(unit->state == UNIT_STATE_DYING);
    Side *side = &world->sides[0];
    uint16_t blast = side_first(side, OBJECT_EXPLOSION);
    EXPECT(blast != NO_OBJECT);
    const Explosion *explosion = &side_object(side, blast)->as.explosion;
    EXPECT(explosion->type == 3 && explosion->x == (3 * 32 + 16) << 16 && explosion->y == (3 * 32 + 16) << 16);
    free(world);
    free(data);
}

/* UpdateCratesAndBlooms 0x43671f: a type-6 crate does not count
   against the crate limit, so a new crate is spawned next to it. */
static void test_type_six_crate_not_counted(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 8);
    for (int i = 0; i < 64; i++) map_cell(&world->map, i % 8, i / 8)->flags |= 0x6000u;
    world->crate_limit = 1;
    EXPECT(specials_add(world, 1, 1, 100, CRATE_UNSUPPORTED, 0, 0) == 0);
    specials_tick(world);
    EXPECT(world->specials.entries[1].active && world->specials.entries[0].timer == 99);
    free(world);
    free(data);
}

static Order unit_list_order(int type, int side, uint16_t unit)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = (uint8_t)side;
    order.target_index = NO_OBJECT;
    order.count = 1;
    order.list[0] = (int16_t)unit;
    return order;
}

/* Orders 23 and 24 (0x43f384, 0x43f86c): the fields are written only
   after SetUnitState accepts, with +0x14 = 1; the guard point is the next
   tile (blockTo). Order 27 (0x43fae8): a neutral pair (2) is made hostile
   both ways. */
static void test_unit_orders_after_acceptance(void)
{
    GameData *data = make_data();
    data->templates.units[TRIKE].primary_weapon = 0;
    World *world = make_world(data, 8);
    GameObject *tank = spawn(world, 0, TRIKE, 3, 3);
    tank->as.unit.next_tile_x = 4;
    Order guard = unit_list_order(ORDER_GUARD, 0, tank->index);
    order_execute(world, &guard);
    EXPECT(tank->as.unit.state == UNIT_STATE_HUNT && tank->as.unit.previous_state == 1);
    EXPECT(tank->as.unit.saved_destination_x == 4 && tank->as.unit.saved_destination_y == 3);
    GameObject *harvester = spawn(world, 0, HARVESTER, 5, 5);
    harvester->as.unit.state = UNIT_STATE_UNLOAD;    /* refuses state 13 */
    harvester->as.unit.refinery_index = 7;
    Order home = unit_list_order(ORDER_HARVESTER_TO_REFINERY, 0, harvester->index);
    home.target_index = 9;
    order_execute(world, &home);
    EXPECT(harvester->as.unit.refinery_index == 7);
    world->diplomacy[0][2] = world->diplomacy[2][0] = 2;
    Order ally = unit_list_order(ORDER_ALLY, 0, 2);
    order_execute(world, &ally);
    EXPECT(world->diplomacy[0][2] == 1 && world->diplomacy[2][0] == 1);
    free(world);
    free(data);
}

int main(void)
{
    test_unit_orders_after_acceptance();
    test_type_six_crate_not_counted();
    test_self_destruct_explosion_at_whole_pixel();
    test_death_hand_spawn_and_burst();
    test_bird_marks_its_cell();
    test_wait_state_counts_down();
    test_infantry_fidget();
    test_cloak_needs_permission();
    test_move_to_tile_sets_end_state_twice();
    test_least_used_refinery_counts_in_record();
    test_carryall_drop_state_from_target_side();
    return 0;
}
