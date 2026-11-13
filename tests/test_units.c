/* Unit milestone: creation, state rules, turning, passability, routes,
   movement and harvesting (spec 7.1, 10). */
#include "core/movement.h"
#include "core/route_finder.h"
#include "core/shroud.h"
#include "core/building.h"
#include "core/unit.h"
#include "core/world.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

#define TRIKE 0
#define INFANTRY 1
#define HARVESTER 2
#define REFINERY_TEMPLATE 0
#define INFANTRY_SLOTS_FOR_TEST 0x3e0u

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 3;
    t->units[TRIKE].hit_points = 100;
    t->units[TRIKE].speed = 4 << 16;          /* four pixels per tick */
    t->units[TRIKE].body_turn_delay = 0;
    t->units[TRIKE].primary_weapon = 0xff;
    t->units[TRIKE].sight_range = 2;
    t->units[TRIKE].body_element = 0;
    t->units[TRIKE].turret_element = -1;
    t->units[INFANTRY] = t->units[TRIKE];
    t->units[INFANTRY].infantry = 1;
    t->units[INFANTRY].speed = 1 << 16;
    t->units[HARVESTER] = t->units[TRIKE];
    t->units[HARVESTER].special_kind = KIND_HARVESTER;
    t->units[HARVESTER].speed = 2 << 16;
    for (int i = 0; i < 3; i++) {
        for (int f = 0; f < 32; f++) t->units[i].facing_frame[f] = (uint8_t)f;
    }
    t->building_count = 1;
    t->buildings[REFINERY_TEMPLATE].kind = 4;
    t->buildings[REFINERY_TEMPLATE].exit_x = 1;
    t->buildings[REFINERY_TEMPLATE].exit_y = 2;
    t->buildings[REFINERY_TEMPLATE].height_px = 64;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    data->speed.factor[1][0] = 0.5f;
    data->vars.harvest_load_spice_delay = 2;
    data->vars.harvest_unload_delay = 1;
    data->vars.harvest_blob_value = 100;
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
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
    world_init(world, data, 7);
    world->map.width = size;
    world->map.height = size;
    for (int i = 0; i < size * size; i++) {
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

static void test_spawn_and_state(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    uint16_t index = unit_spawn(world, 0, TRIKE, 3, 4, 3, 4, 0, 0);
    EXPECT(index == 999);
    GameObject *object = side_object(&world->sides[0], index);
    Unit *unit = &object->as.unit;
    EXPECT(unit->state == UNIT_STATE_IDLE && unit->hit_points == 100 && unit->tile_x == 3 && unit->tile_y == 4);
    EXPECT((unit->x >> 16) == 3 * 32 + 16 && unit->target_index == NO_OBJECT && unit->refinery_index == NO_OBJECT);
    const MapCell *cell = map_cell(&world->map, 3, 4);
    EXPECT((cell->flags & CELL_VEHICLE_OR_BUILDING) && (cell->flags & 7) == 0);
    EXPECT(world->sides[0].live_units_per_template[TRIKE] == 1 && world->sides[0].units_created == 1);
    /* unarmed: hunt refused; dying accepts nothing afterwards */
    EXPECT(!unit_set_state(world, object, UNIT_STATE_HUNT));
    EXPECT(unit_set_state(world, object, UNIT_STATE_STEP_ASIDE) && unit->previous_state == UNIT_STATE_IDLE);
    EXPECT(unit_set_state(world, object, UNIT_STATE_IDLE) && unit->state == UNIT_STATE_IDLE && unit->previous_state == 1);
    EXPECT(unit_set_state(world, object, UNIT_STATE_DYING) && !unit_set_state(world, object, UNIT_STATE_IDLE));
    /* infantry take slot 4 first and share the tile */
    uint16_t a = unit_spawn(world, 1, INFANTRY, 5, 5, 5, 5, 0, 0);
    uint16_t b = unit_spawn(world, 1, INFANTRY, 5, 5, 5, 5, 0, 0);
    EXPECT(a != NO_OBJECT && b != NO_OBJECT);
    EXPECT(side_object(&world->sides[1], a)->as.unit.slot_current == 4 && side_object(&world->sides[1], b)->as.unit.slot_current == 3);
    EXPECT((map_cell(&world->map, 5, 5)->flags & 0x3e0) == 0x300 && (map_cell(&world->map, 5, 5)->flags & 7) == 1);
    free(world);
    free(data);
}

/* ModelAddUnit's infantry branch (0x43d813 .. 0x43d956): each soldier on a
   tile takes the next free sub-slot (4, 3, 2, 1, 0) and moves from the
   tile centre to that slot's pixel position (table 0x4c63a8); a sixth
   soldier on a full tile gets slot 0, no offset and no cell write. */
static void test_infantry_spawn_sub_slots(void)
{
    static const int SLOT_X[5] = {16, 23, 23, 7, 7};
    static const int SLOT_Y[5] = {21, 14, 26, 26, 14};
    GameData *data = make_data();
    World *world = make_world(data, 16);
    Side *side = &world->sides[1];
    for (int n = 0; n < 5; n++) {
        uint16_t index = unit_spawn(world, 1, INFANTRY, 6, 7, 6, 7, 0, 0);
        EXPECT(index != NO_OBJECT);
        const Unit *unit = &side_object(side, index)->as.unit;
        int slot = 4 - n;
        EXPECT(unit->slot_current == slot && unit->slot_next == slot);
        EXPECT((unit->x >> 16) == 6 * 32 + SLOT_X[slot] && (unit->y >> 16) == 7 * 32 + SLOT_Y[slot]);
    }
    /* the first soldier sits at (-9, -2) px from the centre, the second at (-9, +10) */
    uint32_t full = map_cell(&world->map, 6, 7)->flags;
    EXPECT((full & 0x3e0) == 0x3e0 && (full & 7) == 1 && ((full >> CELL_INFANTRY_SIDE_SHIFT) & 7) == 1);
    uint16_t extra = unit_spawn(world, 2, INFANTRY, 6, 7, 6, 7, 0, 0);
    EXPECT(extra != NO_OBJECT);
    const Unit *unit = &side_object(&world->sides[2], extra)->as.unit;
    EXPECT(unit->slot_current == 0 && (unit->x >> 16) == 6 * 32 + 16 && (unit->y >> 16) == 7 * 32 + 16);
    EXPECT(map_cell(&world->map, 6, 7)->flags == full);    /* "Couldn't find free slot for bloke": untouched */
    /* the infantry side bits 25..27 are replaced, not merged */
    map_cell(&world->map, 9, 9)->flags |= 5u << CELL_INFANTRY_SIDE_SHIFT;
    EXPECT(unit_spawn(world, 2, INFANTRY, 9, 9, 9, 9, 0, 0) != NO_OBJECT);
    EXPECT(((map_cell(&world->map, 9, 9)->flags >> CELL_INFANTRY_SIDE_SHIFT) & 7) == 2);
    free(world);
    free(data);
}

/* 0x43d354 .. 0x43d374: a ground unit is not added on another side's
   building cell; its own side's building cell is fine. */
static void test_spawn_refused_on_foreign_building(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    MapCell *cell = map_cell(&world->map, 4, 4);
    cell->flags = (cell->flags & ~7u) | CELL_BUILDING | 2u;    /* a building cell of side 2 */
    EXPECT(unit_spawn(world, 1, INFANTRY, 4, 4, 4, 4, 0, 0) == NO_OBJECT);
    EXPECT(unit_spawn(world, 1, TRIKE, 4, 4, 4, 4, 0, 0) == NO_OBJECT);
    EXPECT(world->sides[1].units_created == 0 && world->sides[1].lists[OBJECT_UNIT].count == 0);
    EXPECT(unit_spawn(world, 2, INFANTRY, 4, 4, 4, 4, 0, 0) != NO_OBJECT);
    free(world);
    free(data);
}

static void test_turning(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 8);
    uint16_t index = unit_spawn(world, 0, TRIKE, 1, 1, 1, 1, 0, 0);
    Unit *unit = &side_object(&world->sides[0], index)->as.unit;
    unit->facing = 2;
    EXPECT(unit_turn_body(world, unit, 30) && unit->facing == 1);   /* shortest way round */
    EXPECT(unit_turn_body(world, unit, 30) && unit->facing == 0);
    EXPECT(unit_turn_body(world, unit, 30) && unit->facing == 31);
    unit->facing = 10;
    EXPECT(unit_turn_body(world, unit, 20) && unit->facing == 11);
    EXPECT(!unit_turn_body(world, unit, 11));
    free(world);
    free(data);
}

static void test_passability(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 8);
    uint16_t trike = unit_spawn(world, 0, TRIKE, 1, 1, 1, 1, 0, 0);
    uint16_t foot = unit_spawn(world, 0, INFANTRY, 2, 2, 2, 2, 0, 0);
    const GameObject *trike_object = side_object(&world->sides[0], trike);
    const GameObject *foot_object = side_object(&world->sides[0], foot);
    EXPECT(!can_unit_use_square(world, -1, 0, trike_object, 0, ROUTE_STRICT));
    EXPECT(can_unit_use_square(world, 3, 3, trike_object, 0, ROUTE_STRICT));
    block_cell(world, 3, 3);
    EXPECT(!can_unit_use_square(world, 3, 3, trike_object, 0, ROUTE_STRICT));
    EXPECT(!can_unit_use_square(world, 1, 1, foot_object, 0, ROUTE_STRICT));     /* vehicle present */
    EXPECT(!can_unit_use_square(world, 2, 2, trike_object, 0, ROUTE_STRICT));    /* own infantry, no crusher */
    EXPECT(can_unit_use_square(world, 2, 2, foot_object, 0, ROUTE_STRICT));      /* a free slot remains */
    EXPECT(can_unit_use_square(world, 2, 2, trike_object, 0, ROUTE_ATTACK_MOVE));
    EXPECT(free_infantry_slot_mask(0x3e0) == 0 && free_infantry_slot_mask(0x200) == 0x100);
    free(world);
    free(data);
}

static void test_route_and_move(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    /* a wall from (6,0) to (6,12) forces a detour round its south end */
    for (int y = 0; y <= 12; y++) block_cell(world, 6, y);
    uint16_t index = unit_spawn(world, 0, TRIKE, 2, 5, 2, 5, 0, 0);
    GameObject *object = side_object(&world->sides[0], index);
    Unit *unit = &object->as.unit;
    uint8_t status;
    uint32_t remaining = 0, length;
    PathNode *path = route_find_path(world, 2, 5, 10, 5, object, 0, &status, &remaining, &length, ROUTE_STRICT);
    path = route_clean_path(world, 2, 5, object, 0, path, &length, ROUTE_STRICT);
    EXPECT(status == PATH_COMPLETE && length > 8);
    for (uint32_t i = 0; i < length; i++) {
        EXPECT(map_cell(&world->map, path[i].x, path[i].y)->flags & CELL_DRIVE_ON);
    }
    EXPECT(path[length - 1].x == 10 && path[length - 1].y == 5);
    EXPECT(unit_order_move(world, &world->sides[0], object, 10, 5) && unit->state == UNIT_STATE_TRAVEL);
    int ticks = 0;
    while (unit->state == UNIT_STATE_TRAVEL && ticks < 2000) {
        world_tick(world);
        ticks++;
    }
    EXPECT(unit->state == UNIT_STATE_IDLE && unit->tile_x == 10 && unit->tile_y == 5);
    /* MoveUnit stops stepping once the pixel lies within half a step of
       the tile centre and never snaps onto it (0x47ccc0) */
    EXPECT(abs((unit->x >> 16) - (10 * 32 + 16)) <= (unit->step >> 17) + 1);
    EXPECT(abs((unit->y >> 16) - (5 * 32 + 16)) <= (unit->step >> 17) + 1);
    EXPECT(ticks > 60 && ticks < 400);
    EXPECT(!(map_cell(&world->map, 2, 5)->flags & CELL_VEHICLE_OR_BUILDING));
    EXPECT(map_cell(&world->map, 10, 5)->flags & CELL_VEHICLE_OR_BUILDING);
    /* every cell the unit passed is free again (occupancy bits 0x3f8; the side
       bits stay, as in the original, spec 10.3 step 4) */
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            if (x == 10 && y == 5) continue;
            EXPECT((map_cell(&world->map, x, y)->flags & 0x3f8u) == 0);
        }
    }
    /* the unit revealed the shroud on its way */
    EXPECT(shroud_is_revealed(map_cell(&world->map, 10, 5)) && shroud_is_revealed(map_cell(&world->map, 2, 5)));
    EXPECT(!shroud_is_revealed(map_cell(&world->map, 15, 15)));
    /* half speed terrain */
    map_cell(&world->map, 10, 5)->flags |= 1u << CELL_SPEED_TYPE_SHIFT;
    EXPECT(unit_step_speed(world, unit, true) == 2 << 16);
    unit->hit_points = 20;
    EXPECT(unit_step_speed(world, unit, true) == (int32_t)(2 * 0.85 * 65536));
    free(world);
    free(data);
}

/* An infantry squad walking away leaves no stale slot or side bits behind:
   concrete and buildings check those bits (0x13f8) before they go down. */
static void test_infantry_leaves_cells_clean(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    GameObject *soldiers[5];
    for (int i = 0; i < 5; i++) {
        uint16_t index = unit_spawn(world, 1, i < 4 ? INFANTRY : TRIKE, 3 + i / 4, 3, 3 + i / 4, 3, 0, 0);
        soldiers[i] = side_object(&world->sides[1], index);
    }
    for (int i = 0; i < 5; i++) unit_order_move(world, &world->sides[1], soldiers[i], 12, 12);
    for (int t = 0; t < 3000; t++) world_tick(world);
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            bool occupied = false;
            for (int i = 0; i < 5; i++) occupied |= soldiers[i]->as.unit.tile_x == x && soldiers[i]->as.unit.tile_y == y;
            if (occupied) continue;
            uint32_t flags = map_cell(&world->map, x, y)->flags;
            if (flags & 0x3f8u) fprintf(stderr, "stale bits %#x at %d,%d\n", flags & 0x3ffu, x, y);
            EXPECT((flags & 0x3f8u) == 0);
        }
    }
    free(world);
    free(data);
}

/* New move orders while units are half-way into a reserved cell: every
   reservation is released once they stop (order 19 keeps the next tile). */
static void test_reorder_mid_step_leaves_no_reservation(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    GameObject *units[3];
    for (int i = 0; i < 3; i++) {
        uint16_t index = unit_spawn(world, 1, i < 2 ? INFANTRY : TRIKE, 2 + i, 2, 2 + i, 2, 0, 0);
        units[i] = side_object(&world->sides[1], index);
        unit_order_move(world, &world->sides[1], units[i], 12, 12);
    }
    for (int round = 0; round < 12; round++) {
        for (int t = 0; t < 7; t++) world_tick(world);
        for (int i = 0; i < 3; i++) unit_order_move(world, &world->sides[1], units[i], round & 1 ? 12 : 2, round & 1 ? 2 : 12);
    }
    for (int i = 0; i < 3; i++) unit_order_move(world, &world->sides[1], units[i], 8 + i, 8);
    for (int t = 0; t < 2000; t++) world_tick(world);
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            bool occupied = false;
            for (int i = 0; i < 3; i++) occupied |= units[i]->as.unit.tile_x == x && units[i]->as.unit.tile_y == y;
            if (!occupied) EXPECT((map_cell(&world->map, x, y)->flags & 0x3f8u) == 0);
        }
    }
    free(world);
    free(data);
}

/* A walking soldier steps through the walk frames 1..6 (0x47c400 runs from
   the prologue in every state, not only while idle). */
static void test_infantry_walk_animates(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 16);
    uint16_t index = unit_spawn(world, 1, INFANTRY, 2, 2, 2, 2, 0, 0);
    GameObject *soldier = side_object(&world->sides[1], index);
    Unit *unit = &soldier->as.unit;
    EXPECT(unit_order_move(world, &world->sides[1], soldier, 13, 2));
    bool seen[7] = {false};
    int walking_ticks = 0;
    for (int t = 0; t < 400 && unit->state == UNIT_STATE_TRAVEL; t++) {
        world_tick(world);
        if (unit->animation_id == 1 && unit->animation_frame <= 6) {
            seen[unit->animation_frame] = true;
            walking_ticks++;
        }
    }
    EXPECT(walking_ticks > 30);
    for (int frame = 1; frame <= 6; frame++) EXPECT(seen[frame]);
    free(world);
    free(data);
}

/* MoveUnitSimple (0x47d880), vehicle: the step counts with the template
   speed, the axis test compares whole pixels with (dest -+ speed / 2) /
   65536, the count runs out without snapping onto the destination, and
   the cell is marked and unmarked only when asked. */
static void test_move_unit_simple_vehicle(void)
{
    GameData *data = make_data();
    data->templates.units[TRIKE].speed = 0x18000;          /* 1.5 pixels per tick */
    World *world = make_world(data, 16);
    GameObject *object = side_object(&world->sides[0], unit_spawn(world, 0, TRIKE, 4, 2, 4, 2, 0, 0));
    Unit *unit = &object->as.unit;
    unit->facing = 8;                                       /* already facing east */
    unit->destination_x = 6;
    unit->destination_y = 2;
    EXPECT(move_unit_simple(world, &world->sides[0], object, true, true));
    EXPECT(unit->next_tile_x == 5 && unit->steps_left == 20 && unit->half_step == 10);   /* 21 counted, one taken */
    EXPECT((map_cell(&world->map, 5, 2)->flags & CELL_VEHICLE_OR_BUILDING) && (unit->flags & UNIT_BLOCK_TO_MARKED));
    for (int tick = 0; tick < 20; tick++) move_unit_simple(world, &world->sides[0], object, true, true);
    /* 0x47dcb6: it stops below 175 + 1 pixels, 175.5, not on the centre */
    EXPECT(unit->steps_left == 0 && unit->x == (351 << 15) && unit->tile_x == 5);
    EXPECT(!(map_cell(&world->map, 4, 2)->flags & CELL_VEHICLE_OR_BUILDING));
    /* without marks the next cell stays clear and the old one occupied */
    GameObject *other = side_object(&world->sides[0], unit_spawn(world, 0, TRIKE, 4, 8, 4, 8, 0, 0));
    Unit *quiet = &other->as.unit;
    quiet->facing = 8;
    quiet->destination_x = 5;
    quiet->destination_y = 8;
    while (move_unit_simple(world, &world->sides[0], other, false, false)) {}
    EXPECT(quiet->tile_x == 5 && !(map_cell(&world->map, 5, 8)->flags & CELL_VEHICLE_OR_BUILDING));
    EXPECT(map_cell(&world->map, 4, 8)->flags & CELL_VEHICLE_OR_BUILDING);
    free(world);
    free(data);
}

/* MoveUnitSimple, infantry: the soldier heads for its slot spot in the
   next cell even without a reservation and divides by the speed stored
   in +0x00, not by the template speed; without unmark_from it keeps its
   old slot index and slot bit. */
static void test_move_unit_simple_infantry(void)
{
    static const int SLOT_X[5] = {16, 23, 23, 7, 7};
    static const int SLOT_Y[5] = {21, 14, 26, 26, 14};
    GameData *data = make_data();
    World *world = make_world(data, 16);
    GameObject *object = side_object(&world->sides[0], unit_spawn(world, 0, INFANTRY, 4, 4, 4, 4, 0, 0));
    Unit *unit = &object->as.unit;
    int slot = unit->slot_current;
    unit->facing = 8;
    unit->step = 2 << 16;                                   /* left by an earlier MoveUnit */
    unit->destination_x = 5;
    unit->destination_y = 4;
    unit->state = UNIT_STATE_ENTER_BUILDING;
    EXPECT(move_unit_simple(world, &world->sides[0], object, false, false));
    EXPECT(unit->step_x == (5 * 32 + SLOT_X[slot]) << 16 && unit->step_y == (4 * 32 + SLOT_Y[slot]) << 16);
    EXPECT(unit->slot_next == slot && unit->steps_left == 15);   /* 32 pixels / 2, one taken */
    EXPECT(!(map_cell(&world->map, 5, 4)->flags & INFANTRY_SLOTS_FOR_TEST));
    while (move_unit_simple(world, &world->sides[0], object, false, false)) {}
    EXPECT(unit->tile_x == 5 && (map_cell(&world->map, 4, 4)->flags & (0x20u << slot)));
    free(world);
    free(data);
}

/* State 23 (0x482423): a saboteur that reaches its target building
   blows it up; its side counts the kill in +0x25418 at the building's
   template * 8 + victim side (0x4824dc, rig sk-base-home tick 8800). */
static void test_saboteur_counts_the_building(void)
{
    GameData *data = make_data();
    data->templates.units[INFANTRY].special_kind = KIND_SABOTEUR;
    BuildingTemplate *b = &data->templates.buildings[REFINERY_TEMPLATE];
    b->hit_points = 100;
    b->house_mask = 0xff;
    b->footprint = 1;
    b->solid_mask = 1;
    b->width_px = 32;
    b->height_px = 32;
    b->death_explosion = 0xff;
    World *world = make_world(data, 16);
    uint16_t building = building_spawn(world, 1, REFINERY_TEMPLATE, 6, 6, true, false, true);
    EXPECT(building != NO_OBJECT);
    uint16_t saboteur = unit_spawn(world, 0, INFANTRY, 5, 6, 5, 6, 0, 0);    /* next to it */
    EXPECT(saboteur != NO_OBJECT);
    if (saboteur == NO_OBJECT) return;
    GameObject *object = side_object(&world->sides[0], saboteur);
    Unit *unit = &object->as.unit;
    unit->target_side = 1;
    unit->target_index = building;
    unit->destination_x = 6;
    unit->destination_y = 6;
    unit_set_state(world, object, UNIT_STATE_ENTER_BUILDING);
    for (int i = 0; i < 200 && !(unit->flags & UNIT_NOT_DRAWN); i++) world_tick(world);
    EXPECT(unit->flags & UNIT_NOT_DRAWN);
    EXPECT(world->sides[0].buildings_killed_per_victim[1 + REFINERY_TEMPLATE * SIDE_COUNT] == 1);
    EXPECT(world->sides[0].enemy_buildings_destroyed == 1 && world->sides[1].buildings_lost == 1);
    free(world);
    free(data);
}

static void test_harvesting(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 12);
    /* a refinery footprint at (2,2) with the dock at (3,4); the record is placed by hand */
    Side *side = &world->sides[0];
    uint16_t refinery = side_allocate(side, OBJECT_BUILDING);
    Building *building = &side_object(side, refinery)->as.building;
    building->template_index = REFINERY_TEMPLATE;
    building->x = (2 * 32) << 16;
    building->y = ((2 * 32) + 64) << 16;
    building->owner_side = 0;
    MapCell *spice = map_cell(&world->map, 8, 8);
    spice->flags |= 2u << CELL_SPICE_SHIFT;
    uint16_t index = unit_spawn(world, 0, HARVESTER, 3, 4, 3, 4, 0, 0);
    GameObject *object = side_object(side, index);
    Unit *unit = &object->as.unit;
    EXPECT(unit->state == UNIT_STATE_HARVEST && unit->refinery_index == refinery && side->live_harvesters == 1);
    /* the radar pixel is painted only when the cell runs out of spice, with
       the sand colour (0x4817b6 .. 0x4817ec); 2 -> 1 leaves it alone */
    uint8_t *radar_pixel = &world->radar.full[8 * world->radar.width + 8];
    *radar_pixel = 0xaa;
    int ticks = 0;
    bool kept_while_thin = true;
    while (map_spice_level(spice) > 0 && ticks < 3000) {
        world_tick(world);
        ticks++;
        if (map_spice_level(spice) == 1 && *radar_pixel != 0xaa) kept_while_thin = false;
    }
    EXPECT(map_spice_level(spice) == 0 && unit->cargo == 2 && unit->tile_x == 8 && unit->tile_y == 8);
    EXPECT(spice->tile >= 48 && spice->tile <= 71);
    EXPECT(kept_while_thin && *radar_pixel == world->radar.colours.sand.index);
    while (unit->state != UNIT_STATE_UNLOAD && ticks < 6000) {
        world_tick(world);
        ticks++;
    }
    EXPECT(unit->state == UNIT_STATE_UNLOAD && unit->tile_x == 3 && unit->tile_y == 4 && unit->facing == 12);
    while (unit->cargo > 0 && ticks < 6100) {
        world_tick(world);
        ticks++;
    }
    EXPECT(unit->cargo == 0 && side->spice_harvested == 200 && side->spice + side->spice_drip == 200);
    for (int i = 0; i < 60; i++) world_tick(world);
    EXPECT(unit->state == UNIT_STATE_IDLE || unit->state == UNIT_STATE_HARVESTER_DRIVE);
    free(world);
    free(data);
}

static void test_death(void)
{
    GameData *data = make_data();
    World *world = make_world(data, 8);
    uint16_t index = unit_spawn(world, 0, INFANTRY, 2, 2, 2, 2, 0, 0);
    GameObject *object = side_object(&world->sides[0], index);
    EXPECT(unit_set_state(world, object, UNIT_STATE_DYING));
    for (int i = 0; i < 51; i++) world_tick(world);
    EXPECT(world->sides[0].lists[OBJECT_UNIT].count == 0 && world->sides[0].live_units_per_template[INFANTRY] == 0);
    EXPECT((map_cell(&world->map, 2, 2)->flags & 0x3ef) == 0);
    free(world);
    free(data);
}

int main(void)
{
    test_spawn_and_state();
    test_infantry_spawn_sub_slots();
    test_spawn_refused_on_foreign_building();
    test_turning();
    test_passability();
    test_route_and_move();
    test_infantry_leaves_cells_clean();
    test_infantry_walk_animates();
    test_reorder_mid_step_leaves_no_reservation();
    test_move_unit_simple_vehicle();
    test_move_unit_simple_infantry();
    test_harvesting();
    test_saboteur_counts_the_building();
    test_death();
    return 0;
}
