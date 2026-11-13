/* In-game interface state and input (engine-spec-v2/09-interface-ingame/):
   the pointer mode, command modes, sidebar pages and buttons, view
   bookmarks, group keys, message lines and the orders the input generates.
   Sits between the platform layer and the deterministic core; it queues
   orders through core/order_generators.h and keeps the selection in the
   objects (interface/selection.h). */
#ifndef DUNE2000_INTERFACE_INTERFACE_H
#define DUNE2000_INTERFACE_INTERFACE_H

#include "core/world.h"
#include "data/ui_resource.h"
#include "platform/sdl_platform.h"
#include "render/map_view.h"

#include <stdbool.h>
#include <stdint.h>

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
    CURSOR_ARROW = 0, CURSOR_MOVE = 1, CURSOR_ATTACK = 2, CURSOR_SELECT = 5, CURSOR_RADAR = 6, CURSOR_SELL = 7, CURSOR_REPAIR = 8,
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

#define MOVE_MARKER_COUNT 10            /* records at 0x50f000 */
#define MESSAGE_LINES 5                 /* the ring at 0x4fcabc */
#define MESSAGE_LINE_SIZE 128           /* 127 characters and the terminator (0x40cf46) */
#define MESSAGE_LINE_TICKS 200          /* a line lives 200 game ticks (0x40cfff) */

/* A move marker (spec 4.8, records of 16 bytes at 0x50f000): the EX_PUFF
   animation shown where a move or attack-ground order was given. A record
   whose frame has reached the animation's frame count is free. */
typedef struct MoveMarker {
    int x, y;                   /* +0 / +4: map pixels of the click */
    int frame;                  /* +8: EX_PUFF frame */
    int delay;                  /* +0xc: draws of the current frame; the frame advances after the third */
} MoveMarker;

/* The message lines over the map (0x40cf30 .. 0x40d040): a ring of five
   lines, `head` the next slot written (0x4fca8c), `tail` the oldest line
   (0x4fca90), `count` the lines shown (0x4fca88). */
typedef struct MessageLines {
    char text[MESSAGE_LINES][MESSAGE_LINE_SIZE];   /* 0x4fcabc */
    uint32_t expiry[MESSAGE_LINES];                /* 0x4fca94: game tick after which the line goes */
    int head, tail, count;
} MessageLines;

/* What the interface asks the audio layer to say, in the order the
   original's PlaySpeech_458760 calls happen during one pass. */
typedef enum SpeechKind {
    SPEECH_SAMPLE_KEY = 0,     /* PlaySpeech(FindSampleId(key), 0, 0, 0): BUTTON, S_ICONSCROLL, S_ENDSCROLL */
    SPEECH_SAMPLE_ID,          /* PlaySpeech(sample, 0, 0, 0) with a sample id (the repair click's unit voice, 0x42ce8c) */
    SPEECH_HOUSE,              /* PlayHouseSpeech_458840: a house voice, or a world announcement drained this frame */
    SPEECH_UNIT_RESPONSE       /* PlayUnitResponse_4874a0 over the units selected at the call */
} SpeechKind;

#define SPEECH_REQUESTS 16
#define SELECTION_BITS ((SIDE_POOL_SIZE + 7) / 8)

typedef struct SpeechRequest {
    uint8_t kind;              /* SpeechKind */
    bool confirm;              /* unit response: 1 an order was given (template +0x80), 0 a selection (+0x5c) */
    GameMessage message;       /* SPEECH_HOUSE */
    int sample;                /* SPEECH_SAMPLE_ID */
    const char *key;           /* SPEECH_SAMPLE_KEY */
    uint8_t selected[SELECTION_BITS];   /* SPEECH_UNIT_RESPONSE: the local side's unit +0x19 bytes at the call, one bit per slot */
} SpeechRequest;

/* The in-game interface. The selection itself is not kept here: it lives
   in the objects (unit +0x19, building +0x35, interface/selection.h). */
typedef struct Interface {
    int local_side;
    MapView view;                           /* gViewX_7941c8 / gViewY_7941cc */
    int cursor_mode;                        /* gCommandMode_50efa8: CURSOR_MODE_* */
    int sidebar_page;                       /* gSidebarPage_50efa0 */
    int building_scroll, unit_scroll;       /* first visible icon of each column (0x50efb0 / 0x50efb4) */
    int building_scroll_drawn, unit_scroll_drawn;   /* the positions drawn last frame (0x50efb8 / 0x50efbc) */
    int place_type;                         /* the building template of the side's building record (+0x2651c), drawn in mode 1 */
    bool dragging;                          /* gBoxDrag_50efc8 */
    int drag_x, drag_y;                     /* drag anchor in map pixels (0x50efc0 / 0x50efc4) */
    int cursor_id;                          /* gPointerMode_7941d0, kept from frame to frame */
    int frame;
    bool draw_steps_done;                   /* interface_draw_steps ran for the coming pass already */
    bool map_toggle;                        /* 0x50efac: the radar area shows the score panel (MapToggle, outside the campaign) */
    int radar_fade_next;                    /* 0x50efec: next fade step of the house emblem while the radar is off (0..65) */
    int radar_fade_step;                    /* step drawn this frame, 0..64; -1 none (the emblem stays as it is) */
    /* per sidebar button 0 hidden, 1 shown, 2 shown held down (0x50ee4c +
       0x18 * button): 0 and 1 are set by the page changes and the tab
       update, not derived from the page, so the STARPORT tab stays on the
       upgrade page and the UPGRADE tab on the starport page when they were
       shown on the build page; 2 is set by a press on the button (0x42af20)
       and goes back to 1 when the left button comes up (all buttons,
       0x42c7f0) or the right one (the four scroll buttons, 0x42c180) */
    uint8_t button_state[UI_BUTTON_COUNT];
    int build_blink;                        /* 0x50b7c8: the build page's 0..40 counter for "HOLD" / "READY" and the ready frame */
    int upgrade_blink;                      /* 0x50b7cc: the upgrade page's own 0..40 counter for "HOLD" */
    bool group_key_latched[CONTROL_GROUPS]; /* 0x50f120: the digit was acted on and is still held */
    int bookmark_x[VIEW_BOOKMARKS], bookmark_y[VIEW_BOOKMARKS];   /* 0x50efcc + slot * 8 */
    MessageLines message_lines;
    bool continue_requested;                /* the wait after the mission's end is over (0x431b37) */
    bool placement_valid;                   /* gPlacementFits_50efad, as the last frame's footprint showed it */
    int hover_x, hover_y;
    bool left_held;                         /* gLeftHeld_7941b0 as this frame's pass saw it (DrawSelectionBox 0x40b4e0) */
    bool menu_requested;                    /* Escape, Space or the Options button: open the in-game menu */
    SpeechRequest speech[SPEECH_REQUESTS];  /* this pass's speech calls, in call order */
    int speech_count;
    int puff_type;                          /* byte 0x6cec51: the EX_PUFF explosion type, -1 when missing */
    MoveMarker move_markers[MOVE_MARKER_COUNT];
    const char *player_name;                /* gNetPlayerName 0x6b1f88 for the alliance lines; NULL reads as "" */
} Interface;

/** Whether a speech request of this pass is the house voice `message`. */
bool interface_said(const Interface *interface, GameMessage message);

/** The local side's units a unit response speaks for (the units selected
    when PlayUnitResponse was called), in slot order; returns the count. */
int interface_response_units(const SpeechRequest *request, uint16_t *units, int capacity);

void interface_init(Interface *interface, const World *world, int local_side);

/** The EX_PUFF frame count (0x6ceb10[0x6cec51]): a move marker at this
    frame or beyond is free; 0 when the explosion type is missing. */
int interface_move_marker_frames(const Interface *interface, const World *world);

/** 0x43e780: shows a move marker at a map pixel. The first free record is
    taken; with none free, the one furthest into its animation (the first
    of equals) restarts at frame 0 and keeps its delay count, because the
    original clears the delay one record past the end (0x43e7ea), a write
    the port leaves out (docs/KNOWN-DIFFERENCES.md). */
void interface_add_move_marker(Interface *interface, const World *world, int map_x, int map_y);

/** The marker step of the draw (0x40fa9e .. 0x40fab7): every shown marker
    counts one draw and moves to its next frame after the third. */
void interface_advance_move_markers(Interface *interface, const World *world);

/** 0x40cf30: adds a message line (at most 127 characters) that lives
    200 game ticks from `tick`; with five lines shown the oldest is
    replaced. The original's loop that would shorten lines wider than the
    view never runs (its condition is inverted, 0x40cfc3), so long lines
    are kept whole. */
void interface_add_message_line(Interface *interface, const char *text, uint32_t tick);

/** 0x40cf09 / 0x40d040: drops the oldest line once the game tick has
    passed its expiry; one line per call, as the original does once per
    drawn frame. */
void interface_expire_message_line(Interface *interface, uint32_t tick);

/** The world's announcements of the last tick as the interface pass takes
    them: house speech requests (this call's only ones) and message lines
    (AddMessage 0x40cf30, which the original runs inside the tick). The
    differential test rig's headless mode calls it right after each tick;
    interface_update does the same at the start of the next pass. */
void interface_drain_announcements(Interface *interface, World *world);

/** GetSideViewOrigin 0x455e30: puts the view on the side's home - the
    primary construction yard, else its building of the lowest group (the
    first of equals, 0x455e7d), else its last MCV (or first unit) - clamped
    to [0, map * 32 - view - 1]; with select_mcv (the H key) an MCV found
    there becomes the side's only selected object. The view is left alone
    when the side owns nothing. */
void interface_home_view(Interface *interface, World *world, bool select_mcv);

/* The steps the original's frame draw takes before the input of the same
   frame (the click puffs advance 0x40fa00, the icon columns' drawn rows
   0x43101b, the build / upgrade page's blink counter 0x40e700 / 0x40f0a8,
   the radar fade, then the tabs 0x431309). interface_update runs them
   first unless they already ran for this pass (the differential test
   harness runs them before its dump 0, which the original writes after
   the first frame's draw). */
void interface_draw_steps(Interface *interface, World *world);

/* One frame of the interface: GameLoop's steps around the input (the
   tabs 0x431309, the radar fade, the drained announcements, Escape and
   Space 0x431567), then HandleGameLoopEvents 0x42b280 part by part: the
   pointer mode, edge scrolling, the sidebar arrow keys, the radar, the
   right and left buttons, the order keys, the view bookmarks and the group
   keys. Orders go to the world's queue; speech requests to `speech`. */
void interface_update(Interface *interface, World *world, const InputState *input, const UiResource *ui);

/* Whether a sidebar button is shown (its state byte is not 0). */
bool interface_button_visible(const Interface *interface, int button);

/* ButtonHit (0x42af20) without its `set` argument: the button is in its
   up state (1, so neither hidden nor held down), the point lies inside the
   size of its state-0 picture and the byte of its state-1 picture under
   the point is not 0, rows taken at that picture's width. */
bool interface_button_hit(const Interface *interface, const UiResource *ui, int button, int x, int y);

/* The icon area as the left release tests it (0x42c8a2): strictly inside
   501 < x < 623 and 184 < y < 372, the gap between the columns included. */
bool interface_in_icon_area(int x, int y);

/* The slot (0..7) of the upgrade and starport pages under a screen point
   as their click tests take it (0x42c8a2 .. 0x42c911, 0x42c97d,
   0x42c0aa, 0x42e126): inside the icon area, two to a row, the right one
   from x 562 on; -1 outside. */
int interface_upgrade_slot_at(int x, int y);

/* The cursor over a cell that holds no unit and no building while own
   units are selected (0x42b72e..0x42b78f, spec 11): Ctrl with an armed unit
   selected attacks; a cell that is both drive-on and walk-on moves, or
   attacks when it holds spice and the whole selection is harvesters; a
   walk-on cell without drive-on takes the grey infantry cursor when any
   selected unit is infantry; everything else (cliffs, drive-on only cells,
   infantry-only cells for vehicles) shows the no-action cursor. The click
   itself has no terrain test (0x42d8c2), so this only changes the cursor. */
int interface_ground_cursor(const Interface *interface, const World *world, uint32_t cell_flags, bool ctrl);

/* The unit or building under a map pixel (screen coordinates) by the
   units' selection boxes, kind OBJECT_FREE when none; used by the tool
   tips (port helper, not an original function). */
ObjectKind interface_object_at(const World *world, const MapView *view, int screen_x, int screen_y, int *side,
                               uint16_t *index);

/* The build page's columns in the order of the side's icon lists
   (+0x260bc / +0x261b4): the buildings as groups (type ids), the units as
   templates; returns the count. */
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
