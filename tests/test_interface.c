/* Orders and the interface mapping (spec 7.2, 11.4). */
#include "core/building.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "interface/interface.h"
#include "interface/tooltip.h"
#include "interface_support.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TRIKE = 0, HARVESTER = 1 };
enum { YARD = 0, WINDTRAP = 1 };

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->unit_count = 2;
    for (int i = 0; i < 2; i++) {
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
        u->selection_class = 1;
    }
    t->units[HARVESTER].special_kind = KIND_HARVESTER;
    t->building_count = 2;
    for (int i = 0; i < 2; i++) {
        BuildingTemplate *b = &t->buildings[i];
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
        b->initial_flags = BUILDING_REAL;
        for (int level = 0; level < 4; level++) { b->cost[level] = 300; b->build_step[level] = 2304; }
    }
    t->buildings[YARD].kind = BUILDING_KIND_CONSTRUCTION_YARD;
    t->buildings[YARD].type_id = 0;
    t->buildings[YARD].tech_level[0] = 9;          /* a yard lets the side build (0x454e44) */
    t->buildings[YARD].prerequisite1 = 0;          /* a second yard needs a yard */
    t->buildings[YARD].prerequisite1_houses = 0xff;
    t->buildings[WINDTRAP].prerequisite1 = 0;
    t->buildings[WINDTRAP].prerequisite1_houses = 0xff;
    t->buildings[YARD].power = 30;
    t->buildings[WINDTRAP].kind = 1 + 100;
    t->buildings[WINDTRAP].type_id = 3;
    t->buildings[WINDTRAP].power = -100;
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
    world->sides[0].tech_level = 9;
    /* scored like a campaign: the side alone on the map would win the
       skirmish at once (0x43b9c0) and the outcome would take the keys */
    world->game_type = GAME_CAMPAIGN;
    return world;
}

static UiResource *make_ui(void)
{
    UiResource *ui = calloc(1, sizeof *ui);
    static const int positions[UI_BUTTON_COUNT][4] = {
        {502, 374, 28, 24}, {531, 373, 28, 24}, {566, 374, 28, 24}, {595, 373, 28, 24}, {493, 138, 32, 32},
        {518, 138, 32, 32}, {549, 141, 24, 24}, {573, 138, 32, 32}, {599, 138, 32, 32}, {499, 167, 62, 16},
        {563, 167, 62, 16}, {0, 0, 62, 20}, {499, 167, 62, 16}, {563, 167, 62, 16}, {501, 374, 122, 26}};
    /* every picture byte solid, so a button is hit over its whole rectangle
       (0x42af20 tests the state-1 picture's byte under the point) */
    static uint8_t solid[122 * 26];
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

static void run(World *world, int ticks)
{
    for (int i = 0; i < ticks; i++) world_tick(world);
}

static void test_order_queue(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    uint16_t trike = unit_spawn(world, 0, TRIKE, 2, 2, 2, 2, 0, 0);
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_MOVE;
    order.tile_x = 10;
    order.tile_y = 2;
    order.count = 1;
    order.list[0] = (int16_t)trike;
    EXPECT(orders_queue(world, &order) && world->orders.count == 1);
    const Unit *unit = &side_object(&world->sides[0], trike)->as.unit;
    run(world, ORDER_LATENCY_SINGLE - 1);
    EXPECT(unit->state == UNIT_STATE_IDLE && world->orders.count == 1);    /* not yet due */
    run(world, 2);
    EXPECT(unit->state == UNIT_STATE_TRAVEL && world->orders.count == 0);
    run(world, 400);
    EXPECT(unit->tile_x == 10 && unit->state == UNIT_STATE_IDLE);
    free(world);
    free(data);
}

static void test_selection_and_clicks(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    UiResource *ui = make_ui();
    uint16_t trike = unit_spawn(world, 0, TRIKE, 3, 3, 3, 3, 0, 0);
    uint16_t enemy = unit_spawn(world, 1, TRIKE, 6, 3, 6, 3, 0, 0);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    InputState input = {0};
    int side;
    uint16_t index;
    EXPECT(interface_object_at(world, &interface->view, 3 * 32 + 16, VIEW_TOP + 3 * 32 + 16, &side, &index) == OBJECT_UNIT);
    EXPECT(side == 0 && index == trike);
    EXPECT(interface_object_at(world, &interface->view, 10 * 32, VIEW_TOP + 10 * 32, &side, &index) == OBJECT_FREE);
    /* click the own trike: selected; click the enemy: attack order; click ground: move order.
       A click on a hidden cell only moves units (0x42d1ad), so the trike's cell is revealed. */
    map_cell(&world->map, 3, 3)->shroud = 0;
    input.mouse_x = 3 * 32 + 16;
    input.mouse_y = VIEW_TOP + 3 * 32 + 16;
    input.left_pressed = true;
    step_interface(interface, world, &input, ui);
    input.left_pressed = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    EXPECT(only_selected(world, trike));
    EXPECT(side_object(&world->sides[0], trike)->as.unit.selected == 1);
    input.left_released = false;
    input.mouse_x = 6 * 32 + 16;
    input.mouse_y = VIEW_TOP + 3 * 32 + 16;
    step_interface(interface, world, &input, ui);
    /* under the shroud the cursor hides the enemy: move (0x42b3e4) */
    EXPECT(interface->cursor_id == CURSOR_MOVE);
    map_cell(&world->map, 6, 3)->shroud = 0;
    step_interface(interface, world, &input, ui);
    /* the fixture's trike carries no weapon: the "no action" cursor (0x4a24f0) */
    EXPECT(interface->cursor_id == CURSOR_NO_ACTION);
    input.left_pressed = true;
    step_interface(interface, world, &input, ui);
    input.left_pressed = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    /* the attack generator takes armed units only (0x441138): nothing queued */
    EXPECT(world->orders.count == 0 && side_object(&world->sides[1], enemy)->as.unit.flash_countdown == 7);
    data->templates.units[TRIKE].primary_weapon = 0;
    input.left_released = false;
    input.left_pressed = true;
    step_interface(interface, world, &input, ui);
    input.left_pressed = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    data->templates.units[TRIKE].primary_weapon = 0xff;
    EXPECT(world->orders.count == 1 && world->orders.orders[0].type == ORDER_ATTACK_UNIT
           && world->orders.orders[0].target_index == enemy && world->orders.orders[0].target_side == 1);
    input.left_released = false;
    input.mouse_x = 10 * 32;
    input.mouse_y = VIEW_TOP + 10 * 32;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->cursor_id == CURSOR_MOVE);
    input.left_pressed = true;
    step_interface(interface, world, &input, ui);
    input.left_pressed = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    EXPECT(world->orders.count == 2 && world->orders.orders[1].type == ORDER_MOVE && world->orders.orders[1].tile_x == 10);
    /* a drag box over both units selects only the own one */
    input.left_released = false;
    input.mouse_x = 0; input.mouse_y = VIEW_TOP + 2 * 32; input.left_pressed = true;
    step_interface(interface, world, &input, ui);
    input.left_pressed = false;
    input.mouse_x = 8 * 32; input.mouse_y = VIEW_TOP + 5 * 32; input.left_released = true;
    step_interface(interface, world, &input, ui);
    EXPECT(only_selected(world, trike));
    /* control groups and the stop key */
    input.left_released = false;
    input.ctrl = true;
    input.pressed[KEY_DIGIT_1] = input.held[KEY_DIGIT_1] = true;
    step_interface(interface, world, &input, ui);
    EXPECT(side_object(&world->sides[0], trike)->as.unit.group == 1);
    input.ctrl = false;
    input.pressed[KEY_DIGIT_1] = input.held[KEY_DIGIT_1] = false;
    step_interface(interface, world, &input, ui);
    /* a plain digit (held, 0x42dc0a) selects the group again */
    input.right_pressed = true;    /* deselect */
    step_interface(interface, world, &input, ui);
    input.right_pressed = false;
    input.held[KEY_DIGIT_1] = true;
    step_interface(interface, world, &input, ui);
    EXPECT(only_selected(world, trike));
    input.held[KEY_DIGIT_1] = false;
    input.pressed[KEY_S] = true;
    step_interface(interface, world, &input, ui);
    /* 0x4415e0 quirk: the unit record, then the building record from the
       same counter, so a selected unit alone gives orders 0x1c and 0x1d */
    const Order *stop = &world->orders.orders[world->orders.count - 2];
    EXPECT(stop[0].type == ORDER_STOP_UNITS && stop[0].count == 1 && stop[0].list[0] == (int16_t)trike);
    EXPECT(stop[1].type == ORDER_STOP_BUILDINGS && stop[1].count == 1 && stop[1].list[0] == (int16_t)trike);
    free(interface);
    free(ui);
    free(world);
    free(data);
}

static void test_sidebar(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    UiResource *ui = make_ui();
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    production_recompute_buildable(world, &world->sides[0]);    /* the icon lists the input reads */
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    EXPECT(interface_button_hit(interface, ui, UI_BUTTON_REPAIR, 500, 150));
    EXPECT(!interface_button_hit(interface, ui, UI_BUTTON_SELL, 500, 150));
    /* no upgrade possible and no starport: neither tab shows (0x431313) */
    EXPECT(!interface_button_hit(interface, ui, UI_BUTTON_PAGE_BUILD, 510, 170));
    interface->button_state[UI_BUTTON_PAGE_BUILD] = 1;
    EXPECT(interface_button_hit(interface, ui, UI_BUTTON_PAGE_BUILD, 510, 170));
    interface->button_state[UI_BUTTON_PAGE_BUILD] = 0;
    /* the icon area is strict: 501 < x < 623, 184 < y < 372 (0x42c8a2) */
    EXPECT(interface_in_icon_area(BUILDING_COLUMN_X + 1, ICON_COLUMN_Y + 1) && interface_in_icon_area(622, 371));
    EXPECT(!interface_in_icon_area(BUILDING_COLUMN_X, 200) && !interface_in_icon_area(560, ICON_COLUMN_Y)
           && !interface_in_icon_area(623, 200) && !interface_in_icon_area(560, 372));
    int types[TYPE_COUNT];
    EXPECT(interface_buildable_buildings(world, 0, types, TYPE_COUNT) == 2 && types[0] == 0 && types[1] == 3);
    /* the windtrap icon: nothing on the press, a build pick of the icon's
       template on the release (0x42ca45); the record fills after the latency */
    InputState input = {0};
    input.mouse_x = BUILDING_COLUMN_X + 10;
    input.mouse_y = ICON_COLUMN_Y + ICON_PITCH + 10;
    input.left_pressed = true;
    step_interface(interface, world, &input, ui);
    EXPECT(world->orders.count == 0);
    input.left_pressed = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    input.left_released = false;
    EXPECT(world->orders.count == 1 && world->orders.orders[0].type == ORDER_BUILD_PICK && world->orders.orders[0].list[0] == WINDTRAP);
    run(world, ORDER_LATENCY_SINGLE + 1);
    EXPECT(world->sides[0].building_build.type == WINDTRAP);
    /* the repair button toggles the cursor mode; a right click leaves it
       (0x42c092), Escape opens the in-game menu instead (0x431567) */
    input.left_pressed = false;
    input.mouse_x = 500;
    input.mouse_y = 150;
    input.left_pressed = true;
    step_interface(interface, world, &input, ui);
    input.left_pressed = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->cursor_mode == CURSOR_MODE_REPAIR);
    input.left_released = false;
    input.pressed[KEY_ESCAPE] = true;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->cursor_mode == CURSOR_MODE_REPAIR && interface->menu_requested);
    interface->menu_requested = false;
    input.pressed[KEY_ESCAPE] = false;
    input.right_pressed = true;
    step_interface(interface, world, &input, ui);
    input.right_pressed = false;
    EXPECT(interface->cursor_mode == CURSOR_MODE_NORMAL);
    /* T switches repair mode on without toggling (0x42db2d); Space opens the menu too */
    input.pressed[KEY_T] = true;
    step_interface(interface, world, &input, ui);
    step_interface(interface, world, &input, ui);
    input.pressed[KEY_T] = false;
    EXPECT(interface->cursor_mode == CURSOR_MODE_REPAIR);
    input.pressed[KEY_SPACE] = true;
    step_interface(interface, world, &input, ui);
    input.pressed[KEY_SPACE] = false;
    EXPECT(interface->menu_requested);
    interface->menu_requested = false;
    interface->cursor_mode = CURSOR_MODE_NORMAL;
    /* the building column scrolls when it holds more than four icons
       (the count +0x260b4 against the scroll row, 0x42c3b0) */
    for (int t = 2; t < 7; t++) {
        world->sides[0].building_icons[t] = WINDTRAP;
    }
    world->sides[0].building_icon_count = 7;
    input = (InputState){0};
    input.mouse_x = ui->buttons[UI_BUTTON_SCROLL_BUILDINGS_DOWN].x + 2;
    input.mouse_y = ui->buttons[UI_BUTTON_SCROLL_BUILDINGS_DOWN].y + 2;
    input.left_pressed = true;
    step_interface(interface, world, &input, ui);
    /* it scrolls on the press (0x42c391) and shows held down until the release */
    EXPECT(interface->building_scroll == 1 && interface->building_scroll_drawn == 0);    /* drawn half-way this frame (0x40e6e2) */
    EXPECT(interface->speech_count == 1 && sample_played(interface, "S_ICONSCROLL"));
    EXPECT(interface->button_state[UI_BUTTON_SCROLL_BUILDINGS_DOWN] == 2);
    input.left_pressed = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->building_scroll == 1 && interface->speech_count == 0);
    EXPECT(interface->button_state[UI_BUTTON_SCROLL_BUILDINGS_DOWN] == 1);
    input.left_released = false;
    /* placement: adjacent to the yard only */
    EXPECT(interface_placement_valid(world, 0, WINDTRAP, 4, 2));
    EXPECT(!interface_placement_valid(world, 0, WINDTRAP, 20, 20));
    EXPECT(!interface_placement_valid(world, 0, WINDTRAP, 2, 2));
    free(interface);
    free(ui);
    free(world);
    free(data);
}

/* Placement with a unit in the area (0x40fda0 / 0x4100b0 / 0x43dc40): a
   building is refused, a concrete slab is accepted and laid around the unit,
   with that cell left bare. */
static void test_placement_around_units(void)
{
    GameData *data = make_data();
    enum { CONCRETE = 2 };
    data->templates.building_count = 3;
    BuildingTemplate *slab = &data->templates.buildings[CONCRETE];
    *slab = data->templates.buildings[WINDTRAP];
    slab->kind = BUILDING_KIND_CONCRETE;
    slab->type_id = 1;
    slab->power = 0;
    World *world = make_world(data);
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    unit_spawn(world, 0, HARVESTER, 5, 3, 5, 3, 0, 0);    /* one cell of the 2 x 2 area at (4, 2) */
    bool valid;
    uint16_t cells = interface_placement_cells(world, 0, WINDTRAP, 4, 2, &valid);
    EXPECT(!valid && cells == (0x0033 & ~(1u << 5)));      /* only the unit's cell is red */
    cells = interface_placement_cells(world, 0, CONCRETE, 4, 2, &valid);
    EXPECT(valid && cells == (0x0033 & ~(1u << 5)));
    building_lay_concrete(world, 0, CONCRETE, slab->solid_mask, 4, 2);
    /* a slab lifts the shroud over its cells (0x435fe0), in the dark too */
    EXPECT(!shroud_is_revealed(map_cell(&world->map, 20, 20)) && !shroud_is_revealed(map_cell(&world->map, 21, 21)));
    building_lay_concrete(world, 0, CONCRETE, slab->solid_mask, 20, 20);
    EXPECT(shroud_is_revealed(map_cell(&world->map, 20, 20)) && shroud_is_revealed(map_cell(&world->map, 21, 21)));
    EXPECT((map_cell(&world->map, 4, 2)->flags & CELL_CONCRETE) && (map_cell(&world->map, 5, 2)->flags & CELL_CONCRETE));
    EXPECT((map_cell(&world->map, 4, 3)->flags & CELL_CONCRETE) && !(map_cell(&world->map, 5, 3)->flags & CELL_CONCRETE));
    /* the rest is slabbed now and the bare cell holds the unit: nothing left to lay */
    cells = interface_placement_cells(world, 0, CONCRETE, 4, 2, &valid);
    EXPECT(!valid && cells == 0);
    free(world);
    free(data);
}

/* Tooltips (0x4333a0): sidebar icons at once with name and price, the map
   and the buttons after the pointer rested 18 frames, hidden when it moves. */
static void test_tooltips(void)
{
    GameData *data = make_data();
    snprintf(data->templates.building_type_names[0], NAME_FIELD, "CONSTRUCTION_YARD");
    snprintf(data->templates.building_type_names[3], NAME_FIELD, "WIND_TRAP");
    static UibEntry entries[] = {{"None", "", {0, 0}}, {"Wind_Trap", "Wind Trap", {0, 0}},
                                 {"Construction_Yard", "Construction Yard", {0, 0}}, {"Repair", "Repair", {0, 0}},
                                 {"Unrevealed", "Unrevealed Terrain", {0, 0}}, {"Spice", "Spice", {0, 0}},
                                 {"EnemyUnit", "Enemy Unit", {0, 0}}};
    UibTable text = {NULL, entries, sizeof entries / sizeof entries[0]};
    static TileAttributes attributes;
    for (int i = 0; i < 800; i++) attributes.text_id[i] = -1;
    attributes.text_id[7] = 5;
    static Font font;
    font.spacing = 6;          /* no glyphs: every character is 6 pixels wide */
    font.space_advance = 6;
    font.line_height = 10;
    static uint8_t font_map[256];
    World *world = make_world(data);
    UiResource *ui = make_ui();
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    Tooltip tooltip;
    tooltip_init(&tooltip);
    const TooltipSources sources = {ui, &attributes, &text, &font, font_map};

    /* the windtrap icon (row 1 of the building column): at once, left of the column */
    interface->hover_x = BUILDING_COLUMN_X + 10;
    interface->hover_y = ICON_COLUMN_Y + ICON_PITCH + 10;
    tooltip_update(&tooltip, interface, world, &sources);
    char price[16];
    snprintf(price, sizeof price, "$%d", (int)production_building_cost(world, &world->sides[0], WINDTRAP, 0));
    EXPECT(tooltip.visible && strcmp(tooltip.text, "Wind Trap") == 0 && strcmp(tooltip.price, price) == 0);
    EXPECT(tooltip.name_box.right == BUILDING_COLUMN_X && tooltip.price_box.top == tooltip.name_box.bottom - 1);
    EXPECT(tooltip.name_box.bottom - tooltip.name_box.top == 12);

    /* a shrouded map cell: nothing until the pointer rested 18 frames */
    interface->hover_x = 300;
    interface->hover_y = 300;
    tooltip_update(&tooltip, interface, world, &sources);    /* the pointer arrives */
    EXPECT(!tooltip.visible && tooltip.rest_frames == 0);
    for (int f = 1; f < TOOLTIP_REST_FRAMES; f++) tooltip_update(&tooltip, interface, world, &sources);
    EXPECT(!tooltip.visible);
    tooltip_update(&tooltip, interface, world, &sources);
    EXPECT(tooltip.visible && strcmp(tooltip.text, "Unrevealed Terrain") == 0 && tooltip.price[0] == 0);
    EXPECT(tooltip.name_box.left == 314 && tooltip.name_box.top == 314);
    /* moving hides it and the rest starts again */
    interface->hover_x = 301;
    tooltip_update(&tooltip, interface, world, &sources);
    EXPECT(!tooltip.visible && tooltip.rest_frames == 0);

    /* a revealed cell shows its terrain name in grey */
    world->map.cells[9 * world->map.width + 9].shroud = 0;
    world->map.cells[9 * world->map.width + 9].tile = 7;
    interface->hover_x = 9 * TILE_PIXELS + 4;
    interface->hover_y = VIEW_TOP + 9 * TILE_PIXELS + 4;
    for (int f = 0; f <= TOOLTIP_REST_FRAMES; f++) tooltip_update(&tooltip, interface, world, &sources);
    EXPECT(tooltip.visible && tooltip.terrain && strcmp(tooltip.text, "Spice") == 0);

    /* a unit on the cell (UnitAtPoint 0x4a1e70, cloaked ones found too): an
       enemy's gives "EnemyUnit", a cloaked enemy's no tip at all (0x433658) */
    uint16_t enemy = unit_spawn(world, 1, TRIKE, 12, 8, 12, 8, 0, 0);
    world->diplomacy[0][1] = 1;
    world->map.cells[8 * world->map.width + 12].shroud = 0;
    interface->hover_x = 12 * TILE_PIXELS + 16;
    interface->hover_y = VIEW_TOP + 8 * TILE_PIXELS + 16;
    for (int f = 0; f <= TOOLTIP_REST_FRAMES; f++) tooltip_update(&tooltip, interface, world, &sources);
    EXPECT(tooltip.visible && strcmp(tooltip.text, "Enemy Unit") == 0);
    side_object(&world->sides[1], enemy)->as.unit.flags |= UNIT_HIDDEN;
    tooltip_update(&tooltip, interface, world, &sources);
    EXPECT(!tooltip.visible);

    /* the repair button: after the rest, left of the button on the row at y 160 */
    interface->hover_x = 500;
    interface->hover_y = 150;
    for (int f = 0; f <= TOOLTIP_REST_FRAMES; f++) tooltip_update(&tooltip, interface, world, &sources);
    EXPECT(tooltip.visible && strcmp(tooltip.text, "Repair") == 0);
    EXPECT(tooltip.name_box.right == ui->buttons[UI_BUTTON_REPAIR].x && tooltip.name_box.top == 160);
    /* none while the button is held down (0x42af20 needs the up state) */
    interface->button_state[UI_BUTTON_REPAIR] = 2;
    interface->hover_x = 501;
    for (int f = 0; f <= TOOLTIP_REST_FRAMES; f++) tooltip_update(&tooltip, interface, world, &sources);
    EXPECT(!tooltip.visible);
    interface->button_state[UI_BUTTON_REPAIR] = 1;
    free(interface);
    free(ui);
    free(world);
    free(data);
}

/* Edge scrolling (0x42bc1b..0x42be85): the arrow cursor of the direction,
   its barred twin at the map's end, diagonals only when both directions
   move; the arrow keys leave the map alone (0x4e6cc8 is set in retail). */
static void test_edge_scroll(void)
{
    GameData *data = make_data();
    World *world = make_world(data);    /* 32 x 32 tiles: 1024 px each way */
    UiResource *ui = make_ui();
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    InputState input = {0};
    input.mouse_x = 0;
    input.mouse_y = 200;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->view.scroll_x == 0 && interface->cursor_id == CURSOR_END_LEFT);
    input.mouse_x = SCREEN_WIDTH - 1;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->view.scroll_x == SCROLL_STEP && interface->cursor_id == CURSOR_SCROLL_RIGHT);
    input.mouse_y = SCREEN_HEIGHT - 1;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->cursor_id == CURSOR_SCROLL_DOWN_RIGHT);
    input.mouse_x = 0;
    input.mouse_y = 0;
    interface->view.scroll_x = 0;
    interface->view.scroll_y = 0;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->cursor_id == CURSOR_END_UP_LEFT);
    /* the view stops at the far end too */
    input.mouse_x = SCREEN_WIDTH - 1;
    input.mouse_y = 200;
    for (int i = 0; i < 64; i++) step_interface(interface, world, &input, ui);
    EXPECT(interface->view.scroll_x == 32 * TILE_PIXELS - VIEW_WIDTH && interface->cursor_id == CURSOR_END_RIGHT);
    /* arrow keys: no map scroll */
    input.mouse_x = 300;
    input.mouse_y = 200;
    int before_x = interface->view.scroll_x, before_y = interface->view.scroll_y;
    input.key_left = input.key_down = true;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->view.scroll_x == before_x && interface->view.scroll_y == before_y);
    free(interface);
    free(ui);
    free(world);
    free(data);
}

/* The ground cursor table 0x42b72e..0x42b78f: what a selection may do on a
   cell holding nothing, by the cell's walk-on / drive-on bits. */
static void test_ground_cursor(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    UiResource *ui = make_ui();
    uint16_t trike = unit_spawn(world, 0, TRIKE, 3, 3, 3, 3, 0, 0);
    uint16_t harvester = unit_spawn(world, 0, HARVESTER, 4, 3, 4, 3, 0, 0);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    Side *mine = &world->sides[0];
    side_object(mine, trike)->as.unit.selected = 1;
    const uint32_t both = CELL_WALK_ON | CELL_DRIVE_ON;
    EXPECT(interface_ground_cursor(interface, world, both, false) == CURSOR_MOVE);
    EXPECT(interface_ground_cursor(interface, world, CELL_DRIVE_ON, false) == CURSOR_NO_ACTION);
    EXPECT(interface_ground_cursor(interface, world, CELL_WALK_ON, false) == CURSOR_NO_ACTION);   /* infantry only */
    EXPECT(interface_ground_cursor(interface, world, 0, false) == CURSOR_NO_ACTION);              /* cliff */
    EXPECT(interface_ground_cursor(interface, world, both | 0x100000, false) == CURSOR_MOVE);     /* spice, no harvesters */
    EXPECT(interface_ground_cursor(interface, world, both, true) == CURSOR_MOVE);                 /* Ctrl, unarmed */
    /* an armed unit with Ctrl attacks any ground, even a cliff */
    data->templates.units[TRIKE].primary_weapon = 0;
    EXPECT(interface_ground_cursor(interface, world, 0, true) == CURSOR_ATTACK);
    data->templates.units[TRIKE].primary_weapon = 0xff;
    /* spice with only harvesters selected: the attack (harvest) cursor */
    side_object(mine, trike)->as.unit.selected = 0;
    side_object(mine, harvester)->as.unit.selected = 1;
    EXPECT(interface_ground_cursor(interface, world, both | 0x100000, false) == CURSOR_ATTACK);
    EXPECT(interface_ground_cursor(interface, world, both, false) == CURSOR_MOVE);
    side_object(mine, trike)->as.unit.selected = 1;
    EXPECT(interface_ground_cursor(interface, world, both | 0x100000, false) == CURSOR_MOVE);
    /* any infantry in the selection turns the infantry-only cell grey */
    data->templates.units[TRIKE].infantry = 1;
    EXPECT(interface_ground_cursor(interface, world, CELL_WALK_ON, false) == CURSOR_INFANTRY_MOVE);
    EXPECT(interface_ground_cursor(interface, world, CELL_DRIVE_ON, false) == CURSOR_NO_ACTION);
    EXPECT(interface_ground_cursor(interface, world, 0, false) == CURSOR_NO_ACTION);
    data->templates.units[TRIKE].infantry = 0;
    /* through the frame update: a revealed cliff refuses a vehicle, the shroud hides it */
    side_object(mine, harvester)->as.unit.selected = 0;
    MapCell *cliff = map_cell(&world->map, 9, 9);
    cliff->flags &= ~(uint32_t)(CELL_WALK_ON | CELL_DRIVE_ON);
    InputState input = {0};
    input.mouse_x = 9 * 32 + 16;
    input.mouse_y = VIEW_TOP + 9 * 32 + 16;
    cliff->shroud = SHROUD_INITIAL;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->cursor_id == CURSOR_MOVE);
    cliff->shroud = 0;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->cursor_id == CURSOR_NO_ACTION);
    side_object(mine, trike)->as.unit.selected = 0;
    cliff->shroud = SHROUD_INITIAL;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->cursor_id == CURSOR_ARROW);
    free(interface);
    free(ui);
    free(world);
    free(data);
}

/* The MapToggle button (0x42c26a): outside the campaign the left button
   going down on it flips the score panel at once and shows the button down
   until the left button comes up (0x42c7f0); in the campaign it
   neither flips nor looks pressed. The score panel takes no radar clicks
   (0x42bf32, 0x42cb6b). */
/* The message ring in the original's order: AddMessage (0x40cf30) runs
   inside the tick, the next frame's draw drops one expired line (0x40cf09).
   With five lines held and the two oldest expired, the new line replaces
   the oldest first and the draw then drops the next one: four lines stay
   (the other order would keep five). */
static void test_message_line_order(void)
{
    GameData *data = make_data();
    UibEntry entry = {"Text", "a line", {0, 0}};
    data->text.entries = &entry;
    data->text.count = 1;
    World *world = make_world(data);
    UiResource *ui = make_ui();
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    for (int i = 0; i < MESSAGE_LINES; i++) interface_add_message_line(interface, "old", (uint32_t)i);
    world->ticks = 203;                       /* lines 0 to 2 expired (200, 201, 202 < 203) */
    world_announce_text(world, 0);
    InputState input = {0};
    interface_update(interface, world, &input, ui);
    const MessageLines *lines = &interface->message_lines;
    EXPECT(lines->count == MESSAGE_LINES - 1 && lines->tail == 2 && lines->head == 1);
    EXPECT(strcmp(lines->text[0], "a line") == 0 && lines->expiry[0] == 403);
    free(interface);
    free(ui);
    free(world);
    data->text.entries = NULL;
    free(data);
}

static void test_map_toggle(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    UiResource *ui = make_ui();
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    data->templates.buildings[YARD].kind = BUILDING_KIND_OUTPOST;    /* the radar is online */
    world->sides[0].power_ratio = 100;
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    InputState input = {0};
    input.mouse_x = ui->buttons[UI_BUTTON_MAP].x + 5;
    input.mouse_y = ui->buttons[UI_BUTTON_MAP].y + 5;

    /* campaign: nothing happens */
    input.left_pressed = input.left_held = true;
    step_interface(interface, world, &input, ui);
    EXPECT(!interface->map_toggle && interface->button_state[UI_BUTTON_MAP] == 1);
    input.left_pressed = input.left_held = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    EXPECT(!interface->map_toggle);

    /* skirmish: the press itself flips it; the release only shows the button up */
    world->game_type = GAME_SKIRMISH;
    input.left_released = false;
    input.left_pressed = input.left_held = true;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->map_toggle && interface->button_state[UI_BUTTON_MAP] == 2);
    input.left_pressed = false;
    step_interface(interface, world, &input, ui);    /* held: still down */
    EXPECT(interface->map_toggle && interface->button_state[UI_BUTTON_MAP] == 2);
    input.mouse_x = 300;                               /* released away from it: up again, no second flip */
    input.left_held = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->map_toggle && interface->button_state[UI_BUTTON_MAP] == 1);

    /* the right button coming up shows only the four scroll buttons up
       again (0x42c180 stops at button 3): the toggle stays down until the
       left button comes up */
    input.mouse_x = ui->buttons[UI_BUTTON_MAP].x + 5;
    input.left_released = false;
    input.left_pressed = input.left_held = true;
    step_interface(interface, world, &input, ui);
    EXPECT(!interface->map_toggle && interface->button_state[UI_BUTTON_MAP] == 2);
    input.left_pressed = false;
    input.right_released = true;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->button_state[UI_BUTTON_MAP] == 2);
    input.right_released = false;
    input.left_held = false;
    input.left_released = true;
    step_interface(interface, world, &input, ui);
    EXPECT(!interface->map_toggle && interface->button_state[UI_BUTTON_MAP] == 1);

    /* the held button moves the view on the map, not on the score panel */
    int offset = (RADAR_SIZE - world->map.width) / 2;
    input.mouse_x = RADAR_X + offset + 10;
    input.mouse_y = RADAR_Y + offset + 10;
    input.left_released = false;
    input.left_pressed = input.left_held = true;
    interface->map_toggle = true;
    interface->view.scroll_x = interface->view.scroll_y = 0;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->view.scroll_x == 0 && interface->view.scroll_y == 0);
    interface->map_toggle = false;
    step_interface(interface, world, &input, ui);
    EXPECT(interface->view.scroll_x != 0 || interface->view.scroll_y != 0);
    free(interface);
    free(ui);
    free(world);
    free(data);
}

int main(void)
{
    test_order_queue();
    test_message_line_order();
    test_map_toggle();
    test_selection_and_clicks();
    test_sidebar();
    test_tooltips();
    test_placement_around_units();
    test_edge_scroll();
    test_ground_cursor();
    return 0;
}
