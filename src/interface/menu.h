/* The menu pages and the widget engine (spec 11.2, 11.3): pages are built
   from the `.uil` scripts named by menus.uib, stacked in up to 20 slots,
   drawn into the 8-bit frame buffer and driven by mouse and keyboard
   events. Script commands act on a registry of named variables; the few
   commands that reach outside the menus (start a mission, load or save,
   quit, play music) are reported to the application as requests. */
#ifndef DUNE2000_INTERFACE_MENU_H
#define DUNE2000_INTERFACE_MENU_H

#include "data/game_data.h"
#include "data/ui_image.h"
#include "data/ui_script.h"
#include "interface/hud.h"
#include "interface/menu_transition.h"
#include "platform/sdl_platform.h"
#include "render/framebuffer.h"

#include <stdbool.h>
#include <stdint.h>

#define MENU_PAGE_SLOTS 20
#define MENU_NAME_LENGTH 64
#define MENU_STRING_LENGTH 200
#define MENU_LIST_ENTRIES 128
#define MENU_LIST_ENTRY_LENGTH 96
#define MENU_VARIABLES 64
#define MENU_STRINGS 24
#define MENU_PAGE_IMAGES 80
#define MENU_REQUESTS 16

/* Widget type codes of CUIObject +0x00. */
typedef enum MenuWidgetType {
    WIDGET_BUTTON = 0, WIDGET_TOGGLE = 1, WIDGET_GROUPBOX = 2, WIDGET_LISTBOX = 3, WIDGET_CHECKBOX = 4,
    WIDGET_MULTISTATE = 5, WIDGET_EDITBOX = 6, WIDGET_TEXTBOX = 7, WIDGET_VALUEBAR = 8, WIDGET_ANIMATION = 9,
    WIDGET_MOVIE = 10
} MenuWidgetType;

/* Anim* constants (enum table 0x4d3a80). */
typedef enum MenuAnimationMode {
    ANIM_STOPPED = 0, ANIM_LOOP_FORWARD_CYCLE, ANIM_LOOP_BACKWARD_CYCLE, ANIM_LOOP_TOGGLE_CYCLE,
    ANIM_LOOP_FORWARD_ONCE, ANIM_LOOP_BACKWARD_ONCE, ANIM_LOOP_TOGGLE_ONCE, ANIM_STEP_FORWARD_CYCLE,
    ANIM_STEP_BACKWARD_CYCLE, ANIM_STEP_TOGGLE_CYCLE, ANIM_STEP_FORWARD_TO_END, ANIM_STEP_BACKWARD_TO_START
} MenuAnimationMode;

/* GameState* and GameType* constants. */
enum { GAME_STATE_INTRO = 0, GAME_STATE_BRIEFING = 1, GAME_STATE_MAIN_LOOP = 2, GAME_STATE_LOAD = 3,
       GAME_STATE_SAVE = 4, GAME_STATE_QUIT = 5 };
enum { GAME_TYPE_CAMPAIGN = 0, GAME_TYPE_SKIRMISH = 1, GAME_TYPE_NETWORK = 2, GAME_TYPE_SERIAL = 3,
       GAME_TYPE_MODEM = 4, GAME_TYPE_INTERNET = 5 };

typedef enum MenuTextAlign { TEXT_CENTRE = 0, TEXT_LEFT = 1, TEXT_RIGHT = 2 } MenuTextAlign;

/* One stored command record (+0x1c, 188 bytes each in the original). */
typedef struct MenuCommand {
    int id;                      /* MenuCommandId */
    char arguments[3][MENU_NAME_LENGTH];
} MenuCommand;

/* A colour as named in colours.uib, converted to a palette index; -1 draws nothing. */
typedef int MenuColour;
#define COLOUR_NONE (-1)

typedef struct MenuWidget {
    MenuWidgetType type;
    char name[MENU_NAME_LENGTH];
    int x, y, width, height;
    bool disabled;
    bool redraw_each_time, grab_background;
    MenuCommand commands[UI_SCRIPT_MAX_COMMANDS];
    int command_count;

    /* buttons, text boxes, check boxes, value bars share these colour slots */
    MenuColour colour[8];
    int text_id;                 /* text.uib row, -1 none */
    char text[MENU_STRING_LENGTH];   /* edit box contents or a string shown instead of text_id */
    bool has_text_override;
    const UiImage *image[10];    /* buttons: 0 up, 1 down; list boxes: region, bar, top up/down, bottom up/down */
    int image_count;

    /* state */
    bool pressed, hover, checked, focused, enter_actions, no_highlight, stay_selected;
    bool forced_down;            /* buttons: ForceButtonDown's down look (+0x7ad), timed by frame_time_ms */
    bool toggle_state;
    int state, state_count;      /* multistate */
    MenuTextAlign align;
    bool underline, cropped, multi_select, empty_slot;
    int minimum, maximum, step, value;     /* value bars: +0x7a4, +0x7a8, +0x7ac, +0x7b0 */
    int low_limit, high_limit;             /* value bars: the page's narrower range +0x7b4 / +0x7b8 */
    bool shows_number;
    int edit_flags, max_characters;        /* edit boxes: NoSpaces 1, NoNumbers 2, NoLetters 4, NoOtherChars 8; 0 no limit */
    int cursor;                            /* edit boxes: the insertion point (+0xa9c) */

    /* list boxes */
    char (*entries)[MENU_LIST_ENTRY_LENGTH];
    MenuColour *entry_colours;
    int entry_count;
    int selected;                /* 1-based, 0 none */
    int top;                     /* first visible row */

    /* animations: frames side by side in image[0] */
    int frame_count, frame, fps;
    MenuAnimationMode mode;
    int direction;
    unsigned frame_time_ms;
    bool hidden_until_step;      /* added by code: drawn from its first frame step on (0x475630 -> 0x4759d0) */
    bool finished;               /* movies: their commands run once */
    bool movie_requested;        /* movies: the application is playing it */
} MenuWidget;

typedef struct MenuPage {
    char name[MENU_NAME_LENGTH];        /* registry key, e.g. MAINMENU */
    UiImage background;
    bool has_background;
    MenuWidget *widgets;
    int widget_count;
    int left, top, right, bottom;       /* union rectangle of the widgets (+0x40) */
    UiImage images[MENU_PAGE_IMAGES];
    char image_names[MENU_PAGE_IMAGES][MENU_NAME_LENGTH];
    int image_count;
    unsigned opened_ms;
    bool over_game;                     /* opened above a running game: in-game palette */
    bool runs_navigation;               /* +0x28: its update carries out the queued navigation */
    bool needs_refresh;                 /* +0x3c: a close uncovered it; the next update refreshes it */
} MenuPage;

typedef struct MenuVariable {
    char name[40];
    int32_t value;
} MenuVariable;

typedef struct MenuString {
    char name[40];
    char value[MENU_STRING_LENGTH];
} MenuString;

/* What the menus ask the application to do. */
typedef enum MenuRequestType {
    MENU_REQUEST_NONE = 0,
    MENU_REQUEST_QUIT,                 /* gGameState = GameStateQuit or the last page closed */
    MENU_REQUEST_START_MISSION,        /* gGameState = GameStateMainLoop: text = mission stem ("a1v1") or map name */
    MENU_REQUEST_LOAD_SLOT,            /* value = save slot; text = the voice to play after the load, "" none */
    MENU_REQUEST_SAVE_SLOT,            /* value = the slot to overwrite, -1 a new save; text = description */
    MENU_REQUEST_DELETE_SLOT,
    MENU_REQUEST_RESTART,              /* gRestartGame */
    MENU_REQUEST_ABORT,                /* leave the running game */
    MENU_REQUEST_RESUME,               /* the in-game menu closed */
    MENU_REQUEST_MUSIC,                /* text = stem */
    MENU_REQUEST_SAMPLE,               /* text = samples.uib key */
    MENU_REQUEST_VOICE,                /* text = samples.uib key, queued as speech (0x458760(id, 0, 0, 0)) */
    MENU_REQUEST_LANGUAGE,
    MENU_REQUEST_MOVIE,                /* text = movie file stem (text.uib value of the MOVIE widget), "" none */
    MENU_REQUEST_PLAY_TRACK,           /* the jukebox's PlayCDTrack: text = music stem */
    MENU_REQUEST_STOP_TRACK,           /* the jukebox's StopCDTrack */
    MENU_REQUEST_HOUSE_VOICE           /* text = key; the local house's S_ / H_ / O_ voice (0x458840) */
} MenuRequestType;

typedef struct MenuRequest {
    MenuRequestType type;
    char text[MENU_NAME_LENGTH];
    int value;
} MenuRequest;

typedef enum MenuNavigation {
    NAV_NONE = 0, NAV_QUIT, NAV_BACK_AND_JUMP, NAV_BACK, NAV_GO_BACK, NAV_GO_BACK_AND_JUMP, NAV_JUMP,
    NAV_QUIT_AND_JUMP, NAV_REMOVE, NAV_BACK_TO, NAV_BACK_TO_AND_JUMP
} MenuNavigation;

/* Saved-game slot description provider (11.7): the application owns the files. */
typedef struct MenuSaveSlot {
    bool used;
    bool full;                   /* a full save (white) or a campaign restart point */
    char description[64];
} MenuSaveSlot;
#define MENU_SAVE_SLOTS 10

typedef struct MenuSystem {
    const GameData *data;
    char data_directory[1024];
    char save_directory[1024];   /* GameSave: saves and hs.dat (set by the application) */
    Palette palette;               /* the menus' colour table: named colours at their rows (menu_palette.h) */
    PaletteMatcher matcher;        /* matches against `palette` */
    PaletteMatcher game_matcher;   /* the in-game palette, for pages opened over a running game */
    const HudAssets *hud;
    MenuPage *pages[MENU_PAGE_SLOTS];
    int page_count;
    MenuVariable variables[MENU_VARIABLES];
    int variable_count;
    MenuString strings[MENU_STRINGS];
    int string_count;
    MenuNavigation pending;
    char pending_target[MENU_NAME_LENGTH], pending_target2[MENU_NAME_LENGTH];
    int pending_count;
    MenuRequest requests[MENU_REQUESTS];
    int request_count;
    unsigned now_ms;
    int mouse_x, mouse_y;
    bool over_game;              /* pages opened above a running game (the in-game menu) */
    MenuSaveSlot save_slots[MENU_SAVE_SLOTS];
    char player_name[MENU_STRING_LENGTH];
    char chosen_stem[16];        /* the globe's pick */
    char music_directory[1024];  /* the .aud music tracks (set by the application), "" none */
    char track_stems[MENU_LIST_ENTRIES][16]; /* GetCDTracks rows -> music file stems */
    const char *playing_track;   /* stem of the music playing (gCurrentCDTrack's name, 0x790568), may be NULL */
    bool mission_failed;         /* byte 0x510410: set by a lost campaign mission, cleared when the globe opens again */
    bool cd_check_passed;
    unsigned eyes_ms, logo_ms;   /* the main menu's animation timers (0x790058, 0x79005c) */
    struct ScoreScreen *score;   /* the score page state (score.h), NULL when none */
    struct GlobeScreen *globe;
    struct CreditsScroller *credits; /* the credits page state (credits_page.h), NULL when none */
    int cursor_id;               /* the menus' mouse cursor (0x7941d0): 0 arrow, the globe's 2 */
    bool input_enabled;          /* 0x4e1c60: the menus take mouse input and show the cursor */
    int input_countdown;         /* 0x79006c: checks still refused after input came back */
    MenuTransition transition;   /* the page transition (+0x114..+0x13c of CUIManager) */
    uint16_t *screen_before;     /* the last frame shown, 5:5:5 (set by the application) */
    bool screen_before_valid;
    bool pressed_outside;        /* byte 0x790068: a press beside an in-game page, cleared by a right release */
    bool speech_playing;         /* 0x78e16c: a speech sample is queued or playing (set by the application) */
    int32_t previous_player_side; /* 0x7908b0: the side before the last gNetPlayerSide change (0x478640) */
} MenuSystem;

/* ---- life cycle ---- */

bool menu_init(MenuSystem *menu, const GameData *data, const char *data_directory, const HudAssets *hud);
void menu_free(MenuSystem *menu);
/* The palette shown while a world runs (house colours in 128..255); pages opened
   over the game match their pictures and colours against it. */
void menu_set_game_palette(MenuSystem *menu, const Palette *palette);

/* Open a page by registry name on top of the stack (0x45b650). False when the script is missing. */
bool menu_open(MenuSystem *menu, const char *name);
/* Close the top page (0x45b2a0). */
void menu_close_top(MenuSystem *menu);
void menu_close_all(MenuSystem *menu);
MenuPage *menu_top(MenuSystem *menu);
MenuPage *menu_find_page(MenuSystem *menu, const char *name);
MenuWidget *menu_find_widget(MenuPage *page, const char *name);
bool menu_is_open(const MenuSystem *menu, const char *name);

/* Feed one frame of input, advance animations, run the deferred navigation. */
void menu_update(MenuSystem *menu, const InputState *input, unsigned now_ms);
/* Draw every page from the bottom up (0x424630). `over_game` pages leave the background alone. */
void menu_draw(MenuSystem *menu, Framebuffer *buffer);

/* Keep the frame just shown: a transition starts from it (0x45a8a0 copies
   the screen). The application calls this after every presented frame. */
void menu_remember_screen(MenuSystem *menu, const Framebuffer *buffer);

/* The movie asked for by MENU_REQUEST_MOVIE ended or was skipped: the MOVIE
   widget's commands run (CMovie 0x475c70 then the page's navigation). */
void menu_movie_finished(MenuSystem *menu);

/* 0x459610: switch the menus' mouse input and cursor on or off. Switching
   it on refuses the next 10 checks still, so a click made while it was off
   does not land at once. */
void menu_set_input_enabled(MenuSystem *menu, bool enabled);
/* 0x459640: one check of the menus' input state, made by every mouse event
   and once per frame for the cursor; it uses up one refused check. */
bool menu_input_allowed(MenuSystem *menu);

/* CInterface::AddAnimations (0x420d40): an animation widget made by code on
   `page`, `image` being a strip of `width`-wide frames, stopped until its mode
   is set. It is drawn only once its first frame step is due, like the
   original's. NULL when the page has no room. The pointer stays valid until
   the next widget is added. */
MenuWidget *menu_add_animation(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                               const char *image, int fps);

/* A text box made by code (the split-line AddTextBox 0x4205d0): the
   colours of a TEXTBOX block, the text.uib key or a literal string. */
typedef struct MenuTextBoxSpec {
    const char *name;
    int x, y, width, height;
    MenuColour background, highlight, lowlight, font;
    const char *text_key;        /* text.uib key, NULL none */
    const char *text;            /* a string shown instead, NULL none */
    MenuTextAlign align;
    bool underline;
} MenuTextBoxSpec;

/* CAnimation::SetMode (0x475570): a new mode starts (StartMode 0x4755c0)
   from frame 0 forwards (modes 1, 3, 4, 6) or from the last frame
   backwards (2, 5); the step modes keep the frame. The same mode again
   does nothing. */
void menu_animation_set_mode(MenuWidget *anim, int mode);

/* Widgets added by code, like the CInterface::Add* calls of the pages built
   in code (score, credits). They widen the page rectangle. The returned
   pointer stays valid until the next widget is added. */
MenuWidget *menu_add_text_box(MenuSystem *menu, MenuPage *page, const MenuTextBoxSpec *spec);
MenuWidget *menu_add_group_box(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                               MenuColour fill_colour, MenuColour border_colour, const char *image);
/* An edit box made by code (AddEditBox 0x4204c0): bar, edge and font colours. */
MenuWidget *menu_add_edit_box(MenuSystem *menu, MenuPage *page, const char *name, int x, int y, int width, int height,
                              MenuColour bar, MenuColour edge, MenuColour font, bool focused);
/* Append a stored command from its script line (CUIObject::AddCommand 0x4243a0). */
void menu_widget_add_command(MenuWidget *widget, const char *line);
/* Remove a widget by name (0x429350 find, 0x420f30 remove). */
void menu_remove_widget(MenuPage *page, const char *name);
/* Replace the page's background picture (AddBackground 0x41fc90). */
bool menu_set_background(MenuSystem *menu, MenuPage *page, const char *name);

/* Requests raised since the last call; returns the count and clears the queue. */
int menu_take_requests(MenuSystem *menu, MenuRequest *out, int capacity);

/* ---- variables ---- */

int32_t menu_get_int(MenuSystem *menu, const char *name);
void menu_set_int(MenuSystem *menu, const char *name, int32_t value);
const char *menu_get_string(MenuSystem *menu, const char *name);
void menu_set_string(MenuSystem *menu, const char *name, const char *value);
/* A GameState* / Anim* / GameType* / TRUE / FALSE constant, or a number; false when unknown. */
bool menu_constant(const char *token, int32_t *out);

/* ---- helpers shared by the screens ---- */

/* colours.uib name -> palette index; COLOUR_NONE for Transparent / None / unknown. */
MenuColour menu_colour(MenuSystem *menu, const char *name);
/* text.uib row by key (case-insensitive), -1 when missing. */
int menu_text_id(const MenuSystem *menu, const char *key);
const char *menu_text(const MenuSystem *menu, int id);
/* An image of the page cache, loaded on first use; NULL for NONE or a missing file. */
const UiImage *menu_page_image(MenuSystem *menu, MenuPage *page, const char *name);
/* Put a string into a text box (SetStringInTextBox / EnterText with a variable). */
void menu_widget_set_text(MenuWidget *widget, const char *text);
void menu_list_clear(MenuWidget *list);
/* Remove the selected row of a list box (CListBox::DelEntry 0x46f8f0). */
void menu_list_delete_selected(MenuWidget *list);
void menu_list_add(MenuWidget *list, const char *text, MenuColour colour);
/* The rows a list box shows at once (+0x788). */
int menu_list_visible_rows(const MenuSystem *menu, const MenuWidget *list);
/* AddEntry with the word wrap of 0x46f3e0: one row per line that fits the list's text width. */
void menu_list_add_wrapped(MenuSystem *menu, MenuWidget *list, const char *text, MenuColour colour);
void menu_request(MenuSystem *menu, MenuRequestType type, const char *text, int value);
/* QueueNavigation (0x45b9b0): queue a navigation, replacing a pending
   one; a NULL `target2` keeps the earlier second name. Processed by
   menu_update. */
void menu_navigate(MenuSystem *menu, MenuNavigation kind, const char *target, const char *target2, int count);
/* QueueNavigationIfIdle (0x45b940): the same, but only when nothing is
   queued, so only the first navigation command of a list takes effect. */
void menu_navigate_if_idle(MenuSystem *menu, MenuNavigation kind, const char *target, const char *target2, int count);
/* Run the stored commands of a widget (RunCommands 0x46ac70, menu_commands.h). */
void menu_execute(MenuSystem *menu, MenuPage *page, MenuWidget *widget, bool at_end);
/* Draw text in a box; `wrap` splits it into lines (text boxes), otherwise one centred line (buttons). */
void menu_draw_text_in_box(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height,
                           const char *text, MenuColour colour, MenuTextAlign align, bool underline, MenuColour underline_colour);
/* A menu picture at (x, y) inside `clip`: its palette indexes in 8-bit mode, its
   own colours in 16-bit mode; `opaque` draws transparent pixels too. */
void menu_blit_image(Framebuffer *buffer, const ClipRect *clip, const UiImage *image, int x, int y, bool opaque);

void menu_draw_text_line(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height,
                         const char *text, MenuColour colour, MenuTextAlign align);

#endif
