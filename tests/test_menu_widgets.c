/* The widget classes and the page's mouse routing against the
   transcription of area 8 (engine-spec-v2/08-menus-ui-engine): the .UIL
   record readers, the CInterface mouse handlers, CButton, CListBox,
   CValueBar, the split-line text boxes, the picture sizes, the covered
   animations and the saved-game list read from the files. Synthetic
   scripts, tables and pictures; no game data. */
#include "interface/menu.h"
#include "interface/menu_commands.h"
#include "interface/menu_widgets.h"
#include "test_support.h"

#include <stdint.h>
#include <string.h>

#define TEST_ROOT "test_menu_widgets_data"

/* ---- synthetic tables and files ---- */

static void put_u16(uint8_t **p, unsigned value) { (*p)[0] = (uint8_t)value; (*p)[1] = (uint8_t)(value >> 8); *p += 2; }
static void put_u32(uint8_t **p, unsigned value) { for (int i = 0; i < 4; i++) *(*p)++ = (uint8_t)(value >> (8 * i)); }
static void put_string(uint8_t **p, const char *s) { size_t n = strlen(s) + 1; put_u16(p, (unsigned)n); memcpy(*p, s, n); *p += n; }

static void build_strings(UibTable *table, const char *const pairs[][2], int count)
{
    uint8_t bytes[4096], *p = bytes;
    put_u32(&p, (unsigned)count);
    for (int i = 0; i < count; i++) { put_string(&p, pairs[i][0]); put_string(&p, pairs[i][1]); }
    EXPECT(uib_parse(bytes, (size_t)(p - bytes), UIB_STRINGS, table));
}

/* Every page enters and leaves without a transition (effect 3). */
static void build_menus(UibTable *table, const char *const pairs[][2], int count)
{
    uint8_t bytes[4096], *p = bytes;
    put_u32(&p, (unsigned)count);
    for (int i = 0; i < count; i++) { put_string(&p, pairs[i][0]); put_string(&p, pairs[i][1]); put_u32(&p, 3); put_u32(&p, 3); }
    EXPECT(uib_parse(bytes, (size_t)(p - bytes), UIB_MENUS, table));
}

static void build_colours(UibTable *table)
{
    static const struct { const char *name; uint8_t b, g, r; } colours[] = {
        {"Transparent", 0, 0, 0}, {"Red", 16, 0, 90}, {"White", 255, 255, 255}, {"Black", 0, 0, 0}, {"Yellow", 0, 99, 222},
    };
    uint8_t bytes[1024], *p = bytes;
    put_u32(&p, 5);
    for (int i = 0; i < 5; i++) { put_string(&p, colours[i].name); *p++ = colours[i].b; *p++ = colours[i].g; *p++ = colours[i].r; *p++ = 0; }
    EXPECT(uib_parse(bytes, (size_t)(p - bytes), UIB_COLOURS, table));
}

static void write_file(const char *path, const char *text)
{
    FILE *stream = fopen(path, "wb");
    EXPECT(stream != NULL);
    fputs(text, stream);
    fclose(stream);
}

/* An 8-bit BMP of `width` x `height` whose left column has pixel value 0. */
static void write_bmp(const char *path, int width, int height)
{
    int stride = (width + 3) & ~3;
    size_t size = 54 + 1024 + (size_t)stride * (size_t)height;
    uint8_t *bytes = calloc(1, size), *p = bytes;
    *p++ = 'B'; *p++ = 'M';
    put_u32(&p, (unsigned)size); put_u32(&p, 0); put_u32(&p, 54 + 1024);
    put_u32(&p, 40); put_u32(&p, (unsigned)width); put_u32(&p, (unsigned)height);
    put_u16(&p, 1); put_u16(&p, 8); put_u32(&p, 0); put_u32(&p, 0); put_u32(&p, 0); put_u32(&p, 0);
    put_u32(&p, 256); put_u32(&p, 0);
    for (int c = 0; c < 256; c++) { *p++ = (uint8_t)c; *p++ = (uint8_t)(c / 2); *p++ = 200; *p++ = 0; }
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) p[y * stride + x] = (uint8_t)(x == 0 ? 0 : 5);
    }
    FILE *stream = fopen(path, "wb");
    EXPECT(stream != NULL);
    fwrite(bytes, 1, size, stream);
    fclose(stream);
    free(bytes);
}

/* ---- the scripts ---- */

static const char *const WIDGETS_PAGE =
    "BUTTON first 0\n"
    "10, 10\n"
    "50, 20\n"
    "NoText\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "// a comment line is no command\n"
    " SetValueU1To gMissionNumber 9\n"
    "SetValueU1To gMissionNumber 3\n"
    "END_BUTTON\n"
    "BUTTON second 0\n"
    "30, 10\n"
    "50, 20\n"
    "NoText\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "SetValueU2To gDifficultyLevel 2\n"
    "END_BUTTON\n"
    " BUTTON indented\n"
    "300, 300\n"
    "10, 10\n"
    "END_BUTTON\n"
    "LISTBOX entries\n"
    "10, 50\n"
    "100, 60\n"
    "Black\nWhite\nRed\nYellow\nRed\nBlack\nRed\nBlack\n"
    "NONE\nNONE\nNONE\nNONE\nNONE\nNONE\n"
    "END_LISTBOX\n"
    "VALUEBAR_NOVAL speed\n"
    "10, 150\n"
    "100, 10\n"
    "Black\nRed\nRed\nBlack\nWhite\nBlack\nNONE\nNONE\n"
    "0 100 10 50\n"
    "SetValueU2Special gLimitedModelPct\n"
    "END_VALUEBAR\n"
    "TEXTBOX_L long\n"
    "200, 50\n"
    "60, 12\n"
    "Transparent\nRed\nBlack\nYellow\n"
    "Long\n"
    "END_TEXTBOX\n"
    "CHECKBOX tick\n"
    "200, 100\n"
    "40, 40\n"
    "White\nRed\nBlack\npic\nNONE\n"
    "END_CHECKBOX\n"
    "MULTISTATEBOX states\n"
    "250, 100\n"
    "40, 40\n"
    "White\n"
    "2\n"
    "Red White // colours\n"
    "NONE pic\n"
    "END_MULTISTATEBOX\n"
    "GROUPBOX panel\n"
    "300, 100\n"
    "40, 40\n"
    "Black\nRed\npic\n"
    "END_GROUPBOX\n"
    "VALUEBAR region\n"
    "300, 200\n"
    "100, 10\n"
    "Black\nRed\nRed\nBlack\nWhite\nBlack\npic\nNONE\n"
    "0 10 1 0\n"
    "END_VALUEBAR\n"
    "ANIMATION spinner\n"
    "400, 300\n"
    "10, 10\n"
    "strip 10\n"
    "END_ANIMATION\n";

static const char *const COVER_PAGE =
    "GROUPBOX cover\n"
    "390, 290\n"
    "30, 30\n"
    "Black\nRed\nNONE\n"
    "END_GROUPBOX\n";

static const char *const SAVES_PAGE =
    "LISTBOXEMPTYSLOT saves\n"
    "10, 10\n"
    "100, 40\n"
    "Black\nWhite\nRed\nYellow\nRed\nBlack\nRed\nBlack\n"
    "NONE\nNONE\nNONE\nNONE\nNONE\nNONE\n"
    "GetGameSaves\n"
    "END_LISTBOX\n";

/* The main menu's and the game type page's buttons the constructor edits
   (0x41e612 ..), with the commands of MainMenu.uil and MPType.uil. */
static const char *const MAIN_PAGE =
    "BUTTON startNewGame\n250, 170\n140, 20\nNoText\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "END_BUTTON\n"
    "BUTTON startMultiplayer 0\n250, 220\n140, 20\nNoText\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "JumpToMenu MULTIPLAYERTYPE\nEND_BUTTON\n";

static const char *const GAME_TYPE_PAGE =
    "BUTTON serialModem\n250, 245\n140, 20\nNoText\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "JumpToMenu CONNECTION_TYPE\nEND_BUTTON\n"
    "BUTTON skirmish\n250, 270\n140, 20\nNoText\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "SetValueS2To gNetNetworkType 0\nSetValueECTo gGameType GameTypeSkirmish\nJumpToMenu SKIRMISH\nEND_BUTTON\n"
    "BUTTON network\n250, 220\n140, 20\nNoText\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "JumpToMenu IPXLOBBY\nEND_BUTTON\n"
    "BUTTON internet\n250, 195\n140, 20\nNoText\nRed\nBlack\nRed\nBlack\nWhite\nYellow\nNONE\nNONE\n"
    "JumpToMenu INETLOGON\nEND_BUTTON\n";

/* ---- frames ---- */

static unsigned now = 1000;

static void frame(InputState *input, int x, int y)
{
    memset(input, 0, sizeof *input);
    input->mouse_x = x;
    input->mouse_y = y;
}

/* One update with the pointer at (x, y), after the menus' refused checks are used up. */
static void step(MenuSystem *menu, InputState *input)
{
    for (int i = 0; i < 20 && menu->input_countdown > 0; i++) menu_input_allowed(menu);
    menu_update(menu, input, now += 16);
}

static void press(MenuSystem *menu, int x, int y)
{
    InputState input;
    frame(&input, x, y);
    input.left_pressed = input.left_held = true;
    step(menu, &input);
}

static void release(MenuSystem *menu, int x, int y)
{
    InputState input;
    frame(&input, x, y);
    input.left_released = true;
    step(menu, &input);
}

static void idle(MenuSystem *menu, int x, int y, unsigned milliseconds)
{
    InputState input;
    frame(&input, x, y);
    input.left_held = true;
    now += milliseconds - 16;
    step(menu, &input);
}

/* ---- the tests ---- */

/* LoadInterface (0x421210) and AddCommand (0x4243a0): a header must start
   in column 0, lines starting with '/', a space or a tab are no commands,
   the multi-state box's colour line is split into words comments and all. */
static void test_loader(MenuPage *page)
{
    EXPECT(menu_find_widget(page, "indented") == NULL);
    MenuWidget *first = menu_find_widget_of_type(page, "first", WIDGET_BUTTON);
    EXPECT(first != NULL && first->command_count == 1);
    MenuWidget *states = menu_find_widget_of_type(page, "states", WIDGET_MULTISTATE);
    EXPECT(states != NULL && states->state_count == 2 && states->colour[1] != MENU_COLOUR_TRANSPARENT && states->colour[3] == MENU_COLOUR_TRANSPARENT);
    /* the bounds start empty at (640, 400, 0, 0) and grow with the widgets */
    EXPECT(page->left == 10 && page->top == 10 && page->right == 410 && page->bottom == 310);
}

/* The class constructors take the size of the pictures they load. */
static void test_picture_sizes(MenuPage *page)
{
    MenuWidget *tick = menu_find_widget_of_type(page, "tick", WIDGET_CHECKBOX);
    EXPECT(tick != NULL && tick->width == 12 && tick->height == 14);
    MenuWidget *states = menu_find_widget_of_type(page, "states", WIDGET_MULTISTATE);
    EXPECT(states != NULL && states->width == 12 && states->height == 14 && states->image[0] == NULL && states->image[1] != NULL);
    MenuWidget *panel = menu_find_widget_of_type(page, "panel", WIDGET_GROUPBOX);
    EXPECT(panel != NULL && panel->width == 12 && panel->height == 14);
    MenuWidget *region = menu_find_widget_of_type(page, "region", WIDGET_VALUEBAR);
    EXPECT(region != NULL && region->width == 12 && region->height == 14);
    /* the thumb is a fifth of the bar, on the value (0x4746d0) */
    EXPECT(region->thumb_left == 300 && region->thumb_right == 302);
}

/* AddTextBox (0x4205d0): a text wider than the box becomes one box per line, `h` apart. */
static void test_split_text_box(MenuSystem *menu, MenuPage *page)
{
    int found = 0;
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *box = &page->widgets[i];
        if (box->type != WIDGET_TEXTBOX || strcmp(box->name, "long") != 0) continue;
        EXPECT(box->has_text_override);
        if (found == 0) EXPECT(box->y == 50 && strcmp(box->text, "aaa bbb") == 0);
        if (found == 1) EXPECT(box->y == 62 && strcmp(box->text, "ccc ddd") == 0);
        found++;
    }
    EXPECT(found == 2);
    (void)menu;
}

/* OnLButtonDown / OnLButtonUp (0x41f970, 0x41f730): every button under
   the pointer is pressed and clicks; a disabled one is pressed but does
   not click; the second press of a double click presses nothing. */
static void test_button_routing(MenuSystem *menu, MenuPage *page)
{
    MenuWidget *first = menu_find_widget(page, "first"), *second = menu_find_widget(page, "second");
    menu_set_int(menu, "gMissionNumber", 1);
    menu_set_int(menu, "gDifficultyLevel", 1);
    press(menu, 40, 15);
    EXPECT(first->armed && first->pressed && second->armed && second->pressed);
    release(menu, 40, 15);
    EXPECT(!first->armed && !second->armed && !first->pressed);
    EXPECT(menu_get_int(menu, "gMissionNumber") == 3 && menu_get_int(menu, "gDifficultyLevel") == 2);
    /* moving away draws the button up; back over it, down again (0x46da60) */
    press(menu, 15, 15);
    InputState input;
    frame(&input, 200, 200);
    input.left_held = true;
    step(menu, &input);
    EXPECT(first->armed && !first->pressed);
    frame(&input, 15, 15);
    input.left_held = true;
    step(menu, &input);
    EXPECT(first->pressed);
    release(menu, 15, 15);
    /* DisableThis (+0x776): pressed, but the release fires nothing */
    menu_set_int(menu, "gMissionNumber", 1);
    first->disabled = true;
    press(menu, 15, 15);
    EXPECT(first->armed);
    release(menu, 15, 15);
    EXPECT(menu_get_int(menu, "gMissionNumber") == 1);
    first->disabled = false;
    /* a double click's second press is WM_LBUTTONDBLCLK: no button is pressed */
    frame(&input, 15, 15);
    input.left_pressed = input.left_held = input.left_double_clicked = true;
    step(menu, &input);
    EXPECT(!first->armed);
    release(menu, 15, 15);
    EXPECT(menu_get_int(menu, "gMissionNumber") == 1);
}

/* CListBox (0x46ffc0, 0x4705c0, 0x470880, 0x46fed0) and OnRButtonUp (0x41fc20). */
static void test_list_box(MenuSystem *menu, MenuPage *page)
{
    MenuWidget *list = menu_find_widget_of_type(page, "entries", WIDGET_LISTBOX);
    EXPECT(list != NULL && list->rows == 6 && list->arrows[0].x == 94 && list->arrows[1].y == 94);
    char text[16];
    for (int i = 0; i < 20; i++) {
        snprintf(text, sizeof text, "row %d", i);
        menu_list_add(menu, page, list, text, MENU_COLOUR_TRANSPARENT);
    }
    /* the thumb: 28 * 6 / 20 = 8 pixels at the track's top; never below 5 */
    EXPECT(list->scrollable && list->thumb_top == 66 && list->thumb_bottom == 74);
    /* a click on the third row selects entry 3 */
    press(menu, 20, 75);
    release(menu, 20, 75);
    EXPECT(list->selected == 3 && list->current_row == 3);
    /* the down arrow scrolls one entry when released over it, not when pressed */
    press(menu, 100, 100);
    EXPECT(list->top == 0 && list->arrows[1].armed && list->arrows[1].pressed);
    release(menu, 100, 100);
    EXPECT(list->top == 1 && !list->arrows[1].armed);
    /* a press on the track below the thumb pages down by the rows */
    press(menu, 100, 90);
    release(menu, 100, 90);
    EXPECT(list->top == 7);
    /* the thumb follows a drag: the pointer's offset in the thumb is kept */
    int grab = list->thumb_top + 2;
    press(menu, 100, grab);
    EXPECT(list->dragging && list->drag_offset == 2);
    InputState input;
    frame(&input, 100, 92);
    input.left_held = true;
    step(menu, &input);
    EXPECT(list->top == 14);       /* past the end of the track: count - rows */
    release(menu, 100, 92);
    EXPECT(!list->dragging);
    /* a right release over the list selects nothing */
    frame(&input, 20, 60);
    input.right_released = true;
    step(menu, &input);
    EXPECT(list->selected == 0);
    /* ClearEntries keeps the selection and the thumb */
    list->selected = 2;
    menu_list_clear(list);
    EXPECT(list->entry_count == 0 && list->selected == 2 && list->top == 0);
    list->selected = 0;
}

/* CValueBar (0x474a00, 0x474810, 0x474d90, release 0x41f88d): a press
   beside the thumb steps once and repeats every 200 ms; the commands run
   on the release only; a drag moves the thumb with the pointer. */
static void test_value_bar(MenuSystem *menu, MenuPage *page)
{
    MenuWidget *bar = menu_find_widget_of_type(page, "speed", WIDGET_VALUEBAR);
    EXPECT(bar != NULL && bar->value == 50 && bar->thumb_left == 50 && bar->thumb_right == 70);
    menu_set_int(menu, "gLimitedModelPct", 7);
    press(menu, 15, 155);
    EXPECT(bar->value == 40 && bar->repeating && menu_get_int(menu, "gLimitedModelPct") == 7);
    idle(menu, 15, 155, 100);
    EXPECT(bar->value == 40);
    idle(menu, 15, 155, 120);
    EXPECT(bar->value == 30);
    release(menu, 15, 155);
    EXPECT(!bar->repeating && menu_get_int(menu, "gLimitedModelPct") == 30);
    /* grab the thumb (x 34..54 for 30) at its left edge and drag it to the
       middle: 0.5 * 100.0f * 10 * 10 * -0.01f is -49.9999988, so the
       truncated value is 49 and the step makes it 40 (a faithful quirk) */
    EXPECT(bar->thumb_left == 34);
    press(menu, bar->thumb_left, 155);
    EXPECT(bar->dragging && bar->drag_offset == 0);
    InputState input;
    frame(&input, 50, 155);
    input.left_held = true;
    step(menu, &input);
    EXPECT(bar->thumb_left == 50 && bar->value == 40);
    release(menu, 50, 155);
    EXPECT(!bar->dragging && menu_get_int(menu, "gLimitedModelPct") == 40 && bar->thumb_left == 42);
}

/* IsUncovered (0x425150): an animation under a page that covers it does not step. */
static void test_covered_animation(MenuSystem *menu)
{
    MenuPage *page = menu_top(menu);
    MenuWidget *spinner = menu_find_widget_of_type(page, "spinner", WIDGET_ANIMATION);
    EXPECT(spinner != NULL && spinner->frame_count == 4 && spinner->hide_at_end && spinner->hidden_until_step);
    menu_animation_set_mode(spinner, ANIM_LOOP_FORWARD_CYCLE);
    InputState input;
    frame(&input, 0, 0);
    now += 200;
    step(menu, &input);
    int frame_before = spinner->frame;
    EXPECT(!spinner->hidden_until_step);
    EXPECT(menu_open(menu, "COVER"));
    for (int i = 0; i < 20; i++) {
        now += 100;
        step(menu, &input);
    }
    spinner = menu_find_widget_of_type(menu->pages[0], "spinner", WIDGET_ANIMATION);
    EXPECT(spinner->frame == frame_before);
    menu_close_top(menu);
    now += 100;
    step(menu, &input);
    EXPECT(spinner->frame != frame_before);
}

/* GetGameSaves (0x45db60) and HasSaveInSlot0 (0x47aa70): the files of
   the game type, slot 0 upwards until one is missing. */
static void test_saves_from_files(MenuSystem *menu)
{
    test_make_directory(TEST_ROOT "/GameSave");
    snprintf(menu->save_directory, sizeof menu->save_directory, "%s", TEST_ROOT "/GameSave");
    remove(TEST_ROOT "/GameSave/S0.SAV");
    remove(TEST_ROOT "/GameSave/S1.SAV");
    remove(TEST_ROOT "/GameSave/S3.SAV");
    remove(TEST_ROOT "/GameSave/P0.SAV");
    menu_set_int(menu, "gGameType", GAME_TYPE_CAMPAIGN);
    EXPECT(!menu_has_save_in_slot0(menu));
    write_file(TEST_ROOT "/GameSave/S0.SAV", "x");
    write_file(TEST_ROOT "/GameSave/S1.SAV", "x");
    write_file(TEST_ROOT "/GameSave/S3.SAV", "x");
    EXPECT(menu_has_save_in_slot0(menu));
    menu_set_int(menu, "gGameType", GAME_TYPE_SKIRMISH);
    EXPECT(!menu_has_save_in_slot0(menu));
    menu_set_int(menu, "gGameType", GAME_TYPE_CAMPAIGN);
    EXPECT(menu_open(menu, "SAVES"));
    InputState input;
    frame(&input, 0, 0);
    step(menu, &input);
    MenuWidget *saves = menu_find_widget_of_type(menu_top(menu), "saves", WIDGET_LISTBOX);
    /* the empty slot, then slots 0 and 1; slot 2 is missing, so slot 3 is not listed */
    EXPECT(saves != NULL && saves->entry_count == 3 && saves->entries[0] == NULL);
    EXPECT(saves->entry_data[1] == 0 && saves->entry_data[2] == 1);
    /* the top row of an empty-slot list selects nothing; the next one entry 1 */
    press(menu, 20, 12);
    release(menu, 20, 12);
    EXPECT(saves->selected == 0);
    press(menu, 20, 22);
    release(menu, 20, 22);
    EXPECT(saves->selected == 2);
    menu_close_top(menu);
}

/* FindPageIndex (0x476040): an unknown page name is row 0. */
/* ---- exact colours (10-render/shapes.md, area 8 Draw functions) ---- */

static uint16_t pixel_of(const MenuSystem *menu, MenuColour colour)
{
    uint32_t rgb = menu_colour_rgb(menu, colour);
    return rgb15((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff);
}

/* Draw `widgets` as the only page, over a frame filled with `ground`. */
static void draw_alone(MenuSystem *menu, Framebuffer *buffer, MenuWidget *widgets, int count, uint16_t ground)
{
    MenuPage page;
    memset(&page, 0, sizeof page);
    snprintf(page.name, sizeof page.name, "COLOURS");
    page.widgets = widgets;
    page.has_background = true;    /* no picture: the frame keeps the ground */
    page.widget_count = count;
    int kept_count = menu->page_count;
    MenuPage *kept = menu->pages[0];
    menu->pages[0] = &page;
    menu->page_count = 1;
    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++) buffer->rgb[i] = ground;
    menu_draw(menu, buffer);
    menu->pages[0] = kept;
    menu->page_count = kept_count;
}

static MenuWidget colour_widget(MenuWidgetType type, int x, int y, MenuColour c0, MenuColour c1, MenuColour c2)
{
    MenuWidget widget;
    memset(&widget, 0, sizeof widget);
    widget.type = type;
    widget.x = x;
    widget.y = y;
    widget.width = 40;
    widget.height = 20;
    widget.text_id = -1;
    widget.colour[0] = c0;
    widget.colour[1] = c1;
    widget.colour[2] = c2;
    return widget;
}

static void test_exact_colours(MenuSystem *menu, GameData *data, HudAssets *hud)
{
    MenuColour red = menu_colour(menu, "Red"), black = menu_colour(menu, "Black");
    /* FindColour (0x475f10): case sensitive, a miss is row 0, Transparent */
    EXPECT(red == 1 && menu_colour(menu, "red") == MENU_COLOUR_TRANSPARENT);
    EXPECT(menu_colour(menu, "grey") == MENU_COLOUR_TRANSPARENT && menu_colour(menu, "Transparent") == 0);
    EXPECT(menu_colour_rgb(menu, red) == 0x5a0010 && menu_colour_rgb(menu, 99) == 0);

    Framebuffer *buffer = calloc(1, sizeof *buffer);
    EXPECT(buffer != NULL);
    buffer->true_colour = true;
    const uint16_t ground = 0x1234;
    MenuWidget widgets[6];
    /* CEditBox::Draw (0x473950): back 0 keeps the screen, framed when the
       border is not 0; nothing at all with both 0; a filled box edged in
       the border colour even when that is 0 (black) */
    widgets[0] = colour_widget(WIDGET_EDITBOX, 10, 10, MENU_COLOUR_TRANSPARENT, red, red);
    widgets[1] = colour_widget(WIDGET_EDITBOX, 60, 10, MENU_COLOUR_TRANSPARENT, MENU_COLOUR_TRANSPARENT, red);
    widgets[2] = colour_widget(WIDGET_EDITBOX, 110, 10, red, MENU_COLOUR_TRANSPARENT, red);
    /* CGroupBox::Draw (0x46e870): no test of the back colour, Transparent fills black */
    widgets[3] = colour_widget(WIDGET_GROUPBOX, 160, 10, MENU_COLOUR_TRANSPARENT, red, MENU_COLOUR_TRANSPARENT);
    /* CValueBar::Draw (0x474f70): the number box only for a back colour that is not 0 */
    widgets[4] = colour_widget(WIDGET_VALUEBAR, 210, 10, black, red, red);
    widgets[5] = colour_widget(WIDGET_VALUEBAR, 210, 40, black, red, red);
    for (int i = 4; i < 6; i++) {
        widgets[i].maximum = 10;
        widgets[i].shows_number = true;
        widgets[i].thumb_left = 210;
        widgets[i].thumb_right = 218;
        widgets[i].colour[3] = red;
        widgets[i].colour[4] = red;
    }
    widgets[4].colour[5] = MENU_COLOUR_TRANSPARENT;
    widgets[5].colour[5] = red;
    draw_alone(menu, buffer, widgets, 6, ground);
    EXPECT(buffer->rgb[15 * SCREEN_WIDTH + 10] == pixel_of(menu, red) && buffer->rgb[15 * SCREEN_WIDTH + 20] == ground);
    EXPECT(buffer->rgb[15 * SCREEN_WIDTH + 60] == ground && buffer->rgb[10 * SCREEN_WIDTH + 70] == ground);
    EXPECT(buffer->rgb[15 * SCREEN_WIDTH + 110] == 0 && buffer->rgb[15 * SCREEN_WIDTH + 120] == pixel_of(menu, red));
    EXPECT(buffer->rgb[15 * SCREEN_WIDTH + 160] == pixel_of(menu, red) && buffer->rgb[15 * SCREEN_WIDTH + 170] == 0);
    EXPECT(buffer->rgb[15 * SCREEN_WIDTH + 251] == ground && buffer->rgb[15 * SCREEN_WIDTH + 260] == ground);
    EXPECT(buffer->rgb[45 * SCREEN_WIDTH + 251] == pixel_of(menu, red) && buffer->rgb[45 * SCREEN_WIDTH + 260] == pixel_of(menu, red));

    /* DrawBevelBox (0x415780): left, bottom, right, top; the top-right
       corner is light, the bottom-left corner dark */
    menu_bevel_box(menu, buffer, 300, 100, 10, 8, red, menu_colour(menu, "White"), MENU_COLOUR_TRANSPARENT);
    EXPECT(buffer->rgb[103 * SCREEN_WIDTH + 304] == pixel_of(menu, red));
    EXPECT(buffer->rgb[100 * SCREEN_WIDTH + 309] == 0x7fff && buffer->rgb[107 * SCREEN_WIDTH + 300] == 0);

    /* 8-bit: the nearest of entries 2..255 of the shown palette, so black
       is never entry 0 or 1 */
    buffer->true_colour = false;
    hud->palette = &data->palette;
    HudPen pen = menu_pen(menu, buffer, red);
    EXPECT(pen.index == palette_nearest_in_range(&data->palette, 0x5a >> 2, 0, 0x10 >> 2, 2, 256));
    EXPECT(menu_pen(menu, buffer, black).index >= 2);
    menu_hline(menu, buffer, 0, 0, 4, red);
    EXPECT(buffer->pixels[3] == pen.index && buffer->pixels[4] == 0);
    hud->palette = NULL;
    free(buffer);
}

/* Off NT 4 (IsWindowsNTMachine 0x47a320 false) the main menu keeps
   "Multiplayer Game" (0x41e676); with no network type found the game
   type page gets Null Modem in Modem / Serial's slot and loses LAN and
   Internet (0x41e9f0); Practice there leads to the skirmish set-up. */
static void test_game_type_pages(MenuSystem *menu)
{
    EXPECT(menu_open(menu, "MAINMENU"));
    MenuPage *main_page = menu_top(menu);
    EXPECT(menu_find_widget(main_page, "startNewGame") == NULL && menu_find_widget(main_page, "practice") == NULL);
    MenuWidget *multiplayer = menu_find_widget(main_page, "startMultiplayer");
    EXPECT(multiplayer != NULL && multiplayer->command_count == 1);
    EXPECT(menu_open(menu, "MULTIPLAYERTYPE"));
    MenuPage *page = menu_top(menu);
    EXPECT(page->widget_count == 2 && strcmp(page->widgets[0].name, "null") == 0 && strcmp(page->widgets[1].name, "skirmish") == 0);
    const MenuWidget *null_modem = &page->widgets[0];
    EXPECT(null_modem->x == 250 && null_modem->y == 245 && null_modem->width == 140 && null_modem->height == 20);
    EXPECT(null_modem->command_count == 4 && null_modem->text_id == menu_text_id(menu, "NullModem"));
    EXPECT(null_modem->colour[0] == menu_colour(menu, "LightRed") && null_modem->colour[5] == menu_colour(menu, "ButtonDownColour"));
    EXPECT(menu_find_widget(page, "network") == NULL && menu_find_widget(page, "internet") == NULL);
    EXPECT(page->widgets[1].command_count == 3);
    menu_close_top(menu);
    menu_close_top(menu);
}

static void test_page_index(MenuSystem *menu)
{
    EXPECT(menu_open(menu, "NO_SUCH_PAGE"));
    EXPECT(strcmp(menu_top(menu)->name, "NO_SUCH_PAGE") == 0 && menu_top(menu)->menu_row == 0);
    EXPECT(menu_find_widget(menu_top(menu), "first") != NULL);
    menu_close_top(menu);
}

int main(void)
{
    test_enter_output_directory();
    test_make_directory(TEST_ROOT);
    test_make_directory(TEST_ROOT "/UI_DATA");
    test_make_directory(TEST_ROOT "/UI_GFX");
    write_file(TEST_ROOT "/UI_DATA/widgets.uil", WIDGETS_PAGE);
    write_file(TEST_ROOT "/UI_DATA/cover.uil", COVER_PAGE);
    write_file(TEST_ROOT "/UI_DATA/saves.uil", SAVES_PAGE);
    write_file(TEST_ROOT "/UI_DATA/main.uil", MAIN_PAGE);
    write_file(TEST_ROOT "/UI_DATA/mptype.uil", GAME_TYPE_PAGE);
    write_bmp(TEST_ROOT "/UI_GFX/pic.bmp", 12, 14);
    write_bmp(TEST_ROOT "/UI_GFX/strip.bmp", 40, 10);

    static GameData data;
    for (int i = 0; i < 256; i++) {
        data.palette.red[i] = (uint8_t)i;
        data.palette.green[i] = (uint8_t)(i / 2);
        data.palette.blue[i] = (uint8_t)(255 - i);
    }
    static const char *const texts[][2] = {{"NoText", ""}, {"Long", "aaa bbb ccc ddd"}, {"EmptySlot", "Empty"},
                                           {"NullModem", "Null Modem"}};
    build_strings(&data.text, texts, 4);
    static const char *const menus[][2] = {{"WIDGETS", "widgets.uid"}, {"COVER", "cover.uid"}, {"SAVES", "saves.uid"},
                                           {"MAINMENU", "main.uid"}, {"MULTIPLAYERTYPE", "mptype.uid"}};
    build_menus(&data.menus, menus, 5);
    build_colours(&data.colours);

    static Font font;
    font.line_height = 10;
    font.space_advance = 4;
    font.spacing = 6;
    static HudAssets hud;
    hud.font = &font;
    hud.font_colour = &font;

    MenuSystem *menu = calloc(1, sizeof *menu);
    EXPECT(menu_init(menu, &data, TEST_ROOT, &hud));
    EXPECT(menu_open(menu, "WIDGETS"));
    MenuPage *page = menu_top(menu);
    InputState input;
    frame(&input, 0, 0);
    step(menu, &input);           /* the page's transition (none) ends and the input comes back */
    test_loader(page);
    test_picture_sizes(page);
    test_split_text_box(menu, page);
    test_button_routing(menu, page);
    test_list_box(menu, page);
    test_value_bar(menu, page);
    test_covered_animation(menu);
    test_saves_from_files(menu);
    test_page_index(menu);
    test_exact_colours(menu, &data, &hud);
    test_game_type_pages(menu);
    menu_free(menu);
    free(menu);
    printf("menu widgets ok\n");
    return 0;
}
