/* Side (player) structure (spec 6.3): the 1000-record object pool, the four
   object lists, credits, counters and production records. */
#ifndef DUNE2000_CORE_SIDE_H
#define DUNE2000_CORE_SIDE_H

#include "core/objects.h"
#include "data/templates.h"

#include <stdbool.h>
#include <stdint.h>

#define SIDE_COUNT 8
#define SIDE_POOL_SIZE 1000
#define UNIT_QUEUE_SLOTS 10
#define DELIVERY_SLOTS 10
#define DELIVERY_UNITS 40
#define STARPORT_OFFERS 8
#define PRIMARY_KIND_COUNT 20
#define CARRYALL_REQUEST_SLOTS 32
#define TYPE_COUNT 100
#define ICON_LIST_SIZE 60    /* building and unit icon lists, 'Too many ... icons' above (0x4555a0) */

typedef struct ObjectList {
    uint16_t head;
    uint16_t tail;
    int count;
} ObjectList;

/* A production record (spec 6.3, +0x2651c / +0x26530 / +0x265f8). */
typedef struct ProductionRecord {
    int16_t type;             /* a template index, -1 none: a unit template in the unit queue, a
                                 building template in the building and upgrade records
                                 (0x43da53, 0x43edc4), never a type id */
    int16_t progress;         /* 0 .. 0x5a00 */
    int16_t previous_progress;/* +0x26520 / entry +0x4: progress before the last paid step */
    float paid_running_total; /* +0x26524: float32 sum of the exact slices paid */
    int32_t paid;             /* credits paid so far */
    uint8_t on_hold;
    uint8_t placement_pending;/* order 38 queued but not executed */
    uint8_t launched;         /* +0x11: a special weapon's order 48 has been sent (DoSpecialWeapons) */
} ProductionRecord;

/* A delivery queue record (spec 6.7, +0x262ec). */
typedef struct Delivery {
    uint8_t x, y;
    uint8_t launched;
    uint8_t active;
    int32_t due_tick;
    uint8_t units[DELIVERY_UNITS];   /* unit templates, 0xff terminated, 0xfe delivered */
    uint8_t kind;                    /* 1 carryall drop, 2 frigate */
    uint8_t action;
} Delivery;

/* A carryall request (spec 7.1.1, 20-byte records at +0x2660c). */
typedef struct CarryallRequest {
    uint8_t pickup_x, pickup_y;
    uint8_t drop_x, drop_y;
    uint8_t kind;
    uint8_t status;              /* 0 free, 1 pending, 2 assigned, 3 cancelled */
    uint16_t unit;               /* the waiting unit */
    uint16_t carrier;
    int32_t age;
    int32_t saved_state;         /* the waiting unit's state to restore */
} CarryallRequest;

/* shown_power_ratio after loading a mission (0x429ee8): no power sound yet. */
#define POWER_RATIO_UNSHOWN 0xffff

typedef struct Side {
    GameObject pool[SIDE_POOL_SIZE];
    uint16_t free_stack[SIDE_POOL_SIZE];  /* free records; the original pops the tail of a list, so a stack */
    int free_count;
    ObjectList lists[OBJECT_KIND_COUNT];  /* indexed by ObjectKind, OBJECT_FREE unused */

    bool active;                  /* +0x24250 */
    uint8_t index;                /* +0x24252 */
    uint8_t house;                /* +0x24253 */
    uint8_t colour;               /* radar / sidebar remap colour (0x510140) */
    uint8_t tech_level;           /* 0x6b1328[side] */

    int32_t spice;                /* +0x24254 */
    int32_t spice_capacity;       /* +0x24258 */
    int32_t cash;                 /* +0x2425c */
    int32_t cash_drip;            /* +0x24260 */
    int32_t spice_drip;           /* +0x24264 */
    int32_t starting_cash;        /* 0x6b1330[side] */

    int32_t power_supply;         /* +0x245a8 */
    int32_t power_demand;         /* +0x245ac */
    int32_t power_ratio;          /* +0x245b0 percent */
    int32_t shown_power_ratio;    /* +0x245b4, POWER_RATIO_UNSHOWN until the bar is drawn */
    int32_t live_harvesters;      /* +0x245b8 */
    int32_t live_carryalls;       /* +0x245c0 */
    uint8_t carryalls_in_requests;/* +0x2688d */
    uint8_t upgrade_level[TYPE_COUNT];      /* +0x24544 */
    uint8_t buildings_of_type[TYPE_COUNT];  /* +0x245c1 */
    int32_t live_units_per_template[MAX_UNIT_TEMPLATES];    /* +0x24628 */
    int32_t units_created;                                  /* +0x24780 */
    int32_t units_created_per_template[MAX_UNIT_TEMPLATES]; /* +0x24788 */
    int32_t buildings_created_per_template[MAX_BUILDING_TEMPLATES]; /* +0x24878 */
    int32_t spice_harvested;      /* +0x2477c */
    int32_t buildings_created;    /* +0x24784: buildings ever created, counted again by a capture (0x482509); read only by the debug overlay */
    int32_t units_lost;           /* +0x24a08 */
    int32_t buildings_lost;       /* +0x24a0c */
    int32_t units_lost_per_template[MAX_UNIT_TEMPLATES];    /* +0x24a10 */
    int32_t enemy_units_destroyed;     /* +0x24c90 */
    int32_t enemy_buildings_destroyed; /* +0x24c94 */
    /* Kills by victim side and template, index victim + template * 8,
       counted by DamageTiles (0x485bd8, 0x4858eb); no reader is known. */
    int32_t units_killed_per_victim[MAX_UNIT_TEMPLATES * SIDE_COUNT];         /* +0x24c98 */
    int32_t buildings_killed_per_victim[MAX_BUILDING_TEMPLATES * SIDE_COUNT]; /* +0x25418 */

    uint16_t last_unit_added;     /* +0x260b0 */
    uint16_t primary[PRIMARY_KIND_COUNT]; /* +0x26098.. primary building per kind, NO_OBJECT */
    Delivery deliveries[DELIVERY_SLOTS];  /* +0x262ec */
    CarryallRequest requests[CARRYALL_REQUEST_SLOTS];   /* +0x2660c */
    uint8_t request_count;                /* +0x2688c: grows with the carryalls, at most 32 */
    uint8_t starport_offers[STARPORT_OFFERS];   /* +0x262a8 unit templates */
    uint8_t starport_upgrades[STARPORT_OFFERS]; /* +0x262c8: the upgrade page's eight slots, the side's building
                                                   template of each upgradable group (0x45786d), 0xff empty */
    int32_t starport_stock[MAX_UNIT_TEMPLATES]; /* +0x24358 */
    int32_t starport_order_total; /* +0x24540 */
    ProductionRecord building_build;               /* +0x2651c */
    ProductionRecord unit_queue[UNIT_QUEUE_SLOTS]; /* +0x26530 */
    ProductionRecord upgrade_build;                /* +0x265f8; its on_hold is the byte +0x26608 */
    int8_t buildable_building[TYPE_COUNT];        /* template index per building type id, -1 none (0x454d70);
                                                     follows building_icons */
    int8_t buildable_unit[TYPE_COUNT];            /* template index per unit type id, -1 none; follows unit_icons */
    uint8_t building_icons[ICON_LIST_SIZE];       /* +0x260bc: the building icon list, templates in BuildableSet's order */
    uint8_t unit_icons[ICON_LIST_SIZE];           /* +0x261b4: the unit icon list */
    uint8_t building_available[MAX_BUILDING_TEMPLATES];  /* +0x24718: set while a yard stands, cleared only without one */
    int32_t building_icon_count;                  /* +0x260b4 */
    int32_t unit_icon_count;                      /* +0x261ac */
    int32_t announced_building_icons;             /* +0x260b8: icon counts NEWOPTIONS compared with last tick */
    int32_t announced_unit_icons;                 /* +0x261b0 */
    uint8_t base_top, base_bottom, base_left, base_right;  /* +0x262e8..+0x262eb: the base box of BuildableSet */
    int32_t starport_price[MAX_UNIT_TEMPLATES];   /* +0x24448 */
    int32_t starport_ordered[MAX_UNIT_TEMPLATES]; /* +0x24268 */
    int32_t starport_timer;                       /* price update countdown */
    int32_t stock_timer;
    bool starport_order_pending;                  /* +0x262a5 */
    bool purchase_queued;                         /* +0x262a4: a purchase order 0x2b is queued (0x441c40), cleared when it runs (0x43eb95) */
    bool low_money_announced;                     /* 0x50eff0 */
    int32_t repair_tick;
} Side;

/* CreateSide (0x4548b0): empty pool chained in index order, every list
   empty, side active with the given house. */
void side_create(Side *side, uint8_t index, uint8_t house);

/* Take a record from the free list, zero it, set its kind and append it to
   the kind's list (0x454c60 + 0x454c80). Returns NO_OBJECT when the pool is
   exhausted ("ReachedUnitLimit"). */
uint16_t side_allocate(Side *side, ObjectKind kind);

/* Unlink a record from its kind list and return it to the free list
   (0x454cd0). */
void side_release(Side *side, uint16_t index);

/* Take the top record off the free list without linking it anywhere
   (0x454c60 alone): the record stays free in kind but is never handed out
   or released again. ModelAddBullet does this when it refuses a bullet
   after taking its slot (0x43e76f). Returns NO_OBJECT on an empty list. */
uint16_t side_leak_free_slot(Side *side);

static inline GameObject *side_object(Side *side, uint16_t index)
{
    return &side->pool[index];
}

static inline const GameObject *side_object_const(const Side *side, uint16_t index)
{
    return &side->pool[index];
}

static inline uint16_t side_first(const Side *side, ObjectKind kind)
{
    return side->lists[kind].head;
}

#endif
