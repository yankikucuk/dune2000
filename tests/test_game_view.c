/* The game view and its interface state (spec 4.8): move markers, message
   lines, box selection, craters, the selection pass and its counters. */
#include "core/building.h"
#include "core/combat.h"
#include "core/orders.h"
#include "core/unit.h"
#include "interface/game_view.h"
#include "interface/hud.h"
#include "interface/interface.h"
#include "render/map_view.h"
#include "interface_support.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

enum { TRIKE = 0, HELI = 1 };
enum { PUFF_FRAMES = 4 };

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
    t->building_count = 1;
    BuildingTemplate *b = &t->buildings[0];
    b->hit_points = 1000;
    b->house_mask = 0xff;
    b->footprint = 0x0033;
    b->solid_mask = 0x0033;
    b->prerequisite1 = -1;
    b->prerequisite2 = -1;
    b->death_explosion = 0xff;
    b->initial_flags = BUILDING_REAL;
    b->element = -1;
    b->turret_element = -1;
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    t->explosion_count = 2;
    strcpy(t->explosions[1].name, "EX_PUFF");
    t->explosion_frames[1] = PUFF_FRAMES;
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

/* 0x43e780 / 0x40fa00: ten records, a free one first, otherwise the one
   furthest into the animation restarts (keeping its delay); each frame
   shows for three draws. */
static void test_move_markers(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    EXPECT(interface->puff_type == 1 && interface_move_marker_frames(interface, world) == PUFF_FRAMES);
    for (int i = 0; i < MOVE_MARKER_COUNT; i++) EXPECT(interface->move_markers[i].frame == PUFF_FRAMES);
    interface_add_move_marker(interface, world, 100, 200);
    EXPECT(interface->move_markers[0].x == 100 && interface->move_markers[0].y == 200 && interface->move_markers[0].frame == 0);
    interface_advance_move_markers(interface, world);
    interface_advance_move_markers(interface, world);
    EXPECT(interface->move_markers[0].frame == 0 && interface->move_markers[0].delay == 2);
    interface_advance_move_markers(interface, world);
    EXPECT(interface->move_markers[0].frame == 1 && interface->move_markers[0].delay == 0);
    for (int i = 0; i < 9; i++) interface_advance_move_markers(interface, world);
    EXPECT(interface->move_markers[0].frame == PUFF_FRAMES);    /* free again */
    /* all ten busy: the furthest one (the first of equals) is reused */
    for (int i = 0; i < MOVE_MARKER_COUNT; i++) interface_add_move_marker(interface, world, i, i);
    interface->move_markers[3].frame = 2;
    interface->move_markers[3].delay = 1;
    interface->move_markers[7].frame = 2;
    interface_add_move_marker(interface, world, 50, 60);
    EXPECT(interface->move_markers[3].x == 50 && interface->move_markers[3].frame == 0 && interface->move_markers[3].delay == 1);
    EXPECT(interface->move_markers[7].x == 7);
    free(interface);
    free(world);
    free(data);
}

/* 0x40cf30 / 0x40d040: five lines, the oldest replaced, one expired line
   dropped per frame once the tick passed add + 200. */
static void test_message_lines(void)
{
    Interface *interface = calloc(1, sizeof *interface);
    MessageLines *lines = &interface->message_lines;
    for (int i = 0; i < 6; i++) {
        char text[8];
        snprintf(text, sizeof text, "m%d", i);
        interface_add_message_line(interface, text, (uint32_t)(10 * i));
    }
    EXPECT(lines->count == MESSAGE_LINES && lines->head == 1 && lines->tail == 1);
    EXPECT(strcmp(lines->text[0], "m5") == 0 && strcmp(lines->text[lines->tail], "m1") == 0);
    interface_expire_message_line(interface, 10 + MESSAGE_LINE_TICKS);       /* not yet past */
    EXPECT(lines->count == 5);
    interface_expire_message_line(interface, 500);                           /* one per call */
    EXPECT(lines->count == 4 && strcmp(lines->text[lines->tail], "m2") == 0);
    char long_text[300];
    memset(long_text, 'x', sizeof long_text - 1);
    long_text[sizeof long_text - 1] = 0;
    interface_add_message_line(interface, long_text, 0);
    EXPECT(strlen(lines->text[1]) == MESSAGE_LINE_SIZE - 1);
    free(interface);
}

/* 0x4a26e0 through a drag: strict bounds in map pixels, an empty box
   keeps the selection, aircraft count but are not selected, and the box
   ends any cursor mode. */
static void test_box_select(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    static UiResource ui;
    uint16_t trike = unit_spawn(world, 0, TRIKE, 3, 3, 3, 3, 0, 0);
    uint16_t other = unit_spawn(world, 0, TRIKE, 9, 9, 9, 9, 0, 0);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    InputState input = {0};
    /* select the far trike with a box around it */
    input.mouse_x = 9 * 32; input.mouse_y = VIEW_TOP + 9 * 32; input.left_pressed = true;
    step_interface(interface, world, &input, &ui);
    input.left_pressed = false;
    input.mouse_x = 10 * 32; input.mouse_y = VIEW_TOP + 10 * 32; input.left_released = true;
    step_interface(interface, world, &input, &ui);
    EXPECT(only_selected(world, other));
    EXPECT(speech_of_kind(interface, SPEECH_UNIT_RESPONSE) == 1 && !interface->speech[0].confirm);
    /* an empty box keeps it, and ends the sell mode */
    interface->cursor_mode = CURSOR_MODE_SELL;
    input.left_released = false;
    input.mouse_x = 12 * 32; input.mouse_y = VIEW_TOP + 5 * 32; input.left_pressed = true;
    step_interface(interface, world, &input, &ui);
    input.left_pressed = false;
    input.mouse_x = 14 * 32; input.mouse_y = VIEW_TOP + 8 * 32; input.left_released = true;
    step_interface(interface, world, &input, &ui);
    EXPECT(only_selected(world, other));
    EXPECT(interface->cursor_mode == CURSOR_MODE_NORMAL && speech_of_kind(interface, SPEECH_UNIT_RESPONSE) == 0);
    /* a box whose edge passes through the unit's centre does not take it */
    input.left_released = false;
    input.mouse_x = 3 * 32 + 16; input.mouse_y = VIEW_TOP + 2 * 32; input.left_pressed = true;
    step_interface(interface, world, &input, &ui);
    input.left_pressed = false;
    input.mouse_x = 5 * 32; input.mouse_y = VIEW_TOP + 5 * 32; input.left_released = true;
    step_interface(interface, world, &input, &ui);
    EXPECT(only_selected(world, other));
    /* a drag of 3 pixels or less in either axis is a click, not a box */
    input.left_released = false;
    input.mouse_x = 2 * 32; input.mouse_y = VIEW_TOP + 2 * 32; input.left_pressed = true;
    step_interface(interface, world, &input, &ui);
    input.left_pressed = false;
    input.mouse_x = 6 * 32; input.mouse_y = VIEW_TOP + 2 * 32 + 3; input.left_released = true;
    step_interface(interface, world, &input, &ui);
    EXPECT(only_selected(world, other));
    EXPECT(side_object(&world->sides[0], trike)->as.unit.selected == 0);
    free(interface);
    free(world);
    free(data);
}

/* 0x42d894 .. 0x42d8fb: a move order shows a marker at the clicked map
   pixel; Ctrl without an armed unit does nothing. */
static void test_ground_click_marker(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    static UiResource ui;
    uint16_t trike = unit_spawn(world, 0, TRIKE, 3, 3, 3, 3, 0, 0);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    side_object(&world->sides[0], trike)->as.unit.selected = 1;
    interface->view.scroll_x = 32;
    InputState input = {0};
    input.ctrl = true;
    input.mouse_x = 200; input.mouse_y = VIEW_TOP + 150; input.left_pressed = true;
    step_interface(interface, world, &input, &ui);
    input.left_pressed = false; input.left_released = true;
    step_interface(interface, world, &input, &ui);
    EXPECT(world->orders.count == 0 && interface->move_markers[0].frame == PUFF_FRAMES);
    input.ctrl = false; input.left_released = false; input.left_pressed = true;
    step_interface(interface, world, &input, &ui);
    input.left_pressed = false; input.left_released = true;
    step_interface(interface, world, &input, &ui);
    EXPECT(world->orders.count == 1 && world->orders.orders[0].type == ORDER_MOVE);
    EXPECT(interface->move_markers[0].x == 232 && interface->move_markers[0].y == 150 && interface->move_markers[0].frame == 0);
    free(interface);
    free(world);
    free(data);
}

/* 0x40b6cf: craters only above wear 16, rock on build-on cells, sand on
   sand cells, the parity of x + y picking the second set. */
static void test_craters(void)
{
    SpriteIndex *index = calloc(1, sizeof *index);
    for (int i = 0; i < 32; i++) {
        index->crater[0][i] = 100 + i;
        index->crater[1][i] = 200 + i;
    }
    MapCell cell = {0};
    cell.flags = CELL_BUILD_ON;
    cell.concrete_damage = 0x10;
    EXPECT(map_view_crater_sprite(index, &cell, 0, 0) == SPRITE_NONE);
    cell.concrete_damage = 0x35;
    EXPECT(map_view_crater_sprite(index, &cell, 2, 2) == 103);
    EXPECT(map_view_crater_sprite(index, &cell, 2, 3) == 119);
    cell.flags = CELL_SAND;
    EXPECT(map_view_crater_sprite(index, &cell, 0, 1) == 219);
    cell.flags = 0;
    EXPECT(map_view_crater_sprite(index, &cell, 0, 1) == SPRITE_NONE);
    free(index);
    /* the jitter tables are drawn at start-up, -12 .. -1 */
    GameData *data = make_data();
    World *world = make_world(data);
    for (int i = 0; i < 16; i++) {
        EXPECT(world->crater_jitter_x[i] >= -12 && world->crater_jitter_x[i] <= -1);
        EXPECT(world->crater_jitter_y[i] >= -12 && world->crater_jitter_y[i] <= -1);
    }
    free(world);
    free(data);
}

/* The draw-time flash counters (0x41171f, 0x411d41, 0x411d4f): listed
   records count down once, a selected building twice, aircraft (not in
   the list) not at all. */
static void test_flash_counters(void)
{
    GameData *data = make_data();
    data->templates.units[HELI].special_kind = KIND_ORNITHOPTER;
    World *world = make_world(data);
    uint16_t trike = unit_spawn(world, 0, TRIKE, 3, 3, 3, 3, 0, 0);
    uint16_t heli = unit_spawn(world, 0, HELI, 4, 4, 4, 4, 0, 0);
    uint16_t yard = building_spawn(world, 0, 0, 6, 2, true, false, true);
    Unit *unit = &side_object(&world->sides[0], trike)->as.unit;
    Unit *air = &side_object(&world->sides[0], heli)->as.unit;
    air->flags |= UNIT_AIR;
    Building *building = &side_object(&world->sides[0], yard)->as.building;
    building->flags &= ~(uint32_t)(BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION);
    unit->flash_countdown = 7;
    air->flash_countdown = 7;
    building->flash_countdown = 7;
    building->selected = 1;
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    static Resource tiles;
    static UiResource ui;
    HudAssets assets;
    memset(&assets, 0, sizeof assets);
    assets.ui = &ui;
    ShadeTables *shade = calloc(1, sizeof *shade);
    game_view_draw(buffer, interface, world, data, shade, &tiles, &assets);
    EXPECT(unit->flash_countdown == 6 && air->flash_countdown == 7 && building->flash_countdown == 5);
    free(shade);
    free(buffer);
    free(interface);
    free(world);
    free(data);
}

static void click_at(Interface *interface, World *world, InputState *input, int x, int y)
{
    static UiResource ui;
    input->mouse_x = x;
    input->mouse_y = y;
    input->left_pressed = true;
    input->left_released = false;
    step_interface(interface, world, input, &ui);
    input->left_pressed = false;
    input->left_released = true;
    step_interface(interface, world, input, &ui);
    input->left_released = false;
}

/* 0x42d602 .. 0x42d6a0 with 0x42b1d0: the second click on a selected yard
   makes it primary only with two yards and not yet primary; 0x42d4a7 /
   0x42d85d: with nothing selected another side's unit or real building
   is selected for viewing, and the box draws for it. */
static void test_primary_and_viewing(void)
{
    GameData *data = make_data();
    data->templates.buildings[0].kind = BUILDING_KIND_CONSTRUCTION_YARD;
    World *world = make_world(data);
    for (int i = 0; i < 32 * 32; i++) world->map.cells[i].shroud = 0;
    uint16_t first = building_spawn(world, 0, 0, 2, 2, true, false, true);
    uint16_t second = building_spawn(world, 0, 0, 6, 2, true, false, true);
    for (int s = 0; s < 2; s++) {
        Building *b = &side_object(&world->sides[0], s == 0 ? first : second)->as.building;
        b->flags &= ~(uint32_t)(BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION | BUILDING_PRIMARY);
    }
    uint16_t enemy = unit_spawn(world, 1, TRIKE, 10, 8, 10, 8, 0, 0);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    InputState input = {0};
    int yard_x = 6 * 32 + 16, yard_y = VIEW_TOP + 2 * 32 + 16;
    click_at(interface, world, &input, yard_x, yard_y);
    EXPECT(selected_building(world) == second && world->orders.count == 0);
    /* over it the primary cursor while 0x42b1d0 allows (0x42b8ff), the select cursor over the other yard */
    static UiResource cursor_ui;
    step_interface(interface, world, &input, &cursor_ui);
    EXPECT(interface->cursor_id == CURSOR_DEPLOY);
    input.mouse_x = 2 * 32 + 16;
    step_interface(interface, world, &input, &cursor_ui);
    EXPECT(interface->cursor_id == CURSOR_SELECT);
    interface->cursor_mode = CURSOR_MODE_SELL;
    step_interface(interface, world, &input, &cursor_ui);
    EXPECT(interface->cursor_id == CURSOR_SELL_OK);
    interface->cursor_mode = CURSOR_MODE_NORMAL;
    world->sides[0].buildings_of_type[0] = 1;
    click_at(interface, world, &input, yard_x, yard_y);
    EXPECT(world->orders.count == 0);                          /* a single yard: no primary */
    world->sides[0].buildings_of_type[0] = 2;
    click_at(interface, world, &input, yard_x, yard_y);
    EXPECT(world->orders.count == 1 && world->orders.orders[0].type == ORDER_SET_PRIMARY);
    EXPECT(interface->speech_count == 1 && interface_said(interface, MESSAGE_PRIMARY));
    side_object(&world->sides[0], second)->as.building.flags |= BUILDING_PRIMARY;
    click_at(interface, world, &input, yard_x, yard_y);
    EXPECT(world->orders.count == 1);                          /* already primary */
    /* right click clears; then the enemy trike is selected for viewing */
    static UiResource ui;
    input.right_pressed = true;
    step_interface(interface, world, &input, &ui);
    input.right_pressed = false;
    click_at(interface, world, &input, 10 * 32 + 16, VIEW_TOP + 8 * 32 + 16);
    Unit *viewed = &side_object(&world->sides[1], enemy)->as.unit;
    uint16_t none[1];
    EXPECT(viewed->selected == 1 && selected_units(world, none, 1) == 0 && selected_building(world) == NO_OBJECT);
    EXPECT(side_object(&world->sides[0], second)->as.building.selected == 0);
    /* the box of a viewed unit draws (without the own side's marks) */
    data->sprite_index.health_bar[1] = SPRITE_NONE;
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    DisplayRecordInfo record = {OBJECT_UNIT, 1, enemy, 100, 100, SPRITE_NONE, true};
    ShadeTables *shade = calloc(1, sizeof *shade);
    game_view_draw_selection(buffer, world, data, &data->palette, shade, &record);
    free(shade);
    free(buffer);
    free(interface);
    free(world);
    free(data);
}

/* The radar area's counter 0x50efec: offline the emblem fades with steps
   0 .. 64 and then stays; the score panel sets it to 1 on ticks with bit
   4 clear (0x40d78d). */
static void test_radar_fade_counter(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    static UiResource ui;
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    InputState input = {0};
    input.mouse_x = 200;
    input.mouse_y = 200;
    step_interface(interface, world, &input, &ui);
    EXPECT(interface->radar_fade_step == 1 && interface->radar_fade_next == 2);    /* starts at 1 (0x429bc2) */
    for (int i = 0; i < 70; i++) step_interface(interface, world, &input, &ui);
    EXPECT(interface->radar_fade_step == -1 && interface->radar_fade_next == 65);
    interface->map_toggle = true;
    world->ticks = 0x10;
    step_interface(interface, world, &input, &ui);
    EXPECT(interface->radar_fade_next == 65);
    world->ticks = 0x20;
    step_interface(interface, world, &input, &ui);
    EXPECT(interface->radar_fade_next == 1);
    free(interface);
    free(world);
    free(data);
}

/* One interface pass and one radar area draw, as a frame of the loop. */
static void radar_frame(Framebuffer *buffer, Interface *interface, World *world, const GameData *data, const HudAssets *assets,
                        HudRadarPicture *picture)
{
    static UiResource buttons;
    InputState input = {0};
    input.mouse_x = 200;
    input.mouse_y = 200;
    step_interface(interface, world, &input, &buttons);
    hud_draw_radar(buffer, interface, world, data, assets, picture);
}

static int radar_pixel8(const Framebuffer *buffer, int x, int y)
{
    return buffer->pixels[(RADAR_Y + y) * SCREEN_WIDTH + RADAR_X + x];
}

static int radar_pixel16(const Framebuffer *buffer, int x, int y)
{
    return buffer->rgb[(RADAR_Y + y) * SCREEN_WIDTH + RADAR_X + x];
}

/* The radar area carries over between frames (0x430e8d): the score panel
   of the map toggle draws only on ticks with bit 4 clear (0x40d468), so a
   press on other ticks leaves the old picture; the plain frame is copied
   whole, its index-0 rows included (BlitTImage 0x417be0 with transparency
   off); after the toggle goes off with the radar offline the emblem fades
   in over the panel (counter 1, 0x40d78d; ColourFadeIn 0x40d200); a frame
   drawn again without an interface pass does not fade a second time. */
static void test_radar_area_carries_over(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    world->game_type = GAME_SKIRMISH;
    static UibEntry texts[3] = {{"UI_Name", "Name", {0, 0}}, {"UI_Score", "Score", {0, 0}}, {"UI_Computer", "Computer", {0, 0}}};
    data->text.entries = texts;
    data->text.count = 3;
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    static UiResource ui;
    static uint8_t emblem_pixels[RADAR_SIZE * RADAR_SIZE], plain_pixels[RADAR_SIZE * RADAR_SIZE];
    static uint16_t palette[256];
    memset(emblem_pixels, 5, sizeof emblem_pixels);
    for (int y = 0; y < RADAR_SIZE; y++) memset(&plain_pixels[y * RADAR_SIZE], (y & 1) ? 7 : 0, RADAR_SIZE);
    palette[0] = 0x0421;    /* (1, 1, 1) */
    palette[5] = 0x7c00;    /* red */
    palette[7] = 0x001f;    /* blue */
    for (int house = 0; house < 3; house++) {
        ui.singles[UI_SINGLE_RADAR_FRAME_FIRST + house] = (ResourceImage){RADAR_SIZE, RADAR_SIZE, 0, 0, 8, emblem_pixels, palette};
    }
    ui.singles[UI_SINGLE_RADAR_PLAIN] = (ResourceImage){RADAR_SIZE, RADAR_SIZE, 0, 0, 8, plain_pixels, palette};
    static Font font;
    static const uint8_t dot = 1;
    font.glyphs[0] = (Glyph){1, 1, &dot};    /* the zero character map sends every character to glyph 0 */
    static Palette game_palette;
    HudAssets assets;
    memset(&assets, 0, sizeof assets);
    assets.ui = &ui;
    assets.font = &font;
    assets.palette = &game_palette;
    assets.player_name = "Player";
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    static HudRadarPicture picture;
    hud_forget_radar_picture(&picture);

    /* 8-bit: the emblem is blitted plainly while the counter runs */
    radar_frame(buffer, interface, world, data, &assets, &picture);
    EXPECT(radar_pixel8(buffer, 3, 0) == 5 && radar_pixel8(buffer, 3, 1) == 5);
    interface->map_toggle = true;
    world->ticks = 0x10;                                  /* bit 4 set: the panel does not draw */
    radar_frame(buffer, interface, world, data, &assets, &picture);
    EXPECT(radar_pixel8(buffer, 3, 0) == 5);
    memset(buffer->pixels, 9, sizeof buffer->pixels);    /* the next frame starts from another picture */
    world->ticks = 0x20;                                  /* bit 4 clear: the plain frame, index 0 rows too */
    radar_frame(buffer, interface, world, data, &assets, &picture);
    EXPECT(radar_pixel8(buffer, 5, 0) == 0 && radar_pixel8(buffer, 5, 1) == 7);
    /* one-pixel glyphs: "Name" at the corner itself, "Score" ending at the emblem's width
       (0x40d4c1, 0x40d4f5), the first row 20 lower */
    EXPECT(radar_pixel8(buffer, 0, 0) != 0 && radar_pixel8(buffer, 3, 0) != 0 && radar_pixel8(buffer, 4, 0) == 0);
    EXPECT(radar_pixel8(buffer, RADAR_SIZE - 1, 0) != 0 && radar_pixel8(buffer, RADAR_SIZE - 5, 0) != 0);
    EXPECT(radar_pixel8(buffer, RADAR_SIZE - 6, 0) == 0);
    EXPECT(radar_pixel8(buffer, 0, 20) >= 128 && radar_pixel8(buffer, RADAR_SIZE - 1, 20) >= 128);
    memset(buffer->pixels, 9, sizeof buffer->pixels);
    world->ticks = 0x30;
    radar_frame(buffer, interface, world, data, &assets, &picture);
    EXPECT(radar_pixel8(buffer, 5, 0) == 0 && radar_pixel8(buffer, 5, 1) == 7);    /* kept from the last frame */
    EXPECT(radar_pixel8(buffer, 0, 0) != 0);

    /* 16-bit: the emblem fades in with weight 1 / 64 over the panel */
    interface_init(interface, world, 0);
    hud_forget_radar_picture(&picture);
    buffer->true_colour = true;
    interface->map_toggle = true;
    world->ticks = 0x40;
    radar_frame(buffer, interface, world, data, &assets, &picture);
    EXPECT(radar_pixel16(buffer, 5, 0) == 0x0421 && radar_pixel16(buffer, 5, 1) == 0x001f);
    EXPECT(interface->radar_fade_next == 1);
    interface->map_toggle = false;
    radar_frame(buffer, interface, world, data, &assets, &picture);
    EXPECT(interface->radar_fade_step == 1);
    /* red (31 * 1 + 1 * 63) / 64 = 1, green and blue (1 * 63) / 64 = 0; blue row (31 * 63) / 64 = 30 */
    EXPECT(radar_pixel16(buffer, 5, 0) == 0x0400 && radar_pixel16(buffer, 5, 1) == ((0 << 10) | 30));
    memset(buffer->rgb, 0, sizeof buffer->rgb);
    hud_draw_radar(buffer, interface, world, data, &assets, &picture);    /* the same frame again: blue stays 30, not 29 */
    EXPECT(radar_pixel16(buffer, 5, 0) == 0x0400 && radar_pixel16(buffer, 5, 1) == 30);
    free(buffer);
    free(interface);
    free(world);
    free(data);
}

/* DrawScorePanel (0x40d460): the local side and computer sides still in
   the game get a line, an eliminated computer side none (no space taken);
   the headings are 0x00c8c8dc as a 16-bit word, the lines the side's
   16-bit colour (word 8 of its house ramp). */
static void test_score_panel_lines(void)
{
    GameData *data = make_data();
    for (int colour = 0; colour < 8; colour++) data->house_colours[colour][8] = (uint16_t)(0x100 + colour);
    static UibEntry texts[3] = {{"UI_Name", "N", {0, 0}}, {"UI_Score", "S", {0, 0}}, {"UI_Computer", "C", {0, 0}}};
    data->text.entries = texts;
    data->text.count = 3;
    World *world = make_world(data);
    world->opponents[1].active = true;
    world->opponents[2].active = true;
    world->opponents[3].active = true;
    for (int s = 0; s < SIDE_COUNT; s++) world->campaign.elimination_order[s] = 0xff;    /* as the mission load leaves it */
    world->campaign.elimination_order[2] = 0;
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    interface->map_toggle = true;
    static UiResource ui;
    static uint8_t plain[RADAR_SIZE * RADAR_SIZE];
    static uint16_t palette[256];
    ui.singles[UI_SINGLE_RADAR_FRAME_FIRST] = (ResourceImage){RADAR_SIZE, RADAR_SIZE, 0, 0, 8, plain, palette};
    ui.singles[UI_SINGLE_RADAR_PLAIN] = (ResourceImage){RADAR_SIZE, RADAR_SIZE, 0, 0, 8, plain, palette};
    static Font font;
    static const uint8_t dot = 1;
    font.glyphs[0] = (Glyph){1, 1, &dot};
    static Palette game_palette;
    HudAssets assets;
    memset(&assets, 0, sizeof assets);
    assets.ui = &ui;
    assets.font = &font;
    assets.palette = &game_palette;
    assets.player_name = "P";
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    buffer->true_colour = true;
    static HudRadarPicture picture;
    hud_forget_radar_picture(&picture);
    world->ticks = 0x20;
    radar_frame(buffer, interface, world, data, &assets, &picture);
    uint16_t heading = (uint16_t)(((0xc8 >> 3) << 10) | ((0xc8 >> 3) << 5) | (0xdc >> 3));
    EXPECT(radar_pixel16(buffer, 0, 0) == heading && radar_pixel16(buffer, RADAR_SIZE - 1, 0) == heading);
    EXPECT(radar_pixel16(buffer, 0, 20) == data->house_colours[world->sides[0].colour][8]);
    EXPECT(radar_pixel16(buffer, 0, 32) == data->house_colours[world->sides[1].colour][8]);
    EXPECT(radar_pixel16(buffer, 0, 44) == data->house_colours[world->sides[3].colour][8]);    /* side 2 left no gap */
    EXPECT(radar_pixel16(buffer, 0, 56) == 0);
    free(buffer);
    free(interface);
    free(world);
    free(data);
}

/* A clock swept from 0 to `angle` over a blank image: whether pixel
   (x, y) was copied from the icon. */
static bool sweep_revealed(int x, int y, int angle)
{
    static uint8_t icon_pixels[ICON_WIDTH * ICON_HEIGHT];
    memset(icon_pixels, 9, sizeof icon_pixels);
    ResourceImage icon = {ICON_WIDTH, ICON_HEIGHT, 0, 0, 8, icon_pixels, NULL, 0, 0};
    static HudClock clock;
    memset(&clock, 0, sizeof clock);
    clock.width = ICON_WIDTH;
    clock.height = ICON_HEIGHT;
    hud_update_icon_image(&clock, &icon, NULL, 0, (unsigned)angle);
    return clock.pixels[y * ICON_WIDTH + x] == 9;
}

/* UpdateIconImage (0x40dba0): the clock's quadrants from 12 o'clock, the
   tangent edges per row, the rows it never reaches, and the sweep in
   steps (the incremental mode of BlitUIIcons) giving the same picture. */
static void test_production_sweep(void)
{
    const int w = ICON_WIDTH, h = ICON_HEIGHT, cx = 30, cy = 23;
    EXPECT(!sweep_revealed(cx, cy - 5, 0));
    EXPECT(!sweep_revealed(cx, cy - 5, 1));                 /* tan 1 deg * 5 rows < 1 pixel */
    EXPECT(sweep_revealed(cx + 3, cy - 5, 45));             /* x < 5 * 255 >> 8 (tan 45 truncates to 255) */
    EXPECT(!sweep_revealed(cx + 4, cy - 5, 45));
    EXPECT(sweep_revealed(w - 1, cy - 1, 90));              /* tan 89 reaches the edge */
    EXPECT(!sweep_revealed(cx + 1, cy + 1, 90));
    EXPECT(sweep_revealed(cx + 1, cy + 1, 180));
    EXPECT(!sweep_revealed(cx - 1, cy + 1, 180));
    EXPECT(sweep_revealed(cx - 1, cy + 1, 270));
    EXPECT(!sweep_revealed(cx - 1, cy - 5, 270));
    EXPECT(sweep_revealed(cx - 1, cy - 5, 360));
    EXPECT(!sweep_revealed(cx + 3, 0, 360));                /* the top row stays grey */
    EXPECT(!sweep_revealed(cx + 3, h - 1, 360));            /* so do the last rows */
    EXPECT(sweep_revealed(cx + 3, cy + cy - 2, 360));
    /* 16-bit: the icon's palette word lands in the 16-bit image */
    static uint8_t icon_pixels[ICON_WIDTH * ICON_HEIGHT];
    static uint16_t palette[256];
    memset(icon_pixels, 4, sizeof icon_pixels);
    palette[4] = 0x1234;
    ResourceImage icon = {ICON_WIDTH, ICON_HEIGHT, 0, 0, 8, icon_pixels, palette, 0, 0};
    static HudClock whole, steps;
    memset(&whole, 0, sizeof whole);
    whole.width = steps.width = ICON_WIDTH;
    whole.height = steps.height = ICON_HEIGHT;
    hud_update_icon_image(&whole, &icon, &icon, 0, 300);
    EXPECT(whole.rgb[(cy + 1) * w + cx + 1] == 0x1234 && whole.pixels[(cy + 1) * w + cx + 1] == 4);
    for (unsigned angle = 0; angle < 300; angle += 7) hud_update_icon_image(&steps, &icon, &icon, angle, angle + 7 > 300 ? 300 : angle + 7);
    EXPECT(memcmp(whole.pixels, steps.pixels, sizeof whole.pixels) == 0 && memcmp(whole.rgb, steps.rgb, sizeof whole.rgb) == 0);
}

/* 0x455e57 .. 0x455e8f: without a primary yard the home view takes the
   building of the lowest type id. */
static void test_home_view_lowest_type(void)
{
    GameData *data = make_data();
    data->templates.building_count = 2;
    data->templates.buildings[1] = data->templates.buildings[0];
    data->templates.buildings[0].type_id = 7;
    data->templates.buildings[1].type_id = 2;
    World *world = make_world(data);
    building_spawn(world, 0, 0, 20, 20, true, false, true);
    uint16_t low = building_spawn(world, 0, 1, 4, 4, true, false, true);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    interface_home_view(interface, world, false);
    const Building *home = &side_object(&world->sides[0], low)->as.building;
    int expected_x = home->x / 65536 - VIEW_WIDTH / 2;
    EXPECT(interface->view.scroll_x == (expected_x < 0 ? 0 : expected_x));
    EXPECT(interface->view.scroll_x < 20 * 32 - VIEW_WIDTH / 2);
    free(interface);
    free(world);
    free(data);
}

/* 0x455ee8..0x455f10: the home view's centre is half the building
   picture's y offset (TImage +0xc, the hot spot) above the building's
   position, not half its height. */
static void test_home_view_picture_offset(void)
{
    GameData *data = make_data();
    static ResourceImage images[1];
    images[0] = (ResourceImage){32, 40, 0, 60, 8, NULL, NULL, 0, 0};
    data->sprites.images = images;
    data->sprites.count = 1;
    data->templates.buildings[0].element = 0;
    data->sprite_index.building_frame[0][0] = 0;
    World *world = make_world(data);
    uint16_t yard = building_spawn(world, 0, 0, 16, 16, true, false, true);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    interface_home_view(interface, world, false);
    const Building *home = &side_object(&world->sides[0], yard)->as.building;
    EXPECT(interface->view.scroll_y == home->y / 65536 - 60 / 2 - VIEW_HEIGHT / 2);
    free(interface);
    free(world);
    free(data);
}

/* 0x487ad8 -> 0x40cf30: a neutral side turned hostile by the local side
   adds the text line of its house; EVA voices add no line. */
static void test_neutral_message_line(void)
{
    GameData *data = make_data();
    static UibEntry entries[1] = {{"NeutralBecomeHostile1", "They are hostile now", {0, 0}}};
    data->text.entries = entries;
    data->text.count = 1;
    World *world = make_world(data);
    world->sides[2].house = 1;
    world->diplomacy[2][0] = world->diplomacy[0][2] = 2;
    combat_neutral_becomes_hostile(world, 2, 0);
    world_announce(world, 0, MESSAGE_UNIT_READY);
    static UiResource ui;
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    InputState input = {0};
    step_interface(interface, world, &input, &ui);
    EXPECT(interface->message_lines.count == 1 && strcmp(interface->message_lines.text[0], "They are hostile now") == 0);
    EXPECT(speech_of_kind(interface, SPEECH_HOUSE) == 2);
    free(interface);
    free(world);
    free(data);
}

/* Order 27 (0x43fae8): breaking an alliance shows "<player> BreakAlly
   <UI_Computer>" (0x43fc9f) and, as the other side was friendly too,
   "<UI_Computer> BreakAlly <player>" (0x43fd4b); allying again shows
   "<player> Ally <UI_Computer>" (0x43fbb0). */
static void test_alliance_lines(void)
{
    GameData *data = make_data();
    static UibEntry entries[3] = {{"UI_Computer", "Computer", {0, 0}}, {"Ally", "allies with", {0, 0}},
                                  {"BreakAlly", "breaks with", {0, 0}}};
    data->text.entries = entries;
    data->text.count = 3;
    World *world = make_world(data);
    world->diplomacy[0][2] = world->diplomacy[2][0] = 0;
    world->diplomacy[0][1] = world->diplomacy[1][0] = 1;
    for (int side = 0; side < 3; side++) world->campaign.has_units[side] = true;
    static UiResource ui;
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    interface->player_name = "Paul";
    Order order = {.type = ORDER_ALLY, .side = 0, .count = 1, .list = {2}};
    order_execute(world, &order);
    EXPECT(world->diplomacy[0][2] == 1 && world->diplomacy[2][0] == 1);
    InputState input = {0};
    step_interface(interface, world, &input, &ui);
    EXPECT(interface->message_lines.count == 2);
    EXPECT(strcmp(interface->message_lines.text[0], "Paul breaks with Computer") == 0);
    EXPECT(strcmp(interface->message_lines.text[1], "Computer breaks with Paul") == 0);
    order_execute(world, &order);
    EXPECT(world->diplomacy[0][2] == 0 && world->diplomacy[2][0] == 1);
    step_interface(interface, world, &input, &ui);
    EXPECT(interface->message_lines.count == 3 && strcmp(interface->message_lines.text[2], "Paul allies with Computer") == 0);
    /* now only side 2 is hostile to side 0: breaking shows the first line alone */
    order_execute(world, &order);
    step_interface(interface, world, &input, &ui);
    EXPECT(interface->message_lines.count == 4 && strcmp(interface->message_lines.text[3], "Paul breaks with Computer") == 0);
    free(interface);
    free(world);
    free(data);
}

int main(void)
{
    test_alliance_lines();
    test_neutral_message_line();
    test_home_view_lowest_type();
    test_home_view_picture_offset();
    test_production_sweep();
    test_radar_fade_counter();
    test_radar_area_carries_over();
    test_score_panel_lines();
    test_primary_and_viewing();
    test_move_markers();
    test_message_lines();
    test_box_select();
    test_ground_click_marker();
    test_craters();
    test_flash_counters();
    return 0;
}
