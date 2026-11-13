/* The page script commands (commands.md): the 229-entry keyword table
   at 0x4bbb48, whose index is the command code, and the executors that
   run a widget's commands. Unknown keywords are ignored at parse time
   like the original's "UI command {%s} is unknown" path; network,
   modem, online and CD commands parse and do what their single-player
   path does. */
#ifndef DUNE2000_INTERFACE_MENU_COMMANDS_H
#define DUNE2000_INTERFACE_MENU_COMMANDS_H

#include "interface/menu.h"

enum MenuCommandId {
    CMD_SET_LANGUAGE_TO = 0, CMD_RETRY_CD = 1, CMD_NO_CD_SO_QUIT = 2, CMD_CHECK_FOR_CD = 3, CMD_INSERT_CD = 4,
    CMD_LEFT_GAME = 5, CMD_ABORT_GAME = 6, CMD_DUNE2000_CD_CHECK = 9, CMD_DISPLAY_NET_MESSAGE = 10,
    CMD_SET_EDIT_FOCUS = 11, CMD_DISABLE_THIS = 12, CMD_REDRAW_EACH_TIME = 13, CMD_GRAB_BGD_EACH_TIME = 14,
    CMD_ENTER_TEXT = 15, CMD_ADD_STRING_IN_LIST = 16, CMD_REMOVE_STRING_IN_LIST = 17, CMD_SET_STRING_IN_TEXTBOX = 18,
    CMD_SET_IF_ON = 19, CMD_SET_IF_OFF = 20, CMD_SET_ON_IF = 21, CMD_SET_OFF_IF = 22, CMD_RESET_DDRAW = 23,
    CMD_SET_ANIMATION_STATE = 24, CMD_JUMP_IF_SELECTED = 25, CMD_GET_COM_PORTS = 26, CMD_CREATE_PROCESS = 27,
    CMD_EDIT_BOX_EMPTY = 29, CMD_FORCE_BUTTON_DOWN = 30, CMD_GET_MAP_LIST = 39, CMD_GET_MAP_FROM_LIST = 40,
    CMD_STAY_SELECTED = 41, CMD_STAY_SELECTED_SPECIAL = 42, CMD_START_GAME = 47, CMD_COPY_USER_TO_EDIT_BOXES = 70,
    CMD_PREVIOUS_MISSION = 93, CMD_NEXT_MISSION = 94, CMD_SEND_UI_MSG_TO_ALL = 97,
    CMD_REFRESH_VALUE_S1 = 99, CMD_REFRESH_VALUE_S2 = 100, CMD_REFRESH_VALUE_S4 = 101, CMD_REFRESH_VALUE_U1 = 102,
    CMD_REFRESH_VALUE_U2 = 103, CMD_REFRESH_VALUE_U4 = 104, CMD_REFRESH_VALUE_BF = 105, CMD_REFRESH_VALUE_CH = 106,
    CMD_GET_VALUE_U1_MAX_INIT = 107, CMD_GET_VALUE_U2_MAX_INIT = 108, CMD_GET_VALUE_U4_MAX_INIT = 109,
    CMD_GET_VALUE_S1_MAX_INIT = 110, CMD_GET_VALUE_S2_MAX_INIT = 111, CMD_GET_VALUE_S4_MAX_INIT = 112,
    CMD_GET_VALUE_S1_INIT = 113, CMD_GET_VALUE_S2_INIT = 114, CMD_GET_VALUE_S4_INIT = 115, CMD_GET_VALUE_U1_INIT = 116,
    CMD_GET_VALUE_U2_INIT = 117, CMD_GET_VALUE_U4_INIT = 118, CMD_GET_VALUE_BF_INIT = 119, CMD_GET_VALUE_EC_INIT = 120,
    CMD_GET_STRING_INIT = 121,
    CMD_CHECK_IF_VALUE_S1_INIT = 122, CMD_CHECK_IF_VALUE_S2_INIT = 123, CMD_CHECK_IF_VALUE_S4_INIT = 124,
    CMD_CHECK_IF_VALUE_U1_INIT = 125, CMD_CHECK_IF_VALUE_U2_INIT = 126, CMD_CHECK_IF_VALUE_U4_INIT = 127,
    CMD_CHECK_IF_VALUE_BF_INIT = 128, CMD_CHECK_IF_VALUE_EC_INIT = 129,
    CMD_CHECK_IF_VALUE_S1 = 130, CMD_CHECK_IF_VALUE_S2 = 131, CMD_CHECK_IF_VALUE_S4 = 132, CMD_CHECK_IF_VALUE_U1 = 133,
    CMD_CHECK_IF_VALUE_U2 = 134, CMD_CHECK_IF_VALUE_U4 = 135, CMD_CHECK_IF_VALUE_BF = 136, CMD_CHECK_IF_VALUE_EC = 137,
    CMD_UNCHECK = 138, CMD_CHECK = 139,
    CMD_GET_STRING_IF_VALUE_S1_INIT = 140, CMD_GET_STRING_IF_VALUE_S2_INIT = 141, CMD_GET_STRING_IF_VALUE_S4_INIT = 142,
    CMD_GET_STRING_IF_VALUE_U1_INIT = 143, CMD_GET_STRING_IF_VALUE_U2_INIT = 144, CMD_GET_STRING_IF_VALUE_U4_INIT = 145,
    CMD_GET_STRING_IF_VALUE_BF_INIT = 146, CMD_GET_STRING_IF_VALUE_EC_INIT = 147,
    CMD_SET_VALUE_S1_AT_END = 148, CMD_SET_VALUE_S2_AT_END = 149, CMD_SET_VALUE_S4_AT_END = 150,
    CMD_SET_VALUE_U1_AT_END = 151, CMD_SET_VALUE_U2_AT_END = 152, CMD_SET_VALUE_U4_AT_END = 153,
    CMD_SET_VALUE_BF_AT_END = 154, CMD_SET_STRING_AT_END = 155,
    CMD_SET_VALUE_S1_SPECIAL = 156, CMD_SET_VALUE_S1_SPECIAL_FROM = 157, CMD_SET_VALUE_S2_SPECIAL = 158,
    CMD_SET_VALUE_S2_SPECIAL_FROM = 159, CMD_SET_VALUE_S4_SPECIAL = 160, CMD_SET_VALUE_S4_SPECIAL_FROM = 161,
    CMD_SET_VALUE_U1_SPECIAL = 162, CMD_SET_VALUE_U1_SPECIAL_FROM = 163, CMD_SET_VALUE_U2_SPECIAL = 164,
    CMD_SET_VALUE_U2_SPECIAL_FROM = 165, CMD_SET_VALUE_U4_SPECIAL = 166, CMD_SET_VALUE_U4_SPECIAL_FROM = 167,
    CMD_SET_VALUE_BF_SPECIAL = 168, CMD_SET_VALUE_BF_SPECIAL_FROM = 169, CMD_SET_VALUE_EC_SPECIAL = 170,
    CMD_SET_VALUE_EC_SPECIAL_FROM = 171, CMD_SET_STRING_SPECIAL = 172, CMD_SET_STRING_SPECIAL_FROM = 173,
    CMD_SET_FROM_UI_STRING_SPECIAL = 174,
    CMD_SET_VALUE_S1_TO = 175, CMD_SET_VALUE_S2_TO = 176, CMD_SET_VALUE_S4_TO = 177, CMD_SET_VALUE_U1_TO = 178,
    CMD_SET_VALUE_U2_TO = 179, CMD_SET_VALUE_U4_TO = 180, CMD_SET_VALUE_BF_TO = 181, CMD_SET_VALUE_EC_TO = 182,
    CMD_SET_STRING_TO = 183,
    CMD_SET_FROM_UI_VALUE_S1_TO = 184, CMD_SET_FROM_UI_VALUE_S2_TO = 185, CMD_SET_FROM_UI_VALUE_S4_TO = 186,
    CMD_SET_FROM_UI_VALUE_U1_TO = 187, CMD_SET_FROM_UI_VALUE_U2_TO = 188, CMD_SET_FROM_UI_VALUE_U4_TO = 189,
    CMD_SET_FROM_UI_BF_VALUE_TO = 190, CMD_SET_FROM_UI_EC_VALUE_TO = 191, CMD_SET_FROM_UI_STRING_TO = 192,
    CMD_NO_SPACES = 193, CMD_NO_LETTERS = 194, CMD_NO_NUMBERS = 195, CMD_NO_OTHER_CHARS = 196, CMD_MAX_CHARACTERS = 197,
    CMD_NO_HIGHLIGHT = 198, CMD_ENTER_ACTIONS = 199, CMD_PARSE_END_COMMANDS = 200,
    CMD_UI_SAVE_GAME = 201, CMD_UI_CHECK_SAVE_GAME = 202, CMD_LOAD_MISSION = 203, CMD_UI_LOAD_GAME = 204,
    CMD_GET_GAME_SAVES = 205, CMD_PARSE_EDIT_BOX = 206, CMD_COPY_TO_EDIT_BOX = 207, CMD_COPY_TO_EDIT_BOX_ALL = 208,
    CMD_DELETE_GAME = 209, CMD_LOAD_SAVED_GAME = 210, CMD_PLAY_SAMPLE = 211, CMD_PLAY_CD_TRACK = 212,
    CMD_STOP_CD_TRACK = 213, CMD_GET_CD_TRACKS = 214, CMD_GET_TOGGLE_STATUS = 215, CMD_RESET_TOGGLE_BUTTON = 216,
    CMD_LOAD_GFX_IF_VALUE_U1_IS = 217, CMD_RESTART_GAME = 218,
    CMD_QUIT_MENU = 219, CMD_BACK_MENU_AND_JUMP_TO = 220, CMD_BACK_MENU = 221, CMD_GO_BACK_MENU = 222,
    CMD_GO_BACK_MENU_AND_JUMP_TO = 223, CMD_JUMP_TO_MENU = 224, CMD_QUIT_AND_JUMP_TO_MENU = 225, CMD_REMOVE_MENU = 226,
    CMD_BACK_TO = 227, CMD_BACK_TO_AND_JUMP_TO = 228,
    CMD_UNKNOWN = -1
};

/* Look a command name up (case-sensitive like AddCommand 0x4243a0); CMD_UNKNOWN when absent. */
int menu_command_id(const char *name, bool *immediate);

/* Parse "Name arg1 arg2 arg3" into a record; false for an unknown name. */
bool menu_command_parse(const char *line, MenuCommand *out, bool *immediate);

/* True for the eight at-end codes 148..155 (table byte +0xb9). */
bool menu_command_is_at_end(int code);

/* RunInitCommand (0x46c420): an init command, run on the widget while
   the page is parsed instead of being stored. */
void menu_command_immediate(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const MenuCommand *command);

/* RunCommands (0x46ac70): the widget's own change (a toggle flips, a
   multi-state box steps, and on activation a check box toggles or, as a
   radio button, sets), then its stored commands in order: the at-end
   commands only when `at_end`, every other command otherwise. A command
   that answers false (a failed CheckIfValue*, EditBoxEmpty, the CD
   check) ends the list. */
void menu_run_commands(MenuSystem *menu, MenuPage *page, MenuWidget *widget, bool at_end);

/* One stored command of the activation or at-end pass; false ends the
   widget's list. */
bool menu_command_execute(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const MenuCommand *command);

/* ParseEndCommands (0x45cb30): the at-end pass of every other widget of
   the page, class by class. */
void menu_command_parse_end(MenuSystem *menu, MenuPage *page, MenuWidget *except);

/* RunSpecialCommands (0x46bfa0): after a widget's value changed (a list
   selection, a value bar released, an edit box typed in). */
void menu_command_value_changed(MenuSystem *menu, MenuPage *page, MenuWidget *widget);

/* RefreshPageValues (0x45ccd0): the Refresh* commands (0x46d190) of the
   page's list boxes, or with `all` of every widget class in slot order. */
void menu_command_refresh_page(MenuSystem *menu, MenuPage *page, bool all);

/* SetNetMap("") of the UI manager's constructor (0x459935): no map,
   gNetMapDesc 'NoMapSelected'. */
void menu_command_reset_net_map(MenuSystem *menu);
/* LoadMission (0x45d430) with a mission stem: the command's and the
   globe's (GlobeClick 0x415030) way into a mission. */
void menu_command_load_mission(MenuSystem *menu, const char *stem);

/* The full refresh of a page (RefreshPageValues(1)). */
void menu_command_refresh(MenuSystem *menu, MenuPage *page);

#endif
