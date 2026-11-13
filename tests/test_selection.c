/* The selection helpers (engine-spec-v2/09-interface-ingame/selection.md). */
#include "core/building.h"
#include "core/unit.h"
#include "core/world.h"
#include "interface/selection.h"
#include "render/framebuffer.h"
#include "test_support.h"

#include <stdlib.h>

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 2;
    for (int i = 0; i < t->unit_count; i++) {
        UnitTemplate *u = &t->units[i];
        u->house_mask = 0xff;
        u->type_id = (uint8_t)i;
        u->hit_points = 100;
        u->speed = 4 << 16;
        u->primary_weapon = 0xff;
        u->secondary_weapon = 0xff;
        u->turret_element = -1;
        u->factory_type = -1;
        u->second_dependency = -1;
        u->death_explosion = 0xff;
        u->sight_range = 2;
    }
    t->units[1].primary_weapon = 0;
    t->building_count = 1;
    BuildingTemplate *b = &t->buildings[0];
    b->hit_points = 1000;
    b->house_mask = 0xff;
    b->footprint = 0x0033;
    b->solid_mask = 0x0033;
    b->height_px = 64;
    b->width_px = 64;
    b->prerequisite1 = -1;
    b->prerequisite2 = -1;
    b->death_explosion = 0xff;
    b->sight_range = 2;
    b->turret_element = -1;
    b->kind = BUILDING_KIND_CONSTRUCTION_YARD;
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

static Unit *unit(World *world, int side, uint16_t index)
{
    return &side_object(&world->sides[side], index)->as.unit;
}

/* 0x4a2650 / 0x4a26b0 / 0x4a2390: one selection over every side. */
static void test_select_and_clear(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    uint16_t a = unit_spawn(world, 0, 0, 2, 2, 2, 2, 0, 0);
    uint16_t b = unit_spawn(world, 0, 1, 4, 2, 4, 2, 0, 0);
    uint16_t enemy = unit_spawn(world, 1, 0, 9, 9, 9, 9, 0, 0);
    uint16_t yard = building_spawn(world, 0, 0, 12, 12, true, false, true);
    selection_select_unit(world, 1, enemy, false);
    EXPECT(unit(world, 1, enemy)->selected == 1);
    selection_select_unit(world, 0, a, false);    /* clears every side first */
    EXPECT(unit(world, 0, a)->selected == 1 && unit(world, 1, enemy)->selected == 0);
    selection_select_unit(world, 0, b, true);     /* toggles only b */
    EXPECT(unit(world, 0, a)->selected == 1 && unit(world, 0, b)->selected == 1);
    selection_select_unit(world, 0, b, true);
    EXPECT(unit(world, 0, b)->selected == 0);
    /* flying units are never selected */
    unit(world, 0, b)->flags |= UNIT_AIR;
    selection_select_unit(world, 0, b, false);
    EXPECT(unit(world, 0, a)->selected == 1 && unit(world, 0, b)->selected == 0);
    unit(world, 0, b)->flags &= ~(uint32_t)UNIT_AIR;
    EXPECT(selection_any_unit(world) && selection_any_unit_armed(world) == false);
    selection_select_building(world, 0, yard);
    EXPECT(unit(world, 0, a)->selected == 0 && side_object(&world->sides[0], yard)->as.building.selected == 1);
    EXPECT(selection_any_building(world) && selection_building_with_turret(world) == NULL);
    /* a building under construction is not selected, but the old selection is gone */
    side_object(&world->sides[0], yard)->as.building.flags |= BUILDING_BUILD_UP_ANIMATION;
    selection_select_building(world, 0, yard);
    EXPECT(!selection_any_building(world));
    free(world);
    free(data);
}

/* 0x4a26e0: flying units count for "a unit is inside" but are not taken;
   an empty box changes nothing. */
static void test_box(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    uint16_t a = unit_spawn(world, 0, 0, 2, 2, 2, 2, 0, 0);
    uint16_t b = unit_spawn(world, 0, 0, 10, 10, 10, 10, 0, 0);
    unit(world, 0, a)->selected = 1;
    EXPECT(!selection_box(world, 300, 300, 310, 310));
    EXPECT(unit(world, 0, a)->selected == 1);
    unit(world, 0, b)->flags |= UNIT_AIR;
    int bx = unit(world, 0, b)->x / 0x10000, by = unit(world, 0, b)->y / 0x10000;
    EXPECT(selection_box(world, bx + 5, by + 5, bx - 5, by - 5));    /* corners in any order */
    EXPECT(unit(world, 0, a)->selected == 0 && unit(world, 0, b)->selected == 0);
    free(world);
    free(data);
}

/* 0x4a29e0: the next selectable unit after the first selected, selectable
   one; a selected unit in state 8 is passed over (quirk); wrap to the first. */
static void test_select_next(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    uint16_t list[3];
    for (int i = 0; i < 3; i++) list[i] = unit_spawn(world, 0, 0, 2 + 2 * i, 2, 2 + 2 * i, 2, 0, 0);
    /* the list order of the side */
    const Side *side = &world->sides[0];
    uint16_t first = side_first(side, OBJECT_UNIT);
    uint16_t second = side_object_const(side, first)->next;
    uint16_t third = side_object_const(side, second)->next;
    (void)list;
    unit(world, 0, first)->selected = 1;
    unit(world, 0, first)->state = UNIT_STATE_MOVE_TO_TILE;
    unit(world, 0, second)->selected = 1;
    selection_select_next_unit(world);
    EXPECT(unit(world, 0, third)->selected == 1 && unit(world, 0, second)->selected == 0 && unit(world, 0, first)->selected == 0);
    selection_select_next_unit(world);    /* the last one wraps to the first selectable (not the state-8 one) */
    EXPECT(unit(world, 0, second)->selected == 1 && unit(world, 0, third)->selected == 0);
    free(world);
    free(data);
}

/* 0x455a60 / 0x455af0 / 0x432f50 / 0x4a2800. */
static void test_groups_and_centring(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    uint16_t a = unit_spawn(world, 0, 0, 2, 2, 2, 2, 0, 0);
    uint16_t b = unit_spawn(world, 0, 0, 30, 30, 30, 30, 0, 0);
    uint16_t c = unit_spawn(world, 0, 0, 6, 6, 6, 6, 0, 0);
    unit(world, 0, a)->selected = unit(world, 0, b)->selected = 1;
    selection_set_unit_group(world, 3);
    EXPECT(unit(world, 0, a)->group == 3 && unit(world, 0, b)->group == 3 && unit(world, 0, c)->group != 3);
    unit(world, 0, a)->selected = unit(world, 0, b)->selected = 0;
    unit(world, 0, c)->selected = 1;
    EXPECT(!selection_select_group(world, 0, 4, true));
    EXPECT(unit(world, 0, c)->selected == 1);
    EXPECT(selection_select_group(world, 0, 3, false));    /* adds */
    EXPECT(unit(world, 0, a)->selected == 1 && unit(world, 0, c)->selected == 1);
    EXPECT(selection_select_group(world, 0, 3, true));     /* replaces */
    EXPECT(unit(world, 0, c)->selected == 0);
    /* the group's first unit in list order, clamped at map * 32 - view - 1 */
    int32_t x = -5, y = -5;
    selection_group_view_origin(world, 0, 3, &x, &y);
    const Side *side = &world->sides[0];
    uint16_t first = side_first(side, OBJECT_UNIT);
    while (side_object_const(side, first)->as.unit.group != 3) first = side_object_const(side, first)->next;
    if (first == b) EXPECT(x == 32 * 32 - VIEW_WIDTH - 1 && y == 32 * 32 - VIEW_HEIGHT - 1);
    else EXPECT(x == 0 && y == 0);
    /* centring on the selection: the mean, clamped at map * 32 - view (no - 1) */
    unit(world, 0, a)->selected = 0;
    EXPECT(selection_centre_on_units(world, 0, &x, &y));
    EXPECT(x == 32 * 32 - VIEW_WIDTH && y == 32 * 32 - VIEW_HEIGHT);
    selection_clear_all(world);
    EXPECT(!selection_centre_on_units(world, 0, &x, &y));
    free(world);
    free(data);
}

int main(void)
{
    test_select_and_clear();
    test_box();
    test_select_next();
    test_groups_and_centring();
    return 0;
}
