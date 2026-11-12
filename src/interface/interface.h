/* In-game interface state and input mapping (spec 7.2.3, 11.4): selection,
   cursor modes, sidebar pages and the orders they generate. Sits between
   the platform layer and the deterministic core; it only queues orders. */
#ifndef DUNE2000_INTERFACE_INTERFACE_H
#define DUNE2000_INTERFACE_INTERFACE_H

#include "core/world.h"
#include "data/ui_resource.h"
#include "platform/sdl_platform.h"
#include "render/map_view.h"

#include <stdbool.h>
#include <stdint.h>

#define SELECTION_MAX 64
#define CONTROL_GROUPS 10
#define VIEW_BOOKMARKS 4
#define SCROLL_STEP 20                 /* 0x4e6cf0 */
#define ICON_COLUMN_SIZE 4
#define ICON_WIDTH 60
#define ICON_HEIGHT 47
#define ICON_PITCH 47
#define ICON_LABEL_Y 16                /* "Ready" / "Hold" below the icon top (0x40e9d8) */
#define BUILDING_COLUMN_X 501
#define UNIT_COLUMN_X 563
#define ICON_COLUMN_Y 184
#define RADAR_X 497
#define RADAR_Y 8
#define RADAR_SIZE 128
#define POWER_BAR_X 485
#define POWER_BAR_Y 172
#define CREDITS_X 390                  /* 0x4de3bc */
#define CREDITS_Y 0                    /* 0x78e0a0: zero in the retail build (no ui_<language>.dat) */
#define CREDITS_DIGIT_PITCH 10

enum CursorMode {
    CURSOR_MODE_NORMAL = 0, CURSOR_MODE_PLACE = 1, CURSOR_MODE_REPAIR = 2, CURSOR_MODE_SELL = 3,
    CURSOR_MODE_ORNITHOPTER = 4, CURSOR_MODE_DEATH_HAND = 5
};

enum SidebarPage { PAGE_BUILD = 1, PAGE_STARPORT = 2, PAGE_UPGRADE = 3 };

/* Mouse cursor ids of MOUSE.R8 (33 cursors x 8 frames, set through 0x434200). */
enum CursorId {
    /* MOUSE.R8 cursor ids, identified from the pictures (spec 4.8 does not name them):
       1 green arrowed ring, 2 red ring, 5 pulsing corner brackets, 6 a small green ring */
    CURSOR_ARROW = 0, CURSOR_MOVE = 1, CURSOR_ATTACK = 2, CURSOR_SELECT = 5, CURSOR_RADAR = 1, CURSOR_SELL = 7, CURSOR_REPAIR = 8,
    CURSOR_ORNITHOPTER = 9, CURSOR_SELL_OK = 10, CURSOR_REPAIR_OK = 11, CURSOR_DEPLOY = 12, CURSOR_NO_DEPLOY = 13, CURSOR_NO_ACTION = 3, CURSOR_ENTER = 4, CURSOR_SABOTAGE = 31, CURSOR_DEATH_HAND = 30,
    /* the grey move ring (last row of MOUSE.R8): infantry may walk here, vehicles may not (0x42b786) */
    CURSOR_INFANTRY_MOVE = 32,
    /* edge scrolling (0x42bc1b..0x42be85): eight arrows, then the same eight
       with a bar for "the map ends here" */
    CURSOR_SCROLL_UP = 14, CURSOR_SCROLL_UP_RIGHT = 15, CURSOR_SCROLL_RIGHT = 16, CURSOR_SCROLL_DOWN_RIGHT = 17,
    CURSOR_SCROLL_DOWN = 18, CURSOR_SCROLL_DOWN_LEFT = 19, CURSOR_SCROLL_LEFT = 20, CURSOR_SCROLL_UP_LEFT = 21,
    CURSOR_END_UP = 22, CURSOR_END_UP_RIGHT = 23, CURSOR_END_RIGHT = 24, CURSOR_END_DOWN_RIGHT = 25,
    CURSOR_END_DOWN = 26, CURSOR_END_DOWN_LEFT = 27, CURSOR_END_LEFT = 28, CURSOR_END_UP_LEFT = 29
};

typedef struct Selection {
    uint16_t units[SELECTION_MAX];
    int unit_count;
    uint16_t building;          /* NO_OBJECT none */
} Selection;

typedef struct Interface {
    int local_side;
    MapView view;
    int cursor_mode;
    int sidebar_page;
    int building_scroll, unit_scroll;       /* first visible icon of each column */
    int place_type;                         /* building type being placed in mode 1 */
    Selection selection;
    bool dragging;
    int drag_x, drag_y;                     /* drag start in screen pixels */
    int cursor_id;
    int cursor_frame;
    int frame;
    int pressed_button;                     /* sidebar button held down, -1 none */
    bool map_toggle;                        /* radar shows the score panel */
    int radar_fade_next;                    /* 0x50efec: next fade step of the house emblem while the radar is off (1..65) */
    int radar_fade_step;                    /* step drawn this frame, 1..64; 0 draws the emblem plainly */
    bool radar_seen;                        /* the radar was on once, so the emblem fades in over the last map */
    bool starport_tab;                      /* the side owns a starport: the STARPORT tab shows (0x50ef3c) */
    bool upgrade_tab;                       /* an upgrade is possible: the UPGRADE tab shows (0x50ef24) */
    bool group_key_latched[CONTROL_GROUPS]; /* 0x50f120: the digit was acted on and is still held */
    int bookmark_x[VIEW_BOOKMARKS], bookmark_y[VIEW_BOOKMARKS];
    GameMessage message_log[4];             /* the last announcements, newest first */
    int message_text_id[4];                 /* text.uib ids of MESSAGE_TEXT entries */
    bool continue_requested;                /* the wait after the mission's end is over (0x431b37) */
    int message_age[4];
    bool placement_valid;
    int hover_x, hover_y;
    bool menu_requested;                    /* Escape or the Options button: open the in-game menu */
    GameMessage new_messages[16];           /* announcements drained this frame, for the audio layer */
    const char *ui_samples[8];              /* interface sounds of this frame (samples.uib keys), queued like 0x458760 */
    int ui_sample_count;
    int new_message_count;
    int response_count;                     /* unit responses requested this frame */
    bool response_confirm;                  /* confirmation (order) rather than selection */
    uint16_t response_unit;                 /* answers alone instead of the selection (repair click), NO_OBJECT */
} Interface;

void interface_init(Interface *interface, const World *world, int local_side);

/** 0x455e30: puts the view on the side's home - the primary construction
    yard, else its building of the highest type id, else its last MCV (or
    first unit) - and, with select_mcv (the H key), selects that MCV. The
    view is left alone when the side owns nothing. */
void interface_home_view(Interface *interface, World *world, bool select_mcv);

/* Handle one frame of input (HandleGameLoopEvents 0x42b280 + 0x4333a0):
   scrolling, sidebar buttons, icon clicks, map clicks, keys. Orders go to
   the world's queue. */
void interface_update(Interface *interface, World *world, const InputState *input, const UiResource *ui);

/* Whether a sidebar button shows on the current page (and tab state). */
bool interface_button_visible(const Interface *interface, int button);

/* The sidebar button under a screen point for the current page, or -1. */
int interface_button_at(const Interface *interface, const UiResource *ui, int x, int y);

/* The icon slot under a screen point: column 0 buildings, 1 units; row 0..3; false when none. */
bool interface_icon_at(int x, int y, int *column, int *row);

/* The cursor over a cell that holds no unit and no building while own
   units are selected (0x42b72e..0x42b78f, spec 11): Ctrl with an armed unit
   selected attacks; a cell that is both drive-on and walk-on moves, or
   attacks when it holds spice and the whole selection is harvesters; a
   walk-on cell without drive-on takes the grey infantry cursor when any
   selected unit is infantry; everything else (cliffs, drive-on only cells,
   infantry-only cells for vehicles) shows the no-action cursor. The click
   itself has no terrain test (0x42d8c2), so this only changes the cursor. */
int interface_ground_cursor(const Interface *interface, const World *world, uint32_t cell_flags, bool ctrl);

/* The unit or building under a map pixel (screen coordinates), kind OBJECT_FREE when none. */
ObjectKind interface_object_at(const World *world, const MapView *view, int screen_x, int screen_y, int *side,
                               uint16_t *index);

/* Build the ordered type lists shown on the build page: returns the count. */
int interface_buildable_buildings(const World *world, int side, int *types, int capacity);
int interface_buildable_units(const World *world, int side, int *templates, int capacity);

/* Placement of a building template at a tile (0x40fda0, concrete 0x4100b0):
   returns the mask cells (bit row * 4 + column) that are fit to build on -
   inside the map, near an own building or own concrete, free of 0x13f8,
   buildable, not in row 0, and for concrete not slabbed yet - and sets
   *valid: every cell for a building, any cell for concrete. */
uint16_t interface_placement_cells(const World *world, int side, int template_index, int tile_x, int tile_y, bool *valid);

/* The *valid result of interface_placement_cells. */
bool interface_placement_valid(const World *world, int side, int template_index, int tile_x, int tile_y);

#endif
