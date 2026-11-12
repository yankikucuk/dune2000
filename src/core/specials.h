/* Map specials (spec 6.8): the 30-entry table of crates and spice blooms
   at 0x510700, marked on the cell with CELL_SPECIAL. */
#ifndef DUNE2000_CORE_SPECIALS_H
#define DUNE2000_CORE_SPECIALS_H

#include <stdbool.h>
#include <stdint.h>

#define SPECIAL_COUNT 30
#define BLOOM_FIRST_STAGE 7
#define BLOOM_LAST_STAGE 10
#define CRATE_LIFETIME 5000
#define NO_SPECIAL 0xff

/* Crate types (stage < 7). */
enum CrateType {
    CRATE_CASH = 0, CRATE_EXPLODE = 1, CRATE_REVEAL = 2, CRATE_HIDE = 3,
    CRATE_UNIT = 4, CRATE_STEALTH = 5, CRATE_UNSUPPORTED = 6
};

typedef struct SpecialEntry {
    uint8_t x, y;
    uint8_t stage;          /* crate type 0..6 or bloom stage 7..10 */
    uint8_t active;
    uint8_t puff_count;
    uint8_t bursts_left;
    int32_t timer;
} SpecialEntry;

typedef struct SpecialTable {
    SpecialEntry entries[SPECIAL_COUNT];
} SpecialTable;

struct World;

/* 0x436420: index of a free entry or NO_SPECIAL. */
int specials_find_free(const SpecialTable *table);

/* 0x436570: add an entry and mark the cell. Returns the index or NO_SPECIAL. */
int specials_add(struct World *world, int x, int y, int32_t timer, int stage, int puff_count, int bursts);

/* 0x436450: create a crate on a random free sand cell with the type
   thresholds [50, 65, 70, 75, 95, 100] (spec 6.8). */
int specials_add_random_crate(struct World *world);

/* 0x436700: the per-tick update of every active entry. */
void specials_tick(struct World *world);

/* 0x436ba0: burst spice around (x, y): 2 r^2 SpiceExpl bullets to random
   sand or spice tiles within r tiles. */
void specials_spread_spice(struct World *world, int x, int y, int radius);

/* DamageTiles' bloom test (0x485550..0x4855e3): a ground burst on a
   mature bloom (stage 8..10) spreads spice 4 / 5 / 6 and starts the
   bloom over. True when it did, and then the burst hurts nothing. */
bool specials_hit_bloom(struct World *world, int x, int y);

/* 0x486e70: a unit chose (x, y) as its next tile; takes a crate or bursts
   a mature bloom there. Returns true only for the unit crate, the one
   case after which MoveUnit plans its route again. */
bool specials_enter_cell(struct World *world, int side, uint16_t unit_index, int x, int y);

/* What 0x436660 returns for a cell without an active entry. */
#define SPECIAL_NONE_AT_CELL 11

/* 0x436660, the opponent's probe of a special cell (DoStopStartStuff,
   0x406645): the active entry at (x, y) is "taken" without its effect - a
   crate simply disappears, a bloom of stage 8 to 10 starts over or ends
   (0x436da0), a bloom of stage 7 stays. Returns the entry's stage, or
   SPECIAL_NONE_AT_CELL when there is none. */
int specials_take_at(struct World *world, int x, int y);

#endif
