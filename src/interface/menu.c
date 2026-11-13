/* The widget engine: page loading, the variable registry, events, the
   deferred navigation and drawing (spec 11.2). Commands live in
   menu_commands.c; the score and globe screens add their own drawing. */
#include "interface/menu.h"
#include "core/text.h"

#include "interface/config.h"
#include "interface/credits_page.h"
#include "interface/menu_commands.h"
#include "interface/menu_palette.h"
#include "interface/menu_transition.h"
#include "interface/menu_variables.h"
#include "interface/menu_widgets.h"
#include "interface/globe.h"
#include "interface/score.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const ClipRect SCREEN_CLIP = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
#define BUTTON_FLASH_MS 0x1f4    /* CButton::Flash (0x46d7b0): 500 ms down */

static PaletteMatcher *active_matcher(MenuSystem *menu)
{
    return menu->over_game ? &menu->game_matcher : &menu->matcher;
}

void menu_set_game_palette(MenuSystem *menu, const Palette *palette)
{
    palette_matcher_free(&menu->game_matcher);
    palette_matcher_init(&menu->game_matcher, palette);
}

/* ---- variables ---- */

static MenuVariable *find_variable(MenuSystem *menu, const char *name, bool create)
{
    for (int i = 0; i < menu->variable_count; i++) {
        if (strcmp(menu->variables[i].name, name) == 0) return &menu->variables[i];
    }
    if (!create || menu->variable_count == MENU_VARIABLES) return NULL;
    MenuVariable *variable = &menu->variables[menu->variable_count++];
    snprintf(variable->name, sizeof variable->name, "%s", name);
    variable->value = 0;
    return variable;
}

int32_t menu_get_int(MenuSystem *menu, const char *name)
{
    MenuVariable *variable = find_variable(menu, name, false);
    return variable != NULL ? variable->value : 0;
}

/* The value is kept as the variable's global holds it (its table width
   and sign, menu_variables.h), so every reader sees the same number. */
void menu_set_int(MenuSystem *menu, const char *name, int32_t value)
{
    MenuVariable *variable = find_variable(menu, name, true);
    if (variable != NULL) variable->value = menu_variable_normalise(name, value);
}

static MenuString *find_string(MenuSystem *menu, const char *name, bool create)
{
    for (int i = 0; i < menu->string_count; i++) {
        if (strcmp(menu->strings[i].name, name) == 0) return &menu->strings[i];
    }
    if (!create || menu->string_count == MENU_STRINGS) return NULL;
    MenuString *string = &menu->strings[menu->string_count++];
    snprintf(string->name, sizeof string->name, "%s", name);
    string->value[0] = 0;
    return string;
}

const char *menu_get_string(MenuSystem *menu, const char *name)
{
    MenuString *string = find_string(menu, name, false);
    return string != NULL ? string->value : NULL;
}

void menu_set_string(MenuSystem *menu, const char *name, const char *value)
{
    MenuString *string = find_string(menu, name, true);
    if (string != NULL) snprintf(string->value, sizeof string->value, "%s", value);
}

bool menu_constant(const char *token, int32_t *out)
{
    static const char *const GAME_STATES[] = {"GameStateIntro", "GameStateBriefing", "GameStateMainLoop",
                                              "GameStateLoad", "GameStateSave", "GameStateQuit"};
    static const char *const ANIMATIONS[] = {"AnimStopped", "AnimLoopForwardCycle", "AnimLoopBackwardCycle",
                                             "AnimLoopToggleCycle", "AnimLoopForwardOnce", "AnimLoopBackwardOnce",
                                             "AnimLoopToggleOnce", "AnimStepForwardCycle", "AnimStepBackwardCycle",
                                             "AnimStepToggleCycle", "AnimStepForwardToEnd", "AnimStepBackwardToStart"};
    static const char *const GAME_TYPES[] = {"GameTypeCampaign", "GameTypeSkirmish", "GameTypeNetwork",
                                             "GameTypeSerial", "GameTypeModem", "GameTypeInternet"};
    for (int i = 0; i < 6; i++) if (strcmp(token, GAME_STATES[i]) == 0) { *out = i; return true; }
    for (int i = 0; i < 12; i++) if (strcmp(token, ANIMATIONS[i]) == 0) { *out = i; return true; }
    for (int i = 0; i < 6; i++) if (strcmp(token, GAME_TYPES[i]) == 0) { *out = i; return true; }
    if (strcmp(token, "TRUE") == 0 || strcmp(token, "ON") == 0) { *out = 1; return true; }
    if (strcmp(token, "FALSE") == 0 || strcmp(token, "OFF") == 0) { *out = 0; return true; }
    if (token[0] == '-' || isdigit((unsigned char)token[0])) { *out = atoi(token); return true; }
    return false;
}

/* ---- tables ---- */

MenuColour menu_colour(MenuSystem *menu, const char *name)
{
    /* case-sensitive like 0x475f10; an unknown name (the main menu's "grey",
       "JhighLightText") is row 0, Transparent */
    if (name == NULL) return MENU_COLOUR_TRANSPARENT;
    int row = uib_find_key(&menu->data->colours, name);
    return row > 0 ? row : MENU_COLOUR_TRANSPARENT;
}

uint32_t menu_colour_rgb(const MenuSystem *menu, MenuColour colour)
{
    if (colour < 0 || (size_t)colour >= menu->data->colours.count) return 0;
    return menu->data->colours.entries[colour].extra[0];
}

HudPen menu_pen(const MenuSystem *menu, const Framebuffer *buffer, MenuColour colour)
{
    uint32_t rgb = menu_colour_rgb(menu, colour);
    int red = (rgb >> 16) & 0xff, green = (rgb >> 8) & 0xff, blue = rgb & 0xff;
    HudPen pen = {0, rgb15(red, green, blue)};
    /* the 8-bit index is searched only for an 8-bit frame, as each shape
       does (gBitDepth 0x4e6cd8 == 8) */
    if (!buffer->true_colour && menu->hud->palette != NULL) {
        pen.index = palette_nearest_index(menu->hud->palette, red >> 2, green >> 2, blue >> 2);
    }
    return pen;
}

int menu_text_id(const MenuSystem *menu, const char *key)
{
    if (key == NULL || key[0] == 0 || strcmp(key, "NoText") == 0) return -1;
    return uib_find_key_nocase(&menu->data->text, key);
}

const char *menu_text(const MenuSystem *menu, int id)
{
    if (id < 0 || (size_t)id >= menu->data->text.count) return "";
    return menu->data->text.entries[id].value;
}

/* LoadMenuImage (0x479650) picks the file by the screen: in 16-bit
   colour outside the game the .tga, else the .bmp, else UI_gfx\error.bmp;
   in 8-bit colour or in the game the .bmp alone, without the fallback.
   The animations name their file kind themselves (0x4752e5). */
static int picture_files(MenuSystem *menu, MenuPictureKind kind, const char *files[3])
{
    if (kind == MENU_PICTURE_TGA) {
        files[0] = ".tga";
        return 1;
    }
    if (kind == MENU_PICTURE_BMP || menu_screen_depth(menu) != 16 ||
        menu_get_int(menu, "gGameState") == GAME_STATE_MAIN_LOOP) {
        files[0] = ".bmp";
        return 1;
    }
    files[0] = ".tga";
    files[1] = ".bmp";
    files[2] = NULL;          /* error.bmp */
    return 3;
}

const UiImage *menu_page_picture(MenuSystem *menu, MenuPage *page, const char *name, MenuPictureKind kind)
{
    /* the constructors compare the name with NONE ignoring case (_stricmp 0x4b8db0) */
    if (name == NULL || name[0] == 0 || text_compare_nocase(name, "NONE") == 0) return NULL;
    char key[MENU_NAME_LENGTH];
    snprintf(key, sizeof key, "%d:%s", (int)kind, name);
    for (int i = 0; i < page->image_count; i++) {
        if (strcmp(page->image_names[i], key) == 0) return page->images[i].pixels != NULL ? &page->images[i] : NULL;
    }
    if (page->image_count == MENU_PAGE_IMAGES) return NULL;
    int slot = page->image_count++;
    snprintf(page->image_names[slot], MENU_NAME_LENGTH, "%s", key);
    const char *files[3];
    int count = picture_files(menu, kind, files);
    for (int i = 0; i < count; i++) {
        const char *base = files[i] != NULL ? name : "error";
        const char *suffix = files[i] != NULL ? files[i] : ".bmp";
        if (ui_image_load_file(menu->data_directory, base, suffix, active_matcher(menu), &page->images[slot])) {
            return &page->images[slot];
        }
    }
    fprintf(stderr, "menu: no image %s\n", name);
    return NULL;
}

const UiImage *menu_page_image(MenuSystem *menu, MenuPage *page, const char *name)
{
    return menu_page_picture(menu, page, name, MENU_PICTURE_MENU);
}

/* ---- widgets ---- */

void menu_widget_set_text(MenuWidget *widget, const char *text)
{
    snprintf(widget->text, sizeof widget->text, "%s", text);
    widget->has_text_override = true;
    widget->cursor = (int)strlen(widget->text);    /* the string setters put the cursor at the end (0x4685db) */
}

MenuWidget *menu_find_widget_of_type(MenuPage *page, const char *name, MenuWidgetType type)
{
    if (page == NULL) return NULL;
    for (int i = 0; i < page->widget_count; i++) {
        if (page->widgets[i].type == type && strcmp(page->widgets[i].name, name) == 0) return &page->widgets[i];
    }
    return NULL;
}

MenuWidget *menu_find_widget(MenuPage *page, const char *name)
{
    if (page == NULL) return NULL;
    for (int i = 0; i < page->widget_count; i++) {
        if (strcmp(page->widgets[i].name, name) == 0) return &page->widgets[i];
    }
    return NULL;
}

/* ---- widget construction (the CInterface::Add* functions 0x41fe10 ..
   0x420e40, the record readers 0x4217a0 .. 0x4240f0 and the class
   constructors) ---- */

/* The page's bounding box grows to take a new widget in (every Add
   function, e.g. 0x41fee0..0x41ff1c); removing a widget never shrinks it. */
static void grow_bounds(MenuPage *page, const MenuWidget *widget)
{
    if (widget->x < page->left) page->left = widget->x;
    if (widget->x + widget->width > page->right) page->right = widget->x + widget->width;
    if (widget->y < page->top) page->top = widget->y;
    if (widget->y + widget->height > page->bottom) page->bottom = widget->y + widget->height;
}

/* A zeroed widget at the end of the page (the CInterface::Add* slot
   search); NULL when no memory is left. Earlier widget pointers of the
   page become invalid. The bounds grow once the constructor is done. */
static MenuWidget *append_widget(MenuPage *page, MenuWidgetType type, const char *name, int x, int y, int width, int height)
{
    MenuWidget *widgets = realloc(page->widgets, sizeof *widgets * (size_t)(page->widget_count + 1));
    if (widgets == NULL) return NULL;
    page->widgets = widgets;
    MenuWidget *widget = &widgets[page->widget_count++];
    memset(widget, 0, sizeof *widget);
    widget->type = type;
    snprintf(widget->name, sizeof widget->name, "%s", name);
    widget->x = x;
    widget->y = y;
    widget->width = width;
    widget->height = height;
    widget->text_id = -1;
    widget->text_id2 = -1;
    return widget;
}

/* A picture that sets the widget's size, as the class constructors do
   with every picture they load (0x46d62e, 0x46e6b5, 0x473074, 0x474537 ...). */
static const UiImage *sized_picture(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const char *name)
{
    const UiImage *picture = menu_page_image(menu, page, name);
    if (picture != NULL) {
        widget->width = picture->width;
        widget->height = picture->height;
    }
    return picture;
}

/* CUIObject::AddCommand (0x4243a0): empty lines and lines starting with
   '/', a space or a tab are skipped; an init command runs at once
   (RunInitCommand 0x46c420), any other is stored. The eleventh stored
   command is the fatal error 'No free slot for another command' in the
   original; the port drops it (docs/KNOWN-DIFFERENCES.md). */
static void add_command_line(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const char *line)
{
    if (line[0] == 0 || line[0] == '/' || line[0] == ' ' || line[0] == '\t') return;
    MenuCommand command;
    bool immediate;
    if (!menu_command_parse(line, &command, &immediate)) {
        fprintf(stderr, "menu: UI command {%s} is unknown, and was ignored.\n", line);
        return;
    }
    if (immediate) {
        menu_command_immediate(menu, page, widget, &command);
    } else if (widget->command_count < UI_SCRIPT_MAX_COMMANDS) {
        widget->commands[widget->command_count++] = command;
    } else {
        fprintf(stderr, "menu: no free slot for another command (%s)\n", line);
    }
}

void menu_widget_add_command(MenuWidget *widget, const char *line)
{
    bool immediate;
    if (widget->command_count < UI_SCRIPT_MAX_COMMANDS &&
        menu_command_parse(line, &widget->commands[widget->command_count], &immediate)) {
        widget->command_count++;
    }
}

/* Word `n` of a record line (GetToken 0x475da0). */
static void word_of(const char *line, int n, char *out, size_t out_size)
{
    ui_token(line, n, out, out_size);
}

/* The colour of a line's first word (FindColour 0x475f10). */
static MenuColour colour_word(MenuSystem *menu, const char *line)
{
    char word[UI_SCRIPT_LINE_LENGTH];
    word_of(line, 0, word, sizeof word);
    return menu_colour(menu, word);
}

/* The text id of a line's first word (FindTextId 0x475f90). */
static int text_word(MenuSystem *menu, const char *line)
{
    char word[UI_SCRIPT_LINE_LENGTH];
    word_of(line, 0, word, sizeof word);
    return menu_find_text_id(menu, word);
}

/* The two pictures of a button or a toggle button: the up picture, then
   the down one, each setting the size (0x46d5f0, 0x46d68f). */
static void button_pictures(MenuSystem *menu, MenuPage *page, MenuWidget *button, const char *up_line, const char *down_line)
{
    char up[UI_SCRIPT_LINE_LENGTH], down[UI_SCRIPT_LINE_LENGTH];
    word_of(up_line, 0, up, sizeof up);
    word_of(down_line, 0, down, sizeof down);
    button->image[0] = sized_picture(menu, page, button, up);
    button->image[1] = sized_picture(menu, page, button, down);
    button->distinct_pictures = text_compare_nocase(up, down) != 0;
}

/* CInterface::AddTextBox (0x4205d0): a text that does not fit the box's
   width is split at spaces and the break character 0xac (which also ends
   a line) into lines; the first box shows the first line, every further
   line gets a new box `height` lower. A text without any break point is
   the fatal error 'The string ... is too long' in the original; the port
   keeps it in one box (docs/KNOWN-DIFFERENCES.md). Returns the first box. */
static MenuWidget *add_text_box(MenuSystem *menu, MenuPage *page, const MenuTextBoxSpec *spec, int text_id)
{
    MenuWidget *box = append_widget(page, WIDGET_TEXTBOX, spec->name, spec->x, spec->y, spec->width, spec->height);
    if (box == NULL) return NULL;
    box->colour[0] = spec->background;
    box->colour[1] = spec->highlight;
    box->colour[2] = spec->lowlight;
    box->colour[3] = spec->font;
    box->align = spec->align;
    box->underline = spec->underline;
    box->text_id = text_id;
    grow_bounds(page, box);
    int first = page->widget_count - 1;
    const char *text = menu_text(menu, text_id);
    uint32_t width = (uint32_t)spec->width;
    if ((uint32_t)menu_text_width(menu, text) < width) return &page->widgets[first];
    bool breakable = false;
    for (const char *c = text; *c; c++) breakable |= *c == ' ' || (unsigned char)*c == 0xac;
    if (!breakable) {
        fprintf(stderr, "menu: the string '%s' is too long. Has to fit within %u pixels.\n", text, width);
        return &page->widgets[first];
    }
    char line[MENU_STRING_LENGTH];
    const char *cursor = text;
    size_t scan = 0, fit = 0;
    bool first_done = false, last_line = false;
    int y = spec->y;
    for (;;) {
        bool emit = false;
        while (!emit) {
            /* 0x4207f5: to the next space, break character or the end */
            while ((unsigned char)cursor[scan] != 0xac && cursor[scan] != ' ' && cursor[scan] != 0) scan++;
            if (cursor[scan] == ' ') {
                scan++;
            } else if ((unsigned char)cursor[scan] == 0xac) {
                scan++;
                emit = true;
                snprintf(line, sizeof line, "%.*s", (int)scan, cursor);
                if ((uint32_t)menu_text_width(menu, line) < width) fit = scan;
                else scan = fit;
            }
            snprintf(line, sizeof line, "%.*s", (int)scan, cursor);
            if (!emit && (uint32_t)menu_text_width(menu, line) < width && fit != scan) {
                fit = scan;             /* still fits: try the next word */
                continue;
            }
            if (fit == scan && !emit) last_line = true;
            emit = true;
            /* 0x420962: cursor[0 .. fit) is a line, its blanks trimmed */
            snprintf(line, sizeof line, "%.*s", (int)fit, cursor);
            cursor += fit;
            char *start = line;
            while (*start == ' ' || (unsigned char)*start == 0xac) start++;
            size_t length = strlen(start);
            while (length > 0 && (start[length - 1] == ' ' || (unsigned char)start[length - 1] == 0xac)) start[--length] = 0;
            fit = 0;
            scan = 0;
            if (!first_done) {
                first_done = true;
                menu_widget_set_text(&page->widgets[first], start);
                continue;
            }
            y += spec->height;
            MenuWidget *next = append_widget(page, WIDGET_TEXTBOX, spec->name, spec->x, y, spec->width, spec->height);
            if (next == NULL) return &page->widgets[first];
            next->colour[0] = spec->background;
            next->colour[1] = spec->highlight;
            next->colour[2] = spec->lowlight;
            next->colour[3] = spec->font;
            next->align = spec->align;
            next->underline = spec->underline;
            next->text_id = text_id;
            grow_bounds(page, next);
            menu_widget_set_text(next, start);
        }
        if (last_line) break;
    }
    return &page->widgets[first];
}

MenuWidget *menu_add_text_box(MenuSystem *menu, MenuPage *page, const MenuTextBoxSpec *spec)
{
    int text_id = spec->text_key != NULL ? menu_find_text_id(menu, spec->text_key) : menu_find_text_id(menu, "NoText");
    MenuWidget *box = add_text_box(menu, page, spec, text_id);
    if (box != NULL && spec->text != NULL) menu_widget_set_text(box, spec->text);
    return box;
}

MenuWidget *menu_add_group_box(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                               MenuColour fill_colour, MenuColour border_colour, const char *image)
{
    MenuWidget *box = append_widget(page, WIDGET_GROUPBOX, name, x, y, width, height);
    if (box == NULL) return NULL;
    box->colour[0] = fill_colour;
    box->colour[1] = border_colour;
    box->image[0] = sized_picture(menu, page, box, image);
    grow_bounds(page, box);
    return box;
}

void menu_group_box_set_picture(MenuSystem *menu, MenuPage *page, MenuWidget *box, const char *name)
{
    /* CGroupBox::SetfBackImageName (0x46e760): NONE keeps the old size */
    box->image[0] = sized_picture(menu, page, box, name);
}

MenuWidget *menu_add_edit_box(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                              MenuColour bar, MenuColour edge, MenuColour font, bool focused)
{
    (void)menu;
    MenuWidget *edit = append_widget(page, WIDGET_EDITBOX, name, x, y, width, height);
    if (edit == NULL) return NULL;
    edit->colour[0] = bar;
    edit->colour[1] = edge;
    edit->colour[2] = font;
    edit->focused = focused;
    grow_bounds(page, edit);
    return edit;
}

/* The picture strip of an animation (0x4752b8): the main menu's logo and
   eyes are 16-bit .tga strips, every other animation an 8-bit .bmp. */
static const UiImage *animation_strip(MenuSystem *menu, MenuPage *page, const char *name, const char *file)
{
    bool tga = text_compare_nocase(name, "dunelogo") == 0 || text_compare_nocase(name, "l_eye") == 0 ||
               text_compare_nocase(name, "r_eye") == 0;
    return menu_page_picture(menu, page, file, tga ? MENU_PICTURE_TGA : MENU_PICTURE_BMP);
}

MenuWidget *menu_add_animation(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                               const char *image, int fps)
{
    MenuWidget *anim = append_widget(page, WIDGET_ANIMATION, name, x, y, width, height);
    if (anim == NULL) return NULL;
    anim->image[0] = animation_strip(menu, page, name, image);
    anim->image_count = 1;
    /* 0x47535a: the frame count is the strip's width / the widget's width */
    anim->frame_count = anim->image[0] != NULL && width > 0 ? anim->image[0]->width / width : 0;
    /* 0x475451: zero fps is the fatal error 'Cannot have Zero fps'; the
       port takes 10 (docs/KNOWN-DIFFERENCES.md) */
    anim->fps = fps > 0 ? fps : 10;
    anim->mode = ANIM_STOPPED;
    anim->direction = 1;
    anim->frame_time_ms = menu->now_ms;      /* GetTickCount at construction (0x475481) */
    anim->hidden_until_step = true;          /* nothing on screen before the first Draw */
    anim->hide_at_end = true;                /* every caller passes 1 (0x424031, 0x41469d, 0x4147aa) */
    grow_bounds(page, anim);
    return anim;
}

/* The MOVIE record (LoadMovie 0x4240f0): the widget is named after the
   film, the text of its key; mve_lost takes the local side's letter. */
static void load_movie(MenuSystem *menu, MenuPage *page, const UiBlock *block)
{
    char key[MENU_NAME_LENGTH];
    snprintf(key, sizeof key, "%s", block->name);
    if (strcmp(key, "mve_lost") == 0) {
        int side = menu_get_int(menu, "gSideId");
        if (side >= 0 && side <= 2) snprintf(key, sizeof key, "mve_lost%c", "AHO"[side]);
        else fprintf(stderr, "menu: unknown side %d for losing movie\n", side);   /* fatal in the original */
    }
    const char *a0 = block->attributes[0], *a1 = block->attributes[1];
    MenuWidget *movie = append_widget(page, WIDGET_MOVIE, menu_text(menu, menu_find_text_id(menu, key)),
                                      ui_int_token(a0, 0), ui_int_token(a0, 1), ui_int_token(a1, 0), ui_int_token(a1, 1));
    if (movie == NULL) return;
    grow_bounds(page, movie);
    int index = page->widget_count - 1;
    for (int c = 0; c < block->command_count; c++) add_command_line(menu, page, &page->widgets[index], block->commands[c]);
}

/* The widget of one record (the readers 0x4217a0 .. 0x4240f0). */
static void load_record(MenuSystem *menu, MenuPage *page, const UiBlock *block)
{
    const char (*a)[UI_SCRIPT_LINE_LENGTH] = block->attributes;
    if (block->keyword == UI_KEYWORD_MOVIE) {
        load_movie(menu, page, block);
        return;
    }
    if (block->attribute_count < 2) return;
    int x = ui_int_token(a[0], 0), y = ui_int_token(a[0], 1);
    int width = ui_int_token(a[1], 0), height = ui_int_token(a[1], 1);
    MenuWidget *widget = NULL;
    bool grow = true;          /* false where the Add helper grew the bounds itself */
    switch (block->keyword) {
    case UI_KEYWORD_BUTTON:
        widget = append_widget(page, WIDGET_BUTTON, block->name, x, y, width, height);
        if (widget == NULL) return;
        widget->text_id = text_word(menu, a[2]);
        for (int i = 0; i < 6; i++) widget->colour[i] = colour_word(menu, a[3 + i]);   /* hi, lo, up, down, font up, font down */
        button_pictures(menu, page, widget, a[9], a[10]);
        break;
    case UI_KEYWORD_TOGGLEBUTTON:
        widget = append_widget(page, WIDGET_TOGGLE, block->name, x, y, width, height);
        if (widget == NULL) return;
        widget->text_id = text_word(menu, a[2]);
        widget->text_id2 = text_word(menu, a[3]);
        for (int i = 0; i < 6; i++) widget->colour[i] = colour_word(menu, a[4 + i]);
        button_pictures(menu, page, widget, a[10], a[11]);
        break;
    case UI_KEYWORD_GROUPBOX: {
        char picture[UI_SCRIPT_LINE_LENGTH];
        word_of(a[4], 0, picture, sizeof picture);
        menu_add_group_box(menu, page, block->name, x, y, width, height, colour_word(menu, a[2]), colour_word(menu, a[3]),
                           picture);
        widget = &page->widgets[page->widget_count - 1];
        grow = false;
        break;
    }
    case UI_KEYWORD_LISTBOX: case UI_KEYWORD_LISTBOX_MULTI: case UI_KEYWORD_LISTBOXEMPTYSLOT: case UI_KEYWORD_LISTBOX_CROPPED: {
        widget = append_widget(page, WIDGET_LISTBOX, block->name, x, y, width, height);
        if (widget == NULL) return;
        widget->multi_select = block->keyword == UI_KEYWORD_LISTBOX_MULTI;
        widget->empty_slot = block->keyword == UI_KEYWORD_LISTBOXEMPTYSLOT;
        widget->cropped = block->keyword == UI_KEYWORD_LISTBOX_CROPPED;
        /* back, font, frame, highlight, the arrows' hi, lo, up, down */
        for (int i = 0; i < 8; i++) widget->colour[i] = colour_word(menu, a[2 + i]);
        char names[6][UI_SCRIPT_LINE_LENGTH];
        const char *name_list[6];
        for (int i = 0; i < 6; i++) {
            word_of(a[10 + i], 0, names[i], sizeof names[i]);
            name_list[i] = names[i];
            /* region (the box's background), thumb, top up / down, bottom up / down; no size change */
            widget->image[i] = menu_page_image(menu, page, names[i]);
        }
        menu_list_construct(menu, widget, name_list);
        break;
    }
    case UI_KEYWORD_CHECKBOX: {
        widget = append_widget(page, WIDGET_CHECKBOX, block->name, x, y, width, height);
        if (widget == NULL) return;
        for (int i = 0; i < 3; i++) widget->colour[i] = colour_word(menu, a[2 + i]);   /* border, on, off */
        widget->text_id = menu_find_text_id(menu, "NoText");
        char checked[UI_SCRIPT_LINE_LENGTH], unchecked[UI_SCRIPT_LINE_LENGTH];
        word_of(a[5], 0, checked, sizeof checked);
        word_of(a[6], 0, unchecked, sizeof unchecked);
        /* 0x47303a: the checked picture, then the unchecked one, each setting the size */
        widget->image[0] = sized_picture(menu, page, widget, checked);
        widget->image[1] = sized_picture(menu, page, widget, unchecked);
        break;
    }
    case UI_KEYWORD_MULTISTATEBOX: {
        widget = append_widget(page, WIDGET_MULTISTATE, block->name, x, y, width, height);
        if (widget == NULL) return;
        widget->colour[0] = colour_word(menu, a[2]);
        /* 0x422f2a: the count as a byte; above ten the original writes past
           its arrays, the port takes ten */
        int count = (uint8_t)ui_int_token(a[3], 0);
        widget->state_count = count;
        if (count > 10) count = 10;
        /* the words of the colour and picture lines, comments and all; the
           rest Transparent / NONE (0x422faf, 0x423046) */
        for (int i = 0; i < 10; i++) {
            char word[UI_SCRIPT_LINE_LENGTH];
            word_of(a[4], i, word, sizeof word);
            widget->colour[1 + i] = i < count ? menu_colour(menu, word) : menu_colour(menu, "Transparent");
            word_of(a[5], i, word, sizeof word);
            widget->image[i] = i < count ? sized_picture(menu, page, widget, word) : NULL;
        }
        break;
    }
    case UI_KEYWORD_EDITBOX: case UI_KEYWORD_EDITBOXFOCUS:
        /* the GAMEMESSAGE / PAGE_INGAME width rule (0x42335a) is for the network message pages */
        menu_add_edit_box(menu, page, block->name, x, y, width, height, colour_word(menu, a[2]), colour_word(menu, a[3]),
                          colour_word(menu, a[4]), block->keyword == UI_KEYWORD_EDITBOXFOCUS);
        widget = &page->widgets[page->widget_count - 1];
        grow = false;
        break;
    case UI_KEYWORD_TEXTBOX: case UI_KEYWORD_TEXTBOX_C: case UI_KEYWORD_TEXTBOX_L: case UI_KEYWORD_TEXTBOX_R:
    case UI_KEYWORD_TEXTBOX_UL: case UI_KEYWORD_TEXTBOX_L_UL: case UI_KEYWORD_TEXTBOX_R_UL: {
        MenuTextAlign align = (block->keyword == UI_KEYWORD_TEXTBOX_L || block->keyword == UI_KEYWORD_TEXTBOX_L_UL) ? TEXT_LEFT
                            : (block->keyword == UI_KEYWORD_TEXTBOX_R || block->keyword == UI_KEYWORD_TEXTBOX_R_UL) ? TEXT_RIGHT
                            : TEXT_CENTRE;
        bool underline = block->keyword == UI_KEYWORD_TEXTBOX_UL || block->keyword == UI_KEYWORD_TEXTBOX_L_UL ||
                         block->keyword == UI_KEYWORD_TEXTBOX_R_UL;
        /* the GAMEMESSAGE / PAGE_INGAME width rule (0x42379c) is for the network message pages */
        const MenuTextBoxSpec spec = {block->name, x, y, width, height, colour_word(menu, a[2]), colour_word(menu, a[3]),
                                      colour_word(menu, a[4]), colour_word(menu, a[5]), NULL, NULL, align, underline};
        widget = add_text_box(menu, page, &spec, text_word(menu, a[6]));
        grow = false;
        break;
    }
    case UI_KEYWORD_VALUEBAR: case UI_KEYWORD_VALUEBAR_NOVAL: {
        widget = append_widget(page, WIDGET_VALUEBAR, block->name, x, y, width, height);
        if (widget == NULL) return;
        widget->shows_number = block->keyword == UI_KEYWORD_VALUEBAR;
        /* background, slider, highlight, lowlight, number font, number back */
        for (int i = 0; i < 6; i++) widget->colour[i] = colour_word(menu, a[2 + i]);
        char region[UI_SCRIPT_LINE_LENGTH], bar[UI_SCRIPT_LINE_LENGTH];
        word_of(a[8], 0, region, sizeof region);
        word_of(a[9], 0, bar, sizeof bar);
        widget->image[0] = sized_picture(menu, page, widget, region);   /* the region picture sets the size */
        widget->image[1] = menu_page_image(menu, page, bar);
        menu_value_bar_construct(widget, (uint32_t)ui_int_token(a[10], 0), (uint32_t)ui_int_token(a[10], 1),
                                 (uint32_t)ui_int_token(a[10], 2), (uint32_t)ui_int_token(a[10], 3));
        break;
    }
    case UI_KEYWORD_ANIMATION: {
        char file[UI_SCRIPT_LINE_LENGTH];
        word_of(a[2], 0, file, sizeof file);
        widget = menu_add_animation(menu, page, block->name, x, y, width, height, file, ui_int_token(a[2], 1));
        grow = false;
        break;
    }
    default:
        return;
    }
    if (widget == NULL) return;
    int index = (int)(widget - page->widgets);
    if (grow) grow_bounds(page, widget);
    for (int c = 0; c < block->command_count; c++) add_command_line(menu, page, &page->widgets[index], block->commands[c]);
}

/* ---- pages ---- */

static void free_page(MenuPage *page)
{
    for (int i = 0; i < page->widget_count; i++) menu_list_free_entries(&page->widgets[i]);
    free(page->widgets);
    for (int i = 0; i < page->image_count; i++) ui_image_free(&page->images[i]);
    free(page);
}

/* FindPageIndex (0x476040): the menus.uib row of a page name, compared
   with case; an unknown name is row 0. */
static int page_index(const MenuSystem *menu, const char *name)
{
    int row = uib_find_key(&menu->data->menus, name);
    return row >= 0 ? row : 0;
}

/* The briefing pages (0x41dfcc..0x41e15d): RECAP reads IG<house><mission>MIS.UIL
   and PRECAP L<house><mission>MIS.UIL, and the page takes the file name
   as its name (no menus.uib row, menuId -1). The house letter of a side
   outside 0..2 is a byte of a stack address in the original; the port
   takes the side modulo 3. */
static bool briefing_file(MenuSystem *menu, const char *name, char *out, size_t out_size)
{
    char house = "AHO"[menu_get_int(menu, "gSideId") % 3];
    int mission = menu_get_int(menu, "gMissionNumber");
    if (strcmp(name, "RECAP") == 0) {
        snprintf(out, out_size, "IG%c%dMIS.UIL", house, mission);
        return true;
    }
    if (strcmp(name, "PRECAP") == 0) {
        snprintf(out, out_size, "L%c%dMIS.UIL", house, mission);
        return true;
    }
    return false;
}

/* The menus.uib effect of a page: entering (`leaving` false) or leaving.
   A briefing page has no row and keeps the default the constructor and
   destructor set first: fade on entering, the other fade on leaving
   (0x41e4f8, 0x41f50a). */
static int page_transition_mode(const MenuSystem *menu, const MenuPage *page, bool leaving)
{
    if (page->menu_row < 0) return leaving ? TRANSITION_FADE_ALTERNATE : TRANSITION_FADE;
    return (int)menu->data->menus.entries[page->menu_row].extra[leaving ? 1 : 0];
}

static void arm_transition(MenuSystem *menu, const MenuPage *page, bool entering)
{
    const ClipRect rect = {page->left, page->top, page->right, page->bottom};
    transition_arm(&menu->transition, page_transition_mode(menu, page, !entering), entering, &rect);
    menu_set_input_enabled(menu, false);    /* 0x41e582, 0x41f58c */
}

/* ---- page post-processing (0x41e300..0x41eed2) ---- */

/* CInterface::RemoveObject (0x420f30) of the widget found by name: the
   page's bounds keep it. */
static void remove_widget(MenuPage *page, const char *name, MenuWidgetType type)
{
    MenuWidget *widget = menu_find_widget_of_type(page, name, type);
    if (widget == NULL) return;
    int index = (int)(widget - page->widgets);
    menu_list_free_entries(widget);
    memmove(&page->widgets[index], &page->widgets[index + 1], sizeof *widget * (size_t)(page->widget_count - index - 1));
    page->widget_count--;
}

void menu_remove_widget(MenuPage *page, const char *name, MenuWidgetType type)
{
    remove_widget(page, name, type);
}

/* CInterface::AddBackground (0x41fc90): a name starting with NONE means
   none; the picture's box (0, 0) .. (w - 1, h - 1) widens the bounds. */
bool menu_set_background(MenuSystem *menu, MenuPage *page, const char *name)
{
    page->background = NULL;
    page->has_background = false;
    if (strncmp(name, "NONE", 4) == 0) return false;
    const UiImage *picture = menu_page_image(menu, page, name);
    if (picture == NULL) return false;
    page->background = picture;
    page->has_background = true;
    if (page->left > 0) page->left = 0;
    if (picture->width - 1 > page->right) page->right = picture->width - 1;
    if (page->top > 0) page->top = 0;
    if (picture->height - 1 > page->bottom) page->bottom = picture->height - 1;
    return true;
}

/* IsWindowsNTMachine (0x47a320) as the port answers it. The original asks
   GetVersionEx at every start (CUIManager 0x459a65, g_50ed74): true only
   on Windows NT 4 and earlier, false on Windows 9x, 2000 and later and
   under Wine, so false on every system the port targets. Set it to true
   to get the NT 4 main menu, "Practice" in place of "Multiplayer Game". */
#define MENU_IS_WINDOWS_NT_MACHINE false

/* The network types the original's probe finds when it is not on NT 4
   (0x459a89: WigNet's list, g_50ed78 serial / modem, g_50ed7c network,
   g_50ed80 internet). The port has no network play, so it finds none, as
   the original does on a machine without them; on NT 4 the original
   skips the probe and keeps all three 0 (0x459a6e). */
#define MENU_FOUND_SERIAL_MODEM false
#define MENU_FOUND_NETWORK false
#define MENU_FOUND_INTERNET false

/* A button the constructor builds by code in place of `old_name`
   (CInterface::AddButton 0x41fe10): the old button's rectangle, else the
   default one; the standard colours of those buttons; the pictures
   `picture` + "_up" / "_dn"; the commands written straight into its list.
   The old button is removed first and the new one takes its slot, the
   first free one. */
static void replace_button(MenuSystem *menu, MenuPage *page, const char *old_name, const char *name, const char *text,
                           const char *picture, const ClipRect *fallback, const char *const commands[], int command_count)
{
    MenuWidget *old = menu_find_widget_of_type(page, old_name, WIDGET_BUTTON);
    MenuWidget button;
    memset(&button, 0, sizeof button);
    button.type = WIDGET_BUTTON;
    button.x = old != NULL ? old->x : fallback->left;
    button.y = old != NULL ? old->y : fallback->top;
    button.width = old != NULL ? old->width : fallback->right - fallback->left;
    button.height = old != NULL ? old->height : fallback->bottom - fallback->top;
    snprintf(button.name, sizeof button.name, "%s", name);
    button.text_id = menu_find_text_id(menu, text);
    button.text_id2 = -1;
    static const char *const COLOURS[] = {"LightRed", "VDarkRed", "Red", "DarkRed", "ButtonUpColour", "ButtonDownColour"};
    for (int i = 0; i < 6; i++) button.colour[i] = menu_colour(menu, COLOURS[i]);
    char picture_name[MENU_NAME_LENGTH];
    snprintf(picture_name, sizeof picture_name, "%s_up", picture);
    button.image[0] = sized_picture(menu, page, &button, picture_name);
    snprintf(picture_name, sizeof picture_name, "%s_dn", picture);
    button.image[1] = sized_picture(menu, page, &button, picture_name);
    button.distinct_pictures = true;
    for (int i = 0; i < command_count; i++) menu_widget_add_command(&button, commands[i]);
    if (old != NULL) {
        menu_list_free_entries(old);
        *old = button;
    } else {
        MenuWidget *added = append_widget(page, WIDGET_BUTTON, name, button.x, button.y, button.width, button.height);
        if (added != NULL) *added = button;
    }
    grow_bounds(page, &button);
}

/* Changes the original makes in code after loading certain pages
   (CInterface constructor 0x41e612 ..), with the debug flag 0x794160
   clear (retail): the globe loses its prev / next buttons; the main menu
   its startNewGame shortcut, and on NT 4 its startMultiplayer button
   becomes "Practice" (0x41e676); the network types that were not found
   change MULTIPLAYERTYPE (0x41e9f0): without serial / modem providers
   serialModem becomes a "NullModem" button for the serial lobby, without
   network or internet providers those buttons are removed. */
static void post_process_page(MenuSystem *menu, MenuPage *page)
{
    if (strcmp(page->name, "GLOBE") == 0) {
        remove_widget(page, "prev", WIDGET_BUTTON);
        remove_widget(page, "next", WIDGET_BUTTON);
    }
    if (strcmp(page->name, "MAINMENU") == 0) {
        remove_widget(page, "startNewGame", WIDGET_BUTTON);
        if (MENU_IS_WINDOWS_NT_MACHINE) {
            static const ClipRect DEFAULT_BOX = {0xfa, 0xdc, 0xfa + 0x8c, 0xdc + 0x14};
            static const char *const COMMANDS[] = {"SetValueS2To gNetNetworkType 0", "SetValueECTo gGameType GameTypeSkirmish",
                                                   "JumpToMenu SKIRMISH"};
            replace_button(menu, page, "startMultiplayer", "practice", "Practice", "but4", &DEFAULT_BOX, COMMANDS, 3);
        }
    }
    if (strcmp(page->name, "MULTIPLAYERTYPE") == 0) {
        if (!MENU_FOUND_SERIAL_MODEM) {
            static const ClipRect DEFAULT_BOX = {0xfa, 0xc8, 0xfa + 0x8c, 0xc8 + 0x14};
            static const char *const COMMANDS[] = {"CreateWigNet", "SetValueS2To gNetNetworkType 3",
                                                   "SetValueECTo gGameType GameTypeSerial", "JumpToMenu SERIALLOBBY"};
            replace_button(menu, page, "serialModem", "null", "NullModem", "but1", &DEFAULT_BOX, COMMANDS, 4);
        }
        if (!MENU_FOUND_NETWORK) remove_widget(page, "network", WIDGET_BUTTON);
        if (!MENU_FOUND_INTERNET) remove_widget(page, "internet", WIDGET_BUTTON);
    }
}

/* The menus' colour table: the named colours at their rows (menu_palette.h). */
static void build_menu_palette(MenuSystem *menu)
{
    menu_palette_build(&menu->palette, &menu->data->colours);
    palette_matcher_free(&menu->matcher);
    palette_matcher_init(&menu->matcher, &menu->palette);
}

/* The pages whose updates leave the queued navigation alone (the
   CInterface constructor clears +0x28 for them, 0x41dca8..0x41de69). */
static bool page_runs_navigation(const char *name)
{
    static const char *const WAITING_PAGES[] = {"ABORTING", "WIN", "LOSE", "LOADING", "DOWNLOADING_RESULTS",
                                                "ENTERING_ONLINE", "FOUND_PLAYERS", "NOT_ALL_FOUND", "FAILED_MP_CONNECT"};
    for (size_t i = 0; i < sizeof WAITING_PAGES / sizeof WAITING_PAGES[0]; i++) {
        if (strcmp(name, WAITING_PAGES[i]) == 0) return false;
    }
    return true;
}

/* What OpenPage and ClosePage do for the page that becomes current
   besides its music (0x45b88b, 0x45b2e2): the main menu restarts the eye
   and logo timers. The music itself follows the top page in the
   application (main.c follow_page_music). */
static void page_became_current(MenuSystem *menu, const char *name)
{
    if (strcmp(name, "MAINMENU") != 0) return;
    menu->eyes_ms = menu->now_ms;
    menu->logo_ms = menu->now_ms;
}

bool menu_open(MenuSystem *menu, const char *name)
{
    if (menu->page_count == MENU_PAGE_SLOTS) return false;
    /* 0x41dc02: LOADMISSION is the house selection while gUseCampaignSelection is set */
    if (strcmp(name, "LOADMISSION") == 0 && menu_get_int(menu, "gUseCampaignSelection") != 0) name = "HOUSESELECTION";
    char file[256];
    int menu_row = -1;
    if (briefing_file(menu, name, file, sizeof file)) {
        name = file;       /* the page is named after its file */
    } else if (menu->data->menus.count > 0) {
        menu_row = page_index(menu, name);
        snprintf(file, sizeof file, "%s", menu->data->menus.entries[menu_row].value);
    } else {
        return false;
    }
    UiScript script;
    if (!ui_script_load(menu->data_directory, file, &script)) {
        fprintf(stderr, "menu: cannot load %s for %s\n", file, name);
        return false;
    }
    MenuPage *page = calloc(1, sizeof *page);
    if (page == NULL) {
        ui_script_free(&script);
        return false;
    }
    text_copy(page->name, sizeof page->name, name);
    page->menu_row = menu_row;
    /* 0x41db4b: SetRect(&bounds, 640, 400, 0, 0), an empty box the widgets grow */
    page->left = SCREEN_WIDTH;
    page->top = SCREEN_HEIGHT;
    page->right = 0;
    page->bottom = 0;
    page->opened_ms = menu->now_ms;
    page->runs_navigation = page_runs_navigation(name);
    page->over_game = menu->over_game;
    menu->pages[menu->page_count++] = page;    /* commands at load may need the page on the stack */
    for (int i = 0; i < script.count; i++) {
        const UiBlock *block = &script.blocks[i];
        if (block->keyword == UI_KEYWORD_BACKGROUND) menu_set_background(menu, page, block->name);   /* LoadBackground 0x4216c0 */
        else load_record(menu, page, block);
    }
    ui_script_free(&script);
    post_process_page(menu, page);
    if (strcmp(name, "GLOBE") == 0) globe_open(menu, page);
    arm_transition(menu, page, true);
    menu_command_refresh(menu, page);
    page_became_current(menu, name);
    if (strncmp(name, "SCORE", 5) == 0) score_open(menu, page);
    if (strcmp(name, "CREDITS") == 0) credits_open(menu);       /* the constructor's +0x34 page (0x41e257) */
    return true;
}

/* The CInterface destructor's part (0x41f170): an emptied player name
   takes the NONAME text again, the code-built parts go, the leaving
   transition is armed. */
static void destroy_page(MenuSystem *menu, MenuPage *page)
{
    const char *player = menu_get_string(menu, "gNetPlayerName");
    if (player == NULL || player[0] == 0) {
        menu_set_string(menu, "gNetPlayerName", menu_text(menu, menu_text_id(menu, "NONAME")));
    }
    if (strcmp(page->name, "GLOBE") == 0) globe_close(menu);
    if (strncmp(page->name, "SCORE", 5) == 0) score_close(menu);
    if (strcmp(page->name, "CREDITS") == 0) credits_close(menu);
    arm_transition(menu, page, false);
    free_page(page);
}

/* What ClosePage does to the page that becomes current (0x45b2e2..
   0x45b407): the main menu's timers, its widgets enabled again, and a
   full refresh on its next update. */
static void page_uncovered(MenuSystem *menu, MenuPage *page)
{
    page_became_current(menu, page->name);
    for (int i = 0; i < page->widget_count; i++) page->widgets[i].disabled = false;   /* EnableAll 0x425230 */
    page->needs_refresh = true;                                                       /* +0x3c */
}

void menu_close_top(MenuSystem *menu)
{
    if (menu->page_count == 0) return;
    MenuPage *page = menu->pages[--menu->page_count];
    menu->pages[menu->page_count] = NULL;
    destroy_page(menu, page);
    MenuPage *top = menu_top(menu);
    if (top != NULL) page_uncovered(menu, top);
}

/* CloseAllPages (0x45b260) closes the slots from the bottom up while the
   current index steps down one per close, so the last leaving transition
   is the top page's and, with three or more pages, the page below the
   top is current once. */
void menu_close_all(MenuSystem *menu)
{
    int count = menu->page_count;
    for (int slot = 0; slot < count; slot++) {
        MenuPage *page = menu->pages[slot];
        menu->pages[slot] = NULL;
        destroy_page(menu, page);
        int current = count - 2 - slot;
        if (current > slot) page_uncovered(menu, menu->pages[current]);
    }
    menu->page_count = 0;
}

MenuPage *menu_top(MenuSystem *menu)
{
    return menu->page_count > 0 ? menu->pages[menu->page_count - 1] : NULL;
}

MenuPage *menu_find_page(MenuSystem *menu, const char *name)
{
    for (int i = menu->page_count - 1; i >= 0; i--) {
        if (strcmp(menu->pages[i]->name, name) == 0) return menu->pages[i];
    }
    return NULL;
}

bool menu_is_open(const MenuSystem *menu, const char *name)
{
    for (int i = 0; i < menu->page_count; i++) {
        if (strcmp(menu->pages[i]->name, name) == 0) return true;
    }
    return false;
}

bool menu_init(MenuSystem *menu, const GameData *data, const char *data_directory, const HudAssets *hud)
{
    memset(menu, 0, sizeof *menu);
    menu->data = data;
    menu->hud = hud;
    snprintf(menu->data_directory, sizeof menu->data_directory, "%s", data_directory);
    palette_matcher_init(&menu->matcher, &data->palette);
    palette_matcher_init(&menu->game_matcher, &data->palette);
    build_menu_palette(menu);
    snprintf(menu->save_directory, sizeof menu->save_directory, "GameSave");
    menu_set_int(menu, "gGameType", GAME_TYPE_CAMPAIGN);
    menu_set_int(menu, "gGameState", GAME_STATE_BRIEFING);
    menu_set_int(menu, "gMissionNumber", 1);
    menu_set_int(menu, "gDifficultyLevel", 1);
    menu_set_int(menu, "gUseCampaignSelection", 1);
    menu_set_int(menu, "gBitsPerPixel", 16);
    /* the options of dune2000.cfg start at the original's defaults; the
       application reads the file over them (config.h) */
    GameConfig defaults;
    config_defaults(&defaults);
    config_to_menu(&defaults, menu);
    menu_command_reset_net_map(menu);   /* 0x459935 */
    menu->cd_check_passed = true;
    menu->input_enabled = true;      /* 0x4e1c60 ships as 1 */
    return true;
}

void menu_free(MenuSystem *menu)
{
    menu_close_all(menu);
    credits_close(menu);
    transition_free(&menu->transition);
    free(menu->screen_before);
    menu->screen_before = NULL;
    score_close(menu);
    globe_close(menu);
    palette_matcher_free(&menu->matcher);
    palette_matcher_free(&menu->game_matcher);
}

/* ---- requests and navigation ---- */

void menu_request(MenuSystem *menu, MenuRequestType type, const char *text, int value)
{
    if (menu->request_count == MENU_REQUESTS) return;
    MenuRequest *request = &menu->requests[menu->request_count++];
    request->type = type;
    request->value = value;
    snprintf(request->text, sizeof request->text, "%s", text != NULL ? text : "");
}

int menu_take_requests(MenuSystem *menu, MenuRequest *out, int capacity)
{
    int count = menu->request_count < capacity ? menu->request_count : capacity;
    memcpy(out, menu->requests, sizeof *out * (size_t)count);
    menu->request_count = 0;
    return count;
}

void menu_navigate(MenuSystem *menu, MenuNavigation kind, const char *target, const char *target2, int count)
{
    menu->pending = kind;
    snprintf(menu->pending_target, sizeof menu->pending_target, "%s", target != NULL ? target : "");
    if (target2 != NULL) snprintf(menu->pending_target2, sizeof menu->pending_target2, "%s", target2);
    menu->pending_count = count;
}

void menu_navigate_if_idle(MenuSystem *menu, MenuNavigation kind, const char *target, const char *target2, int count)
{
    if (menu->pending != NAV_NONE) return;
    menu_navigate(menu, kind, target, target2, count);
}

/* JumpToMenu's substitutions (0x45be1f..0x45bea7): LOAD without a saved
   game becomes NO_SAVED_GAMES (CONFIRM_ABORT_MP of a modem or serial
   game, ABORT_CONNECTION, is network). */
static const char *jump_target(MenuSystem *menu, const char *target)
{
    if (strcmp(target, "LOAD") == 0) {
        if (!menu_has_save_in_slot0(menu)) return "NO_SAVED_GAMES";
    }
    return target;
}

/* BackMenuAndJumpTo's LOBBY_SCREEN (0x45bb9d): a skirmish goes back to
   SKIRMISH, an internet game to MULTIPLAYERTYPE; the network lobbies need
   a session and a campaign opens nothing. */
static const char *lobby_target(MenuSystem *menu, const char *target)
{
    if (strcmp(target, "LOBBY_SCREEN") != 0) return target;
    int type = menu_get_int(menu, "gGameType");
    if (type == GAME_TYPE_SKIRMISH) return "SKIRMISH";
    if (type == GAME_TYPE_INTERNET) return "MULTIPLAYERTYPE";
    return NULL;
}

/* BackTo / BackToAndJumpTo (0x45c22c, 0x45c2d1): close pages down to the
   named one; nothing is closed when no open page has that name. */
static void pop_until(MenuSystem *menu, const char *name)
{
    if (menu_find_page(menu, name) == NULL) return;
    while (menu->page_count > 0 && strcmp(menu_top(menu)->name, name) != 0) menu_close_top(menu);
}

/* The pages QuitAndJumpToMenu stacks under (and instead of) its target
   (0x45bf22..0x45c1f0). Every page is closed first (0x45b260). Then:
   - ABORT_MP_GAME: MAINMENU, and in a skirmish MULTIPLAYERTYPE and SCORE;
   - SCORE: MAINMENU; a campaign adds GLOBE (or LOADMISSION without the
     campaign selection) for missions up to 9, CREDITS after the last, and
     shows SCORE_SINGLE on top; any other game type shows SCORE;
   - LOADMISSION: MAINMENU; a campaign adds GLOBE / LOADMISSION up to
     mission 9 (nothing after it), a skirmish adds SCORE. The original
     copies SCORE_SINGLE into the target here as well but jumps past the
     open (0x45c19b), so no score page follows a lost campaign mission;
   - HOUSESELECTION: MAINMENU, then the target;
   - anything else: the target alone. */
static void quit_and_jump(MenuSystem *menu, const char *target)
{
    bool was_over_game = menu->over_game;
    menu_close_all(menu);
    menu->over_game = false;
    if (was_over_game) menu_request(menu, MENU_REQUEST_ABORT, NULL, 0);
    int game_type = menu_get_int(menu, "gGameType");
    bool campaign = game_type == GAME_TYPE_CAMPAIGN;
    bool campaign_continues = menu_get_int(menu, "gMissionNumber") <= 9;
    const char *campaign_page = menu_get_int(menu, "gUseCampaignSelection") ? "GLOBE" : "LOADMISSION";
    if (strcmp(target, "ABORT_MP_GAME") == 0) {
        menu_open(menu, "MAINMENU");
        if (game_type == GAME_TYPE_SKIRMISH) {
            menu_open(menu, "MULTIPLAYERTYPE");
            menu_open(menu, "SCORE");
        }
    } else if (strcmp(target, "SCORE") == 0) {
        menu_open(menu, "MAINMENU");
        if (campaign) {
            menu_open(menu, campaign_continues ? campaign_page : "CREDITS");
            menu_open(menu, "SCORE_SINGLE");
        } else {
            menu_open(menu, "SCORE");
        }
    } else if (strcmp(target, "LOADMISSION") == 0) {
        menu_open(menu, "MAINMENU");
        if (campaign && campaign_continues) {
            menu_open(menu, campaign_page);
            if (strcmp(campaign_page, "GLOBE") == 0) menu->mission_failed = false;    /* 0x45c157 */
        } else if (game_type == GAME_TYPE_SKIRMISH) {
            menu_open(menu, "SCORE");
        }
    } else {
        if (strcmp(target, "HOUSESELECTION") == 0) menu_open(menu, "MAINMENU");
        menu_open(menu, target);
    }
}

/* 0x45ba20: the deferred navigation of the update loop. */
static void process_navigation(MenuSystem *menu)
{
    MenuNavigation kind = menu->pending;
    if (kind == NAV_NONE) return;
    menu->pending = NAV_NONE;
    char target[MENU_NAME_LENGTH], target2[MENU_NAME_LENGTH];
    snprintf(target, sizeof target, "%s", menu->pending_target);
    snprintf(target2, sizeof target2, "%s", menu->pending_target2);
    const char *opened = target;
    switch (kind) {
    case NAV_QUIT:
        /* QuitMenu (0x45ba5f) closes every page (0x45b260) */
        menu_close_all(menu);
        break;
    case NAV_REMOVE:
        /* RemoveMenu (0x45b470): only in the menus; the last page closed
           ends the program (gGameState 5) */
        if (menu_get_int(menu, "gGameState") != GAME_STATE_BRIEFING) break;
        menu_close_top(menu);
        if (menu->page_count == 0) menu_set_int(menu, "gGameState", GAME_STATE_QUIT);
        break;
    case NAV_BACK:
        menu_close_top(menu);
        break;
    case NAV_GO_BACK:
        for (int i = 0; i < menu->pending_count; i++) menu_close_top(menu);
        break;
    case NAV_BACK_AND_JUMP:
        menu_close_top(menu);
        opened = lobby_target(menu, target);
        if (opened != NULL) menu_open(menu, opened);
        opened = target;
        break;
    case NAV_GO_BACK_AND_JUMP:
        for (int i = 0; i < menu->pending_count; i++) menu_close_top(menu);
        menu_open(menu, target2);
        opened = target2;
        break;
    case NAV_JUMP:
        /* 0x45bdfc: an empty name does nothing; a second ERROR_MESSAGE is refused */
        if (target[0] == 0) return;
        opened = jump_target(menu, target);
        if (strcmp(opened, "ERROR_MESSAGE") == 0 && menu_find_page(menu, "ERROR_MESSAGE") != NULL) return;
        menu_open(menu, opened);
        break;
    case NAV_QUIT_AND_JUMP:
        quit_and_jump(menu, target);
        break;
    case NAV_BACK_TO:
        pop_until(menu, target);
        break;
    case NAV_BACK_TO_AND_JUMP:
        pop_until(menu, target);
        menu_open(menu, target2);
        opened = target2;
        break;
    default:
        break;
    }
    /* 0x45bb3e, 0x45bde2, 0x45c1f5, 0x45c355: a jump to a film page (MVE_*)
       switches the menus' input off until the film ends (0x475cc4) */
    bool jumped = kind == NAV_BACK_AND_JUMP || kind == NAV_GO_BACK_AND_JUMP || kind == NAV_JUMP ||
                  kind == NAV_QUIT_AND_JUMP || kind == NAV_BACK_TO_AND_JUMP;
    if (jumped && strncmp(opened, "MVE_", 4) == 0) menu_set_input_enabled(menu, false);
    if (menu->page_count == 0) {
        /* the last page closed (0x45b470): quit the program, or resume the game underneath */
        if (menu->over_game) {
            menu->over_game = false;
            menu_request(menu, MENU_REQUEST_RESUME, NULL, 0);
        } else if (menu_get_int(menu, "gGameState") == GAME_STATE_MAIN_LOOP) {
            /* a briefing page closed with the state set: the application starts the mission */
        } else {
            /* RemoveMenu set gGameState 5 (0x45b63d); any other command that
               empties the stack in the menus leaves the original's menu loop
               drawing no page for ever, which the port ends instead
               (docs/KNOWN-DIFFERENCES.md) */
            menu_request(menu, MENU_REQUEST_QUIT, NULL, 0);
        }
    }
}

/* ---- execution ---- */

static bool has_command(const MenuWidget *widget, int id)
{
    for (int i = 0; i < widget->command_count; i++) if (widget->commands[i].id == id) return true;
    return false;
}

void menu_execute(MenuSystem *menu, MenuPage *page, MenuWidget *widget, bool at_end)
{
    menu_run_commands(menu, page, widget, at_end);
}

/* ---- events (the CInterface mouse handlers 0x41f5b0 .. 0x41fc20) ----

   The original keeps one slot array per widget class and every handler
   walks the arrays in the class order below, slot by slot; a press or a
   release reaches every widget under the pointer, not only the first
   one. The port keeps one array in creation order, which within a class
   is the slot order. */

int menu_screen_depth(MenuSystem *menu)
{
    if (menu->over_game && menu_get_int(menu, "gGameBitsPerPixel") != 16) return 8;
    return 16;
}

bool menu_hit_test(MenuSystem *menu, int x, int y, int width, int height, const UiImage *picture, int point_x, int point_y)
{
    if (point_x < x || point_x >= x + width || point_y < y || point_y >= y + height) return false;
    /* 0x46d460: in 8-bit colour a pixel of value 0 in the picture is a hole */
    if (picture == NULL || picture->indices == NULL || menu_screen_depth(menu) != 8) return true;
    int column = point_x - x, row = point_y - y;
    if (column >= picture->width || row >= picture->height) return true;
    return picture->indices[row * picture->width + column] != 0;
}

/* The picture CUIObject::HitTest reads for a class (0x46d430): the up
   picture of buttons and toggle buttons, the checked picture of a check
   box, the region picture of a value bar; none for the other classes. */
static const UiImage *hit_picture(const MenuWidget *widget)
{
    switch (widget->type) {
    case WIDGET_BUTTON: case WIDGET_TOGGLE: case WIDGET_CHECKBOX: case WIDGET_VALUEBAR: return widget->image[0];
    default: return NULL;
    }
}

static bool widget_hit(MenuSystem *menu, const MenuWidget *widget, int x, int y)
{
    return menu_hit_test(menu, widget->x, widget->y, widget->width, widget->height, hit_picture(widget), x, y);
}

/* The left and right button handlers run while no transition runs and
   the input check passes, or in the game (0x41f74e); the check uses up
   one refused check whatever the game state. */
static bool button_input_allowed(MenuSystem *menu)
{
    bool allowed = menu_input_allowed(menu);
    return allowed || menu_get_int(menu, "gGameState") == GAME_STATE_MAIN_LOOP;
}

/* The edit box under a press takes the focus with its cursor at the end;
   every other edit box loses it (0x41fb03..0x41fb99). */
static void focus_edit(MenuPage *page, int target)
{
    MenuWidget *edit = &page->widgets[target];
    if (!edit->focused) {
        edit->focused = true;
        edit->cursor = (int)strlen(edit->text);
    }
    for (int i = 0; i < page->widget_count; i++) {
        if (i != target && page->widgets[i].type == WIDGET_EDITBOX) page->widgets[i].focused = false;
    }
}

/* CButton::SetPressed(0) (0x46da20) and its toggle twin (0x46e0f0): an
   armed button is disarmed and drawn up. */
static void release_button(MenuWidget *button)
{
    button->armed = false;
    button->pressed = false;
}

/* CButton::TrackMouse (0x46da60) and its toggle twin (0x46e130): an armed
   button is drawn down while the pointer is inside its box (no pixel test). */
static void track_button(MenuWidget *button, int x, int y)
{
    button->pressed = x >= button->x && x < button->x + button->width && y >= button->y && y < button->y + button->height;
}

static void key_escape(MenuSystem *menu, MenuPage *page);

/* CInterface::OnLButtonDown (0x41f970). The commands a widget runs may
   add widgets, so the loops index the array and read it again. */
static void left_button_down(MenuSystem *menu, MenuPage *page, int x, int y)
{
    static const MenuWidgetType BUTTON_CLASSES[] = {WIDGET_BUTTON, WIDGET_TOGGLE};
    for (size_t c = 0; c < 2; c++) {
        for (int i = 0; i < page->widget_count; i++) {
            MenuWidget *button = &page->widgets[i];
            /* 0x41f9f4: disabled buttons are pressed too; DisableThis only stops their release */
            if (button->type != BUTTON_CLASSES[c] || !widget_hit(menu, button, x, y) || button->armed) continue;
            button->pressed = button->armed = true;
        }
    }
    for (int i = 0; i < page->widget_count; i++) {
        if (page->widgets[i].type == WIDGET_LISTBOX && widget_hit(menu, &page->widgets[i], x, y)) {
            menu_list_mouse_down(menu, page, &page->widgets[i], x, y, false);
        }
    }
    /* CCheckBox::OnClick (0x4734c0) for check boxes, then multi-state boxes */
    static const MenuWidgetType CLICK_CLASSES[] = {WIDGET_CHECKBOX, WIDGET_MULTISTATE};
    for (size_t c = 0; c < 2; c++) {
        for (int i = 0; i < page->widget_count; i++) {
            if (page->widgets[i].type == CLICK_CLASSES[c] && widget_hit(menu, &page->widgets[i], x, y)) {
                menu_execute(menu, page, &page->widgets[i], false);
            }
        }
    }
    for (int i = 0; i < page->widget_count; i++) {
        if (page->widgets[i].type == WIDGET_EDITBOX && widget_hit(menu, &page->widgets[i], x, y)) focus_edit(page, i);
    }
    for (int i = 0; i < page->widget_count; i++) {
        if (page->widgets[i].type == WIDGET_VALUEBAR && widget_hit(menu, &page->widgets[i], x, y)) {
            menu_value_bar_mouse_down(menu, &page->widgets[i], x, y);
        }
    }
    /* 0x41fbe0: the globe's region test; the credits page takes a press as Escape */
    if (menu->globe != NULL && strcmp(page->name, "GLOBE") == 0) {
        globe_mouse_down(menu, menu->mouse_x, menu->mouse_y);
        return;
    }
    if (strcmp(page->name, "CREDITS") == 0) key_escape(menu, page);
}

/* CInterface::OnLButtonUp (0x41f730): every armed button under the
   pointer that is not disabled clicks, plays BUTTON and runs its
   commands, every armed button is released; then the list boxes and the
   value bars. */
static void left_button_up(MenuSystem *menu, MenuPage *page, int x, int y)
{
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *button = &page->widgets[i];
        if (button->type != WIDGET_BUTTON || !button->armed) continue;
        if (widget_hit(menu, button, x, y) && !button->disabled) {
            menu_request(menu, MENU_REQUEST_SAMPLE, "BUTTON", 0);
            menu_execute(menu, page, button, false);
        }
        release_button(&page->widgets[i]);
    }
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *toggle = &page->widgets[i];
        if (toggle->type != WIDGET_TOGGLE || !toggle->armed) continue;
        if (widget_hit(menu, toggle, x, y)) {          /* 0x41f81f: no disabled test */
            menu_request(menu, MENU_REQUEST_SAMPLE, "BUTTON", 0);
            menu_execute(menu, page, toggle, false);
        }
        release_button(&page->widgets[i]);
    }
    for (int i = 0; i < page->widget_count; i++) {
        if (page->widgets[i].type != WIDGET_LISTBOX) continue;
        page->widgets[i].dragging = false;
        menu_list_mouse_up(menu, &page->widgets[i], x, y);
    }
    for (int i = 0; i < page->widget_count; i++) {
        if (page->widgets[i].type == WIDGET_VALUEBAR) menu_value_bar_mouse_up(menu, page, &page->widgets[i]);
    }
}

/* CInterface::OnRButtonUp (0x41fc20): a list box under the pointer
   selects nothing (SetCurrentRow(0, 0)). */
static void right_button_up(MenuSystem *menu, MenuPage *page, int x, int y)
{
    for (int i = 0; i < page->widget_count; i++) {
        if (page->widgets[i].type == WIDGET_LISTBOX && widget_hit(menu, &page->widgets[i], x, y)) {
            menu_list_set_current_row(menu, page, &page->widgets[i], 0, false);
        }
    }
}

/* CInterface::OnLButtonDblClk (0x41f5b0) and OnRButtonDblClk (0x41f600):
   the list boxes under the pointer get the press again, as a double click
   for the left button. The second press of a double click is no
   button-down message: buttons are not pressed by it. */
static void double_click(MenuSystem *menu, MenuPage *page, int x, int y, bool left)
{
    for (int i = 0; i < page->widget_count; i++) {
        if (page->widgets[i].type == WIDGET_LISTBOX && widget_hit(menu, &page->widgets[i], x, y)) {
            menu_list_mouse_down(menu, page, &page->widgets[i], x, y, left);
        }
    }
}

/* CInterface::OnMouseMove (0x41f650): armed buttons follow the pointer,
   list boxes drag their thumb and track their arrows, value bars drag. */
static void mouse_move(MenuSystem *menu, MenuPage *page, int x, int y)
{
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *widget = &page->widgets[i];
        if ((widget->type == WIDGET_BUTTON || widget->type == WIDGET_TOGGLE) && widget->armed) track_button(widget, x, y);
    }
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *list = &page->widgets[i];
        if (list->type != WIDGET_LISTBOX) continue;
        if (list->dragging) menu_list_drag_thumb(menu, list, y);
        menu_list_track_arrows(list, x, y);
    }
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *bar = &page->widgets[i];
        if (bar->type == WIDGET_VALUEBAR && bar->dragging) menu_value_bar_drag(bar, x);
    }
}

static bool outside_page(const MenuPage *page, int x, int y)
{
    return x < page->left || x >= page->right || y < page->top || y >= page->bottom;
}

/* The in-game pages close when a click starts and ends outside their
   rectangle (0x45a4f0 marks the press, 0x45a370 queues QuitMenu, which
   closes every page and so resumes the game). */
static bool closes_on_outside_click(const MenuPage *page)
{
    return strcmp(page->name, "INGAME") == 0 || strcmp(page->name, "INGAME_MP") == 0 ||
           strcmp(page->name, "INGAME_SKIRMISH") == 0 || strcmp(page->name, "ABORT_VM") == 0;
}

/* Escape and Tab on the special pages (0x424c9c, 0x424faf): the globe
   ignores them until its reveal ends, the first one on the score page
   finishes the count, the credits page closes. Returns whether the key
   stops there. */
static bool special_page_key(MenuSystem *menu, MenuPage *page)
{
    if (strcmp(page->name, "GLOBE") == 0 && menu->globe != NULL && globe_revealing(menu)) return true;
    if (strncmp(page->name, "SCORE", 5) == 0 && score_finish_count(menu)) return true;
    /* 0x424cd6: RemoveMenu, queued only when nothing is queued */
    if (strcmp(page->name, "CREDITS") == 0) menu_navigate_if_idle(menu, NAV_REMOVE, NULL, NULL, 0);
    return false;
}

/* Escape (0x424c50): the first button holding a BackMenu command runs,
   then it is released (CButton::SetPressed(0) 0x46da20). */
static void key_escape(MenuSystem *menu, MenuPage *page)
{
    if (special_page_key(menu, page)) return;
    for (int i = 0; i < page->widget_count; i++) {
        if (page->widgets[i].type == WIDGET_BUTTON && has_command(&page->widgets[i], CMD_BACK_MENU)) {
            menu_execute(menu, page, &page->widgets[i], false);
            release_button(&page->widgets[i]);
            return;
        }
    }
}

/* Enter (0x424d76): every focused edit box runs its commands, then every
   button marked EnterActions. */
static void key_return(MenuSystem *menu, MenuPage *page)
{
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *edit = &page->widgets[i];
        if (edit->type == WIDGET_EDITBOX && edit->focused) menu_execute(menu, page, edit, false);
    }
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *widget = &page->widgets[i];
        if (widget->type == WIDGET_BUTTON && widget->enter_actions) menu_execute(menu, page, widget, false);
    }
}

/* The character classes of 0x424e0b: NoSpaces 1, NoNumbers 2, NoLetters 4,
   NoOtherChars 8 (the rest of 0x21..0x7f). */
static bool edit_accepts(const MenuWidget *edit, char c)
{
    if (c == ' ') return (edit->edit_flags & 1) == 0;
    if (c >= '0' && c <= '9') return (edit->edit_flags & 2) == 0;
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return (edit->edit_flags & 4) == 0;
    return (edit->edit_flags & 8) == 0;
}

/* Delete the character at the cursor, drop leading spaces and keep the
   cursor inside the text (0x473700). */
static void edit_delete_at_cursor(MenuWidget *edit)
{
    size_t length = strlen(edit->text);
    if ((size_t)edit->cursor < length) memmove(edit->text + edit->cursor, edit->text + edit->cursor + 1, length - (size_t)edit->cursor);
    while (edit->text[0] == ' ') memmove(edit->text, edit->text + 1, strlen(edit->text));
    int remaining = (int)strlen(edit->text);
    if (edit->cursor > remaining) edit->cursor = remaining;
}

/* Backspace (0x4737b0): the cursor steps back and the character there goes. */
static void edit_backspace(MenuWidget *edit)
{
    if (edit->cursor <= 0) return;
    edit->cursor--;
    edit_delete_at_cursor(edit);
}

/* Insert a typed character at the cursor (0x473890): no space at the
   start, no more than MaxCharacters, and a character that would make the
   text wider than the box less 10 pixels is taken out again. */
static void edit_insert(const MenuSystem *menu, MenuWidget *edit, char c)
{
    size_t length = strlen(edit->text);
    if (edit->cursor == 0 && c == ' ') return;
    if (edit->max_characters > 0 && (int)length >= edit->max_characters) return;
    if (length + 1 >= sizeof edit->text) return;
    memmove(edit->text + edit->cursor + 1, edit->text + edit->cursor, length - (size_t)edit->cursor + 1);
    edit->text[edit->cursor] = c;
    edit->cursor++;
    if (font_string_width(menu->hud->font, menu->hud->font_map, edit->text) > edit->width - 10) edit_backspace(edit);
}

/* Tab (0x424faf): the focus moves from the first focused edit box to the
   next one after it, or else to the first unfocused one; the box that gets
   it has its cursor at the end. */
static void edit_cycle_focus(MenuPage *page)
{
    int current = -1;
    for (int i = 0; i < page->widget_count && current < 0; i++) {
        MenuWidget *edit = &page->widgets[i];
        if (edit->type == WIDGET_EDITBOX && edit->focused) {
            edit->focused = false;
            current = i;
        }
    }
    MenuWidget *next = NULL;
    for (int i = current + 1; i < page->widget_count && next == NULL; i++) {
        if (page->widgets[i].type == WIDGET_EDITBOX && !page->widgets[i].focused) next = &page->widgets[i];
    }
    for (int i = 0; i < page->widget_count && next == NULL; i++) {
        if (page->widgets[i].type == WIDGET_EDITBOX && !page->widgets[i].focused) next = &page->widgets[i];
    }
    if (next == NULL) return;
    next->focused = true;
    next->cursor = (int)strlen(next->text);
}

/* A key-down message this frame: the press, or the keyboard's
   auto-repeat, which sends WM_KEYDOWN and WM_CHAR again while a key is
   held. */
static bool key_message(const InputState *input, GameKey key)
{
    return input->pressed[key] || input->repeated[key];
}

/* The keys of the focused edit boxes (0x424ed0 Left, Right, Backspace,
   Delete; 0x424dd0 the characters) and Tab. Each change runs the box's
   value-change pass (0x46bfa0). */
static void key_text(MenuSystem *menu, MenuPage *page, const InputState *input)
{
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *edit = &page->widgets[i];
        if (edit->type != WIDGET_EDITBOX || !edit->focused) continue;
        int length = (int)strlen(edit->text);
        if (edit->cursor > length) edit->cursor = length;
        if (key_message(input, KEY_LEFT) && edit->cursor > 0) edit->cursor--;
        if (key_message(input, KEY_RIGHT) && edit->cursor < length) edit->cursor++;
        if (key_message(input, KEY_BACKSPACE)) {
            edit_backspace(edit);
            menu_command_value_changed(menu, page, edit);
        }
        if (key_message(input, KEY_DELETE)) {
            edit_delete_at_cursor(edit);
            menu_command_value_changed(menu, page, edit);
        }
        for (const char *c = input->text; *c; c++) {
            if ((unsigned char)*c < 0x20 || (unsigned char)*c > 0x7f || !edit_accepts(edit, *c)) continue;
            edit_insert(menu, edit, *c);
            menu_command_value_changed(menu, page, edit);
        }
    }
    if (key_message(input, KEY_TAB) && !special_page_key(menu, page)) edit_cycle_focus(page);
}

void menu_animation_set_mode(MenuWidget *anim, int mode)
{
    if (anim->mode == (MenuAnimationMode)mode) return;
    anim->mode = (MenuAnimationMode)mode;
    anim->hidden = false;      /* StartMode clears +0x798 in every mode (0x475604) */
    switch (mode) {        /* StartMode 0x4755c0 */
    case ANIM_LOOP_FORWARD_CYCLE: case ANIM_LOOP_TOGGLE_CYCLE: case ANIM_LOOP_FORWARD_ONCE: case ANIM_LOOP_TOGGLE_ONCE:
        anim->frame = 0;
        anim->direction = 1;
        break;
    case ANIM_LOOP_BACKWARD_CYCLE: case ANIM_LOOP_BACKWARD_ONCE:
        anim->frame = anim->frame_count - 1;
        anim->direction = -1;
        break;
    default:
        break;             /* the step modes keep the frame */
    }
}

/* CAnimation::DoAnimation (0x475630): one step of the mode when a frame
   time (1000 / fps ms) has passed. The Step* modes move one frame and
   stop; LoopToggleOnce does nothing. */
static void advance_animation(MenuSystem *menu, MenuWidget *anim)
{
    /* 0x475630: |now - last| >= 1000 / fps, then the timer restarts in
       every mode, the stopped ones included */
    unsigned interval = 1000u / (unsigned)anim->fps;
    int elapsed = (int)(menu->now_ms - anim->frame_time_ms);
    if ((unsigned)abs(elapsed) < interval) return;
    anim->frame_time_ms = menu->now_ms;
    if (anim->frame_count <= 0) return;      /* no strip: the original reads frames that do not exist */
    int count = anim->frame_count;
    int next;
    switch (anim->mode) {
    case ANIM_LOOP_FORWARD_CYCLE:
        anim->frame = anim->frame + 1 >= count ? 0 : anim->frame + 1;
        break;
    case ANIM_LOOP_BACKWARD_CYCLE:
        anim->frame = anim->frame - 1 < 0 ? count - 1 : anim->frame - 1;
        break;
    case ANIM_LOOP_TOGGLE_CYCLE:
        /* 0x4756d9: an end frame is shown twice, the turn happens on it */
        if (anim->direction > 0) {
            anim->frame++;
            if (anim->frame >= count) {
                anim->frame = count - 1;
                anim->direction = -1;
            }
        } else {
            anim->frame--;
            if (anim->frame < 0) {
                anim->frame = 0;
                anim->direction = 1;
            }
        }
        break;
    case ANIM_LOOP_FORWARD_ONCE:
        /* 0x47575b: one pass, then stopped and hidden (hideAtEnd) or on the first frame */
        if (anim->frame + 1 < count) {
            anim->frame++;
        } else {
            menu_animation_set_mode(anim, ANIM_STOPPED);
            if (anim->hide_at_end) anim->hidden = true;
            else anim->frame = 0;
        }
        break;
    case ANIM_LOOP_BACKWARD_ONCE:
        /* 0x4757bf: one pass back, then stopped and hidden or on the last frame */
        if (anim->frame - 1 >= 0) {
            anim->frame--;
        } else {
            menu_animation_set_mode(anim, ANIM_STOPPED);
            if (anim->hide_at_end) anim->hidden = true;
            else anim->frame = count - 1;
        }
        break;
    case ANIM_STEP_FORWARD_CYCLE:
        anim->frame = anim->frame + 1 < count ? anim->frame + 1 : 0;
        menu_animation_set_mode(anim, ANIM_STOPPED);
        break;
    case ANIM_STEP_BACKWARD_CYCLE:
        anim->frame = anim->frame - 1 < 0 ? count - 1 : anim->frame - 1;
        menu_animation_set_mode(anim, ANIM_STOPPED);
        break;
    case ANIM_STEP_TOGGLE_CYCLE:
        /* 0x47587f: the turn goes to the frame before the end (count - 2) or to frame 1 */
        if (anim->direction > 0) {
            anim->frame++;
            if (anim->frame >= count) {
                anim->frame = count - 2;
                anim->direction = -1;
            }
        } else {
            anim->frame--;
            if (anim->frame < 0) {
                anim->frame = 1;
                anim->direction = 1;
            }
        }
        menu_animation_set_mode(anim, ANIM_STOPPED);
        break;
    case ANIM_STEP_FORWARD_TO_END:
        next = anim->frame + 1;
        if (next >= count) return;
        anim->frame = next;
        menu_animation_set_mode(anim, ANIM_STOPPED);
        break;
    case ANIM_STEP_BACKWARD_TO_START:
        next = anim->frame - 1;
        if (next < 0) return;
        anim->frame = next;
        menu_animation_set_mode(anim, ANIM_STOPPED);
        break;
    default:
        return;           /* AnimStopped and AnimLoopToggleOnce draw nothing */
    }
    anim->hidden_until_step = false;     /* CAnimation::Draw ran (0x4759d0) */
}

/* CInterface::IsUncovered (0x425150): an animation of a page under the
   current one is stepped only when no page above it overlaps its box
   (IntersectRect with each upper page's bounds, an empty box overlapping
   nothing). */
static bool animation_uncovered(const MenuSystem *menu, int page_index, const MenuWidget *anim)
{
    for (int k = page_index + 1; k < menu->page_count; k++) {
        const MenuPage *upper = menu->pages[k];
        int left = anim->x > upper->left ? anim->x : upper->left;
        int right = anim->x + anim->width < upper->right ? anim->x + anim->width : upper->right;
        int top = anim->y > upper->top ? anim->y : upper->top;
        int bottom = anim->y + anim->height < upper->bottom ? anim->y + anim->height : upper->bottom;
        if (left < right && top < bottom) return false;
    }
    return true;
}

/* The main menu's own motion (0x45a612): the eyes blink every five minutes and
   the logo shimmers every twenty seconds, each as one forward pass (mode 4). */
#define EYES_INTERVAL_MS 300000u
#define LOGO_INTERVAL_MS 20000u

/* SetMode(4) of a main-menu animation (0x45a62a): nothing while it still runs that mode. */
static void play_once(MenuPage *page, const char *name, unsigned now_ms)
{
    MenuWidget *anim = menu_find_widget_of_type(page, name, WIDGET_ANIMATION);
    if (anim == NULL || anim->type != WIDGET_ANIMATION || anim->mode == ANIM_LOOP_FORWARD_ONCE) return;
    menu_animation_set_mode(anim, ANIM_LOOP_FORWARD_ONCE);
    (void)now_ms;             /* SetMode leaves the frame timer alone */
}

/* UpdatePages (0x45a5f1): in the menus, while the main menu is the
   current page, the eyes blink when 300 s have passed since their timer
   and the logo shimmers after 20 s; both timers restart whenever the main
   menu becomes current (page_became_current). */
static void main_menu_animations(MenuSystem *menu, MenuPage *page)
{
    if (menu_get_int(menu, "gGameState") != GAME_STATE_BRIEFING || strcmp(page->name, "MAINMENU") != 0) return;
    if (menu->now_ms - menu->eyes_ms > EYES_INTERVAL_MS) {
        play_once(page, "l_eye", menu->now_ms);
        play_once(page, "r_eye", menu->now_ms);
        menu->eyes_ms = menu->now_ms;
    }
    if (menu->now_ms - menu->logo_ms > LOGO_INTERVAL_MS) {
        play_once(page, "duneLogo", menu->now_ms);
        menu->logo_ms = menu->now_ms;
    }
}

void menu_movie_finished(MenuSystem *menu)
{
    MenuPage *page = menu_top(menu);
    if (page == NULL) return;
    menu_set_input_enabled(menu, true);    /* 0x475cc4: the film is over, the menus take input again */
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *widget = &page->widgets[i];
        if (widget->type == WIDGET_MOVIE && !widget->finished) {
            widget->finished = true;
            menu_execute(menu, page, widget, false);
            return;
        }
    }
}

void menu_set_input_enabled(MenuSystem *menu, bool enabled)
{
    if (menu->input_enabled == enabled) return;
    menu->input_enabled = enabled;
    menu->input_countdown = enabled ? 10 : 0;
}

bool menu_input_allowed(MenuSystem *menu)
{
    if (menu->input_countdown > 0) {
        menu->input_countdown--;
        return false;
    }
    return menu->input_enabled;
}

bool menu_pointer_shown(MenuSystem *menu, bool game_loop)
{
    if (game_loop) return true;          /* 0x4312d5: DrawPointer(gBackBuf, 1) */
    return menu_input_allowed(menu);     /* 0x42a62a / 0x47addc */
}

/* The mouse messages of a frame as the window procedure (0x49f930) hands
   them to the manager and the page on top: the move (0x45a000, no input
   check), the left press or, for the second click of a double click, the
   double-click message instead (0x49fc8d skips the press), the left
   release with the in-game pages' outside click (0x45a370, 0x45a440), the
   right release (0x45a4f0) and the right double click. */
static void mouse_events(MenuSystem *menu, MenuPage *page, const InputState *input)
{
    int x = input->mouse_x, y = input->mouse_y;
    if (input->mouse_x != menu->mouse_x || input->mouse_y != menu->mouse_y) {
        menu->mouse_x = x;
        menu->mouse_y = y;
        mouse_move(menu, page, x, y);
    }
    if (input->left_pressed && input->left_double_clicked) {
        double_click(menu, page, x, y, true);
    } else if (input->left_pressed) {
        if (button_input_allowed(menu)) left_button_down(menu, page, x, y);
        /* 0x45a4ab: a press beside one of the in-game pages is remembered */
        if (closes_on_outside_click(page) && outside_page(page, x, y)) menu->pressed_outside = true;
    }
    if (input->left_released) {
        if (button_input_allowed(menu)) left_button_up(menu, page, x, y);
        /* 0x45a3db: released beside the page after such a press, QuitMenu replaces any queued command */
        if (menu->pressed_outside && closes_on_outside_click(page) && outside_page(page, x, y)) {
            menu_navigate(menu, NAV_QUIT, "", NULL, 0);
        }
    }
    if (input->right_pressed && input->right_double_clicked) double_click(menu, page, x, y, false);
    if (input->right_released) {
        menu->pressed_outside = false;
        if (button_input_allowed(menu)) right_button_up(menu, page, x, y);
    }
}

/* The page draw loop's per-widget work that is not drawing
   (CInterface::Draw 0x424630): a value bar held beside its thumb steps
   (0x424960), a button's flash ends after its time (0x46db0b), and the
   animations step: those of the current page, those of a lower page only
   where no upper page covers them (0x4249a0), none during a transition. */
static void page_ticks(MenuSystem *menu)
{
    MenuPage *top = menu_top(menu);
    for (int i = 0; top != NULL && i < top->widget_count; i++) {
        MenuWidget *widget = &top->widgets[i];
        if (widget->type == WIDGET_VALUEBAR && widget->repeating) {
            menu_value_bar_auto_repeat(menu, widget, menu->mouse_x, menu->mouse_y);
        }
        if (widget->type == WIDGET_BUTTON && widget->flashing &&
            (unsigned)abs((int)(menu->now_ms - widget->flash_start_ms)) > BUTTON_FLASH_MS) {
            widget->flashing = false;
        }
    }
    for (int p = 0; p < menu->page_count; p++) {
        MenuPage *page = menu->pages[p];
        for (int i = 0; i < page->widget_count; i++) {
            MenuWidget *anim = &page->widgets[i];
            if (anim->type != WIDGET_ANIMATION) continue;
            if (p != menu->page_count - 1 && !animation_uncovered(menu, p, anim)) continue;
            advance_animation(menu, anim);
        }
    }
}

bool menu_step_transition(MenuSystem *menu, unsigned now_ms)
{
    if (menu->transition.active) {
        bool allowed = !menu->over_game && menu_get_int(menu, "gGameState") != GAME_STATE_MAIN_LOOP;
        if (transition_step(&menu->transition, now_ms, allowed)) return true;
    }
    /* every way out of StepPageTransition but "still running" switches the
       input on: the ends of the cross-fade and of the fades (0x45aa37,
       0x45ac4a) and the path taken with no transition running, in 8-bit
       colour or in the game (0x45ac96..0x45aca4), so each update without a
       transition gives the input back whatever switched it off since */
    menu_set_input_enabled(menu, true);
    return false;
}

void menu_update(MenuSystem *menu, const InputState *input, unsigned now_ms)
{
    menu->now_ms = now_ms;
    /* 0x45a588: a running transition takes the whole update; the window
       procedure holds the keys back meanwhile (0x49fab2, 0x49fb07) */
    if (menu->transition.active) {
        menu->mouse_x = input->mouse_x;
        menu->mouse_y = input->mouse_y;
    }
    if (menu_step_transition(menu, now_ms)) return;
    /* the update runs the queued navigation only for a page that allows it
       (0x45a805: +0x28); with no page the menu loop runs it on entry (0x42a625) */
    MenuPage *top = menu_top(menu);
    if (top != NULL) main_menu_animations(menu, top);
    /* 0x45a7cd: the page a close uncovered refreshes every widget once */
    if (top != NULL && top->needs_refresh) {
        menu_command_refresh_page(menu, top, true);
        top->needs_refresh = false;
    }
    if (top == NULL || top->runs_navigation) process_navigation(menu);
    MenuPage *page = menu_top(menu);
    if (page == NULL) {
        menu->mouse_x = input->mouse_x;
        menu->mouse_y = input->mouse_y;
        return;
    }
    /* CInterface::Draw (0x424685): the credits page on top keeps the input off */
    if (strcmp(page->name, "CREDITS") == 0) menu_set_input_enabled(menu, false);
    /* a movie page asks the application to play its film and waits for it */
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *widget = &page->widgets[i];
        if (widget->type == WIDGET_MOVIE && !widget->finished) {
            if (!widget->movie_requested) {
                widget->movie_requested = true;
                menu_request(menu, MENU_REQUEST_MOVIE, widget->name, 0);
            }
            menu->mouse_x = input->mouse_x;
            menu->mouse_y = input->mouse_y;
            return;
        }
    }
    mouse_events(menu, page, input);
    if (key_message(input, KEY_ESCAPE)) key_escape(menu, page);
    if (key_message(input, KEY_RETURN)) key_return(menu, page);
    key_text(menu, page, input);
    page_ticks(menu);
    if (menu->score != NULL) score_update(menu, page, input);
    /* 0x414520 runs from the globe page's draw while it is on top (0x424a75) */
    if (menu->globe != NULL && strcmp(page->name, "GLOBE") == 0) globe_update(menu, page);
}

bool menu_continue_hold(MenuSystem *menu, unsigned now_ms, bool speech_playing)
{
    menu->now_ms = now_ms;    /* the score pause reads GetTickCount inside the loop (0x4271be) */
    menu->speech_playing = speech_playing;
    MenuPage *page = menu_top(menu);
    switch (menu->hold) {
    case MENU_HOLD_SCORE_PAUSE:
        return score_continue_finish(menu, page);
    case MENU_HOLD_GLOBE_SPEECH:
        if (speech_playing) return true;
        return globe_continue_reveal(menu, page);
    default:
        menu->hold = MENU_HOLD_NONE;
        return false;
    }
}

/* ---- drawing ----

   The original draws only the widgets marked for redraw onto a screen
   that keeps what it showed, restoring the screen under transparent
   boxes from copies it took on their first draw. The port composes every
   frame anew (its cursor and the game underneath are drawn into the same
   frame): a widget's draw shows the same pixels the original's would,
   and the copies of the screen under a transparent box are what lies
   beneath it in the new frame (docs/KNOWN-DIFFERENCES.md). */

int menu_text_width(const MenuSystem *menu, const char *text)
{
    return font_string_width(menu->hud->font, menu->hud->font_map, text);
}

int menu_font_height(const MenuSystem *menu)
{
    return menu->hud->font->line_height;
}

void menu_draw_string(MenuSystem *menu, Framebuffer *buffer, int x, int y, const char *text, MenuColour colour)
{
    if (text == NULL || text[0] == 0) return;    /* 0x415da5: an empty string draws nothing */
    hud_draw_text_pen(buffer, menu->hud, x, y, text, menu_pen(menu, buffer, colour));
}

void menu_draw_text_line(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height,
                         const char *text, MenuColour colour, MenuTextAlign align)
{
    if (text == NULL) return;
    int text_width = menu_text_width(menu, text);
    int left = x;
    if (align == TEXT_CENTRE) left = x + (width - text_width) / 2;
    if (align == TEXT_RIGHT) left = x + width - text_width;
    menu_draw_string(menu, buffer, left, y + (height - menu_font_height(menu)) / 2, text, colour);
}

/* One pixel of a pen in the frame's depth; the original's shapes do not
   clip (10-render/shapes.md), the port leaves out what lies off screen. */
static void put_pen(Framebuffer *buffer, int x, int y, HudPen pen)
{
    if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) return;
    if (buffer->true_colour) buffer->rgb[y * SCREEN_WIDTH + x] = pen.pixel;
    else buffer->pixels[y * SCREEN_WIDTH + x] = pen.index;
}

/* FillRect (0x415310) of `width` x `height` pixels; nothing for a
   width or height of 0 or less (the 16-bit path's tests). */
static void fill_pen(Framebuffer *buffer, int x, int y, int width, int height, HudPen pen)
{
    for (int row = 0; row < height; row++) {
        for (int column = 0; column < width; column++) put_pen(buffer, x + column, y + row, pen);
    }
}

void menu_hline(MenuSystem *menu, Framebuffer *buffer, int x, int y, int length, MenuColour colour)
{
    fill_pen(buffer, x, y, length, 1, menu_pen(menu, buffer, colour));
}

void menu_bevel_box(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height, MenuColour fill,
                    MenuColour light, MenuColour dark)
{
    HudPen light_pen = menu_pen(menu, buffer, light), dark_pen = menu_pen(menu, buffer, dark);
    fill_pen(buffer, x, y, width, height, menu_pen(menu, buffer, fill));
    fill_pen(buffer, x, y, 1, height, light_pen);                  /* left (DrawVLine 0x415640) */
    fill_pen(buffer, x, y + height - 1, width, 1, dark_pen);        /* bottom (DrawHLine 0x415570) */
    fill_pen(buffer, x + width - 1, y, 1, height, dark_pen);        /* right */
    fill_pen(buffer, x, y, width, 1, light_pen);                    /* top */
}

void menu_bevel_box_text(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height, MenuColour fill,
                         MenuColour light, MenuColour dark, const char *text, MenuColour text_colour)
{
    menu_bevel_box(menu, buffer, x, y, width, height, fill, light, dark);
    menu_draw_text_line(menu, buffer, x, y, width, height, text, text_colour, TEXT_CENTRE);
}

void menu_rect_frame(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height, MenuColour colour)
{
    /* DrawRectFrame (0x415260): left, bottom, right, top in one colour */
    HudPen pen = menu_pen(menu, buffer, colour);
    fill_pen(buffer, x, y, 1, height, pen);
    fill_pen(buffer, x, y + height - 1, width, 1, pen);
    fill_pen(buffer, x + width - 1, y, 1, height, pen);
    fill_pen(buffer, x, y, width, 1, pen);
}

void menu_blit_image(Framebuffer *buffer, const ClipRect *clip, const UiImage *image, int x, int y, bool opaque)
{
    if (image == NULL || image->pixels == NULL) return;
    if (buffer->true_colour && image->rgb15 != NULL) {
        framebuffer_blit_rgb15(buffer, clip, x, y, image->rgb15, image->width, image->height, !opaque);
    } else if (opaque) {
        framebuffer_blit_opaque(buffer, clip, x, y, image->pixels, image->width, image->height);
    } else {
        framebuffer_blit_transparent(buffer, clip, x, y, image->pixels, image->width, image->height);
    }
}

void menu_blit_clipped(Framebuffer *buffer, const UiImage *image, int x, int y, int left, int top, int right, int bottom)
{
    ClipRect clip = {left < 0 ? 0 : left, top < 0 ? 0 : top, right > SCREEN_WIDTH ? SCREEN_WIDTH : right,
                     bottom > SCREEN_HEIGHT ? SCREEN_HEIGHT : bottom};
    if (clip.left >= clip.right || clip.top >= clip.bottom) return;
    menu_blit_image(buffer, &clip, image, x, y, false);
}

static void blit(Framebuffer *buffer, const UiImage *image, int x, int y)
{
    menu_blit_image(buffer, &SCREEN_CLIP, image, x, y, false);
}

static const char *widget_text(MenuSystem *menu, const MenuWidget *widget)
{
    return widget->has_text_override ? widget->text : menu_text(menu, widget->text_id);
}

/* CButton::Draw (0x46dae0) and CToggleButton::Draw (0x46e1b0): the down
   look while the button is drawn pressed (+0x79c / +0x7a4) or a button
   flashes (+0x7ad). With a picture the caption is centred on it, and a
   pressed picture moves it one pixel down when the button has commands
   and the two picture names differ (for a toggle only while its state
   is set); without the picture of the look a bevel box whose edges swap
   when down. A toggle shows its second caption while its state is set. */
static void draw_button(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    bool down = w->pressed || (w->type == WIDGET_BUTTON && w->flashing);
    const char *caption = w->type == WIDGET_TOGGLE && w->toggle_state ? menu_text(menu, w->text_id2) : widget_text(menu, w);
    const UiImage *image = down ? w->image[1] : w->image[0];
    MenuColour font = down ? w->colour[5] : w->colour[4];
    if (image != NULL) {
        blit(buffer, image, w->x, w->y);
        bool shift = down && w->command_count != 0 && w->distinct_pictures &&
                     (w->type == WIDGET_BUTTON || w->toggle_state);
        int text_width = menu_text_width(menu, caption);
        menu_draw_string(menu, buffer, w->x + (w->width - text_width) / 2,
                         w->y + (w->height - menu_font_height(menu)) / 2 + (shift ? 1 : 0), caption, font);
    } else if (down) {
        menu_bevel_box_text(menu, buffer, w->x, w->y, w->width, w->height, w->colour[3], w->colour[1], w->colour[0], caption, font);
    } else {
        menu_bevel_box_text(menu, buffer, w->x, w->y, w->width, w->height, w->colour[2], w->colour[0], w->colour[1], caption, font);
    }
}

/* CTextBox::Draw (0x473ed0): one line of text. An opaque box is a bevel
   box with its lowlight edge on the top-left; left and right text sit 5
   pixels in; the underline (hi colour, one pixel under the text cell) is
   drawn only on a transparent box. An opaque centred box prints its text
   as DrawBevelBoxText does. */
static void draw_textbox(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    const char *text = widget_text(menu, w);
    bool transparent = w->colour[0] == MENU_COLOUR_TRANSPARENT;
    int text_width = menu_text_width(menu, text);
    int dy = (w->height - menu_font_height(menu)) / 2;
    if (!transparent && w->align == TEXT_CENTRE) {
        menu_bevel_box_text(menu, buffer, w->x, w->y, w->width, w->height, w->colour[0], w->colour[2], w->colour[1], text,
                            w->colour[3]);
        return;
    }
    if (!transparent) menu_bevel_box(menu, buffer, w->x, w->y, w->width, w->height, w->colour[0], w->colour[2], w->colour[1]);
    int left = w->align == TEXT_LEFT ? w->x + 5 : w->align == TEXT_RIGHT ? w->x + w->width - text_width - 5
                                                                          : w->x + (w->width - text_width) / 2;
    menu_draw_string(menu, buffer, left, w->y + dy, text, w->colour[3]);
    if (w->underline && transparent) menu_hline(menu, buffer, left, w->y + dy + menu_font_height(menu), text_width, w->colour[1]);
}

/* CCheckBox::Draw (0x4731b0): the checked / unchecked picture, else a box
   of the on colour framed in the border colour when checked, a plain box
   of the off colour when not; the caption centred, in the on colour when
   checked and the border colour when not. */
static void draw_checkbox(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    const UiImage *image = w->checked ? w->image[0] : w->image[1];
    if (image != NULL) blit(buffer, image, w->x, w->y);
    else if (w->checked) menu_bevel_box(menu, buffer, w->x, w->y, w->width, w->height, w->colour[1], w->colour[0], w->colour[0]);
    else menu_bevel_box(menu, buffer, w->x, w->y, w->width, w->height, w->colour[2], w->colour[2], w->colour[2]);
    MenuColour text_colour = w->checked ? w->colour[1] : w->colour[0];
    menu_draw_text_line(menu, buffer, w->x, w->y, w->width, w->height, widget_text(menu, w), text_colour, TEXT_CENTRE);
}

/* CMultiStateBox::Draw (0x4734d0): the state's picture, else a box of the
   state's colour framed in the border colour. */
static void draw_multistate(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    int state = (uint8_t)w->state < 10 ? (uint8_t)w->state : 0;
    if (w->image[state] != NULL) {
        blit(buffer, w->image[state], w->x, w->y);
        return;
    }
    menu_bevel_box(menu, buffer, w->x, w->y, w->width, w->height, w->colour[1 + state], w->colour[0], w->colour[0]);
}

/* CEditBox::Draw (0x473950): a box with back colour 0 (Transparent)
   keeps the screen it saved under it, framed in the border colour when
   that is not 0; any other box is a bevel box of the back colour edged in
   the border colour. For the focused box first a steady 2-pixel
   underline in the font colour under the character at the cursor (the
   space width at the end), then the text in the font colour 5 pixels in. */
static void draw_editbox(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    MenuColour back = w->colour[0], border = w->colour[1], font_colour = w->colour[2];
    if (back != MENU_COLOUR_TRANSPARENT) menu_bevel_box(menu, buffer, w->x, w->y, w->width, w->height, back, border, border);
    else if (border != MENU_COLOUR_TRANSPARENT) menu_rect_frame(menu, buffer, w->x, w->y, w->width, w->height, border);
    const Font *font = menu->hud->font;
    int top = w->y + (w->height - font->line_height) / 2;
    if (w->focused) {
        int length = (int)strlen(w->text);
        int cursor = w->cursor < length ? w->cursor : length;
        char prefix[MENU_STRING_LENGTH];
        snprintf(prefix, sizeof prefix, "%.*s", cursor, w->text);
        int cursor_x = w->x + 5 + menu_text_width(menu, prefix);
        int cursor_width = font->space_advance;
        unsigned char under = (unsigned char)w->text[cursor];
        if (under != 0 && under != ' ') {
            const Glyph *glyph = font_glyph(font, menu->hud->font_map, under);
            if (glyph != NULL) cursor_width = glyph->width + font->spacing;
        }
        int cursor_y = top + font->line_height - 3;
        menu_hline(menu, buffer, cursor_x, cursor_y, cursor_width, font_colour);
        menu_hline(menu, buffer, cursor_x, cursor_y - 1, cursor_width, font_colour);
    }
    menu_draw_string(menu, buffer, w->x + 5, top, w->text, font_colour);
}

/* CAnimation::Draw (0x4759d0): the current frame, the strip shifted left
   and clipped to the widget; nothing before DoAnimation first drew it,
   nor while hidden. */
static void draw_animation(Framebuffer *buffer, const MenuWidget *w)
{
    const UiImage *strip = w->image[0];
    if (strip == NULL || w->frame_count <= 0 || w->hidden_until_step || w->hidden) return;
    int frame = w->frame >= 0 && w->frame < w->frame_count ? w->frame : 0;
    menu_blit_clipped(buffer, strip, w->x - frame * w->width, w->y, w->x, w->y, w->x + w->width, w->y + w->height);
}

static void draw_page(MenuSystem *menu, Framebuffer *buffer, MenuPage *page)
{
    bool globe = strcmp(page->name, "GLOBE") == 0 && menu->globe != NULL;
    if (globe) {
        /* the globe's map is its background surface; during the reveal the
           fade is all there is on screen */
        globe_draw_map(menu, page, buffer);
        if (globe_revealing(menu)) return;
    } else if (page->has_background) {
        menu_blit_image(buffer, &SCREEN_CLIP, page->background, 0, 0, true);
    }
    /* CInterface::Draw (0x424630) draws by class, not script order: group
       boxes, buttons, toggles, list boxes, check boxes, multi-state boxes,
       edit boxes, text boxes, value bars, animations, the movie */
    static const MenuWidgetType ORDER[] = {WIDGET_GROUPBOX, WIDGET_BUTTON, WIDGET_TOGGLE, WIDGET_LISTBOX, WIDGET_CHECKBOX,
                                           WIDGET_MULTISTATE, WIDGET_EDITBOX, WIDGET_TEXTBOX, WIDGET_VALUEBAR,
                                           WIDGET_ANIMATION, WIDGET_MOVIE};
    for (size_t pass = 0; pass < sizeof ORDER / sizeof ORDER[0]; pass++) {
        for (int i = 0; i < page->widget_count; i++) {
            MenuWidget *w = &page->widgets[i];
            if (w->type != ORDER[pass]) continue;
            switch (w->type) {
            case WIDGET_GROUPBOX:
                /* CGroupBox::Draw (0x46e870) */
                if (w->image[0] != NULL) blit(buffer, w->image[0], w->x, w->y);
                else menu_bevel_box(menu, buffer, w->x, w->y, w->width, w->height, w->colour[0], w->colour[1], w->colour[1]);
                break;
            case WIDGET_BUTTON: case WIDGET_TOGGLE: draw_button(menu, buffer, w); break;
            case WIDGET_LISTBOX: menu_list_draw(menu, buffer, w); break;
            case WIDGET_CHECKBOX: draw_checkbox(menu, buffer, w); break;
            case WIDGET_MULTISTATE: draw_multistate(menu, buffer, w); break;
            case WIDGET_EDITBOX: draw_editbox(menu, buffer, w); break;
            case WIDGET_TEXTBOX: draw_textbox(menu, buffer, w); break;
            case WIDGET_VALUEBAR: menu_value_bar_draw(menu, buffer, w); break;
            case WIDGET_ANIMATION: draw_animation(buffer, w); break;
            case WIDGET_MOVIE:
                /* port only: the movie plays outside the page draw (0x475c70);
                   its rectangle is black between movies */
                fill_pen(buffer, w->x, w->y, w->width, w->height, (HudPen){0, 0});
                break;
            }
        }
    }
    if (strncmp(page->name, "SCORE", 5) == 0 && menu->score != NULL) score_draw(menu, page, buffer);
    if (strcmp(page->name, "CREDITS") == 0) credits_draw(menu, buffer);
}

static void draw_pages(MenuSystem *menu, Framebuffer *buffer)
{
    if (!menu->over_game && menu->page_count > 0 && !menu->pages[0]->has_background) framebuffer_clear(buffer, 0);
    for (int i = 0; i < menu->page_count; i++) draw_page(menu, buffer, menu->pages[i]);
}

/* The full redraw after a page change (0x45a8a0): with a transition armed
   the screen as it was and the pages as they are now are kept, and the
   screen stays as it was this frame. */
static void capture_transition(MenuSystem *menu, Framebuffer *buffer)
{
    draw_pages(menu, buffer);
    bool allowed = buffer->true_colour && !menu->over_game && menu->screen_before_valid &&
                   menu_get_int(menu, "gGameState") != GAME_STATE_MAIN_LOOP;
    if (transition_capture(&menu->transition, menu->screen_before, buffer->rgb, allowed)) {
        memcpy(buffer->rgb, menu->transition.shown, sizeof buffer->rgb);
    }
    /* 0x45a9a7..0x45a9b5: no transition in the game, in 8-bit colour or
       without the screen images: the input comes back at once */
    if (!menu->transition.active) menu_set_input_enabled(menu, true);
}

void menu_draw(MenuSystem *menu, Framebuffer *buffer)
{
    MenuTransition *transition = &menu->transition;
    if (transition->start_pending) {
        capture_transition(menu, buffer);
    } else if (transition->active && transition->captured) {
        memcpy(buffer->rgb, transition->shown, sizeof buffer->rgb);
    } else {
        draw_pages(menu, buffer);
    }
}

void menu_remember_screen(MenuSystem *menu, const Framebuffer *buffer)
{
    if (menu->screen_before == NULL) {
        menu->screen_before = malloc(sizeof buffer->rgb);
        if (menu->screen_before == NULL) return;
    }
    if (buffer->true_colour) {
        memcpy(menu->screen_before, buffer->rgb, sizeof buffer->rgb);
    } else {
        for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++) menu->screen_before[i] = buffer->lut[buffer->pixels[i]];
    }
    menu->screen_before_valid = true;
}
