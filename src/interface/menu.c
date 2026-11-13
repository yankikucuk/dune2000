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
#include "interface/globe.h"
#include "interface/score.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const ClipRect SCREEN_CLIP = {0, 0, SCREEN_WIDTH, SCREEN_HEIGHT};
#define BUTTON_HOLD_MS 500
#define LIST_TEXT_MARGIN 22      /* the scroll column (16) and the text inset */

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
    if (name == NULL || name[0] == 0) return COLOUR_NONE;
    if (strcmp(name, "Transparent") == 0 || strcmp(name, "None") == 0 || strcmp(name, "NONE") == 0) return COLOUR_NONE;
    /* case-sensitive like 0x475f10; an unknown name (the main menu's "grey",
       "JhighLightText") is row 0, Transparent */
    int row = uib_find_key(&menu->data->colours, name);
    if (row <= 0) return COLOUR_NONE;
    if (!menu->over_game && menu_palette_named_index(row) > 0) return menu_palette_named_index(row);
    uint32_t packed = menu->data->colours.entries[row].extra[0];
    int blue = packed & 0xff, green = (packed >> 8) & 0xff, red = (packed >> 16) & 0xff;
    return palette_matcher_index(active_matcher(menu), red, green, blue);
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

const UiImage *menu_page_image(MenuSystem *menu, MenuPage *page, const char *name)
{
    if (name == NULL || name[0] == 0 || strcmp(name, "NONE") == 0 || strcmp(name, "None") == 0) return NULL;
    for (int i = 0; i < page->image_count; i++) {
        if (strcmp(page->image_names[i], name) == 0) return page->images[i].pixels != NULL ? &page->images[i] : NULL;
    }
    if (page->image_count == MENU_PAGE_IMAGES) return NULL;
    int slot = page->image_count++;
    snprintf(page->image_names[slot], MENU_NAME_LENGTH, "%s", name);
    if (!ui_image_load(menu->data_directory, name, active_matcher(menu), &page->images[slot])) {
        fprintf(stderr, "menu: no image %s\n", name);
        return NULL;
    }
    return &page->images[slot];
}

/* ---- widgets ---- */

void menu_widget_set_text(MenuWidget *widget, const char *text)
{
    snprintf(widget->text, sizeof widget->text, "%s", text);
    widget->has_text_override = true;
    widget->cursor = (int)strlen(widget->text);    /* the string setters put the cursor at the end (0x4685db) */
}

void menu_list_clear(MenuWidget *list)
{
    list->entry_count = 0;
    list->selected = 0;
    list->top = 0;
}

void menu_list_add(MenuWidget *list, const char *text, MenuColour colour)
{
    if (list->entries == NULL) {
        list->entries = calloc(MENU_LIST_ENTRIES, MENU_LIST_ENTRY_LENGTH);
        list->entry_colours = calloc(MENU_LIST_ENTRIES, sizeof *list->entry_colours);
    }
    if (list->entries == NULL || list->entry_count == MENU_LIST_ENTRIES) return;
    text_copy(list->entries[list->entry_count], MENU_LIST_ENTRY_LENGTH, text);
    list->entry_colours[list->entry_count] = colour;
    list->entry_count++;
}

/* CListBox::DelEntry (0x46f8f0): the selected row goes and the rows after
   it move up; a selection past the new end moves to the last row. */
void menu_list_delete_selected(MenuWidget *list)
{
    int row = list->selected - 1;
    if (row < 0 || row >= list->entry_count) return;
    int after = list->entry_count - row - 1;
    memmove(list->entries[row], list->entries[row + 1], MENU_LIST_ENTRY_LENGTH * (size_t)after);
    memmove(&list->entry_colours[row], &list->entry_colours[row + 1], sizeof *list->entry_colours * (size_t)after);
    list->entry_count--;
    if (list->selected > list->entry_count) list->selected = list->entry_count;
}

MenuWidget *menu_find_widget(MenuPage *page, const char *name)
{
    if (page == NULL) return NULL;
    for (int i = 0; i < page->widget_count; i++) {
        if (strcmp(page->widgets[i].name, name) == 0) return &page->widgets[i];
    }
    return NULL;
}

/* "x, y" or "x y" */
static void parse_pair(const char *line, int *a, int *b)
{
    *a = *b = 0;
    char copy[UI_SCRIPT_LINE_LENGTH];
    snprintf(copy, sizeof copy, "%s", line);
    for (char *p = copy; *p; p++) if (*p == ',') *p = ' ';
    sscanf(copy, "%d %d", a, b);
}

static int split_tokens(const char *line, char tokens[][MENU_NAME_LENGTH], int capacity)
{
    int count = 0;
    const char *p = line;
    while (*p && count < capacity) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *start = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        snprintf(tokens[count++], MENU_NAME_LENGTH, "%.*s", (int)(p - start), start);
    }
    return count;
}

static void attach_commands(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const UiBlock *block)
{
    for (int c = 0; c < block->command_count; c++) {
        MenuCommand command;
        bool immediate;
        if (!menu_command_parse(block->commands[c], &command, &immediate)) {
            fprintf(stderr, "menu: UI command {%s} is unknown, and was ignored.\n", block->commands[c]);
            continue;
        }
        if (immediate) {
            menu_command_immediate(menu, page, widget, &command);
        } else if (widget->command_count < UI_SCRIPT_MAX_COMMANDS) {
            widget->commands[widget->command_count++] = command;
        }
    }
}

/* A button or toggle button takes its box from its pictures, not from the
   script's `w h`: the CButton constructor (0x46d4d0) loads the up picture
   and writes its width and height over the widget's (+0x10, +0x14,
   0x46d62e..0x46d637), then does the same with the down picture
   (0x46d6cd..0x46d6d6), so the down picture's size wins when both exist;
   CToggleButton (0x46de10) does the same (0x46df7c, 0x46e01b). The box is
   the hit area and the text is centred in it (CButton::Draw 0x46dae0).
   Skirmish "Start" is 90 x 15 in the script on 72 x 22 art; in-game
   "Briefing" 70 x 20 on 140 x 20. Without pictures the script box stays. */
static void apply_button_picture_size(MenuWidget *button)
{
    for (int i = 0; i < 2; i++) {
        const UiImage *picture = button->image[i];
        if (picture == NULL) continue;
        button->width = picture->width;
        button->height = picture->height;
    }
}

/* Build a widget from a script block (the Add* wrappers 0x41fe10..0x420e40). */
static bool build_widget(MenuSystem *menu, MenuPage *page, const UiBlock *block, MenuWidget *widget)
{
    memset(widget, 0, sizeof *widget);
    snprintf(widget->name, sizeof widget->name, "%s", block->name);
    widget->text_id = -1;
    const char (*a)[UI_SCRIPT_LINE_LENGTH] = block->attributes;
    if (block->keyword != UI_KEYWORD_BACKGROUND) {
        parse_pair(a[0], &widget->x, &widget->y);
        parse_pair(a[1], &widget->width, &widget->height);
    }
    switch (block->keyword) {
    case UI_KEYWORD_BACKGROUND:
        return false;
    case UI_KEYWORD_BUTTON:
    case UI_KEYWORD_TOGGLEBUTTON: {
        widget->type = block->keyword == UI_KEYWORD_BUTTON ? WIDGET_BUTTON : WIDGET_TOGGLE;
        int base = block->keyword == UI_KEYWORD_BUTTON ? 3 : 4;   /* toggles carry two text ids */
        widget->text_id = menu_text_id(menu, a[2]);
        widget->colour[0] = menu_colour(menu, a[base]);        /* highlight */
        widget->colour[1] = menu_colour(menu, a[base + 1]);    /* lowlight */
        widget->colour[2] = menu_colour(menu, a[base + 2]);    /* up */
        widget->colour[3] = menu_colour(menu, a[base + 3]);    /* down */
        widget->colour[4] = menu_colour(menu, a[base + 4]);    /* font up */
        widget->colour[5] = menu_colour(menu, a[base + 5]);    /* font down */
        widget->image[0] = menu_page_image(menu, page, a[base + 6]);
        widget->image[1] = menu_page_image(menu, page, a[base + 7]);
        apply_button_picture_size(widget);
        break;
    }
    case UI_KEYWORD_GROUPBOX:
        widget->type = WIDGET_GROUPBOX;
        widget->colour[0] = menu_colour(menu, a[2]);
        widget->colour[1] = menu_colour(menu, a[3]);
        widget->image[0] = menu_page_image(menu, page, a[4]);
        break;
    case UI_KEYWORD_LISTBOX:
    case UI_KEYWORD_LISTBOX_MULTI:
    case UI_KEYWORD_LISTBOXEMPTYSLOT:
    case UI_KEYWORD_LISTBOX_CROPPED:
        widget->type = WIDGET_LISTBOX;
        widget->multi_select = block->keyword == UI_KEYWORD_LISTBOX_MULTI;
        widget->empty_slot = block->keyword == UI_KEYWORD_LISTBOXEMPTYSLOT;
        widget->cropped = block->keyword == UI_KEYWORD_LISTBOX_CROPPED;
        for (int i = 0; i < 8; i++) widget->colour[i] = menu_colour(menu, a[2 + i]);
        for (int i = 0; i < 6; i++) widget->image[i] = menu_page_image(menu, page, a[10 + i]);
        if (widget->empty_slot) menu_list_add(widget, "", widget->colour[1]);
        break;
    case UI_KEYWORD_CHECKBOX:
        widget->type = WIDGET_CHECKBOX;
        widget->colour[0] = menu_colour(menu, a[2]);   /* border */
        widget->colour[1] = menu_colour(menu, a[3]);   /* on */
        widget->colour[2] = menu_colour(menu, a[4]);   /* off */
        widget->image[0] = menu_page_image(menu, page, a[5]);   /* checked */
        widget->image[1] = menu_page_image(menu, page, a[6]);   /* unchecked */
        break;
    case UI_KEYWORD_MULTISTATEBOX: {
        widget->type = WIDGET_MULTISTATE;
        widget->colour[0] = menu_colour(menu, a[2]);
        widget->state_count = atoi(a[3]);
        if (widget->state_count > 10) widget->state_count = 10;
        char tokens[10][MENU_NAME_LENGTH];
        int colours = split_tokens(a[4], tokens, 10);
        for (int i = 0; i < widget->state_count; i++) widget->colour[1 + (i < 7 ? i : 6)] = i < colours ? menu_colour(menu, tokens[i]) : COLOUR_NONE;
        int images = split_tokens(a[5], tokens, 10);
        for (int i = 0; i < widget->state_count; i++) widget->image[i] = i < images ? menu_page_image(menu, page, tokens[i]) : NULL;
        break;
    }
    case UI_KEYWORD_EDITBOX:
    case UI_KEYWORD_EDITBOXFOCUS:
        widget->type = WIDGET_EDITBOX;
        widget->colour[0] = menu_colour(menu, a[2]);   /* bar */
        widget->colour[1] = menu_colour(menu, a[3]);   /* cursor */
        widget->colour[2] = menu_colour(menu, a[4]);   /* font */
        widget->focused = block->keyword == UI_KEYWORD_EDITBOXFOCUS;
        widget->max_characters = 0;     /* +0xab2: no limit but the box width until MaxCharacters */
        break;
    case UI_KEYWORD_TEXTBOX: case UI_KEYWORD_TEXTBOX_C: case UI_KEYWORD_TEXTBOX_L: case UI_KEYWORD_TEXTBOX_R:
    case UI_KEYWORD_TEXTBOX_UL: case UI_KEYWORD_TEXTBOX_L_UL: case UI_KEYWORD_TEXTBOX_R_UL:
        widget->type = WIDGET_TEXTBOX;
        widget->colour[0] = menu_colour(menu, a[2]);   /* background */
        widget->colour[1] = menu_colour(menu, a[3]);   /* hi */
        widget->colour[2] = menu_colour(menu, a[4]);   /* lo */
        widget->colour[3] = menu_colour(menu, a[5]);   /* font */
        widget->text_id = menu_text_id(menu, a[6]);
        widget->align = (block->keyword == UI_KEYWORD_TEXTBOX_L || block->keyword == UI_KEYWORD_TEXTBOX_L_UL) ? TEXT_LEFT
                      : (block->keyword == UI_KEYWORD_TEXTBOX_R || block->keyword == UI_KEYWORD_TEXTBOX_R_UL) ? TEXT_RIGHT
                      : TEXT_CENTRE;
        widget->underline = block->keyword == UI_KEYWORD_TEXTBOX_UL || block->keyword == UI_KEYWORD_TEXTBOX_L_UL ||
                            block->keyword == UI_KEYWORD_TEXTBOX_R_UL;
        if (strcmp(a[6], "playerName") == 0 || strcmp(a[6], "username") == 0) menu_widget_set_text(widget, menu->player_name);
        break;
    case UI_KEYWORD_VALUEBAR:
    case UI_KEYWORD_VALUEBAR_NOVAL: {
        widget->type = WIDGET_VALUEBAR;
        widget->shows_number = block->keyword == UI_KEYWORD_VALUEBAR;
        for (int i = 0; i < 6; i++) widget->colour[i] = menu_colour(menu, a[2 + i]);
        widget->image[0] = menu_page_image(menu, page, a[8]);   /* region */
        widget->image[1] = menu_page_image(menu, page, a[9]);   /* bar */
        int minimum = 0, maximum = 100, step = 1, initial = 0;
        sscanf(a[10], "%d %d %d %d", &minimum, &maximum, &step, &initial);
        widget->minimum = minimum;
        widget->maximum = maximum;
        widget->step = step > 0 ? step : 1;
        /* 0x4745de: the page limits start at the range, and the start value
           is clamped to it with unsigned compares */
        widget->low_limit = minimum;
        widget->high_limit = maximum;
        uint32_t start = (uint32_t)initial;
        if (start < (uint32_t)minimum) start = (uint32_t)minimum;
        if (start > (uint32_t)maximum) start = (uint32_t)maximum;
        widget->value = (int)start;
        break;
    }
    case UI_KEYWORD_ANIMATION: {
        widget->type = WIDGET_ANIMATION;
        char tokens[2][MENU_NAME_LENGTH];
        int count = split_tokens(a[2], tokens, 2);
        widget->fps = count > 1 ? atoi(tokens[1]) : 10;
        if (widget->fps <= 0) widget->fps = 10;     /* "Cannot have Zero fps" */
        widget->image[0] = count > 0 ? menu_page_image(menu, page, tokens[0]) : NULL;
        widget->frame_count = (widget->image[0] != NULL && widget->width > 0) ? widget->image[0]->width / widget->width : 0;
        /* the constructor (0x4754ae) leaves the mode at AnimStopped; pages that want
           motion set it with GetValueECInit, the main menu drives its logo and
           eyes from the update loop (main_menu_animations) */
        widget->mode = ANIM_STOPPED;
        widget->direction = 1;
        widget->frame_time_ms = menu->now_ms;
        break;
    }
    case UI_KEYWORD_MOVIE:
        widget->type = WIDGET_MOVIE;
        break;
    default:
        return false;
    }
    attach_commands(menu, page, widget, block);
    return true;
}

static void compute_union(MenuPage *page)
{
    page->left = SCREEN_WIDTH;
    page->top = SCREEN_HEIGHT;
    page->right = 0;
    page->bottom = 0;
    for (int i = 0; i < page->widget_count; i++) {
        const MenuWidget *w = &page->widgets[i];
        if (w->x < page->left) page->left = w->x;
        if (w->y < page->top) page->top = w->y;
        if (w->x + w->width > page->right) page->right = w->x + w->width;
        if (w->y + w->height > page->bottom) page->bottom = w->y + w->height;
    }
    if (page->has_background || page->widget_count == 0) {
        page->left = page->top = 0;
        page->right = SCREEN_WIDTH;
        page->bottom = SCREEN_HEIGHT;
    }
}

/* ---- pages ---- */

static void free_page(MenuPage *page)
{
    for (int i = 0; i < page->widget_count; i++) {
        free(page->widgets[i].entries);
        free(page->widgets[i].entry_colours);
    }
    free(page->widgets);
    for (int i = 0; i < page->image_count; i++) ui_image_free(&page->images[i]);
    ui_image_free(&page->background);
    free(page);
}

/* The registry file of a page name, with the briefing aliases of 11.2.1:
   PRECAP -> L<house><mission>MIS, RECAP -> IG<house><mission>MIS. */
static bool page_file(MenuSystem *menu, const char *name, char *out, size_t out_size)
{
    char house = "AHO"[menu_get_int(menu, "gSideId") % 3];
    int mission = menu_get_int(menu, "gMissionNumber");
    if (strcmp(name, "PRECAP") == 0) {
        snprintf(out, out_size, "L%c%dMIS.uil", house, mission);
        return true;
    }
    if (strcmp(name, "RECAP") == 0) {
        snprintf(out, out_size, "IG%c%dMIS.uil", house, mission);
        return true;
    }
    int row = uib_find_key_nocase(&menu->data->menus, name);
    if (row < 0) return false;
    snprintf(out, out_size, "%s", menu->data->menus.entries[row].value);
    return true;
}

/* The menus.uib effect of a page: entering (`leaving` false) or leaving.
   A page outside the table (the briefing aliases) keeps the default the
   constructor and destructor set first: fade on entering, the other fade
   on leaving (0x41e4f8, 0x41f50a). */
static int page_transition_mode(const MenuSystem *menu, const char *name, bool leaving)
{
    int row = uib_find_key_nocase(&menu->data->menus, name);
    if (strcmp(name, "PRECAP") == 0 || strcmp(name, "RECAP") == 0) row = -1;
    if (row < 0) return leaving ? TRANSITION_FADE_ALTERNATE : TRANSITION_FADE;
    return (int)menu->data->menus.entries[row].extra[leaving ? 1 : 0];
}

static void arm_transition(MenuSystem *menu, const MenuPage *page, bool entering)
{
    const ClipRect rect = {page->left, page->top, page->right, page->bottom};
    transition_arm(&menu->transition, page_transition_mode(menu, page->name, !entering), entering, &rect);
    menu_set_input_enabled(menu, false);    /* 0x41e582, 0x41f58c */
}

/* ---- page post-processing (0x41e300..0x41eed2) ---- */

static void remove_widget(MenuPage *page, const char *name)
{
    MenuWidget *widget = menu_find_widget(page, name);
    if (widget == NULL) return;
    int index = (int)(widget - page->widgets);
    free(widget->entries);
    free(widget->entry_colours);
    memmove(&page->widgets[index], &page->widgets[index + 1], sizeof *widget * (size_t)(page->widget_count - index - 1));
    page->widget_count--;
}

static void add_command(MenuWidget *widget, const char *line)
{
    bool immediate;
    if (widget->command_count < UI_SCRIPT_MAX_COMMANDS && menu_command_parse(line, &widget->commands[widget->command_count], &immediate)) {
        widget->command_count++;
    }
}

/* Changes the original makes in code after loading certain pages, with the
   debug flag 0x794160 clear (retail): the globe loses its prev / next
   buttons, the main menu its startNewGame shortcut. Without network play
   the main menu takes the original's no-DirectPlay branch (0x47a320 true):
   startMultiplayer becomes a "Practice" button that opens the skirmish page. */
static void post_process_page(MenuSystem *menu, MenuPage *page)
{
    if (strcmp(page->name, "GLOBE") == 0) {
        remove_widget(page, "prev");
        remove_widget(page, "next");
    }
    if (strcmp(page->name, "MAINMENU") == 0) {
        remove_widget(page, "startNewGame");
        MenuWidget *multiplayer = menu_find_widget(page, "startMultiplayer");
        if (multiplayer != NULL) {
            MenuWidget practice = *multiplayer;
            practice.entries = NULL;
            practice.entry_colours = NULL;
            snprintf(practice.name, sizeof practice.name, "practice");
            practice.text_id = menu_text_id(menu, "Practice");
            practice.has_text_override = false;
            practice.colour[0] = menu_colour(menu, "LightRed");
            practice.colour[1] = menu_colour(menu, "VDarkRed");
            practice.colour[2] = menu_colour(menu, "Red");
            practice.colour[3] = menu_colour(menu, "DarkRed");
            practice.colour[4] = menu_colour(menu, "ButtonUpColour");
            practice.colour[5] = menu_colour(menu, "ButtonDownColour");
            practice.image[0] = menu_page_image(menu, page, "but4_up");
            practice.image[1] = menu_page_image(menu, page, "but4_dn");
            practice.command_count = 0;
            add_command(&practice, "SetValueS2To gNetNetworkType 0");
            add_command(&practice, "SetValueECTo gGameType GameTypeSkirmish");
            add_command(&practice, "JumpToMenu SKIRMISH");
            *multiplayer = practice;
        }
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

/* The music of the page that becomes current (OpenPage 0x45b88b,
   ClosePage 0x45b2e2): the main menu plays options.aud and restarts the
   eye and logo timers, a SCORE page plays score.aud, any other page in
   the menus stops the music. */
static void current_page_music(MenuSystem *menu, const char *name)
{
    if (strcmp(name, "MAINMENU") == 0) {
        menu->eyes_ms = menu->now_ms;
        menu->logo_ms = menu->now_ms;
        menu_request(menu, MENU_REQUEST_MUSIC, "options", 0);
    } else if (strncmp(name, "SCORE", 5) == 0) {
        menu_request(menu, MENU_REQUEST_MUSIC, "score", 0);
    } else if (menu_get_int(menu, "gGameState") == GAME_STATE_BRIEFING) {
        menu_request(menu, MENU_REQUEST_STOP_TRACK, NULL, 0);
    }
}

bool menu_open(MenuSystem *menu, const char *name)
{
    if (menu->page_count == MENU_PAGE_SLOTS) return false;
    /* 0x41dc02: LOADMISSION is the house selection while gUseCampaignSelection is set */
    if (strcmp(name, "LOADMISSION") == 0 && menu_get_int(menu, "gUseCampaignSelection") != 0) name = "HOUSESELECTION";
    char file[256];
    if (!page_file(menu, name, file, sizeof file)) {
        fprintf(stderr, "menu: unknown page %s\n", name);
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
    snprintf(page->name, sizeof page->name, "%s", name);
    page->opened_ms = menu->now_ms;
    page->runs_navigation = page_runs_navigation(name);
    page->over_game = menu->over_game;
    page->widgets = calloc((size_t)script.count + 1, sizeof *page->widgets);
    menu->pages[menu->page_count++] = page;    /* commands at load may need the page on the stack */
    for (int i = 0; i < script.count; i++) {
        const UiBlock *block = &script.blocks[i];
        if (block->keyword == UI_KEYWORD_BACKGROUND) {
            if (strcmp(block->name, "NONE") != 0 &&
                ui_image_load(menu->data_directory, block->name, active_matcher(menu), &page->background)) {
                page->has_background = true;
            }
            continue;
        }
        if (build_widget(menu, page, block, &page->widgets[page->widget_count])) page->widget_count++;
    }
    ui_script_free(&script);
    post_process_page(menu, page);
    if (strcmp(name, "GLOBE") == 0) globe_open(menu, page);
    compute_union(page);
    arm_transition(menu, page, true);
    menu_command_refresh(menu, page);
    /* the page's music (0x45b88b) is followed by src/main.c on every change of the top page */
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
   0x45b407): its music, its widgets enabled again, and a full refresh
   on its next update. */
static void page_uncovered(MenuSystem *menu, MenuPage *page)
{
    current_page_music(menu, page->name);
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
   top is current once (its music plays). */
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
        bool any = false;
        for (int i = 0; i < MENU_SAVE_SLOTS; i++) any |= menu->save_slots[i].used;
        if (!any) return "NO_SAVED_GAMES";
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

/* ---- events ---- */

static bool inside(const MenuWidget *widget, int x, int y)
{
    return x >= widget->x && x < widget->x + widget->width && y >= widget->y && y < widget->y + widget->height;
}

static MenuWidget *widget_at(MenuPage *page, int x, int y, MenuWidgetType type)
{
    for (int i = page->widget_count - 1; i >= 0; i--) {
        MenuWidget *widget = &page->widgets[i];
        if (widget->type == type && !widget->disabled && inside(widget, x, y)) return widget;
    }
    return NULL;
}

/* A click focuses one edit box: it gets the cursor at its end (0x41fb31). */
static void focus_edit(MenuPage *page, MenuWidget *target)
{
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *edit = &page->widgets[i];
        if (edit->type != WIDGET_EDITBOX) continue;
        bool gains = edit == target && !edit->focused;
        edit->focused = edit == target;
        if (gains) edit->cursor = (int)strlen(edit->text);
    }
}

/* The row height of a list box is the font's height (+0x779, rows = h / fh, 0x46e910). */
static int list_row_height(const MenuSystem *menu)
{
    return menu->hud->font->line_height;
}

static int list_visible_rows(const MenuSystem *menu, const MenuWidget *list)
{
    int rows = list->height / list_row_height(menu);
    return rows > 0 ? rows : 1;
}

int menu_list_visible_rows(const MenuSystem *menu, const MenuWidget *list)
{
    return list_visible_rows(menu, list);
}

static void value_bar_from_mouse(MenuSystem *menu, MenuPage *page, MenuWidget *bar, int x)
{
    int knob = bar->width / 5;
    int span = bar->width - knob;
    if (span <= 0 || bar->maximum <= bar->minimum) return;
    int relative = x - bar->x - knob / 2;
    if (relative < 0) relative = 0;
    if (relative > span) relative = span;
    int value = bar->minimum + (relative * (bar->maximum - bar->minimum) + span / 2) / span;
    value = bar->minimum + ((value - bar->minimum) / bar->step) * bar->step;
    if (value != bar->value) {
        bar->value = value;
        menu_command_value_changed(menu, page, bar);
    }
}

/* The slider thumb of a list box: the visible share of the rows, at least 12 px. */
static int list_thumb_height(const MenuSystem *menu, const MenuWidget *list)
{
    int rows = list_visible_rows(menu, list);
    int track = list->height - 32;
    int thumb = list->entry_count > rows ? track * rows / list->entry_count : track;
    return thumb < 12 ? 12 : thumb;
}

/* Dragging the thumb: the pointer's place on the track sets the first visible row. */
static void list_drag_thumb(const MenuSystem *menu, MenuWidget *list, int y)
{
    int rows = list_visible_rows(menu, list);
    int range = list->entry_count - rows;
    int track = list->height - 32;
    int thumb = list_thumb_height(menu, list);
    if (range <= 0 || track <= thumb) return;
    int position = y - (list->y + 16) - thumb / 2;
    if (position < 0) position = 0;
    if (position > track - thumb) position = track - thumb;
    list->top = (position * range + (track - thumb) / 2) / (track - thumb);
}

static void list_click(MenuSystem *menu, MenuPage *page, MenuWidget *list, int x, int y)
{
    int rows = list_visible_rows(menu, list);
    int arrow = 16;
    if (x >= list->x + list->width - arrow) {
        /* the scroll column: top arrow, bottom arrow, else the slider track (drag) */
        if (y < list->y + arrow) {
            if (list->top > 0) list->top--;
        } else if (y >= list->y + list->height - arrow) {
            if (list->top + rows < list->entry_count) list->top++;
        } else {
            list->pressed = true;
            list_drag_thumb(menu, list, y);
        }
        return;
    }
    int row = list->top + (y - list->y) / list_row_height(menu);
    if (row < 0 || row >= list->entry_count) return;
    list->selected = row + 1;
    menu_command_value_changed(menu, page, list);
}

static void mouse_down(MenuSystem *menu, MenuPage *page, int x, int y)
{
    MenuWidget *button = widget_at(page, x, y, WIDGET_BUTTON);
    if (button == NULL) button = widget_at(page, x, y, WIDGET_TOGGLE);
    if (button != NULL) {
        button->pressed = true;
        return;
    }
    MenuWidget *check = widget_at(page, x, y, WIDGET_CHECKBOX);
    if (check != NULL) {
        menu_execute(menu, page, check, false);
        return;
    }
    MenuWidget *multi = widget_at(page, x, y, WIDGET_MULTISTATE);
    if (multi != NULL) {
        menu_execute(menu, page, multi, false);
        return;
    }
    MenuWidget *edit = widget_at(page, x, y, WIDGET_EDITBOX);
    if (edit != NULL) {
        focus_edit(page, edit);
        return;
    }
    MenuWidget *list = widget_at(page, x, y, WIDGET_LISTBOX);
    if (list != NULL) {
        list_click(menu, page, list, x, y);
        return;
    }
    MenuWidget *bar = widget_at(page, x, y, WIDGET_VALUEBAR);
    if (bar != NULL) {
        bar->pressed = true;
        value_bar_from_mouse(menu, page, bar, x);
    }
}

static void mouse_up(MenuSystem *menu, MenuPage *page, int x, int y)
{
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *widget = &page->widgets[i];
        if (!widget->pressed) continue;
        widget->pressed = false;
        if ((widget->type == WIDGET_BUTTON || widget->type == WIDGET_TOGGLE) && inside(widget, x, y)) {
            menu_request(menu, MENU_REQUEST_SAMPLE, "BUTTON", 0);
            menu_execute(menu, page, widget, false);
            return;
        }
        if (widget->type == WIDGET_VALUEBAR) menu_execute(menu, page, widget, false);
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
    if (strcmp(page->name, "CREDITS") == 0) menu_navigate(menu, NAV_REMOVE, NULL, NULL, 0);
    return false;
}

/* Escape (0x424c50): the first button holding a BackMenu command runs. */
static void key_escape(MenuSystem *menu, MenuPage *page)
{
    if (special_page_key(menu, page)) return;
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *widget = &page->widgets[i];
        if (widget->type == WIDGET_BUTTON && has_command(widget, CMD_BACK_MENU)) {
            menu_execute(menu, page, widget, false);
            widget->pressed = false;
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
        if (input->pressed[KEY_LEFT] && edit->cursor > 0) edit->cursor--;
        if (input->pressed[KEY_RIGHT] && edit->cursor < length) edit->cursor++;
        if (input->pressed[KEY_BACKSPACE]) {
            edit_backspace(edit);
            menu_command_value_changed(menu, page, edit);
        }
        if (input->pressed[KEY_DELETE]) {
            edit_delete_at_cursor(edit);
            menu_command_value_changed(menu, page, edit);
        }
        for (const char *c = input->text; *c; c++) {
            if ((unsigned char)*c < 0x20 || (unsigned char)*c > 0x7f || !edit_accepts(edit, *c)) continue;
            edit_insert(menu, edit, *c);
            menu_command_value_changed(menu, page, edit);
        }
    }
    if (input->pressed[KEY_TAB] && !special_page_key(menu, page)) edit_cycle_focus(page);
}

void menu_animation_set_mode(MenuWidget *anim, int mode)
{
    if (anim->mode == (MenuAnimationMode)mode) return;
    anim->mode = (MenuAnimationMode)mode;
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
    if (anim->frame_count <= 0 || anim->mode == ANIM_STOPPED || anim->mode == ANIM_LOOP_TOGGLE_ONCE) return;
    unsigned interval = 1000u / (unsigned)anim->fps;
    if (menu->now_ms - anim->frame_time_ms < interval) return;
    anim->frame_time_ms = menu->now_ms;
    anim->hidden_until_step = false;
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
        /* 0x47575b: one pass, then stopped on the first frame */
        if (anim->frame + 1 < count) {
            anim->frame++;
        } else {
            menu_animation_set_mode(anim, ANIM_STOPPED);
            anim->frame = 0;
        }
        break;
    case ANIM_LOOP_BACKWARD_ONCE:
        /* 0x4757bf: one pass back, then stopped on the last frame */
        if (anim->frame - 1 >= 0) {
            anim->frame--;
        } else {
            menu_animation_set_mode(anim, ANIM_STOPPED);
            anim->frame = count - 1;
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
        break;
    }
}

/* The main menu's own motion (0x45a612): the eyes blink every five minutes and
   the logo shimmers every twenty seconds, each as one forward pass (mode 4). */
#define EYES_INTERVAL_MS 300000u
#define LOGO_INTERVAL_MS 20000u

/* SetMode(4) of a main-menu animation (0x45a62a): nothing while it still runs that mode. */
static void play_once(MenuPage *page, const char *name, unsigned now_ms)
{
    MenuWidget *anim = menu_find_widget(page, name);
    if (anim == NULL || anim->type != WIDGET_ANIMATION || anim->mode == ANIM_LOOP_FORWARD_ONCE) return;
    menu_animation_set_mode(anim, ANIM_LOOP_FORWARD_ONCE);
    anim->frame_time_ms = now_ms;
}

/* UpdatePages (0x45a5f1): in the menus, while the main menu is the
   current page, the eyes blink when 300 s have passed since their timer
   and the logo shimmers after 20 s; both timers restart whenever the main
   menu becomes current (current_page_music). */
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

/* The file of a MOVIE widget: text.uib maps its name to the stem; mve_lost
   takes the player's house letter (CMovie 0x475ab0). */
static const char *movie_stem(MenuSystem *menu, const char *name)
{
    char key[MENU_NAME_LENGTH];
    if (strcmp(name, "mve_lost") == 0) snprintf(key, sizeof key, "mve_lost%c", "AHO"[menu_get_int(menu, "gSideId") % 3]);
    else snprintf(key, sizeof key, "%s", name);
    int id = menu_text_id(menu, key);
    return id >= 0 ? menu_text(menu, id) : "";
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

/* A zeroed widget at the end of the page (the CInterface::Add* slot
   search); NULL when no memory is left. Earlier widget pointers of the
   page become invalid. */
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
    return widget;
}

MenuWidget *menu_add_animation(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                               const char *image, int fps)
{
    MenuWidget *anim = append_widget(page, WIDGET_ANIMATION, name, x, y, width, height);
    if (anim == NULL) return NULL;
    anim->image[0] = menu_page_image(menu, page, image);
    anim->image_count = 1;
    /* the frame width is the widget width (0x475361) */
    anim->frame_count = anim->image[0] != NULL && width > 0 ? anim->image[0]->width / width : 0;
    anim->fps = fps > 0 ? fps : 10;
    anim->mode = ANIM_STOPPED;
    anim->direction = 1;
    anim->frame_time_ms = menu->now_ms;      /* GetTickCount at construction (0x475481) */
    anim->hidden_until_step = true;
    compute_union(page);                     /* 0x420dfd..0x420e2c widen the page rectangle */
    return anim;
}

MenuWidget *menu_add_text_box(MenuSystem *menu, MenuPage *page, const MenuTextBoxSpec *spec)
{
    MenuWidget *box = append_widget(page, WIDGET_TEXTBOX, spec->name, spec->x, spec->y, spec->width, spec->height);
    if (box == NULL) return NULL;
    box->colour[0] = spec->background;
    box->colour[1] = spec->highlight;
    box->colour[2] = spec->lowlight;
    box->colour[3] = spec->font;
    box->align = spec->align;
    box->underline = spec->underline;
    if (spec->text_key != NULL) box->text_id = menu_text_id(menu, spec->text_key);
    if (spec->text != NULL) menu_widget_set_text(box, spec->text);
    compute_union(page);
    return box;
}

MenuWidget *menu_add_group_box(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                               MenuColour fill_colour, MenuColour border_colour, const char *image)
{
    MenuWidget *box = append_widget(page, WIDGET_GROUPBOX, name, x, y, width, height);
    if (box == NULL) return NULL;
    box->colour[0] = fill_colour;
    box->colour[1] = border_colour;
    box->image[0] = menu_page_image(menu, page, image);
    compute_union(page);
    return box;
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
    compute_union(page);
    return edit;
}

void menu_widget_add_command(MenuWidget *widget, const char *line)
{
    add_command(widget, line);
}

void menu_remove_widget(MenuPage *page, const char *name)
{
    remove_widget(page, name);
}

bool menu_set_background(MenuSystem *menu, MenuPage *page, const char *name)
{
    ui_image_free(&page->background);
    page->has_background = ui_image_load(menu->data_directory, name, active_matcher(menu), &page->background);
    compute_union(page);
    return page->has_background;
}

/* The mouse events of the page on top, each refused while the menus take no
   input (move 0x41fc35, down 0x41f98e, up 0x41f74e). The globe's click test
   follows the widgets' (0x41fbf6). */
static void mouse_events(MenuSystem *menu, MenuPage *page, const InputState *input)
{
    if (input->left_pressed && menu_input_allowed(menu)) {
        mouse_down(menu, page, input->mouse_x, input->mouse_y);
        /* 0x45a4ab: a press beside one of the in-game pages is remembered */
        if (closes_on_outside_click(page) && outside_page(page, input->mouse_x, input->mouse_y)) menu->pressed_outside = true;
        if (menu->globe != NULL && strcmp(page->name, "GLOBE") == 0) globe_mouse_down(menu, input->mouse_x, input->mouse_y);
    }
    if (input->left_released && menu_input_allowed(menu)) {
        mouse_up(menu, page, input->mouse_x, input->mouse_y);
        /* 0x45a3db: released beside the page after such a press, QuitMenu replaces any queued command */
        if (menu->pressed_outside && closes_on_outside_click(page) && outside_page(page, input->mouse_x, input->mouse_y)) {
            menu_navigate(menu, NAV_QUIT, "", NULL, 0);
        }
    }
    if (input->right_released) menu->pressed_outside = false;    /* 0x45a4f0 */
}

void menu_update(MenuSystem *menu, const InputState *input, unsigned now_ms)
{
    bool pointer_moved = input->mouse_x != menu->mouse_x || input->mouse_y != menu->mouse_y;
    menu->now_ms = now_ms;
    menu->mouse_x = input->mouse_x;
    menu->mouse_y = input->mouse_y;
    /* 0x45a588: a running transition takes the whole update */
    if (menu->transition.active) {
        bool allowed = !menu->over_game && menu_get_int(menu, "gGameState") != GAME_STATE_MAIN_LOOP;
        if (transition_step(&menu->transition, now_ms, allowed)) return;
        menu_set_input_enabled(menu, true);    /* the transition ended (0x45a9e0) */
    }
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
    if (page == NULL) return;
    /* CInterface::Draw (0x424685): the credits page on top keeps the input off */
    if (strcmp(page->name, "CREDITS") == 0) menu_set_input_enabled(menu, false);
    bool move_accepted = !pointer_moved || menu_input_allowed(menu);
    /* a movie page asks the application to play its film and waits for it */
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *widget = &page->widgets[i];
        if (widget->type == WIDGET_MOVIE && !widget->finished) {
            if (!widget->movie_requested) {
                widget->movie_requested = true;
                menu_request(menu, MENU_REQUEST_MOVIE, movie_stem(menu, widget->name), 0);
            }
            return;
        }
        (void)0;
        if (widget->type == WIDGET_BUTTON) {
            if (move_accepted) widget->hover = inside(widget, input->mouse_x, input->mouse_y) && !widget->disabled;
            if (widget->forced_down && now_ms - widget->frame_time_ms > BUTTON_HOLD_MS) {
                widget->forced_down = false;  /* ForceButtonDown's look ends (0x46db22) */
                widget->frame_time_ms = 0;
            }
        }
    }
    for (int p = 0; p < menu->page_count; p++) {
        for (int i = 0; i < menu->pages[p]->widget_count; i++) {
            if (menu->pages[p]->widgets[i].type == WIDGET_ANIMATION) advance_animation(menu, &menu->pages[p]->widgets[i]);
        }
    }
    mouse_events(menu, page, input);
    if (input->left_held) {
        for (int i = 0; i < page->widget_count; i++) {
            MenuWidget *widget = &page->widgets[i];
            if (widget->type == WIDGET_VALUEBAR && widget->pressed) value_bar_from_mouse(menu, page, widget, input->mouse_x);
            if (widget->type == WIDGET_LISTBOX && widget->pressed) list_drag_thumb(menu, widget, input->mouse_y);
        }
    }
    if (input->pressed[KEY_ESCAPE]) key_escape(menu, page);
    if (input->pressed[KEY_RETURN]) key_return(menu, page);
    key_text(menu, page, input);
    if (menu->score != NULL) score_update(menu, page, input);
    /* 0x414520 runs from the globe page's draw while it is on top (0x424a75) */
    if (menu->globe != NULL && strcmp(page->name, "GLOBE") == 0) globe_update(menu, page);
}

/* ---- drawing ---- */

/* Text boxes wider than their box are split at spaces or the 0xac break
   character into successive lines (the split-line text boxes of 0x4205d0). */
static int wrap_text(const Font *font, const uint8_t *map, const char *text, int width, char lines[][MENU_STRING_LENGTH], int capacity)
{
    int count = 0;
    const char *p = text;
    while (*p && count < capacity) {
        while (*p == ' ') p++;
        const char *line_end = p;
        const char *last_break = NULL;
        char candidate[MENU_STRING_LENGTH];
        for (const char *q = p; ; q++) {
            if (*q == 0 || *q == ' ' || (unsigned char)*q == 0xac) {
                snprintf(candidate, sizeof candidate, "%.*s", (int)(q - p), p);
                if (font_string_width(font, map, candidate) <= width || last_break == NULL) {
                    last_break = q;
                    line_end = q;
                } else {
                    break;
                }
                if (*q == 0 || (unsigned char)*q == 0xac) break;
            }
        }
        snprintf(lines[count++], MENU_STRING_LENGTH, "%.*s", (int)(line_end - p), p);
        p = line_end;
        if ((unsigned char)*p == 0xac) p++;
    }
    return count;
}

void menu_draw_text_in_box(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height,
                           const char *text, MenuColour colour, MenuTextAlign align, bool underline, MenuColour underline_colour)
{
    if (colour == COLOUR_NONE || text == NULL || text[0] == 0) return;
    const Font *font = menu->hud->font;
    char lines[24][MENU_STRING_LENGTH];
    int count = wrap_text(font, menu->hud->font_map, text, width > 0 ? width : SCREEN_WIDTH, lines, 24);
    int line_height = font->line_height > 0 ? font->line_height : 10;
    int top = y + (height - line_height) / 2;
    if (count > 1) top = y + 1;
    for (int i = 0; i < count; i++) {
        int text_width = font_string_width(font, menu->hud->font_map, lines[i]);
        int left = x;
        if (align == TEXT_CENTRE) left = x + (width - text_width) / 2;
        if (align == TEXT_RIGHT) left = x + width - text_width;
        hud_draw_text(buffer, menu->hud, left, top + i * line_height, lines[i], (uint8_t)colour);
        if (underline) {
            MenuColour line_colour = underline_colour != COLOUR_NONE ? underline_colour : colour;
            /* 0x473ed0: the underline runs one pixel below the text cell */
            framebuffer_hline(buffer, &SCREEN_CLIP, left, top + i * line_height + line_height, text_width, (uint8_t)line_colour);
        }
    }
}

void menu_draw_text_line(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height,
                         const char *text, MenuColour colour, MenuTextAlign align)
{
    if (colour == COLOUR_NONE || text == NULL || text[0] == 0) return;
    const Font *font = menu->hud->font;
    int line_height = font->line_height > 0 ? font->line_height : 10;
    int text_width = font_string_width(font, menu->hud->font_map, text);
    int left = x;
    if (align == TEXT_CENTRE) left = x + (width - text_width) / 2;
    if (align == TEXT_RIGHT) left = x + width - text_width;
    hud_draw_text(buffer, menu->hud, left, y + (height - line_height) / 2, text, (uint8_t)colour);
}

void menu_list_add_wrapped(MenuSystem *menu, MenuWidget *list, const char *text, MenuColour colour)
{
    char lines[64][MENU_STRING_LENGTH];
    int count = wrap_text(menu->hud->font, menu->hud->font_map, text, list->width - LIST_TEXT_MARGIN, lines, 64);
    if (count == 0) menu_list_add(list, "", colour);
    for (int i = 0; i < count; i++) menu_list_add(list, lines[i], colour);
}

static void fill(Framebuffer *buffer, int x, int y, int w, int h, MenuColour colour)
{
    if (colour != COLOUR_NONE) framebuffer_fill(buffer, &SCREEN_CLIP, x, y, w, h, (uint8_t)colour);
}

static void bevel(Framebuffer *buffer, int x, int y, int w, int h, MenuColour hi, MenuColour lo)
{
    if (hi != COLOUR_NONE) {
        framebuffer_hline(buffer, &SCREEN_CLIP, x, y, w, (uint8_t)hi);
        framebuffer_vline(buffer, &SCREEN_CLIP, x, y, h, (uint8_t)hi);
    }
    if (lo != COLOUR_NONE) {
        framebuffer_hline(buffer, &SCREEN_CLIP, x, y + h - 1, w, (uint8_t)lo);
        framebuffer_vline(buffer, &SCREEN_CLIP, x + w - 1, y, h, (uint8_t)lo);
    }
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

static void blit(Framebuffer *buffer, const UiImage *image, int x, int y)
{
    menu_blit_image(buffer, &SCREEN_CLIP, image, x, y, false);
}

static const char *widget_text(MenuSystem *menu, const MenuWidget *widget)
{
    return widget->has_text_override ? widget->text : menu_text(menu, widget->text_id);
}

/* CButton::Draw (0x46dae0): the down look while the button is pressed
   with the pointer inside it (+0x79c, kept by the mouse move 0x46da60) or
   forced down (+0x7ad); a pressed picture moves its text one pixel down
   unless both pictures are the same. */
static void draw_button(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    bool down = (w->pressed && w->hover) || w->forced_down || (w->type == WIDGET_TOGGLE && w->toggle_state);
    /* 0x46dc78: down without a down picture is the bevel box, even over an up picture */
    const UiImage *image = down ? w->image[1] : w->image[0];
    int text_shift = 0;
    if (image != NULL) {
        blit(buffer, image, w->x, w->y);
        if (down && w->command_count != 0 && w->image[1] != w->image[0]) text_shift = 1;
    } else {
        fill(buffer, w->x, w->y, w->width, w->height, down ? w->colour[3] : w->colour[2]);
        bevel(buffer, w->x, w->y, w->width, w->height, down ? w->colour[1] : w->colour[0], down ? w->colour[0] : w->colour[1]);
    }
    MenuColour font = down ? w->colour[5] : w->colour[4];
    if (w->disabled) font = w->colour[5];
    menu_draw_text_line(menu, buffer, w->x, w->y + text_shift, w->width, w->height, widget_text(menu, w), font, TEXT_CENTRE);
}

static void draw_textbox(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    /* CTextBox::Draw (0x473ed0): an opaque box has its lowlight edge on the
       top-left; left and right text sit 5 pixels in */
    fill(buffer, w->x, w->y, w->width, w->height, w->colour[0]);
    if (w->colour[0] != COLOUR_NONE) bevel(buffer, w->x, w->y, w->width, w->height, w->colour[2], w->colour[1]);
    int inset = w->align == TEXT_CENTRE ? 0 : 5;
    menu_draw_text_in_box(menu, buffer, w->x + inset, w->y, w->width - 2 * inset, w->height, widget_text(menu, w),
                          w->colour[3], w->align, w->underline && w->colour[0] == COLOUR_NONE, w->colour[1]);
}

static void draw_listbox(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    fill(buffer, w->x, w->y, w->width, w->height, w->colour[0]);
    if (w->colour[2] != COLOUR_NONE) bevel(buffer, w->x, w->y, w->width, w->height, w->colour[2], w->colour[2]);
    int row_height = list_row_height(menu);
    int rows = list_visible_rows(menu, w);
    bool scroll_column = w->height >= 36 && !w->cropped;     /* 0x470ac0: the bar needs 36 pixels */
    int row_width = w->width - (scroll_column ? 16 : 0);
    for (int r = 0; r < rows; r++) {
        int index = w->top + r;
        if (index >= w->entry_count) break;
        int y = w->y + r * row_height;
        if (w->empty_slot && index == 0) {
            /* 0x470d2b: the empty slot shows the EmptySlot text 5 pixels in;
               it is highlighted only on an opaque list */
            if (w->selected == 1 && !w->no_highlight && w->colour[0] != COLOUR_NONE) {
                fill(buffer, w->x, y, row_width, row_height, w->colour[3]);
            }
            hud_draw_text(buffer, menu->hud, w->x + 5, y, menu_text(menu, menu_text_id(menu, "EmptySlot")),
                          (uint8_t)w->colour[1]);
            continue;
        }
        /* 0x470e1d, 0x471b0f: the selected row filled over its whole width, the text 2 pixels in */
        if (index + 1 == w->selected && !w->no_highlight) fill(buffer, w->x, y, row_width, row_height, w->colour[3]);
        MenuColour colour = w->entry_colours[index] != COLOUR_NONE ? w->entry_colours[index] : w->colour[1];
        hud_draw_text(buffer, menu->hud, w->x + 2, y, w->entries[index], (uint8_t)colour);
    }
    if (!scroll_column) return;
    /* the scroll column: arrows and the slider */
    int column_x = w->x + w->width - 16;
    if (w->image[2] != NULL) blit(buffer, w->image[2], column_x, w->y);
    else fill(buffer, column_x, w->y, 16, 16, w->colour[6]);
    if (w->image[4] != NULL) blit(buffer, w->image[4], column_x, w->y + w->height - 16);
    else fill(buffer, column_x, w->y + w->height - 16, 16, 16, w->colour[6]);
    /* the slider: a thumb sized by the visible share of the rows, the bar picture
       clipped to it like the value bar knob; the track keeps the button colours */
    int track = w->height - 32;
    if (track > 0) {
        bevel(buffer, column_x, w->y + 16, 16, track, w->colour[5], w->colour[4]);
        int thumb = list_thumb_height(menu, w);
        int range = w->entry_count > rows ? w->entry_count - rows : 0;
        int offset = range > 0 ? (track - thumb) * w->top / range : 0;
        ClipRect thumb_clip = {column_x, w->y + 16 + offset, column_x + 16, w->y + 16 + offset + thumb};
        if (w->image[1] != NULL) {
            menu_blit_image(buffer, &thumb_clip, w->image[1], column_x, w->y + 16 + offset, false);
        } else {
            fill(buffer, column_x, w->y + 16 + offset, 16, thumb, w->colour[6]);
        }
    }
}

/* CCheckBox::Draw (0x4731b0): the checked / unchecked picture, else a box
   filled with the on colour and framed with the border colour when checked,
   plain off colour when not (0x415780 fills, then draws the top-left and
   bottom-right edges); the text (EnterText) is centred, in the on colour
   when checked and the border colour when not. */
static void draw_checkbox(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    const UiImage *image = w->checked ? w->image[0] : w->image[1];
    if (image != NULL) {
        blit(buffer, image, w->x, w->y);
    } else if (w->checked) {
        fill(buffer, w->x, w->y, w->width, w->height, w->colour[1]);
        bevel(buffer, w->x, w->y, w->width, w->height, w->colour[0], w->colour[0]);
    } else {
        fill(buffer, w->x, w->y, w->width, w->height, w->colour[2]);
    }
    MenuColour text_colour = w->checked ? w->colour[1] : w->colour[0];
    menu_draw_text_line(menu, buffer, w->x, w->y, w->width, w->height, widget_text(menu, w), text_colour, TEXT_CENTRE);
}

static void draw_multistate(Framebuffer *buffer, const MenuWidget *w)
{
    int state = w->state < 10 ? w->state : 0;
    if (w->image[state] != NULL) {
        blit(buffer, w->image[state], w->x, w->y);
        return;
    }
    fill(buffer, w->x, w->y, w->width, w->height, w->colour[1 + (state < 7 ? state : 6)]);
    bevel(buffer, w->x, w->y, w->width, w->height, w->colour[0], w->colour[0]);    /* 0x473525 */
}

/* CEditBox::Draw (0x473950): the box filled with the bar colour and edged
   with the cursor colour (0x415780), the text in the font colour 5 pixels
   in, and for the focused box a steady 2-pixel underline in the font
   colour under the character at the cursor (the space width at the end). */
static void draw_editbox(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    fill(buffer, w->x, w->y, w->width, w->height, w->colour[0]);
    bevel(buffer, w->x, w->y, w->width, w->height, w->colour[1], w->colour[1]);
    const Font *font = menu->hud->font;
    int top = w->y + (w->height - font->line_height) / 2;
    if (w->colour[2] == COLOUR_NONE) return;
    hud_draw_text(buffer, menu->hud, w->x + 5, top, w->text, (uint8_t)w->colour[2]);
    if (!w->focused) return;
    int length = (int)strlen(w->text);
    int cursor = w->cursor < length ? w->cursor : length;
    char prefix[MENU_STRING_LENGTH];
    snprintf(prefix, sizeof prefix, "%.*s", cursor, w->text);
    int cursor_x = w->x + 5 + font_string_width(font, menu->hud->font_map, prefix);
    int cursor_width = font->space_advance;
    unsigned char under = (unsigned char)w->text[cursor];
    if (under != 0 && under != ' ') {
        const Glyph *glyph = font_glyph(font, menu->hud->font_map, under);
        if (glyph != NULL) cursor_width = glyph->width + font->spacing;
    }
    int cursor_y = top + font->line_height - 3;
    framebuffer_hline(buffer, &SCREEN_CLIP, cursor_x, cursor_y, cursor_width, (uint8_t)w->colour[2]);
    framebuffer_hline(buffer, &SCREEN_CLIP, cursor_x, cursor_y - 1, cursor_width, (uint8_t)w->colour[2]);
}

static void draw_valuebar(MenuSystem *menu, Framebuffer *buffer, const MenuWidget *w)
{
    if (w->image[0] != NULL) blit(buffer, w->image[0], w->x, w->y);
    else {
        fill(buffer, w->x, w->y, w->width, w->height, w->colour[0]);
        bevel(buffer, w->x, w->y, w->width, w->height, w->colour[2], w->colour[3]);
    }
    /* the knob is width / 5 wide (0x4743f0); the bar picture is blitted with the
       knob rectangle as its clip (0x4750d1), so only its left part shows, moving */
    if (w->maximum == 0) return;      /* 0x474f70: no thumb and no number */
    int range = w->maximum - w->minimum;
    int knob = w->width / 5;
    int offset = range > 0 ? (w->width - knob) * (w->value - w->minimum) / range : 0;
    if (w->image[1] != NULL) {
        ClipRect knob_clip = {w->x + offset, w->y, w->x + offset + knob, w->y + w->height};
        menu_blit_image(buffer, &knob_clip, w->image[1], w->x + offset, w->y, false);
    } else {
        fill(buffer, w->x + offset, w->y, knob, w->height, w->colour[1]);
        bevel(buffer, w->x + offset, w->y, knob, w->height, w->colour[2], w->colour[3]);
    }
    if (w->shows_number) {
        char number[16];
        snprintf(number, sizeof number, "%d", w->value);
        /* 0x47516e: a 40-pixel box right of the bar, the number 3 pixels in at its top */
        int box_x = w->x + w->width + 1;
        fill(buffer, box_x, w->y, 0x28, w->height, w->colour[5]);
        if (w->colour[4] != COLOUR_NONE) hud_draw_text(buffer, menu->hud, box_x + 3, w->y, number, (uint8_t)w->colour[4]);
    }
}

static void draw_animation(Framebuffer *buffer, const MenuWidget *w)
{
    const UiImage *strip = w->image[0];
    if (strip == NULL || w->frame_count <= 0 || w->hidden_until_step) return;
    int frame = w->frame < w->frame_count ? w->frame : 0;
    /* one frame of the strip: the whole strip shifted left, clipped to the widget */
    ClipRect frame_clip = {w->x, w->y, w->x + w->width, w->y + w->height};
    if (frame_clip.left < 0) frame_clip.left = 0;
    if (frame_clip.top < 0) frame_clip.top = 0;
    if (frame_clip.right > SCREEN_WIDTH) frame_clip.right = SCREEN_WIDTH;
    if (frame_clip.bottom > SCREEN_HEIGHT) frame_clip.bottom = SCREEN_HEIGHT;
    menu_blit_image(buffer, &frame_clip, strip, w->x - frame * w->width, w->y, false);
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
        menu_blit_image(buffer, &SCREEN_CLIP, &page->background, 0, 0, true);
    }
    /* CInterface::Draw (0x424630) draws by kind, not script order: group boxes,
       buttons, toggles, list boxes, check boxes, multistate boxes, edit boxes,
       text boxes, value bars, animations, the movie */
    static const MenuWidgetType ORDER[] = {WIDGET_GROUPBOX, WIDGET_BUTTON, WIDGET_TOGGLE, WIDGET_LISTBOX, WIDGET_CHECKBOX,
                                           WIDGET_MULTISTATE, WIDGET_EDITBOX, WIDGET_TEXTBOX, WIDGET_VALUEBAR,
                                           WIDGET_ANIMATION, WIDGET_MOVIE};
    for (size_t pass = 0; pass < sizeof ORDER / sizeof ORDER[0]; pass++) {
        for (int i = 0; i < page->widget_count; i++) {
            const MenuWidget *w = &page->widgets[i];
            if (w->type != ORDER[pass]) continue;
            switch (w->type) {
            case WIDGET_GROUPBOX:
                if (w->image[0] != NULL) blit(buffer, w->image[0], w->x, w->y);
                else {
                    fill(buffer, w->x, w->y, w->width, w->height, w->colour[0]);
                    bevel(buffer, w->x, w->y, w->width, w->height, w->colour[1], w->colour[1]);
                }
                break;
            case WIDGET_BUTTON: case WIDGET_TOGGLE: draw_button(menu, buffer, w); break;
            case WIDGET_LISTBOX: draw_listbox(menu, buffer, w); break;
            case WIDGET_CHECKBOX: draw_checkbox(menu, buffer, w); break;
            case WIDGET_MULTISTATE: draw_multistate(buffer, w); break;
            case WIDGET_EDITBOX: draw_editbox(menu, buffer, w); break;
            case WIDGET_TEXTBOX: draw_textbox(menu, buffer, w); break;
            case WIDGET_VALUEBAR: draw_valuebar(menu, buffer, w); break;
            case WIDGET_ANIMATION: draw_animation(buffer, w); break;
            case WIDGET_MOVIE: fill(buffer, w->x, w->y, w->width, w->height, 0); break;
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
