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

/* A colour as the widgets keep it: the colours.uib row FindColour
   (0x475f10) returns. Every shape and string draws the row's 0x00RRGGBB
   value (`g_790078[row]->value_4`, menu_colour_rgb), the exact 16-bit word
   in 16-bit colour and the nearest palette entry in 8-bit colour
   (menu_pen). Row 0 is "Transparent" (value 0, so black when drawn); an
   unknown name finds row 0 as well. The widgets that save the screen
   under them test for row 0 themselves, as the original does. */
typedef int MenuColour;
#define MENU_COLOUR_TRANSPARENT 0

/* One of the two arrow buttons of a list box: a CButton the CListBox
   constructor makes by code (0x46ec2a, 0x46ed78) at the box's top or
   bottom right corner, 16 x 16 unless a picture gives its own size. */
typedef struct MenuListArrow {
    int x, y, width, height;
    bool armed;                  /* +0x798: the press started on it and the button is held */
    bool pressed;                /* +0x79c: drawn down */
    const UiImage *image[2];     /* up, down picture */
    bool distinct_pictures;      /* the two picture names differ (_stricmp) */
} MenuListArrow;

typedef struct MenuWidget {
    MenuWidgetType type;
    char name[MENU_NAME_LENGTH];
    int x, y, width, height;
    bool disabled;               /* +0x776: a released button fires nothing (DisableThis) */
    bool redraw_each_time, grab_background;
    MenuCommand commands[UI_SCRIPT_MAX_COMMANDS];
    int command_count;

    /* the colour slots of each class in .UIL order; a multi-state box has
       its border and ten state colours */
    MenuColour colour[11];
    int text_id;                 /* text.uib row, -1 none */
    int text_id2;                /* toggle buttons: the caption while the state is set (+0x784) */
    char text[MENU_STRING_LENGTH];   /* edit box contents or a string shown instead of text_id */
    bool has_text_override;
    const UiImage *image[10];    /* buttons: 0 up, 1 down; list boxes: region, bar, top up/down, bottom up/down */
    int image_count;
    bool distinct_pictures;      /* buttons: the up and down picture names differ (_stricmp, 0x46dc9e) */

    /* buttons and toggle buttons */
    bool armed;                  /* +0x798 / +0x7a0: the press started on it and the button is held */
    bool pressed;                /* +0x79c / +0x7a4: drawn down */
    bool flashing;               /* +0x7ad: CButton::Flash's down look (ForceButtonDown) */
    unsigned flash_start_ms;     /* +0x7b0; the flash lasts 500 ms (+0x7b4) */

    /* state */
    bool checked, focused, enter_actions, no_highlight, stay_selected;
    bool toggle_state;
    int state, state_count;      /* multistate */
    MenuTextAlign align;
    bool underline, cropped, multi_select, empty_slot;
    int minimum, maximum, step, value;     /* value bars: +0x7a4, +0x7a8, +0x7ac, +0x7b0 (unsigned in the original) */
    int low_limit, high_limit;             /* value bars: the page's narrower range +0x7b4 / +0x7b8 */
    bool shows_number;
    int thumb_left, thumb_right;           /* value bars: the thumb's x range +0x7bc / +0x7c4 (top and bottom are the bar's) */
    bool dragging;                         /* value bars +0x7dc, list boxes +0x7e4: the thumb is dragged */
    bool repeating;                        /* value bars +0x7e0: held beside the thumb, stepping every 200 ms */
    unsigned repeat_ms;                    /* value bars +0x7e4: the last step */
    int drag_offset;                       /* value bars +0x7e8 (x), list boxes +0x818 (y): pointer less thumb edge */
    int edit_flags, max_characters;        /* edit boxes: NoSpaces 1, NoNumbers 2, NoLetters 4, NoOtherChars 8; 0 no limit */
    int cursor;                            /* edit boxes: the insertion point (+0xa9c) */

    /* list boxes (list-box.md): growing arrays of heap texts, colours,
       data words and multi-select marks */
    char **entries;              /* +0x790, an entry may be NULL (the empty slot) */
    MenuColour *entry_colours;   /* +0x798 */
    uint32_t *entry_data;        /* +0x794 */
    uint8_t *entry_marks;        /* +0x7fc */
    int capacity;                /* +0x78c */
    int rows;                    /* +0x788: h / font height, set by the constructor */
    int entry_count;             /* +0x78a */
    int selected;                /* +0x7e8: 1-based, 0 none (and the empty slot) */
    int current_row;             /* +0x7ea: the row last clicked or set */
    int top;                     /* +0x79c: first visible entry */
    int last;                    /* +0x79e: last visible entry */
    bool scrollable;             /* +0x7a0: more entries than rows */
    int thumb_top, thumb_bottom; /* +0x7c8 / +0x7d0 */
    MenuListArrow arrows[2];     /* +0x7ec up, +0x7f0 down */

    /* animations: frames side by side in image[0] */
    int frame_count, frame, fps;
    MenuAnimationMode mode;
    int direction;
    unsigned frame_time_ms;
    bool hidden_until_step;      /* nothing drawn until DoAnimation first draws it (0x475630 -> 0x4759d0) */
    bool hidden;                 /* +0x798: Draw shows the background only (a once-mode ended with hideAtEnd) */
    bool hide_at_end;            /* +0x799 */
    bool finished;               /* movies: their commands run once */
    bool movie_requested;        /* movies: the application is playing it */
} MenuWidget;

typedef struct MenuPage {
    char name[MENU_NAME_LENGTH];        /* registry key, e.g. MAINMENU; a briefing page has its file's name */
    int menu_row;                       /* +0: the menus.uib row (FindPageIndex 0x476040), -1 for a briefing page */
    const UiImage *background;          /* +0x54, one of `images` */
    bool has_background;
    MenuWidget *widgets;
    int widget_count;
    int left, top, right, bottom;       /* +0x40: starts as (640, 400, 0, 0); every added widget widens it */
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
    MENU_REQUEST_VOICE,                /* text = samples.uib key, queued as speech (0x458760(id, 0, 0, 0));
                                          value 1: UpdateSpeech right after it (the globe, 0x4149f4) */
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

/* A busy-wait loop of the original that a page update has entered: the
   program stands still (no frame drawn, no input read, no music buffer
   handed over) until the loop ends. The application keeps the window
   alive meanwhile and calls menu_continue_hold. */
typedef enum MenuHold {
    MENU_HOLD_NONE = 0,
    MENU_HOLD_SCORE_PAUSE,             /* FinishScoreCount 0x427cf2 inside a two-second phase pause */
    MENU_HOLD_GLOBE_SPEECH             /* NextRevealRegion 0x414879, 0x41495f, 0x414a3f, 0x414a00 */
} MenuHold;

typedef enum MenuNavigation {
    NAV_NONE = 0, NAV_QUIT, NAV_BACK_AND_JUMP, NAV_BACK, NAV_GO_BACK, NAV_GO_BACK_AND_JUMP, NAV_JUMP,
    NAV_QUIT_AND_JUMP, NAV_REMOVE, NAV_BACK_TO, NAV_BACK_TO_AND_JUMP
} MenuNavigation;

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
    char player_name[MENU_STRING_LENGTH];
    char chosen_stem[16];        /* the globe's pick */
    char music_directory[1024];  /* the .aud music tracks (set by the application), "" none */
    /* The file a jukebox row plays: row n plays the n-th .aud file of the
       music directory, music_ text or not (GetMusicFileName 0x45e8d0), so
       a row can play another file than its title names, as in the original. */
    char track_stems[MENU_LIST_ENTRIES][16];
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
    bool speech_playing;         /* 0x78e16c: a speech sample is playing (set by the application) */
    MenuHold hold;               /* the busy-wait loop the last update entered, MENU_HOLD_NONE none */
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
/* The Find* accessors (FindButton 0x461630 .. FindAnimation 0x461a80,
   FindTextBox 0x4292d0, FindAnimation 0x429350): the first widget of one
   class with the name (compared with case) in slot order. */
MenuWidget *menu_find_widget_of_type(MenuPage *page, const char *name, MenuWidgetType type);
bool menu_is_open(const MenuSystem *menu, const char *name);

/* Feed one frame of input, advance animations, run the deferred navigation. */
void menu_update(MenuSystem *menu, const InputState *input, unsigned now_ms);
/* Go on with the busy-wait loop `menu->hold` names, at `now_ms`, with
   the speech flag 0x78e16c as it is now (the caller runs the loop's
   UpdateSpeech calls). When the loop ends, the rest of the page update it
   interrupted runs and `hold` returns to MENU_HOLD_NONE. Returns true
   while the program is still held. */
bool menu_continue_hold(MenuSystem *menu, unsigned now_ms, bool speech_playing);
/* Draw every page from the bottom up (0x424630). `over_game` pages leave the background alone. */
void menu_draw(MenuSystem *menu, Framebuffer *buffer);

/* Keep the frame just shown: a transition starts from it (0x45a8a0 copies
   the screen). The application calls this after every presented frame. */
void menu_remember_screen(MenuSystem *menu, const Framebuffer *buffer);

/* The movie asked for by MENU_REQUEST_MOVIE ended or was skipped: the MOVIE
   widget's commands run (CMovie 0x475c70 then the page's navigation). */
void menu_movie_finished(MenuSystem *menu);

/* StepPageTransition (0x45a9e0), the first thing UpdatePages does
   (0x45a588): one step of a running page transition. Returns true while
   the transition still owns the screen; otherwise the menus' input is
   switched on (see menu.c). menu_update starts with it; the game loop
   calls it on its frames without a page, as GameLoop runs UpdatePages
   every frame (0x43105c). */
bool menu_step_transition(MenuSystem *menu, unsigned now_ms);

/* 0x459610: switch the menus' mouse input and cursor on or off. Switching
   it on refuses the next 10 checks still, so a click made while it was off
   does not land at once. */
void menu_set_input_enabled(MenuSystem *menu, bool enabled);
/* 0x459640: one check of the menus' input state, made by every mouse event
   and once per menu-loop frame for the cursor; it uses up one refused check. */
bool menu_input_allowed(MenuSystem *menu);
/* Whether the pointer is drawn above the open pages this frame
   (DrawPointer 0x40b2b0's second argument). GameLoop (`game_loop` true,
   pages above a running mission) always passes 1 (0x4312dc) and never asks
   0x459640; the menu loop passes the answer of one 0x459640 check
   (MenuState 0x42a62a, DrawMenuFrame 0x47addc), which uses up a refused
   check. */
bool menu_pointer_shown(MenuSystem *menu, bool game_loop);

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
/* Remove a widget of a class by name (a Find* accessor, then RemoveObject 0x420f30). */
void menu_remove_widget(MenuPage *page, const char *name, MenuWidgetType type);
/* Replace the page's background picture (AddBackground 0x41fc90). */
bool menu_set_background(MenuSystem *menu, MenuPage *page, const char *name);

/* The file of a save slot: <save directory>/S<slot>.SAV, P<slot>.SAV in a
   skirmish (gGameType 1), as GetGameSaves and UISaveGame name them. */
void menu_save_file_path(MenuSystem *menu, int slot, char *out, size_t out_size);
/* HasSaveInSlot0 (0x47aa70): whether the slot-0 file of the game type opens. */
bool menu_has_save_in_slot0(MenuSystem *menu);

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

/* FindColour (0x475f10): the colours.uib row of a name (case sensitive),
   MENU_COLOUR_TRANSPARENT (row 0) when it is missing. */
MenuColour menu_colour(MenuSystem *menu, const char *name);
/* The row's colour as the shapes take it, 0x00RRGGBB (byte 2 red, byte 1
   green, byte 0 blue); 0 for a row outside the table. */
uint32_t menu_colour_rgb(const MenuSystem *menu, MenuColour colour);
/* The row's colour in the frame's depth (10-render/shapes.md): the 16-bit
   word ColourToPixel16 (0x4174f0) makes of it, and in 8-bit colour the
   nearest of entries 2..255 of the palette the frame is shown with
   (NearestColour 0x419d90 with 0, 0, 1 over gPalette_794170). */
HudPen menu_pen(const MenuSystem *menu, const Framebuffer *buffer, MenuColour colour);
/* text.uib row by key (case-insensitive), -1 when missing. */
int menu_text_id(const MenuSystem *menu, const char *key);
const char *menu_text(const MenuSystem *menu, int id);
/* The file kinds of a menu picture: LoadMenuImage's choice (0x479650),
   or the .tga / .bmp an animation names (0x4752e5). */
typedef enum MenuPictureKind { MENU_PICTURE_MENU, MENU_PICTURE_TGA, MENU_PICTURE_BMP } MenuPictureKind;
/* An image of the page cache, loaded on first use; NULL for NONE (any
   case) or a missing file. */
const UiImage *menu_page_picture(MenuSystem *menu, MenuPage *page, const char *name, MenuPictureKind kind);
/* menu_page_picture with LoadMenuImage's choice of file. */
const UiImage *menu_page_image(MenuSystem *menu, MenuPage *page, const char *name);
/* FindTextId (0x475f90): the text.uib row whose key matches, ignoring
   case; the last match wins; 0 when none does. */
int menu_find_text_id(const MenuSystem *menu, const char *key);
/* CGroupBox::SetfBackImageName (0x46e760): a new picture, whose size the
   box takes; NONE keeps the size. */
void menu_group_box_set_picture(MenuSystem *menu, MenuPage *page, MenuWidget *box, const char *name);
/* Put a string into a text box (SetStringInTextBox / EnterText with a variable). */
void menu_widget_set_text(MenuWidget *widget, const char *text);
/* CListBox::ClearEntries (0x46fe60): no entries, the first row at the
   top; the selection, the marks and the thumb stay. */
void menu_list_clear(MenuWidget *list);
/* CListBox::DelEntry (0x46f8f0): the selected entry goes; a selection past
   the new end moves to the last entry (SetCurrentRow, so the list's
   special commands may run). */
void menu_list_delete_selected(MenuSystem *menu, MenuPage *page, MenuWidget *list);
/* CListBox::AddEntry (0x46f1f0): `colour` MENU_COLOUR_TRANSPARENT is the list's font
   colour; a cropped list first drops its oldest entries. */
void menu_list_add_entry(MenuSystem *menu, MenuPage *page, MenuWidget *list, const char *text, MenuColour colour,
                         uint32_t data);
/* AddEntry with the data word 0. */
void menu_list_add(MenuSystem *menu, MenuPage *page, MenuWidget *list, const char *text, MenuColour colour);
/* The rows a list box shows at once (+0x788). */
int menu_list_visible_rows(const MenuSystem *menu, const MenuWidget *list);
/* CListBox::AddWrappedEntry (0x46f3e0): one entry per line that fits the
   list's width less 20 pixels. */
void menu_list_add_wrapped(MenuSystem *menu, MenuPage *page, MenuWidget *list, const char *text, MenuColour colour);
/* CListBox::SetCurrentRow (0x46fed0): `row` is 1-based, 0 none. */
void menu_list_set_current_row(MenuSystem *menu, MenuPage *page, MenuWidget *list, int row, bool double_click);
/* A new first visible entry with its last entry and the thumb (the code
   the map list and the selection keepers inline, 0x462762, 0x479461);
   nothing when it does not change. */
void menu_list_scroll_to(MenuWidget *list, int first);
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
/* A menu picture at (x, y) inside `clip`: its palette indexes in 8-bit mode, its
   own colours in 16-bit mode; `opaque` draws transparent pixels too. */
void menu_blit_image(Framebuffer *buffer, const ClipRect *clip, const UiImage *image, int x, int y, bool opaque);

void menu_draw_text_line(MenuSystem *menu, Framebuffer *buffer, int x, int y, int width, int height,
                         const char *text, MenuColour colour, MenuTextAlign align);

#endif
