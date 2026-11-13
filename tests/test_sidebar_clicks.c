/* The sidebar and radar mouse handling of HandleGameLoopEvents (0x42b280):
   ButtonHit (0x42af20) and the held-down button state, the press chain
   (0x42c19d .. 0x42c742), the left release (0x42c747 .. 0x42d911), the
   right press (0x42c07d, 0x42e11d .. 0x42e4ed), the held button over the
   radar (0x42bf18), the starport page's ORDER and CANCEL (0x42c528,
   0x42c5b6) and the LOWMONEY of the building and unit picks (0x43da97,
   0x43d08b). */
#include "core/building.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "data/game_data.h"
#include "data/ui_resource.h"
#include "interface/interface.h"
#include "interface_support.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

/* Unit templates of the fixture: an ordinary unit and two palace items. */
enum { TRIKE = 0, ORNITHOPTER = 1, SABOTEUR = 2, UNIT_TEMPLATES = 3 };
/* Building templates; the outpost puts the radar online. */
enum { YARD = 0, WINDTRAP = 1, STARPORT = 2, OUTPOST = 3, BUILDING_TEMPLATES = 4 };

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = UNIT_TEMPLATES;
    for (int i = 0; i < UNIT_TEMPLATES; i++) {
        UnitTemplate *u = &t->units[i];
        u->house_mask = 0xff;
        u->type_id = (uint8_t)i;
        u->hit_points = 100;
        u->cost = 100;
        u->speed = 4 << 16;
        u->primary_weapon = 0xff;
        u->secondary_weapon = 0xff;
        u->turret_element = -1;
        u->factory_type = -1;
        u->second_dependency = -1;
        u->death_explosion = 0xff;
        u->sight_range = 2;
        u->selection_class = 1;
    }
    t->units[ORNITHOPTER].special_kind = KIND_ORNITHOPTER;
    t->units[SABOTEUR].special_kind = KIND_SABOTEUR;
    t->building_count = BUILDING_TEMPLATES;
    for (int i = 0; i < BUILDING_TEMPLATES; i++) {
        BuildingTemplate *b = &t->buildings[i];
        b->hit_points = 1000;
        b->house_mask = 0xff;
        b->type_id = (uint8_t)i;
        b->footprint = 0x0033;
        b->solid_mask = 0x0033;
        b->height_px = 64;
        b->width_px = 64;
        b->prerequisite1 = -1;
        b->prerequisite2 = -1;
        b->death_explosion = 0xff;
        b->sight_range = 2;
        b->initial_flags = BUILDING_REAL;
        b->tech_level[1] = b->tech_level[2] = b->tech_level[3] = 0xff;    /* nothing to upgrade */
        for (int level = 0; level < 4; level++) b->cost[level] = 300;
    }
    t->buildings[YARD].kind = BUILDING_KIND_CONSTRUCTION_YARD;
    t->buildings[WINDTRAP].kind = 1 + 100;
    t->buildings[STARPORT].kind = BUILDING_KIND_STARPORT;
    t->buildings[OUTPOST].kind = BUILDING_KIND_OUTPOST;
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
    for (int i = 0; i < 32 * 32; i++) {
        world->map.cells[i].flags = CELL_SAND | CELL_WALK_ON | CELL_DRIVE_ON | CELL_BUILD_ON;
        world->map.cells[i].shroud = SHROUD_INITIAL;
    }
    for (int s = 0; s < SIDE_COUNT; s++) world->sides[s].starting_cash = 3000;
    world_start(world, NULL, 0, GAME_SKIRMISH, 1);
    world->game_type = GAME_CAMPAIGN;
    return world;
}

/* The build page lists: buildings of types 0 .. buildings - 1 (windtraps
   past the yard) and the three unit templates. */
static void set_lists(World *world, int buildings)
{
    Side *side = &world->sides[0];
    for (int type = 0; type < TYPE_COUNT; type++) side->buildable_building[type] = side->buildable_unit[type] = -1;
    for (int type = 0; type < buildings; type++) side->buildable_building[type] = type == 0 ? YARD : WINDTRAP;
    for (int i = 0; i < UNIT_TEMPLATES; i++) side->buildable_unit[i] = (int8_t)i;
    /* the icon lists the input reads (+0x260bc / +0x261b4, -1 past the count) */
    memset(side->building_icons, 0xff, sizeof side->building_icons);
    memset(side->unit_icons, 0xff, sizeof side->unit_icons);
    for (int i = 0; i < buildings; i++) side->building_icons[i] = i == 0 ? YARD : WINDTRAP;
    for (int i = 0; i < UNIT_TEMPLATES; i++) side->unit_icons[i] = (uint8_t)i;
    side->building_icon_count = buildings;
    side->unit_icon_count = UNIT_TEMPLATES;
}

static uint8_t solid[122 * 26];

/* The shipped positions; every picture byte solid unless a test says otherwise. */
static UiResource *make_ui(void)
{
    UiResource *ui = calloc(1, sizeof *ui);
    static const int positions[UI_BUTTON_COUNT][4] = {
        {502, 374, 28, 24}, {531, 373, 28, 24}, {566, 374, 28, 24}, {595, 373, 28, 24}, {493, 138, 32, 32},
        {518, 138, 32, 32}, {549, 141, 24, 24}, {573, 138, 32, 32}, {599, 138, 32, 32}, {499, 167, 62, 16},
        {563, 167, 62, 16}, {0, 0, 62, 20}, {499, 167, 62, 16}, {563, 167, 62, 16}, {501, 374, 122, 26}};
    memset(solid, 1, sizeof solid);
    for (int b = 0; b < UI_BUTTON_COUNT; b++) {
        ui->buttons[b].x = positions[b][0];
        ui->buttons[b].y = positions[b][1];
        ui->buttons[b].up = (ResourceImage){positions[b][2], positions[b][3], 0, 0, 8, solid, NULL};
        ui->buttons[b].down = ui->buttons[b].up;
        ui->buttons[b].hidden = ui->buttons[b].up;
    }
    return ui;
}

typedef struct Fixture {
    GameData *data;
    World *world;
    UiResource *ui;
    Interface *interface;
} Fixture;

static Fixture fixture(void)
{
    Fixture f;
    f.data = make_data();
    f.world = make_world(f.data);
    f.ui = make_ui();
    building_spawn(f.world, 0, YARD, 2, 2, true, false, true);
    set_lists(f.world, 2);
    f.interface = calloc(1, sizeof *f.interface);
    interface_init(f.interface, f.world, 0);
    return f;
}

static void release_fixture(Fixture *f)
{
    free(f->interface);
    free(f->ui);
    free(f->world);
    free(f->data);
}

enum Mouse { NONE = 0, LEFT_DOWN = 1, LEFT_UP = 2, RIGHT_DOWN = 4, RIGHT_UP = 8, LEFT_HELD = 16 };

/* One interface frame with the pointer at (x, y). */
static void frame(Fixture *f, int x, int y, int mouse)
{
    InputState input;
    memset(&input, 0, sizeof input);
    input.mouse_x = x;
    input.mouse_y = y;
    input.left_pressed = (mouse & LEFT_DOWN) != 0;
    input.left_held = (mouse & (LEFT_DOWN | LEFT_HELD)) != 0;
    input.left_released = (mouse & LEFT_UP) != 0;
    input.right_pressed = (mouse & RIGHT_DOWN) != 0;
    input.right_released = (mouse & RIGHT_UP) != 0;
    step_interface(f->interface, f->world, &input, f->ui);
}

static const Order *last_order(const World *world)
{
    return world->orders.count > 0 ? &world->orders.orders[world->orders.count - 1] : NULL;
}

/* The point at the middle of a button. */
static void button_middle(const Fixture *f, int button, int *x, int *y)
{
    *x = f->ui->buttons[button].x + f->ui->buttons[button].up.width / 2;
    *y = f->ui->buttons[button].y + f->ui->buttons[button].up.height / 2;
}

/* 0x42af20: up state only, the state-0 picture's size, the state-1
   picture's byte under the point; a press shows the button held down
   until the left button comes up, Repair and Sell included whatever their
   mode. */
static void test_button_hit(void)
{
    Fixture f = fixture();
    const UiButtonImages *repair = &f.ui->buttons[UI_BUTTON_REPAIR];
    static uint8_t picture[32 * 32];
    memset(picture, 5, sizeof picture);
    picture[0] = 0;                        /* the corner is see-through */
    f.ui->buttons[UI_BUTTON_REPAIR].up.pixels = picture;
    EXPECT(!interface_button_hit(f.interface, f.ui, UI_BUTTON_REPAIR, repair->x, repair->y));
    EXPECT(interface_button_hit(f.interface, f.ui, UI_BUTTON_REPAIR, repair->x + 1, repair->y));
    f.ui->buttons[UI_BUTTON_REPAIR].hidden.width = 2;    /* the size comes from the state-0 picture */
    EXPECT(!interface_button_hit(f.interface, f.ui, UI_BUTTON_REPAIR, repair->x + 2, repair->y));
    f.ui->buttons[UI_BUTTON_REPAIR].hidden.width = 32;
    /* a press on a see-through pixel misses */
    frame(&f, repair->x, repair->y, LEFT_DOWN);
    EXPECT(f.interface->cursor_mode == CURSOR_MODE_NORMAL && f.interface->button_state[UI_BUTTON_REPAIR] == 1);
    frame(&f, repair->x, repair->y, LEFT_UP);
    /* a press switches the mode on and holds the button down; the release
       shows it up again while the mode stays on */
    frame(&f, repair->x + 5, repair->y + 5, LEFT_DOWN);
    EXPECT(f.interface->cursor_mode == CURSOR_MODE_REPAIR && f.interface->button_state[UI_BUTTON_REPAIR] == 2);
    EXPECT(f.interface->speech_count == 1 && sample_played(f.interface, "BUTTON"));
    EXPECT(!interface_button_hit(f.interface, f.ui, UI_BUTTON_REPAIR, repair->x + 5, repair->y + 5));    /* held: no hit */
    frame(&f, 300, 300, LEFT_HELD);
    EXPECT(f.interface->button_state[UI_BUTTON_REPAIR] == 2);
    frame(&f, 300, 300, RIGHT_UP);    /* the right button only frees the scroll buttons (0x42c180) */
    EXPECT(f.interface->button_state[UI_BUTTON_REPAIR] == 2);
    frame(&f, 300, 300, LEFT_UP);     /* released away from it: nothing more happens there */
    EXPECT(f.interface->cursor_mode == CURSOR_MODE_REPAIR && f.interface->button_state[UI_BUTTON_REPAIR] == 1);
    /* the Options button opens the menu on the release, wherever it is */
    frame(&f, 5, 5, LEFT_DOWN);
    EXPECT(!f.interface->menu_requested && f.interface->button_state[UI_BUTTON_OPTIONS] == 2);
    frame(&f, 300, 300, LEFT_UP);
    EXPECT(f.interface->menu_requested && f.interface->button_state[UI_BUTTON_OPTIONS] == 1);
    release_fixture(&f);
}

/* 0x42c807 .. 0x42cb66: the build page's icons act on the release. */
static void test_build_page_release(void)
{
    Fixture f = fixture();
    Side *side = &f.world->sides[0];
    int row1 = ICON_COLUMN_Y + ICON_PITCH + 10;
    /* the windtrap icon: nothing on the press, order 36 on the release */
    frame(&f, BUILDING_COLUMN_X + 10, row1, LEFT_DOWN);
    EXPECT(f.world->orders.count == 0);
    frame(&f, BUILDING_COLUMN_X + 10, row1, LEFT_UP);
    EXPECT(last_order(f.world)->type == ORDER_BUILD_PICK && last_order(f.world)->list[0] == 1);
    /* the strict bounds: x 501 is outside */
    int orders = f.world->orders.count;
    frame(&f, BUILDING_COLUMN_X, row1, LEFT_DOWN | LEFT_UP);
    EXPECT(f.world->orders.count == orders);
    /* a finished building: any building icon switches to placing it */
    side->building_build.type = 1;
    side->building_build.progress = PROGRESS_COMPLETE;
    frame(&f, BUILDING_COLUMN_X + 10, ICON_COLUMN_Y + 10, LEFT_DOWN | LEFT_UP);
    EXPECT(f.interface->cursor_mode == CURSOR_MODE_PLACE && f.interface->place_type == 1 && f.world->orders.count == orders);
    /* ... unless its order 38 is on its way (+0x2652d) */
    f.interface->cursor_mode = CURSOR_MODE_NORMAL;
    side->building_build.placement_pending = 1;
    frame(&f, BUILDING_COLUMN_X + 10, ICON_COLUMN_Y + 10, LEFT_DOWN | LEFT_UP);
    EXPECT(f.interface->cursor_mode == CURSOR_MODE_NORMAL && f.world->orders.count == orders);
    side->building_build.type = -1;
    /* the gap between the columns counts as the unit column (0x42c9bd) */
    frame(&f, BUILDING_COLUMN_X + ICON_WIDTH + 1, ICON_COLUMN_Y + 10, LEFT_DOWN | LEFT_UP);
    EXPECT(last_order(f.world)->type == ORDER_UNIT_PICK && last_order(f.world)->list[0] == TRIKE);
    /* a palace item is never picked here; not finished: nothing */
    orders = f.world->orders.count;
    frame(&f, UNIT_COLUMN_X + 10, ICON_COLUMN_Y + 2 * ICON_PITCH + 10, LEFT_DOWN | LEFT_UP);
    EXPECT(f.world->orders.count == orders);
    /* a finished saboteur: launched at once (order 48), its record marked */
    side->unit_queue[3].type = SABOTEUR;
    side->unit_queue[3].progress = PROGRESS_COMPLETE;
    frame(&f, UNIT_COLUMN_X + 10, ICON_COLUMN_Y + 2 * ICON_PITCH + 10, LEFT_DOWN | LEFT_UP);
    EXPECT(last_order(f.world)->type == ORDER_SPECIAL_WEAPON && last_order(f.world)->list[0] == KIND_SABOTEUR);
    EXPECT(side->unit_queue[3].launched == 1);
    orders = f.world->orders.count;
    frame(&f, UNIT_COLUMN_X + 10, ICON_COLUMN_Y + 2 * ICON_PITCH + 10, LEFT_DOWN | LEFT_UP);
    EXPECT(f.world->orders.count == orders);
    /* a finished air strike: its target cursor, no order */
    side->unit_queue[4].type = ORNITHOPTER;
    side->unit_queue[4].progress = PROGRESS_COMPLETE;
    frame(&f, UNIT_COLUMN_X + 10, ICON_COLUMN_Y + ICON_PITCH + 10, LEFT_DOWN | LEFT_UP);
    EXPECT(f.interface->cursor_mode == CURSOR_MODE_ORNITHOPTER && f.world->orders.count == orders);
    /* a press on the sidebar and a release in the view is a map click */
    f.interface->cursor_mode = CURSOR_MODE_NORMAL;
    unit_spawn(f.world, 0, TRIKE, 10, 10, 10, 10, 0, 0);
    side_object(side, side_first(side, OBJECT_UNIT))->as.unit.selected = 1;
    frame(&f, 490, 300, LEFT_DOWN);
    EXPECT(!f.interface->dragging);
    frame(&f, 300, 300, LEFT_UP);
    EXPECT(last_order(f.world)->type == ORDER_MOVE);
    /* the top bar's last row (y 20) is not the view */
    orders = f.world->orders.count;
    frame(&f, 490, 300, LEFT_DOWN);
    frame(&f, 300, VIEW_TOP, LEFT_UP);
    EXPECT(f.world->orders.count == orders);
    release_fixture(&f);
}

/* 0x42c08d, 0x42e1e1 .. 0x42e4ed: the build page's right click. */
static void test_build_page_right_click(void)
{
    Fixture f = fixture();
    Side *side = &f.world->sides[0];
    uint16_t yard = side_first(side, OBJECT_BUILDING);
    /* the cursor mode and a drag end first, then the selection goes in the view */
    f.interface->cursor_mode = CURSOR_MODE_SELL;
    f.interface->dragging = true;
    side_object(side, yard)->as.building.selected = 1;
    frame(&f, 300, 300, RIGHT_DOWN);
    EXPECT(f.interface->cursor_mode == CURSOR_MODE_NORMAL && !f.interface->dragging && selected_building(f.world) == NO_OBJECT);
    /* elsewhere on the sidebar the selection stays */
    side_object(side, yard)->as.building.selected = 1;
    frame(&f, 490, 300, RIGHT_DOWN);
    EXPECT(selected_building(f.world) == yard && f.world->orders.count == 0);
    /* the gap between the columns is neither column */
    frame(&f, BUILDING_COLUMN_X + ICON_WIDTH + 1, ICON_COLUMN_Y + 10, RIGHT_DOWN);
    EXPECT(selected_building(f.world) == yard && f.world->orders.count == 0);
    /* a building icon: order 37 for its type; a unit icon: order 40, not for a palace item */
    frame(&f, BUILDING_COLUMN_X + 10, ICON_COLUMN_Y + ICON_PITCH + 10, RIGHT_DOWN);
    EXPECT(last_order(f.world)->type == ORDER_BUILD_CANCEL && last_order(f.world)->list[0] == 1);
    frame(&f, UNIT_COLUMN_X + 10, ICON_COLUMN_Y + 10, RIGHT_DOWN);
    EXPECT(last_order(f.world)->type == ORDER_UNIT_CANCEL && last_order(f.world)->list[0] == TRIKE);
    int orders = f.world->orders.count;
    frame(&f, UNIT_COLUMN_X + 10, ICON_COLUMN_Y + ICON_PITCH + 10, RIGHT_DOWN);
    EXPECT(f.world->orders.count == orders);
    /* the scroll buttons page by four; six icons: down goes to the last
       icon (n - 1, original defect), and GameLoop's clamp before the next
       frame's sidebar draw (0x430f38) brings it back to n - 4 */
    set_lists(f.world, 6);
    int x, y;
    button_middle(&f, UI_BUTTON_SCROLL_BUILDINGS_DOWN, &x, &y);
    frame(&f, x, y, RIGHT_DOWN);
    EXPECT(f.interface->building_scroll == 5 && sample_played(f.interface, "S_ICONSCROLL"));
    EXPECT(f.interface->button_state[UI_BUTTON_SCROLL_BUILDINGS_DOWN] == 2);
    frame(&f, x, y, RIGHT_UP);
    EXPECT(f.interface->button_state[UI_BUTTON_SCROLL_BUILDINGS_DOWN] == 1);
    EXPECT(f.interface->building_scroll == 2 && f.interface->building_scroll_drawn == 2);
    frame(&f, x, y, LEFT_DOWN | LEFT_UP);    /* one more with the left button: the end */
    EXPECT(f.interface->building_scroll == 2 && sample_played(f.interface, "S_ENDSCROLL"));
    button_middle(&f, UI_BUTTON_SCROLL_BUILDINGS_UP, &x, &y);
    frame(&f, x, y, RIGHT_DOWN | RIGHT_UP);
    EXPECT(f.interface->building_scroll == 0);
    frame(&f, x, y, RIGHT_DOWN | RIGHT_UP);
    EXPECT(f.interface->building_scroll == 0 && sample_played(f.interface, "S_ENDSCROLL"));
    /* ten icons: four at a time */
    set_lists(f.world, 10);
    button_middle(&f, UI_BUTTON_SCROLL_BUILDINGS_DOWN, &x, &y);
    frame(&f, x, y, RIGHT_DOWN | RIGHT_UP);
    EXPECT(f.interface->building_scroll == 4);
    release_fixture(&f);
}

/* 0x42c528 .. 0x42c619, 0x42c966 .. 0x42c9b1, 0x42c0aa: the starport page. */
static void test_starport_page(void)
{
    Fixture f = fixture();
    Side *side = &f.world->sides[0];
    building_spawn(f.world, 0, STARPORT, 10, 2, true, false, true);
    memset(side->starport_offers, 0xff, sizeof side->starport_offers);
    side->starport_offers[0] = TRIKE;
    frame(&f, 300, 300, NONE);    /* the tab update shows the STARPORT tab */
    int tab_x, tab_y, order_x, order_y, cancel_x, cancel_y;
    button_middle(&f, UI_BUTTON_PAGE_STARPORT, &tab_x, &tab_y);
    button_middle(&f, UI_BUTTON_STARPORT_ORDER, &order_x, &order_y);
    button_middle(&f, UI_BUTTON_STARPORT_CANCEL, &cancel_x, &cancel_y);
    frame(&f, tab_x, tab_y, LEFT_DOWN | LEFT_UP);
    EXPECT(f.interface->sidebar_page == PAGE_STARPORT);

    /* ORDER with nothing picked: back to the build page, silently, the tab not yet shown */
    frame(&f, order_x, order_y, LEFT_DOWN);
    EXPECT(f.interface->sidebar_page == PAGE_BUILD && f.world->orders.count == 0 && !interface_said(f.interface, MESSAGE_PORT_ORDER));
    EXPECT(!interface_button_visible(f.interface, UI_BUTTON_PAGE_STARPORT) && interface_button_visible(f.interface, UI_BUTTON_SCROLL_UNITS_UP));
    EXPECT(!interface_button_visible(f.interface, UI_BUTTON_STARPORT_ORDER) && !interface_button_visible(f.interface, UI_BUTTON_STARPORT_CANCEL));
    frame(&f, order_x, order_y, LEFT_UP);
    EXPECT(interface_button_visible(f.interface, UI_BUTTON_PAGE_STARPORT));    /* the frame's tab update */
    /* ORDER with a pick: order 43 and S_PORTORDER */
    frame(&f, tab_x, tab_y, LEFT_DOWN | LEFT_UP);
    side->starport_ordered[TRIKE] = 1;
    frame(&f, order_x, order_y, LEFT_DOWN);
    EXPECT(f.interface->sidebar_page == PAGE_BUILD && last_order(f.world)->type == ORDER_STARPORT_PURCHASE);
    EXPECT(interface_said(f.interface, MESSAGE_PORT_ORDER));
    frame(&f, order_x, order_y, LEFT_UP);

    /* CANCEL: the tab at once; order 44 and S_CANCELLED only with a pick */
    frame(&f, tab_x, tab_y, LEFT_DOWN | LEFT_UP);
    side->starport_ordered[TRIKE] = 0;
    int orders = f.world->orders.count;
    frame(&f, cancel_x, cancel_y, LEFT_DOWN);
    EXPECT(f.interface->sidebar_page == PAGE_BUILD && f.world->orders.count == orders && !interface_said(f.interface, MESSAGE_CANCELLED));
    EXPECT(interface_button_visible(f.interface, UI_BUTTON_PAGE_STARPORT));
    frame(&f, cancel_x, cancel_y, LEFT_UP);
    frame(&f, tab_x, tab_y, LEFT_DOWN | LEFT_UP);
    side->starport_ordered[TRIKE] = 1;
    frame(&f, cancel_x, cancel_y, LEFT_DOWN | LEFT_UP);
    EXPECT(last_order(f.world)->type == ORDER_STARPORT_CANCEL && interface_said(f.interface, MESSAGE_CANCELLED));

    /* the offers: a release picks, a right click gives back; an empty slot
       or an order on its way sends nothing; elsewhere the right click clears
       the selection */
    frame(&f, tab_x, tab_y, LEFT_DOWN | LEFT_UP);
    frame(&f, BUILDING_COLUMN_X + 10, ICON_COLUMN_Y + 10, LEFT_DOWN);
    orders = f.world->orders.count;
    frame(&f, BUILDING_COLUMN_X + 10, ICON_COLUMN_Y + 10, LEFT_UP);
    EXPECT(f.world->orders.count == orders + 1 && last_order(f.world)->type == ORDER_STARPORT_PICK && last_order(f.world)->list[0] == TRIKE);
    frame(&f, BUILDING_COLUMN_X + 10, ICON_COLUMN_Y + 10, RIGHT_DOWN);
    EXPECT(last_order(f.world)->type == ORDER_STARPORT_UNPICK && last_order(f.world)->list[0] == TRIKE);
    orders = f.world->orders.count;
    frame(&f, UNIT_COLUMN_X + 10, ICON_COLUMN_Y + 10, LEFT_DOWN | LEFT_UP);
    frame(&f, UNIT_COLUMN_X + 10, ICON_COLUMN_Y + 10, RIGHT_DOWN);
    side->starport_order_pending = true;
    frame(&f, BUILDING_COLUMN_X + 10, ICON_COLUMN_Y + 10, LEFT_DOWN | LEFT_UP);
    frame(&f, BUILDING_COLUMN_X + 10, ICON_COLUMN_Y + 10, RIGHT_DOWN);
    EXPECT(f.world->orders.count == orders);
    side_object(side, side_first(side, OBJECT_BUILDING))->as.building.selected = 1;
    frame(&f, 490, 300, RIGHT_DOWN);
    EXPECT(selected_building(f.world) == NO_OBJECT && f.interface->sidebar_page == PAGE_STARPORT);
    release_fixture(&f);
}

/* 0x42bf18 and 0x42cb6b: the radar moves the view while the left button
   is held with nothing selected, and orders selected units on the
   release. */
static void test_radar(void)
{
    Fixture f = fixture();
    Side *side = &f.world->sides[0];
    building_spawn(f.world, 0, OUTPOST, 10, 10, true, false, true);
    side->power_ratio = 100;
    int offset = (RADAR_SIZE - f.world->map.width) / 2;
    int x = RADAR_X + offset + 20, y = RADAR_Y + offset + 15;
    /* held, nothing selected: the view follows the pointer every frame */
    frame(&f, x, y, LEFT_DOWN);
    EXPECT(f.interface->view.scroll_x == 20 * TILE_PIXELS - VIEW_WIDTH / 2 && f.interface->view.scroll_y == 15 * TILE_PIXELS - VIEW_HEIGHT / 2);
    frame(&f, x + 2, y, LEFT_HELD);
    EXPECT(f.interface->view.scroll_x == 22 * TILE_PIXELS - VIEW_WIDTH / 2);
    frame(&f, x + 10, y, LEFT_HELD);    /* clamped at the map's end */
    EXPECT(f.interface->view.scroll_x == f.world->map.width * TILE_PIXELS - VIEW_WIDTH);
    frame(&f, x, y, LEFT_UP);
    EXPECT(f.world->orders.count == 0);
    /* the cell at the picture's left edge is outside (strict test) */
    f.interface->view.scroll_x = 100;
    frame(&f, RADAR_X + offset, y, LEFT_DOWN);
    EXPECT(f.interface->view.scroll_x == 100);
    frame(&f, RADAR_X + offset, y, LEFT_UP);
    /* a drag begun in the view does not move it there; only the drag's
       own edge scroll right of the view runs (0x42bc1b) */
    frame(&f, 300, 300, LEFT_DOWN);
    frame(&f, x, y, LEFT_HELD);
    EXPECT(f.interface->view.scroll_x == 100 + SCROLL_STEP);
    frame(&f, x, y, LEFT_UP);
    f.interface->view.scroll_x = 100;
    /* units selected: no view move; the release orders them to the cell */
    unit_spawn(f.world, 0, TRIKE, 3, 3, 3, 3, 0, 0);
    side_object(side, side_first(side, OBJECT_UNIT))->as.unit.selected = 1;
    int orders = f.world->orders.count;
    frame(&f, x, y, LEFT_DOWN);
    EXPECT(f.interface->view.scroll_x == 100 && f.world->orders.count == orders);
    frame(&f, x, y, LEFT_UP);
    EXPECT(last_order(f.world)->type == ORDER_MOVE && last_order(f.world)->tile_x == 20 && last_order(f.world)->tile_y == 15);
    EXPECT(speech_of_kind(f.interface, SPEECH_UNIT_RESPONSE) == 1 && f.interface->speech[f.interface->speech_count - 1].confirm);
    /* the score panel takes neither */
    f.world->game_type = GAME_SKIRMISH;
    f.interface->map_toggle = true;
    orders = f.world->orders.count;
    frame(&f, x, y, LEFT_DOWN | LEFT_UP);
    EXPECT(f.world->orders.count == orders);
    release_fixture(&f);
}

/* 0x43da97, 0x43d08b: a pick without money waits on hold with LOWMONEY,
   queued without the 2000-tick interval. */
static void test_low_money(void)
{
    Fixture f = fixture();
    Side *side = &f.world->sides[0];
    side->cash = side->spice = 0;
    side->cash_drip = 0;
    while (world_next_message(f.world) != MESSAGE_NONE) {}
    EXPECT(production_pick_building(f.world, side, 1) && side->building_build.on_hold);
    EXPECT(world_next_message(f.world) == MESSAGE_LOW_MONEY_AT_ONCE);
    EXPECT(production_pick_unit(f.world, side, TRIKE));
    EXPECT(world_next_message(f.world) == MESSAGE_LOW_MONEY_AT_ONCE);
    release_fixture(&f);
}

/* 0x40e700: the build page's blink counter steps 0..40 while the page is drawn. */
static void test_build_blink(void)
{
    Fixture f = fixture();
    f.interface->build_blink = 39;
    frame(&f, 300, 300, NONE);
    EXPECT(f.interface->build_blink == 40);
    frame(&f, 300, 300, NONE);
    EXPECT(f.interface->build_blink == 0);
    release_fixture(&f);
}

/* gPlacementFits_50efad is written only by the footprint draw of the
   placement mode (0x4104fb): outside it the last result stays. The icon
   columns' drawn rows follow the scroll only while the build page is
   drawn (0x43101b). */
static void test_draw_time_state(void)
{
    Fixture f = fixture();
    f.interface->placement_valid = true;
    f.interface->cursor_mode = CURSOR_MODE_NORMAL;
    frame(&f, 300, 300, NONE);
    EXPECT(f.interface->placement_valid);
    f.interface->sidebar_page = PAGE_UPGRADE;
    f.interface->building_scroll = 0;
    f.interface->building_scroll_drawn = 3;
    frame(&f, 300, 300, NONE);
    EXPECT(f.interface->building_scroll_drawn == 3);
    release_fixture(&f);
}

/* With DUNE2000_DATA: the shipped Repair picture has see-through bytes
   that the hit test skips, and the build page labels read "HOLD" and
   "READY". */
static void test_real_data(void)
{
    const char *directory = getenv("DUNE2000_DATA");
    if (directory == NULL || directory[0] == 0) return;
    GameData *data = calloc(1, sizeof *data);
    char error[256];
    EXPECT(game_data_load(data, directory, error, sizeof error));
    int row = uib_find_key_nocase(&data->text, "Ready");
    EXPECT(row >= 0 && strcmp(data->text.entries[row].value, "READY") == 0);
    row = uib_find_key_nocase(&data->text, "Hold");
    EXPECT(row >= 0 && strcmp(data->text.entries[row].value, "HOLD") == 0);
    char path[1024];
    snprintf(path, sizeof path, "%s/UI_ENG.R8", directory);
    UiResource *ui = calloc(1, sizeof *ui);
    EXPECT(ui_resource_load(path, ui));
    World *world = make_world(data);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    const UiButtonImages *repair = &ui->buttons[UI_BUTTON_REPAIR];
    int clear = 0, solid_bytes = 0;
    for (int py = 0; py < repair->up.height; py++) {
        for (int px = 0; px < repair->up.width; px++) {
            bool opaque = repair->up.pixels[py * repair->up.width + px] != 0;
            EXPECT(interface_button_hit(interface, ui, UI_BUTTON_REPAIR, repair->x + px, repair->y + py) == opaque);
            if (opaque) solid_bytes++;
            else clear++;
        }
    }
    EXPECT(clear > 0 && solid_bytes > 0);
    free(interface);
    free(world);
    ui_resource_free(ui);
    free(ui);
    game_data_free(data);
    free(data);
}

int main(void)
{
    test_real_data();
    test_button_hit();
    test_build_page_release();
    test_build_page_right_click();
    test_starport_page();
    test_radar();
    test_low_money();
    test_build_blink();
    test_draw_time_state();
    puts("sidebar clicks: ok");
    return 0;
}
