/* The computer opponent (spec 9): one record per side with the mission
   parameters (3.5), 32 unit groups and the per-tick decisions of DoAI. */
#ifndef DUNE2000_CORE_OPPONENT_H
#define DUNE2000_CORE_OPPONENT_H

#include "core/objects.h"
#include "data/mission_file.h"

#include <stdbool.h>
#include <stdint.h>

#define OPPONENT_GROUPS 32
#define OPPONENT_INITIAL_BUILDINGS 150    /* +0x5ac, 16-byte records up to the count byte +0xf0c (0x405555) */
#define OPPONENT_PURPOSES 19

/* Group purposes (names at 0x4dbcc0). */
enum GroupPurpose {
    PURPOSE_NONE = 0, PURPOSE_BASE = 1, PURPOSE_GUARDING = 2, PURPOSE_PROTECT = 3, PURPOSE_DEFEND = 4,
    PURPOSE_ATTACK_BUILDING = 5, PURPOSE_ATTACK_UNIT = 6, PURPOSE_GUARD_BUILDING = 7, PURPOSE_HARVESTERS = 8,
    PURPOSE_CARRYALLS = 9, PURPOSE_RETURNING = 10, PURPOSE_REPAIR = 11, PURPOSE_TEMP_GUARD = 12,
    PURPOSE_DEPLOYING = 13, PURPOSE_RAMPAGING = 14, PURPOSE_DEFEND_AREA = 15, PURPOSE_STRIKE = 16,
    PURPOSE_SABOTEUR = 18
};

enum GroupStage {
    STAGE_FORMING = 0, STAGE_AT_BASE = 1, STAGE_MOVING = 2, STAGE_ENGAGED = 3, STAGE_IDLE = 4, STAGE_HOLD = 5,
    STAGE_ADVANCING = 7, STAGE_WAYPOINT_REACHED = 8
};

/* Cash stash jobs (names at 0x4dbf20). */
enum CashJob {
    JOB_NONE = 0, JOB_REPAIR_BUILDINGS = 1, JOB_REPAIR_UNITS = 2, JOB_BUILD_HARVESTERS = 3, JOB_BUILD_CARRYALLS = 4,
    JOB_BUILD_BUILDINGS = 5, JOB_BUILD_UNITS = 6, JOB_STARPORT = 8
};

/* Group flags (+0x20). */
enum GroupFlag {
    GROUP_DELIVERY_LANDED = 0x1,    /* the carrier has unloaded; GroupNewUnits starts the action (0x480951) */
    GROUP_DELIVERY = 0x4,           /* a Deploying group of a reinforcement (0x403100) */
    GROUP_LEFT_DEFEND_AREA = 0x8    /* detached from a defend area */
};

typedef struct OpponentGroup {
    uint8_t target_side;
    uint16_t target_index;
    int32_t budget;             /* +0x08 rampage budget */
    int32_t strength;           /* +0x0c */
    int32_t initial_strength;   /* +0x10 */
    int32_t idle_passes;        /* +0x14 */
    int32_t passes;             /* +0x18 */
    uint8_t purpose;            /* +0x1c */
    uint8_t stage;              /* +0x1d */
    uint32_t flags;             /* +0x20, GROUP_* below */
    uint8_t point_x, point_y;   /* +0x24 rally / target tile */
    bool active;                /* +0x26 */
    uint8_t delivery_action;    /* +0x27: what the delivered units do once landed (0 guard, 1 rampage, 2 return) */
    uint8_t defend_area;        /* +0x28 */
} OpponentGroup;

/* A building of the starting base (GetInitialBuildingPositions 0x405400,
   16-byte records at +0x5ac). Once dead a record stays dead: rebuilding
   never revives it (spec 9.6). */
typedef struct InitialBuilding {
    uint8_t x, y;               /* +0, +1 top-left tile */
    uint16_t index;             /* +2 pool index */
    int32_t rebuild_delay;      /* +8 TimeBeforeRebuilding, written at death (0x405672) and never read */
    uint8_t template_index;     /* +0xc */
    uint8_t alive;              /* +0xd, a byte tested for not zero (0x40564b); FreePercentage's
                                   overflowing write can store any value here (0x403629) */
} InitialBuilding;

#define NO_GROUP 0xff

/* One computer side. The original keeps everything in one 7608-byte
   record (0x4ec3e0 + side * 0x1db8) that the mission file overwrites as a
   whole, working fields included (spec 3.5 / 9.5). The port keeps that
   record in `params` and mirrors the working fields it uses as named
   members; opponent_load_parameters copies them out of the record, so they
   start with the mission's values as in the original. The defend areas
   (+0x1d51 count, +0x1d52 base area, +0x1d54 records) stay in the record,
   because MonitorGroups rewrites them there. */
typedef struct Opponent {
    bool active;                        /* record byte +1 */
    uint8_t side;
    uint8_t params[OPPONENT_RECORD_SIZE];   /* the mission record (3.5), or the defaults of Init 0x401a30 */
    OpponentGroup groups[OPPONENT_GROUPS];
    uint8_t base_group, guard_group;    /* +0x1d3c, +0x1d3d */
    uint8_t defend_group;               /* +0x1d07: the base defend area's group, NO_GROUP none */
    int32_t attack_timer;               /* +0xf18 */
    int32_t unit_build_counter;         /* +0x1d28 */
    int32_t empty_slot_passes;          /* +0x0c */
    int32_t repair_pass_counter;        /* +0x10: DoRepairUnits runs when it reaches UnitRepairTicks */
    uint8_t cached_target_side;         /* +0x02 */
    int32_t cached_target_age;          /* +0x18: calls of GetBestSideToAttack left before a new choice */
    bool broke;                         /* +0x06 */
    bool ignore_stash;                  /* +0x08: storage full, or a building hit recently (DoDefence) */
    bool pressure;                      /* +0x09 */
    bool emergency;                     /* +0x1d1d: hostiles inside the base defend area */
    bool has_sidebar;                   /* +0x19ec: set by DoMCVs while the side has building icons */
    bool need_harvesters;               /* +0xf54: fewer harvesters than refineries x HarvestersPerRefinery */
    uint16_t saved_selection;           /* +0x1d40: the human's selected unit of this side, kept across DoAI */
    int base_x, base_y;                 /* +0xf57 / +0xf58 */
    int remembered_x, remembered_y;     /* +0x24 / +0x28, -1 until GetBestBasePosition first finds a spot */
    int pending_x, pending_y;           /* +0x1d47 / +0x1d48 */
    bool placement_pending;             /* +0x1d49 */
    bool pick_next;                     /* +0x1f: a slab or the building was placed, pick the next item */
    int pending_template;               /* +0x1d4a */
    int failed_attempts;                /* +0x1d4c */
    uint8_t concrete_mask;              /* +0x1d50 */
    InitialBuilding initial[OPPONENT_INITIAL_BUILDINGS];
    int initial_count;                  /* +0xf0c */
    float starport_factor;              /* +0xf68 */
    uint8_t repair_pad_group;           /* +0x1d46: building type (group) of the side's repair pad, NO_GROUP none */
    int box_x1, box_y1, box_x2, box_y2; /* +0xf2c.. the pending building's box, kept free of own units */
} Opponent;

struct World;

/* Init (0x401a30): the record defaults. */
void opponent_init(Opponent *opponent, uint8_t side);

/* Copy the mission's parameter record. */
void opponent_load_parameters(Opponent *opponent, const MissionFile *mission);

/* The skirmish set-up (0x452cb5): the whole record of `from` - working
   fields included - becomes the record of `to`, whose side byte (+0)
   stays its own. */
void opponent_copy_record(Opponent *to, const Opponent *from);

/* ActivateAI (0x401d30). */
void opponent_activate(struct World *world, Opponent *opponent);

/* DoAI (0x4020f0): one tick of decisions for an active opponent. */
void opponent_tick(struct World *world, Opponent *opponent);

/* Parameter readers (offsets of spec 3.5 / 9.5). */
int32_t opponent_param_i32(const Opponent *opponent, int offset);
uint8_t opponent_param_u8(const Opponent *opponent, int offset);
float opponent_param_f32(const Opponent *opponent, int offset);

/* A delivery carrier of `side` has unloaded delivery `slot` (0x480920):
   the computer's Deploying group of that delivery is flagged so that
   GroupNewUnits sends it off with the delivery's action. */
void opponent_delivery_landed(struct World *world, int side, int slot);

#endif
