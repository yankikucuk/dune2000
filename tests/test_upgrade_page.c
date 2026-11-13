/* The sidebar's upgrade page: which slots list what (0x4576c0, 0x40f090),
   the tabs that open and close it (0x42c493 .. 0x42c739, 0x431313), its
   clicks (0x42c8ea, 0x42e11d) and the upgrade record behind it
   (ModelUpgradePick 0x43ed70, order 46 0x43eeb0, ProductionTick 0x42e9ab). */
#include "core/building.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/shroud.h"
#include "interface/hud.h"
#include "interface/interface.h"
#include "interface_support.h"
#include "test_support.h"

#include <stdlib.h>
#include <string.h>

/* Template indexes of the fixture; the barracks' template index (2)
   differs from its type id (4), as in the shipped Templates.bin. */
enum { YARD = 0, WINDTRAP = 1, BARRACKS = 2, STARPORT = 3 };
enum { TYPE_YARD = 0, TYPE_WINDTRAP = 3, TYPE_BARRACKS = 4, TYPE_STARPORT = 16 };

/* Sprite entries of the synthetic sheet and their 8-bit fill values. */
enum { SPRITE_BLANK = 0, SPRITE_YARD = 1, SPRITE_WINDTRAP = 2, SPRITE_BARRACKS = 3, SPRITE_COUNT = 4 };
enum { BLANK_VALUE = 10, YARD_VALUE = 100, WINDTRAP_VALUE = 110, BARRACKS_VALUE = 120, GREY_VALUE = 200 };

#define ICON_PIXELS (ICON_WIDTH * ICON_HEIGHT)

static uint8_t icon_pixels[SPRITE_COUNT][ICON_PIXELS];
static ResourceImage icon_images[SPRITE_COUNT];

static void fill_template(BuildingTemplate *template, int type_id, uint8_t tech0, uint8_t tech1)
{
    template->hit_points = 1000;
    template->house_mask = 0xff;
    template->type_id = (uint8_t)type_id;
    template->footprint = 0x0033;
    template->solid_mask = 0x0033;
    template->height_px = 64;
    template->width_px = 64;
    template->prerequisite1 = -1;
    template->prerequisite2 = -1;
    template->death_explosion = 0xff;
    template->sight_range = 2;
    template->initial_flags = BUILDING_REAL;
    template->tech_level[0] = tech0;
    template->tech_level[1] = tech1;
    template->tech_level[2] = 0xff;
    template->tech_level[3] = 0xff;
}

static GameData *make_data(void)
{
    GameData *data = calloc(1, sizeof *data);
    Templates *t = &data->templates;
    t->building_count = 4;
    fill_template(&t->buildings[YARD], TYPE_YARD, 9, 6);
    t->buildings[YARD].kind = BUILDING_KIND_CONSTRUCTION_YARD;
    t->buildings[YARD].cost[0] = 2000;
    t->buildings[YARD].cost[1] = 1000;
    t->buildings[YARD].build_step[1] = 18;
    fill_template(&t->buildings[WINDTRAP], TYPE_WINDTRAP, 0, 0xff);    /* never upgraded: no slot */
    t->buildings[WINDTRAP].kind = 1 + 100;
    t->buildings[WINDTRAP].power = -100;
    fill_template(&t->buildings[BARRACKS], TYPE_BARRACKS, 1, 2);
    t->buildings[BARRACKS].kind = 11;
    t->buildings[BARRACKS].cost[0] = 225;
    t->buildings[BARRACKS].cost[1] = 500;
    t->buildings[BARRACKS].cost[2] = 0;
    t->buildings[BARRACKS].build_step[0] = 42;
    t->buildings[BARRACKS].build_step[1] = 2304;
    fill_template(&t->buildings[STARPORT], TYPE_STARPORT, 5, 0xff);
    t->buildings[STARPORT].kind = BUILDING_KIND_STARPORT;
    for (int i = 0; i < 86; i++) t->special_ids[i] = 0xff;
    for (int i = 0; i < 8; i++) for (int c = 0; c < 4; c++) data->speed.factor[i][c] = 1.0f;
    /* the icon sheet: one flat picture per entry */
    static const uint8_t values[SPRITE_COUNT] = {BLANK_VALUE, YARD_VALUE, WINDTRAP_VALUE, BARRACKS_VALUE};
    for (int s = 0; s < SPRITE_COUNT; s++) {
        memset(icon_pixels[s], values[s], ICON_PIXELS);
        icon_images[s] = (ResourceImage){ICON_WIDTH, ICON_HEIGHT, 0, 0, 8, icon_pixels[s], NULL};
    }
    data->sprites.images = icon_images;
    data->sprites.count = SPRITE_COUNT;
    for (int i = 0; i < 11; i++) data->sprite_index.small_digit[i] = SPRITE_NONE;
    data->sprite_index.blank_icon = SPRITE_BLANK;
    data->sprite_index.building_icon[YARD] = SPRITE_YARD;
    data->sprite_index.building_icon[WINDTRAP] = SPRITE_WINDTRAP;
    data->sprite_index.building_icon[BARRACKS] = SPRITE_BARRACKS;
    /* coloured icon entries and one exact grey for all of them */
    data->palette.red[YARD_VALUE] = 252;
    data->palette.green[BARRACKS_VALUE] = 252;
    data->palette.blue[WINDTRAP_VALUE] = 252;
    data->palette.red[GREY_VALUE] = data->palette.green[GREY_VALUE] = data->palette.blue[GREY_VALUE] = 96;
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
    world->sides[0].tech_level = 9;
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

/* One interface frame with the pointer at (x, y). */
static void frame(Interface *interface, World *world, const UiResource *ui, int x, int y, bool left_down, bool left_up,
                  bool right_down)
{
    InputState input;
    memset(&input, 0, sizeof input);
    input.mouse_x = x;
    input.mouse_y = y;
    input.left_pressed = left_down;
    input.left_released = left_up;
    input.right_pressed = right_down;
    step_interface(interface, world, &input, ui);
}

/* A left click: the press frame, then the release frame. */
static void click(Interface *interface, World *world, const UiResource *ui, int x, int y)
{
    frame(interface, world, ui, x, y, true, false, false);
    frame(interface, world, ui, x, y, false, true, false);
}

static const Order *last_order(const World *world)
{
    return world->orders.count > 0 ? &world->orders.orders[world->orders.count - 1] : NULL;
}

static bool message_heard(World *world, GameMessage wanted)
{
    bool heard = false;
    GameMessage message;
    while ((message = world_next_message(world)) != MESSAGE_NONE) heard = heard || message == wanted;
    return heard;
}

static void test_slots_and_hit_test(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    /* 0x45782c: building templates in order whose level-1 tech byte is set,
       once per type, each slot holding the side's template of it (0x45786d) */
    const Side *side = &world->sides[0];
    EXPECT(side->starport_upgrades[0] == YARD && side->starport_upgrades[1] == BARRACKS);
    for (int slot = 2; slot < STARPORT_OFFERS; slot++) EXPECT(side->starport_upgrades[slot] == 0xff);
    /* strictly inside 501 < x < 623 and 184 < y < 372, the right column from 562 */
    EXPECT(interface_upgrade_slot_at(501, 200) == -1);
    EXPECT(interface_upgrade_slot_at(502, 185) == 0);
    EXPECT(interface_upgrade_slot_at(561, 200) == 0);
    EXPECT(interface_upgrade_slot_at(562, 200) == 1);
    EXPECT(interface_upgrade_slot_at(622, 371) == 7);
    EXPECT(interface_upgrade_slot_at(623, 200) == -1);
    EXPECT(interface_upgrade_slot_at(600, 184) == -1);
    EXPECT(interface_upgrade_slot_at(600, 372) == -1);
    EXPECT(interface_upgrade_slot_at(530, 232) == 2);
    free(world);
    free(data);
}

static void test_pick_cancel_and_tick(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    Side *side = &world->sides[0];
    EXPECT(building_spawn(world, 0, YARD, 2, 2, true, false, true) != NO_OBJECT);
    EXPECT(building_spawn(world, 0, BARRACKS, 8, 2, true, false, true) != NO_OBJECT);
    EXPECT(production_can_upgrade(world, side, TYPE_BARRACKS));
    side->tech_level = 5;
    EXPECT(!production_can_upgrade(world, side, TYPE_YARD));       /* level 1 needs tech 6 */
    side->tech_level = 9;
    message_heard(world, MESSAGE_NONE);

    /* without money the upgrade waits on hold and LOWMONEY comes at once (0x43ee19) */
    int32_t cash = side->cash, spice = side->spice;
    side->cash = side->spice = 0;
    EXPECT(production_pick_upgrade(world, side, TYPE_BARRACKS));
    EXPECT(side->upgrade_build.type == BARRACKS && side->upgrade_build.on_hold);
    EXPECT(message_heard(world, MESSAGE_LOW_MONEY_AT_ONCE));
    /* a click on any type resumes it, only with money */
    EXPECT(!production_pick_upgrade(world, side, TYPE_YARD));
    side->cash = cash;
    side->spice = spice;
    EXPECT(production_pick_upgrade(world, side, TYPE_YARD) && !side->upgrade_build.on_hold);
    EXPECT(side->upgrade_build.type == BARRACKS && message_heard(world, MESSAGE_BUILD_UPGRADE));

    /* the tick adds the step of the next level (build_step[level + 1]) */
    production_tick(world, side);
    EXPECT(side->upgrade_build.progress == 2304);

    /* order 46: running -> hold, held -> refunded; the original prices the
       refund at the level after upgrade_level[template index], here the
       level of type 2 (1), so cost[2] = 0 and nothing comes back */
    production_cancel_upgrade(world, side, YARD);    /* another template: ignored */
    EXPECT(!side->upgrade_build.on_hold);
    production_cancel_upgrade(world, side, BARRACKS);
    EXPECT(side->upgrade_build.on_hold && message_heard(world, MESSAGE_ON_HOLD));
    side->upgrade_level[BARRACKS] = 1;
    int32_t before = side->cash_drip;    /* refunds go to the cash drip (0x4556d0) */
    production_cancel_upgrade(world, side, BARRACKS);
    EXPECT(side->upgrade_build.type == -1 && side->cash_drip == before && message_heard(world, MESSAGE_CANCELLED));
    /* with upgrade_level[2] at 0 the price is cost[1]: 500 x 2304 / 0x5a00 = 50 */
    side->upgrade_level[BARRACKS] = 0;
    EXPECT(production_pick_upgrade(world, side, TYPE_BARRACKS));
    production_tick(world, side);
    production_cancel_upgrade(world, side, BARRACKS);
    before = side->cash_drip;
    production_cancel_upgrade(world, side, BARRACKS);
    EXPECT(side->cash_drip - before == production_building_cost(world, side, BARRACKS, 1) * 2304 / PROGRESS_COMPLETE);
    EXPECT(side->cash_drip - before > 0);

    /* ten ticks of 2304 finish it: the level rises and the record clears */
    EXPECT(production_pick_upgrade(world, side, TYPE_BARRACKS));
    for (int i = 0; i < 10; i++) production_tick(world, side);
    EXPECT(side->upgrade_level[TYPE_BARRACKS] == 1 && side->upgrade_build.type == -1);
    EXPECT(!production_can_upgrade(world, side, TYPE_BARRACKS));    /* level 2 has no tech byte */

    /* the last yard lost while its upgrade runs: refunded at the type's own
       next level and dropped, without a word (0x42e9de) */
    EXPECT(production_pick_upgrade(world, side, TYPE_YARD));
    for (int i = 0; i < 100; i++) production_tick(world, side);
    EXPECT(side->upgrade_build.progress == 1800);
    message_heard(world, MESSAGE_NONE);
    side->buildings_of_type[TYPE_YARD] = 0;
    before = side->cash_drip;
    production_tick(world, side);
    EXPECT(side->upgrade_build.type == -1 && side->cash_drip - before == production_building_cost(world, side, YARD, 1) * 1800 / PROGRESS_COMPLETE);
    EXPECT(!message_heard(world, MESSAGE_CANCELLED));
    free(world);
    free(data);
}

static void test_tabs_and_clicks(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    UiResource *ui = make_ui();
    Side *side = &world->sides[0];
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    building_spawn(world, 0, BARRACKS, 8, 2, true, false, true);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    /* 0x430825: the tabs start hidden; the frame's tab update shows UPGRADE */
    EXPECT(!interface_button_visible(interface, UI_BUTTON_PAGE_BUILD));
    frame(interface, world, ui, 300, 300, false, false, false);
    EXPECT(interface_button_visible(interface, UI_BUTTON_PAGE_BUILD));
    EXPECT(!interface_button_visible(interface, UI_BUTTON_PAGE_STARPORT));

    /* the UPGRADE tab: the page, MAIN instead of the tab, no scroll buttons */
    click(interface, world, ui, 510, 175);
    EXPECT(interface->sidebar_page == PAGE_UPGRADE);
    EXPECT(interface_button_visible(interface, UI_BUTTON_PAGE_UPGRADE) && !interface_button_visible(interface, UI_BUTTON_PAGE_BUILD));
    for (int b = UI_BUTTON_SCROLL_BUILDINGS_UP; b <= UI_BUTTON_SCROLL_UNITS_DOWN; b++) EXPECT(!interface_button_visible(interface, b));

    /* the icons answer the release, and only for a type that can be upgraded */
    int orders = world->orders.count;
    frame(interface, world, ui, 590, 200, true, false, false);
    EXPECT(world->orders.count == orders);
    frame(interface, world, ui, 590, 200, false, true, false);
    EXPECT(world->orders.count == orders + 1 && last_order(world)->type == ORDER_UPGRADE_PICK && last_order(world)->list[0] == TYPE_BARRACKS);
    side->tech_level = 5;
    click(interface, world, ui, 530, 200);
    EXPECT(world->orders.count == orders + 1);
    side->tech_level = 9;

    /* a right click ends the cursor mode; over a slot order 46 for its
       template (0x42e1a4) ... */
    interface->cursor_mode = CURSOR_MODE_SELL;
    frame(interface, world, ui, 590, 200, false, false, true);
    EXPECT(interface->cursor_mode == CURSOR_MODE_NORMAL);
    EXPECT(last_order(world)->type == ORDER_UPGRADE_CANCEL && last_order(world)->list[0] == BARRACKS);
    /* ... over an empty slot for 0xff, anywhere else the selection goes */
    frame(interface, world, ui, 590, 300, false, false, true);
    EXPECT(last_order(world)->type == ORDER_UPGRADE_CANCEL && last_order(world)->list[0] == 0xff);
    side_object(side, side_first(side, OBJECT_BUILDING))->as.building.selected = 1;
    interface->cursor_mode = CURSOR_MODE_REPAIR;
    orders = world->orders.count;
    frame(interface, world, ui, 200, 200, false, false, true);
    EXPECT(selected_building(world) == NO_OBJECT && interface->cursor_mode == CURSOR_MODE_NORMAL && world->orders.count == orders);

    /* nothing left to upgrade: the page stays open */
    side->tech_level = 1;
    frame(interface, world, ui, 300, 300, false, false, false);
    EXPECT(interface->sidebar_page == PAGE_UPGRADE);
    side->tech_level = 9;

    /* MAIN: back to the build page, the tab shown again whatever can be upgraded */
    click(interface, world, ui, 510, 175);
    EXPECT(interface->sidebar_page == PAGE_BUILD && interface_button_visible(interface, UI_BUTTON_PAGE_BUILD));
    EXPECT(interface_button_visible(interface, UI_BUTTON_SCROLL_UNITS_DOWN) && !interface_button_visible(interface, UI_BUTTON_PAGE_UPGRADE));

    /* with a starport the STARPORT tab shown on the build page stays on the
       upgrade page (0x42c493 leaves it) and leads to the starport page,
       which brings the UPGRADE tab back (0x42c713) */
    building_spawn(world, 0, STARPORT, 14, 2, true, false, true);
    frame(interface, world, ui, 300, 300, false, false, false);
    EXPECT(interface_button_visible(interface, UI_BUTTON_PAGE_STARPORT));
    click(interface, world, ui, 510, 175);
    EXPECT(interface->sidebar_page == PAGE_UPGRADE && interface_button_visible(interface, UI_BUTTON_PAGE_STARPORT));
    click(interface, world, ui, 580, 175);
    EXPECT(interface->sidebar_page == PAGE_STARPORT && interface_button_visible(interface, UI_BUTTON_PAGE_BUILD));
    EXPECT(!interface_button_visible(interface, UI_BUTTON_PAGE_UPGRADE) && !interface_button_visible(interface, UI_BUTTON_PAGE_STARPORT));
    EXPECT(interface_button_visible(interface, UI_BUTTON_STARPORT_ORDER) && !interface_button_visible(interface, UI_BUTTON_SCROLL_BUILDINGS_UP));
    /* the UPGRADE tab on the starport page gives picked units back (0x42c62e) */
    side->starport_ordered[0] = 1;
    click(interface, world, ui, 510, 175);
    EXPECT(interface->sidebar_page == PAGE_UPGRADE && last_order(world)->type == ORDER_STARPORT_CANCEL);
    EXPECT(interface_button_visible(interface, UI_BUTTON_PAGE_STARPORT) && !interface_button_visible(interface, UI_BUTTON_STARPORT_ORDER));
    EXPECT(!interface_button_visible(interface, UI_BUTTON_SCROLL_BUILDINGS_UP));

    /* the page's own counter steps once per frame on it, 0..40 */
    interface->upgrade_blink = 40;
    frame(interface, world, ui, 300, 300, false, false, false);
    EXPECT(interface->upgrade_blink == 0);
    frame(interface, world, ui, 300, 300, false, false, false);
    EXPECT(interface->upgrade_blink == 1);
    free(interface);
    free(ui);
    free(world);
    free(data);
}

/* The 8-bit value drawn at the middle of slot `slot`. */
static uint8_t slot_pixel(const Framebuffer *buffer, int slot)
{
    int x = ((slot & 1) ? UNIT_COLUMN_X : BUILDING_COLUMN_X) + ICON_WIDTH / 2;
    int y = ICON_COLUMN_Y + (slot / 2) * ICON_PITCH + ICON_HEIGHT / 2;
    return buffer->pixels[y * SCREEN_WIDTH + x];
}

static void test_drawing(void)
{
    GameData *data = make_data();
    World *world = make_world(data);
    UiResource *ui = make_ui();
    Side *side = &world->sides[0];
    building_spawn(world, 0, YARD, 2, 2, true, false, true);
    building_spawn(world, 0, BARRACKS, 8, 2, true, false, true);
    Interface *interface = calloc(1, sizeof *interface);
    interface_init(interface, world, 0);
    interface->sidebar_page = PAGE_UPGRADE;
    static Font font;
    static uint8_t background[SCREEN_WIDTH * SCREEN_HEIGHT];
    HudAssets *assets = calloc(1, sizeof *assets);
    assets->ui = ui;
    assets->background = background;
    assets->font = &font;
    assets->font_colour = &font;
    assets->palette = &data->palette;
    hud_build_grey_remap(assets, &data->palette);
    /* 0x4a074f: each colour to the nearest grey of entries 2..255 */
    EXPECT(assets->grey_remap[YARD_VALUE] == GREY_VALUE && assets->grey_remap[BARRACKS_VALUE] == GREY_VALUE);
    Framebuffer *buffer = calloc(1, sizeof *buffer);
    framebuffer_set_palette(buffer, &data->palette);
    HudKept *kept = calloc(1, sizeof *kept);    /* what the frames carry over */

    /* both types can be upgraded: colour; the empty slots: the blank icon */
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);
    EXPECT(slot_pixel(buffer, 0) == YARD_VALUE && slot_pixel(buffer, 1) == BARRACKS_VALUE);
    for (int slot = 2; slot < STARPORT_OFFERS; slot++) EXPECT(slot_pixel(buffer, slot) == BLANK_VALUE);
    /* the yard's next level out of the tech level: its greyscale copy */
    side->tech_level = 5;
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);
    EXPECT(slot_pixel(buffer, 0) == GREY_VALUE && slot_pixel(buffer, 1) == BARRACKS_VALUE);
    side->tech_level = 9;
    /* while an upgrade runs every other slot is grey, upgradable or not (0x40f2e6) */
    EXPECT(production_pick_upgrade(world, side, TYPE_YARD));
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);
    EXPECT(slot_pixel(buffer, 1) == GREY_VALUE);
    EXPECT(slot_pixel(buffer, 0) == GREY_VALUE);    /* the clock at 0: all grey */
    /* without a barracks its slot is blank (0x40f1d5) */
    side->buildings_of_type[TYPE_BARRACKS] = 0;
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);
    EXPECT(slot_pixel(buffer, 1) == BLANK_VALUE);
    /* 0x40f4b0: a button shows the picture of its state, the held-down one
       only in state 2; Repair looks up while its mode is on */
    static uint8_t held_picture[32 * 32];
    memset(held_picture, 7, sizeof held_picture);
    ui->buttons[UI_BUTTON_REPAIR].down.pixels = held_picture;
    int repair_at = (ui->buttons[UI_BUTTON_REPAIR].y + 4) * SCREEN_WIDTH + ui->buttons[UI_BUTTON_REPAIR].x + 4;
    interface->cursor_mode = CURSOR_MODE_REPAIR;
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);
    EXPECT(buffer->pixels[repair_at] == 1);
    interface->button_state[UI_BUTTON_REPAIR] = 2;
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);
    EXPECT(buffer->pixels[repair_at] == 7);

    /* the clock of the upgrade record (0x40f0f8, the building clock): in
       full after a page change, then per frame only the sector previous
       >> 6 .. progress >> 6, so a jump of the previous progress leaves a
       gap until the next full rebuild (two frames after the menus close) */
    int clock_x = BUILDING_COLUMN_X + ICON_WIDTH / 2, clock_y = ICON_COLUMN_Y + ICON_HEIGHT / 2;
#define CLOCK_PIXEL(dx, dy) buffer->pixels[(clock_y + (dy)) * SCREEN_WIDTH + clock_x + (dx)]
    interface->sidebar_page = PAGE_BUILD;
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);
    interface->sidebar_page = PAGE_UPGRADE;
    side->upgrade_build.progress = 90 << 6;
    side->upgrade_build.previous_progress = 0;
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);
    EXPECT(CLOCK_PIXEL(10, -10) == YARD_VALUE && CLOCK_PIXEL(10, 10) == GREY_VALUE && CLOCK_PIXEL(-10, 10) == GREY_VALUE);
    side->upgrade_build.previous_progress = 180 << 6;
    side->upgrade_build.progress = 270 << 6;
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);
    EXPECT(CLOCK_PIXEL(10, 10) == GREY_VALUE && CLOCK_PIXEL(-10, 10) == YARD_VALUE && CLOCK_PIXEL(10, -10) == YARD_VALUE);
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, true);     /* under the menus: kept as it is */
    EXPECT(CLOCK_PIXEL(10, 10) == GREY_VALUE);
    hud_draw_sidebar(buffer, interface, world, data, assets, kept, false);    /* the menus closed: rebuilt */
    EXPECT(CLOCK_PIXEL(10, 10) == YARD_VALUE && CLOCK_PIXEL(-10, -10) == GREY_VALUE);
#undef CLOCK_PIXEL
    free(kept);
    free(buffer);
    free(assets);
    free(interface);
    free(ui);
    free(world);
    free(data);
}

/* With DUNE2000_DATA: the shipped templates list the yard, barracks,
   Atreides high-tech factory, light and heavy factory (0x45782c), the
   barracks' Atreides template is 13, not its type id 4 (so order 46 reads
   another type's level), and "Hold" reads "HOLD". */
static void test_real_data(void)
{
    const char *directory = getenv("DUNE2000_DATA");
    if (directory == NULL || directory[0] == 0) return;
    GameData *data = calloc(1, sizeof *data);
    char error[256];
    EXPECT(game_data_load(data, directory, error, sizeof error));
    World *world = make_world(data);
    const Side *side = &world->sides[0];
    /* the Atreides templates of types 0, 4, 11, 13 and 15 (as the original's
       side record holds them in A1V1, difftest run) */
    static const uint8_t expected[STARPORT_OFFERS] = {0, 13, 32, 35, 41, 0xff, 0xff, 0xff};
    EXPECT(side->house == 0 && memcmp(side->starport_upgrades, expected, sizeof expected) == 0);
    EXPECT(building_house_version(world, side, TYPE_BARRACKS) == 13);
    int row = uib_find_key_nocase(&data->text, "Hold");
    EXPECT(row >= 0 && strcmp(data->text.entries[row].value, "HOLD") == 0);
    free(world);
    game_data_free(data);
    free(data);
}

int main(void)
{
    test_real_data();
    test_slots_and_hit_test();
    test_pick_cancel_and_tick();
    test_tabs_and_clicks();
    test_drawing();
    puts("upgrade page: ok");
    return 0;
}
