/* Mission events, conditions and the outcome (spec 3.4, 3.7, 6.11). */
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

enum TimerOperator { TIMER_DIVISIBLE = 0, TIMER_LESS = 1, TIMER_EQUAL = 2, TIMER_GREATER = 3 };

typedef struct Campaign {
    MissionEvent events[MAX_EVENTS];
    MissionCondition conditions[MAX_CONDITIONS];
    int event_count, condition_count;
    bool has_units[8];          /* 0x6b0dc8 */
    bool has_base[8];           /* 0x6b1320 */
    bool result_announced;      /* 0x6aef28 */
    bool hostile_seen;          /* a hostile side has held units or a base; the outcome waits for it */
    int32_t end_countdown;      /* 0x50f0b0, -1 none */
    uint8_t elimination_order[8];
    uint8_t eliminated_count;
} Campaign;

/* Copy the mission's events and conditions. */
void campaign_load_mission(Campaign *campaign, const MissionFile *mission);

/* 0x43cd00: refresh the "has units" / "has a base" flags of one side. */
void campaign_refresh_side_status(struct World *world, int side);

/* CheckEvents (0x43b5f0): evaluate the conditions, run the matching events,
   then the automatic outcome (campaign); skirmish games only run the outcome. */
void campaign_check_events(struct World *world);

/* 0x43bb80: run one event's action now. */
void campaign_execute_event(struct World *world, const MissionEvent *event);

/* Evaluate one condition (spec 3.7). */
bool campaign_condition(struct World *world, MissionCondition *condition);

#endif
