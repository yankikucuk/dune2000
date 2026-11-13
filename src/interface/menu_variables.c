/* The UI variable tables (0x4c64c8..0x4c7e88, ui-variables.md) and the
   setter callbacks of the single-player pages (variable-callbacks.md). */
#include "interface/menu_variables.h"

#include <stdio.h>
#include <string.h>

/* What runs instead of the store when a page writes the variable. */
typedef enum VariableCallback {
    CALLBACK_NONE = 0,
    CALLBACK_GAME_BITS_PER_PIXEL,   /* 0x479ee0 SetGameBitsPerPixel */
    CALLBACK_NET_UNIT_COUNT,        /* 0x4783f0 */
    CALLBACK_NET_TECH_LEVEL,        /* 0x478420 */
    CALLBACK_NET_OPPONENTS,         /* 0x478450 */
    CALLBACK_NET_PLAYER_SIDE,       /* 0x478640 */
    CALLBACK_NET_PLAYER_COLOUR,     /* 0x478880 */
    CALLBACK_NET_WORMS,             /* 0x4784b0 */
    CALLBACK_NET_STARTING_CREDITS,  /* 0x4784e0 */
    CALLBACK_LIMITED_MODEL_PCT,     /* 0x4438a0 */
    CALLBACK_NET_PLAYER_NAME,       /* 0x478590 */
    CALLBACK_NET_MAP,               /* 0x478510 */
    CALLBACK_REPEAT_TRACK,          /* 0x478150 */
    CALLBACK_NET_CRATES,            /* 0x478560 */
    /* Callbacks of network pages only (0x478b50, 0x478380, 0x478160,
       0x478c50, 0x478d80, 0x4996d0, 0x499800, 0x499a40, 0x49a5b0,
       0x47b2c0, 0x499930, 0x49a6f0) and the frame-rate and debug sinks
       0x443880 / 0x4acd60, which no shipped page writes: the port has no
       network code, so they store the value. */
    CALLBACK_NETWORK_STORE
} VariableCallback;

typedef struct VariableEntry {
    const char *name;
    VariableCallback callback;
} VariableEntry;

static const VariableEntry S1_TABLE[] = {           /* 0x4c64c8 */
    {"gBitsPerPixel", CALLBACK_NONE},
};
static const VariableEntry S2_TABLE[] = {           /* 0x4c6510 */
    {"gBitsPerPixel", CALLBACK_NONE}, {"gGameBitsPerPixel", CALLBACK_GAME_BITS_PER_PIXEL},
    {"gScrollSize", CALLBACK_NONE}, {"gNetNetworkType", CALLBACK_NONE},
};
static const VariableEntry S4_TABLE[] = {           /* 0x4c6620 */
    {"gSideId", CALLBACK_NONE}, {"gSFXVolume", CALLBACK_NONE}, {"gCDVolume", CALLBACK_NONE},
};
static const VariableEntry U1_TABLE[] = {           /* 0x4c66f0 */
    {"gMissionNumber", CALLBACK_NONE}, {"gNetUnitCount", CALLBACK_NET_UNIT_COUNT},
    {"gNetTechLevel", CALLBACK_NET_TECH_LEVEL}, {"gNetAIPlayers", CALLBACK_NET_OPPONENTS},
    {"gNetPlayerSide", CALLBACK_NET_PLAYER_SIDE}, {"gNetPlayerColour", CALLBACK_NET_PLAYER_COLOUR},
    {"gNetPlayerHandicap", CALLBACK_NETWORK_STORE}, {"gNetSerialComPort", CALLBACK_NETWORK_STORE},
    {"gNetWorms", CALLBACK_NET_WORMS}, {"gMaxPlayers", CALLBACK_NONE}, {"gTournamentGame", CALLBACK_NONE},
};
static const VariableEntry U2_TABLE[] = {           /* 0x4c69e0 */
    {"gNetStartingCredits", CALLBACK_NET_STARTING_CREDITS}, {"gMyCurrentFrameRate", CALLBACK_NETWORK_STORE},
    {"gLimitedModelRate", CALLBACK_NETWORK_STORE}, {"gLimitedModelPct", CALLBACK_LIMITED_MODEL_PCT},
    {"gDifficultyLevel", CALLBACK_NONE},
};
static const VariableEntry U4_TABLE[] = {           /* 0x4c6b38 */
    {"gGameState", CALLBACK_NONE}, {"gLoadFileID", CALLBACK_NONE},
    {"gCurrentCDTrack", CALLBACK_NONE}, {"gGameType", CALLBACK_NONE},
};
static const VariableEntry STRING_TABLE[] = {       /* 0x4c6c48 */
    {"gNetPlayerName", CALLBACK_NET_PLAYER_NAME}, {"gNetRejectPlayerName", CALLBACK_NONE},
    {"gNetSessionName", CALLBACK_NONE}, {"gHighScore0", CALLBACK_NONE}, {"gHighScore1", CALLBACK_NONE},
    {"gHighScore2", CALLBACK_NONE}, {"gHighScore3", CALLBACK_NONE}, {"gHighScore4", CALLBACK_NONE},
    {"gHighScore5", CALLBACK_NONE}, {"gNetMessageString", CALLBACK_NONE}, {"gNetModemPhone", CALLBACK_NONE},
    {"gNetIPAddress", CALLBACK_NONE}, {"gLoginName", CALLBACK_NETWORK_STORE},
    {"gPassword", CALLBACK_NETWORK_STORE}, {"gNetMap", CALLBACK_NET_MAP}, {"gNetMapDesc", CALLBACK_NONE},
    {"gGamePassword", CALLBACK_NONE}, {"gLastUIError", CALLBACK_NONE}, {"gPageSendMessage", CALLBACK_NONE},
    {"gSendingToPlayer", CALLBACK_NONE}, {"gSendingPageToPlayer", CALLBACK_NONE},
    {"gWigNetError", CALLBACK_NONE}, {"gPageUser", CALLBACK_NONE},
};
static const VariableEntry BF_TABLE[] = {           /* 0x4c7268 */
    {"gLoadSavedGame", CALLBACK_NONE}, {"gRepeatTrack", CALLBACK_REPEAT_TRACK},
    {"gNetCrates", CALLBACK_NET_CRATES}, {"gBitsPerPixelChanged", CALLBACK_NONE},
    {"gUseCampaignSelection", CALLBACK_NONE}, {"gTournamentGame", CALLBACK_NETWORK_STORE},
    {"gPrivateGame", CALLBACK_NONE}, {"gAllowFindUser", CALLBACK_NETWORK_STORE},
    {"gAllowPageUser", CALLBACK_NETWORK_STORE}, {"gShowLatency", CALLBACK_NETWORK_STORE},
    {"gRestartGame", CALLBACK_NONE}, {"gCancelConnect", CALLBACK_NONE},
    {"gLanguageFilter", CALLBACK_NETWORK_STORE}, {"gWin", CALLBACK_NONE}, {"gLose", CALLBACK_NONE},
    {"gStorePassword", CALLBACK_NONE}, {"gCallerIDOn", CALLBACK_NETWORK_STORE},
    {"gGotOfficialChatChannels", CALLBACK_NONE}, {"gMicrophone", CALLBACK_NETWORK_STORE},
    {"gShowAllGames", CALLBACK_NETWORK_STORE}, {"gDisconnectingWOL", CALLBACK_NONE},
    {"gDontDoDisconnectInMain", CALLBACK_NONE}, {"gDontDoReconnect", CALLBACK_NONE},
};

typedef struct EnumConstant {
    const char *name;
    uint32_t value;
} EnumConstant;

static const EnumConstant ENUM_CONSTANTS[] = {     /* 0x4c7888, 0x40 bytes apart */
    {"GameStateIntro", 0}, {"GameStateBriefing", 1}, {"GameStateMainLoop", 2}, {"GameStateLoad", 3},
    {"GameStateSave", 4}, {"GameStateQuit", 5},
    {"AnimStopped", 0}, {"AnimLoopForwardCycle", 1}, {"AnimLoopBackwardCycle", 2}, {"AnimLoopToggleCycle", 3},
    {"AnimLoopForwardOnce", 4}, {"AnimLoopBackwardOnce", 5}, {"AnimLoopToggleOnce", 6},
    {"AnimStepForwardCycle", 7}, {"AnimStepBackwardCycle", 8}, {"AnimStepToggleCycle", 9},
    {"AnimStepForwardToEnd", 10}, {"AnimStepBackwardToStart", 11},
    {"GameTypeCampaign", 0}, {"GameTypeSkirmish", 1}, {"GameTypeNetwork", 2}, {"GameTypeSerial", 3},
    {"GameTypeModem", 4}, {"GameTypeInternet", 5},
};

#define COUNT_OF(array) ((int)(sizeof(array) / sizeof((array)[0])))

static const VariableEntry *table_of(MenuVariableKind kind, int *count)
{
    switch (kind) {
    case MENU_VARIABLE_S1: *count = COUNT_OF(S1_TABLE); return S1_TABLE;
    case MENU_VARIABLE_S2: *count = COUNT_OF(S2_TABLE); return S2_TABLE;
    case MENU_VARIABLE_S4: *count = COUNT_OF(S4_TABLE); return S4_TABLE;
    case MENU_VARIABLE_U1: *count = COUNT_OF(U1_TABLE); return U1_TABLE;
    case MENU_VARIABLE_U2: *count = COUNT_OF(U2_TABLE); return U2_TABLE;
    case MENU_VARIABLE_U4: *count = COUNT_OF(U4_TABLE); return U4_TABLE;
    case MENU_VARIABLE_BF: *count = COUNT_OF(BF_TABLE); return BF_TABLE;
    case MENU_VARIABLE_STRING: *count = COUNT_OF(STRING_TABLE); return STRING_TABLE;
    }
    *count = 0;
    return NULL;
}

int menu_variable_count(MenuVariableKind kind)
{
    int count;
    table_of(kind, &count);
    return count;
}

const char *menu_variable_name(MenuVariableKind kind, int index)
{
    int count;
    const VariableEntry *table = table_of(kind, &count);
    return index >= 0 && index < count ? table[index].name : "";
}

int menu_variable_find(MenuVariableKind kind, const char *name)
{
    int count;
    const VariableEntry *table = table_of(kind, &count);
    for (int i = 0; i < count; i++) {
        if (strcmp(name, table[i].name) == 0) return i;
    }
    return -1;
}

static int kind_width(MenuVariableKind kind)
{
    switch (kind) {
    case MENU_VARIABLE_S1: case MENU_VARIABLE_U1: case MENU_VARIABLE_BF: return 1;
    case MENU_VARIABLE_S2: case MENU_VARIABLE_U2: return 2;
    default: return 4;
    }
}

static bool kind_signed(MenuVariableKind kind)
{
    return kind == MENU_VARIABLE_S1 || kind == MENU_VARIABLE_S2 || kind == MENU_VARIABLE_S4;
}

/* Cut a value to `width` bytes, sign-extended or zero-extended. */
static int32_t cut(int32_t value, int width, bool is_signed)
{
    switch (width) {
    case 1: return is_signed ? (int32_t)(int8_t)value : (int32_t)(uint8_t)value;
    case 2: return is_signed ? (int32_t)(int16_t)value : (int32_t)(uint16_t)value;
    default: return value;
    }
}

int32_t menu_variable_normalise(const char *name, int32_t value)
{
    int width = 0;
    bool is_signed = false;
    for (MenuVariableKind kind = MENU_VARIABLE_S1; kind <= MENU_VARIABLE_BF; kind++) {
        if (menu_variable_find(kind, name) < 0 || kind_width(kind) <= width) continue;
        width = kind_width(kind);
        is_signed = kind_signed(kind);
    }
    return width == 0 ? value : cut(value, width, is_signed);
}

int32_t menu_variable_read(MenuSystem *menu, MenuVariableKind kind, int index)
{
    return cut(menu_get_int(menu, menu_variable_name(kind, index)), kind_width(kind), kind_signed(kind));
}

/* Store the low bytes of `value` with the kind's width, keeping the
   global's other bytes (gBitsPerPixel is both an S1 and an S2 entry). */
static void store(MenuSystem *menu, MenuVariableKind kind, int index, int32_t value)
{
    const char *name = menu_variable_name(kind, index);
    uint32_t mask = kind_width(kind) == 4 ? 0xffffffffu : (1u << (8 * kind_width(kind))) - 1u;
    uint32_t old = (uint32_t)menu_get_int(menu, name);
    menu_set_int(menu, name, (int32_t)((old & ~mask) | ((uint32_t)value & mask)));
}

/* The internet guard of seven callbacks: in an internet game the value
   is taken only while g_4e4980 is set. The port has no internet game, so
   g_4e4980 stays 0. */
static bool internet_guard_refuses(MenuSystem *menu)
{
    const int internet_host_flag = 0;     /* g_4e4980 */
    return menu_get_int(menu, "gGameType") == GAME_TYPE_INTERNET && internet_host_flag == 0;
}

/* Store a byte when it differs (0x478402, 0x478432, 0x478496). */
static void store_if_changed(MenuSystem *menu, const char *name, int32_t value)
{
    if (menu_get_int(menu, name) != value) menu_set_int(menu, name, value);
}

static void run_callback(MenuSystem *menu, VariableCallback callback, MenuVariableKind kind, int index, int32_t value)
{
    switch (callback) {
    case CALLBACK_GAME_BITS_PER_PIXEL:
        /* 0x479ee0: the changed flag is toggled, not set */
        if (menu_get_int(menu, "gGameBitsPerPixel") == (int16_t)value) return;
        menu_set_int(menu, "gGameBitsPerPixel", (int16_t)value);
        menu_set_int(menu, "gBitsPerPixelChanged", menu_get_int(menu, "gBitsPerPixelChanged") == 0);
        return;
    case CALLBACK_NET_UNIT_COUNT:
        if (!internet_guard_refuses(menu)) store_if_changed(menu, "gNetUnitCount", (uint8_t)value);
        return;
    case CALLBACK_NET_TECH_LEVEL:
        if (!internet_guard_refuses(menu)) store_if_changed(menu, "gNetTechLevel", (uint8_t)value);
        return;
    case CALLBACK_NET_OPPONENTS:
        /* 0x478450: a tournament internet game shows 'CantChangeAI' instead
           (the internet message line is not in the port) */
        if (menu_get_int(menu, "gGameType") == GAME_TYPE_INTERNET) {
            if (menu_get_int(menu, "gTournamentGame") != 0) return;
            if (internet_guard_refuses(menu)) return;
        }
        store_if_changed(menu, "gNetAIPlayers", (uint8_t)value);
        return;
    case CALLBACK_NET_PLAYER_SIDE:
        /* 0x478640: the previous side goes to 0x7908b0; the rest is the
           network lobby (gNetGame is 0 in the port) */
        if (menu_get_int(menu, "gNetPlayerSide") == (uint8_t)value) return;
        menu->previous_player_side = menu_get_int(menu, "gNetPlayerSide");
        menu_set_int(menu, "gNetPlayerSide", (uint8_t)value);
        return;
    case CALLBACK_NET_PLAYER_COLOUR:
        /* 0x4789e4: without a network game the colour is stored unchecked */
        menu_set_int(menu, "gNetPlayerColour", (uint8_t)value);
        return;
    case CALLBACK_NET_WORMS:
        if (internet_guard_refuses(menu) || menu_get_int(menu, "gNetWorms") == (uint8_t)value) return;
        menu_set_int(menu, "gNetWorms", (uint8_t)value);
        menu_refresh_worms_text(menu);
        return;
    case CALLBACK_NET_STARTING_CREDITS:
        if (!internet_guard_refuses(menu)) store_if_changed(menu, "gNetStartingCredits", (uint16_t)value);
        return;
    case CALLBACK_LIMITED_MODEL_PCT:
        /* 0x4438a0: at most 100; the system order of kind 0xb that carries
           the new speed is raised by the application (main.c apply_options) */
        if ((uint16_t)value == (uint16_t)menu_get_int(menu, "gLimitedModelPct")) return;
        menu_set_int(menu, "gLimitedModelPct", (uint16_t)value > 100 ? 100 : (uint16_t)value);
        return;
    case CALLBACK_REPEAT_TRACK:
        menu_set_int(menu, "gRepeatTrack", (uint8_t)value);
        return;
    case CALLBACK_NET_CRATES:
        if (internet_guard_refuses(menu) || menu_get_int(menu, "gNetCrates") == (uint8_t)value) return;
        menu_set_int(menu, "gNetCrates", (uint8_t)value);
        menu_refresh_crates_text(menu);
        return;
    case CALLBACK_NETWORK_STORE:
        store(menu, kind, index, value);
        return;
    case CALLBACK_NONE:
    case CALLBACK_NET_PLAYER_NAME:
    case CALLBACK_NET_MAP:
        return;
    }
}

void menu_variable_write(MenuSystem *menu, MenuVariableKind kind, int index, int32_t value)
{
    int count;
    const VariableEntry *table = table_of(kind, &count);
    if (index < 0 || index >= count) return;
    if (table[index].callback != CALLBACK_NONE) {
        run_callback(menu, table[index].callback, kind, index, value);
        return;
    }
    store(menu, kind, index, value);
}

const char *menu_variable_read_string(MenuSystem *menu, int index)
{
    const char *text = menu_get_string(menu, menu_variable_name(MENU_VARIABLE_STRING, index));
    return text != NULL ? text : "";
}

void menu_variable_write_string(MenuSystem *menu, int index, const char *text)
{
    if (index < 0 || index >= COUNT_OF(STRING_TABLE)) return;
    const char *name = STRING_TABLE[index].name;
    switch (STRING_TABLE[index].callback) {
    case CALLBACK_NET_PLAYER_NAME:
        /* 0x478590: always stored; renaming the network member is network code */
        menu_set_string(menu, name, text);
        snprintf(menu->player_name, sizeof menu->player_name, "%s", text);
        return;
    case CALLBACK_NET_MAP:
        /* 0x478510: copied when it differs, behind the internet guard */
        if (internet_guard_refuses(menu)) return;
        if (strcmp(menu_variable_read_string(menu, index), text) == 0) return;
        menu_set_string(menu, name, text);
        return;
    default:
        menu_set_string(menu, name, text);
        return;
    }
}

int menu_enum_find(const char *name)
{
    for (int i = 0; i < COUNT_OF(ENUM_CONSTANTS); i++) {
        if (strcmp(name, ENUM_CONSTANTS[i].name) == 0) return i;
    }
    return -1;
}

uint32_t menu_enum_value(int index)
{
    return index >= 0 && index < COUNT_OF(ENUM_CONSTANTS) ? ENUM_CONSTANTS[index].value : 0;
}

/* The page search of 0x47b4f0 / 0x47b680: the first loaded set-up page in
   a fixed order, or the current page when none is loaded. */
static MenuPage *set_up_page(MenuSystem *menu)
{
    static const char *const PAGES[] = {"SKIRMISH", "HOSTHEADTOHEAD", "CLIENTMULTIPLAYER", "HOST_MP2",
                                        "JOIN_MP2", "HOSTINETGAME", "CLIENTINETGAME"};
    for (int i = 0; i < COUNT_OF(PAGES); i++) {
        MenuPage *page = menu_find_page(menu, PAGES[i]);
        if (page != NULL) return page;
    }
    return menu_top(menu);
}

/* Write a text.uib string into a named text box when it differs. */
static void set_option_text(MenuSystem *menu, const char *box_name, const char *key)
{
    MenuWidget *box = menu_find_widget_of_type(set_up_page(menu), box_name, WIDGET_TEXTBOX);   /* FindTextBox 0x461940 */
    if (box == NULL) return;
    const char *text = menu_text(menu, menu_text_id(menu, key));
    if (box->has_text_override && strcmp(box->text, text) == 0) return;
    menu_widget_set_text(box, text);
}

void menu_refresh_crates_text(MenuSystem *menu)
{
    set_option_text(menu, "crates", menu_get_int(menu, "gNetCrates") != 0 ? "CratesOn" : "CratesOff");
}

void menu_refresh_worms_text(MenuSystem *menu)
{
    static const char *const KEYS[] = {"WormsOff", "WormsLow", "WormsMedium", "WormsHigh"};
    int worms = menu_get_int(menu, "gNetWorms");
    if (worms < 0 || worms > 3) return;
    set_option_text(menu, "worms", KEYS[worms]);
}
