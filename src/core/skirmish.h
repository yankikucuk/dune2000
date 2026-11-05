/* Skirmish (practice) set-up (spec 3.1 step 4 and 8, 0x452e40..0x4530b4):
   every skirmish uses the practice mission file, the game-setup options
   replace its tech levels and cash, the players take the map's start
   flags and receive an MCV plus the starting units of TECHPOS.BIN. */
#ifndef DUNE2000_CORE_SKIRMISH_H
#define DUNE2000_CORE_SKIRMISH_H

#include "core/world.h"

#include <stdbool.h>

typedef struct SkirmishOptions {
    int starting_units;      /* gNetUnitCount, 0x4ddcb8 (default 6, at most 10) */
    int tech_level;          /* gNetTechLevel, 0x4ddcbc (TECHPOS row, 1..7 shipped) */
    int credits;             /* gNetStartingCredits, 0x4ddcc0 */
    int opponents;           /* gNetAIPlayers, 0x4ddcc4 */
    int player_house;        /* gNetPlayerSide: 0 Atreides, 1 Harkonnen, 2 Ordos */
    int player_colour;       /* gNetPlayerColour 0..7; the computer sides draw the remaining ones */
    int difficulty;          /* 0x4e3084: computer sides get 7000 / 10500 / 14000 credits */
    bool crates;
    int worms;
} SkirmishOptions;

/* The defaults of dune2000.cfg (11.8). */
void skirmish_options_default(SkirmishOptions *options);

/* After world_start with the practice mission: houses and colours, the
   option overrides, start flags, MCVs, starting units, computer control. */
void skirmish_setup(World *world, const SkirmishOptions *options);

#endif
