/* .MIS mission files (spec 3.3 .. 3.5) and campaign.uib (spec 3.8). */
#ifndef DUNE2000_DATA_MISSION_FILE_H
#define DUNE2000_DATA_MISSION_FILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MISSION_FILE_SIZE 68066
#define OPPONENT_RECORD_SIZE 7608
#define MAX_EVENTS 64
#define MAX_CONDITIONS 48
#define SIDE_COUNT 8

/* Condition record (28 bytes, engine-spec-v2 06 mission-file.md). */
typedef struct MissionCondition {
    int32_t timer;
    int32_t timer_copy;
    int32_t value;
    int32_t x;
    int32_t y;
    float percentage;
    uint8_t side;
    uint8_t type;      /* 0 BUILDINGEXISTS .. 9 FLAG */
    uint8_t building;
    uint8_t unit_or_operator;
} MissionCondition;

/* Event record (72 bytes, engine-spec-v2 06 mission-file.md). */
#define EVENT_CONDITION_SLOTS 14
#define EVENT_UNIT_SLOTS 21

typedef struct MissionEvent {
    int32_t x, y, value;
    uint8_t condition_count;
    uint8_t action;        /* 0 DEPLOY .. 20 none */
    uint8_t unit_count;    /* or REVEAL radius */
    uint8_t side;
    uint8_t second_side;
    uint8_t allegiance;    /* +0x11: ALLEGIANCE value, 0 friendly 1 hostile 2 neutral */
    uint8_t deploy_action;
    int8_t condition[EVENT_CONDITION_SLOTS];   /* +0x13: signed bytes, CheckEvents reads them with movsx (0x43b97f) */
    uint8_t negate[EVENT_CONDITION_SLOTS];     /* +0x21: compared as raw bytes with the condition result */
    uint8_t unit[EVENT_UNIT_SLOTS];            /* +0x2f: unit templates of DEPLOY / REINFORCE / ADDUNITS */
    int32_t message_id;    /* +0x44: SHOWMESSAGE text.uib id (0x43be88) */
} MissionEvent;

typedef struct MissionFile {
    uint8_t tech_level[SIDE_COUNT];
    int32_t starting_cash[SIDE_COUNT];
    uint8_t house[SIDE_COUNT];
    uint8_t opponent[SIDE_COUNT][OPPONENT_RECORD_SIZE];   /* raw records; named fields in spec 3.5 / 9.5 */
    uint8_t diplomacy[SIDE_COUNT][SIDE_COUNT];           /* 0 friendly, 1 hostile, 2 neutral */
    MissionEvent events[MAX_EVENTS];
    MissionCondition conditions[MAX_CONDITIONS];
    char tileset[200];
    char attributes[200];
    int event_count;
    int condition_count;
    int32_t timer;      /* -1 hidden */
} MissionFile;

/* LoadObjectives 0x437500 reads the first MISSION_FILE_SIZE bytes of the
   compiled file as twelve memory blocks; a longer file (_TESTH.MIS and
   _TESTO.MIS are 74 210 bytes) is read the same way, a shorter one is
   refused (the original's unchecked reads would leave old memory). */
bool mission_parse(const uint8_t *bytes, size_t size, MissionFile *out);
bool mission_load(const char *path, MissionFile *out);

/* Named opponent parameters (spec 3.5): byte / dword access by record offset. */
static inline uint8_t opponent_u8(const MissionFile *m, int side, int offset) { return m->opponent[side][offset]; }
int32_t opponent_i32(const MissionFile *m, int side, int offset);
float opponent_f32(const MissionFile *m, int side, int offset);

/* campaign.uib: 30 records of 260 bytes (house * 10 + mission). */
typedef struct CampaignRecord {
    uint8_t region1, region2;      /* map regions offered (1..27, 0 none) */
    char stem1[6], stem2[6];       /* mission file stems, e.g. "a1v1" */
    int32_t direction1, direction2;
    int32_t marker1_x, marker1_y, marker2_x, marker2_y;
    uint8_t regions_atreides[3], regions_harkonnen[3], regions_ordos[3];
    float score_multiplier;
    int32_t voice_house[3];
    char voice_sample[3][60];
    char music[12];
    int32_t enemy_house;
} CampaignRecord;

bool campaign_parse(const uint8_t *bytes, size_t size, CampaignRecord out[30]);
bool campaign_load(const char *path, CampaignRecord out[30]);

#endif
