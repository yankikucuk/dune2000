/* The score screen and the high score table (spec 11.6): the statistics
   of the finished mission are gathered by the application into eight
   records, the page counts the pairs up with S_SCORETICK, and a campaign
   result is inserted into GameSave/hs.dat. */
#ifndef DUNE2000_INTERFACE_SCORE_H
#define DUNE2000_INTERFACE_SCORE_H

#include "interface/menu.h"

#include <stdbool.h>
#include <stdint.h>

/* The pause after the units and the buildings phase of the count
   (0x4271cb: the count waits while GetTickCount minus the start is below
   two seconds). */
#define SCORE_PAUSE_MS 2000

/* One 60-byte record of 0x7906d0. */
typedef struct ScoreRecord {
    bool active;
    uint8_t house;
    uint8_t colour;              /* the side's colour (0x510140) */
    uint8_t relation;            /* diplomacy with the player: 0 allied / self, else enemy */
    bool computer;               /* run by the computer (the opponent record's active flag, 0x4ec3e1) */
    uint8_t place;               /* elimination order (0x790640), 0xff never eliminated */
    int32_t units_lost, buildings_lost, spice_harvested, units_destroyed, buildings_destroyed;
} ScoreRecord;

typedef struct ScoreStats {
    ScoreRecord records[8];
    int local_side;
    int house;                   /* 0 Atreides, 1 Harkonnen, 2 Ordos */
    int mission_number;          /* the completed mission, 1..9 */
    float multiplier;            /* campaign record +0x30 */
    bool lost;
    bool campaign;               /* only campaign games save a high score */
} ScoreStats;

#define HIGH_SCORE_SLOTS 5       /* the records of hs.dat */
#define HIGH_SCORE_ROWS 6        /* with the scratch record behind them (0x50eb74) */
#define HIGH_SCORE_NAME 200

typedef struct HighScore {
    uint8_t used;
    int32_t rank;                /* 0..11 */
    char name[HIGH_SCORE_NAME];
    int32_t house;               /* 3 = other */
    uint8_t mission;
    int32_t score;
} HighScore;

typedef struct HighScoreTable {
    HighScore slots[HIGH_SCORE_ROWS];
    int new_slot;                /* the row just inserted, -1 none */
} HighScoreTable;

/* The live state of an open SCORE page. */
typedef struct ScoreScreen {
    ScoreStats stats;
    int our_target[3], their_target[3];     /* units, buildings, spice */
    int our_shown[3], their_shown[3];
    bool paused;                 /* byte 0x50edf0: two seconds after a phase */
    unsigned pause_start_ms;     /* dword 0x50edf4 */
    bool count_done;             /* byte 0x50ede0 */
    bool finish_requested;       /* byte 0x50ede4: Escape or Tab finishes the count */
    bool table_built;            /* byte 0x50eddc */
    int our_score, their_score;
    int rank;
    HighScoreTable table;
    const UiImage *house_picture;
    const UiImage *our_bar[3], *their_bar[3];
} ScoreScreen;

/* Remember the statistics for the next SCORE page (CreateScore 0x425930 gathers them at open). */
void score_prepare(MenuSystem *menu, const ScoreStats *stats);
void score_open(MenuSystem *menu, MenuPage *page);
void score_close(MenuSystem *menu);
void score_update(MenuSystem *menu, MenuPage *page, const InputState *input);
/* Escape or Tab on the score page (0x424cb7, 0x424fca): the first one
   finishes the count and returns true; later ones return false. */
bool score_finish_count(MenuSystem *menu);
/* MENU_HOLD_SCORE_PAUSE at menu->now_ms: the finishing count of 0x427c70
   goes on where its phase pause stopped it. Returns true while the pause
   still holds the program; afterwards menu->hold is MENU_HOLD_NONE. */
bool score_continue_finish(MenuSystem *menu, MenuPage *page);
void score_draw(MenuSystem *menu, MenuPage *page, Framebuffer *buffer);

/* The row order of the practice / multiplayer score table (0x426061..0x4260df):
   the first `count` record indexes, sorted by elimination place, highest
   first (never eliminated, 0xff, at the top). Returns the count. */
int score_practice_order(const ScoreStats *stats, uint8_t order[8]);

/* The formulas of 11.6, exposed for the tests. */
void score_targets(const ScoreStats *stats, int our[3], int their[3]);
void score_totals(const ScoreStats *stats, const int our[3], const int their[3], int *our_score, int *their_score);
int score_rank(int score);

/* GameSave/hs.dat: 5 records of 220 bytes. */
bool high_scores_load(const char *path, HighScoreTable *table);
bool high_scores_save(const char *path, const HighScoreTable *table);
/* Insert before the first unused or lower-scored row of the six (0x427da0);
   returns the row or -1. */
int high_scores_insert(HighScoreTable *table, const char *name, int house, int mission, int score, int rank);

#endif
