/* Mission events, conditions and the outcome (engine-spec-v2 06-mission-script-campaign:
   check-events.md, side-status.md). */
#ifndef DUNE2000_CORE_CAMPAIGN_H
#define DUNE2000_CORE_CAMPAIGN_H

#include "data/mission_file.h"

#include <stdbool.h>
#include <stdint.h>

struct World;

enum ConditionType {
    CONDITION_BUILDING_EXISTS = 0, CONDITION_UNIT_EXISTS = 1, CONDITION_INTERVAL = 2, CONDITION_TIMER = 3,
    CONDITION_CASUALTIES = 4, CONDITION_BASE_DESTROYED = 5, CONDITION_UNITS_DESTROYED = 6, CONDITION_REVEALED = 7,
    CONDITION_HARVESTED = 8, CONDITION_FLAG = 9
};

enum EventAction {
    ACTION_DEPLOY = 0, ACTION_REINFORCE = 1, ACTION_ALLEGIANCE = 2, ACTION_LEAVE = 3, ACTION_BESERK = 4,
    ACTION_PLAY_SOUND = 5, ACTION_SET_BUILD_RATE = 6, ACTION_SET_ATTACK_BUILDING_RATE = 7, ACTION_SET_CASH = 8,
    ACTION_SET_TECH = 9, ACTION_WIN = 10, ACTION_LOSE = 11, ACTION_BLOX_FILE = 12, ACTION_ATTRIB_FILE = 13,
    ACTION_REVEAL = 14, ACTION_SHOW_TIMER = 15, ACTION_HIDE_TIMER = 16, ACTION_SHOW_MESSAGE = 17,
    ACTION_ADD_UNITS = 18, ACTION_SET_FLAG = 19, ACTION_NONE = 20
};

/* TIMER operator byte (+0x1b). The text parser 0x43a3f9 codes the
   characters through the tables 0x43ab48 / 0x43ab5c and CheckEvents
   evaluates them through the jump table 0x43bb64 in this order. */
enum TimerOperator { TIMER_GREATER = 0, TIMER_LESS = 1, TIMER_EQUAL = 2, TIMER_DIVISIBLE = 3 };

/* Side category bits of 0x43cd00 (byte 0x6b0db8[side]) as left after the
   unit pass of a side without a base. The skirmish outcome ends a game in
   which the surviving sides cannot hurt each other any more. */
enum SideCategory {
    CATEGORY_NO_FIGHTING_VEHICLE = 1,   /* no armed vehicle or MCV and no infantry */
    CATEGORY_NO_FIGHTING_INFANTRY = 2   /* no vehicle and no armed infantry */
};

typedef struct Campaign {
    MissionEvent events[MAX_EVENTS];
    MissionCondition conditions[MAX_CONDITIONS];
    int event_count, condition_count;
    bool has_units[8];          /* 0x6b0dc8 */
    bool has_base[8];           /* 0x6b1320 */
    uint8_t category[8];        /* 0x6b0db8, enum SideCategory bits */
    bool decided;               /* 0x6aef28: no two sides that are not friends are left (skirmish) */
    bool human_alive;           /* 0x6afbb0: a side without computer control is still alive (skirmish) */
    bool outcome_announced;     /* 0x50ff70: MISSIONWON / MISSIONFAILED has been played */
    bool ended;                 /* the countdown was 0 in the outcome pass: the mission leaves the game screen */
    int32_t end_countdown;      /* 0x50f0b0: SinglePlayerDelay x MTPS while undecided, counted down afterwards */
    uint8_t elimination_order[8];   /* 0x790640, 0xff while the side is alive */
    uint8_t eliminated_count;       /* 0x790908 */
} Campaign;

/* Copy the mission's events and conditions. */
void campaign_load_mission(Campaign *campaign, const MissionFile *mission);

/* 0x43cd00: refresh the "has units" flag and the category bits of one side
   (units true) or its "has a base" flag (units false). Dying objects count. */
void campaign_refresh_side_status(struct World *world, int side, bool units);

/* 0x437390: both refreshes for every side, at mission start and after a load. */
void campaign_refresh_all(struct World *world);

/* CheckEvents (0x43b5f0): refresh side (tick & 15) >> 1 for units on odd
   and buildings on even ticks, then evaluate the conditions and run the
   matching events in a campaign, or decide the automatic outcome in a
   skirmish. A campaign only ends through WIN and LOSE events. */
void campaign_check_events(struct World *world);

/* 0x43bb80: run one event's action now. */
void campaign_execute_event(struct World *world, const MissionEvent *event);

/* Evaluate one condition (CheckEvents 0x43b658..0x43b918). */
bool campaign_condition(struct World *world, MissionCondition *condition);

/* 0x43cef0: side tick & 7 without a base whose ground units are all
   cloaked has the first of them decloaked, so it can still be found. */
void campaign_expose_cloaked_remnant(struct World *world);

/* 0x43191d: while the mission is undecided the end countdown is re-armed
   every tick with SinglePlayerDelay x the measured ticks per second. */
void campaign_arm_end_countdown(struct World *world);

/* 0x4342e0: every side without units and base gets its elimination index
   (0x4342b0) the first time it is seen so. */
void campaign_record_eliminations(struct World *world);

/* The single-player part of the win and loss handling of GameLoop
   (0x431990..0x431d67): announce once, count the end countdown down and
   set `ended` when it is 0. What follows the end (movies, score, replay)
   belongs to the front end. */
void campaign_handle_outcome(struct World *world);

#endif
