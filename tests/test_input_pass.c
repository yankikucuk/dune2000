/* Faithful quirks of the input pass HandleGameLoopEvents 0x42b280
   (engine-spec-v2/09-interface-ingame/, SUMMARY.md area 9). */
#include "core/building.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/unit.h"
#include "core/world.h"
#include "interface_support.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 1;
    UnitTemplate *u = &t->units[0];
    u->house_mask = 0xff;
    u->hit_points = 100;
    u->speed = 4 << 16;
    u->primary_weapon = 0xff;
    u->secondary_weapon = 0xff;
    u->turret_element = -1;
    u->factory_type = -1;
    u->second_dependency = -1;
    u->death_explosion = 0xff;
    u->sight_range = 2;
    t->building_count = 1;
    BuildingTemplate *b = &t->buildings[0];
    b->hit_points = 1000;
    b->house_mask = 0xff;
    b->footprint = 0x0001;
    b->solid_mask = 0x0001;
    b->height_px = 32;
    b->width_px = 32;
    b->prerequisite1 = -1;
    b->prerequisite2 = -1;
    b->death_explosion = 0xff;
    b->sight_range = 2;
    b->turret_element = -1;
    b->initial_flags = BUILDING_REAL;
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
    world->game_type = GAME_CAMPAIGN;
    return world;
}

typedef struct Fixture {
    GameData *data;
    World *world;
    Interface *interface;
    uint16_t trike;
} Fixture;

static Fixture fixture(void)
{
    Fixture f;
    f.data = make_data();
    f.world = make_world(f.data);
    f.trike = unit_spawn(f.world, 0, 0, 3, 3, 3, 3, 0, 0);
    f.interface = calloc(1, sizeof *f.interface);
    interface_init(f.interface, f.world, 0);
    return f;
}

static void release_fixture(Fixture *f)
{
    free(f->interface);
    free(f->world);
    free(f->data);
}

static void pass(Fixture *f, const InputState *input)
{
    step_interface(f->interface, f->world, input, NULL);
}

/* 0x42dcee: a fresh Shift + digit says nothing and sets no latch; while
   the latch is set (by the plain digit) every frame answers again. */
static void test_shift_digit_latch(void)
{
    Fixture f = fixture();
    side_object(&f.world->sides[0], f.trike)->as.unit.group = 1;
    InputState input = {0};
    input.mouse_x = 300;
    input.mouse_y = 300;
    input.held[KEY_DIGIT_1] = true;
    input.held[KEY_SHIFT] = true;
    pass(&f, &input);
    EXPECT(only_selected(f.world, f.trike) && speech_of_kind(f.interface, SPEECH_UNIT_RESPONSE) == 0);
    EXPECT(!f.interface->group_key_latched[1]);
    input.held[KEY_SHIFT] = false;
    pass(&f, &input);    /* the plain digit: one answer, the latch set */
    EXPECT(speech_of_kind(f.interface, SPEECH_UNIT_RESPONSE) == 1 && f.interface->group_key_latched[1]);
    pass(&f, &input);
    EXPECT(speech_of_kind(f.interface, SPEECH_UNIT_RESPONSE) == 0);
    input.held[KEY_SHIFT] = true;    /* Shift while the latch stands: an answer every frame */
    pass(&f, &input);
    EXPECT(speech_of_kind(f.interface, SPEECH_UNIT_RESPONSE) == 1);
    pass(&f, &input);
    EXPECT(speech_of_kind(f.interface, SPEECH_UNIT_RESPONSE) == 1);
    input.held[KEY_DIGIT_1] = false;
    pass(&f, &input);
    EXPECT(!f.interface->group_key_latched[1]);
    release_fixture(&f);
}

/* 0x42dbba: F9..F12 act every frame while held; Ctrl stores, alone loads. */
static void test_bookmarks_repeat(void)
{
    Fixture f = fixture();
    InputState input = {0};
    input.mouse_x = 300;
    input.mouse_y = 300;
    f.interface->view.scroll_x = 64;
    f.interface->view.scroll_y = 96;
    input.held[KEY_F10] = true;
    input.held[KEY_CONTROL] = true;
    pass(&f, &input);
    EXPECT(f.interface->bookmark_x[1] == 64 && f.interface->bookmark_y[1] == 96);
    input.held[KEY_CONTROL] = false;
    f.interface->view.scroll_x = 200;
    pass(&f, &input);
    EXPECT(f.interface->view.scroll_x == 64);
    f.interface->view.scroll_x = 300;
    pass(&f, &input);    /* still held: loaded again */
    EXPECT(f.interface->view.scroll_x == 64 && f.interface->view.scroll_y == 96);
    release_fixture(&f);
}

/* 0x42bd3a: a box dragged over the sidebar keeps scrolling the map right;
   no pointer mode is set while dragging. */
static void test_drag_over_sidebar(void)
{
    Fixture f = fixture();
    InputState input = {0};
    input.mouse_x = 100;
    input.mouse_y = 100;
    input.left_pressed = input.left_held = true;
    pass(&f, &input);
    EXPECT(f.interface->dragging);
    int mode = f.interface->cursor_id;
    input.left_pressed = false;
    input.mouse_x = 500;
    pass(&f, &input);
    EXPECT(f.interface->view.scroll_x == SCROLL_STEP && f.interface->cursor_id == mode);
    pass(&f, &input);
    EXPECT(f.interface->view.scroll_x == 2 * SCROLL_STEP);
    /* the right press ends the drag (0x42c091) */
    input.right_pressed = true;
    pass(&f, &input);
    EXPECT(!f.interface->dragging && f.interface->view.scroll_x == 3 * SCROLL_STEP);
    input.right_pressed = false;
    pass(&f, &input);
    EXPECT(f.interface->view.scroll_x == 3 * SCROLL_STEP);
    release_fixture(&f);
}

/* 0x42cc8c: a building placed with the release on the map's row 0 is sent
   for row 1; the placement test is the one of the last drawn frame. */
static void test_place_row_zero(void)
{
    Fixture f = fixture();
    Side *side = &f.world->sides[0];
    side->building_build.type = 0;
    side->building_build.progress = PROGRESS_COMPLETE;
    f.interface->cursor_mode = CURSOR_MODE_PLACE;
    InputState input = {0};
    input.mouse_x = 5 * 32 + 3;
    input.mouse_y = VIEW_TOP + 10;
    f.interface->placement_valid = false;
    input.left_released = true;
    pass(&f, &input);
    EXPECT(f.world->orders.count == 0 && interface_said(f.interface, MESSAGE_CANT_BUILD)
           && f.interface->cursor_mode == CURSOR_MODE_PLACE);
    f.interface->placement_valid = true;
    pass(&f, &input);
    EXPECT(f.world->orders.count == 1);
    const Order *order = &f.world->orders.orders[0];
    EXPECT(order->type == ORDER_PLACE_BUILDING && order->building_x == 5 && order->building_y == 1);
    EXPECT(side->building_build.placement_pending == 1 && f.interface->cursor_mode == CURSOR_MODE_NORMAL);
    release_fixture(&f);
}

/* 0x42b3e0 / 0x42d1ad: over a hidden cell the move pointer with units
   selected, and the click moves them there, puff and answer included. */
static void test_hidden_cell(void)
{
    Fixture f = fixture();
    for (int i = 0; i < 32 * 32; i++) f.world->map.cells[i].shroud = 1;
    side_object(&f.world->sides[0], f.trike)->as.unit.selected = 1;
    InputState input = {0};
    input.mouse_x = 8 * 32 + 5;
    input.mouse_y = VIEW_TOP + 8 * 32 + 5;
    pass(&f, &input);
    EXPECT(f.interface->cursor_id == CURSOR_MOVE);
    input.left_released = true;
    pass(&f, &input);
    EXPECT(f.world->orders.count == 1 && f.world->orders.orders[0].type == ORDER_MOVE && f.world->orders.orders[0].tile_x == 8);
    EXPECT(speech_of_kind(f.interface, SPEECH_UNIT_RESPONSE) == 1 && f.interface->speech[f.interface->speech_count - 1].confirm);
    release_fixture(&f);
}

int main(void)
{
    test_shift_digit_latch();
    test_bookmarks_repeat();
    test_drag_over_sidebar();
    test_place_row_zero();
    test_hidden_cell();
    return 0;
}
