/* Object records of the per-side pool (spec 6.4, 7.3.1, 8.3, 8.6). All four
   kinds share one 148-byte record in the original; here each kind has a
   typed struct inside a union, and list links are pool indexes instead of
   pointers so saved games and the network sync can copy records as is. */
#ifndef DUNE2000_CORE_OBJECTS_H
#define DUNE2000_CORE_OBJECTS_H

#include <stdbool.h>
#include <stdint.h>

#define NO_OBJECT 0xffff
#define NO_SIDE 0xff
#define WAYPOINT_COUNT 12

typedef enum ObjectKind {
    OBJECT_FREE = 0,
    OBJECT_UNIT = 1,
    OBJECT_BUILDING = 2,
    OBJECT_BULLET = 3,
    OBJECT_EXPLOSION = 4,
    OBJECT_KIND_COUNT = 5
} ObjectKind;

/* Unit flags (+0x08 of the unit record, spec 6.4). */
enum UnitFlag {
    UNIT_JUST_HIT = 1u << 0,
    UNIT_FIRED = 1u << 1,
    UNIT_HIDDEN = 1u << 2,                 /* cloaked or submerged */
    UNIT_PROTECTION_DONE = 1u << 3,
    UNIT_CAN_CLOAK = 1u << 4,
    UNIT_TURNING = 1u << 5,
    UNIT_AIR = 1u << 6,
    UNIT_RETURNED_FROM_DEVIATION = 1u << 7,
    UNIT_CARRIED = 1u << 8,
    UNIT_HEADING_TO_PICKUP = 1u << 9,
    UNIT_ON_COURSE = 1u << 10,
    UNIT_DELIVERY_FLIGHT = 1u << 11,
    UNIT_DEVIATED = 1u << 12,
    UNIT_LEAVING = 1u << 14,
    UNIT_TURRET_LOCKED = 1u << 15,
    UNIT_STRIKE = 1u << 16,
    UNIT_DEATH_HAND_FLIGHT = 1u << 17,
    UNIT_FRESH_DELIVERY = 1u << 18,
    UNIT_LAST_OF_DELIVERY = 1u << 19,
    UNIT_OPPONENT_ATTACK_ORDER = 1u << 20,
    UNIT_NOT_DRAWN = 1u << 21,
    UNIT_CONSUMED = 1u << 22,
    UNIT_REGENERATES = 1u << 23,
    UNIT_UNDER_VEHICLE = 1u << 24,
    UNIT_SUPPRESS_HARVATTACK = 1u << 25,
    UNIT_DELIVERY_CARRIER = 1u << 27,
    UNIT_BLOCK_TO_MARKED = 1u << 28,
    UNIT_SINGLE_DELIVERY = 1u << 29,
    UNIT_ROUTE_REVALIDATE = 1u << 30
};
#define UNIT_FRESH_STATE 0x80000000u   /* bit 31 does not fit an enumerator */

/* Unit record (spec 6.4). Positions are 16.16 fixed-point pixels. */
typedef struct Unit {
    int32_t step;                 /* +0x00 px per tick */
    int32_t hit_points;           /* +0x04 */
    uint32_t flags;               /* +0x08 */
    uint16_t target_index;        /* +0x0c */
    int32_t state;                /* +0x10 (spec 7.1) */
    int32_t previous_state;       /* +0x14 */
    uint8_t template_index;       /* +0x18 */
    uint8_t selected;             /* +0x19 local only */
    uint8_t body_turn_countdown;  /* +0x1a */
    uint8_t turret_turn_countdown;/* +0x1b */
    uint8_t reload_countdown;     /* +0x1c */
    uint8_t flash_countdown;      /* +0x1d */
    uint8_t animation_frame;      /* +0x1e */
    int32_t animation_id;         /* +0x20 */
    uint8_t prone;                /* +0x24 */
    uint8_t countdown;            /* +0x25 */
    uint8_t target_side;          /* +0x26 */
    uint8_t smoke_timer;          /* +0x27 */
    uint8_t group;                /* +0x28 opponent group, 0xff none */
    uint8_t cargo;                /* +0x29 harvester load, stealth meter, bombs ... */
    uint8_t ticks_since_hit;      /* +0x2a (ticks / 8) */
    uint8_t ticks_since_shot;     /* +0x2b */
    uint8_t ticks_stationary;     /* +0x2c */
    uint8_t original_side;        /* +0x2d */
    uint8_t deviation_timer;      /* +0x2e */
    uint8_t death_delay;          /* +0x2f */
    uint8_t attacker_side;        /* +0x30 */
    uint8_t cloak_timer;          /* +0x31 */
    uint16_t attacker_index;      /* +0x32 */
    int32_t x, y;                 /* +0x34, +0x38 */
    int32_t altitude;             /* +0x3c */
    int32_t step_x, step_y;       /* +0x40, +0x44 */
    uint8_t destination_x, destination_y;        /* +0x48 */
    uint8_t tile_x, tile_y;                      /* +0x4a */
    uint8_t next_tile_x, next_tile_y;            /* +0x4c */
    uint8_t half_step, steps_left;               /* +0x4e */
    uint8_t saved_destination_x, saved_destination_y; /* +0x50 */
    uint8_t slot_next, slot_current;             /* +0x52 */
    uint8_t facing, turret_facing, wanted_turret_facing; /* +0x54 .. +0x56 */
    uint16_t refinery_index, repair_pad_index;   /* +0x58, +0x5a */
    uint8_t waypoint_x[WAYPOINT_COUNT];          /* +0x5c */
    uint8_t waypoint_y[WAYPOINT_COUNT];          /* +0x68 */
    uint8_t waypoint_count, route_mode;          /* +0x74, +0x75 */
    uint16_t route_budget;                       /* +0x76 length budget of the stored route (spec 10.5) */
    uint16_t route_wait;                         /* +0x78 wait in ticks; GetNextSquare sets up to 0x35f */
    uint8_t route_blocked;                       /* +0x7a blocked on the last call */
} Unit;

/* Building flags (+0x28, spec 7.3.2). */
enum BuildingFlag {
    BUILDING_REPAIR_ON = 0x1,
    BUILDING_BUILD_UP_ANIMATION = 0x2,
    BUILDING_SELL_ANIMATION = 0x4,
    BUILDING_REMOVE_NOW = 0x8,
    BUILDING_FACTORY_BUSY = 0x10,
    BUILDING_ONE_SHOT_ACTIVITY = 0x20,
    BUILDING_HAS_ACTIVITY = 0x40,
    BUILDING_PRIMARY = 0x80,
    BUILDING_SPECIAL_KIND = 0x100,
    BUILDING_REAL = 0x200,
    BUILDING_CAPTURABLE = 0x400,
    BUILDING_AGE_RESET = 0x1000,
    BUILDING_NO_SURVIVORS = 0x2000,
    BUILDING_SCENERY = 0x4000,
    BUILDING_PARTIAL_CONCRETE = 0x8000,
    BUILDING_SILENT_REMOVAL = 0x10000,
    BUILDING_SOLD = 0x20000,
    BUILDING_SURVIVOR_TRIGGER = 0x40000,
    BUILDING_SURVIVORS_SPAWNED = 0x80000,
    BUILDING_CAPTURE_MARK = 0x100000,
    BUILDING_HAS_SKIRT = 0x200000,
    BUILDING_NO_CONCRETE = 0x400000,
    BUILDING_DRAW_MODE = 0x800000,
    BUILDING_BEING_ENTERED = 0x1000000,
    BUILDING_CAPTURED = 0x2000000,
    BUILDING_OPPONENT_SOLD = 0x4000000    /* sold by DoOverrides, never picked again (0x409923) */
};

/* Building record (spec 7.3.1). */
typedef struct Building {
    int32_t x;                    /* +0x00 16.16, tile x << 21 */
    int32_t y;                    /* +0x04 16.16 of the bottom edge */
    uint8_t target_tile_x, target_tile_y;   /* +0x14 */
    uint8_t origin_x, origin_y;             /* +0x16 */
    uint8_t far_x, far_y;                   /* +0x18 */
    uint8_t frame;                /* +0x20 wall / turret frame */
    uint8_t turret_facing;        /* +0x21 */
    int32_t hit_points;           /* +0x24 */
    uint32_t flags;               /* +0x28 */
    uint16_t target_index;        /* +0x2c */
    int32_t state;                /* +0x30 */
    uint8_t template_index;       /* +0x34 */
    uint8_t selected;             /* +0x35 */
    uint8_t turret_turn_countdown;/* +0x36 */
    uint8_t reload_countdown;     /* +0x37 */
    uint8_t flash_countdown;      /* +0x38: grey while & 2, set to 7 when targeted (0x487580) */
    uint8_t death_countdown;      /* +0x3b */
    uint8_t target_side;          /* +0x3c */
    uint8_t smoke_timer;          /* +0x3d */
    uint8_t build_up_counter;     /* +0x3e */
    uint8_t activity_counter;     /* +0x3f */
    uint8_t owner_side;           /* +0x40 */
    uint8_t age;                  /* +0x41 */
    uint16_t own_index;           /* +0x42 */
    int32_t animation_start_tick; /* +0x44 */
    int32_t creation_tick;        /* +0x48 */
    uint32_t smoke_emitters;      /* +0x4c */
    uint8_t attacker_side;        /* +0x50 */
    uint16_t attacker_index;      /* +0x52 */
} Building;

/* Bullet template flags (+0x08 of the bullet template, spec 8.3 / 8.5). */
enum BulletFlag {
    BULLET_BALLISTIC = 1u << 0,
    BULLET_ARC = 1u << 1,
    BULLET_TRAIL = 1u << 4,
    BULLET_HOMING = 1u << 5,
    BULLET_DEVIATES = 1u << 6,     /* the Deviator's gas: hit vehicles change side (0x485e14) */
    BULLET_SPINS = 1u << 7,
    BULLET_DROPPED = 1u << 8,
    BULLET_BOUNCES = 1u << 10,
    BULLET_SOUND = 1u << 11,      /* damages along the second half of its range */
    BULLET_DETONATES_ON_WALL = 1u << 12
};

/* Bullet record (spec 8.3). */
typedef struct Bullet {
    int32_t steps;                /* +0x00 ticks to the target */
    uint32_t flags;               /* +0x04 */
    int32_t velocity_x, velocity_y; /* +0x08, +0x0c 16.16 per tick */
    int32_t speed;                /* +0x10 */
    uint16_t firer_index;         /* +0x14 */
    uint16_t target_index;        /* +0x16 */
    uint8_t type;                 /* +0x18 */
    uint8_t target_side;          /* +0x19 */
    uint8_t owner_side;           /* +0x1a */
    uint8_t class_byte;           /* +0x1b */
    uint16_t target_x, target_y;  /* +0x1c, +0x1e pixels */
    int32_t start_delay;          /* +0x20 */
    int32_t x, y;                 /* +0x24, +0x28 16.16 */
    int32_t height;               /* +0x2c 16.16 */
    int32_t vertical_velocity;    /* +0x34 positive = falling */
    uint8_t frame, facing, previous_facing; /* +0x44 .. +0x46 */
} Bullet;

/* Explosion flags (+0x04, spec 8.6). */
enum ExplosionFlag {
    EXPLOSION_RISES = 0x1,
    EXPLOSION_FRAME_HOLD = 0x20,
    EXPLOSION_MUZZLE_PATTERN = 0x400,
    EXPLOSION_MUZZLE_HIDDEN = 0x800,        /* the flash is off this tick; drawing skips 0x820 (0x40fc74) */
    EXPLOSION_MOVES = 0x1000
};

/* Explosion record (spec 8.6). */
typedef struct Explosion {
    uint8_t type;                 /* +0x00 */
    uint8_t frame;                /* +0x01 */
    uint8_t delay;                /* +0x02 */
    uint32_t flags;               /* +0x04 */
    uint16_t attached_unit;       /* +0x08 */
    int32_t x, y;                 /* +0x0c, +0x10 16.16 */
    int32_t height;               /* +0x14 16.16 */
    int32_t velocity_x, velocity_y; /* +0x30, +0x34 */
} Explosion;

/* One pool record: the kind, the list links and the typed body. */
typedef struct GameObject {
    ObjectKind kind;              /* +0x90 */
    uint16_t index;               /* +0x8c */
    uint16_t next;                /* +0x7c, NO_OBJECT at the tail */
    uint16_t previous;            /* +0x80, NO_OBJECT at the head */
    union {
        Unit unit;
        Building building;
        Bullet bullet;
        Explosion explosion;
    } as;
} GameObject;

#endif
