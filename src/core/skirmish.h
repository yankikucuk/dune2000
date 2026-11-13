/* Skirmish start (engine-spec-v2 01-foundations/game-loop.md 0x432328 and
   06-mission-script-campaign setup.md / load-mission.md): the slot
   colours GameLoop draws, the option overrides LoadObjectives applies to
   _PRAC.MIS, and SetupMission's start positions (computer houses, flags,
   MCVs, TECHPOS starting units and the map's sandworms). */
#ifndef DUNE2000_CORE_SKIRMISH_H
#define DUNE2000_CORE_SKIRMISH_H

#include "core/world.h"

#include <stdbool.h>

/* The six player slot records of 0x6b1dbd (stride 0x3c) whose colour byte
   GameLoop draws. */
#define SKIRMISH_COLOUR_SLOTS 6

typedef struct SkirmishOptions {
    int starting_units;      /* gStartUnitCount_4ddcb8 (default 6) */
    int tech_level;          /* gStartTechLevel_4ddcbc: TECHPOS level */
    int credits;             /* gStartCredits_4ddcc0 */
    int opponents;           /* gOpponentCount_4ddcc4 */
    int player_house;        /* g_6b2380: 0 Atreides, 1 Harkonnen, 2 Ordos */
    int player_colour;       /* g_6b2384: the player's slot colour */
    int difficulty;          /* word 0x4e3084: computer sides get 7000 / 10500 / 14000 credits */
    bool crates;
    int worms;               /* gWormLimit_6b2378 */
} SkirmishOptions;

/* The defaults of dune2000.cfg (11.8). */
void skirmish_options_default(SkirmishOptions *options);

/* GameLoop 0x432328..0x43246f, after LoadGraphics' draws and before the
   mission and map are read: slot 0 keeps the player's colour, slots 1..5
   draw `rand & 7` until the value is not 4 or 7 and not used by an
   earlier slot. The colours go to sides 0..5. */
void skirmish_choose_colours(World *world, const SkirmishOptions *options);

/* After world_start with the practice mission: the houses and option
   overrides of LoadObjectives, then SetupMission 0x452c7e..0x4531ae:
   opponent records, computer houses (rand % 3), start flags (rand % flag
   count for the player, the farthest free flag for the others), MCVs,
   starting units and sandworms. ActivateAI runs later, in
   world_begin_mission. */
void skirmish_setup(World *world, const SkirmishOptions *options);

#endif
