/*
 * Copy of difftest/common/scenario.h of the differential test rig
 * (~/Developer/experiments/dune/difftest, owner decision 18); keep the two
 * identical so the original and the port read scenarios and dumps alike.
 *
 * Differential test scenario: what to start, with which random seed, which
 * player orders to give at which ticks, and at which ticks to dump the game
 * state. The text format is described in difftest/README.md ("Scenario
 * files"). The same parser is compiled into the original-side hook DLL and
 * (as a copy, src/difftest/scenario.c of the port) into the port, so both
 * read a scenario identically.
 *
 * Portable C17: no platform headers.
 */
#ifndef DIFFTEST_SCENARIO_H
#define DIFFTEST_SCENARIO_H

#include <stdbool.h>
#include <stdint.h>

#define SCENARIO_MAX_ORDERS 256
#define SCENARIO_MAX_DUMPS 1024
#define SCENARIO_MAX_WORDS 96      /* words on one line; more is an error */
#define SCENARIO_MAX_LIST 64
#define SCENARIO_MAX_INPUTS 2048

/* How the mission is started. */
typedef enum ScenarioMode {
    SCENARIO_CAMPAIGN = 0,   /* gGameType 0: a campaign mission by its code, e.g. A1V1 */
    SCENARIO_SKIRMISH = 1    /* gGameType 1: a map of Data\maps with _PRAC.MIS */
} ScenarioMode;

/*
 * One player order, in the fields of the original's 0xa8-byte order record
 * (engine-spec-v2 01-foundations/order-queue.md, 03-units/process-order*.md).
 * The order is queued in the frame after the tick `tick` has run, i.e. while
 * gGameTicks == tick, exactly where HandleGameLoopEvents would queue a
 * player's click; the order queue then adds the single-player latency.
 */
typedef struct ScenarioOrder {
    uint32_t tick;
    uint8_t kind;                   /* record +0x23 (0x13 .. 0x32) */
    uint8_t side;                   /* record +0x24 */
    uint8_t building_x;             /* record +0x14 (byte), cell of a building to place */
    uint8_t building_y;             /* record +0x18 (byte) */
    uint16_t x;                     /* record +0x1a, target cell column */
    uint16_t y;                     /* record +0x1c, target cell row */
    uint16_t target_slot;           /* record +0x1e, 0xffff when not given */
    uint8_t target_side;            /* record +0x22, 0xff when not given */
    uint16_t count;                 /* record +0x20, words in `list` */
    uint16_t list[SCENARIO_MAX_LIST];   /* record +0x26: object slots, or one parameter */
} ScenarioOrder;

/* Player input events (round 4), as the window procedure 0x49f930 receives
   them (09-interface-ingame/input-state.md). */
typedef enum ScenarioInputKind {
    INPUT_MOUSE_MOVE = 0,   /* WM_MOUSEMOVE to (x, y) */
    INPUT_LEFT_DOWN,        /* WM_MOUSEMOVE to (x, y), then WM_LBUTTONDOWN at (x, y) */
    INPUT_LEFT_UP,          /* WM_MOUSEMOVE, then WM_LBUTTONUP */
    INPUT_LEFT_DOUBLE,      /* WM_MOUSEMOVE, then WM_LBUTTONDBLCLK (the second press of a double click) */
    INPUT_RIGHT_DOWN,       /* WM_MOUSEMOVE, then WM_RBUTTONDOWN */
    INPUT_RIGHT_UP,         /* WM_MOUSEMOVE, then WM_RBUTTONUP */
    INPUT_KEY_DOWN,         /* WM_KEYDOWN of a Windows virtual-key code */
    INPUT_KEY_UP            /* WM_KEYUP */
} ScenarioInputKind;

/*
 * One input event. It is delivered in the frame of tick `tick` whose
 * index among that tick's frames is `frame` (0 = the first frame after the
 * tick ran), at the point of the frame where the original pumps its window
 * messages (GameLoop 0x431488, before HandleGameLoopEvents). A frame
 * without a tick (a menu page open: single player pauses, 0x431695) keeps
 * the tick and counts up `frame`; an event whose frame never comes (the
 * game ticked on) is delivered in the next frame. Events of one frame are
 * delivered in file order.
 */
typedef struct ScenarioInput {
    uint32_t tick;
    uint32_t frame;
    uint8_t kind;            /* ScenarioInputKind */
    uint16_t x, y;           /* screen pixels (640 x 400) for the mouse events */
    uint8_t key;             /* virtual-key code for the key events */
} ScenarioInput;

/* A whole scenario. Fields not named in the file keep the defaults of
   scenario_defaults(). */
typedef struct Scenario {
    char name[64];
    ScenarioMode mode;
    char mission[16];               /* campaign: mission code, e.g. "A1V1" */
    char map[32];                   /* skirmish: map name without extension, e.g. "2PLAY1" */
    int difficulty;                 /* word 0x4e3084: 0 easy, 1 normal, 2 hard */
    uint32_t seed;                  /* C runtime seed 0x4e9640 at GameLoop entry */
    uint32_t last_tick;             /* the run stops after this tick */
    /* skirmish options (the globals the skirmish page sets) */
    int player_house;               /* g_6b2380 */
    int player_colour;              /* g_6b2384 */
    int opponents;                  /* gOpponentCount_4ddcc4 */
    int credits;                    /* gStartCredits_4ddcc0 (word) */
    int start_units;                /* gStartUnitCount_4ddcb8 */
    int tech_level;                 /* gStartTechLevel_4ddcbc */
    int crates;                     /* g_6b2374 */
    int worms;                      /* gWormLimit_6b2378 */
    /* the colour depth the game runs at: 8 or 16 bits per pixel. The
       original's run script starts DUNE2000.DAT with `-8` for 8 (its
       command line wins over dune2000.cfg, ReadConfigFile 0x460d90); the
       port dumps the 8-bit palette and particle colours then. */
    int depth;
    /* dumps */
    uint32_t dump_ticks[SCENARIO_MAX_DUMPS];
    int dump_count;
    /* orders, sorted by tick in file order */
    ScenarioOrder orders[SCENARIO_MAX_ORDERS];
    int order_count;
    /* input events, sorted by (tick, frame) in file order; a scenario with
       any input runs the game's interface on both sides (README) */
    ScenarioInput inputs[SCENARIO_MAX_INPUTS];
    int input_count;
} Scenario;

/* Defaults: campaign A1V1, normal, seed 1, 2000 ticks, 16 bits per pixel,
   skirmish options of a new dune2000.cfg (6 units, tech 7, 4000 credits,
   1 opponent). */
void scenario_defaults(Scenario *scenario);

/* Read a scenario file. On failure returns false and writes a message
   ("file:line: reason") into `error`. */
bool scenario_load(const char *path, Scenario *scenario, char *error, int error_size);

/* True when input event `input` is due in a frame of tick `tick` that is
   the `frame`-th of that tick (see ScenarioInput). */
bool scenario_input_due(const ScenarioInput *input, uint32_t tick, uint32_t frame);

/* True when the state is to be dumped after tick `tick`. */
bool scenario_dumps_at(const Scenario *scenario, uint32_t tick);

/* The order kind for a name such as "move" (0 when unknown); numbers
   ("0x13", "19") are accepted as well. */
int scenario_order_kind(const char *name);

#endif
