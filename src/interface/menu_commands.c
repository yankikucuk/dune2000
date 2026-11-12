/* Script commands (spec 11.3): the name table and the handlers that the
   shipped single-player pages use. Network and lobby commands are listed
   so their lines parse, but they do nothing (network play is deferred). */
#include "interface/menu_commands.h"
#include "core/text.h"

#include "data/file_bytes.h"
#include "interface/globe.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


typedef struct CommandName {
    const char *name;
    int id;
    bool immediate;
} CommandName;

/* The 229-entry table reduced to the names the shipped scripts use; ids are the original ones. */
static const CommandName COMMANDS[] = {
    {"SetLanguageTo", CMD_SET_LANGUAGE_TO, false}, {"RetryCDInDrive", CMD_RETRY_CD, false},
    {"NoCDSoQuit", CMD_NO_CD_SO_QUIT, false}, {"CheckForCD", CMD_CHECK_FOR_CD, false}, {"InsertCD", CMD_INSERT_CD, false},
    {"LeftGame", CMD_LEFT_GAME, false}, {"AbortGame", CMD_ABORT_GAME, false},
    {"Dune2000CdCheck", CMD_DUNE2000_CD_CHECK, false}, {"DisplayNetMessage", CMD_DISPLAY_NET_MESSAGE, false},
    {"SetEditFocus", CMD_SET_EDIT_FOCUS, false}, {"DisableThis", CMD_DISABLE_THIS, false},
    {"RedrawEachTime", CMD_REDRAW_EACH_TIME, true}, {"GrabBgdEachTime", CMD_GRAB_BGD_EACH_TIME, true},
    {"EnterText", CMD_ENTER_TEXT, true}, {"AddStringInList", CMD_ADD_STRING_IN_LIST, false},
    {"RemoveStringInList", CMD_REMOVE_STRING_IN_LIST, false}, {"SetStringInTextBox", CMD_SET_STRING_IN_TEXTBOX, false},
    {"SetIfOn", CMD_SET_IF_ON, false}, {"SetIfOff", CMD_SET_IF_OFF, false}, {"SetOnIf", CMD_SET_ON_IF, false},
    {"SetOffIf", CMD_SET_OFF_IF, false}, {"ResetDDraw", CMD_RESET_DDRAW, false},
    {"SetAnimationState", CMD_SET_ANIMATION_STATE, false}, {"JumpIfSelected", CMD_JUMP_IF_SELECTED, false},
    {"GetComPorts", CMD_GET_COM_PORTS, true}, {"CreateProcess", CMD_CREATE_PROCESS, false},
    {"EditBoxEmpty", CMD_EDIT_BOX_EMPTY, false}, {"ForceButtonDown", CMD_FORCE_BUTTON_DOWN, false},
    {"GetMapList", CMD_GET_MAP_LIST, true}, {"GetMapFromList", CMD_GET_MAP_FROM_LIST, false},
    {"StaySelected", CMD_STAY_SELECTED, false}, {"StaySelectedSpecial", CMD_STAY_SELECTED_SPECIAL, false},
    {"StartGame", CMD_START_GAME, false}, {"CopyUserToEditBoxes", CMD_COPY_USER_TO_EDIT_BOXES, false},
    {"PreviousMission", CMD_PREVIOUS_MISSION, false}, {"NextMission", CMD_NEXT_MISSION, false},
    {"SendUIMsgToAll", CMD_SEND_UI_MSG_TO_ALL, false},
    {"RefreshValueS1", CMD_REFRESH_VALUE_S1, false}, {"RefreshValueS2", CMD_REFRESH_VALUE_S2, false},
    {"RefreshValueS4", CMD_REFRESH_VALUE_S4, false}, {"RefreshValueU1", CMD_REFRESH_VALUE_U1, false},
    {"RefreshValueU2", CMD_REFRESH_VALUE_U2, false}, {"RefreshValueU4", CMD_REFRESH_VALUE_U4, false},
    {"RefreshValueBF", CMD_REFRESH_VALUE_BF, false}, {"RefreshValueCH", CMD_REFRESH_VALUE_CH, false},
    {"GetValueS1MaxInit", CMD_GET_VALUE_S1_MAX_INIT, true}, {"GetValueS2MaxInit", CMD_GET_VALUE_S2_MAX_INIT, true},
    {"GetValueS4MaxInit", CMD_GET_VALUE_S4_MAX_INIT, true}, {"GetValueU1MaxInit", CMD_GET_VALUE_U1_MAX_INIT, true},
    {"GetValueU2MaxInit", CMD_GET_VALUE_U2_MAX_INIT, true}, {"GetValueU4MaxInit", CMD_GET_VALUE_U4_MAX_INIT, true},
    {"GetValueS1Init", CMD_GET_VALUE_S1_INIT, true}, {"GetValueS2Init", CMD_GET_VALUE_S2_INIT, true},
    {"GetValueS4Init", CMD_GET_VALUE_S4_INIT, true}, {"GetValueU1Init", CMD_GET_VALUE_U1_INIT, true},
    {"GetValueU2Init", CMD_GET_VALUE_U2_INIT, true}, {"GetValueU4Init", CMD_GET_VALUE_U4_INIT, true},
    {"GetValueBFInit", CMD_GET_VALUE_BF_INIT, true}, {"GetValueECInit", CMD_GET_VALUE_EC_INIT, true},
    {"GetStringInit", CMD_GET_STRING_INIT, true},
    {"CheckIfValueS1Init", CMD_CHECK_IF_VALUE_S1_INIT, true}, {"CheckIfValueS2Init", CMD_CHECK_IF_VALUE_S2_INIT, true},
    {"CheckIfValueS4Init", CMD_CHECK_IF_VALUE_S4_INIT, true}, {"CheckIfValueU1Init", CMD_CHECK_IF_VALUE_U1_INIT, true},
    {"CheckIfValueU2Init", CMD_CHECK_IF_VALUE_U2_INIT, true}, {"CheckIfValueU4Init", CMD_CHECK_IF_VALUE_U4_INIT, true},
    {"CheckIfValueBFInit", CMD_CHECK_IF_VALUE_BF_INIT, true}, {"CheckIfValueECInit", CMD_CHECK_IF_VALUE_EC_INIT, true},
    {"CheckIfValueS1", CMD_CHECK_IF_VALUE_S1, false}, {"CheckIfValueS2", CMD_CHECK_IF_VALUE_S2, false},
    {"CheckIfValueS4", CMD_CHECK_IF_VALUE_S4, false}, {"CheckIfValueU1", CMD_CHECK_IF_VALUE_U1, false},
    {"CheckIfValueU2", CMD_CHECK_IF_VALUE_U2, false}, {"CheckIfValueU4", CMD_CHECK_IF_VALUE_U4, false},
    {"CheckIfValueBF", CMD_CHECK_IF_VALUE_BF, false}, {"CheckIfValueEC", CMD_CHECK_IF_VALUE_EC, false},
    {"UnCheck", CMD_UNCHECK, false}, {"Check", CMD_CHECK, false},
    {"GetStringIfValueS1Init", CMD_GET_STRING_IF_VALUE_S1_INIT, true}, {"GetStringIfValueS2Init", CMD_GET_STRING_IF_VALUE_S2_INIT, true},
    {"GetStringIfValueS4Init", CMD_GET_STRING_IF_VALUE_S4_INIT, true}, {"GetStringIfValueU1Init", CMD_GET_STRING_IF_VALUE_U1_INIT, true},
    {"GetStringIfValueU2Init", CMD_GET_STRING_IF_VALUE_U2_INIT, true}, {"GetStringIfValueU4Init", CMD_GET_STRING_IF_VALUE_U4_INIT, true},
    {"GetStringIfValueBFInit", CMD_GET_STRING_IF_VALUE_BF_INIT, true}, {"GetStringIfValueECInit", CMD_GET_STRING_IF_VALUE_EC_INIT, true},
    {"SetValueS1AtEnd", CMD_SET_VALUE_S1_AT_END, false}, {"SetValueS2AtEnd", CMD_SET_VALUE_S2_AT_END, false},
    {"SetValueS4AtEnd", CMD_SET_VALUE_S4_AT_END, false}, {"SetValueU1AtEnd", CMD_SET_VALUE_U1_AT_END, false},
    {"SetValueU2AtEnd", CMD_SET_VALUE_U2_AT_END, false}, {"SetValueU4AtEnd", CMD_SET_VALUE_U4_AT_END, false},
    {"SetValueBFAtEnd", CMD_SET_VALUE_BF_AT_END, false}, {"SetStringAtEnd", CMD_SET_STRING_AT_END, false},
    {"SetValueS1Special", CMD_SET_VALUE_S1_SPECIAL, false}, {"SetValueS1SpecialFrom", CMD_SET_VALUE_S1_SPECIAL_FROM, false},
    {"SetValueS2Special", CMD_SET_VALUE_S2_SPECIAL, false}, {"SetValueS2SpecialFrom", CMD_SET_VALUE_S2_SPECIAL_FROM, false},
    {"SetValueS4Special", CMD_SET_VALUE_S4_SPECIAL, false}, {"SetValueS4SpecialFrom", CMD_SET_VALUE_S4_SPECIAL_FROM, false},
    {"SetValueU1Special", CMD_SET_VALUE_U1_SPECIAL, false}, {"SetValueU1SpecialFrom", CMD_SET_VALUE_U1_SPECIAL_FROM, false},
    {"SetValueU2Special", CMD_SET_VALUE_U2_SPECIAL, false}, {"SetValueU2SpecialFrom", CMD_SET_VALUE_U2_SPECIAL_FROM, false},
    {"SetValueU4Special", CMD_SET_VALUE_U4_SPECIAL, false}, {"SetValueU4SpecialFrom", CMD_SET_VALUE_U4_SPECIAL_FROM, false},
    {"SetFromUIStringSpecial", CMD_SET_FROM_UI_STRING_SPECIAL, false},
    {"SetValueS1To", CMD_SET_VALUE_S1_TO, false}, {"SetValueS2To", CMD_SET_VALUE_S2_TO, false},
    {"SetValueS4To", CMD_SET_VALUE_S4_TO, false}, {"SetValueU1To", CMD_SET_VALUE_U1_TO, false},
    {"SetValueU2To", CMD_SET_VALUE_U2_TO, false}, {"SetValueU4To", CMD_SET_VALUE_U4_TO, false},
    {"SetValueBFTo", CMD_SET_VALUE_BF_TO, false}, {"SetValueECTo", CMD_SET_VALUE_EC_TO, false},
    {"SetStringTo", CMD_SET_STRING_TO, false},
    {"SetFromUIValueS1To", CMD_SET_FROM_UI_VALUE_S1_TO, false}, {"SetFromUIValueS2To", CMD_SET_FROM_UI_VALUE_S2_TO, false},
    {"SetFromUIValueS4To", CMD_SET_FROM_UI_VALUE_S4_TO, false}, {"SetFromUIValueU1To", CMD_SET_FROM_UI_VALUE_U1_TO, false},
    {"SetFromUIValueU2To", CMD_SET_FROM_UI_VALUE_U2_TO, false}, {"SetFromUIValueU4To", CMD_SET_FROM_UI_VALUE_U4_TO, false},
    {"SetFromUIBFValueTo", CMD_SET_FROM_UI_BF_VALUE_TO, false}, {"SetFromUIECValueTo", CMD_SET_FROM_UI_EC_VALUE_TO, false},
    {"SetFromUIStringTo", CMD_SET_FROM_UI_STRING_TO, false},
    {"NoSpaces", CMD_NO_SPACES, true}, {"NoLetters", CMD_NO_LETTERS, true}, {"NoNumbers", CMD_NO_NUMBERS, true},
    {"NoOtherChars", CMD_NO_OTHER_CHARS, true}, {"MaxCharacters", CMD_MAX_CHARACTERS, true},
    {"NoHighlight", CMD_NO_HIGHLIGHT, true}, {"EnterActions", CMD_ENTER_ACTIONS, true},
    {"ParseEndCommands", CMD_PARSE_END_COMMANDS, false},
    {"UISaveGame", CMD_UI_SAVE_GAME, false}, {"UICheckSaveGame", CMD_UI_CHECK_SAVE_GAME, false},
    {"LoadMission", CMD_LOAD_MISSION, false}, {"UILoadGame", CMD_UI_LOAD_GAME, false},
    {"GetGameSaves", CMD_GET_GAME_SAVES, true}, {"ParseEditBox", CMD_PARSE_EDIT_BOX, false},
    {"CopyToEditBox", CMD_COPY_TO_EDIT_BOX, false}, {"CopyToEditBox_All", CMD_COPY_TO_EDIT_BOX_ALL, false},
    {"DeleteGame", CMD_DELETE_GAME, false}, {"LoadSavedGame", CMD_LOAD_SAVED_GAME, false},
    {"PlaySample", CMD_PLAY_SAMPLE, false}, {"PlayCDTrack", CMD_PLAY_CD_TRACK, false},
    {"StopCDTrack", CMD_STOP_CD_TRACK, false}, {"GetCDTracks", CMD_GET_CD_TRACKS, true},
    {"GetToggleStatus", CMD_GET_TOGGLE_STATUS, false}, {"ResetToggleButton", CMD_RESET_TOGGLE_BUTTON, false},
    {"LoadGfxIfValueU1Is", CMD_LOAD_GFX_IF_VALUE_U1_IS, true}, {"RestartGame", CMD_RESTART_GAME, false},
    {"QuitMenu", CMD_QUIT_MENU, false}, {"BackMenuAndJumpTo", CMD_BACK_MENU_AND_JUMP_TO, false},
    {"BackMenu", CMD_BACK_MENU, false}, {"GoBackMenu", CMD_GO_BACK_MENU, false},
    {"GoBackMenuAndJumpTo", CMD_GO_BACK_MENU_AND_JUMP_TO, false}, {"JumpToMenu", CMD_JUMP_TO_MENU, false},
    {"QuitAndJumpToMenu", CMD_QUIT_AND_JUMP_TO_MENU, false}, {"RemoveMenu", CMD_REMOVE_MENU, false},
    {"BackTo", CMD_BACK_TO, false}, {"BackToAndJumpTo", CMD_BACK_TO_AND_JUMP_TO, false},
    /* network and lobby commands: parsed, never acted on (chapter 12 deferred) */
    {"JoinFindGame", 28, false}, {"WigNetError", 43, false}, {"StartRegisterProg", 44, false},
    {"ConnectToWWChat", 45, false}, {"EnterLobby", 46, true}, {"GetLobbyList", 48, true}, {"RefreshLobbyList", 49, false},
    {"StartSession", 50, false}, {"JoinSession", 51, false}, {"JoinSessionDbl", 52, false}, {"ReEnterLobby", 53, false},
    {"BreakFromSession", 54, false}, {"BreakFromLobby", 55, false}, {"EnterWWChat", 56, false},
    {"LeaveWWChat", 57, false}, {"BanUser", 58, false}, {"CreateWigNet", 59, false}, {"DestroyWigNet", 60, false},
    {"CloseSession", 61, false}, {"ReturnPageMessage", 62, false}, {"SendGameOptions", 92, false},
    {"SendInGameMsgTo", 95, false}, {"SendMsgToAll", 96, false}, {"RefreshChatList", 98, false},
    {"BackView", 90, false}, {"HomeView", 91, false}, {"AlterHandicap", 89, false}, {"JumpToChannelScreen", 88, false},
};

int menu_command_id(const char *name, bool *immediate)
{
    for (size_t i = 0; i < sizeof COMMANDS / sizeof COMMANDS[0]; i++) {
        if (strcmp(COMMANDS[i].name, name) == 0) {
            if (immediate != NULL) *immediate = COMMANDS[i].immediate;
            return COMMANDS[i].id;
        }
    }
    return CMD_UNKNOWN;
}

bool menu_command_parse(const char *line, MenuCommand *out, bool *immediate)
{
    memset(out, 0, sizeof *out);
    char name[MENU_NAME_LENGTH];
    const char *p = line;
    int n = 0;
    while (*p && !isspace((unsigned char)*p) && n < MENU_NAME_LENGTH - 1) name[n++] = *p++;
    name[n] = 0;
    out->id = menu_command_id(name, immediate);
    if (out->id == CMD_UNKNOWN) return false;
    for (int argument = 0; argument < 3; argument++) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        n = 0;
        while (*p && !isspace((unsigned char)*p) && n < MENU_NAME_LENGTH - 1) out->arguments[argument][n++] = *p++;
        out->arguments[argument][n] = 0;
    }
    return true;
}

/* ---- helpers ---- */

static bool is_check_init(int id) { return id >= CMD_CHECK_IF_VALUE_S1_INIT && id <= CMD_CHECK_IF_VALUE_EC_INIT; }
static bool is_get_init(int id) { return id >= CMD_GET_VALUE_S1_INIT && id <= CMD_GET_VALUE_U4_INIT; }
static bool is_get_max_init(int id) { return id >= CMD_GET_VALUE_S1_MAX_INIT && id <= CMD_GET_VALUE_U4_MAX_INIT; }
static bool is_string_if_init(int id) { return id >= CMD_GET_STRING_IF_VALUE_S1_INIT && id <= CMD_GET_STRING_IF_VALUE_EC_INIT; }
static bool is_check(int id) { return id >= CMD_CHECK_IF_VALUE_S1 && id <= CMD_CHECK_IF_VALUE_EC; }
static bool is_set_to(int id) { return id >= CMD_SET_VALUE_S1_TO && id <= CMD_SET_VALUE_EC_TO; }
static bool is_set_from_ui(int id) { return id >= CMD_SET_FROM_UI_VALUE_S1_TO && id <= CMD_SET_FROM_UI_EC_VALUE_TO; }
static bool is_refresh(int id) { return id >= CMD_REFRESH_VALUE_S1 && id <= CMD_REFRESH_VALUE_BF; }
static bool is_special(int id) { return id >= CMD_SET_VALUE_S1_SPECIAL && id <= CMD_SET_VALUE_U4_SPECIAL_FROM; }
static bool is_special_from(int id) { return is_special(id) && (id % 2) == 1; }
static bool is_at_end(int id) { return id >= CMD_SET_VALUE_S1_AT_END && id <= CMD_SET_STRING_AT_END; }

/* The value a widget currently shows, as the SetFromUI* commands read it. */
static int32_t widget_value(const MenuWidget *widget)
{
    switch (widget->type) {
    case WIDGET_LISTBOX: return widget->selected - 1;
    case WIDGET_VALUEBAR: return widget->value;
    case WIDGET_MULTISTATE: return widget->state;
    case WIDGET_CHECKBOX: return widget->checked ? 1 : 0;
    case WIDGET_TOGGLE: return widget->toggle_state ? 1 : 0;
    default: return 0;
    }
}

static void widget_show_value(MenuWidget *widget, int32_t value)
{
    switch (widget->type) {
    case WIDGET_VALUEBAR:
        if (value < widget->minimum) value = widget->minimum;
        if (value > widget->maximum) value = widget->maximum;
        widget->value = value;
        break;
    case WIDGET_MULTISTATE:
        widget->state = widget->state_count > 0 ? (int)(value % widget->state_count) : 0;
        break;
    case WIDGET_CHECKBOX:
        widget->checked = value != 0;
        break;
    case WIDGET_TEXTBOX: {
        char number[16];
        snprintf(number, sizeof number, "%d", value);
        menu_widget_set_text(widget, number);
        break;
    }
    default:
        break;
    }
}

static int32_t argument_value(const char *token)
{
    int32_t value = 0;
    menu_constant(token, &value);
    return value;
}

static void show_text_key(MenuSystem *menu, MenuWidget *widget, const char *key)
{
    if (strcmp(key, "ZERO") == 0) {
        menu_widget_set_text(widget, "0");
        return;
    }
    const char *variable = menu_get_string(menu, key);
    if (variable != NULL) {
        menu_widget_set_text(widget, variable);
        return;
    }
    int id = menu_text_id(menu, key);
    if (id < 0 && key[0] == 'g' && widget->type != WIDGET_LISTBOX) {
        menu_widget_set_text(widget, "");      /* a string variable nothing has set yet */
        return;
    }
    if (widget->type == WIDGET_LISTBOX) {
        menu_list_add_wrapped(menu, widget, id >= 0 ? menu_text(menu, id) : key, COLOUR_NONE);
    } else if (widget->type == WIDGET_EDITBOX) {
        snprintf(widget->text, sizeof widget->text, "%s", id >= 0 ? menu_text(menu, id) : "");
    } else {
        widget->text_id = id;
        widget->has_text_override = false;
        if (id < 0 && strcmp(key, "NoText") != 0) menu_widget_set_text(widget, key);
    }
}

/* GetMapList (0x462590): every .MAP of Data/maps, shown through the map_<stem> text keys. */
typedef struct MapListing {
    MenuSystem *menu;
    MenuWidget *list;
} MapListing;

static bool list_map(const char *name, void *context)
{
    MapListing *listing = context;
    char stem[MENU_NAME_LENGTH - 4];    /* room for the "map_" key prefix */
    text_copy(stem, sizeof stem, name);
    size_t length = strlen(name);
    if (length - 4 < sizeof stem) stem[length - 4] = '\0';
    char key[MENU_NAME_LENGTH];
    snprintf(key, sizeof key, "map_%s", stem);
    int id = menu_text_id(listing->menu, key);
    menu_list_add(listing->list, id >= 0 ? menu_text(listing->menu, id) : stem, COLOUR_NONE);
    text_copy(listing->menu->map_stems[listing->list->entry_count - 1], sizeof listing->menu->map_stems[0], stem);
    return true;
}

static void fill_map_list(MenuSystem *menu, MenuWidget *list)
{
    menu_list_clear(list);
    char directory[1024];
    file_path_join(directory, sizeof directory, menu->data_directory, "maps");
    MapListing listing = {menu, list};
    file_list_directory(directory, ".map", list_map, &listing);
}

static int compare_stems(const void *left, const void *right)
{
    return text_compare_nocase((const char *)left, (const char *)right);
}

typedef struct TrackListing {
    char stems[MENU_LIST_ENTRIES][16];
    int count;
} TrackListing;

static bool list_track(const char *name, void *context)
{
    TrackListing *listing = context;
    size_t length = strlen(name);
    if (length - 4 >= sizeof listing->stems[0]) return true;
    char *stem = listing->stems[listing->count];
    memcpy(stem, name, length - 4);
    stem[length - 4] = '\0';
    for (char *c = stem; *c; c++) *c = (char)tolower((unsigned char)*c);
    listing->count++;
    return listing->count < MENU_LIST_ENTRIES;
}

/* GetCDTracks (0x45e6f0): one row per .aud file in the music directory whose
   music_<stem> text exists, showing that text; the track playing is
   selected. The retail build lists in FindFirstFile order (alphabetical on
   NTFS); the port sorts the names so every file system gives that order. */
static void fill_track_list(MenuSystem *menu, MenuWidget *list)
{
    menu_list_clear(list);
    if (menu->music_directory[0] == 0) return;
    TrackListing *listing = calloc(1, sizeof *listing);
    if (listing == NULL) return;
    file_list_directory(menu->music_directory, ".aud", list_track, listing);
    qsort(listing->stems, (size_t)listing->count, sizeof listing->stems[0], compare_stems);
    for (int i = 0; i < listing->count; i++) {
        char key[MENU_NAME_LENGTH];
        snprintf(key, sizeof key, "music_%s", listing->stems[i]);
        int id = menu_text_id(menu, key);
        if (id < 0) continue;
        menu_list_add(list, menu_text(menu, id), COLOUR_NONE);
        text_copy(menu->track_stems[list->entry_count - 1], sizeof menu->track_stems[0], listing->stems[i]);
        if (menu->playing_track != NULL && text_compare_nocase(menu->playing_track, listing->stems[i]) == 0) {
            list->selected = list->entry_count;
        }
    }
    free(listing);
}

static void fill_save_list(MenuSystem *menu, MenuWidget *list)
{
    bool empty_slot = list->empty_slot;
    menu_list_clear(list);
    if (empty_slot) menu_list_add(list, "", COLOUR_NONE);
    MenuColour white = menu_colour(menu, "White");
    for (int i = 0; i < MENU_SAVE_SLOTS; i++) {
        const MenuSaveSlot *slot = &menu->save_slots[i];
        if (!slot->used) break;
        menu_list_add(list, slot->description, slot->full ? white : COLOUR_NONE);
    }
}

/* GetValue<T>Init on a value bar (0x46c5ca S1 .. 0x46c880 U1 ..): the
   variable itself is clamped into the bar's range, first to the maximum
   (+0x7a8), then to the minimum (+0x7a4), before the bar shows it. So a
   new dune2000.cfg's 0 opponents (0x459758) becomes the skirmish aiBar's
   minimum 1 the moment the page opens, and Start uses that. */
static void clamp_variable_to_bar(MenuSystem *menu, const MenuWidget *bar, const char *variable)
{
    int32_t value = menu_get_int(menu, variable);
    int32_t clamped = value;
    if (clamped > bar->maximum) clamped = bar->maximum;
    if (clamped < bar->minimum) clamped = bar->minimum;
    if (clamped != value) menu_set_int(menu, variable, clamped);
}

/* ---- immediate commands (0x46c420) ---- */

void menu_command_immediate(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const MenuCommand *command)
{
    const char *a0 = command->arguments[0], *a1 = command->arguments[1], *a2 = command->arguments[2];
    int id = command->id;
    if (is_get_init(id)) {
        if (widget->type == WIDGET_VALUEBAR) clamp_variable_to_bar(menu, widget, a0);
        widget_show_value(widget, menu_get_int(menu, a0));
        return;
    }
    if (is_get_max_init(id)) { if (widget->type == WIDGET_VALUEBAR) widget->maximum = menu_get_int(menu, a0); return; }
    if (is_check_init(id)) {
        if (widget->type == WIDGET_MULTISTATE && a1[0] == 0) widget_show_value(widget, menu_get_int(menu, a0));
        else widget->checked = menu_get_int(menu, a0) == argument_value(a1);
        return;
    }
    if (is_string_if_init(id)) {
        if (menu_get_int(menu, a0) == argument_value(a1)) show_text_key(menu, widget, a2);
        return;
    }
    switch (id) {
    case CMD_GET_VALUE_EC_INIT:
        if (widget->type == WIDGET_ANIMATION) {
            widget->mode = (MenuAnimationMode)argument_value(a0);
            widget->direction = widget->mode == ANIM_LOOP_BACKWARD_CYCLE || widget->mode == ANIM_LOOP_BACKWARD_ONCE ? -1 : 1;
            widget->frame = widget->direction < 0 && widget->frame_count > 0 ? widget->frame_count - 1 : 0;
        }
        break;
    case CMD_GET_STRING_INIT:
        show_text_key(menu, widget, a0);
        break;
    case CMD_ENTER_TEXT:
        show_text_key(menu, widget, a0);
        break;
    case CMD_REDRAW_EACH_TIME: widget->redraw_each_time = true; break;
    case CMD_GRAB_BGD_EACH_TIME: widget->grab_background = true; break;
    case CMD_NO_SPACES: widget->edit_flags |= 1; break;
    case CMD_NO_NUMBERS: widget->edit_flags |= 2; break;
    case CMD_NO_LETTERS: widget->edit_flags |= 4; break;
    case CMD_NO_OTHER_CHARS: widget->edit_flags |= 8; break;
    case CMD_MAX_CHARACTERS:
        widget->max_characters = atoi(a0);
        if (widget->max_characters < 0 || widget->max_characters >= MENU_STRING_LENGTH) widget->max_characters = MENU_STRING_LENGTH - 1;
        break;
    case CMD_NO_HIGHLIGHT: widget->no_highlight = true; break;
    case CMD_ENTER_ACTIONS: widget->enter_actions = true; break;
    case CMD_GET_GAME_SAVES: fill_save_list(menu, widget); break;
    case CMD_GET_MAP_LIST: fill_map_list(menu, widget); break;
    case CMD_GET_CD_TRACKS: fill_track_list(menu, widget); break;
    case CMD_GET_TOGGLE_STATUS:
        /* the toggle starts down when the variable differs from the "up" value */
        if (widget->type == WIDGET_TOGGLE) widget->toggle_state = menu_get_int(menu, a0) != argument_value(a1);
        break;
    case CMD_LOAD_GFX_IF_VALUE_U1_IS:
        if (menu_get_int(menu, a1) == argument_value(a2)) widget->image[0] = menu_page_image(menu, page, a0);
        break;
    default:
        break;
    }
}

/* ---- stored commands (0x46bce0) ---- */

static void go_to_globe(MenuSystem *menu)
{
    menu_navigate(menu, NAV_BACK_AND_JUMP, "GLOBE", NULL, 0);
}

bool menu_command_execute(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const MenuCommand *command)
{
    const char *a0 = command->arguments[0], *a1 = command->arguments[1];
    int id = command->id;
    if (is_check(id)) return menu_get_int(menu, a0) == argument_value(a1);
    if (is_set_to(id)) {
        int32_t value;
        if (id == CMD_SET_VALUE_BF_TO && strcmp(a1, "TOGGLE") == 0) value = !menu_get_int(menu, a0);
        else value = argument_value(a1);
        menu_set_int(menu, a0, value);
        if (strcmp(a0, "gGameState") == 0) {
            if (value == GAME_STATE_QUIT) menu_request(menu, MENU_REQUEST_QUIT, NULL, 0);
            if (value == GAME_STATE_MAIN_LOOP) menu_request(menu, MENU_REQUEST_START_MISSION, menu->chosen_stem, 0);
        }
        if (strcmp(a0, "gRestartGame") == 0 && value) menu_request(menu, MENU_REQUEST_RESTART, NULL, 0);
        return true;
    }
    if (is_set_from_ui(id)) {
        menu_set_int(menu, a0, widget_value(widget));
        return true;
    }
    if (is_refresh(id)) {
        widget_show_value(widget, menu_get_int(menu, a0));
        return true;
    }
    if (is_special(id)) {
        if (is_special_from(id)) menu_set_int(menu, a0, menu_get_int(menu, a1));
        else menu_set_int(menu, a0, widget_value(widget));
        return true;
    }
    if (is_at_end(id)) {
        if (id == CMD_SET_STRING_AT_END) menu_set_string(menu, a0, widget->text);
        else menu_set_int(menu, a0, widget_value(widget));
        return true;
    }
    switch (id) {
    case CMD_SET_LANGUAGE_TO:
        menu_request(menu, MENU_REQUEST_LANGUAGE, a0, 0);
        return true;
    case CMD_NO_CD_SO_QUIT:
        menu_request(menu, MENU_REQUEST_QUIT, NULL, 0);
        return true;
    case CMD_DUNE2000_CD_CHECK:
        if (!menu->cd_check_passed) {
            menu_navigate(menu, NAV_JUMP, "CD_REQUIRED", NULL, 0);
            return false;
        }
        return true;
    case CMD_LEFT_GAME:
    case CMD_ABORT_GAME:
        menu_request(menu, MENU_REQUEST_ABORT, NULL, 0);
        return true;
    case CMD_SET_EDIT_FOCUS: {
        MenuWidget *edit = menu_find_widget(page, a0);
        for (int i = 0; i < page->widget_count; i++) {
            if (page->widgets[i].type == WIDGET_EDITBOX) page->widgets[i].focused = &page->widgets[i] == edit;
        }
        return true;
    }
    case CMD_DISABLE_THIS:
        widget->disabled = true;
        return false;      /* falls through into CheckIfValueS1 in the original and aborts the list */
    case CMD_SET_STRING_IN_TEXTBOX: {
        MenuWidget *box = menu_find_widget(page, a1);
        if (box != NULL) show_text_key(menu, box, a0);
        return true;
    }
    case CMD_SET_ANIMATION_STATE: {
        MenuWidget *anim = menu_find_widget(page, a0);
        if (anim != NULL) anim->mode = (MenuAnimationMode)argument_value(a1);
        return true;
    }
    case CMD_JUMP_IF_SELECTED: {
        MenuWidget *list = menu_find_widget(page, a0);
        if (list != NULL && list->selected > 0) menu_navigate(menu, NAV_JUMP, a1, NULL, 0);
        return true;
    }
    case CMD_EDIT_BOX_EMPTY: {
        MenuWidget *edit = menu_find_widget(page, a0);
        return edit == NULL || edit->text[0] != 0;
    }
    case CMD_FORCE_BUTTON_DOWN: {
        MenuWidget *button = menu_find_widget(page, a0);
        if (button != NULL) {
            button->forced_down = true;     /* +0x7ad: the down look for a while, not a press */
            button->frame_time_ms = menu->now_ms;
        }
        return true;
    }
    case CMD_GET_MAP_FROM_LIST:
        if (widget->selected > 0) menu_set_string(menu, "gNetMap", menu->map_stems[widget->selected - 1]);
        return true;
    case CMD_STAY_SELECTED:
    case CMD_STAY_SELECTED_SPECIAL:
        widget->stay_selected = true;
        return true;
    case CMD_START_GAME: {
        /* 0x461fc0: a skirmish goes straight into the game with gNetMap */
        const char *map = menu_get_string(menu, "gNetMap");
        if (map == NULL || map[0] == 0) return false;
        menu_set_int(menu, "gGameState", GAME_STATE_MAIN_LOOP);
        menu_request(menu, MENU_REQUEST_START_MISSION, map, 1);
        return true;
    }
    case CMD_PREVIOUS_MISSION: {
        int mission = menu_get_int(menu, "gMissionNumber");
        if (mission > 1) menu_set_int(menu, "gMissionNumber", mission - 1);
        go_to_globe(menu);
        return true;
    }
    case CMD_NEXT_MISSION: {
        int mission = menu_get_int(menu, "gMissionNumber");
        if (mission < 9) menu_set_int(menu, "gMissionNumber", mission + 1);
        go_to_globe(menu);
        return true;
    }
    case CMD_UNCHECK:
    case CMD_CHECK: {
        MenuWidget *box = menu_find_widget(page, a0);
        if (box != NULL) box->checked = id == CMD_CHECK;
        return true;
    }
    case CMD_SET_STRING_TO:
        menu_set_string(menu, a0, a1);
        return true;
    case CMD_SET_FROM_UI_STRING_SPECIAL:
    case CMD_SET_FROM_UI_STRING_TO:
        menu_set_string(menu, a0, widget->text);
        if (strcmp(a0, "gNetPlayerName") == 0) snprintf(menu->player_name, sizeof menu->player_name, "%s", widget->text);
        return true;
    case CMD_PARSE_END_COMMANDS:
        for (int i = 0; i < page->widget_count; i++) {
            if (&page->widgets[i] != widget) menu_execute(menu, page, &page->widgets[i], true);
        }
        return true;
    case CMD_UI_SAVE_GAME: {
        /* 0x45cf90: list row i is slot i - 1 (row 0 the empty slot); the description comes from the edit box */
        MenuWidget *list = menu_find_widget(page, a0);
        MenuWidget *edit = menu_find_widget(page, a1);
        if (list == NULL || edit == NULL) {
            /* the overwrite confirmation runs it from another page: use the save page's widgets */
            MenuPage *save_page = menu_find_page(menu, "SAVE");
            list = menu_find_widget(save_page, a0);
            edit = menu_find_widget(save_page, a1);
        }
        if (list == NULL || edit == NULL) return false;
        int slot = list->selected > 0 ? list->selected - 1 : 0;
        menu_request(menu, MENU_REQUEST_SAVE_SLOT, edit->text, slot);
        menu_request(menu, MENU_REQUEST_SAMPLE, "GAMESAVED", 0);
        menu_navigate(menu, NAV_GO_BACK, NULL, NULL, 2);
        return true;
    }
    case CMD_UI_CHECK_SAVE_GAME: {
        MenuWidget *list = menu_find_widget(page, a0);
        MenuWidget *edit = menu_find_widget(page, a1);
        if (list == NULL || edit == NULL) return false;
        if (edit->text[0] == 0) {
            menu_navigate(menu, NAV_JUMP, "SAVE_DESC", NULL, 0);
            return true;
        }
        if (list->selected > 1) {
            menu_navigate(menu, NAV_JUMP, "CONFIRM_OVERWRITE", NULL, 0);
            return true;
        }
        menu_request(menu, MENU_REQUEST_SAVE_SLOT, edit->text, 0);
        menu_request(menu, MENU_REQUEST_SAMPLE, "GAMESAVED", 0);
        menu_navigate(menu, NAV_BACK, NULL, NULL, 0);
        return true;
    }
    case CMD_LOAD_MISSION: {
        /* 0x45d7a5: a campaign stem sets the house and the mission and
           jumps to the house's mission film, whose pages lead on to the
           briefing and the start; otherwise the LOADING page */
        text_copy(menu->chosen_stem, sizeof menu->chosen_stem, a0);
        if (menu_get_int(menu, "gGameType") != GAME_TYPE_CAMPAIGN) {
            if (!menu_is_open(menu, "LOADING")) menu_navigate(menu, NAV_JUMP, "LOADING", NULL, 0);
            return true;
        }
        static const char *const FILMS[3] = {"MVE_ATREIDES%d", "MVE_HARKONNEN%d", "MVE_ORDOS%d"};
        int mission = atoi(a0[0] != 0 ? a0 + 1 : a0);
        menu_set_int(menu, "gMissionNumber", mission);
        int house = -1;
        switch (toupper((unsigned char)a0[0])) {
        case 'A': house = 0; break;
        case 'H': house = 1; break;
        case 'O': house = 2; break;
        default: break;
        }
        if (house < 0) return true;
        menu_set_int(menu, "gSideId", house);
        char film[32];
        snprintf(film, sizeof film, FILMS[house], mission);
        menu_navigate(menu, NAV_JUMP, film, NULL, 0);
        return true;
    }
    case CMD_UI_LOAD_GAME: {
        MenuWidget *list = menu_find_widget(page, a0);
        if (list == NULL || list->selected <= 0) return false;
        int slot = list->selected - 1;
        menu_set_int(menu, "gLoadFileID", slot);
        menu_set_int(menu, "gLoadSavedGame", 1);
        menu_set_int(menu, "gGameState", GAME_STATE_MAIN_LOOP);
        menu_request(menu, MENU_REQUEST_LOAD_SLOT, NULL, slot);
        return true;
    }
    case CMD_PARSE_EDIT_BOX: {
        MenuWidget *edit = menu_find_widget(page, a0);
        if (edit != NULL) menu_execute(menu, page, edit, false);
        return true;
    }
    case CMD_COPY_TO_EDIT_BOX:
    case CMD_COPY_TO_EDIT_BOX_ALL: {
        MenuWidget *edit = menu_find_widget(page, a0);
        if (edit == NULL || widget->type != WIDGET_LISTBOX) return true;
        if (widget->selected > 0) {
            snprintf(edit->text, sizeof edit->text, "%s", widget->entries[widget->selected - 1]);
            edit->cursor = (int)strlen(edit->text);
        }
        return true;
    }
    case CMD_DELETE_GAME: {
        MenuWidget *list = menu_find_widget(page, a0);
        if (list == NULL || list->selected <= 0) return false;
        int slot = list->selected - 1;
        menu_request(menu, MENU_REQUEST_DELETE_SLOT, NULL, slot);
        for (int i = slot; i + 1 < MENU_SAVE_SLOTS; i++) menu->save_slots[i] = menu->save_slots[i + 1];
        menu->save_slots[MENU_SAVE_SLOTS - 1].used = false;
        fill_save_list(menu, list);
        return true;
    }
    case CMD_PLAY_SAMPLE:
        return true;       /* a no-op in the retail build */
    case CMD_PLAY_CD_TRACK: {
        /* 0x45e610: play the list's selected row and remember its stem */
        MenuWidget *list = menu_find_widget(page, a0);
        if (list == NULL || list->type != WIDGET_LISTBOX || list->selected <= 0) return true;
        menu_request(menu, MENU_REQUEST_PLAY_TRACK, menu->track_stems[list->selected - 1], 0);
        return true;
    }
    case CMD_STOP_CD_TRACK:
        /* 0x45e5d0: stop the music; no track is current any more */
        menu_request(menu, MENU_REQUEST_STOP_TRACK, NULL, 0);
        return true;
    case CMD_RESET_TOGGLE_BUTTON: {
        /* 0x45eb70: the named toggle pops up and gRepeatTrack is cleared. The
           retail sound.uil lacks the TOGGLEBUTTON line of its "repeat" toggle,
           so the page shows none, and gRepeatTrack is never read (5.1). */
        MenuWidget *toggle = menu_find_widget(page, a0);
        if (toggle != NULL && toggle->type == WIDGET_TOGGLE) toggle->toggle_state = false;
        menu_set_int(menu, "gRepeatTrack", 0);
        return true;
    }
    case CMD_RESTART_GAME:
        menu_request(menu, MENU_REQUEST_RESTART, NULL, 0);
        return true;
    case CMD_QUIT_MENU: menu_navigate(menu, NAV_QUIT, NULL, NULL, 0); return true;
    case CMD_BACK_MENU_AND_JUMP_TO: menu_navigate(menu, NAV_BACK_AND_JUMP, a0, NULL, 0); return true;
    case CMD_BACK_MENU: menu_navigate(menu, NAV_BACK, NULL, NULL, 0); return true;
    case CMD_GO_BACK_MENU: menu_navigate(menu, NAV_GO_BACK, NULL, NULL, atoi(a0)); return true;
    case CMD_GO_BACK_MENU_AND_JUMP_TO: menu_navigate(menu, NAV_GO_BACK_AND_JUMP, a1, NULL, atoi(a0)); return true;
    case CMD_JUMP_TO_MENU: menu_navigate(menu, NAV_JUMP, a0, NULL, 0); return true;
    case CMD_QUIT_AND_JUMP_TO_MENU: menu_navigate(menu, NAV_QUIT_AND_JUMP, a0, NULL, 0); return true;
    case CMD_REMOVE_MENU: menu_navigate(menu, NAV_REMOVE, NULL, NULL, 0); return true;
    case CMD_BACK_TO: menu_navigate(menu, NAV_BACK_TO, a0, NULL, 0); return true;
    case CMD_BACK_TO_AND_JUMP_TO: menu_navigate(menu, NAV_BACK_TO_AND_JUMP, a0, a1, 0); return true;
    default:
        return true;       /* network, jukebox and toggle commands: nothing to do */
    }
}

void menu_command_value_changed(MenuSystem *menu, MenuPage *page, MenuWidget *widget)
{
    for (int i = 0; i < widget->command_count; i++) {
        const MenuCommand *command = &widget->commands[i];
        int id = command->id;
        bool value_command = is_special(id) || id == CMD_GET_MAP_FROM_LIST || id == CMD_STAY_SELECTED_SPECIAL ||
                             id == CMD_COPY_USER_TO_EDIT_BOXES || id == CMD_SET_FROM_UI_STRING_SPECIAL ||
                             id == CMD_COPY_TO_EDIT_BOX || id == CMD_COPY_TO_EDIT_BOX_ALL || id == CMD_PLAY_SAMPLE;
        if (value_command) menu_command_execute(menu, page, widget, command);
    }
}

void menu_command_refresh(MenuSystem *menu, MenuPage *page)
{
    for (int w = 0; w < page->widget_count; w++) {
        MenuWidget *widget = &page->widgets[w];
        for (int i = 0; i < widget->command_count; i++) {
            if (is_refresh(widget->commands[i].id)) menu_command_execute(menu, page, widget, &widget->commands[i]);
        }
    }
}
