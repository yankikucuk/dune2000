/* The page script commands (commands.md): the 229-entry keyword table
   (0x4bbb48 / 0x4c7e90), the parser's look-up (0x4243a0) and the four
   executors: RunCommands (0x46ac70) when a widget is activated,
   RunSpecialCommands (0x46bfa0) when its value changes, RunInitCommand
   (0x46c420) while the page is parsed, and the refresh pass
   (0x46d190 over the page, 0x45ccd0). Network, modem, online and CD
   commands parse and do what their single-player path does: nothing. */
#include "interface/menu_commands.h"
#include "core/text.h"

#include "data/file_bytes.h"
#include "interface/globe.h"
#include "interface/menu_variables.h"
#include "interface/menu_widgets.h"
#include "core/save_game.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct CommandName {
    const char *name;
    bool init;          /* +0xb8: run by RunInitCommand while parsing, never stored */
    bool at_end;        /* +0xb9: run only in the at-end pass */
} CommandName;

/* gUICommandTable_4bbb48: the code is the index. The special (+0xba)
   and refresh (+0xbb) bytes are never read; the executors switch on the
   code instead. */
static const CommandName COMMANDS[229] = {
    {"SetLanguageTo", false, false},                    /* 0 (0x00) */
    {"RetryCDInDrive", false, false},                   /* 1 (0x01) */
    {"NoCDSoQuit", false, false},                       /* 2 (0x02) */
    {"CheckForCD", false, false},                       /* 3 (0x03) */
    {"InsertCD", false, false},                         /* 4 (0x04) */
    {"LeftGame", false, false},                         /* 5 (0x05) */
    {"AbortGame", false, false},                        /* 6 (0x06) */
    {"RemoveUserName", false, false},                   /* 7 (0x07) */
    {"QueryRemoveUserName", false, false},              /* 8 (0x08) */
    {"Dune2000CdCheck", false, false},                  /* 9 (0x09) */
    {"DisplayNetMessage", false, false},                /* 10 (0x0a) */
    {"SetEditFocus", false, false},                     /* 11 (0x0b) */
    {"DisableThis", false, false},                      /* 12 (0x0c) */
    {"RedrawEachTime", true, false},                    /* 13 (0x0d) */
    {"GrabBgdEachTime", true, false},                   /* 14 (0x0e) */
    {"EnterText", true, false},                         /* 15 (0x0f) */
    {"AddStringInList", false, false},                  /* 16 (0x10) */
    {"RemoveStringInList", false, false},               /* 17 (0x11) */
    {"SetStringInTextBox", false, false},               /* 18 (0x12) */
    {"SetIfOn", false, false},                          /* 19 (0x13) */
    {"SetIfOff", false, false},                         /* 20 (0x14) */
    {"SetOnIf", true, false},                           /* 21 (0x15) */
    {"SetOffIf", true, false},                          /* 22 (0x16) */
    {"ResetDDraw", false, false},                       /* 23 (0x17) */
    {"SetAnimationState", false, false},                /* 24 (0x18) */
    {"JumpIfSelected", false, false},                   /* 25 (0x19) */
    {"GetComPorts", true, false},                       /* 26 (0x1a) */
    {"CreateProcess", false, false},                    /* 27 (0x1b) */
    {"JoinFindGame", false, false},                     /* 28 (0x1c) */
    {"EditBoxEmpty", false, false},                     /* 29 (0x1d) */
    {"ForceButtonDown", false, false},                  /* 30 (0x1e) */
    {"AddPhoneToList", false, false},                   /* 31 (0x1f) */
    {"DeleteEntry", false, false},                      /* 32 (0x20) */
    {"LoadPhoneInfo", true, false},                     /* 33 (0x21) */
    {"SavePhoneInfo", false, false},                    /* 34 (0x22) */
    {"SavePhoneNumbers", false, false},                 /* 35 (0x23) */
    {"LoadUserNames", true, false},                     /* 36 (0x24) */
    {"SaveUserNames", false, false},                    /* 37 (0x25) */
    {"StoreUserNames", false, false},                   /* 38 (0x26) */
    {"GetMapList", true, false},                        /* 39 (0x27) */
    {"GetMapFromList", false, false},                   /* 40 (0x28) */
    {"StaySelected", true, false},                      /* 41 (0x29) */
    {"StaySelectedSpecial", false, false},              /* 42 (0x2a) */
    {"WigNetError", false, false},                      /* 43 (0x2b) */
    {"StartRegisterProg", false, false},                /* 44 (0x2c) */
    {"ConnectToWWChat", false, false},                  /* 45 (0x2d) */
    {"EnterLobby", true, false},                        /* 46 (0x2e) */
    {"StartGame", false, false},                        /* 47 (0x2f) */
    {"GetLobbyList", true, false},                      /* 48 (0x30) */
    {"RefreshLobbyList", false, false},                 /* 49 (0x31) */
    {"StartSession", false, false},                     /* 50 (0x32) */
    {"JoinSession", false, false},                      /* 51 (0x33) */
    {"JoinSessionDbl", false, false},                   /* 52 (0x34) */
    {"ReEnterLobby", false, false},                     /* 53 (0x35) */
    {"BreakFromSession", false, false},                 /* 54 (0x36) */
    {"BreakFromLobby", false, false},                   /* 55 (0x37) */
    {"EnterWWChat", false, false},                      /* 56 (0x38) */
    {"LeaveWWChat", false, false},                      /* 57 (0x39) */
    {"BanUser", false, false},                          /* 58 (0x3a) */
    {"CreateWigNet", false, false},                     /* 59 (0x3b) */
    {"DestroyWigNet", false, false},                    /* 60 (0x3c) */
    {"CloseSession", false, false},                     /* 61 (0x3d) */
    {"ReturnPageMessage", false, false},                /* 62 (0x3e) */
    {"LaunchDune2KLadder", false, false},               /* 63 (0x3f) */
    {"LaunchGameBrowse", false, false},                 /* 64 (0x40) */
    {"LaunchChatHelp", false, false},                   /* 65 (0x41) */
    {"CancelDownload", false, false},                   /* 66 (0x42) */
    {"AbortDownload", false, false},                    /* 67 (0x43) */
    {"StartDownload", false, false},                    /* 68 (0x44) */
    {"DownloadFinished", false, false},                 /* 69 (0x45) */
    {"CopyUserToEditBoxes", false, false},              /* 70 (0x46) */
    {"JoinINetChannel", false, false},                  /* 71 (0x47) */
    {"JoinPrivateGame", false, false},                  /* 72 (0x48) */
    {"CreateGameChannel", false, false},                /* 73 (0x49) */
    {"CreateChatChannel", false, false},                /* 74 (0x4a) */
    {"CreateNewChannel", false, false},                 /* 75 (0x4b) */
    {"LeaveINetChannel", false, false},                 /* 76 (0x4c) */
    {"RequestChatChannels", false, false},              /* 77 (0x4d) */
    {"RequestGameChannels", false, false},              /* 78 (0x4e) */
    {"RequestUserKick", false, false},                  /* 79 (0x4f) */
    {"RequestGameStart", false, false},                 /* 80 (0x50) */
    {"RequestUserSquelch", false, false},               /* 81 (0x51) */
    {"RequestFindUser", false, false},                  /* 82 (0x52) */
    {"RequestPageUser", false, false},                  /* 83 (0x53) */
    {"RefreshINetUserList", false, false},              /* 84 (0x54) */
    {"RefreshINetChannelList", false, false},           /* 85 (0x55) */
    {"RefreshINetLobbyList", false, false},             /* 86 (0x56) */
    {"SendINetMsgToAll", false, false},                 /* 87 (0x57) */
    {"JumpToChannelScreen", false, false},              /* 88 (0x58) */
    {"AlterHandicap", false, false},                    /* 89 (0x59) */
    {"BackView", false, false},                         /* 90 (0x5a) */
    {"HomeView", false, false},                         /* 91 (0x5b) */
    {"SendGameOptions", false, false},                  /* 92 (0x5c) */
    {"PreviousMission", false, false},                  /* 93 (0x5d) */
    {"NextMission", false, false},                      /* 94 (0x5e) */
    {"SendInGameMsgTo", false, false},                  /* 95 (0x5f) */
    {"SendMsgToAll", false, false},                     /* 96 (0x60) */
    {"SendUIMsgToAll", false, false},                   /* 97 (0x61) */
    {"RefreshChatList", false, false},                  /* 98 (0x62) */
    {"RefreshValueS1", false, false},                   /* 99 (0x63) */
    {"RefreshValueS2", false, false},                   /* 100 (0x64) */
    {"RefreshValueS4", false, false},                   /* 101 (0x65) */
    {"RefreshValueU1", false, false},                   /* 102 (0x66) */
    {"RefreshValueU2", false, false},                   /* 103 (0x67) */
    {"RefreshValueU4", false, false},                   /* 104 (0x68) */
    {"RefreshValueBF", false, false},                   /* 105 (0x69) */
    {"RefreshValueCH", false, false},                   /* 106 (0x6a) */
    {"GetValueU1MaxInit", true, false},                 /* 107 (0x6b) */
    {"GetValueU2MaxInit", true, false},                 /* 108 (0x6c) */
    {"GetValueU4MaxInit", true, false},                 /* 109 (0x6d) */
    {"GetValueS1MaxInit", true, false},                 /* 110 (0x6e) */
    {"GetValueS2MaxInit", true, false},                 /* 111 (0x6f) */
    {"GetValueS4MaxInit", true, false},                 /* 112 (0x70) */
    {"GetValueS1Init", true, false},                    /* 113 (0x71) */
    {"GetValueS2Init", true, false},                    /* 114 (0x72) */
    {"GetValueS4Init", true, false},                    /* 115 (0x73) */
    {"GetValueU1Init", true, false},                    /* 116 (0x74) */
    {"GetValueU2Init", true, false},                    /* 117 (0x75) */
    {"GetValueU4Init", true, false},                    /* 118 (0x76) */
    {"GetValueBFInit", true, false},                    /* 119 (0x77) */
    {"GetValueECInit", true, false},                    /* 120 (0x78) */
    {"GetStringInit", true, false},                     /* 121 (0x79) */
    {"CheckIfValueS1Init", true, false},                /* 122 (0x7a) */
    {"CheckIfValueS2Init", true, false},                /* 123 (0x7b) */
    {"CheckIfValueS4Init", true, false},                /* 124 (0x7c) */
    {"CheckIfValueU1Init", true, false},                /* 125 (0x7d) */
    {"CheckIfValueU2Init", true, false},                /* 126 (0x7e) */
    {"CheckIfValueU4Init", true, false},                /* 127 (0x7f) */
    {"CheckIfValueBFInit", true, false},                /* 128 (0x80) */
    {"CheckIfValueECInit", true, false},                /* 129 (0x81) */
    {"CheckIfValueS1", false, false},                   /* 130 (0x82) */
    {"CheckIfValueS2", false, false},                   /* 131 (0x83) */
    {"CheckIfValueS4", false, false},                   /* 132 (0x84) */
    {"CheckIfValueU1", false, false},                   /* 133 (0x85) */
    {"CheckIfValueU2", false, false},                   /* 134 (0x86) */
    {"CheckIfValueU4", false, false},                   /* 135 (0x87) */
    {"CheckIfValueBF", false, false},                   /* 136 (0x88) */
    {"CheckIfValueEC", false, false},                   /* 137 (0x89) */
    {"UnCheck", false, false},                          /* 138 (0x8a) */
    {"Check", true, false},                             /* 139 (0x8b) */
    {"GetStringIfValueS1Init", true, false},            /* 140 (0x8c) */
    {"GetStringIfValueS2Init", true, false},            /* 141 (0x8d) */
    {"GetStringIfValueS4Init", true, false},            /* 142 (0x8e) */
    {"GetStringIfValueU1Init", true, false},            /* 143 (0x8f) */
    {"GetStringIfValueU2Init", true, false},            /* 144 (0x90) */
    {"GetStringIfValueU4Init", true, false},            /* 145 (0x91) */
    {"GetStringIfValueBFInit", true, false},            /* 146 (0x92) */
    {"GetStringIfValueECInit", true, false},            /* 147 (0x93) */
    {"SetValueS1AtEnd", false, true},                   /* 148 (0x94) */
    {"SetValueS2AtEnd", false, true},                   /* 149 (0x95) */
    {"SetValueS4AtEnd", false, true},                   /* 150 (0x96) */
    {"SetValueU1AtEnd", false, true},                   /* 151 (0x97) */
    {"SetValueU2AtEnd", false, true},                   /* 152 (0x98) */
    {"SetValueU4AtEnd", false, true},                   /* 153 (0x99) */
    {"SetValueBFAtEnd", false, true},                   /* 154 (0x9a) */
    {"SetStringAtEnd", false, true},                    /* 155 (0x9b) */
    {"SetValueS1Special", false, false},                /* 156 (0x9c) */
    {"SetValueS1SpecialFrom", false, false},            /* 157 (0x9d) */
    {"SetValueS2Special", false, false},                /* 158 (0x9e) */
    {"SetValueS2SpecialFrom", false, false},            /* 159 (0x9f) */
    {"SetValueS4Special", false, false},                /* 160 (0xa0) */
    {"SetValueS4SpecialFrom", false, false},            /* 161 (0xa1) */
    {"SetValueU1Special", false, false},                /* 162 (0xa2) */
    {"SetValueU1SpecialFrom", false, false},            /* 163 (0xa3) */
    {"SetValueU2Special", false, false},                /* 164 (0xa4) */
    {"SetValueU2SpecialFrom", false, false},            /* 165 (0xa5) */
    {"SetValueU4Special", false, false},                /* 166 (0xa6) */
    {"SetValueU4SpecialFrom", false, false},            /* 167 (0xa7) */
    {"SetValueBFSpecial", false, false},                /* 168 (0xa8) */
    {"SetValueBFSpecialFrom", false, false},            /* 169 (0xa9) */
    {"SetValueECSpecial", false, false},                /* 170 (0xaa) */
    {"SetValueECSpecialFrom", false, false},            /* 171 (0xab) */
    {"SetStringSpecial", false, false},                 /* 172 (0xac) */
    {"SetStringSpecialFrom", false, false},             /* 173 (0xad) */
    {"SetFromUIStringSpecial", false, false},           /* 174 (0xae) */
    {"SetValueS1To", false, false},                     /* 175 (0xaf) */
    {"SetValueS2To", false, false},                     /* 176 (0xb0) */
    {"SetValueS4To", false, false},                     /* 177 (0xb1) */
    {"SetValueU1To", false, false},                     /* 178 (0xb2) */
    {"SetValueU2To", false, false},                     /* 179 (0xb3) */
    {"SetValueU4To", false, false},                     /* 180 (0xb4) */
    {"SetValueBFTo", false, false},                     /* 181 (0xb5) */
    {"SetValueECTo", false, false},                     /* 182 (0xb6) */
    {"SetStringTo", false, false},                      /* 183 (0xb7) */
    {"SetFromUIValueS1To", false, false},               /* 184 (0xb8) */
    {"SetFromUIValueS2To", false, false},               /* 185 (0xb9) */
    {"SetFromUIValueS4To", false, false},               /* 186 (0xba) */
    {"SetFromUIValueU1To", false, false},               /* 187 (0xbb) */
    {"SetFromUIValueU2To", false, false},               /* 188 (0xbc) */
    {"SetFromUIValueU4To", false, false},               /* 189 (0xbd) */
    {"SetFromUIBFValueTo", false, false},               /* 190 (0xbe) */
    {"SetFromUIECValueTo", false, false},               /* 191 (0xbf) */
    {"SetFromUIStringTo", false, false},                /* 192 (0xc0) */
    {"NoSpaces", true, false},                          /* 193 (0xc1) */
    {"NoLetters", true, false},                         /* 194 (0xc2) */
    {"NoNumbers", true, false},                         /* 195 (0xc3) */
    {"NoOtherChars", true, false},                      /* 196 (0xc4) */
    {"MaxCharacters", true, false},                     /* 197 (0xc5) */
    {"NoHighlight", true, false},                       /* 198 (0xc6) */
    {"EnterActions", true, false},                      /* 199 (0xc7) */
    {"ParseEndCommands", false, false},                 /* 200 (0xc8) */
    {"UISaveGame", false, false},                       /* 201 (0xc9) */
    {"UICheckSaveGame", false, false},                  /* 202 (0xca) */
    {"LoadMission", false, false},                      /* 203 (0xcb) */
    {"UILoadGame", false, false},                       /* 204 (0xcc) */
    {"GetGameSaves", true, false},                      /* 205 (0xcd) */
    {"ParseEditBox", false, false},                     /* 206 (0xce) */
    {"CopyToEditBox", false, false},                    /* 207 (0xcf) */
    {"CopyToEditBox_All", false, false},                /* 208 (0xd0) */
    {"DeleteGame", false, false},                       /* 209 (0xd1) */
    {"LoadSavedGame", false, false},                    /* 210 (0xd2) */
    {"PlaySample", false, false},                       /* 211 (0xd3) */
    {"PlayCDTrack", false, false},                      /* 212 (0xd4) */
    {"StopCDTrack", false, false},                      /* 213 (0xd5) */
    {"GetCDTracks", true, false},                       /* 214 (0xd6) */
    {"GetToggleStatus", true, false},                   /* 215 (0xd7) */
    {"ResetToggleButton", false, false},                /* 216 (0xd8) */
    {"LoadGfxIfValueU1Is", true, false},                /* 217 (0xd9) */
    {"RestartGame", false, false},                      /* 218 (0xda) */
    {"QuitMenu", false, false},                         /* 219 (0xdb) */
    {"BackMenuAndJumpTo", false, false},                /* 220 (0xdc) */
    {"BackMenu", false, false},                         /* 221 (0xdd) */
    {"GoBackMenu", false, false},                       /* 222 (0xde) */
    {"GoBackMenuAndJumpTo", false, false},              /* 223 (0xdf) */
    {"JumpToMenu", false, false},                       /* 224 (0xe0) */
    {"QuitAndJumpToMenu", false, false},                /* 225 (0xe1) */
    {"RemoveMenu", false, false},                       /* 226 (0xe2) */
    {"BackTo", false, false},                           /* 227 (0xe3) */
    {"BackToAndJumpTo", false, false},                  /* 228 (0xe4) */
};

#define COMMAND_COUNT ((int)(sizeof COMMANDS / sizeof COMMANDS[0]))

int menu_command_id(const char *name, bool *immediate)
{
    for (int code = 0; code < COMMAND_COUNT; code++) {
        if (strcmp(COMMANDS[code].name, name) == 0) {
            if (immediate != NULL) *immediate = COMMANDS[code].init;
            return code;
        }
    }
    return CMD_UNKNOWN;
}

bool menu_command_is_at_end(int code)
{
    return code >= 0 && code < COMMAND_COUNT && COMMANDS[code].at_end;
}

/* GetToken (0x475da0) / CountTokens (0x475e90) split on spaces and tabs;
   word 0 is the keyword, words 1..3 the arguments. */
static bool is_word_break(char c)
{
    return c == ' ' || c == '\t';
}

bool menu_command_parse(const char *line, MenuCommand *out, bool *immediate)
{
    memset(out, 0, sizeof *out);
    char words[4][MENU_NAME_LENGTH] = {{0}};
    const char *p = line;
    for (int word = 0; word < 4; word++) {
        while (*p && is_word_break(*p)) p++;
        if (!*p) break;
        int n = 0;
        while (*p && !is_word_break(*p)) {
            if (n < MENU_NAME_LENGTH - 1) words[word][n++] = *p;
            p++;
        }
        words[word][n] = 0;
    }
    out->id = menu_command_id(words[0], immediate);
    if (out->id == CMD_UNKNOWN) return false;
    for (int argument = 0; argument < 3; argument++) {
        memcpy(out->arguments[argument], words[argument + 1], MENU_NAME_LENGTH);
    }
    return true;
}

/* ---- look-ups ---- */

/* FindTextId (0x475f90): the text.uib row whose key matches, ignoring
   case; the scan does not stop, so the last match wins; 0 (NoText) when
   none does. */
int menu_find_text_id(const MenuSystem *menu, const char *key)
{
    int found = 0;
    for (size_t row = 0; row < menu->data->text.count; row++) {
        if (text_compare_nocase(menu->data->text.entries[row].key, key) == 0) found = (int)row;
    }
    return found;
}

static int find_text_id(const MenuSystem *menu, const char *key)
{
    return menu_find_text_id(menu, key);
}

/* The Find* accessors (0x461630..0x461a80): a widget of one class by name
   on the page shown. */
static MenuWidget *find_widget_of_type(MenuPage *page, const char *name, MenuWidgetType type)
{
    return menu_find_widget_of_type(page, name, type);
}

/* The selection word of a list box (`selected_7e8`, 1-based, 0 none). */
static int list_selection(const MenuWidget *list)
{
    return (uint16_t)list->selected;
}

/* ---- value bars ---- */

/* The bar update shared by GetValue<T>Init, RefreshValue<T> and SetValue
   (0x46ca43, 0x4654a0, 0x4780a0): unsigned clamps to the range and to the
   page's limits; a changed value moves the thumb. */
static void bar_show_value(MenuWidget *bar, uint32_t value)
{
    menu_value_bar_set(bar, value);
}

/* ---- the variable handlers (variable-commands.md) ---- */

/* The original's loops watch gGameState and gRestartGame; the port's
   application learns of a page's change through a request instead. */
static void announce_state(MenuSystem *menu, const char *name)
{
    if (strcmp(name, "gGameState") == 0) {
        int32_t state = menu_get_int(menu, name);
        if (state == GAME_STATE_QUIT) menu_request(menu, MENU_REQUEST_QUIT, NULL, 0);
        if (state == GAME_STATE_MAIN_LOOP) menu_request(menu, MENU_REQUEST_START_MISSION, menu->chosen_stem, 0);
    }
    if (strcmp(name, "gRestartGame") == 0 && menu_get_int(menu, name) != 0) {
        menu_request(menu, MENU_REQUEST_RESTART, NULL, 0);
    }
}

/* SetValue<T>To (0x465e60..0x466130): the number of `text` (atol). */
static void set_value_to(MenuSystem *menu, MenuVariableKind kind, const char *name, const char *text)
{
    int index = menu_variable_find(kind, name);
    if (index < 0) return;
    menu_variable_write(menu, kind, index, (int32_t)atol(text));
    announce_state(menu, name);
}

/* SetValueBFTo (0x4661c0) and SetValueBFSpecial (0x467330): TRUE, FALSE
   or TOGGLE; any other word does nothing. */
static void set_flag_to(MenuSystem *menu, const char *name, const char *word)
{
    int index = menu_variable_find(MENU_VARIABLE_BF, name);
    if (index < 0) return;
    if (strcmp(word, "TRUE") == 0) {
        menu_variable_write(menu, MENU_VARIABLE_BF, index, 1);
    } else if (strcmp(word, "FALSE") == 0) {
        menu_variable_write(menu, MENU_VARIABLE_BF, index, 0);
    } else if (strcmp(word, "TOGGLE") == 0) {
        menu_variable_write(menu, MENU_VARIABLE_BF, index, menu_variable_read(menu, MENU_VARIABLE_BF, index) == 0);
    }
    announce_state(menu, name);
}

/* SetValueECTo (0x466320): a u4 variable takes an enum constant's value,
   stored directly (the variable's callback is never called). */
static void set_enum_to(MenuSystem *menu, const char *name, const char *constant)
{
    int index = menu_variable_find(MENU_VARIABLE_U4, name);
    int value = menu_enum_find(constant);
    if (index < 0 || value < 0) return;
    menu_set_int(menu, menu_variable_name(MENU_VARIABLE_U4, index), (int32_t)menu_enum_value(value));
    announce_state(menu, name);
}

/* The value a widget hands to SetValue<T>Special and SetValue<T>AtEnd: a
   list box's selection less one (the one-byte kinds decrement only the
   low byte, `dec al`), a value bar's value. False for other widgets. */
static bool widget_number(const MenuWidget *widget, MenuVariableKind kind, int32_t *value)
{
    if (widget->type == WIDGET_LISTBOX && list_selection(widget) > 0) {
        int32_t selection = list_selection(widget);
        bool byte_kind = kind == MENU_VARIABLE_S1 || kind == MENU_VARIABLE_U1;
        *value = byte_kind ? (int32_t)(uint8_t)(selection - 1) : selection - 1;
        return true;
    }
    if (widget->type == WIDGET_VALUEBAR) {
        *value = widget->value;
        return true;
    }
    return false;
}

/* SetFromUIValue<T>To (0x466460..0x466840): from a list box's selection,
   a value bar, and for U1 a multi-state box. The one-byte kinds hand the
   callback the selection with only its low byte decremented. U4 matches
   the name against the U1 table and writes the U4 entry of the same
   index (0x466840, a faithful quirk). */
static void set_from_ui_value(MenuSystem *menu, MenuVariableKind kind, const char *name, const MenuWidget *widget)
{
    int index = kind == MENU_VARIABLE_U4 ? menu_variable_find(MENU_VARIABLE_U1, name) : menu_variable_find(kind, name);
    if (index < 0 || index >= menu_variable_count(kind)) return;
    int32_t value;
    if (widget->type == WIDGET_LISTBOX && list_selection(widget) > 0) {
        int32_t selection = list_selection(widget);
        bool byte_kind = kind == MENU_VARIABLE_S1 || kind == MENU_VARIABLE_U1;
        value = byte_kind ? (int32_t)((selection & 0xff00) | (uint8_t)(selection - 1)) : selection - 1;
    } else if (widget->type == WIDGET_VALUEBAR) {
        value = widget->value;
    } else if (kind == MENU_VARIABLE_U1 && widget->type == WIDGET_MULTISTATE) {
        value = (int8_t)widget->state;
    } else {
        return;
    }
    menu_variable_write(menu, kind, index, value);
}

/* SetFromUIBFValueTo (0x466910): a check box's or toggle's state. */
static void set_flag_from_ui(MenuSystem *menu, const char *name, const MenuWidget *widget)
{
    int index = menu_variable_find(MENU_VARIABLE_BF, name);
    if (index < 0) return;
    if (widget->type == WIDGET_CHECKBOX) menu_variable_write(menu, MENU_VARIABLE_BF, index, widget->checked);
    else if (widget->type == WIDGET_TOGGLE) menu_variable_write(menu, MENU_VARIABLE_BF, index, widget->toggle_state);
}

/* SetFromUIStringTo / SetFromUIStringSpecial (0x4669e0): a list box's
   selected entry or an edit box's text. */
static void set_string_from_ui(MenuSystem *menu, const char *name, const MenuWidget *widget)
{
    int index = menu_variable_find(MENU_VARIABLE_STRING, name);
    if (index < 0) return;
    if (widget->type == WIDGET_LISTBOX && list_selection(widget) > 0) {
        int row = list_selection(widget) - 1;
        if (row < widget->entry_count) menu_variable_write_string(menu, index, widget->entries[row]);
    } else if (widget->type == WIDGET_EDITBOX) {
        menu_variable_write_string(menu, index, widget->text);
    }
}

/* SetValue<T>SpecialFrom (0x466ad0..0x467270): copy one variable of the
   kind into another through the destination's callback. */
static void set_value_from(MenuSystem *menu, MenuVariableKind kind, const char *destination, const char *source)
{
    int to = menu_variable_find(kind, destination);
    int from = menu_variable_find(kind, source);
    if (to < 0 || from < 0) return;
    menu_variable_write(menu, kind, to, menu_variable_read(menu, kind, from));
}

/* SetValueU4SpecialFrom (0x467130): the source loop runs 11 times over the
   4-entry U4 table and into the string table behind it, so a string
   variable among its first 7 hands over its first four bytes. */
static void set_u4_from(MenuSystem *menu, const char *destination, const char *source)
{
    int to = menu_variable_find(MENU_VARIABLE_U4, destination);
    if (to < 0) return;
    int from = menu_variable_find(MENU_VARIABLE_U4, source);
    if (from >= 0) {
        menu_variable_write(menu, MENU_VARIABLE_U4, to, menu_variable_read(menu, MENU_VARIABLE_U4, from));
        return;
    }
    int string = menu_variable_find(MENU_VARIABLE_STRING, source);
    if (string < 0 || string >= 7) return;
    uint8_t bytes[4] = {0};
    const char *text = menu_variable_read_string(menu, string);
    size_t length = strlen(text);
    memcpy(bytes, text, length < 4 ? length + 1 : 4);
    uint32_t value = (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
    menu_variable_write(menu, MENU_VARIABLE_U4, to, (int32_t)value);
}

/* SetStringSpecialFrom (0x467520). */
static void set_string_from(MenuSystem *menu, const char *destination, const char *source)
{
    int to = menu_variable_find(MENU_VARIABLE_STRING, destination);
    int from = menu_variable_find(MENU_VARIABLE_STRING, source);
    if (to < 0 || from < 0) return;
    char copy[MENU_STRING_LENGTH];
    text_copy(copy, sizeof copy, menu_variable_read_string(menu, from));
    menu_variable_write_string(menu, to, copy);
}

/* SetString{To,Special,AtEnd} (0x4663d0, 0x467490, 0x465dd0). */
static void set_string_to(MenuSystem *menu, const char *name, const char *text)
{
    int index = menu_variable_find(MENU_VARIABLE_STRING, name);
    if (index >= 0) menu_variable_write_string(menu, index, text);
}

/* CheckIfValue<T> (0x467c10..0x468150): only a check box is tested; it is
   checked when the variable equals atoi(value) at the kind's width, and
   the result says so. CheckIfValueU1 also sets a multi-state box's state
   to the variable and answers true. Anything else answers false. */
static bool check_if_value(MenuSystem *menu, MenuVariableKind kind, MenuWidget *widget, const char *name, const char *text)
{
    if (widget->type == WIDGET_MULTISTATE && kind == MENU_VARIABLE_U1) {
        int index = menu_variable_find(kind, name);
        if (index < 0) return false;
        int state = menu_variable_read(menu, kind, index);
        /* an out-of-range state is the fatal 'SetfCurrentState()' error
           (0x468046): not reproduced, the state is left alone */
        if (state != widget->state && state < widget->state_count) widget->state = state;
        return true;
    }
    if (widget->type != WIDGET_CHECKBOX) return false;
    int index = menu_variable_find(kind, name);
    if (index < 0) return false;
    int32_t wanted = atoi(text);
    int32_t current = menu_variable_read(menu, kind, index);
    bool equal;
    switch (kind) {
    case MENU_VARIABLE_S1: equal = (int8_t)current == (int8_t)wanted; break;
    case MENU_VARIABLE_U1: equal = (uint8_t)current == (uint8_t)wanted; break;
    case MENU_VARIABLE_S2: equal = (int16_t)current == (int16_t)wanted; break;
    case MENU_VARIABLE_U2: equal = (uint16_t)current == (uint16_t)wanted; break;
    default: equal = current == wanted; break;
    }
    widget->checked = equal;
    return equal;
}

/* CheckIfValueBF (0x468230): the word must be TRUE or FALSE; any other
   word leaves the box alone and answers false. */
static bool check_if_flag(MenuSystem *menu, MenuWidget *box, const char *name, const char *word)
{
    if (box->type != WIDGET_CHECKBOX) return false;
    int index = menu_variable_find(MENU_VARIABLE_BF, name);
    if (index < 0) return false;
    int wanted;
    if (strcmp(word, "TRUE") == 0) wanted = 1;
    else if (strcmp(word, "FALSE") == 0) wanted = 0;
    else return false;
    bool equal = (uint8_t)menu_variable_read(menu, MENU_VARIABLE_BF, index) == wanted;
    box->checked = equal;
    return equal;
}

/* CheckIfValueEC (0x4683d0): a u4 variable against an enum constant. */
static bool check_if_enum(MenuSystem *menu, MenuWidget *box, const char *name, const char *constant)
{
    if (box->type != WIDGET_CHECKBOX) return false;
    int index = menu_variable_find(MENU_VARIABLE_U4, name);
    int value = menu_enum_find(constant);
    if (index < 0 || value < 0) return false;
    bool equal = (uint32_t)menu_variable_read(menu, MENU_VARIABLE_U4, index) == menu_enum_value(value);
    box->checked = equal;
    return equal;
}

static bool run_check(MenuSystem *menu, int code, MenuWidget *widget, const char *name, const char *value)
{
    switch (code) {
    case CMD_CHECK_IF_VALUE_S1: case CMD_CHECK_IF_VALUE_S1_INIT: return check_if_value(menu, MENU_VARIABLE_S1, widget, name, value);
    case CMD_CHECK_IF_VALUE_S2: case CMD_CHECK_IF_VALUE_S2_INIT: return check_if_value(menu, MENU_VARIABLE_S2, widget, name, value);
    case CMD_CHECK_IF_VALUE_S4: case CMD_CHECK_IF_VALUE_S4_INIT: return check_if_value(menu, MENU_VARIABLE_S4, widget, name, value);
    case CMD_CHECK_IF_VALUE_U1: case CMD_CHECK_IF_VALUE_U1_INIT: return check_if_value(menu, MENU_VARIABLE_U1, widget, name, value);
    case CMD_CHECK_IF_VALUE_U2: case CMD_CHECK_IF_VALUE_U2_INIT: return check_if_value(menu, MENU_VARIABLE_U2, widget, name, value);
    case CMD_CHECK_IF_VALUE_U4: case CMD_CHECK_IF_VALUE_U4_INIT: return check_if_value(menu, MENU_VARIABLE_U4, widget, name, value);
    case CMD_CHECK_IF_VALUE_BF: case CMD_CHECK_IF_VALUE_BF_INIT: return check_if_flag(menu, widget, name, value);
    default: return check_if_enum(menu, widget, name, value);
    }
}

/* GetStringIfValue<T>Init (0x468500..0x468dc0): when the variable equals
   the value, an edit box takes the string variable named by `text` (or
   nothing) and a text box shows the text.uib row `text`. */
static void string_if_value(MenuSystem *menu, MenuWidget *widget, int code, const char *name, const char *value,
                            const char *text)
{
    if (widget->type != WIDGET_EDITBOX && widget->type != WIDGET_TEXTBOX) return;
    bool equal;
    if (code == CMD_GET_STRING_IF_VALUE_EC_INIT) {
        int index = menu_variable_find(MENU_VARIABLE_U4, name);
        int constant = menu_enum_find(value);
        equal = index >= 0 && constant >= 0 &&
                (uint32_t)menu_variable_read(menu, MENU_VARIABLE_U4, index) == menu_enum_value(constant);
    } else {
        static const MenuVariableKind KINDS[] = {MENU_VARIABLE_S1, MENU_VARIABLE_S2, MENU_VARIABLE_S4, MENU_VARIABLE_U1,
                                                 MENU_VARIABLE_U2, MENU_VARIABLE_U4, MENU_VARIABLE_BF};
        MenuVariableKind kind = KINDS[code - CMD_GET_STRING_IF_VALUE_S1_INIT];
        int index = menu_variable_find(kind, name);
        if (index < 0) return;
        int32_t current = menu_variable_read(menu, kind, index);
        int32_t wanted = atoi(value);
        switch (kind) {
        case MENU_VARIABLE_S1: equal = (int8_t)current == (int8_t)wanted; break;
        case MENU_VARIABLE_U1: case MENU_VARIABLE_BF: equal = (uint8_t)current == (uint8_t)wanted; break;
        case MENU_VARIABLE_S2: equal = (int16_t)current == (int16_t)wanted; break;
        case MENU_VARIABLE_U2: equal = (uint16_t)current == (uint16_t)wanted; break;
        default: equal = current == wanted; break;
        }
    }
    if (!equal) return;
    if (widget->type == WIDGET_EDITBOX) {
        int string = menu_variable_find(MENU_VARIABLE_STRING, text);
        text_copy(widget->text, sizeof widget->text, string >= 0 ? menu_variable_read_string(menu, string) : "");
        widget->cursor = (int)strlen(widget->text);
        return;
    }
    widget->text_id = find_text_id(menu, text);
    widget->has_text_override = false;
}

/* EnterText (0x4691e0): a list box gets the text.uib string as wrapped
   rows, a text box the string variable (ZERO shows "0"), a check box its
   caption. An unknown string variable makes the original copy from
   address 0 (a crash); the port shows an empty text. */
static void enter_text(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const char *key)
{
    if (widget->type == WIDGET_LISTBOX) {
        menu_list_add_wrapped(menu, page, widget, menu_text(menu, find_text_id(menu, key)), MENU_COLOUR_TRANSPARENT);
        return;
    }
    if (widget->type == WIDGET_TEXTBOX) {
        if (strcmp(key, "ZERO") == 0) {
            menu_widget_set_text(widget, "0");
            return;
        }
        int string = menu_variable_find(MENU_VARIABLE_STRING, key);
        menu_widget_set_text(widget, string >= 0 ? menu_variable_read_string(menu, string) : "");
        return;
    }
    if (widget->type == WIDGET_CHECKBOX) widget->text_id = find_text_id(menu, key);
}

/* GetStringInit (0x46cadc): an edit box takes the string variable; a text
   box takes it too, or else the argument itself as its text, unless the
   argument is NoText, which selects the empty row 0. */
static void get_string_init(MenuSystem *menu, MenuWidget *widget, const char *name)
{
    int string = menu_variable_find(MENU_VARIABLE_STRING, name);
    if (widget->type == WIDGET_EDITBOX) {
        text_copy(widget->text, sizeof widget->text, string >= 0 ? menu_variable_read_string(menu, string) : "");
        widget->cursor = (int)strlen(widget->text);
        return;
    }
    if (widget->type != WIDGET_TEXTBOX) return;
    if (string >= 0) {
        menu_widget_set_text(widget, menu_variable_read_string(menu, string));
        return;
    }
    if (find_text_id(menu, name) == 0 && strcmp(name, "NoText") == 0) {
        widget->text_id = 0;
        widget->has_text_override = false;
        return;
    }
    menu_widget_set_text(widget, name);
}

/* GetValue<T>Init on a value bar (0x46c5ca..0x46ca7f): the variable itself
   is first clamped into the bar's range at its own width and sign (signed
   compares for S1/S2/S4, unsigned for U1/U2/U4), then the bar shows it
   with unsigned clamps, so a negative signed value ends at the maximum. */
static void get_value_init(MenuSystem *menu, MenuWidget *bar, MenuVariableKind kind, const char *name)
{
    if (bar->type != WIDGET_VALUEBAR) return;
    int index = menu_variable_find(kind, name);
    if (index < 0) return;
    const char *variable = menu_variable_name(kind, index);
    int32_t value = menu_variable_read(menu, kind, index);
    if (kind == MENU_VARIABLE_S1 || kind == MENU_VARIABLE_S2 || kind == MENU_VARIABLE_S4) {
        int32_t maximum = kind == MENU_VARIABLE_S1 ? (int8_t)bar->maximum
                        : kind == MENU_VARIABLE_S2 ? (int16_t)bar->maximum : bar->maximum;
        int32_t minimum = kind == MENU_VARIABLE_S1 ? (int8_t)bar->minimum
                        : kind == MENU_VARIABLE_S2 ? (int16_t)bar->minimum : bar->minimum;
        if (value > maximum) value = maximum;
        if (value < minimum) value = minimum;
    } else {
        if ((uint32_t)value > (uint32_t)bar->maximum) value = bar->maximum;
        if ((uint32_t)value < (uint32_t)bar->minimum) value = bar->minimum;
    }
    menu_set_int(menu, variable, value);
    bar_show_value(bar, (uint32_t)menu_variable_read(menu, kind, index));
}

/* GetValue<T>MaxInit (0x46c759..0x46c853): the bar's maximum from the
   variable (0 for a name the table does not hold). */
static void get_max_init(MenuSystem *menu, MenuWidget *bar, MenuVariableKind kind, const char *name)
{
    if (bar->type != WIDGET_VALUEBAR) return;
    int index = menu_variable_find(kind, name);
    bar->maximum = index >= 0 ? menu_variable_read(menu, kind, index) : 0;
}

/* RefreshValue<T> (0x465440..0x4659b0): a value bar shows the variable;
   RefreshValueU1 also sets a multi-state box's state; RefreshValueBF a
   check box or a toggle. */
static void refresh_value(MenuSystem *menu, MenuWidget *widget, MenuVariableKind kind, const char *name)
{
    int index = menu_variable_find(kind, name);
    if (index < 0) return;
    int32_t value = menu_variable_read(menu, kind, index);
    if (kind == MENU_VARIABLE_BF) {
        if (widget->type == WIDGET_CHECKBOX) widget->checked = (uint8_t)value != 0;
        else if (widget->type == WIDGET_TOGGLE) widget->toggle_state = (uint8_t)value != 0;
        return;
    }
    if (widget->type == WIDGET_VALUEBAR) {
        bar_show_value(widget, (uint32_t)value);
        return;
    }
    /* 0x465788: the fatal out-of-range error is not reproduced */
    if (kind == MENU_VARIABLE_U1 && widget->type == WIDGET_MULTISTATE && value < widget->state_count) {
        widget->state = value;
    }
}

/* GetEnumConstant (0x476560): a number, or a named constant. */
static bool enum_constant(const char *text, int32_t *value)
{
    int index = menu_enum_find(text);
    if (index >= 0) {
        *value = (int32_t)menu_enum_value(index);
        return true;
    }
    if (text[0] == '-' || isdigit((unsigned char)text[0])) {
        *value = atoi(text);
        return true;
    }
    return false;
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
   NTFS); the port sorts the names so every file system gives that order.
   The row's file for PlayCDTrack is GetMusicFileName's (0x45e8d0): the
   row-th file of the same walk without the music_ filter. With the shipped
   music folder OPTIONS.AUD and SCORE.AUD have no music_ text, so the rows
   from "Plotting" on play an earlier file than their title (owner decision 24,
   2026-11-13: the port no longer plays the row's own file). */
static void fill_track_list(MenuSystem *menu, MenuPage *page, MenuWidget *list)
{
    /* 0x45e6f9: nothing without the sound system; the port has no music without a music directory */
    if (menu->music_directory[0] == 0) return;
    menu_list_clear(list);
    int playing = -1;
    TrackListing *listing = calloc(1, sizeof *listing);
    if (listing == NULL) return;
    file_list_directory(menu->music_directory, ".aud", list_track, listing);
    qsort(listing->stems, (size_t)listing->count, sizeof listing->stems[0], compare_stems);
    for (int i = 0; i < listing->count; i++) {
        char key[MENU_NAME_LENGTH];
        snprintf(key, sizeof key, "music_%s", listing->stems[i]);
        int id = menu_find_text_id(menu, key);
        if (id == 0) continue;
        menu_list_add(menu, page, list, menu_text(menu, id), MENU_COLOUR_TRANSPARENT);
        int row = list->entry_count - 1;
        if (row >= 0 && row < MENU_LIST_ENTRIES) {
            /* the row-th file of the unfiltered walk; row <= i, so it exists */
            text_copy(menu->track_stems[row], sizeof menu->track_stems[0], listing->stems[row]);
        }
        if (menu->playing_track != NULL && text_compare_nocase(menu->playing_track, listing->stems[i]) == 0) {
            playing = list->entry_count;
        }
    }
    free(listing);
    /* 0x45e8a0: the track playing is selected, as a click would select it */
    if (playing != -1) menu_list_set_current_row(menu, page, list, playing, false);
}

void menu_save_file_path(MenuSystem *menu, int slot, char *out, size_t out_size)
{
    bool skirmish = menu_get_int(menu, "gGameType") == GAME_TYPE_SKIRMISH;
    snprintf(out, out_size, "%s/%c%d.SAV", menu->save_directory, skirmish ? 'P' : 'S', slot);
}

/* Whether a save file can be opened (ResFopen "r"). */
static bool save_file_exists(MenuSystem *menu, int slot)
{
    char path[1200];
    menu_save_file_path(menu, slot, path, sizeof path);
    FILE *file = fopen(path, "rb");
    if (file == NULL) return false;
    fclose(file);
    return true;
}

bool menu_has_save_in_slot0(MenuSystem *menu)
{
    return save_file_exists(menu, 0);
}

/* GetGameSaves (0x45db60): one entry per save file of the game type (S<n>
   for a campaign, P<n> for a skirmish), slot 0 upwards until a slot
   cannot be opened; the entry's data word is its slot, a save made in a
   mission is white (every save of the port is). The list is not cleared
   first. A file the port cannot read (another version) shows no
   description. */
static void fill_save_list(MenuSystem *menu, MenuPage *page, MenuWidget *list)
{
    MenuColour white = menu_colour(menu, "White");
    for (int slot = 0; save_file_exists(menu, slot); slot++) {
        char path[1200];
        menu_save_file_path(menu, slot, path, sizeof path);
        SaveHeader header;
        const char *description = save_game_read_header(path, &header) ? header.description : "";
        menu_list_add_entry(menu, page, list, description, white, (uint32_t)slot);
    }
}


/* ---- the skirmish map list (map-list.md) ---- */

/* CListBox::SetCurrentRow (0x46fed0) from code. */
static void list_set_current_row(MenuSystem *menu, MenuPage *page, MenuWidget *list, int row)
{
    menu_list_set_current_row(menu, page, list, row, false);
}

/* SetNetMap (0x47b380): the map name and its description; a name without
   a map_<name> text, or none, leaves gNetMap empty and 'NoMapSelected'. */
static void set_net_map(MenuSystem *menu, const char *map)
{
    char key[MENU_NAME_LENGTH];
    snprintf(key, sizeof key, "map_%s", map);
    bool known = map[0] != 0 && find_text_id(menu, key) != 0;
    menu_set_string(menu, "gNetMap", known ? map : "");
    menu_set_string(menu, "gNetMapDesc", menu_text(menu, find_text_id(menu, known ? key : "NoMapSelected")));
}

void menu_command_reset_net_map(MenuSystem *menu)
{
    set_net_map(menu, "");
}

/* Whether <maps>/<name>.map exists (the _findfirst test of 0x462590). */
static bool map_file_exists(const MenuSystem *menu, const char *name)
{
    char directory[1024], file[MENU_NAME_LENGTH + 8], path[1200];
    file_path_join(directory, sizeof directory, menu->data_directory, "maps");
    snprintf(file, sizeof file, "%s.map", name);
    return file_find_nocase(directory, file, path, sizeof path);
}

/* The first visible row after a selection (0x462711..0x46275b): the row
   above the selection, held inside 0..count - visible rows with 16-bit
   arithmetic. */
static void scroll_to_selection(MenuWidget *list, int selected, int visible_rows)
{
    int16_t top = (int16_t)(selected - 1);
    if (top < 0) {
        top = 0;
    } else {
        int room = (int)(uint16_t)list->entry_count - (int)(uint16_t)visible_rows;
        if ((int)top > room) top = (int16_t)(list->entry_count - visible_rows);
    }
    if (top < 0) top = 0;
    menu_list_scroll_to(list, top);
}

/* The first row after the selection keepers pick row 1 (0x479040,
   0x479446): count - rows when the list is shorter than its rows, never
   below 0, so always the top (the scroll reset quirk). */
static void scroll_to_top(MenuWidget *list)
{
    int16_t top = 0;
    if ((int)(uint16_t)list->entry_count - (int)(uint16_t)list->rows < 0) top = (int16_t)(list->entry_count - list->rows);
    if (top < 0) top = 0;
    menu_list_scroll_to(list, top);
}

/* GetMapList (0x462590): every map_<name> text whose map file exists, in
   text-table order and in white; the current map is selected and scrolled
   into view, or else the first map becomes the current one. */
static void fill_map_list(MenuSystem *menu, MenuPage *page, MenuWidget *list)
{
    menu_list_clear(list);
    int selected = -1;
    char first[MENU_NAME_LENGTH] = "";
    const char *current = menu_get_string(menu, "gNetMap");
    MenuColour white = menu_colour(menu, "White");
    for (size_t row = 0; row < menu->data->text.count; row++) {
        const char *key = menu->data->text.entries[row].key;
        if (strncmp(key, "map_", 4) != 0 || !map_file_exists(menu, key + 4)) continue;
        if (first[0] == 0) text_copy(first, sizeof first, key + 4);
        menu_list_add(menu, page, list, menu->data->text.entries[row].value, white);
        if (current != NULL && strcmp(current, key + 4) == 0) selected = list->entry_count;
    }
    if (selected == -1) {
        /* with no map at all the original passes an unset buffer
           (0x46283d); the port passes an empty name */
        set_net_map(menu, first);
        list_set_current_row(menu, page, list, 1);
        return;
    }
    list_set_current_row(menu, page, list, selected);
    scroll_to_selection(list, selected, menu_list_visible_rows(menu, list));
}

/* The chosenMap text box shows the description when it differs. */
static void show_chosen_map(MenuSystem *menu, MenuPage *page)
{
    MenuWidget *chosen = find_widget_of_type(page, "chosenMap", WIDGET_TEXTBOX);
    const char *description = menu_get_string(menu, "gNetMapDesc");
    if (chosen == NULL || description == NULL) return;
    if (chosen->has_text_override && strcmp(chosen->text, description) == 0) return;
    menu_widget_set_text(chosen, description);
}

/* gNetMap and gNetMapDesc from the selected row: the first text whose
   string equals the row's (any key), its key past "map_". */
static void take_map_row(MenuSystem *menu, MenuPage *page, const MenuWidget *list)
{
    int row = list_selection(list) - 1;
    if (row < 0 || row >= list->entry_count) return;
    for (size_t text = 0; text < menu->data->text.count; text++) {
        const UibEntry *entry = &menu->data->text.entries[text];
        if (strcmp(entry->value, list->entries[row]) != 0) continue;
        menu_set_string(menu, "gNetMap", strlen(entry->key) >= 4 ? entry->key + 4 : "");
        menu_set_string(menu, "gNetMapDesc", entry->value);
        show_chosen_map(menu, page);
        return;
    }
}

/* MapListTakeSelection (0x478ed0, GetMapFromList). The network messages
   of its tail need a session object and do nothing in a skirmish. */
static void map_list_take_selection(MenuSystem *menu, MenuPage *page, MenuWidget *list)
{
    if (list_selection(list) > 0) {
        take_map_row(menu, page, list);
        return;
    }
    if (list->entry_count == 0) {
        menu_set_string(menu, "gNetMap", "");
        menu_set_string(menu, "gNetMapDesc", menu_text(menu, find_text_id(menu, "NoMapSelected")));
        show_chosen_map(menu, page);
        return;
    }
    list_set_current_row(menu, page, list, 1);
    scroll_to_top(list);
    take_map_row(menu, page, list);
}

/* ListBoxEnsureSelection (0x4793f0 StaySelected, 0x479520
   StaySelectedSpecial): a list without a selection takes row 1 and
   scrolls to the top. */
static void list_ensure_selection(MenuSystem *menu, MenuPage *page, MenuWidget *list)
{
    if (list->type != WIDGET_LISTBOX || list_selection(list) != 0 || list->entry_count == 0) return;
    list_set_current_row(menu, page, list, 1);
    scroll_to_top(list);
}

/* ---- the save, load and delete pages (save-and-load-pages.md) ---- */

/* The list's selection: an empty-slot list holds the empty slot as entry
   0, which a click selects as 0 (0x470572). */
static int save_list_selection(const MenuWidget *list)
{
    return list_selection(list);
}

/* The save rows of a list (the original's items 1..count-1 of an
   empty-slot list), compared ignoring case with the description. */
static bool description_taken(const MenuWidget *list, const char *text)
{
    for (int row = 1; row < list->entry_count; row++) {
        if (text_compare_nocase(text, list->entries[row]) == 0) return true;
    }
    return false;
}

/* UISaveGame (0x45cf90) on the SAVE page's list and edit box: the slot is
   the selection, else a new one, and a description equal to a row takes
   that row's slot; the empty slot shifts it down by one. A new slot
   shifts every save up, an old one is overwritten after the newer ones
   moved up; the save goes to slot 0. The free-space test of
   GetDiskFreeSpace is not made. */
static void ui_save_game(MenuSystem *menu, const char *list_name, const char *edit_name, bool go_back_two)
{
    MenuPage *save_page = menu_find_page(menu, "SAVE");
    MenuWidget *edit = find_widget_of_type(save_page, edit_name, WIDGET_EDITBOX);
    MenuWidget *list = find_widget_of_type(save_page, list_name, WIDGET_LISTBOX);
    if (edit == NULL || list == NULL || edit->text[0] == 0) return;
    int selected = save_list_selection(list);
    int slot = selected > 0 ? selected - 1 : list->entry_count;
    for (int row = 1; row < list->entry_count; row++) {
        if (text_compare_nocase(edit->text, list->entries[row]) == 0) slot = row;
    }
    if (list->empty_slot) slot = (uint16_t)(slot - 1);
    bool new_slot = slot + 1 == list->entry_count;
    menu_request(menu, MENU_REQUEST_SAVE_SLOT, edit->text, new_slot ? -1 : slot);
    menu_list_add(menu, save_page, list, edit->text, MENU_COLOUR_TRANSPARENT);
    menu_request(menu, MENU_REQUEST_HOUSE_VOICE, "GAMESAVED", 0);
    if (go_back_two) menu_navigate(menu, NAV_GO_BACK, "2", NULL, 2);
    else menu_navigate(menu, NAV_BACK, "", NULL, 0);
}

/* UICheckSaveGame (0x45ce60): no description asks for one; a description
   already on the list or a chosen row asks to overwrite; else it saves. */
static void ui_check_save_game(MenuSystem *menu, MenuPage *page, const char *list_name, const char *edit_name)
{
    MenuWidget *edit = find_widget_of_type(page, edit_name, WIDGET_EDITBOX);
    MenuWidget *list = find_widget_of_type(page, list_name, WIDGET_LISTBOX);
    if (edit == NULL || list == NULL) return;
    if (edit->text[0] == 0) {
        menu_navigate(menu, NAV_JUMP, "SAVE_DESC", NULL, 0);
        return;
    }
    if (!description_taken(list, edit->text) && save_list_selection(list) == 0) {
        ui_save_game(menu, list_name, edit_name, false);
        return;
    }
    menu_navigate(menu, NAV_JUMP, "CONFIRM_OVERWRITE", NULL, 0);
}

/* UILoadGame (0x45d8b0): a full save (a white row) loads; from the menus
   the menus close first (QuitMenu when nothing is queued), in a mission
   it loads at once and the house voice says so. Restart points (rows in
   the list's own colour) are not made by the port (docs). */
static void ui_load_game(MenuSystem *menu, MenuPage *page, const char *list_name)
{
    for (int i = 0; i < page->widget_count; i++) {
        MenuWidget *list = &page->widgets[i];
        if (list->type != WIDGET_LISTBOX || strcmp(list->name, list_name) != 0 || list_selection(list) == 0) continue;
        int slot = list_selection(list) - 1;
        bool in_mission = menu_get_int(menu, "gGameState") == GAME_STATE_MAIN_LOOP;
        menu_set_int(menu, "gLoadFileID", slot);
        menu_set_int(menu, "gLoadSavedGame", in_mission ? 0 : 1);
        menu_set_int(menu, "gGameState", GAME_STATE_MAIN_LOOP);
        menu_request(menu, MENU_REQUEST_LOAD_SLOT, in_mission ? "GAMELOADED" : "", slot);
        menu_navigate_if_idle(menu, NAV_QUIT, "", NULL, 0);
    }
}

/* DeleteGame (0x45e220): the named list of the page below the top loses
   its selected save (the files after it move down one), and the
   confirmation page closes (BackMenu, queued whatever is pending). */
static void delete_game(MenuSystem *menu, const char *list_name)
{
    MenuPage *below = menu->page_count >= 2 ? menu->pages[menu->page_count - 2] : NULL;
    for (int i = 0; below != NULL && i < below->widget_count; i++) {
        MenuWidget *list = &below->widgets[i];
        if (list->type != WIDGET_LISTBOX || strcmp(list->name, list_name) != 0 || list_selection(list) == 0) continue;
        int slot = list_selection(list) - 1;
        menu_request(menu, MENU_REQUEST_DELETE_SLOT, NULL, slot);
        menu_list_delete_selected(menu, below, list);
    }
    menu_navigate(menu, NAV_BACK, "", NULL, 0);
}

/* ---- RunInitCommand (0x46c420) ---- */

void menu_command_immediate(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const MenuCommand *command)
{
    const char *a0 = command->arguments[0], *a1 = command->arguments[1], *a2 = command->arguments[2];
    int code = command->id;
    switch (code) {
    case CMD_LOAD_GFX_IF_VALUE_U1_IS: {
        /* 0x45ec10: a group box takes the picture when the U1 variable equals the value */
        if (widget->type != WIDGET_GROUPBOX) return;
        int index = menu_variable_find(MENU_VARIABLE_U1, a1);
        if (index < 0 || atoi(a2) != (uint8_t)menu_variable_read(menu, MENU_VARIABLE_U1, index)) return;
        menu_group_box_set_picture(menu, page, widget, a0);
        return;
    }
    case CMD_GET_MAP_LIST:
        if (widget->type == WIDGET_LISTBOX) fill_map_list(menu, page, widget);
        return;
    case CMD_STAY_SELECTED:
        list_ensure_selection(menu, page, widget);
        return;
    case CMD_REDRAW_EACH_TIME: widget->redraw_each_time = true; return;
    case CMD_GRAB_BGD_EACH_TIME: widget->grab_background = true; return;
    case CMD_ENTER_TEXT: enter_text(menu, page, widget, a0); return;
    case CMD_SET_ON_IF:
    case CMD_SET_OFF_IF: {
        /* 0x45c850 / 0x45c8f0: a toggle switches on (off) when the S2 variable equals the value */
        if (widget->type != WIDGET_TOGGLE) return;
        int index = menu_variable_find(MENU_VARIABLE_S2, a0);
        if (index >= 0 && (int16_t)menu_variable_read(menu, MENU_VARIABLE_S2, index) == atoi(a1)) {
            widget->toggle_state = code == CMD_SET_ON_IF;
        }
        return;
    }
    case CMD_CHECK:
        if (widget->type == WIDGET_CHECKBOX) widget->checked = true;
        return;
    case CMD_GET_VALUE_S1_INIT: get_value_init(menu, widget, MENU_VARIABLE_S1, a0); return;
    case CMD_GET_VALUE_S2_INIT: get_value_init(menu, widget, MENU_VARIABLE_S2, a0); return;
    case CMD_GET_VALUE_S4_INIT: get_value_init(menu, widget, MENU_VARIABLE_S4, a0); return;
    case CMD_GET_VALUE_U1_INIT: get_value_init(menu, widget, MENU_VARIABLE_U1, a0); return;
    case CMD_GET_VALUE_U2_INIT: get_value_init(menu, widget, MENU_VARIABLE_U2, a0); return;
    case CMD_GET_VALUE_U4_INIT: get_value_init(menu, widget, MENU_VARIABLE_U4, a0); return;
    case CMD_GET_VALUE_U1_MAX_INIT: get_max_init(menu, widget, MENU_VARIABLE_U1, a0); return;
    case CMD_GET_VALUE_U2_MAX_INIT: get_max_init(menu, widget, MENU_VARIABLE_U2, a0); return;
    case CMD_GET_VALUE_U4_MAX_INIT: get_max_init(menu, widget, MENU_VARIABLE_U4, a0); return;
    case CMD_GET_VALUE_S1_MAX_INIT: get_max_init(menu, widget, MENU_VARIABLE_S1, a0); return;
    case CMD_GET_VALUE_S2_MAX_INIT: get_max_init(menu, widget, MENU_VARIABLE_S2, a0); return;
    case CMD_GET_VALUE_S4_MAX_INIT: get_max_init(menu, widget, MENU_VARIABLE_S4, a0); return;
    case CMD_GET_VALUE_EC_INIT: {
        /* 0x46cab4: an animation takes the mode; an unknown name is 0 */
        if (widget->type != WIDGET_ANIMATION) return;
        int index = menu_enum_find(a0);
        menu_animation_set_mode(widget, index >= 0 ? (int)menu_enum_value(index) : 0);
        return;
    }
    case CMD_GET_STRING_INIT: get_string_init(menu, widget, a0); return;
    case CMD_CHECK_IF_VALUE_S1_INIT: case CMD_CHECK_IF_VALUE_S2_INIT: case CMD_CHECK_IF_VALUE_S4_INIT:
    case CMD_CHECK_IF_VALUE_U1_INIT: case CMD_CHECK_IF_VALUE_U2_INIT: case CMD_CHECK_IF_VALUE_U4_INIT:
    case CMD_CHECK_IF_VALUE_BF_INIT: case CMD_CHECK_IF_VALUE_EC_INIT:
        run_check(menu, code, widget, a0, a1);      /* the answer is not used */
        return;
    case CMD_GET_STRING_IF_VALUE_S1_INIT: case CMD_GET_STRING_IF_VALUE_S2_INIT: case CMD_GET_STRING_IF_VALUE_S4_INIT:
    case CMD_GET_STRING_IF_VALUE_U1_INIT: case CMD_GET_STRING_IF_VALUE_U2_INIT: case CMD_GET_STRING_IF_VALUE_U4_INIT:
    case CMD_GET_STRING_IF_VALUE_BF_INIT: case CMD_GET_STRING_IF_VALUE_EC_INIT:
        string_if_value(menu, widget, code, a0, a1, a2);
        return;
    case CMD_NO_SPACES: if (widget->type == WIDGET_EDITBOX) widget->edit_flags |= 1; return;
    case CMD_NO_LETTERS: if (widget->type == WIDGET_EDITBOX) widget->edit_flags |= 4; return;
    case CMD_NO_NUMBERS: if (widget->type == WIDGET_EDITBOX) widget->edit_flags |= 2; return;
    case CMD_NO_OTHER_CHARS: if (widget->type == WIDGET_EDITBOX) widget->edit_flags |= 8; return;
    case CMD_MAX_CHARACTERS:
        /* +0xab2 is a 16-bit count; the port's buffer bounds it */
        if (widget->type != WIDGET_EDITBOX) return;
        widget->max_characters = (int16_t)atoi(a0);
        if (widget->max_characters < 0 || widget->max_characters >= MENU_STRING_LENGTH) widget->max_characters = MENU_STRING_LENGTH - 1;
        return;
    case CMD_NO_HIGHLIGHT: if (widget->type == WIDGET_LISTBOX) widget->no_highlight = true; return;
    case CMD_ENTER_ACTIONS: if (widget->type == WIDGET_BUTTON) widget->enter_actions = true; return;
    case CMD_GET_GAME_SAVES: if (widget->type == WIDGET_LISTBOX) fill_save_list(menu, page, widget); return;
    case CMD_GET_CD_TRACKS: if (widget->type == WIDGET_LISTBOX) fill_track_list(menu, page, widget); return;
    case CMD_GET_TOGGLE_STATUS: {
        /* 0x45ea50: OFF with the flag set, or ON with it clear, flips the toggle once */
        if (widget->type != WIDGET_TOGGLE) return;
        int index = menu_variable_find(MENU_VARIABLE_BF, a0);
        if (index < 0) return;
        bool flag = (uint8_t)menu_variable_read(menu, MENU_VARIABLE_BF, index) != 0;
        if ((strcmp(a1, "OFF") == 0 && flag) || (strcmp(a1, "ON") == 0 && !flag)) widget->toggle_state = !widget->toggle_state;
        return;
    }
    default:
        /* GetValueBFInit (0x77) has no case; GetComPorts, LoadPhoneInfo,
           LoadUserNames, EnterLobby and GetLobbyList are network lists */
        return;
    }
}

/* ---- RunCommands (0x46ac70) ---- */

/* The at-end pass (0x46af91..0x46b1ed): the widget's value goes to the
   variable; a checked check box hands over its command's number. */
static void run_at_end(MenuSystem *menu, MenuWidget *widget, const MenuCommand *command)
{
    static const MenuVariableKind KINDS[] = {MENU_VARIABLE_S1, MENU_VARIABLE_S2, MENU_VARIABLE_S4,
                                             MENU_VARIABLE_U1, MENU_VARIABLE_U2, MENU_VARIABLE_U4};
    const char *name = command->arguments[0];
    if (command->id == CMD_SET_VALUE_BF_AT_END) {
        int index = menu_variable_find(MENU_VARIABLE_BF, name);
        if (widget->type == WIDGET_CHECKBOX && index >= 0) menu_variable_write(menu, MENU_VARIABLE_BF, index, widget->checked);
        return;
    }
    if (command->id == CMD_SET_STRING_AT_END) {
        if (widget->type == WIDGET_EDITBOX) set_string_to(menu, name, widget->text);
        return;
    }
    MenuVariableKind kind = KINDS[command->id - CMD_SET_VALUE_S1_AT_END];
    int32_t value;
    if (!widget_number(widget, kind, &value)) {
        if (widget->type != WIDGET_CHECKBOX || !widget->checked) return;
        value = (int32_t)atol(command->arguments[1]);
    }
    int index = menu_variable_find(kind, name);
    if (index >= 0) menu_variable_write(menu, kind, index, value);
}

/* LoadMission (0x45d430): a campaign stem sets the house and the mission
   and jumps to the house's mission film, whose pages lead on to the
   briefing and the start; otherwise the LOADING page. */
void menu_command_load_mission(MenuSystem *menu, const char *stem)
{
    text_copy(menu->chosen_stem, sizeof menu->chosen_stem, stem);
    if (menu_get_int(menu, "gGameType") != GAME_TYPE_CAMPAIGN) {
        if (!menu_is_open(menu, "LOADING")) menu_navigate(menu, NAV_JUMP, "LOADING", NULL, 0);
        return;
    }
    static const char *const FILMS[3] = {"MVE_ATREIDES%d", "MVE_HARKONNEN%d", "MVE_ORDOS%d"};
    int mission = atoi(stem[0] != 0 ? stem + 1 : stem);
    menu_set_int(menu, "gMissionNumber", mission);
    int house = -1;
    switch (toupper((unsigned char)stem[0])) {
    case 'A': house = 0; break;
    case 'H': house = 1; break;
    case 'O': house = 2; break;
    default: break;
    }
    if (house < 0) return;
    menu_set_int(menu, "gSideId", house);
    char film[32];
    snprintf(film, sizeof film, FILMS[house], mission);
    menu_navigate(menu, NAV_JUMP, film, NULL, 0);
}

static void load_mission(MenuSystem *menu, const char *stem)
{
    menu_command_load_mission(menu, stem);
}

/* The commands of the main switch (0x46b21a..0x46bc76). False ends the
   widget's list. */
static bool run_command(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const MenuCommand *command)
{
    const char *a0 = command->arguments[0], *a1 = command->arguments[1];
    int code = command->id;
    switch (code) {
    case CMD_SET_LANGUAGE_TO:
        menu_request(menu, MENU_REQUEST_LANGUAGE, a0, 0);
        return true;
    case CMD_RETRY_CD:
        /* 0x47ab60: the CD is always found, so BackMenu is queued */
        menu_navigate(menu, NAV_BACK, "", NULL, 0);
        return true;
    case CMD_NO_CD_SO_QUIT:
        /* 0x47ab90: gGameState = 5 ends the program loop */
        menu_set_int(menu, "gGameState", GAME_STATE_QUIT);
        menu_request(menu, MENU_REQUEST_QUIT, NULL, 0);
        return true;
    case CMD_DUNE2000_CD_CHECK:
        if (!menu->cd_check_passed) {
            menu_navigate(menu, NAV_JUMP, "CD_REQUIRED", NULL, 0);
            return false;
        }
        return true;
    case CMD_SET_EDIT_FOCUS:
        if (widget->type == WIDGET_EDITBOX) {
            widget->focused = false;
            MenuWidget *box = find_widget_of_type(page, a0, WIDGET_EDITBOX);
            if (box != NULL && !box->focused) {
                box->focused = true;
                box->cursor = (int)strlen(box->text);
            }
        }
        /* falls through - no break in the binary (0x46b409) */
    case CMD_DISABLE_THIS:
        if (code == CMD_DISABLE_THIS || code == CMD_SET_EDIT_FOCUS) {
            if (widget->type == WIDGET_BUTTON) widget->disabled = true;
        }
        /* falls through into CheckIfValueS1 with the record's own arguments */
        return check_if_value(menu, MENU_VARIABLE_S1, widget, a0, a1);
    case CMD_CHECK_IF_VALUE_S1: case CMD_CHECK_IF_VALUE_S2: case CMD_CHECK_IF_VALUE_S4: case CMD_CHECK_IF_VALUE_U1:
    case CMD_CHECK_IF_VALUE_U2: case CMD_CHECK_IF_VALUE_U4: case CMD_CHECK_IF_VALUE_BF: case CMD_CHECK_IF_VALUE_EC:
        return run_check(menu, code, widget, a0, a1);
    case CMD_UNCHECK: {
        /* 0x45c3c0 */
        MenuWidget *box = find_widget_of_type(page, a0, WIDGET_CHECKBOX);
        if (box != NULL) box->checked = false;
        return true;
    }
    case CMD_REMOVE_STRING_IN_LIST:
        /* 0x45c620: every list of that name loses its selected entry */
        for (int i = 0; i < page->widget_count; i++) {
            MenuWidget *list = &page->widgets[i];
            if (list->type != WIDGET_LISTBOX || strcmp(list->name, a0) != 0) continue;
            menu_list_delete_selected(menu, page, list);
        }
        return true;
    case CMD_SET_STRING_IN_TEXTBOX:
        /* 0x45c6b0: SetStringInTextBox text box -> the text box arg2 shows row arg1 */
        for (int i = 0; i < page->widget_count; i++) {
            MenuWidget *box = &page->widgets[i];
            if (box->type != WIDGET_TEXTBOX || strcmp(box->name, a1) != 0) continue;
            box->text_id = find_text_id(menu, a0);
            box->has_text_override = false;
        }
        return true;
    case CMD_SET_IF_ON:
    case CMD_SET_IF_OFF: {
        /* 0x45c770 / 0x45c7e0: a toggle stores atoi(value) into an S2
           variable, a 16-bit write without the callback */
        if (widget->type != WIDGET_TOGGLE || widget->toggle_state != (code == CMD_SET_IF_ON)) return true;
        int index = menu_variable_find(MENU_VARIABLE_S2, a0);
        if (index >= 0) menu_set_int(menu, menu_variable_name(MENU_VARIABLE_S2, index), (int16_t)atoi(a1));
        return true;
    }
    case CMD_SET_ANIMATION_STATE: {
        /* 0x45ca40 */
        MenuWidget *anim = find_widget_of_type(page, a0, WIDGET_ANIMATION);
        int32_t mode;
        if (anim != NULL && enum_constant(a1, &mode)) menu_animation_set_mode(anim, mode);
        return true;
    }
    case CMD_JUMP_IF_SELECTED: {
        /* 0x4691a0: queued unconditionally */
        MenuWidget *list = find_widget_of_type(page, a0, WIDGET_LISTBOX);
        if (list != NULL && list_selection(list) > 0) menu_navigate(menu, NAV_JUMP, a1, NULL, 0);
        return true;
    }
    case CMD_EDIT_BOX_EMPTY: {
        /* 0x47b260: an empty or missing edit box ends the list */
        MenuWidget *edit = find_widget_of_type(page, a0, WIDGET_EDITBOX);
        return edit != NULL && edit->text[0] != 0;
    }
    case CMD_FORCE_BUTTON_DOWN: {
        /* 0x47b2a0, run only by an edit box: CButton::Flash of the named button */
        if (widget->type != WIDGET_EDITBOX) return true;
        MenuWidget *button = find_widget_of_type(page, a0, WIDGET_BUTTON);
        if (button != NULL) {
            button->flashing = true;
            button->flash_start_ms = menu->now_ms;
        }
        return true;
    }
    case CMD_START_GAME: {
        /* 0x461fc0: a skirmish sets GameStateMainLoop and loads gNetMap;
           the rest needs a network session. An empty map name, which the
           original would hand to LoadMission, starts nothing in the port. */
        if (menu_get_int(menu, "gGameType") != GAME_TYPE_SKIRMISH) return true;
        const char *map = menu_get_string(menu, "gNetMap");
        if (map == NULL || map[0] == 0) return true;
        menu_set_int(menu, "gGameState", GAME_STATE_MAIN_LOOP);
        menu_request(menu, MENU_REQUEST_START_MISSION, map, 1);
        return true;
    }
    case CMD_PREVIOUS_MISSION: {
        /* 0x415200: only above mission 1 */
        int mission = menu_get_int(menu, "gMissionNumber");
        if (mission > 1) {
            menu_set_int(menu, "gMissionNumber", mission - 1);
            menu_navigate(menu, NAV_BACK_AND_JUMP, "GLOBE", NULL, 0);
        }
        return true;
    }
    case CMD_NEXT_MISSION: {
        /* 0x415230: only below mission 9 */
        int mission = menu_get_int(menu, "gMissionNumber");
        if (mission < 9) {
            menu_set_int(menu, "gMissionNumber", mission + 1);
            menu_navigate(menu, NAV_BACK_AND_JUMP, "GLOBE", NULL, 0);
        }
        return true;
    }
    case CMD_SET_VALUE_S1_TO: set_value_to(menu, MENU_VARIABLE_S1, a0, a1); return true;
    case CMD_SET_VALUE_S2_TO: set_value_to(menu, MENU_VARIABLE_S2, a0, a1); return true;
    case CMD_SET_VALUE_S4_TO: set_value_to(menu, MENU_VARIABLE_S4, a0, a1); return true;
    case CMD_SET_VALUE_U1_TO: set_value_to(menu, MENU_VARIABLE_U1, a0, a1); return true;
    case CMD_SET_VALUE_U2_TO: set_value_to(menu, MENU_VARIABLE_U2, a0, a1); return true;
    case CMD_SET_VALUE_U4_TO: set_value_to(menu, MENU_VARIABLE_U4, a0, a1); return true;
    case CMD_SET_VALUE_BF_TO: set_flag_to(menu, a0, a1); return true;
    case CMD_SET_VALUE_EC_TO: set_enum_to(menu, a0, a1); return true;
    case CMD_SET_STRING_TO: set_string_to(menu, a0, a1); return true;
    case CMD_SET_FROM_UI_VALUE_S1_TO: set_from_ui_value(menu, MENU_VARIABLE_S1, a0, widget); return true;
    case CMD_SET_FROM_UI_VALUE_S2_TO: set_from_ui_value(menu, MENU_VARIABLE_S2, a0, widget); return true;
    case CMD_SET_FROM_UI_VALUE_S4_TO: set_from_ui_value(menu, MENU_VARIABLE_S4, a0, widget); return true;
    case CMD_SET_FROM_UI_VALUE_U1_TO: set_from_ui_value(menu, MENU_VARIABLE_U1, a0, widget); return true;
    case CMD_SET_FROM_UI_VALUE_U2_TO: set_from_ui_value(menu, MENU_VARIABLE_U2, a0, widget); return true;
    case CMD_SET_FROM_UI_VALUE_U4_TO: set_from_ui_value(menu, MENU_VARIABLE_U4, a0, widget); return true;
    case CMD_SET_FROM_UI_BF_VALUE_TO: set_flag_from_ui(menu, a0, widget); return true;
    case CMD_SET_FROM_UI_EC_VALUE_TO: return true;     /* 0x4669d0 is empty */
    case CMD_SET_FROM_UI_STRING_TO: set_string_from_ui(menu, a0, widget); return true;
    case CMD_PARSE_END_COMMANDS:
        menu_command_parse_end(menu, page, widget);
        return true;
    case CMD_UI_SAVE_GAME:
        ui_save_game(menu, a0, a1, true);
        return true;
    case CMD_UI_CHECK_SAVE_GAME:
        ui_check_save_game(menu, page, a0, a1);
        return true;
    case CMD_LOAD_MISSION:
        load_mission(menu, a0);
        return true;
    case CMD_UI_LOAD_GAME:
        ui_load_game(menu, page, a0);
        return true;
    case CMD_PARSE_EDIT_BOX:
        /* 0x45dcc0: the named edit box runs its commands when it holds text, or always on the SAVE page */
        for (int i = 0; i < page->widget_count; i++) {
            MenuWidget *edit = &page->widgets[i];
            if (edit->type != WIDGET_EDITBOX || strcmp(edit->name, a0) != 0) continue;
            MenuPage *top = menu_top(menu);
            if (edit->text[0] != 0 || (top != NULL && strcmp(top->name, "SAVE") == 0)) {
                menu_run_commands(menu, page, edit, false);
            }
        }
        return true;
    case CMD_DELETE_GAME:
        delete_game(menu, a0);
        return true;
    case CMD_PLAY_CD_TRACK: {
        /* 0x45e610: play the selected row's file (GetMusicFileName 0x45e8d0,
           see fill_track_list) and remember its stem */
        MenuWidget *list = find_widget_of_type(page, a0, WIDGET_LISTBOX);
        if (list == NULL || list->selected <= 0) return true;
        menu_request(menu, MENU_REQUEST_PLAY_TRACK, menu->track_stems[list->selected - 1], 0);
        return true;
    }
    case CMD_STOP_CD_TRACK:
        menu_request(menu, MENU_REQUEST_STOP_TRACK, NULL, 0);
        return true;
    case CMD_RESET_TOGGLE_BUTTON:
        /* 0x45eb70: every toggle of that name pops up and gRepeatTrack is cleared */
        for (int i = 0; i < page->widget_count; i++) {
            MenuWidget *toggle = &page->widgets[i];
            if (toggle->type != WIDGET_TOGGLE || strcmp(toggle->name, a0) != 0) continue;
            toggle->toggle_state = false;
            menu_set_int(menu, "gRepeatTrack", 0);
        }
        return true;
    case CMD_RESTART_GAME:
        /* 0x434240: gRestartGame = 1 and QuitMenu queued unconditionally */
        menu_set_int(menu, "gRestartGame", 1);
        announce_state(menu, "gRestartGame");
        menu_navigate(menu, NAV_QUIT, "", NULL, 0);
        return true;
    case CMD_QUIT_MENU: menu_navigate_if_idle(menu, NAV_QUIT, a0, a1, 0); return true;
    case CMD_BACK_MENU_AND_JUMP_TO: menu_navigate_if_idle(menu, NAV_BACK_AND_JUMP, a0, a1, 0); return true;
    case CMD_BACK_MENU: menu_navigate_if_idle(menu, NAV_BACK, a0, a1, 0); return true;
    case CMD_GO_BACK_MENU: menu_navigate_if_idle(menu, NAV_GO_BACK, a0, a1, atoi(a0)); return true;
    case CMD_JUMP_TO_MENU: menu_navigate_if_idle(menu, NAV_JUMP, a0, a1, 0); return true;
    case CMD_QUIT_AND_JUMP_TO_MENU: menu_navigate_if_idle(menu, NAV_QUIT_AND_JUMP, a0, a1, 0); return true;
    case CMD_REMOVE_MENU: menu_navigate_if_idle(menu, NAV_REMOVE, a0, a1, 0); return true;
    case CMD_BACK_TO: menu_navigate_if_idle(menu, NAV_BACK_TO, a0, a1, 0); return true;
    case CMD_BACK_TO_AND_JUMP_TO: menu_navigate_if_idle(menu, NAV_BACK_TO_AND_JUMP, a0, a1, 0); return true;
    default:
        /* case 116 (0x46bc76): GoBackMenuAndJumpTo, PlaySample, the init,
           special and refresh codes, and the network, modem and online
           commands, whose single-player path does nothing */
        return true;
    }
}

void menu_run_commands(MenuSystem *menu, MenuPage *page, MenuWidget *widget, bool at_end)
{
    /* the widget's own change, made in both passes (0x46ac70..0x46aeb6):
       ParseEndCommands so flips every toggle and steps every multi-state
       box of the page as well (a faithful quirk). The network option lock
       (0x46acfd, 0x46add8) needs a session object; the port has none. */
    if (widget->type == WIDGET_TOGGLE) widget->toggle_state = !widget->toggle_state;
    if (widget->type == WIDGET_MULTISTATE) {
        int next = (uint8_t)(widget->state + 1);
        if ((uint8_t)widget->state_count > next) widget->state = next;
        else if (widget->state != 0) widget->state = 0;
    }
    if (!at_end && widget->type == WIDGET_CHECKBOX) {
        bool radio = false;
        for (int i = 0; i < widget->command_count; i++) radio |= widget->commands[i].id == CMD_UNCHECK;
        widget->checked = radio ? true : !widget->checked;
    }
    for (int i = 0; i < widget->command_count; i++) {
        const MenuCommand *command = &widget->commands[i];
        if (command->id < 0 || command->id >= COMMAND_COUNT) continue;
        if (at_end) {
            if (COMMANDS[command->id].at_end) run_at_end(menu, widget, command);
            continue;
        }
        if (COMMANDS[command->id].at_end) continue;
        if (!run_command(menu, page, widget, command)) return;
    }
}

bool menu_command_execute(MenuSystem *menu, MenuPage *page, MenuWidget *widget, const MenuCommand *command)
{
    if (command->id < 0 || command->id >= COMMAND_COUNT) return true;
    if (COMMANDS[command->id].at_end) {
        run_at_end(menu, widget, command);
        return true;
    }
    return run_command(menu, page, widget, command);
}

/* The class order of the page's widget slots that ParseEndCommands and
   RefreshPageValues walk (0x45cb30, 0x45ccd0): buttons, toggles, group
   boxes, list boxes, check boxes, multi-state boxes, edit boxes, text
   boxes, value bars; animations and movies are not visited. */
static const MenuWidgetType SLOT_ORDER[] = {WIDGET_BUTTON, WIDGET_TOGGLE, WIDGET_GROUPBOX, WIDGET_LISTBOX,
                                            WIDGET_CHECKBOX, WIDGET_MULTISTATE, WIDGET_EDITBOX, WIDGET_TEXTBOX,
                                            WIDGET_VALUEBAR};

void menu_command_parse_end(MenuSystem *menu, MenuPage *page, MenuWidget *except)
{
    for (size_t slot = 0; slot < sizeof SLOT_ORDER / sizeof SLOT_ORDER[0]; slot++) {
        for (int i = 0; i < page->widget_count; i++) {
            MenuWidget *widget = &page->widgets[i];
            if (widget->type == SLOT_ORDER[slot] && widget != except) menu_run_commands(menu, page, widget, true);
        }
    }
}

/* ---- RunSpecialCommands (0x46bfa0) ---- */

void menu_command_value_changed(MenuSystem *menu, MenuPage *page, MenuWidget *widget)
{
    static const MenuVariableKind SPECIAL_KINDS[] = {MENU_VARIABLE_S1, MENU_VARIABLE_S2, MENU_VARIABLE_S4,
                                                     MENU_VARIABLE_U1, MENU_VARIABLE_U2, MENU_VARIABLE_U4};
    for (int i = 0; i < widget->command_count; i++) {
        const MenuCommand *command = &widget->commands[i];
        const char *a0 = command->arguments[0], *a1 = command->arguments[1];
        int code = command->id;
        if (code >= CMD_SET_VALUE_S1_SPECIAL && code <= CMD_SET_VALUE_U4_SPECIAL_FROM) {
            MenuVariableKind kind = SPECIAL_KINDS[(code - CMD_SET_VALUE_S1_SPECIAL) / 2];
            if (((code - CMD_SET_VALUE_S1_SPECIAL) & 1) == 0) {
                int32_t value;
                int index = menu_variable_find(kind, a0);
                if (widget_number(widget, kind, &value) && index >= 0) menu_variable_write(menu, kind, index, value);
            } else if (kind == MENU_VARIABLE_U4) {
                set_u4_from(menu, a0, a1);
            } else {
                set_value_from(menu, kind, a0, a1);
            }
            continue;
        }
        switch (code) {
        case CMD_STAY_SELECTED_SPECIAL:
            list_ensure_selection(menu, page, widget);
            break;
        case CMD_GET_MAP_FROM_LIST:
            if (widget->type == WIDGET_LISTBOX) map_list_take_selection(menu, page, widget);
            break;
        case CMD_COPY_TO_EDIT_BOX:
        case CMD_COPY_TO_EDIT_BOX_ALL: {
            /* 0x45dd70: the selected row into the edit box; the empty slot empties it */
            if (widget->type != WIDGET_LISTBOX) break;
            MenuWidget *edit = find_widget_of_type(page, a0, WIDGET_EDITBOX);
            if (edit == NULL) break;
            int row = list_selection(widget) - 1;
            if (row < 0 || row >= widget->entry_count) break;
            if (strcmp(a1, "CLEAR") == 0) {
                edit->text[0] = 0;
                for (int j = 0; j < page->widget_count; j++) {
                    if (page->widgets[j].type == WIDGET_EDITBOX) page->widgets[j].focused = false;
                }
                edit->focused = true;
            } else {
                text_copy(edit->text, sizeof edit->text, widget->entries[row]);
            }
            edit->cursor = (int)strlen(edit->text);
            menu_command_value_changed(menu, page, edit);
            break;
        }
        case CMD_SET_VALUE_BF_SPECIAL:
        case CMD_SET_VALUE_EC_SPECIAL:
            /* 0xaa runs the BF handler too (a faithful quirk) */
            set_flag_to(menu, a0, a1);
            break;
        case CMD_SET_VALUE_BF_SPECIAL_FROM:
        case CMD_SET_VALUE_EC_SPECIAL_FROM:
            set_value_from(menu, MENU_VARIABLE_BF, a0, a1);
            break;
        case CMD_SET_STRING_SPECIAL: set_string_to(menu, a0, a1); break;
        case CMD_SET_STRING_SPECIAL_FROM: set_string_from(menu, a0, a1); break;
        case CMD_SET_FROM_UI_STRING_SPECIAL: set_string_from_ui(menu, a0, widget); break;
        default:
            /* CopyUserToEditBoxes (0x46) fills the online log-in boxes */
            break;
        }
    }
}

/* ---- the refresh pass (0x46d190 over the page, 0x45ccd0) ---- */

static void refresh_widget(MenuSystem *menu, MenuWidget *widget)
{
    for (int i = 0; i < widget->command_count; i++) {
        const MenuCommand *command = &widget->commands[i];
        const char *a0 = command->arguments[0];
        switch (command->id) {
        case CMD_REFRESH_VALUE_S1: refresh_value(menu, widget, MENU_VARIABLE_S1, a0); break;
        case CMD_REFRESH_VALUE_S2: refresh_value(menu, widget, MENU_VARIABLE_S2, a0); break;
        case CMD_REFRESH_VALUE_S4: refresh_value(menu, widget, MENU_VARIABLE_S4, a0); break;
        case CMD_REFRESH_VALUE_U1: refresh_value(menu, widget, MENU_VARIABLE_U1, a0); break;
        case CMD_REFRESH_VALUE_U2: refresh_value(menu, widget, MENU_VARIABLE_U2, a0); break;
        case CMD_REFRESH_VALUE_U4: refresh_value(menu, widget, MENU_VARIABLE_U4, a0); break;
        case CMD_REFRESH_VALUE_BF: refresh_value(menu, widget, MENU_VARIABLE_BF, a0); break;
        default:
            /* RefreshLobbyList, the online lists and RefreshChatList are
               network; RefreshValueS1..S4 / U1 and RefreshValueCH: see
               the cases above (CH has none) */
            break;
        }
    }
}

void menu_command_refresh_page(MenuSystem *menu, MenuPage *page, bool all)
{
    if (page == NULL) return;
    for (size_t slot = 0; slot < sizeof SLOT_ORDER / sizeof SLOT_ORDER[0]; slot++) {
        if (!all && SLOT_ORDER[slot] != WIDGET_LISTBOX) continue;
        for (int i = 0; i < page->widget_count; i++) {
            if (page->widgets[i].type == SLOT_ORDER[slot]) refresh_widget(menu, &page->widgets[i]);
        }
    }
}

void menu_command_refresh(MenuSystem *menu, MenuPage *page)
{
    menu_command_refresh_page(menu, page, true);
}
