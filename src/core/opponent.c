#include "core/opponent.h"
#include "core/order_generators.h"
#include "core/building.h"
#include "core/combat.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/movement.h"
#include "core/orders.h"
#include "core/production.h"
#include "core/specials.h"
#include "core/transport.h"
#include "core/trig.h"
#include "core/unit.h"
#include "core/world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Offsets of the opponent record (spec 3.5 / 9.5): the mission parameters
   and the working fields that live in the same record. */
enum {
    P_CACHED_TARGET_SIDE = 0x02, P_ENABLE_PRACTICE = 0x03, P_BUY_UNITS = 0x04, P_UPGRADE_BUILDINGS = 0x05,
    P_BROKE = 0x06, P_DONT_SELL = 0x07, P_IGNORE_STASH = 0x08, P_PRESSURE = 0x09, P_UNIT_SPREAD = 0x0a,
    P_SPREAD_AVOIDS_BOX = 0x0b, P_EMPTY_SLOT_PASSES = 0x0c, P_REPAIR_PASS_COUNTER = 0x10, P_SQUISH_RANGE = 0x14,
    P_CACHED_TARGET_AGE = 0x18, P_SQUISH_INFANTRY = 0x1c, P_DEFEND_AREA_FLAG = 0x1d, P_BESERK = 0x1e,
    P_PICK_NEXT = 0x1f, P_REMEMBERED_X = 0x24, P_REMEMBERED_Y = 0x28,
    P_FREE_PERCENTAGE = 0xf0d, P_FIRST_ATTACK_DELAY = 0xf10, P_TIME_BETWEEN_ATTACKS = 0xf14,
    P_ATTACK_TIMER = 0xf18, P_EMERGENCY_BUILD_RATE = 0xf28, P_ATTACK_BUILDING_STRENGTH = 0xf3d,
    P_PROTECT_STRENGTH = 0xf3e, P_DEFEND_STRENGTH = 0xf3f, P_GUARD_PERCENT = 0xf40,
    P_MAX_ATTACK_UNIT_GROUPS = 0xf41, P_MAX_ATTACK_BUILDING_GROUPS = 0xf42, P_MAX_PROTECT_GROUPS = 0xf43,
    P_MAX_DEFEND_GROUPS = 0xf44, P_MAX_GUARD_GROUPS = 0xf45, P_UNUSED_CHANCE = 0xf46, P_ATTACK_CHANCE = 0xf47,
    P_MIN_BASE_STRENGTH = 0xf48, P_MAX_BASE_STRENGTH = 0xf4c, P_BASE_DEFENCE_RADIUS = 0xf50,
    P_NEED_HARVESTERS = 0xf54, P_UNUSED_F55 = 0xf55, P_GUARD_BUILDINGS = 0xf56, P_BASE_X = 0xf57, P_BASE_Y = 0xf58,
    P_GUARD_GROUP_SIZE = 0xf5c, P_UNIT_DISTANCE_WEIGHT = 0xf60, P_BUILDING_DISTANCE_WEIGHT = 0xf64,
    P_STARPORT_FACTOR = 0xf68, P_ATTACK_BUILDING_RANDOM = 0xf6c, P_BUILD_UNIT_RANDOM = 0xf6d,
    P_TIMING_RANDOM = 0xf6e, P_GROUP_SIZE_RANDOM = 0xf6f, P_SPEED_WEIGHT = 0xf70, P_HP_WEIGHT = 0xfbc,
    P_FIRE_POWER_WEIGHT = 0x1008, P_CASH_STASH = 0x1054, P_MORALE = 0x1078, P_DEFEND_BUILDING_PRIORITY = 0x108c,
    P_ATTACK_BUILDING_PRIORITY = 0x121c, P_BUILDING_REPAIR_VALUE = 0x13ac, P_TIME_BEFORE_REBUILDING = 0x153c,
    P_BUILD_RATIO = 0x16cc, P_MAX_BUILDINGS = 0x185c, P_HAS_SIDEBAR = 0x19ec, P_ATTACK_SIDE_PRIORITY = 0x19ed,
    P_UNIT_BUILD_PRIORITY = 0x19f8, P_UNIT_REPAIR_VALUE = 0x1ae8, P_ATTACK_UNIT_PRIORITY = 0x1bd8,
    P_PROTECT_UNIT = 0x1cc8, P_HARVESTERS_PER_REFINERY = 0x1d04, P_CARRYALLS_PER_REFINERY = 0x1d05,
    P_DEFEND_GROUP = 0x1d07, P_MAX_REPAIRS_PER_PASS = 0x1d08, P_BUILDING_REPAIR_TICKS = 0x1d0c,
    P_UNIT_REPAIR_TICKS = 0x1d10, P_REPAIR_UNITS = 0x1d14, P_REPAIR_GUARDING_UNITS = 0x1d15,
    P_SPECIAL_WEAPON_DELAY = 0x1d18, P_MORALE_MODIFIER = 0x1d1c, P_EMERGENCY = 0x1d1d, P_MIN_MORALE = 0x1d1e,
    P_AIRLIFT_PERCENTAGE = 0x1d1f, P_USE_MAX_BASE_STRENGTH = 0x1d20, P_UNIT_BUILD_COUNTER = 0x1d28,
    P_UNIT_BUILD_RATE = 0x1d2c, P_PROTECT_TICKS = 0x1d34, P_DEFEND_TICKS = 0x1d38, P_BASE_GROUP = 0x1d3c,
    P_GUARD_GROUP = 0x1d3d, P_SAVED_SELECTION = 0x1d40, P_AIRLIFT_AND_ATTACK = 0x1d44, P_REBUILD_BUILDINGS = 0x1d45,
    P_PLACEMENT_PENDING = 0x1d49, P_DEFEND_AREA_COUNT = 0x1d51, P_BASE_AREA = 0x1d52, P_DEFEND_AREAS = 0x1d54,
    P_UNUSED_DELAY = 0xf1c, P_UNUSED_DELAY_2 = 0xf20, P_UNUSED_DELAY_RESULT = 0xf24, P_UNUSED_STRENGTH = 0xf3c,
    P_UNUSED_WORD = 0x1d22, P_BUILD_BOX = 0xf2c, P_REPAIR_PAD_GROUP = 0x1d46, P_PENDING_X = 0x1d47,
    P_PENDING_Y = 0x1d48, P_PENDING_TEMPLATE = 0x1d4a, P_FAILED_ATTEMPTS = 0x1d4c, P_CONCRETE_MASK = 0x1d50,
    P_GROUP_RECORDS = 0x2c, P_INITIAL_RECORDS = 0x5ac, P_INITIAL_COUNT = 0xf0c
};

/* The 0x2c-byte group records from +0x2c and the 16-byte initial
   building records from +0x5ac (spec 07-opponent/record.md). */
enum { GROUP_RECORD = 0x2c, INITIAL_RECORD = 0x10 };

/* A defend area record (+0x1d54 + area * 20): x1, x2, y1, y2 bytes, the
   required strength (+8), the check period (+0xc) and a third value
   (+0x10: -1 for the base area, 25000 in the missions, never read). */
enum { AREA_RECORD = 20, AREA_X1 = 0, AREA_X2 = 1, AREA_Y1 = 2, AREA_Y2 = 3, AREA_STRENGTH = 8, AREA_PERIOD = 0xc,
       AREA_THIRD = 0x10 };

/* Maximum units per group purpose (0x4bb310). */
static const uint32_t MAX_GROUP_UNITS[OPPONENT_PURPOSES] = {200, 400, 60, 30, 30, 20, 30, 30, 60, 60, 40, 20, 60, 60, 20, 500, 20, 10, 10};

#define SPECIAL_ID_CARRYALL_TYPE 0
#define SPECIAL_ID_REFINERY_TYPE 7
#define SPECIAL_ID_SCENERY_TYPE 9
#define SPECIAL_ID_MCV_TYPE 15
#define SPECIAL_ID_HARVESTER_TEMPLATE 16
#define SPECIAL_ID_SABOTEUR_TEMPLATE 20     /* 0x6cec2c */
#define SPECIAL_ID_FREMEN_TEMPLATE 21       /* 0x6cec2d */
#define RAMPAGE_BUDGET 10000                /* 0x40a300 */
#define UNIT_FLAGS_UNTARGETABLE (UNIT_CONSUMED | UNIT_CARRIED | UNIT_AIR)   /* 0x400140 */
#define CELL_ANY_OCCUPANT 0x3e8u            /* the exit / infantry test of 0x42ab00 and the defend scan */
#define PASSES_BEFORE_STOP_START 10         /* "> 10" passes of 16 ticks (0x403f08) */
#define RECENTLY_HIT_TICKS 12               /* +0x2a in 8-tick units (0x404dbe, 0x404e0e) */
#define FAR_FROM_COMRADE 0xfff              /* FindMostAppropriateTarget (0x406cfa) */
#define NEAREST_UNIT_LIMIT 0xfffff          /* SendNearestUnit start distance (0x409e76) */
#define NEAREST_HOSTILE_LIMIT 0xffffff      /* GetNearestHostileThing start distance (0x4071fc) */

int32_t opponent_param_i32(const Opponent *opponent, int offset)
{
    const uint8_t *p = opponent->params + offset;
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

uint8_t opponent_param_u8(const Opponent *opponent, int offset)
{
    return opponent->params[offset];
}

float opponent_param_f32(const Opponent *opponent, int offset)
{
    float value;
    memcpy(&value, opponent->params + offset, sizeof value);
    return value;
}

static void put_i32(Opponent *opponent, int offset, int32_t value)
{
    uint8_t *p = opponent->params + offset;
    p[0] = (uint8_t)value; p[1] = (uint8_t)(value >> 8); p[2] = (uint8_t)(value >> 16); p[3] = (uint8_t)(value >> 24);
}

static void put_f32(Opponent *opponent, int offset, float value)
{
    memcpy(opponent->params + offset, &value, sizeof value);
}

/* 0x4acdb0 (__ftol): truncation toward zero to a 64-bit integer, of which
   the opponent code keeps the low 32 bits. */
static int32_t ftol32(double value)
{
    return (int32_t)(uint32_t)(uint64_t)(int64_t)value;
}

/* The 32 group records of the record (+0x2c, 0x2c bytes each); every
   shipped mission has them all zero, but the original runs on whatever
   the record holds (ActivateAI 0x401eda resets only some fields). */
static void load_group_records(Opponent *opponent)
{
    for (int g = 0; g < OPPONENT_GROUPS; g++) {
        int base = P_GROUP_RECORDS + g * GROUP_RECORD;
        OpponentGroup *record = &opponent->groups[g];
        record->target_side = opponent_param_u8(opponent, base);
        record->target_index = (uint16_t)(opponent->params[base + 2] | (opponent->params[base + 3] << 8));
        record->budget = opponent_param_i32(opponent, base + 0x08);
        record->strength = opponent_param_i32(opponent, base + 0x0c);
        record->initial_strength = opponent_param_i32(opponent, base + 0x10);
        record->idle_passes = opponent_param_i32(opponent, base + 0x14);
        record->passes = opponent_param_i32(opponent, base + 0x18);
        record->purpose = opponent_param_u8(opponent, base + 0x1c);
        record->stage = opponent_param_u8(opponent, base + 0x1d);
        record->flags = (uint32_t)opponent_param_i32(opponent, base + 0x20);
        record->point_x = opponent_param_u8(opponent, base + 0x24);
        record->point_y = opponent_param_u8(opponent, base + 0x25);
        record->active = opponent_param_u8(opponent, base + 0x26) != 0;
        record->delivery_action = opponent_param_u8(opponent, base + 0x27);
        record->defend_area = opponent_param_u8(opponent, base + 0x28);
    }
}

/* The initial building list (+0x5ac, 16-byte records, count +0xf0c). */
static void load_initial_records(Opponent *opponent)
{
    int count = opponent_param_u8(opponent, P_INITIAL_COUNT);
    opponent->initial_count = count < OPPONENT_INITIAL_BUILDINGS ? count : OPPONENT_INITIAL_BUILDINGS;
    for (int i = 0; i < OPPONENT_INITIAL_BUILDINGS; i++) {
        int base = P_INITIAL_RECORDS + i * INITIAL_RECORD;
        InitialBuilding *record = &opponent->initial[i];
        record->x = opponent_param_u8(opponent, base);
        record->y = opponent_param_u8(opponent, base + 1);
        record->index = (uint16_t)(opponent->params[base + 2] | (opponent->params[base + 3] << 8));
        record->rebuild_delay = opponent_param_i32(opponent, base + 8);
        record->template_index = opponent_param_u8(opponent, base + 0xc);
        record->alive = opponent_param_u8(opponent, base + 0xd);
    }
}

/* The single-byte named mirror of byte `offset` of an initial building
   record (x, y, template, alive), or NULL for any other byte: the index and
   the rebuild delay are wider fields, and +4..+7, +0xe, +0xf live only in
   `params`. */
static uint8_t *initial_record_byte(Opponent *opponent, int offset)
{
    if (offset < P_INITIAL_RECORDS || offset >= P_INITIAL_RECORDS + OPPONENT_INITIAL_BUILDINGS * INITIAL_RECORD) return NULL;
    InitialBuilding *record = &opponent->initial[(offset - P_INITIAL_RECORDS) / INITIAL_RECORD];
    switch ((offset - P_INITIAL_RECORDS) % INITIAL_RECORD) {
    case 0x0: return &record->x;
    case 0x1: return &record->y;
    case 0xc: return &record->template_index;
    case 0xd: return &record->alive;
    default: return NULL;
    }
}

/* One byte of the opponent record as the original holds it at
   0x4ec3e0 + side * 0x1db8 + offset: the named mirrors of the initial
   building list (index and rebuild delay assembled little-endian) win over
   the stale bytes of `params`. Only FreePercentage's write past the group
   table needs this byte view (decision 19); everything else reads named
   fields or parameters. */
static uint8_t record_byte(Opponent *opponent, int offset)
{
    if (offset >= P_INITIAL_RECORDS && offset < P_INITIAL_RECORDS + OPPONENT_INITIAL_BUILDINGS * INITIAL_RECORD) {
        const InitialBuilding *record = &opponent->initial[(offset - P_INITIAL_RECORDS) / INITIAL_RECORD];
        int field = (offset - P_INITIAL_RECORDS) % INITIAL_RECORD;
        if (field == 2 || field == 3) return (uint8_t)(record->index >> ((field - 2) * 8));
        if (field >= 8 && field <= 0xb) return (uint8_t)((uint32_t)record->rebuild_delay >> ((field - 8) * 8));
        uint8_t *mirror = initial_record_byte(opponent, offset);
        if (mirror != NULL) return *mirror;
    }
    return opponent->params[offset];
}

/* Stores one byte of the opponent record (see record_byte): into the named
   mirror when one holds it, else into `params`, which the state dump and
   every parameter read take. */
static void set_record_byte(Opponent *opponent, int offset, uint8_t value)
{
    opponent->params[offset] = value;
    if (offset < P_INITIAL_RECORDS || offset >= P_INITIAL_RECORDS + OPPONENT_INITIAL_BUILDINGS * INITIAL_RECORD) return;
    InitialBuilding *record = &opponent->initial[(offset - P_INITIAL_RECORDS) / INITIAL_RECORD];
    int field = (offset - P_INITIAL_RECORDS) % INITIAL_RECORD;
    if (field == 2 || field == 3) {
        int shift = (field - 2) * 8;
        record->index = (uint16_t)((record->index & ~(0xffu << shift)) | ((uint32_t)value << shift));
    } else if (field >= 8 && field <= 0xb) {
        int shift = (field - 8) * 8;
        uint32_t delay = (uint32_t)record->rebuild_delay;
        record->rebuild_delay = (int32_t)((delay & ~(0xffu << shift)) | ((uint32_t)value << shift));
    } else {
        uint8_t *mirror = initial_record_byte(opponent, offset);
        if (mirror != NULL) *mirror = value;
    }
}

/* A little-endian dword of the record through set_record_byte. */
static void set_record_dword(Opponent *opponent, int offset, uint32_t value)
{
    for (int i = 0; i < 4; i++) set_record_byte(opponent, offset + i, (uint8_t)(value >> (i * 8)));
}

/* The named working fields take their values from the record, as the
   original reads them from it (spec 9.5): after Init's defaults and again
   after the mission record has replaced the whole record. */
static void load_working_fields(Opponent *opponent)
{
    opponent->cached_target_side = opponent_param_u8(opponent, P_CACHED_TARGET_SIDE);
    opponent->cached_target_age = opponent_param_i32(opponent, P_CACHED_TARGET_AGE);
    opponent->broke = opponent_param_u8(opponent, P_BROKE) != 0;
    opponent->ignore_stash = opponent_param_u8(opponent, P_IGNORE_STASH) != 0;
    opponent->pressure = opponent_param_u8(opponent, P_PRESSURE) != 0;
    opponent->empty_slot_passes = opponent_param_i32(opponent, P_EMPTY_SLOT_PASSES);
    opponent->repair_pass_counter = opponent_param_i32(opponent, P_REPAIR_PASS_COUNTER);
    opponent->pick_next = opponent_param_u8(opponent, P_PICK_NEXT) != 0;
    opponent->remembered_x = opponent_param_i32(opponent, P_REMEMBERED_X);
    opponent->remembered_y = opponent_param_i32(opponent, P_REMEMBERED_Y);
    opponent->attack_timer = opponent_param_i32(opponent, P_ATTACK_TIMER);
    opponent->need_harvesters = opponent_param_u8(opponent, P_NEED_HARVESTERS) != 0;
    opponent->base_x = opponent_param_u8(opponent, P_BASE_X);
    opponent->base_y = opponent_param_u8(opponent, P_BASE_Y);
    opponent->starport_factor = opponent_param_f32(opponent, P_STARPORT_FACTOR);
    opponent->has_sidebar = opponent_param_u8(opponent, P_HAS_SIDEBAR) != 0;
    opponent->defend_group = opponent_param_u8(opponent, P_DEFEND_GROUP);
    opponent->emergency = opponent_param_u8(opponent, P_EMERGENCY) != 0;
    opponent->unit_build_counter = opponent_param_i32(opponent, P_UNIT_BUILD_COUNTER);
    opponent->base_group = opponent_param_u8(opponent, P_BASE_GROUP);
    opponent->guard_group = opponent_param_u8(opponent, P_GUARD_GROUP);
    opponent->saved_selection = (uint16_t)opponent_param_i32(opponent, P_SAVED_SELECTION);
    opponent->placement_pending = opponent_param_u8(opponent, P_PLACEMENT_PENDING) != 0;
    opponent->box_x1 = opponent_param_i32(opponent, P_BUILD_BOX);
    opponent->box_y1 = opponent_param_i32(opponent, P_BUILD_BOX + 4);
    opponent->box_x2 = opponent_param_i32(opponent, P_BUILD_BOX + 8);
    opponent->box_y2 = opponent_param_i32(opponent, P_BUILD_BOX + 12);
    opponent->repair_pad_group = opponent_param_u8(opponent, P_REPAIR_PAD_GROUP);
    opponent->pending_x = opponent_param_u8(opponent, P_PENDING_X);
    opponent->pending_y = opponent_param_u8(opponent, P_PENDING_Y);
    opponent->pending_template = opponent_param_u8(opponent, P_PENDING_TEMPLATE);
    opponent->failed_attempts = opponent_param_i32(opponent, P_FAILED_ATTEMPTS);
    opponent->concrete_mask = opponent_param_u8(opponent, P_CONCRETE_MASK);
    load_group_records(opponent);
    load_initial_records(opponent);
}

/* Init (0x401a30): the record is cleared (0x401a52) and given its
   defaults; the mission record later replaces all of it. */
void opponent_init(Opponent *opponent, uint8_t side)
{
    memset(opponent, 0, sizeof *opponent);
    opponent->side = side;
    opponent->params[0] = side;
    for (int i = 0; i < OPPONENT_PURPOSES; i++) {
        put_f32(opponent, P_SPEED_WEIGHT + i * 4, 1.0f);
        put_f32(opponent, P_HP_WEIGHT + i * 4, 1.0f);
        put_f32(opponent, P_FIRE_POWER_WEIGHT + i * 4, 1.0f);
        opponent->params[P_MORALE + i] = 100;
    }
    for (int i = 0; i < 9; i++) put_i32(opponent, P_CASH_STASH + i * 4, 1800);
    for (int i = 0; i < 100; i++) {
        put_f32(opponent, P_BUILDING_REPAIR_VALUE + i * 4, 0.66f);
        put_i32(opponent, P_TIME_BEFORE_REBUILDING + i * 4, 850);
        put_f32(opponent, P_BUILD_RATIO + i * 4, 1.0f);
        put_i32(opponent, P_MAX_BUILDINGS + i * 4, 1);
        put_f32(opponent, P_ATTACK_BUILDING_PRIORITY + i * 4, 1.0f);
        put_f32(opponent, P_DEFEND_BUILDING_PRIORITY + i * 4, 1.0f);
    }
    for (int i = 0; i < 60; i++) {
        put_f32(opponent, P_UNIT_BUILD_PRIORITY + i * 4, 1.0f);
        put_f32(opponent, P_UNIT_REPAIR_VALUE + i * 4, 0.5f);
    }
    put_i32(opponent, P_UNIT_BUILD_RATE, 1000);
    opponent->params[P_AIRLIFT_PERCENTAGE] = 25;
    put_i32(opponent, P_FIRST_ATTACK_DELAY, 6000);
    put_i32(opponent, P_TIME_BETWEEN_ATTACKS, 5000);
    put_i32(opponent, P_BUILDING_REPAIR_TICKS, 8);
    put_i32(opponent, P_UNIT_REPAIR_TICKS, 32);
    put_i32(opponent, P_PROTECT_TICKS, 4);
    put_i32(opponent, P_DEFEND_TICKS, 25);
    put_i32(opponent, P_BASE_DEFENCE_RADIUS, 64);
    put_f32(opponent, P_UNIT_DISTANCE_WEIGHT, 1.0f);       /* 0x4bb370 */
    put_f32(opponent, P_BUILDING_DISTANCE_WEIGHT, 1.0f);   /* 0x4bb374 */
    opponent->params[P_ATTACK_BUILDING_STRENGTH] = 15;
    opponent->params[P_PROTECT_STRENGTH] = 15;
    opponent->params[P_DEFEND_STRENGTH] = 15;
    opponent->params[P_GUARD_PERCENT] = 15;
    opponent->params[P_MAX_ATTACK_UNIT_GROUPS] = 2;
    opponent->params[P_MAX_ATTACK_BUILDING_GROUPS] = 2;
    opponent->params[P_MAX_PROTECT_GROUPS] = 2;
    opponent->params[P_MAX_DEFEND_GROUPS] = 2;
    opponent->params[P_MAX_GUARD_GROUPS] = 2;
    opponent->params[P_UNUSED_CHANCE] = 10;
    opponent->params[P_ATTACK_CHANCE] = 10;
    opponent->params[P_MIN_MORALE] = 25;
    opponent->params[P_HARVESTERS_PER_REFINERY] = 2;
    opponent->params[P_CARRYALLS_PER_REFINERY] = 1;
    opponent->params[P_ATTACK_BUILDING_RANDOM] = 50;
    opponent->params[P_BUILD_UNIT_RANDOM] = 50;
    opponent->params[P_TIMING_RANDOM] = 25;
    opponent->params[P_GROUP_SIZE_RANDOM] = 20;
    opponent->params[P_MAX_REPAIRS_PER_PASS] = 5;
    put_i32(opponent, P_SQUISH_RANGE, 9);
    put_i32(opponent, P_GUARD_GROUP_SIZE, 1000);
    put_i32(opponent, P_EMERGENCY_BUILD_RATE, 1);
    /* 0x401bc7 .. 0x401cd7: RebuildBuildings, AirliftAndAttack, RepairUnits
       and SquishInfantry start off; UpgradeBuildings and DefendArea on */
    opponent->params[P_UPGRADE_BUILDINGS] = 1;
    opponent->params[P_DEFEND_AREA_FLAG] = 1;
    opponent->params[P_UNIT_SPREAD] = 20;
    opponent->params[P_HAS_SIDEBAR] = 1;
    opponent->params[P_CACHED_TARGET_SIDE] = NO_SIDE;
    put_i32(opponent, P_CACHED_TARGET_AGE, 1);
    put_i32(opponent, P_REMEMBERED_X, -1);
    put_i32(opponent, P_REMEMBERED_Y, -1);
    opponent->params[P_DEFEND_GROUP] = NO_GROUP;
    opponent->params[P_GUARD_GROUP] = NO_GROUP;
    /* fields that only the dead parser or nothing reads (0x401b5c..0x401d16) */
    put_i32(opponent, P_UNUSED_DELAY, 6000);
    put_i32(opponent, P_UNUSED_DELAY_2, 5000);
    opponent->params[P_UNUSED_STRENGTH] = 15;
    opponent->params[P_UNUSED_WORD] = 0xff;
    opponent->params[P_UNUSED_WORD + 1] = 0xff;
    load_working_fields(opponent);
}

/* The mission's record replaces the whole record, working fields included. */
void opponent_load_parameters(Opponent *opponent, const MissionFile *mission)
{
    memcpy(opponent->params, mission->opponent[opponent->side], OPPONENT_RECORD_SIZE);
    opponent->active = opponent->params[1] != 0;
    load_working_fields(opponent);
}

void opponent_copy_record(Opponent *to, const Opponent *from)
{
    memcpy(to->params, from->params, OPPONENT_RECORD_SIZE);
    to->params[0] = to->side;
    load_working_fields(to);
}

/* ---- helpers ---- */

static Side *own_side(World *world, const Opponent *opponent)
{
    return &world->sides[opponent->side];
}

static const UnitTemplate *unit_template(const World *world, const Unit *unit)
{
    return &world->data->templates.units[unit->template_index];
}

static bool unit_armed(const World *world, const Unit *unit)
{
    return unit_template(world, unit)->primary_weapon != 0xff;
}

/* The tile under a unit's pixel position, (x / 32) / 65536 rounded toward
   zero as the opponent code computes it (0x4082e0, 0x407589). */
static int unit_cell_x(const Unit *unit) { return unit->x / 32 / 65536; }
static int unit_cell_y(const Unit *unit) { return unit->y / 32 / 65536; }

/* The tile of a building's pixel position: (x / 65536) / 32; the y of a
   building is its bottom edge (0x406a3f, 0x40275a). */
static int building_cell_x(const Building *building) { return building->x / 65536 / 32; }
static int building_cell_y(const Building *building) { return building->y / 65536 / 32; }

/* 0x408250: squared tile distance between two units. */
static int32_t unit_distance_squared(const Unit *a, const Unit *b)
{
    int32_t dx = unit_cell_x(a) - unit_cell_x(b), dy = unit_cell_y(a) - unit_cell_y(b);
    return dx * dx + dy * dy;
}

/* 0x4082e0: squared tile distance between a unit and a tile. */
static int32_t unit_tile_distance_squared(const Unit *unit, int x, int y)
{
    int32_t dx = unit_cell_x(unit) - (x & 0xff), dy = unit_cell_y(unit) - (y & 0xff);
    return dx * dx + dy * dy;
}

static GameObject *object_of(World *world, int side, uint16_t index)
{
    if (side < 0 || side >= SIDE_COUNT || index >= SIDE_POOL_SIZE) return NULL;
    return side_object(&world->sides[side], index);
}

/* 0x408340: the object is a sandworm. */
static bool is_sandworm(World *world, int side, uint16_t index)
{
    const GameObject *object = object_of(world, side, index);
    return object != NULL && object->kind == OBJECT_UNIT && unit_template(world, &object->as.unit)->special_kind == KIND_SANDWORM;
}

/* 0x408380: the object is a unit that flies, is carried or was consumed. */
static bool is_untargetable_unit(World *world, int side, uint16_t index)
{
    const GameObject *object = object_of(world, side, index);
    return object != NULL && object->kind == OBJECT_UNIT && (object->as.unit.flags & UNIT_FLAGS_UNTARGETABLE);
}

/* GetUnitStrength (0x403650): the template's hit points and its speed
   (whole part) weighted for the purpose, each product truncated on its
   own; a dying unit counts 0. Damage does not lower it. */
static int32_t unit_strength(const World *world, const Opponent *opponent, const Unit *unit, int purpose)
{
    if (unit->state == UNIT_STATE_DYING) return 0;
    const UnitTemplate *template = unit_template(world, unit);
    float hp_weight = opponent_param_f32(opponent, P_HP_WEIGHT + purpose * 4);
    float speed_weight = opponent_param_f32(opponent, P_SPEED_WEIGHT + purpose * 4);
    /* both template dwords read unsigned (fild qword),
       each product truncated by 0x4acdb0 */
    int32_t hit_points = ftol32((double)(uint32_t)template->hit_points * hp_weight);
    int32_t speed = ftol32((double)((uint32_t)template->speed >> 16) * speed_weight);
    return (int32_t)((uint32_t)hit_points + (uint32_t)speed);
}

/* GetGroupStrength (0x402e20): the strength of the group's units for `purpose`. */
static int32_t group_strength_for(World *world, const Opponent *opponent, int group, int purpose)
{
    Side *side = own_side(world, opponent);
    int32_t total = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == group) total += unit_strength(world, opponent, unit, purpose);
    }
    return total;
}

static int32_t group_strength(World *world, const Opponent *opponent, int group)
{
    return group_strength_for(world, opponent, group, opponent->groups[group].purpose);
}

/* FindFirstFreeGroup (0x402e80): the first inactive group from 1; -1 for
   none (the original's 0). */
static int free_group(const Opponent *opponent)
{
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        if (!opponent->groups[g].active) return g;
    }
    return -1;
}

/* GroupExists (0x406710): some unit, dying or not, belongs to the group. */
static bool group_has_units(World *world, const Opponent *opponent, int group)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        if (side_object(side, i)->as.unit.group == group) return true;
    }
    return false;
}

/* ---- the unit marker (+0x19) and the order generators ----

   The original builds every unit order from the units of the side whose
   byte +0x19 is set - the same byte that marks the human's selection.
   DoAI saves a selected unit of the side first (GetSelected 0x403700),
   the routines below clear and set the marks, and at the end the marks
   are cleared and the saved selection is restored (0x403890, 0x403770).
   Marks therefore carry over between routines inside one DoAI pass, and
   an order goes to whatever is marked at that moment. */

/* ClearUnits (0x403890). */
static void clear_marks(World *world, const Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        side_object(side, i)->as.unit.selected = 0;
    }
}

/* SelectUnit (0x403830): marks the unit unless it is dying. */
static void mark_unit(World *world, const Opponent *opponent, uint16_t index)
{
    if (index == NO_OBJECT) return;
    Unit *unit = &side_object(own_side(world, opponent), index)->as.unit;
    if (unit->state != UNIT_STATE_DYING) unit->selected = 1;
}

/* SelectedGroup (0x4037c0): marks the group's units that are not moving to
   a tile (state 8) or dying and - unless `with_attackers` - have no
   opponent attack order (bit 20); true when any was marked. */
static bool mark_group(World *world, const Opponent *opponent, int group, bool with_attackers)
{
    Side *side = own_side(world, opponent);
    bool any = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != group || unit->state == UNIT_STATE_MOVE_TO_TILE || unit->state == UNIT_STATE_DYING) continue;
        if (!with_attackers && (unit->flags & UNIT_OPPONENT_ATTACK_ORDER)) continue;
        unit->selected = 1;
        any = true;
    }
    return any;
}

/* GetSelected (0x403700): a unit of this side selected by the human is
   remembered (+0x1d40) and unmarked; a second one only raises "More than
   one enemy unit selected" and stays marked. */
static void save_selection(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    opponent->saved_selection = NO_OBJECT;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (!unit->selected || opponent->saved_selection != NO_OBJECT) continue;
        opponent->saved_selection = i;
        unit->selected = 0;
    }
}

/* ResetSelected (0x403770): the remembered unit is selected again unless it is dying. */
static void restore_selection(World *world, Opponent *opponent)
{
    if (opponent->saved_selection == NO_OBJECT) return;
    Unit *unit = &side_object(own_side(world, opponent), opponent->saved_selection)->as.unit;
    if (unit->state != UNIT_STATE_DYING) unit->selected = 1;
    opponent->saved_selection = NO_OBJECT;
}

/* Whether the order generator of `type` takes a marked unit: move
   (0x440df0) takes any; attack unit (0x441090) and guard (0x441320) only
   armed ones; attack building (0x4411a0) no harvester, MCV or thumper,
   and against its own side no engineer or saboteur; repair (0x440f80) no
   infantry. */
static bool generator_takes(const World *world, int own, const Unit *unit, int type, int target_side)
{
    const UnitTemplate *template = unit_template(world, unit);
    switch (type) {
    case ORDER_ATTACK_UNIT:
    case ORDER_GUARD:
        return template->primary_weapon != 0xff;
    case ORDER_ATTACK_BUILDING: {
        int kind = template->special_kind;
        if (kind == KIND_HARVESTER || kind == KIND_MCV || kind == KIND_THUMPER) return false;
        return !(own == target_side && (kind == KIND_ENGINEER || kind == KIND_SABOTEUR));
    }
    case ORDER_REPAIR_UNIT:
        return !template->infantry;
    default:
        return true;
    }
}

/* The unit order generators (0x440df0, 0x440f80, 0x441090, 0x4411a0,
   0x441320): an order of `type` for the marked, non-dying units of the
   side the generator takes, at most 64; nothing is queued for none. */
static void queue_marked_order(World *world, const Opponent *opponent, int type, int tile_x, int tile_y,
                               int target_side, uint16_t target_index)
{
    Side *side = own_side(world, opponent);
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = opponent->side;
    order.tile_x = (uint16_t)(tile_x & 0xff);
    order.tile_y = (uint16_t)(tile_y & 0xff);
    order.target_side = (uint8_t)target_side;
    order.target_index = target_index;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && order.count < ORDER_MAX_ENTRIES; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (!unit->selected || unit->state == UNIT_STATE_DYING) continue;
        if (!generator_takes(world, opponent->side, unit, type, target_side)) continue;
        order.list[order.count++] = (int16_t)i;
    }
    if (order.count > 0) orders_queue(world, &order);
}

/* A one-unit order with the unit as its parameter (order 47, 0x441d80). */
static void unit_order(World *world, const Opponent *opponent, uint16_t unit, int type, int tile_x, int tile_y,
                       int target_side, uint16_t target_index)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = opponent->side;
    order.tile_x = (uint16_t)tile_x;
    order.tile_y = (uint16_t)tile_y;
    order.target_side = (uint8_t)target_side;
    order.target_index = target_index;
    order.count = 1;
    order.list[0] = (int16_t)unit;
    orders_queue(world, &order);
}

static void parameter_order(World *world, const Opponent *opponent, int type, int parameter, int x, int y)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = (uint8_t)type;
    order.side = opponent->side;
    order.count = 1;
    order.list[0] = (int16_t)parameter;
    order.building_x = (uint8_t)x;
    order.building_y = (uint8_t)y;
    orders_queue(world, &order);
}

/* The sell order generator (0x441b40): order 35 for one building. */
static void sell_order(World *world, const Opponent *opponent, uint16_t building)
{
    Order order;
    memset(&order, 0, sizeof order);
    order.type = ORDER_SELL;
    order.side = opponent->side;
    order.count = 1;
    order.list[0] = (int16_t)building;
    orders_queue(world, &order);
}

/* ---- positions ---- */

/* GetBestBasePosition (0x404c60): the side's retreat point (0x457310);
   where that is (0, 0) the remembered spot, once there is one; the first
   spot found is remembered for good; both coordinates are kept below the
   map size. */
static void base_position(World *world, Opponent *opponent, int *x, int *y)
{
    int px = 0, py = 0;
    building_retreat_point(world, own_side(world, opponent), &px, &py);
    px &= 0xff;
    py &= 0xff;
    if (px == 0 && py == 0) {
        if (opponent->remembered_x != -1) {
            px = opponent->remembered_x & 0xff;
            py = opponent->remembered_y & 0xff;
        } else {
            opponent->remembered_x = 0;
            opponent->remembered_y = 0;
        }
    } else if (opponent->remembered_x == -1) {
        opponent->remembered_x = px;
        opponent->remembered_y = py;
    }
    if (px >= world->map.width - 1) px = (uint8_t)(world->map.width - 1);
    if (py >= world->map.height - 1) py = (uint8_t)(world->map.height - 1);
    *x = px;
    *y = py;
}

/* The side's base box (side + 0x262e8..0x262eb), which BuildableSet
   (0x454d70, 0x454fb5..0x454ff4) keeps in Side.base_*; every opponent
   reader of the box (0x404393, 0x401fd1, 0x404850, 0x403a02, 0x4079a8)
   goes through here. */
static void base_box(World *world, const Opponent *opponent, int *x1, int *y1, int *x2, int *y2)
{
    const Side *side = own_side(world, opponent);
    *x1 = side->base_left;
    *y1 = side->base_top;
    *x2 = side->base_right;
    *y2 = side->base_bottom;
}

static void side_base_box(World *world, int side, int *x1, int *y1, int *x2, int *y2)
{
    base_box(world, &world->opponents[side], x1, y1, x2, y2);
}

/* GetAveragePositionOfGroup (0x407550): the mean pixel tile of the group's
   units, dying ones included, unsigned; (0, 0) for an empty group. */
static void group_average(World *world, const Opponent *opponent, int group, int *x, int *y)
{
    Side *side = own_side(world, opponent);
    uint32_t sum_x = 0, sum_y = 0, count = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != group) continue;
        sum_x += (uint32_t)unit_cell_x(unit);
        sum_y += (uint32_t)unit_cell_y(unit);
        count++;
    }
    if (count > 0) {
        sum_x /= count;
        sum_y /= count;
    }
    *x = (uint8_t)sum_x;
    *y = (uint8_t)sum_y;
}

/* ---- random spreads ---- */

/* 0.01 as the float constant 0x4bb37c, which the spreads below multiply by. */
#define ONE_PERCENT ((double)0.01f)

/* The random offset k = R - rand % 2R of a spread percentage R (spec 9.1).
   R = 0 divides by zero in the original (docs/KNOWN-DIFFERENCES.md); here
   no number is drawn and the offset is 0. */
static int32_t spread_offset(World *world, int spread)
{
    if (spread == 0) return 0;
    return (int32_t)((uint32_t)spread - rng_next(&world->rng) % ((uint32_t)spread * 2u));
}

/* The spread factor k x 0.01 + 1 as DoAttackBuildings (0x40345e),
   CreateSplinterGroup (0x40358a) and GetBestBuilding (0x40271f) form it:
   k is loaded as a 64-bit integer whose high half is zero, so a negative
   offset counts as 2^32 + k and the factor grows to about 4.3 x 10^7. */
static double spread_factor(World *world, int spread)
{
    if (spread == 0) return 1.0;
    uint32_t offset = (uint32_t)spread_offset(world, spread);
    return (double)offset * ONE_PERCENT + 1.0;
}

/* value x factor, truncated to 64 bits by 0x4acdb0 and kept as its low 32
   bits: the attack timer reload (0x403483) and the strength of a splinter
   group (0x4035ab). */
static int32_t spread_around(World *world, int32_t value, int spread)
{
    return ftol32(spread_factor(world, spread) * (double)value);
}

/* (100 + k) x 0.01 x value, truncated by 0x4acdb0 to its low 32 bits: the
   delays of ActivateAI (0x401dfe, 0x401e58), where the factor is loaded as
   a signed 32-bit integer. `value` is the delay as the original loads it:
   FirstAttackBuildingDelay signed (fimul), +0xf1c unsigned (fild qword). */
static int32_t spread_activation(World *world, double value, int spread)
{
    if (spread == 0) return ftol32(value);
    double factor = (double)(100 + spread_offset(world, spread)) * ONE_PERCENT;
    return ftol32(factor * value);
}

/* ---- targets ---- */

#define BEST_BUILDING_CANDIDATES 199    /* 0x40274e */

/* GetBestBuilding (0x402690): every building of `target_side` whose spread
   priority (AttackBuildingPriority[template] x the spread factor of
   AttackBuildingRandomPercentage, stored as a float) is not zero becomes a
   candidate (at most 199), with its Euclidean distance (truncated) from
   (x, y) to its pixel tile. The candidate with the highest
   priority + (largest distance - distance) x weight x the record float
   +0xf64 wins, strictly, from 0.0. NULL for none. */
static GameObject *best_building(World *world, const Opponent *opponent, int target_side, int x, int y, float weight)
{
    Side *side = &world->sides[target_side];
    float priority[BEST_BUILDING_CANDIDATES];
    uint32_t distance[BEST_BUILDING_CANDIDATES];
    uint16_t index[BEST_BUILDING_CANDIDATES];
    int count = 0;
    uint32_t largest = 0;
    int spread = opponent_param_u8(opponent, P_ATTACK_BUILDING_RANDOM);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        float table = opponent_param_f32(opponent, P_ATTACK_BUILDING_PRIORITY + building->template_index * 4);
        double value = spread_factor(world, spread) * (double)table;
        if (value == 0.0 || count >= BEST_BUILDING_CANDIDATES) continue;
        priority[count] = (float)value;
        int32_t dx = (x & 0xff) - building_cell_x(building), dy = (y & 0xff) - building_cell_y(building);
        distance[count] = (uint32_t)(int64_t)sqrt((double)(dx * dx + dy * dy));
        if (distance[count] > largest) largest = distance[count];
        index[count++] = i;
    }
    float best = 0.0f;
    GameObject *chosen = NULL;
    for (int c = 0; c < count; c++) {
        double score = (double)(uint32_t)(largest - distance[c]) * (double)weight
                     * (double)opponent_param_f32(opponent, P_BUILDING_DISTANCE_WEIGHT) + (double)priority[c];
        if (!(score > (double)best)) continue;
        best = (float)score;
        chosen = side_object(side, index[c]);
    }
    return chosen;
}

/* GetBestUnit (0x402890): over the units of `target_side`, a unit whose
   AttackUnitPriority (+0x1bd8 per template) exceeds the score held so far
   (or is not ordered against it, a NaN) becomes the choice with the score
   truncated distance x the record float +0xf60 + its priority; the last
   such unit wins. NULL for none. */
static GameObject *best_unit(World *world, const Opponent *opponent, int target_side, int x, int y)
{
    Side *side = &world->sides[target_side];
    double held = 0.0;
    GameObject *chosen = NULL;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        float table = opponent_param_f32(opponent, P_ATTACK_UNIT_PRIORITY + unit->template_index * 4);
        if (held >= (double)table) continue;    /* 0x4028d3 fcom: an unordered compare takes the unit */
        int32_t dx = (x & 0xff) - unit_cell_x(unit), dy = (y & 0xff) - unit_cell_y(unit);
        uint32_t distance = (uint32_t)(int64_t)sqrt((double)(dx * dx + dy * dy));
        held = (double)distance * (double)opponent_param_f32(opponent, P_UNIT_DISTANCE_WEIGHT) + (double)table;
        chosen = side_object(side, i);
    }
    return chosen;
}

/* GetNearestHostileThing (0x4071e0): over the sides whose diplomacy byte
   is 1 (hostile), the nearest building (not dying, not a wall, not the
   scenery type) or ground unit (not dying, not a sandworm, without flags
   0x400144) to (x, y) by squared pixel-tile distance, below 0xffffff. The
   index and side of the nearest thing are written whatever it is, but the
   result is true and (x, y) moves to it only when a unit was the nearest
   at some point of the search. */
static bool nearest_hostile(World *world, const Opponent *opponent, int *x, int *y, uint16_t *index, uint8_t *target_side)
{
    const Templates *templates = &world->data->templates;
    int scenery_type = templates->special_ids[SPECIAL_ID_SCENERY_TYPE];
    uint32_t best = NEAREST_HOSTILE_LIMIT;
    bool found = false;
    int found_x = 0, found_y = 0;
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (world->diplomacy[opponent->side][s] != 1) continue;
        Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
            const Building *building = &side_object(side, i)->as.building;
            const BuildingTemplate *template = &templates->buildings[building->template_index];
            if (building->state == BUILDING_STATE_DYING || template->kind == BUILDING_KIND_WALL || template->type_id == scenery_type) continue;
            int32_t dx = (*x & 0xff) - building_cell_x(building), dy = (*y & 0xff) - building_cell_y(building);
            uint32_t distance = (uint32_t)(dx * dx + dy * dy);
            if (distance >= best) continue;
            best = distance;
            *index = i;
            *target_side = (uint8_t)s;
            found_x = building_cell_x(building);
            found_y = building_cell_y(building);
        }
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            const Unit *unit = &side_object(side, i)->as.unit;
            if (unit->state == UNIT_STATE_DYING || templates->units[unit->template_index].special_kind == KIND_SANDWORM) continue;
            if (unit->flags & (UNIT_FLAGS_UNTARGETABLE | UNIT_HIDDEN)) continue;
            int32_t dx = (*x & 0xff) - unit_cell_x(unit), dy = (*y & 0xff) - unit_cell_y(unit);
            uint32_t distance = (uint32_t)(dx * dx + dy * dy);
            if (distance >= best) continue;
            best = distance;
            found = true;
            *index = i;
            *target_side = (uint8_t)s;
            found_x = unit_cell_x(unit);
            found_y = unit_cell_y(unit);
        }
    }
    if (found) {
        *x = (uint8_t)found_x;
        *y = (uint8_t)found_y;
    }
    return found;
}

/* RecalculateSideToAttack (0x403930): for every side, the score is the
   number of its buildings plus 3 x its units when it is another active
   side with diplomacy 1 (record bits tested as the original does: building
   byte +0x08 & 0x44, unit cargo byte +0x29 & 0x40), divided by the
   truncated distance between the two base boxes' centres x 0.0078125 when
   that is not zero, at least 1, then x (80 + rand % 40) / 100 (unsigned)
   and x 4 for a side without an active opponent record. The highest score
   above 0 wins; NO_SIDE when none. Every side, the own one included,
   draws its random number. */
static uint8_t recalculate_side_to_attack(World *world, const Opponent *opponent)
{
    int own_x1, own_y1, own_x2, own_y2;
    side_base_box(world, opponent->side, &own_x1, &own_y1, &own_x2, &own_y2);
    int own_cx = own_x1 + (own_x2 - own_x1) / 2, own_cy = own_y1 + (own_y2 - own_y1) / 2;
    int32_t best_score = 0;
    uint8_t best_side = NO_SIDE;
    for (int s = 0; s < SIDE_COUNT; s++) {
        const Side *side = &world->sides[s];
        int32_t score = 0;
        if (s != opponent->side && side->active && world->diplomacy[opponent->side][s] == 1) {
            score = side->lists[OBJECT_BUILDING].count;     /* building +0x08 holds nothing in the port */
            for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
                if (!(side_object_const(side, i)->as.unit.cargo & 0x40)) score += 3;
            }
        }
        if (score != 0) {
            int x1, y1, x2, y2;
            side_base_box(world, s, &x1, &y1, &x2, &y2);
            int dx = own_cx - (x1 + (x2 - x1) / 2), dy = own_cy - (y1 + (y2 - y1) / 2);
            uint32_t distance = (uint32_t)(int64_t)sqrt((double)(uint32_t)(dx * dx + dy * dy));
            if (distance > 0) score = ftol32((double)score / ((double)distance * (double)0.0078125f));
        }
        if (score <= 1) score = 1;
        uint32_t factor = 80 + rng_next(&world->rng) % 40;
        int32_t weighted = (int32_t)((factor * (uint32_t)score) / 100u);
        if (!world->opponents[s].active) weighted = (int32_t)((uint32_t)weighted << 2);
        if (weighted > best_score) {
            best_score = weighted;
            best_side = (uint8_t)s;
        }
    }
    return best_side;
}

/* GetBestSideToAttack (0x4038d0): the cached side (+0x02) is kept for 25
   calls (+0x18 counts down); it is chosen again when the count runs out,
   when there is none or when its diplomacy byte is no longer 1. */
static uint8_t best_side_to_attack(World *world, Opponent *opponent)
{
    uint8_t cached = opponent->cached_target_side;
    bool stale = cached != NO_SIDE && world->diplomacy[opponent->side][cached] != 1;
    if (opponent->cached_target_age != 0) opponent->cached_target_age--;
    if (opponent->cached_target_age == 0 || cached == NO_SIDE || stale) {
        opponent->cached_target_side = recalculate_side_to_attack(world, opponent);
        opponent->cached_target_age = 25;
    }
    return opponent->cached_target_side;
}

/* ---- groups ---- */

/* CreateSplinterGroup (0x403540): base-group units move into
   `destination` until their strength - weighted for the destination's
   current purpose - reaches `strength` spread by GroupSizeRandomPercentage
   (an unsigned comparison, so a negative spread takes every unit). Units
   moving to a tile (state 8), harvesters and carryalls stay. The
   destination becomes active and forming with the strength moved; true
   when that is not zero. */
static bool splinter_into(World *world, Opponent *opponent, int source, int destination, int32_t strength)
{
    uint32_t wanted = (uint32_t)spread_around(world, strength, opponent_param_u8(opponent, P_GROUP_SIZE_RANDOM));
    OpponentGroup *record = &opponent->groups[destination];
    Side *side = own_side(world, opponent);
    uint32_t moved = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && moved < wanted; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != source || unit->state == UNIT_STATE_MOVE_TO_TILE) continue;
        int kind = unit_template(world, unit)->special_kind;
        if (kind == KIND_HARVESTER || kind == KIND_CARRYALL) continue;
        unit->group = (uint8_t)destination;
        moved += (uint32_t)unit_strength(world, opponent, unit, record->purpose < OPPONENT_PURPOSES ? record->purpose : 0);
    }
    record->strength = (int32_t)moved;
    record->initial_strength = (int32_t)moved;
    record->passes = 0;
    record->active = true;
    record->stage = STAGE_FORMING;
    return record->strength != 0;
}

/* Group 0xff's record as CreateSplinterGroup addresses it: 255 * 0x2c
   bytes past the first group of the record, i.e. 0xe48 bytes into the
   next side's record (0x2c + 255 * 0x2c - 0x1db8). Its fields: */
enum {
    GROUP_255_IN_NEXT_RECORD = P_GROUP_RECORDS + NO_GROUP * GROUP_RECORD - OPPONENT_RECORD_SIZE,
    GROUP_255_STRENGTH = GROUP_255_IN_NEXT_RECORD + 0x0c,           /* +0xe54 */
    GROUP_255_INITIAL_STRENGTH = GROUP_255_IN_NEXT_RECORD + 0x10,   /* +0xe58 */
    GROUP_255_PASSES = GROUP_255_IN_NEXT_RECORD + 0x18,             /* +0xe60 */
    GROUP_255_PURPOSE = GROUP_255_IN_NEXT_RECORD + 0x1c,            /* +0xe64 */
    GROUP_255_STAGE = GROUP_255_IN_NEXT_RECORD + 0x1d,              /* +0xe65 */
    GROUP_255_ACTIVE = GROUP_255_IN_NEXT_RECORD + 0x26              /* +0xe6e */
};

/* ActivateAI 0x402091: FreePercentage (+0xf0d) of the guard
   group's strength is split off with CreateSplinterGroup(guard, 0xff, n)
   (0x4020cf): the random spread is drawn and the units move to "group
   0xff", no group, as the original does. Group 0xff lies past the 32
   groups, in the next side's opponent record (GROUP_255_* above): the
   split weighs the units with the purpose byte there (0x4035cf, read for
   every unit) and closes with the group's five writes there (0x403629..
   0x40363a), which land in that side's initial building records 138 to
   140 - reproduced (owner's decision 19, 2026-11-13). Side 7's group 0xff
   lies past the eight records, in the lens table gLensTable_4fbd78
   (entries 79 to 82); no shipped mission or skirmish gives side 7 a
   FreePercentage, and the port neither reads a purpose from there (0) nor
   writes it (docs/KNOWN-DIFFERENCES.md). */
static void release_free_percentage(World *world, Opponent *opponent, int guard)
{
    /* 0x4020a6: the byte zero-extended, a 32-bit product, signed / 100 */
    int32_t product = (int32_t)((uint32_t)opponent->groups[guard].strength * opponent_param_u8(opponent, P_FREE_PERCENTAGE));
    int32_t wanted = product / 100;
    if (wanted == 0) return;
    uint32_t target = (uint32_t)spread_around(world, wanted, opponent_param_u8(opponent, P_GROUP_SIZE_RANDOM));
    Opponent *next = opponent->side + 1 < SIDE_COUNT ? &world->opponents[opponent->side + 1] : NULL;
    int purpose = next != NULL ? record_byte(next, GROUP_255_PURPOSE) : 0;
    if (purpose >= OPPONENT_PURPOSES) purpose = 0;
    Side *side = own_side(world, opponent);
    uint32_t moved = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && moved < target; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != guard || unit->state == UNIT_STATE_MOVE_TO_TILE) continue;
        int kind = unit_template(world, unit)->special_kind;
        if (kind == KIND_HARVESTER || kind == KIND_CARRYALL) continue;
        unit->group = NO_GROUP;
        moved += (uint32_t)unit_strength(world, opponent, unit, purpose);
    }
    if (next == NULL) return;
    set_record_dword(next, GROUP_255_STRENGTH, moved);
    set_record_dword(next, GROUP_255_INITIAL_STRENGTH, moved);
    set_record_dword(next, GROUP_255_PASSES, 0);
    set_record_byte(next, GROUP_255_ACTIVE, 1);
    set_record_byte(next, GROUP_255_STAGE, STAGE_FORMING);
}

static void commence_operation(World *world, Opponent *opponent, int group);

/* SendGroupToPoint (0x404ea0): the group's units, attackers included, are
   marked anew and move to (x, y), which becomes the group's point. */
static void send_group_to_point(World *world, Opponent *opponent, int x, int y, int group)
{
    clear_marks(world, opponent);
    mark_group(world, opponent, group, true);
    opponent->groups[group].point_x = (uint8_t)x;
    opponent->groups[group].point_y = (uint8_t)y;
    queue_marked_order(world, opponent, ORDER_MOVE, x, y, 0, NO_OBJECT);
}

/* ReturnToBase (0x404e20): the group turns Returning (stage 1) with the
   base position as its point and no target; its units without an attack
   order are marked and CommenceOperation sends them home. */
static void return_to_base(World *world, Opponent *opponent, int group)
{
    int x, y;
    base_position(world, opponent, &x, &y);
    OpponentGroup *record = &opponent->groups[group];
    record->point_x = (uint8_t)x;
    record->point_y = (uint8_t)y;
    record->purpose = PURPOSE_RETURNING;
    record->stage = STAGE_AT_BASE;
    record->target_index = NO_OBJECT;
    clear_marks(world, opponent);
    mark_group(world, opponent, group, false);
    commence_operation(world, opponent, group);
}

/* 0x40a280: a group's target unit that flies, is carried, was consumed, is
   a sandworm or is dying is dropped (the stage stays). */
static void drop_unfit_unit_target(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    if (record->target_index == NO_OBJECT) return;
    const GameObject *target = object_of(world, record->target_side, record->target_index);
    if (target == NULL || target->kind != OBJECT_UNIT) return;
    const Unit *unit = &target->as.unit;
    if ((unit->flags & UNIT_FLAGS_UNTARGETABLE) || unit_template(world, unit)->special_kind == KIND_SANDWORM
        || unit->state == UNIT_STATE_DYING) {
        record->target_index = NO_OBJECT;
    }
}

/* The attack order for a group's target by its kind: a unit (0x441090) or
   a building (0x4411a0); any other record kind drops the target. */
static void attack_group_target(World *world, Opponent *opponent, OpponentGroup *record)
{
    const GameObject *target = object_of(world, record->target_side, record->target_index);
    if (target != NULL && target->kind == OBJECT_UNIT) {
        queue_marked_order(world, opponent, ORDER_ATTACK_UNIT, 0, 0, record->target_side, record->target_index);
    } else if (target != NULL && target->kind == OBJECT_BUILDING) {
        queue_marked_order(world, opponent, ORDER_ATTACK_BUILDING, 0, 0, record->target_side, record->target_index);
    } else {
        record->target_index = NO_OBJECT;
    }
}

/* CommenceOperation (0x406760), for the marked units:
   - AttackBuilding, strike and saboteur groups (5, 16, 18): in stage 7 or
     8 a move to the point, else an attack on the target building;
   - AttackUnit (6): the target is checked (0x40a280) and attacked;
   - Returning (10): the base position becomes the point and the group goes
     there (SendGroupToPoint, which marks the group anew);
   - Rampaging (14): the target is checked; without one the group's average
     position seeds GetNearestHostileThing, which also moves the point;
     the target is attacked by its kind. */
static void commence_operation(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    switch (record->purpose) {
    case PURPOSE_ATTACK_BUILDING:
    case PURPOSE_STRIKE:
    case PURPOSE_SABOTEUR:
        if (record->stage == STAGE_ADVANCING || record->stage == STAGE_WAYPOINT_REACHED) {
            queue_marked_order(world, opponent, ORDER_MOVE, record->point_x, record->point_y, 0, NO_OBJECT);
        } else if (record->target_index != NO_OBJECT) {
            queue_marked_order(world, opponent, ORDER_ATTACK_BUILDING, 0, 0, record->target_side, record->target_index);
        }
        break;
    case PURPOSE_ATTACK_UNIT:
        drop_unfit_unit_target(world, opponent, group);
        if (record->target_index != NO_OBJECT) {
            queue_marked_order(world, opponent, ORDER_ATTACK_UNIT, 0, 0, record->target_side, record->target_index);
        }
        break;
    case PURPOSE_RETURNING: {
        int x, y;
        base_position(world, opponent, &x, &y);
        record->point_x = (uint8_t)x;
        record->point_y = (uint8_t)y;
        send_group_to_point(world, opponent, record->point_x, record->point_y, group);
        break;
    }
    case PURPOSE_RAMPAGING:
        drop_unfit_unit_target(world, opponent, group);
        if (record->target_index == NO_OBJECT) {
            int x, y;
            group_average(world, opponent, group, &x, &y);
            nearest_hostile(world, opponent, &x, &y, &record->target_index, &record->target_side);
            record->point_x = (uint8_t)x;
            record->point_y = (uint8_t)y;
            if (record->target_index == NO_OBJECT) break;
        }
        attack_group_target(world, opponent, record);
        break;
    default:
        break;
    }
}

/* AttackObject (0x406af0): the unit takes the target as its own (+0x26 /
   +0x0c); for the marked units a building is attacked and the unit gets
   the opponent attack bit; a target unit in the air drops the unit's
   attacker index instead; with SquishInfantry a crushing unit closer than
   SquishRange (squared tiles) drives onto the target unit, else the unit
   is attacked. Targets outside the 8 sides and 1000 records are ignored. */
static void attack_object(World *world, Opponent *opponent, uint16_t unit_index, int target_side, uint16_t target_index)
{
    Unit *unit = &side_object(own_side(world, opponent), unit_index)->as.unit;
    unit->target_side = (uint8_t)target_side;
    unit->target_index = target_index;
    if ((uint8_t)target_side >= SIDE_COUNT || target_index >= SIDE_POOL_SIZE) return;
    GameObject *target = side_object(&world->sides[target_side], target_index);
    if (target->kind == OBJECT_BUILDING) {
        queue_marked_order(world, opponent, ORDER_ATTACK_BUILDING, 0, 0, target_side, target_index);
        unit->flags |= UNIT_OPPONENT_ATTACK_ORDER;
        return;
    }
    if (target->kind != OBJECT_UNIT) return;
    const Unit *victim = &target->as.unit;
    if (victim->flags & UNIT_AIR) {
        unit->attacker_index = NO_OBJECT;
        return;
    }
    if (opponent_param_u8(opponent, P_SQUISH_INFANTRY)
        && (uint32_t)unit_distance_squared(unit, victim) < (uint32_t)opponent_param_i32(opponent, P_SQUISH_RANGE)
        && unit_template(world, unit)->crusher) {
        queue_marked_order(world, opponent, ORDER_MOVE, unit_cell_x(victim), unit_cell_y(victim), 0, NO_OBJECT);
        return;
    }
    queue_marked_order(world, opponent, ORDER_ATTACK_UNIT, 0, 0, target_side, target_index);
}

/* AttackBestBuilding (0x4069c0) for a group seen at (x, y): side NO_SIDE
   sends it home. The best building of `target_side` (weight 1.0) becomes
   the target and its pixel tile the point; the group turns AttackBuilding
   (stage 2) and its units, attackers included, are marked and sent. With
   no building the group turns Rampaging and CommenceOperation runs for the
   units still marked. False only for NO_SIDE. */
static bool attack_best_building(World *world, Opponent *opponent, int group, int target_side, int x, int y)
{
    if ((uint8_t)target_side == NO_SIDE) {
        return_to_base(world, opponent, group);
        return false;
    }
    OpponentGroup *record = &opponent->groups[group];
    GameObject *building = (uint8_t)target_side < SIDE_COUNT ? best_building(world, opponent, target_side, x, y, 1.0f) : NULL;
    record->target_side = (uint8_t)target_side;
    if (building != NULL) {
        record->target_index = (uint16_t)(building - world->sides[target_side].pool);
        record->point_x = (uint8_t)building_cell_x(&building->as.building);
        record->point_y = (uint8_t)building_cell_y(&building->as.building);
        record->stage = STAGE_MOVING;
        record->idle_passes = 0;
        record->purpose = PURPOSE_ATTACK_BUILDING;
        clear_marks(world, opponent);
        mark_group(world, opponent, group, true);
        commence_operation(world, opponent, group);
        return true;
    }
    record->purpose = PURPOSE_RAMPAGING;
    record->budget = RAMPAGE_BUDGET;
    record->stage = STAGE_IDLE;
    record->active = true;
    record->passes = 0;
    record->target_index = NO_OBJECT;
    record->strength = group_strength_for(world, opponent, group, PURPOSE_RAMPAGING);
    commence_operation(world, opponent, group);
    return true;
}

/* AttackBestUnit (0x407450), the unit counterpart for AttackUnit groups:
   GetBestUnit picks the target; without one the group goes home. */
static bool attack_best_unit(World *world, Opponent *opponent, int group, int target_side, int x, int y)
{
    if ((uint8_t)target_side == NO_SIDE || (uint8_t)target_side >= SIDE_COUNT) {
        return_to_base(world, opponent, group);
        return false;
    }
    GameObject *unit = best_unit(world, opponent, target_side, x, y);
    if (unit == NULL) {
        return_to_base(world, opponent, group);
        return false;
    }
    OpponentGroup *record = &opponent->groups[group];
    record->target_index = (uint16_t)(unit - world->sides[target_side].pool);
    record->target_side = (uint8_t)target_side;
    record->point_x = (uint8_t)(unit->as.unit.x / 65536 / 32);
    record->point_y = (uint8_t)(unit->as.unit.y / 65536 / 32);
    record->stage = STAGE_MOVING;
    record->idle_passes = 0;
    record->purpose = PURPOSE_ATTACK_UNIT;
    clear_marks(world, opponent);
    mark_group(world, opponent, group, true);
    commence_operation(world, opponent, group);
    return true;
}

/* MoraleCheck (0x404f00): the losses since the group formed, from its
   stored strength, stay within Morale[purpose] + MoraleModifier percent of
   the initial strength. */
static bool morale_holds(const Opponent *opponent, int group)
{
    const OpponentGroup *record = &opponent->groups[group];
    /* both bytes zero-extended, the product taken as 32 bits and
       divided signed by 100; the loss is compared signed */
    uint32_t morale = (uint32_t)opponent_param_u8(opponent, P_MORALE + record->purpose)
                    + opponent_param_u8(opponent, P_MORALE_MODIFIER);
    int32_t allowed = (int32_t)(morale * (uint32_t)record->initial_strength) / 100;
    return (int32_t)((uint32_t)record->initial_strength - (uint32_t)record->strength) <= allowed;
}

/* GroupStable (0x404d00): no unit of the group has moved within the last
   10 counts of +0x2c. */
static bool group_stable(World *world, const Opponent *opponent, int group)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == group && unit->ticks_stationary < 10) return false;
    }
    return true;
}

/* GroupNearTarget (0x404fc0): the group is stable, or every unit is within
   `radius` tiles (squared, by its (x / 65536) / 32 tile) of the point. */
static bool group_near_target(World *world, const Opponent *opponent, int group, int radius)
{
    if (group_stable(world, opponent, group)) return true;
    Side *side = own_side(world, opponent);
    const OpponentGroup *record = &opponent->groups[group];
    uint32_t limit = (uint32_t)(radius * radius);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != group) continue;
        int32_t dx = unit->x / 65536 / 32 - record->point_x, dy = unit->y / 65536 / 32 - record->point_y;
        if ((uint32_t)(dx * dx + dy * dy) > limit) return false;
    }
    return true;
}

/* UnitRecentlyInAction (0x404da0): not dying and hit within 12 counts, or
   fired within 3 x (rate of fire >> 4) counts. */
static bool unit_in_action(const World *world, const Unit *unit)
{
    if (unit->state == UNIT_STATE_DYING) return false;
    if (unit->ticks_since_hit < RECENTLY_HIT_TICKS) return true;
    return (int)unit->ticks_since_shot < 3 * (unit_template(world, unit)->rate_of_fire >> 4);
}

/* UnitRecentlyHit (0x404df0). */
static bool unit_recently_hit(const Unit *unit)
{
    return unit->state != UNIT_STATE_DYING && unit->ticks_since_hit < RECENTLY_HIT_TICKS;
}

/* RecentlyInAction (0x404d50): some unit of the group is. */
static bool group_in_action(World *world, const Opponent *opponent, int group)
{
    Side *side = own_side(world, opponent);
    bool any = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == group && unit_in_action(world, unit)) any = true;
    }
    return any;
}

/* FindMostAppropriateTarget (0x406c20): over the other units of the group
   that are in action, within 0xfff squared tiles and whose own target is
   not a hidden unit: their attacker when it is set, its side has a
   non-zero diplomacy byte and it is neither a sandworm nor an untargetable
   unit; else their target under the same tests - the diplomacy byte still
   of the attacker's side (0x406d73). The last match wins; NO_OBJECT for none. */
static void most_appropriate_target(World *world, const Opponent *opponent, uint16_t unit_index, uint16_t *index, uint8_t *target_side)
{
    Side *side = own_side(world, opponent);
    const Unit *unit = &side_object(side, unit_index)->as.unit;
    *index = NO_OBJECT;
    *target_side = NO_SIDE;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *other = &side_object(side, i)->as.unit;
        if (i == unit_index || other->group != unit->group || !unit_in_action(world, other)) continue;
        int32_t distance = unit_distance_squared(unit, other);
        if (other->target_index != NO_OBJECT) {
            const GameObject *target = object_of(world, other->target_side, other->target_index);
            if (target != NULL && target->kind == OBJECT_UNIT && (target->as.unit.flags & UNIT_HIDDEN)) continue;
        }
        if ((uint32_t)distance >= FAR_FROM_COMRADE) continue;
        bool attacker_hostile = other->attacker_side < SIDE_COUNT && world->diplomacy[opponent->side][other->attacker_side] != 0;
        if (other->attacker_index != NO_OBJECT && attacker_hostile && !is_sandworm(world, other->attacker_side, other->attacker_index)
            && !is_untargetable_unit(world, other->attacker_side, other->attacker_index)) {
            *index = other->attacker_index;
            *target_side = other->attacker_side;
        } else if (other->target_index != NO_OBJECT && attacker_hostile && !is_sandworm(world, other->target_side, other->target_index)
                   && !is_untargetable_unit(world, other->target_side, other->target_index)) {
            *index = other->target_index;
            *target_side = other->target_side;
        }
    }
}

/* ---- DoStopStartStuff (0x406150, spec 9.4) ---- */

/* The range dword an unarmed unit reads (0x40620a): the primary weapon
   byte 0xff is sign-extended, so the bullet table 0x77abc0 is read at
   index -1, whose range dword is 0x77aba4, the fourth MiscIcon image
   pointer - a heap address. The differential test rig records it in every
   original dump (chunk "unarmed_range"); its first runs held 0x027876e2,
   and the owner's decision 20 (2026-11-13) fixes the port's range to that
   value, so the 32-bit arithmetic below gives the reach 0x13c3b7 and the
   wrapped square 0xa2ca4cd1 and an unarmed unit keeps its chase as there.
   Later runs held other addresses (0x02b876e2, 0x033876e2, 0x0348586a at
   8 bits: the heap layout follows the run's set-up); their squares are
   just as far above any map distance, so the chase is the same. */
#define UNARMED_RANGE_DWORD 0x027876e2u

/* The squared range of a unit's longer weapon in tiles, (bullet range >>
   5)^2 of the primary or a longer secondary (0x406204..0x406249), squared
   in 32 bits (0x406249). */
static uint32_t weapon_reach(const World *world, const Unit *unit, uint32_t *reach)
{
    const Templates *templates = &world->data->templates;
    const UnitTemplate *template = unit_template(world, unit);
    uint32_t range = template->primary_weapon != 0xff ? (uint32_t)templates->bullets[template->primary_weapon].range >> 5
                                                       : UNARMED_RANGE_DWORD >> 5;
    if (template->secondary_weapon != 0xff) {
        uint32_t secondary = (uint32_t)templates->bullets[template->secondary_weapon].range >> 5;
        if (secondary > range) range = secondary;
    }
    *reach = range;
    return range * range;   /* imul: the low 32 bits */
}

/* Step 1: a unit with an opponent attack order on a unit target that is
   out of weapon range by more than IgnoreDistance (0x6b13bc) forgets the
   order and its attacker and is sent again by CommenceOperation; a target
   index of none just clears the order bit. */
static void drop_far_target(World *world, Opponent *opponent, int group, uint16_t index)
{
    Unit *unit = &side_object(own_side(world, opponent), index)->as.unit;
    if (unit->target_index == NO_OBJECT) {
        unit->flags &= ~(uint32_t)UNIT_OPPONENT_ATTACK_ORDER;
        return;
    }
    const GameObject *target = object_of(world, unit->target_side, unit->target_index);
    if (target == NULL || target->kind != OBJECT_UNIT) return;
    uint32_t distance = (uint32_t)unit_distance_squared(unit, &target->as.unit);
    uint32_t reach;
    uint32_t reach_squared = weapon_reach(world, unit, &reach);
    if (distance <= reach_squared || distance - reach <= (uint32_t)world->data->vars.ignore_distance) return;
    unit->flags &= ~(uint32_t)UNIT_OPPONENT_ATTACK_ORDER;
    unit->attacker_index = NO_OBJECT;
    unit->attacker_side = NO_SIDE;
    if (unit->state == UNIT_STATE_DYING) return;
    unit->selected = 1;
    commence_operation(world, opponent, group);
    unit->selected = 0;
}

/* Step 2: a recently hit unit reacts to a hostile (diplomacy not 0)
   attacker unless it hunts (state 3) or has the attack bit: an unarmed
   unit standing idle drives to the free cell 0x486510 finds next to it,
   an armed one attacks the attacker unless that is an untargetable unit.
   True when the unit counts as having reacted. */
static bool react_to_hit(World *world, Opponent *opponent, uint16_t index)
{
    Unit *unit = &side_object(own_side(world, opponent), index)->as.unit;
    if (unit->attacker_side >= SIDE_COUNT || world->diplomacy[opponent->side][unit->attacker_side] == 0) return false;
    if (unit->state == UNIT_STATE_HUNT || unit->attacker_index == NO_OBJECT || (unit->flags & UNIT_OPPONENT_ATTACK_ORDER)) {
        return false;
    }
    if (!unit_armed(world, unit)) {
        clear_marks(world, opponent);
        mark_unit(world, opponent, index);
        if (unit->state != UNIT_STATE_IDLE) return true;
        int x = (uint8_t)unit_cell_x(unit), y = (uint8_t)unit_cell_y(unit);
        delivery_landing_cell(world, opponent->side, &x, &y);    /* the result is not asked */
        queue_marked_order(world, opponent, ORDER_MOVE, x, y, 0, NO_OBJECT);
        return true;
    }
    if (is_untargetable_unit(world, unit->attacker_side, unit->attacker_index)) return true;
    clear_marks(world, opponent);
    mark_unit(world, opponent, index);
    attack_object(world, opponent, index, unit->attacker_side, unit->attacker_index);
    unit->flags |= UNIT_OPPONENT_ATTACK_ORDER;
    return true;
}

/* Step 4 (0x406584): once every 256 ticks per unit (bits 5..7 of the tick
   against the low 3 bits of its index) a unit without a target probes the
   special cells (crates, blooms) in the 11 x 11 cells around it; probing
   takes the entry (0x436660) and the unit is sent to every probed cell
   that held no bloom of stage 7 to 11. */
static void wander_to_specials(World *world, Opponent *opponent, uint16_t index)
{
    if (((world->ticks >> 5) & 7) != (index & 7u)) return;
    const Unit *unit = &side_object(own_side(world, opponent), index)->as.unit;
    int low_x = unit->tile_x - 5 < 0 ? 0 : unit->tile_x - 5;
    int high_x = unit->tile_x + 6 < world->map.width - 1 ? unit->tile_x + 6 : world->map.width - 1;
    int low_y = unit->tile_y - 5 < 0 ? 0 : unit->tile_y - 5;
    int high_y = unit->tile_y + 6 < world->map.height - 1 ? unit->tile_y + 6 : world->map.height - 1;
    for (int y = low_y; y < high_y; y++) {
        for (int x = low_x; x < high_x; x++) {
            if (!(world->map.cells[y * world->map.width + x].flags & CELL_SPECIAL)) continue;
            int stage = specials_take_at(world, x, y);
            if (stage >= BLOOM_FIRST_STAGE && stage <= 11) continue;
            clear_marks(world, opponent);
            mark_unit(world, opponent, index);
            queue_marked_order(world, opponent, ORDER_MOVE, x, y, 0, NO_OBJECT);
        }
    }
}

/* Step 3 for a unit that has stood and held fire for more than 10 counts:
   one whose attack bit is set but is no longer in action is released and
   counted jobless; otherwise (with `retarget`) 7 of 8 units - all but the
   one whose index matches the roll modulo `divisor` - take a comrade's
   target (FindMostAppropriateTarget) unless that is an untargetable unit.
   Step 4 follows when no target was found or none is held. Returns 1 when
   the unit was released, else whether it got a target. */
static bool idle_unit_step(World *world, Opponent *opponent, uint16_t index, int divisor, bool retarget, int *jobless)
{
    Unit *unit = &side_object(own_side(world, opponent), index)->as.unit;
    uint16_t target = unit->target_index;
    bool handled = false;
    if ((unit->flags & UNIT_OPPONENT_ATTACK_ORDER) && !unit_in_action(world, unit) && unit->ticks_stationary > 10) {
        unit->flags &= ~(uint32_t)UNIT_OPPONENT_ATTACK_ORDER;
        (*jobless)++;
        clear_marks(world, opponent);
        mark_unit(world, opponent, index);
        handled = true;
    } else if (retarget) {
        uint32_t roll = rng_next(&world->rng) % (uint32_t)divisor;
        if (roll != (uint32_t)(index % divisor)) {
            uint8_t target_side;
            most_appropriate_target(world, opponent, index, &target, &target_side);
            if (target != NO_OBJECT && !is_untargetable_unit(world, target_side, target)) {
                clear_marks(world, opponent);
                mark_unit(world, opponent, index);
                attack_object(world, opponent, index, target_side, target);
                unit->flags |= UNIT_OPPONENT_ATTACK_ORDER;
                handled = true;
            }
        }
    }
    if (target == NO_OBJECT) wander_to_specials(world, opponent, index);
    return handled;
}

/* DoStopStartStuff (0x406150): the marks are cleared, then for each unit of
   the group steps 1 to 4 above; units left without a job are marked (the
   marks of earlier units are lost whenever a later step clears them) and
   CommenceOperation sends the marked ones when any unit was jobless. True
   when some unit reacted to a hit (step 2). */
static bool stop_start_stuff(World *world, Opponent *opponent, int group, int divisor, bool retarget)
{
    Side *side = own_side(world, opponent);
    bool reacted = false;
    int jobless = 0;
    clear_marks(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != group) continue;
        if (unit->flags & UNIT_OPPONENT_ATTACK_ORDER) drop_far_target(world, opponent, group, i);
        if (!(unit->flags & UNIT_OPPONENT_ATTACK_ORDER) && unit_recently_hit(unit)) {
            if (react_to_hit(world, opponent, i)) reacted = true;
            continue;
        }
        if (unit->ticks_stationary <= 10 || unit->ticks_since_shot <= 10) continue;
        if (!idle_unit_step(world, opponent, i, divisor, retarget, &jobless)) {
            mark_unit(world, opponent, i);
            jobless++;
        }
    }
    if (jobless > 0) commence_operation(world, opponent, group);
    return reacted;
}

/* ---- defend areas (spec 9.3, 9.5) ---- */

static int area_offset(int area)
{
    return P_DEFEND_AREAS + area * AREA_RECORD;
}

static int area_byte(const Opponent *opponent, int area, int field)
{
    return opponent->params[area_offset(area) + field];
}

/* GetDefendGroupId (0x408d10): the last active DefendArea group (purpose
   15) of `area`, NO_GROUP for none. */
static uint8_t defend_group_of_area(const Opponent *opponent, int area)
{
    uint8_t found = NO_GROUP;
    for (int g = 0; g < OPPONENT_GROUPS; g++) {
        const OpponentGroup *record = &opponent->groups[g];
        if (record->active && record->purpose == PURPOSE_DEFEND_AREA && record->defend_area == (uint8_t)area) found = (uint8_t)g;
    }
    return found;
}

/* SendNearestUnit (0x409e40): of the group's units, the first infantry
   unit found, or among units of the kind held so far the idle (state 2)
   one nearest to (x, y) below 0xfffff squared tiles, is marked alone and
   moves to (x, y). True when one was sent. */
static bool send_nearest_unit(World *world, Opponent *opponent, int group, int x, int y)
{
    Side *side = own_side(world, opponent);
    uint16_t chosen = NO_OBJECT;
    uint32_t best = NEAREST_UNIT_LIMIT;
    uint8_t chosen_infantry = 0;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != group) continue;
        uint8_t infantry = unit_template(world, unit)->infantry;
        uint32_t distance = (uint32_t)unit_tile_distance_squared(unit, x, y);
        bool nearer = distance < best && unit->state == UNIT_STATE_IDLE && infantry == chosen_infantry;
        if (!nearer && !(infantry && !chosen_infantry)) continue;
        chosen = i;
        chosen_infantry = infantry;
        best = distance;
    }
    if (chosen == NO_OBJECT) return false;
    clear_marks(world, opponent);
    mark_unit(world, opponent, chosen);
    queue_marked_order(world, opponent, ORDER_MOVE, x, y, 0, NO_OBJECT);
    return true;
}

/* SendSomeUnitsToAttackBuilding (0x409f20): each unit of the group is
   marked with probability `percent` + 1 in 100 (rand % 100 <= percent) and
   the marked units attack the building. True when any was marked. */
static bool send_some_units_to_attack_building(World *world, Opponent *opponent, int group, int target_side,
                                               uint16_t target_index, int percent)
{
    Side *side = own_side(world, opponent);
    int marked = 0;
    clear_marks(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        if (side_object(side, i)->as.unit.group != group) continue;
        if ((uint32_t)rng_next(&world->rng) % 100u > (uint32_t)percent) continue;
        mark_unit(world, opponent, i);
        marked++;
    }
    if (marked == 0) return false;
    queue_marked_order(world, opponent, ORDER_ATTACK_BUILDING, 0, 0, target_side, target_index);
    return true;
}

/* The idle spread of a DefendArea group (0x40461d): every idle or hunting
   unit of the group that stands outside the side's base box or on sand, or
   has stood for more than 200 counts, or wins a 1-in-128 roll, moves to a
   random cell of the area that is unoccupied (0x103f8 clear) and drivable.
   With record byte +0x0b set a cell is also refused by the original's
   test against the pending building's box (0x404778): inside its columns
   at or below its top row, or in any column at or above its bottom row,
   so every cell above the bottom row is refused. An area of zero width
   divides by zero in the original; no unit moves here. */
static void spread_defend_units(World *world, Opponent *opponent, int group, int area)
{
    Side *side = own_side(world, opponent);
    int bx1, by1, bx2, by2;
    base_box(world, opponent, &bx1, &by1, &bx2, &by2);
    int x1 = area_byte(opponent, area, AREA_X1), x2 = area_byte(opponent, area, AREA_X2);
    int y1 = area_byte(opponent, area, AREA_Y1), y2 = area_byte(opponent, area, AREA_Y2);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        bool inside = unit->tile_x <= bx2 && unit->tile_x >= bx1 && unit->tile_y <= by2 && unit->tile_y >= by1
                   && !(world->map.cells[unit->tile_y * world->map.width + unit->tile_x].flags & CELL_SAND);
        if (unit->group != group || (unit->state != UNIT_STATE_IDLE && unit->state != UNIT_STATE_HUNT)) continue;
        bool moves = (rng_next(&world->rng) & 0x7f) == 0 || unit->ticks_stationary > 200 || !inside;
        if (!moves || x2 == x1) continue;
        int x = (int)((uint32_t)rng_next(&world->rng) % (uint32_t)(x2 - x1) + (uint32_t)x1);
        int y = (int)((uint32_t)rng_next(&world->rng) % (uint32_t)(y2 - y1) + (uint32_t)y1);
        /* a reversed area reads off the map in the original; nothing moves here */
        if (x < 0 || y < 0 || x >= world->map.width || y >= world->map.height) continue;
        uint32_t flags = world->map.cells[y * world->map.width + x].flags;
        if ((flags & (CELL_SAND | 0x3f8u)) || !(flags & CELL_DRIVE_ON)) continue;
        if (opponent_param_u8(opponent, P_SPREAD_AVOIDS_BOX)) {
            /* 0x404778..0x404796, signed: inside the columns and at or below
               the top row, or else (any column) at or above the bottom row */
            bool refused = (x >= opponent->box_x1 && x <= opponent->box_x2 && y >= opponent->box_y1) || y <= opponent->box_y2;
            if (refused) continue;
        }
        clear_marks(world, opponent);
        mark_unit(world, opponent, i);
        queue_marked_order(world, opponent, ORDER_MOVE, x, y, 0, NO_OBJECT);
    }
}

/* The intruder scan of a DefendArea group (0x404965): the area grown by 4
   cells (clipped to the map) is scanned four times over. A cell held by a
   unit of a side with diplomacy 1 that is not hidden marks a hostile and
   calls SendNearestUnit 6 times for a saboteur or a deviator, else 2;
   each unit sent while this is the base area bumps the attack timer on a
   tick that is a multiple of 16. A hostile real building (not scenery, not
   a wall) gets SendSomeUnitsToAttackBuilding at 40 % and ends the pass:
   true then. */
static bool scan_defend_area(World *world, Opponent *opponent, int group, int area, bool *hostile_seen)
{
    const Templates *templates = &world->data->templates;
    int x1 = area_byte(opponent, area, AREA_X1) - 4, x2 = area_byte(opponent, area, AREA_X2) + 4;
    int y1 = area_byte(opponent, area, AREA_Y1) - 4, y2 = area_byte(opponent, area, AREA_Y2) + 4;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > world->map.width - 1) x2 = world->map.width - 1;
    if (y2 > world->map.height - 1) y2 = world->map.height - 1;
    bool base_area = opponent_param_u8(opponent, P_DEFEND_AREA_FLAG) && area == (int8_t)opponent->params[P_BASE_AREA];
    for (int pass = 0; pass < 4; pass++) {
        for (int y = y1; y < y2; y++) {
            for (int x = x1; x < x2; x++) {
                uint32_t flags = world->map.cells[y * world->map.width + x].flags;
                int owner = (int)(flags & CELL_OCCUPANT_SIDE_MASK);
                if (world->diplomacy[opponent->side][owner] != 1) continue;
                if (flags & CELL_ANY_OCCUPANT) {
                    /* 0x404a7a..0x404a8c: UnitOnTile at the cell's top-left pixel, cloaked units included */
                    int intruder_side = 0;
                    GameObject *intruder = combat_unit_on_tile(world, x << 5, y << 5, false, &intruder_side);
                    if (intruder == NULL || (intruder->as.unit.flags & UNIT_HIDDEN)) continue;
                    *hostile_seen = true;
                    int kind = templates->units[intruder->as.unit.template_index].special_kind;
                    int calls = kind == KIND_SABOTEUR ? 6 : kind == KIND_ENGINEER ? 4 : kind == KIND_DEVIATOR ? 6 : 2;
                    for (int c = 0; c < calls; c++) {
                        if (send_nearest_unit(world, opponent, group, x, y) && base_area && (world->ticks & 0xf) == 0) {
                            opponent->attack_timer++;
                        }
                    }
                } else if (flags & CELL_BUILDING) {
                    int building_side = 0;
                    GameObject *building = building_on_cell(world, x, y, &building_side);
                    if (building == NULL || (building->as.building.flags & BUILDING_SCENERY)) continue;
                    if (templates->buildings[building->as.building.template_index].kind == BUILDING_KIND_WALL) continue;
                    send_some_units_to_attack_building(world, opponent, group, building_side,
                                                       (uint16_t)(building - world->sides[building_side].pool), 40);
                    return true;
                }
            }
        }
    }
    return false;
}

/* After the spread or the scan (0x4047d9): with DefendArea on, the base
   area's group sets the emergency flag from what it saw; every 256 ticks
   it claims the defend group slot (+0x1d07) if free, takes the side's base
   box as the area and resets the required strength to sqrt(area) x
   GuardGroupSize (0 without buildings). */
static void refresh_base_area(World *world, Opponent *opponent, int group, int area, bool hostile_seen)
{
    if (!opponent_param_u8(opponent, P_DEFEND_AREA_FLAG) || area != (int8_t)opponent->params[P_BASE_AREA]) return;
    opponent->emergency = hostile_seen;
    if ((world->ticks & 0xe0) != 0) return;
    if (opponent->defend_group == NO_GROUP) opponent->defend_group = (uint8_t)group;
    int x1, y1, x2, y2;
    base_box(world, opponent, &x1, &y1, &x2, &y2);
    uint8_t *record = opponent->params + area_offset(area);
    record[AREA_Y1] = (uint8_t)y1;
    record[AREA_Y2] = (uint8_t)y2;
    record[AREA_X1] = (uint8_t)x1;
    record[AREA_X2] = (uint8_t)x2;
    if (side_first(own_side(world, opponent), OBJECT_BUILDING) == NO_OBJECT) {
        put_i32(opponent, area_offset(area) + AREA_STRENGTH, 0);
        return;
    }
    int32_t cells = (record[AREA_Y2] - record[AREA_Y1]) * (record[AREA_X2] - record[AREA_X1]);
    double required = sqrt((double)cells) * (double)(uint32_t)opponent_param_i32(opponent, P_GUARD_GROUP_SIZE);
    put_i32(opponent, area_offset(area) + AREA_STRENGTH, ftol32(required));
}

/* MonitorGroups, DefendArea purpose (0x4045b4), only while the record's
   sidebar flag (+0x19ec) is set: DoStopStartStuff, then - unless a unit is
   in action or a coin comes up 1 or the area has no height - the idle
   spread, else the intruder scan; then the base-area bookkeeping. */
static void monitor_defend_area(World *world, Opponent *opponent, int group)
{
    if (!opponent->has_sidebar) return;
    int area = opponent->groups[group].defend_area;
    stop_start_stuff(world, opponent, group, 8, true);
    bool hostile_seen = false;
    bool spread = !group_in_action(world, opponent, group) && (rng_next(&world->rng) & 1) == 0
               && area_byte(opponent, area, AREA_Y2) != area_byte(opponent, area, AREA_Y1);
    if (spread) {
        spread_defend_units(world, opponent, group, area);
    } else if (scan_defend_area(world, opponent, group, area, &hostile_seen)) {
        return;
    }
    refresh_base_area(world, opponent, group, area, hostile_seen);
}

/* DoDefendChecks (0x407f80), unless berserk: each defend area on its
   period gets a DefendArea group. Without one, 20 % of the required
   strength splits off the base group into a new group sent to the area
   centre; with a weaker one, the missing strength (at most 20 % of the
   required) splits off, walks there and merges into it. A split that moved
   nothing frees the new group. A zero period divides by zero in the
   original; such an area is skipped here. */
static void do_defend_checks(World *world, Opponent *opponent)
{
    if (opponent_param_u8(opponent, P_BESERK) != 0) return;
    for (int area = 0; area < opponent_param_u8(opponent, P_DEFEND_AREA_COUNT); area++) {
        uint32_t period = (uint32_t)opponent_param_i32(opponent, area_offset(area) + AREA_PERIOD);
        if (period == 0 || world->ticks % period != 0) continue;
        int32_t required = opponent_param_i32(opponent, area_offset(area) + AREA_STRENGTH);
        uint8_t existing = defend_group_of_area(opponent, area);
        int32_t wanted = required * 20 / 100;
        if (existing != NO_GROUP) {
            int32_t missing = required - opponent->groups[existing].strength;
            if (opponent->groups[existing].strength >= required) continue;
            if (missing >= wanted) missing = wanted;
            wanted = missing;
        }
        int group = free_group(opponent);
        if (group < 0) continue;
        splinter_into(world, opponent, opponent->base_group, group, wanted);
        OpponentGroup *record = &opponent->groups[group];
        if (record->strength == 0) {
            record->active = false;
            continue;
        }
        if (existing == NO_GROUP) clear_marks(world, opponent);
        mark_group(world, opponent, group, false);
        int x1 = area_byte(opponent, area, AREA_X1), x2 = area_byte(opponent, area, AREA_X2);
        int y1 = area_byte(opponent, area, AREA_Y1), y2 = area_byte(opponent, area, AREA_Y2);
        send_group_to_point(world, opponent, (uint8_t)(x1 + (x2 - x1) / 2), (uint8_t)(y1 + (y2 - y1) / 2), group);
        if (existing == NO_GROUP) {
            record->purpose = PURPOSE_DEFEND_AREA;
            record->defend_area = (uint8_t)area;
            record->target_index = NO_OBJECT;
        } else {
            Side *side = own_side(world, opponent);
            for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
                if (side_object(side, i)->as.unit.group == group) side_object(side, i)->as.unit.group = existing;
            }
            record->active = false;
        }
    }
}

/* ---- DoRepairUnits (0x405130) ---- */

/* CanSpendCash (0x4053a0): the side's credits above CashStash[job]
   (clamped at 0) exceed `amount`. */
static bool can_spend_cash(World *world, const Opponent *opponent, int job, uint32_t amount)
{
    const Side *side = own_side(world, opponent);
    int32_t spare = side->cash - opponent_param_i32(opponent, P_CASH_STASH + job * 4) + side->spice;
    if (spare <= 0) spare = 0;
    return (uint32_t)spare > amount;
}

/* DoRepairUnits (0x405130), every UnitRepairTicks calls while no Repair
   group exists: up to MaxRepairsPerPass (+0x1d08) damaged vehicles of the
   base or guard group - below UnitRepairValue of their hit points, not hit
   or firing for more than 12 counts, idle (or hunting with
   RepairGuardingUnits) - whose half price per hit point CanSpendCash
   allows join the first free group, which becomes a Repair group and gets
   the repair order (33) without a pad. */
static void do_repair_units(World *world, Opponent *opponent)
{
    if ((uint32_t)++opponent->repair_pass_counter < (uint32_t)opponent_param_i32(opponent, P_UNIT_REPAIR_TICKS)) return;
    opponent->repair_pass_counter = 0;
    for (int g = 0; g < OPPONENT_GROUPS; g++) {
        if (opponent->groups[g].active && opponent->groups[g].purpose == PURPOSE_REPAIR) return;
    }
    Side *side = own_side(world, opponent);
    int repairs = 0, group = -1;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != opponent->base_group && unit->group != opponent->guard_group) continue;
        if (unit->ticks_since_hit <= RECENTLY_HIT_TICKS || unit->ticks_since_shot <= RECENTLY_HIT_TICKS) continue;
        const UnitTemplate *template = unit_template(world, unit);
        float value = opponent_param_f32(opponent, P_UNIT_REPAIR_VALUE + unit->template_index * 4);
        int32_t threshold = ftol32((double)(uint32_t)template->hit_points * (double)value);
        if (!(unit->hit_points < threshold)) continue;
        bool idle = unit->state == UNIT_STATE_IDLE || (opponent_param_u8(opponent, P_REPAIR_GUARDING_UNITS) && unit->state == UNIT_STATE_HUNT);
        if (!idle || repairs >= opponent_param_u8(opponent, P_MAX_REPAIRS_PER_PASS) || template->infantry) continue;
        group = free_group(opponent);
        if (group < 0) continue;
        uint32_t price = (uint32_t)production_unit_cost(world, side, unit->template_index) / (uint32_t)template->hit_points / 2;
        if (!can_spend_cash(world, opponent, JOB_REPAIR_UNITS, price)) continue;
        repairs++;
        unit->group = (uint8_t)group;
    }
    if (repairs == 0 || group < 0) return;
    OpponentGroup *record = &opponent->groups[group];
    record->active = true;
    record->purpose = PURPOSE_REPAIR;
    record->strength = group_strength_for(world, opponent, group, PURPOSE_REPAIR);
    record->target_index = NO_OBJECT;
    clear_marks(world, opponent);
    mark_group(world, opponent, group, true);
    queue_marked_order(world, opponent, ORDER_REPAIR_UNIT, 0, 0, opponent->side, NO_OBJECT);
}

/* ---- MonitorGroups (0x403b50) ---- */

/* GetPercentage (0x4050b0): `percent` of the group's stored strength, or
   of MaxBaseStrength when record byte +0x1d20 is set. */
static int32_t strength_share(const Opponent *opponent, int group, int percent)
{
    if (opponent_param_u8(opponent, P_USE_MAX_BASE_STRENGTH)) {
        return (int32_t)((uint32_t)opponent_param_i32(opponent, P_MAX_BASE_STRENGTH) * (uint32_t)percent / 100u);
    }
    /* 0x4050ee: imul, then a signed division by 100 */
    return (int32_t)((uint32_t)opponent->groups[group].strength * (uint32_t)percent) / 100;
}

/* Every 16 ticks (the group of the tick is 0): groups without units, dying
   ones counted, are freed - not the base group and not the defend group
   (+0x1d07) - and a group larger than its purpose allows splits half of
   its strength (GetPercentage 50) into the first free group, which then
   becomes a copy of its record and is sent by CommenceOperation. */
static void monitor_group_sizes(World *world, Opponent *opponent)
{
    uint32_t count[OPPONENT_GROUPS] = {0};
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        uint8_t group = side_object(side, i)->as.unit.group;
        if (group < OPPONENT_GROUPS) count[group]++;
    }
    for (int g = 0; g < OPPONENT_GROUPS; g++) {
        OpponentGroup *record = &opponent->groups[g];
        if (count[g] == 0 && record->active && g != opponent->base_group && g != opponent->defend_group) record->active = false;
    }
    for (int g = 0; g < OPPONENT_GROUPS; g++) {
        uint8_t purpose = opponent->groups[g].purpose;
        if (purpose >= OPPONENT_PURPOSES || count[g] <= MAX_GROUP_UNITS[purpose]) continue;
        int clone = free_group(opponent);
        if (clone < 0) continue;
        splinter_into(world, opponent, g, clone, strength_share(opponent, g, 50));
        opponent->groups[clone] = opponent->groups[g];
        commence_operation(world, opponent, clone);
    }
}

/* Every call, for every active group: the target unit of the group of the
   tick is checked (0x40a280, once per active group); a target whose side's
   diplomacy byte is not 1 or that is dying is dropped and the group goes
   idle (stage 4); a target record that is neither unit nor building only
   loses its index. */
static void check_group_targets(World *world, Opponent *opponent, int tick_group)
{
    for (int g = 0; g < OPPONENT_GROUPS; g++) {
        OpponentGroup *record = &opponent->groups[g];
        if (!record->active) continue;
        drop_unfit_unit_target(world, opponent, tick_group);
        if (record->target_index == NO_OBJECT) continue;
        if (record->target_side >= SIDE_COUNT || world->diplomacy[opponent->side][record->target_side] != 1) {
            record->stage = STAGE_IDLE;
            record->target_index = NO_OBJECT;
            continue;
        }
        if (record->target_side == opponent->side) continue;
        const GameObject *target = object_of(world, record->target_side, record->target_index);
        if (target == NULL) {
            record->target_index = NO_OBJECT;
            continue;
        }
        if (target->kind == OBJECT_UNIT) {
            if (target->as.unit.state != UNIT_STATE_DYING) continue;
            record->stage = STAGE_IDLE;
        } else if (target->kind == OBJECT_BUILDING) {
            if (target->as.building.state != BUILDING_STATE_DYING) continue;
            record->stage = STAGE_IDLE;
        }
        record->target_index = NO_OBJECT;
    }
}

/* The Rampaging turn of a group (0x403f3e, 0x40444c): the full budget,
   stage 4, no target, passes 0 and the group's average position as point. */
static void make_rampaging(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    record->budget = RAMPAGE_BUDGET;
    record->purpose = PURPOSE_RAMPAGING;
    record->stage = STAGE_IDLE;
    record->target_index = NO_OBJECT;
    record->passes = 0;
    int x, y;
    group_average(world, opponent, group, &x, &y);
    record->point_x = (uint8_t)x;
    record->point_y = (uint8_t)y;
}

/* The idle gate of stage 4 (0x4040e1): no unit in action (a group in action
   in stage 2 would move to stage 3) and some unit left. */
static bool idle_and_manned(World *world, Opponent *opponent, int group)
{
    if (group_in_action(world, opponent, group)) {
        if (opponent->groups[group].stage == STAGE_MOVING) opponent->groups[group].stage = STAGE_ENGAGED;
        return false;
    }
    return group_has_units(world, opponent, group);
}

#define WAYPOINT_RADIUS 0x160     /* radius column of the facing tables: 0xb0000 = 11 cells (0x407696) */
#define WAYPOINT_WRAP 0xc0        /* a coordinate above it wrapped below 0 (0x4076da) */

/* GetEnemyBaseWaypoint (0x407600): from (from_x, from_y) the point moves 11
   cells back along the facing from it towards (*x, *y), turned two facing
   steps (the 12-bit angle of 0x4863e0 plus 0x40, signed remainder, / 128);
   a byte that wraps past 0 becomes 0, one past the map its last cell. A
   random number is drawn and not used. The loop around the step ends at
   once because NoHostileUnitsWithinRange (0x407740) always returns 1. */
static void enemy_base_waypoint(World *world, int *x, int *y, int from_x, int from_y)
{
    int angle = trig_angle((*x & 0xff) - (from_x & 0xff), (from_y & 0xff) - (*y & 0xff));
    int facing = ((angle + 0x40) % 0x1000) / 128;
    (void)rng_next(&world->rng);                         /* line 0x1394, result not used */
    int direction = (uint8_t)(facing - 2) & 0x1f;
    int32_t step_x = world->trig.sine[direction][WAYPOINT_RADIUS] / 0x10000;
    int32_t step_y = world->trig.cosine[direction][WAYPOINT_RADIUS] / 0x10000;
    uint8_t point_x = (uint8_t)((uint8_t)from_x - (uint8_t)step_x);
    uint8_t point_y = (uint8_t)((uint8_t)from_y - (uint8_t)step_y);
    if (point_x > WAYPOINT_WRAP) point_x = 0;
    else if ((int)point_x > world->map.width - 1) point_x = (uint8_t)(world->map.width - 1);
    if (point_y > WAYPOINT_WRAP) point_y = 0;
    else if ((int)point_y > world->map.height - 1) point_y = (uint8_t)(world->map.height - 1);
    *x = point_x;
    *y = point_y;
}

/* MonitorGroups, AttackBuilding / strike / saboteur (0x403eff): after 10
   passes DoStopStartStuff runs, and when a unit reacted to a hit an
   AttackBuilding group turns Rampaging unless rand & 63 is 0; a morale
   failure sends the group home and the pass goes on. A gathered group in
   stage 7, once stable and past 10 passes, attacks its own target side's
   best building with directAttackPercent (+0xf47) + 1 in 100, else the
   best building of GetBestSideToAttack's side and moves on to stage 8 by
   way of GetEnemyBaseWaypoint. In stage 8 a stable group attacks the best
   building again; in stage 4, after three idle passes, the best building
   of its target side (a group detached from a defend area first returns
   home when the area has another group, else turns DefendArea). Nothing
   in the original writes stage 7, so its branch is a dead path kept as
   transcribed. */
static void monitor_attack_group(World *world, Opponent *opponent, int group, uint8_t purpose)
{
    OpponentGroup *record = &opponent->groups[group];
    if (record->passes > PASSES_BEFORE_STOP_START && stop_start_stuff(world, opponent, group, 8, true)
        && (rng_next(&world->rng) & 0x3f) != 0 && purpose == PURPOSE_ATTACK_BUILDING) {
        make_rampaging(world, opponent, group);
    }
    if (!morale_holds(opponent, group)) return_to_base(world, opponent, group);
    int x, y;
    if (record->stage == STAGE_ADVANCING) {
        if (!group_stable(world, opponent, group) || record->passes <= PASSES_BEFORE_STOP_START) return;
        if (rng_next(&world->rng) % 100u > opponent_param_u8(opponent, P_ATTACK_CHANCE)) {
            group_average(world, opponent, group, &x, &y);
            attack_best_building(world, opponent, group, best_side_to_attack(world, opponent), x, y);
            record->passes = 0;
            record->stage = STAGE_WAYPOINT_REACHED;
            enemy_base_waypoint(world, &x, &y, record->point_x, record->point_y);
            send_group_to_point(world, opponent, x, y, group);
            return;
        }
        group_average(world, opponent, group, &x, &y);
        attack_best_building(world, opponent, group, record->target_side, x, y);
        return;
    }
    if (record->stage == STAGE_WAYPOINT_REACHED) {
        if (!group_stable(world, opponent, group) || record->passes <= PASSES_BEFORE_STOP_START) return;
        group_average(world, opponent, group, &x, &y);
        attack_best_building(world, opponent, group, record->target_side, x, y);
        return;
    }
    if (record->stage != STAGE_IDLE) return;
    if (!idle_and_manned(world, opponent, group)) {
        record->idle_passes = 0;
        return;
    }
    if (record->flags & GROUP_LEFT_DEFEND_AREA) {
        record->flags &= ~(uint32_t)GROUP_LEFT_DEFEND_AREA;
        if (defend_group_of_area(opponent, record->defend_area) != NO_GROUP) {
            return_to_base(world, opponent, group);
            return;
        }
        record->purpose = PURPOSE_DEFEND_AREA;
    }
    if (++record->idle_passes <= 2) return;
    group_average(world, opponent, group, &x, &y);
    attack_best_building(world, opponent, group, record->target_side, x, y);
}

/* MonitorGroups, AttackUnit (0x404199): as above with AttackBestUnit and
   without the Rampaging turn or the defend-area return. */
static void monitor_attack_unit_group(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    if (record->passes > PASSES_BEFORE_STOP_START) stop_start_stuff(world, opponent, group, 8, true);
    if (!morale_holds(opponent, group)) return_to_base(world, opponent, group);
    if (record->stage != STAGE_IDLE) return;
    if (!idle_and_manned(world, opponent, group)) {
        record->idle_passes = 0;
        return;
    }
    if (++record->idle_passes <= 2) return;
    int x, y;
    group_average(world, opponent, group, &x, &y);
    attack_best_unit(world, opponent, group, record->target_side, x, y);
}

/* GetUnitInBase (0x4070d0): the first unit of a side with diplomacy 1
   within BaseDefenceRadius (squared tiles) of the base centre. */
static uint16_t unit_in_base(World *world, const Opponent *opponent, int side_index)
{
    if (side_index >= SIDE_COUNT || world->diplomacy[opponent->side][side_index] != 1) return NO_OBJECT;
    Side *side = &world->sides[side_index];
    uint32_t radius = (uint32_t)opponent_param_i32(opponent, P_BASE_DEFENCE_RADIUS);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        if ((uint32_t)unit_tile_distance_squared(&side_object(side, i)->as.unit, opponent->base_x, opponent->base_y) < radius) return i;
    }
    return NO_OBJECT;
}

/* MonitorGroups, GuardBuilding (0x404496), a purpose nothing creates: after
   three idle passes a unit of the target side inside the base is attacked
   - the generator gets the low byte of the unit index as its side, as in
   the original (0x404566) - else the group goes home. */
static void monitor_guard_building_group(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    clear_marks(world, opponent);
    if (record->passes > PASSES_BEFORE_STOP_START) stop_start_stuff(world, opponent, group, 8, true);
    if (!morale_holds(opponent, group)) return_to_base(world, opponent, group);
    if (record->stage != STAGE_IDLE) return;
    if (!idle_and_manned(world, opponent, group)) {
        record->idle_passes = 0;
        return;
    }
    if (++record->idle_passes <= 2) return;
    uint16_t intruder = unit_in_base(world, opponent, record->target_side);
    if (intruder == NO_OBJECT) {
        return_to_base(world, opponent, group);
        return;
    }
    record->target_index = intruder;
    mark_group(world, opponent, group, true);
    queue_marked_order(world, opponent, ORDER_ATTACK_UNIT, 0, 0, (uint8_t)record->target_index, intruder);
}

/* MonitorGroups, Protect / Defend (0x4043e6): morale, DoStopStartStuff;
   stage 0 moves to stage 1 while the group is not stable; past that (not
   holding, stage 5) a group near its point turns Rampaging. */
static void monitor_protect_group(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    if (!morale_holds(opponent, group)) return_to_base(world, opponent, group);
    stop_start_stuff(world, opponent, group, 8, true);
    if (record->stage == STAGE_HOLD) return;
    if (record->stage == STAGE_FORMING) {
        if (!group_stable(world, opponent, group)) record->stage = STAGE_AT_BASE;
        return;
    }
    if (group_near_target(world, opponent, group, 16)) make_rampaging(world, opponent, group);
}

/* MonitorGroups, Returning (0x40436e): after 10 passes DoStopStartStuff;
   units whose tile lies inside the side's base box leave the group. */
static void monitor_returning_group(World *world, Opponent *opponent, int group)
{
    if (opponent->groups[group].passes > PASSES_BEFORE_STOP_START) stop_start_stuff(world, opponent, group, 8, true);
    int x1, y1, x2, y2;
    base_box(world, opponent, &x1, &y1, &x2, &y2);
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != group) continue;
        if (unit->tile_x >= x1 && unit->tile_x <= x2 && unit->tile_y >= y1 && unit->tile_y <= y2) unit->group = NO_GROUP;
    }
}

/* GroupAtFullHealth (0x405340): every unit of the group has exactly its
   template's hit points. */
static bool group_at_full_health(World *world, const Opponent *opponent, int group)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == group && unit->hit_points != unit_template(world, unit)->hit_points) return false;
    }
    return true;
}

/* MonitorGroups, Rampaging (0x404274): an empty budget sends the group home
   and the pass goes on; after 10 passes DoStopStartStuff; in stage 4 the
   nearest hostile thing from the group's point becomes the target (the
   point moves to it), the group's units without an attack order are
   marked, the budget drops by one while above 0 and the target is
   attacked by its kind (stage 2). */
static void monitor_rampaging_group(World *world, Opponent *opponent, int group)
{
    OpponentGroup *record = &opponent->groups[group];
    if (record->budget == 0) return_to_base(world, opponent, group);
    if (record->passes > PASSES_BEFORE_STOP_START) stop_start_stuff(world, opponent, group, 8, true);
    if (record->stage != STAGE_IDLE) return;
    int x = record->point_x, y = record->point_y;
    bool found = nearest_hostile(world, opponent, &x, &y, &record->target_index, &record->target_side);
    record->point_x = (uint8_t)x;
    record->point_y = (uint8_t)y;
    if (!found) return;
    clear_marks(world, opponent);
    mark_group(world, opponent, group, false);
    if (record->budget > 0) record->budget--;
    const GameObject *target = object_of(world, record->target_side, record->target_index);
    if (target != NULL && (target->kind == OBJECT_UNIT || target->kind == OBJECT_BUILDING)) record->stage = STAGE_MOVING;
    attack_group_target(world, opponent, record);
}

/* MonitorGroups, Saboteur purpose (0x403e3f): the group's first unit
   cloaks once its stealth meter is full and it was hit within the last 10
   counts, is within 8 tiles of the group's point, or has an enemy within
   192 pixels. */
static void saboteur_group_stealth(World *world, Opponent *opponent, int group)
{
    Side *side = own_side(world, opponent);
    Unit *saboteur = NULL;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && saboteur == NULL; i = side_object(side, i)->next) {
        if (side_object(side, i)->as.unit.group == group) saboteur = &side_object(side, i)->as.unit;
    }
    if (saboteur == NULL) return;
    const OpponentGroup *record = &opponent->groups[group];
    TargetSearch found;
    bool enemy = combat_find_enemy_unit(world, opponent->side, saboteur->x >> 16, saboteur->y >> 16, 0xc0, 9, 0xff, true, &found);
    bool reason = saboteur->ticks_since_hit < 10
               || (uint32_t)unit_tile_distance_squared(saboteur, record->point_x, record->point_y) < 0x40 || enemy;
    if (reason && saboteur->cargo == SABOTEUR_STEALTH_FULL) saboteur->flags |= UNIT_CAN_CLOAK;
}

/* MonitorGroups (0x403b50), one group per call (the group of the tick,
   (offset + tick) & 31): the 16-tick bookkeeping and the target check
   above; a berserk side's base group turns Rampaging; a group whose stored
   strength is 0 is freed unless it is the base or defend group or already
   inactive (inactive groups go through their purpose like the others);
   then the passes grow, the strength is recomputed and the purpose decides. */
static void monitor_groups(World *world, Opponent *opponent, int tick_offset)
{
    int g = (int)((uint32_t)(tick_offset + (int)world->ticks) & 0x1f);
    if (g == 0) monitor_group_sizes(world, opponent);
    check_group_targets(world, opponent, g);
    if (g == 0) return;
    OpponentGroup *record = &opponent->groups[g];
    if (opponent_param_u8(opponent, P_BESERK) == 1 && g == opponent->base_group) {
        make_rampaging(world, opponent, g);
        record->active = true;
    }
    if (record->strength == 0 && g != opponent->base_group && record->active && g != opponent->defend_group) {
        record->active = false;
        return;
    }
    record->passes++;
    record->strength = group_strength(world, opponent, g);
    uint8_t purpose = record->purpose;
    switch (purpose) {
    case PURPOSE_SABOTEUR:
        saboteur_group_stealth(world, opponent, g);
        monitor_attack_group(world, opponent, g, purpose);
        break;
    case PURPOSE_ATTACK_BUILDING:
    case PURPOSE_STRIKE:
        monitor_attack_group(world, opponent, g, purpose);
        break;
    case PURPOSE_ATTACK_UNIT:
        monitor_attack_unit_group(world, opponent, g);
        break;
    case PURPOSE_GUARD_BUILDING:
        monitor_guard_building_group(world, opponent, g);
        break;
    case PURPOSE_PROTECT:
    case PURPOSE_DEFEND:
        monitor_protect_group(world, opponent, g);
        break;
    case PURPOSE_RETURNING:
        monitor_returning_group(world, opponent, g);
        break;
    case PURPOSE_REPAIR:
        if (group_at_full_health(world, opponent, g)) return_to_base(world, opponent, g);
        break;
    case PURPOSE_RAMPAGING:
        monitor_rampaging_group(world, opponent, g);
        break;
    case PURPOSE_DEFEND_AREA:
        monitor_defend_area(world, opponent, g);
        break;
    default:
        stop_start_stuff(world, opponent, g, 8, false);
        break;
    }
}

/* ---- activation ---- */

static void group_new_units(World *world, Opponent *opponent, int group, bool force);

#define BASE_AREA_REQUIRED_STRENGTH 1000            /* 0x40203c */
#define BASE_AREA_PERIOD 100                        /* 0x402059 */

/* GetInitialBuildingPositions (0x405400), skipped in practice games: every
   non-wall building of the starting base is recorded (top-left tile from
   its image position, 0x405481..0x4054e9) and MaxBuildings becomes the
   number of starting buildings of each type, so the opponent rebuilds up
   to its starting base and no further. */
static void gather_initial_buildings(World *world, Opponent *opponent)
{
    if (opponent_param_u8(opponent, P_ENABLE_PRACTICE)) return;
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    for (int type = 0; type < TYPE_COUNT; type++) put_i32(opponent, P_MAX_BUILDINGS + type * 4, 0);
    opponent->initial_count = 0;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        if (template->kind == BUILDING_KIND_WALL) continue;
        /* the original reports "Too many initial buildings" at 150 and writes on */
        if (opponent->initial_count >= OPPONENT_INITIAL_BUILDINGS) break;
        InitialBuilding *record = &opponent->initial[opponent->initial_count++];
        record->template_index = building->template_index;
        record->x = (uint8_t)((building->x / 65536) / TILE_PIXELS);
        record->y = (uint8_t)((building->y / 65536) / TILE_PIXELS - (template->height_px >> 5));
        record->index = i;
        record->alive = 1;
        record->rebuild_delay = 0;
        int type = template->type_id;
        put_i32(opponent, P_MAX_BUILDINGS + type * 4, opponent_param_i32(opponent, P_MAX_BUILDINGS + type * 4) + 1);
    }
}

/* Clear the 32 group records as 0x401eda does; target sides, budgets,
   points and initial strengths keep their values. */
static void clear_groups(Opponent *opponent)
{
    for (int g = 0; g < OPPONENT_GROUPS; g++) {
        OpponentGroup *record = &opponent->groups[g];
        record->active = false;
        record->purpose = PURPOSE_NONE;
        record->strength = 0;
        record->idle_passes = 0;
        record->stage = STAGE_FORMING;
        record->flags = 0;
        record->passes = 0;
        record->target_index = NO_OBJECT;
    }
    opponent->groups[0].active = true;
}

/* DoUnitFacings (0x407760): with a construction yard, every unit of the
   side turns body and turret along the line between it and the retreat
   point (0x457310), the angle of 0x4863e0 in 32 steps. */
static void do_unit_facings(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    int point_x = 0, point_y = 0;
    building_retreat_point(world, side, &point_x, &point_y);
    if (side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)] == NO_OBJECT) return;
    int32_t pixel_x = (int32_t)((uint32_t)(uint8_t)point_x << 21), pixel_y = (int32_t)((uint32_t)(uint8_t)point_y << 21);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        int angle = trig_angle((pixel_x - unit->x) / 65536, (unit->y - pixel_y) / 65536);
        uint8_t facing = (uint8_t)(angle / 128);
        unit->facing = facing;
        unit->turret_facing = facing;
        unit->wanted_turret_facing = facing;
    }
}

/* With DefendArea (+0x1d) the side's base box is appended to the record's
   defend areas with strength 1000 and period 100 and becomes the base area
   (+0x1d52); otherwise the base area is none (0x401fc8..0x40208a). */
static void add_base_area(World *world, Opponent *opponent)
{
    if (!opponent_param_u8(opponent, P_DEFEND_AREA_FLAG)) {
        opponent->params[P_BASE_AREA] = NO_GROUP;
        return;
    }
    int area = opponent_param_u8(opponent, P_DEFEND_AREA_COUNT);
    if (area_offset(area) + AREA_RECORD > OPPONENT_RECORD_SIZE) return;   /* past the record in the original */
    int x1, y1, x2, y2;
    base_box(world, opponent, &x1, &y1, &x2, &y2);
    uint8_t *record = opponent->params + area_offset(area);
    record[AREA_Y1] = (uint8_t)y1;
    record[AREA_Y2] = (uint8_t)y2;
    record[AREA_X1] = (uint8_t)x1;
    record[AREA_X2] = (uint8_t)x2;
    put_i32(opponent, area_offset(area) + AREA_STRENGTH, BASE_AREA_REQUIRED_STRENGTH);
    put_i32(opponent, area_offset(area) + AREA_PERIOD, BASE_AREA_PERIOD);
    put_i32(opponent, area_offset(area) + AREA_THIRD, -1);
    opponent->params[P_BASE_AREA] = (uint8_t)area;
    opponent->params[P_DEFEND_AREA_COUNT] = (uint8_t)(area + 1);
}

/* FindBuildingGroupOfClass (0x4a2c70) as ActivateAI calls it (class 6,
   the repair pad): the building type (template +0x88) of the first of
   the 100 templates of that class whose house mask has bit `side` - the
   side index, not its house, as in the original - else NO_GROUP. */
static uint8_t repair_pad_group(const World *world, int side)
{
    const Templates *templates = &world->data->templates;
    for (int t = 0; t < 100 && t < templates->building_count; t++) {
        const BuildingTemplate *template = &templates->buildings[t];
        if (template->kind == BUILDING_KIND_REPAIR_PAD && (template->house_mask & (uint8_t)(1u << side)) != 0) {
            return template->type_id;
        }
    }
    return NO_GROUP;
}

/* ActivateAI (0x401d30), in the original's order: the starport price
   factor, the repair pad type, the first attack delay and the unused
   +0xf24 delay (each a random draw), the hard-difficulty build rate, the
   starting base, the Guarding group that takes the starting units in
   single-player games (with a guard order) and their facings, the empty
   Base group, the sidebar flag cleared in practice games, the base centre,
   the base defend area and the marks cleared. */
void opponent_activate(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    opponent->active = true;
    opponent->starport_factor = (float)((double)(60 + rng_next(&world->rng) % 30) * ONE_PERCENT);
    opponent->repair_pad_group = repair_pad_group(world, opponent->side);
    int timing_random = opponent_param_u8(opponent, P_TIMING_RANDOM);
    opponent->attack_timer = spread_activation(world, (double)opponent_param_i32(opponent, P_FIRST_ATTACK_DELAY), timing_random);
    /* +0xf24 (0x401e44), stored and never read */
    put_i32(opponent, P_UNUSED_DELAY_RESULT,
            spread_activation(world, (double)(uint32_t)opponent_param_i32(opponent, P_UNUSED_DELAY), timing_random));
    if (world->difficulty == 2) {
        /* 0x401e99: x 0.75 (0x4bb380) of the rate read unsigned, truncated */
        put_i32(opponent, P_UNIT_BUILD_RATE, ftol32((double)(uint32_t)opponent_param_i32(opponent, P_UNIT_BUILD_RATE) * 0.75));
    }
    gather_initial_buildings(world, opponent);
    clear_groups(opponent);
    int guard = free_group(opponent);
    opponent->guard_group = (uint8_t)guard;
    opponent->groups[guard].purpose = PURPOSE_GUARDING;
    if (world->game_type != GAME_SKIRMISH) group_new_units(world, opponent, guard, true);   /* 0x401f2d; no network play */
    do_unit_facings(world, opponent);
    opponent->groups[guard].strength = group_strength_for(world, opponent, guard, PURPOSE_BASE);
    opponent->groups[guard].initial_strength = opponent->groups[guard].strength;
    opponent->groups[guard].active = true;
    int base = free_group(opponent);
    opponent->base_group = (uint8_t)base;
    opponent->groups[base].purpose = PURPOSE_BASE;
    opponent->groups[base].strength = 0;
    opponent->groups[base].initial_strength = 0;
    opponent->groups[base].active = true;
    if (opponent_param_u8(opponent, P_ENABLE_PRACTICE)) opponent->has_sidebar = false;
    building_retreat_point(world, side, &opponent->base_x, &opponent->base_y);
    opponent->params[P_GUARD_BUILDINGS] = 0;
    if (opponent_param_i32(opponent, P_GUARD_GROUP_SIZE) == 0) opponent->params[P_DEFEND_AREA_FLAG] = 0;
    add_base_area(world, opponent);
    release_free_percentage(world, opponent, guard);
    clear_marks(world, opponent);
}

/* ---- the per-tick routines ---- */

static int refinery_count(World *world, const Opponent *opponent)
{
    int type = world->data->templates.special_ids[SPECIAL_ID_REFINERY_TYPE];
    return type != 0xff ? own_side(world, opponent)->buildings_of_type[type] : 0;
}

/* With every group taken FindGroupForDelivery sign-extends its 0xff to
   group -1, whose fields are the record's own bytes +0x00..+0x2b
   (0x406fa6): when byte +0x26 (the third byte of the remembered base x)
   is 0 they are set up as a Deploying group - +0x26 = 1, +0x1d (the
   DefendArea flag) the slot, +0x1c (SquishInfantry) 13, +0x0c (the empty
   queue counter) 100 and the word +0x02 (the cached target side and
   EnablePractice) 0xffff. Original defect, reproduced. */
static void set_up_group_minus_one(Opponent *opponent, int slot)
{
    if ((((uint32_t)opponent->remembered_x >> 16) & 0xff) != 0) return;
    opponent->remembered_x = (int32_t)(((uint32_t)opponent->remembered_x & 0xff00ffffu) | 0x10000u);
    opponent->params[P_DEFEND_AREA_FLAG] = (uint8_t)slot;
    opponent->params[P_SQUISH_INFANTRY] = PURPOSE_DEPLOYING;
    opponent->empty_slot_passes = 100;
    opponent->cached_target_side = 0xff;
    opponent->params[P_ENABLE_PRACTICE] = 0xff;
}

/* FindGroupForDelivery (0x406f60): the Deploying group whose stage holds
   the delivery slot (the last such one), else the first free group, which
   is then set up for it; -1 when every group is taken (after the record
   bytes of "group -1" were set up, above). */
static int find_group_for_delivery(Opponent *opponent, int slot)
{
    int found = -1;
    for (int g = 1; g < OPPONENT_GROUPS; g++) {
        const OpponentGroup *record = &opponent->groups[g];
        if (!record->active && found < 0) found = g;
        if (record->active && record->purpose == PURPOSE_DEPLOYING && record->stage == slot) found = g;
    }
    if (found < 0) {
        set_up_group_minus_one(opponent, slot);
        return -1;
    }
    OpponentGroup *record = &opponent->groups[found];
    if (!record->active) {
        record->active = true;
        record->stage = (uint8_t)slot;
        record->purpose = PURPOSE_DEPLOYING;
        record->strength = 100;
        record->target_index = NO_OBJECT;
    }
    return found;
}

void opponent_delivery_landed(World *world, int side, int slot)
{
    Opponent *opponent = &world->opponents[side];
    if (!opponent->active || slot < 0 || slot >= DELIVERY_SLOTS) return;
    int group = find_group_for_delivery(opponent, slot);
    if (group < 0) return;
    opponent->groups[group].flags |= GROUP_DELIVERY_LANDED;
    opponent->groups[group].delivery_action = world->sides[side].deliveries[slot].action;
}

/* MergeGroups (0x4081f0): the units of `from` join `into`, `from` is freed. */
static void merge_groups(World *world, Opponent *opponent, int from, int into)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == from) unit->group = (uint8_t)into;
    }
    opponent->groups[from].active = false;
}

/* SetGroupToGuard (0x404f70 -> SetUnitToGuard 0x406980): each unit of the
   group in turn is marked alone and told to guard where it stands (order
   24, armed units only). */
static void set_group_to_guard(World *world, Opponent *opponent, int group)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        if (side_object(side, i)->as.unit.group != group) continue;
        clear_marks(world, opponent);
        if (side_object(side, i)->as.unit.state == UNIT_STATE_DYING) continue;
        side_object(side, i)->as.unit.selected = 1;
        queue_marked_order(world, opponent, ORDER_GUARD, 0, 0, 0, NO_OBJECT);
    }
}

/* The special infantry raid of DoSaboteur (0x4093e0) and DoFremen
   (0x409560): the gathered units become a group that goes for the best
   building of the side to attack (weight 0.25); with no building to go
   for they join the base group. All its units, busy ones (attack bit)
   included, are marked for the attack. */
static void send_raid(World *world, Opponent *opponent, int group, int purpose)
{
    uint8_t target_side = best_side_to_attack(world, opponent);
    int x, y;
    group_average(world, opponent, group, &x, &y);
    GameObject *building = target_side < SIDE_COUNT ? best_building(world, opponent, target_side, x, y, 0.25f) : NULL;
    if (building == NULL) {
        merge_groups(world, opponent, group, opponent->base_group);
        return;
    }
    OpponentGroup *record = &opponent->groups[group];
    record->purpose = (uint8_t)purpose;
    record->target_index = (uint16_t)(building - world->sides[target_side].pool);
    record->target_side = target_side;
    record->point_x = (uint8_t)building_cell_x(&building->as.building);
    record->point_y = (uint8_t)building_cell_y(&building->as.building);
    record->stage = STAGE_MOVING;
    record->idle_passes = 0;
    record->active = true;
    record->strength = purpose == PURPOSE_SABOTEUR ? 100 : group_strength(world, opponent, group);
    clear_marks(world, opponent);
    mark_group(world, opponent, group, true);    /* 0x40953f / 0x4096b2: busy units too */
    commence_operation(world, opponent, group);
    if (purpose == PURPOSE_SABOTEUR) clear_marks(world, opponent);
}

/* DoSaboteur (0x4093e0): one ungrouped saboteur with a full stealth meter
   forms a Saboteur group (purpose 18). */
static void do_saboteur(World *world, Opponent *opponent, bool force)
{
    if (force) return;
    int group = free_group(opponent);
    if (group < 0) return;
    Side *side = own_side(world, opponent);
    bool found = false;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && !found; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group != NO_GROUP || unit_template(world, unit)->special_kind != KIND_SABOTEUR) continue;
        if (unit->cargo < SABOTEUR_STEALTH_FULL) continue;
        unit->group = (uint8_t)group;
        found = true;
    }
    if (found) send_raid(world, opponent, group, PURPOSE_SABOTEUR);
}

/* DoFremen (0x409560): every ungrouped Fremen forms one attack group. */
static void do_fremen(World *world, Opponent *opponent, bool force)
{
    if (force) return;
    int group = free_group(opponent);
    if (group < 0) return;
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (unit->group == NO_GROUP && unit_template(world, unit)->special_kind == KIND_FREMEN) {
            unit->group = (uint8_t)group;
        }
    }
    send_raid(world, opponent, group, PURPOSE_ATTACK_BUILDING);
}

/* The berserk joining of GroupNewUnits (0x402f6b): an ungrouped ground
   unit not mid-step joins the first free group and counts as pending; a
   hunting one also stops (SetUnitState 2) and is marked. */
static void join_berserk_group(World *world, Opponent *opponent, uint16_t index, int berserk_group, int *pending)
{
    GameObject *object = side_object(own_side(world, opponent), index);
    Unit *unit = &object->as.unit;
    if (unit->flags & (UNIT_AIR | UNIT_DELIVERY_FLIGHT)) return;
    if (unit->group != NO_GROUP || unit->steps_left > 0) return;
    unit->group = (uint8_t)berserk_group;
    (*pending)++;
    if (unit->state != UNIT_STATE_HUNT) return;
    unit_set_state(world, object, UNIT_STATE_IDLE);
    mark_unit(world, opponent, index);
}

/* A deviated unit's own Rampaging group (0x403167): budget 2, stage 4, no
   target, passes 0; a Devastator among them may blow itself up (order 47
   for it alone, 0x4031f4). */
static void give_deviated_unit_a_group(World *world, Opponent *opponent, uint16_t index)
{
    Unit *unit = &side_object(own_side(world, opponent), index)->as.unit;
    int own = free_group(opponent);
    if (own < 0) return;
    unit->group = (uint8_t)own;
    OpponentGroup *record = &opponent->groups[own];
    record->purpose = PURPOSE_RAMPAGING;
    record->budget = 2;
    record->strength = group_strength_for(world, opponent, own, PURPOSE_RAMPAGING);
    record->active = true;
    record->stage = STAGE_IDLE;
    record->passes = 0;
    record->target_index = NO_OBJECT;
    unit->flags &= ~(uint32_t)UNIT_RETURNED_FROM_DEVIATION;
    if (unit_template(world, unit)->special_kind != KIND_DEVASTATOR || !(rng_next(&world->rng) & 1)) return;
    unit->selected = 1;
    unit_order(world, opponent, index, ORDER_SPECIAL_ACTION, unit->tile_x, unit->tile_y, 0, NO_OBJECT);
    unit->selected = 0;
}

/* A fresh delivery (0x4030b0): a frigate's units join the base group,
   a reinforcement's the Deploying group of its slot (flag 4); for a
   harvester that group's flags are cleared. */
static void join_delivery_group(World *world, Opponent *opponent, uint16_t index)
{
    Side *side = own_side(world, opponent);
    Unit *unit = &side_object(side, index)->as.unit;
    unit->flags &= ~(uint32_t)UNIT_FRESH_DELIVERY;
    int slot = unit->deviation_timer;    /* +0x2e: the delivery slot */
    if (slot < DELIVERY_SLOTS && side->deliveries[slot].kind == DELIVERY_FRIGATE) {
        unit->group = opponent->base_group;
    } else {
        int deployed = find_group_for_delivery(opponent, slot);
        unit->group = (uint8_t)deployed;
        if (deployed >= 0) opponent->groups[deployed].flags |= GROUP_DELIVERY;
    }
    if (unit_template(world, unit)->special_kind == KIND_HARVESTER && unit->group < OPPONENT_GROUPS) {
        opponent->groups[unit->group].flags = 0;
    }
}

/* The delivery action of a landed Deploying group (0x40329c): guard,
   rampage from the last unit's tile, or return home; then its units
   without an attack order are marked as well and sent. */
static void start_delivery_action(World *world, Opponent *opponent, int group, uint16_t last)
{
    OpponentGroup *record = &opponent->groups[group];
    switch (record->delivery_action) {
    case 0: set_group_to_guard(world, opponent, group); break;
    case 1:
        if (last == NO_OBJECT) break;
        record->point_x = (uint8_t)unit_cell_x(&side_object(own_side(world, opponent), last)->as.unit);
        record->point_y = (uint8_t)unit_cell_y(&side_object(own_side(world, opponent), last)->as.unit);
        record->target_index = NO_OBJECT;
        record->target_side = 0;
        record->budget = RAMPAGE_BUDGET;
        record->purpose = PURPOSE_RAMPAGING;
        record->stage = STAGE_IDLE;
        record->passes = 0;
        break;
    case 2: return_to_base(world, opponent, group); break;
    default: break;
    }
    mark_group(world, opponent, group, false);
    commence_operation(world, opponent, group);
}

/* GroupNewUnits (0x402ec0): the marks are cleared; then, on the side's own
   32nd of the ticks or when forced, ungrouped units find a group.
   - Under berserk every ungrouped ground unit joins the first free group,
     which then rampages (BESERK 1).
   - Otherwise harvesters, carryalls, MCVs and aircraft stay out; saboteurs
     and Fremen are counted for DoSaboteur / DoFremen; units still leaving
     a factory, stepping aside or mid-step wait for the next pass; a
     deviated unit gets a Rampaging group of its own; a fresh delivery
     joins its delivery's group; everything else joins `group` and is
     marked.
   - With nobody waiting, a Deploying group whose carrier has landed
     starts its delivery action.
   At the end every marked armed unit is told to guard (order 24). */
static void group_new_units(World *world, Opponent *opponent, int group, bool force)
{
    clear_marks(world, opponent);
    if (!force && (world->ticks & 31) != opponent->side) return;
    int berserk_group = free_group(opponent);
    if (berserk_group < 0) return;
    Side *side = own_side(world, opponent);
    int berserk = opponent_param_u8(opponent, P_BESERK);
    int pending = 0, saboteurs = 0, fremen = 0, joined = 0;
    uint16_t last = NO_OBJECT;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        last = i;
        if (berserk > 2) continue;
        if (unit->group != NO_GROUP && !opponent->groups[unit->group].active) unit->group = NO_GROUP;
        if (berserk != 0) {
            join_berserk_group(world, opponent, i, berserk_group, &pending);
            continue;
        }
        if (unit->group != NO_GROUP || (unit->flags & (UNIT_AIR | UNIT_DELIVERY_FLIGHT))) continue;
        int kind = unit_template(world, unit)->special_kind;
        if (kind == KIND_HARVESTER || kind == KIND_CARRYALL || kind == KIND_MCV) continue;
        if (kind == KIND_SABOTEUR) { saboteurs++; continue; }
        if (kind == KIND_FREMEN) { fremen++; continue; }
        if (unit->state == UNIT_STATE_MOVE_TO_TILE || unit->state == 20 || unit->state == UNIT_STATE_STEP_ASIDE
            || unit->steps_left > 0) {
            pending++;
            continue;
        }
        if (unit->flags & (UNIT_RETURNED_FROM_DEVIATION | UNIT_DEVIATED)) {
            give_deviated_unit_a_group(world, opponent, i);
            continue;
        }
        if (unit->flags & UNIT_FRESH_DELIVERY) {
            join_delivery_group(world, opponent, i);
            continue;
        }
        unit->group = (uint8_t)group;
        if (unit->state == UNIT_STATE_DYING) continue;
        unit->selected = 1;
        joined++;
    }
    opponent->groups[group].strength = group_strength(world, opponent, group);
    if (pending == 0) {
        for (int g = 1; g < OPPONENT_GROUPS; g++) {
            if (!(opponent->groups[g].flags & GROUP_DELIVERY_LANDED)) continue;
            opponent->groups[g].flags &= ~(uint32_t)GROUP_DELIVERY_LANDED;
            start_delivery_action(world, opponent, g, last);
            break;
        }
    }
    if (berserk == 1 && pending > 0) {
        OpponentGroup *record = &opponent->groups[berserk_group];
        record->purpose = PURPOSE_RAMPAGING;
        record->budget = RAMPAGE_BUDGET;
        record->stage = STAGE_IDLE;
        record->active = true;
        record->passes = 0;
        record->target_index = NO_OBJECT;
        record->strength = group_strength(world, opponent, berserk_group);
        commence_operation(world, opponent, berserk_group);
    }
    if (fremen >= 5 && berserk == 0) do_fremen(world, opponent, force);
    if (saboteurs > 0 && berserk == 0) do_saboteur(world, opponent, force);
    if (joined > 0) queue_marked_order(world, opponent, ORDER_GUARD, 0, 0, 0, NO_OBJECT);
}

/* 0x40a330, on the side's own eighth of the ticks in practice games: a
   computer side that has lost too much goes berserk (record +0x1e) - no
   refinery, no construction yard (nor an MCV) and little money; or no
   factory and no yard; or little money and no refinery or no harvester. */
static void berserk_check(World *world, Opponent *opponent)
{
    if ((world->ticks & 7) != opponent->side) return;
    if (opponent_param_u8(opponent, P_BESERK) != 0 || opponent_param_u8(opponent, P_ENABLE_PRACTICE) == 0) return;
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    bool no_refinery = refinery_count(world, opponent) == 0;
    bool no_harvesters = side->live_harvesters == 0;
    int mcv = templates->special_ids[SPECIAL_ID_MCV_TYPE];    /* read as a template index here (0x40a3b0) */
    bool no_yard = side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)] == NO_OBJECT
                && (mcv == 0xff || side->live_units_per_template[mcv] == 0);
    static const int FACTORIES[7] = {BUILDING_KIND_STARPORT, BUILDING_KIND_LIGHT_FACTORY, BUILDING_KIND_HEAVY_FACTORY,
                                     BUILDING_KIND_BARRACKS, BUILDING_KIND_PALACE_A, BUILDING_KIND_PALACE_B,
                                     BUILDING_KIND_PALACE_C};
    bool no_factory = true;
    for (int k = 0; k < 7; k++) {
        if (side->primary[building_primary_slot(FACTORIES[k])] != NO_OBJECT) no_factory = false;
    }
    bool poor = credits_real(side) < 400u;    /* 0x40a408: spice + cash, unsigned */
    if ((no_refinery && no_yard && poor) || (no_factory && no_yard) || (poor && (no_harvesters || no_refinery))) {
        opponent->params[P_BESERK] = 1;
    }
}

/* 0x402224: a berserk side (BESERK 1 or 2) queues a sale (order 35,
   0x441b40) for each of its buildings - walls excepted - with chance 1/32
   a tick and marks it sold; the group of the tick turns Rampaging from
   its average position when it is active and not Rampaging already. */
static void berserk_tick(World *world, Opponent *opponent)
{
    int berserk = opponent_param_u8(opponent, P_BESERK);
    if (berserk != 1 && berserk != 2) return;
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION | BUILDING_OPPONENT_SOLD)) continue;
        if ((rng_next(&world->rng) & 0x1f) != 0) continue;
        if (templates->buildings[building->template_index].kind == BUILDING_KIND_WALL) continue;
        sell_order(world, opponent, i);
        building->flags |= BUILDING_OPPONENT_SOLD;
    }
    int g = (int)(world->ticks & 0x1f);
    OpponentGroup *record = &opponent->groups[g];
    if (record->purpose == PURPOSE_RAMPAGING || !record->active) return;
    record->purpose = PURPOSE_RAMPAGING;
    record->budget = RAMPAGE_BUDGET;
    record->stage = STAGE_IDLE;
    record->target_index = NO_OBJECT;
    record->target_side = 0;
    int x, y;
    group_average(world, opponent, g, &x, &y);
    record->point_x = (uint8_t)x;
    record->point_y = (uint8_t)y;
}
/* ---- base rebuilding (spec 9.6) ---- */

#define CELL_OCCUPIED_BITS 0x3f8u           /* vehicle, building and infantry slots */
#define CELL_BLOCKED_BITS 0x13f8u           /* occupied or a crate / bloom entry */
#define OWN_BUILDING_NEAR 1u                /* marks of MarkOwnCell (0x410410) */
#define OWN_CONCRETE_NEAR 2u
#define CONCRETE_QUADRANTS 4
#define ALTERNATIVE_RANDOM_ATTEMPTS 8
#define FAILED_PLACEMENTS_BEFORE_MOVE 50    /* 0x405ff4 */

static void kick_units_out_of_area(World *world, Opponent *opponent, int x1, int y1, int x2, int y2, uint16_t except);

/* Quadrant bits of +0x1d50 and their tile offsets: TL, TR, BL, BR (0x405ac8..0x405e4f). */
static const uint8_t QUADRANT_BIT[CONCRETE_QUADRANTS] = {1, 2, 4, 8};
static const int QUADRANT_DX[CONCRETE_QUADRANTS] = {0, 2, 0, 2};
static const int QUADRANT_DY[CONCRETE_QUADRANTS] = {0, 0, 2, 2};

static uint32_t cell_flags_at(const World *world, int x, int y)
{
    return world->map.cells[y * world->map.width + x].flags;
}

static int clamp_low(int value)
{
    return value > 0 ? value : 0;
}

/* 0x410410: note whether (x, y) holds one of `side`'s buildings (bit 1)
   or its concrete (bit 2). Row 0 and cells off the map count for nothing. */
static void mark_own_cell(const World *world, int x, int y, int side, uint8_t *marks)
{
    if (x < 0 || x >= world->map.width || y < 1 || y >= world->map.height) return;
    uint32_t flags = cell_flags_at(world, x, y);
    if ((flags & CELL_BUILDING) && (int)(flags & CELL_OCCUPANT_SIDE_MASK) == side) *marks |= OWN_BUILDING_NEAR;
    if ((flags & CELL_CONCRETE) && (int)((flags >> CELL_CONCRETE_SIDE_SHIFT) & 7u) == side) *marks |= OWN_CONCRETE_NEAR;
}

/* The 5 x 5 window around a cell, clipped to the map (0x407bb3..0x407bef). */
static void window_around(const World *world, int x, int y, int *x1, int *y1, int *x2, int *y2)
{
    *x1 = clamp_low(x - 2);
    *y1 = clamp_low(y - 2);
    *x2 = x + 3 < world->map.width ? x + 3 : world->map.width;
    *y2 = y + 3 < world->map.height ? y + 3 : world->map.height;
}

/* CanAIPlaceBuilding (0x407ae0): 0 when `template_index` cannot stand at
   (x, y) - a footprint cell off the map or in row / column 0, no building
   of the side within two cells, or a cell that is blocked or not build-on.
   Otherwise 1 + the number of cells without a building in the 5 x 5
   windows of the footprint cells: the opponent prefers open ground. */
static int can_place_building(const World *world, const Opponent *opponent, int template_index, int x, int y)
{
    uint32_t footprint = world->data->templates.buildings[template_index].footprint;
    uint8_t marks = 0;
    bool outside = false;
    int score = 0;
    for (int bit = 0; bit < 16; bit++) {
        if (!((footprint >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cx <= 0 || cy >= world->map.height || cy <= 0) {
            outside = true;
            continue;
        }
        int x1, y1, x2, y2;
        window_around(world, cx, cy, &x1, &y1, &x2, &y2);
        for (int wy = y1; wy < y2; wy++) {
            for (int wx = x1; wx < x2; wx++) {
                mark_own_cell(world, wx, wy, opponent->side, &marks);
                if (!(cell_flags_at(world, wx, wy) & CELL_BUILDING)) score++;
            }
        }
    }
    if (!(marks & OWN_BUILDING_NEAR) || outside) return 0;
    score++;
    for (int bit = 0; bit < 16; bit++) {
        if (!((footprint >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cy >= world->map.height) continue;
        uint32_t flags = cell_flags_at(world, cx, cy);
        if ((flags & CELL_BLOCKED_BITS) || !(flags & CELL_BUILD_ON) || cy < 1) return 0;
    }
    return score;
}

/* CanAIPlaceConcrete (0x407d80): some cell of the slab's solid mask is
   build-on, not yet concrete and not in row 0, and a building or concrete
   of the side lies within two cells of the slab. */
static bool can_place_concrete(const World *world, const Opponent *opponent, int template_index, int x, int y)
{
    uint32_t solid = world->data->templates.buildings[template_index].solid_mask;
    uint8_t marks = 0;
    for (int bit = 0; bit < 16; bit++) {
        if (!((solid >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cy >= world->map.height) continue;
        int x1, y1, x2, y2;
        window_around(world, cx, cy, &x1, &y1, &x2, &y2);
        for (int wy = y1; wy < y2; wy++) {
            for (int wx = x1; wx < x2; wx++) mark_own_cell(world, wx, wy, opponent->side, &marks);
        }
    }
    if (marks == 0) return false;
    bool placeable = false;
    for (int bit = 0; bit < 16; bit++) {
        if (!((solid >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cy >= world->map.height) continue;
        uint32_t flags = cell_flags_at(world, cx, cy);
        if (!(flags & CELL_CONCRETE) && (flags & CELL_BUILD_ON) && cy >= 1) placeable = true;
    }
    return placeable;
}

/* ConcreteAlready (0x408570): the 2 x 2 cells at (x, y) are all concrete;
   false within two cells of the right or bottom edge. */
static bool concrete_already(const World *world, int x, int y)
{
    if (x >= world->map.width - 2 || y >= world->map.height - 2) return false;
    for (int row = y; row < y + 2; row++) {
        for (int column = x; column < x + 2; column++) {
            if (!(cell_flags_at(world, column, row) & CELL_CONCRETE)) return false;
        }
    }
    return true;
}

/* NoFriendlyUnits (0x409fe0): no build-on cell of the slab is occupied by
   something of the side itself. */
static bool no_friendly_units(const World *world, const Opponent *opponent, int template_index, int x, int y)
{
    uint32_t solid = world->data->templates.buildings[template_index].solid_mask;
    for (int bit = 0; bit < 16; bit++) {
        if (!((solid >> bit) & 1u)) continue;
        int cx = x + bit % 4, cy = y + bit / 4;
        if (cx >= world->map.width || cy >= world->map.height) continue;
        uint32_t flags = cell_flags_at(world, cx, cy);
        if ((flags & CELL_BUILD_ON) && (flags & CELL_OCCUPIED_BITS)
            && (int)(flags & CELL_OCCUPANT_SIDE_MASK) == opponent->side) return false;
    }
    return true;
}

/* FindRandomBuildingPosition (0x407970), used in practice games only:
   `attempts` random cells of the base box grown by 4 to the top-left and
   2 to the bottom-right (exclusive), the best CanAIPlaceBuilding score
   wins. A box of zero width or height divides by zero in the original
   (recorded in docs/KNOWN-DIFFERENCES.md); here nothing is found. */
static bool random_building_position(World *world, const Opponent *opponent, int template_index, int attempts,
                                     int *out_x, int *out_y)
{
    Side *side = own_side(world, opponent);
    if (side_first(side, OBJECT_BUILDING) == NO_OBJECT) return false;
    int x1, y1, x2, y2;
    base_box(world, opponent, &x1, &y1, &x2, &y2);
    int low_x = clamp_low(x1 - 4), low_y = clamp_low(y1 - 4);
    int high_x = x2 + 2 < world->map.width - 1 ? x2 + 2 : world->map.width - 1;
    int high_y = y2 + 2 < world->map.height - 1 ? y2 + 2 : world->map.height - 1;
    uint32_t span_x = (uint32_t)(uint8_t)high_x - (uint32_t)(uint8_t)low_x;
    uint32_t span_y = (uint32_t)(uint8_t)high_y - (uint32_t)(uint8_t)low_y;
    if (span_x == 0 || span_y == 0) return false;
    int best = 0;
    for (int attempt = 0; attempt < attempts; attempt++) {
        int x = (uint8_t)(rng_next(&world->rng) % span_x + (uint32_t)low_x);
        int y = (uint8_t)(rng_next(&world->rng) % span_y + (uint32_t)low_y);
        int score = can_place_building(world, opponent, template_index, x, y);
        if (score > best) {
            best = score;
            *out_x = x;
            *out_y = y;
        }
    }
    return best != 0;
}

/* FindAlternativePlace (0x408640): the last cell, in reading order, of the
   3 x 3 cells from (x - 1, y - 1) that is unoccupied and drivable. The
   position moves even when the building will not fit there. */
static void find_alternative_place(const World *world, int *x, int *y)
{
    int low_y = clamp_low(*y - 1), low_x = clamp_low(*x - 1);
    int high_y = *y + 2 < world->map.height - 1 ? *y + 2 : world->map.height - 1;
    int high_x = *x + 2 < world->map.width - 1 ? *x + 2 : world->map.width - 1;
    for (int row = low_y; row < high_y; row++) {
        for (int column = low_x; column < high_x; column++) {
            uint32_t flags = cell_flags_at(world, column, row);
            if (!(flags & CELL_OCCUPIED_BITS) && (flags & CELL_DRIVE_ON)) {
                *x = column;
                *y = row;
            }
        }
    }
}

/* FindNewPositonForBuilding (0x408430): the spot of the last dead initial
   building of this very template where it fits again; else, walking the
   same records, a FindAlternativePlace step from the previous position
   (the walk starts at the last such record and carries on from wherever
   the previous step ended), the last one that fits. */
static bool find_new_position(World *world, const Opponent *opponent, int template_index, int *out_x, int *out_y)
{
    if (side_first(own_side(world, opponent), OBJECT_BUILDING) == NO_OBJECT) return false;
    bool found = false;
    int x = 0, y = 0;
    for (int i = 0; i < opponent->initial_count; i++) {
        const InitialBuilding *record = &opponent->initial[i];
        if (record->alive || record->template_index != template_index) continue;
        x = record->x;
        y = record->y;
        if (can_place_building(world, opponent, template_index, x, y) != 0) {
            *out_x = x;
            *out_y = y;
            found = true;
        }
    }
    if (found) return true;
    for (int i = 0; i < opponent->initial_count; i++) {
        const InitialBuilding *record = &opponent->initial[i];
        if (record->alive || record->template_index != template_index) continue;
        find_alternative_place(world, &x, &y);
        if (can_place_building(world, opponent, template_index, x, y) != 0) {
            *out_x = x;
            *out_y = y;
            found = true;
        }
    }
    return found;
}

/* GetPlaceToMoveTo (0x409d00): a square spiral from (x, y) - west, south,
   east, north with legs 1, 1, 2, 2, 3, ... - for a drivable, walkable and
   unoccupied cell outside the box (x1, y1)-(x2, y2); legs stop at 2 *
   radius + 2. */
static bool place_to_move_to(const World *world, int x1, int y1, int x2, int y2, int radius, int *x, int *y)
{
    static const int STEP_X[4] = {-1, 0, 1, 0};      /* 0x4e710c */
    static const int STEP_Y[4] = {0, 1, 0, -1};      /* 0x4e7110 */
    static const int LEG_GROWTH[4] = {0, 1, 0, 1};   /* 0x4e7114 */
    int limit = 2 * radius + 2;
    int cx = *x, cy = *y, direction = 0, leg = 1, steps_left = 1;
    while (leg < limit) {
        cx += STEP_X[direction];
        cy += STEP_Y[direction];
        bool on_map = cx >= 0 && cy >= 0 && cx < world->map.width && cy < world->map.height;
        bool outside_box = cx < x1 || cy < y1 || cx > x2 || cy > y2;
        if (on_map && outside_box
            && (cell_flags_at(world, cx, cy) & (CELL_OCCUPIED_BITS | CELL_DRIVE_ON | CELL_WALK_ON)) == (CELL_DRIVE_ON | CELL_WALK_ON)) {
            *x = cx;
            *y = cy;
            return true;
        }
        if (--steps_left == 0) {
            leg = (uint8_t)(leg + LEG_GROWTH[direction]);
            direction = (direction + 1) & 3;
            steps_left = leg;
        }
    }
    return false;
}

/* MonitorBuildings (0x405590), on the side's own eighth of the ticks: a
   captured building is sold at once and marked as sold by the opponent;
   an initial building whose pool record is dying is recorded as dead. */
static void monitor_buildings(World *world, Opponent *opponent)
{
    if ((world->ticks & 7) != opponent->side) return;
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (!(building->flags & BUILDING_CAPTURED) || (building->flags & BUILDING_OPPONENT_SOLD)) continue;
        building->flags &= ~(uint32_t)BUILDING_CAPTURED;
        building_sell(world, side, side_object(side, i));
        building->flags |= BUILDING_OPPONENT_SOLD;
    }
    for (int i = 0; i < opponent->initial_count; i++) {
        InitialBuilding *record = &opponent->initial[i];
        const GameObject *object = side_object(side, record->index);
        if (object->kind != OBJECT_BUILDING || object->as.building.state != BUILDING_STATE_DYING || !record->alive) continue;
        record->alive = 0;
        /* +8 receives TimeBeforeRebuilding, which nothing reads (0x405672) */
        record->rebuild_delay = opponent_param_i32(opponent, P_TIME_BEFORE_REBUILDING + record->template_index * 4);
    }
}

/* The template of the first entry of the side's building icon list
   (+0x260bc), the concrete slab in every shipped game; -1 when the list
   is empty. The original lists the house versions in template order; the
   templates are sorted by type, so the lowest buildable type comes first. */
static int first_building_icon(const Side *side)
{
    for (int type = 0; type < TYPE_COUNT; type++) {
        if (side->buildable_building[type] >= 0) return side->buildable_building[type];
    }
    return -1;
}

static int building_type_of(const World *world, int template_index)
{
    return world->data->templates.buildings[template_index].type_id;
}

/* NeedBuilding (0x4083c0): a dead initial building of this type. */
static bool needs_building(const World *world, const Opponent *opponent, int type)
{
    for (int i = 0; i < opponent->initial_count; i++) {
        const InitialBuilding *record = &opponent->initial[i];
        if (!record->alive && building_type_of(world, record->template_index) == type) return true;
    }
    return false;
}

/* GetBestBuildingToBuild (0x407830): over the icon list, the type with the
   lowest (owned + 1) / BuildRatio (a NaN ratio wins the comparison),
   below MaxBuildings, not concrete and -
   outside practice games - with a dead initial building (NeedBuilding
   0x4083c0). Money only gates: credits above CashStash[BuildBuildings]
   (unsigned, 0x4078c9) or pressure; the price is not part of the test. */
static int best_building_to_build(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    uint32_t credits = credits_real(side);    /* 0x407860: spice + cash, without the drips */
    uint32_t stash = (uint32_t)opponent_param_i32(opponent, P_CASH_STASH + JOB_BUILD_BUILDINGS * 4);
    bool practice = opponent_param_u8(opponent, P_ENABLE_PRACTICE) != 0;
    int best_type = -1;
    float best_score = 100000.0f;   /* 0x407858 */
    for (int type = 0; type < TYPE_COUNT; type++) {
        if (side->buildable_building[type] < 0) continue;
        int owned = side->buildings_of_type[type];
        /* 0x4078c5: fild / fdiv, then stored as a float (0x4078d6) and
           compared float to float (0x4078e3): equal ratios keep the earlier
           icon; an unordered compare counts as "below" */
        float score = (float)((double)(owned + 1) / (double)opponent_param_f32(opponent, P_BUILD_RATIO + type * 4));
        if (!(credits > stash) && !opponent->pressure) continue;
        if (!(score < best_score) && !isnan(score)) continue;
        if ((uint32_t)owned >= (uint32_t)opponent_param_i32(opponent, P_MAX_BUILDINGS + type * 4)) continue;
        int version = building_house_version(world, side, type);
        if (version >= 0 && world->data->templates.buildings[version].kind == BUILDING_KIND_CONCRETE) continue;
        if (!practice && !needs_building(world, opponent, type)) continue;
        best_score = score;
        best_type = type;
    }
    return best_type;
}

/* 0x4060a0: while the build slot stays empty, count the passes; after 10 x
   the order latency (at least 10) the pending building is given up. */
static bool give_up_pending_building(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    if (side->building_build.type != -1) {
        opponent->empty_slot_passes = 0;
        return false;
    }
    uint32_t latency = world->order_latency > 1 ? (uint32_t)world->order_latency : 1u;
    if ((uint32_t)++opponent->empty_slot_passes <= latency * 10) return false;
    opponent->placement_pending = false;
    parameter_order(world, opponent, ORDER_BUILD_CANCEL, 0xff, 0, 0);   /* the empty slot's -1 as a byte */
    opponent->concrete_mask = 0;
    opponent->empty_slot_passes = 0;
    return true;
}

static void quadrant_position(const Opponent *opponent, int quadrant, int *x, int *y)
{
    *x = (uint8_t)(opponent->pending_x + QUADRANT_DX[quadrant]);
    *y = (uint8_t)(opponent->pending_y + QUADRANT_DY[quadrant]);
}

/* The slab steps of 0x405a10: the first quadrant still wanted where a slab
   may go (or already lies) and no own unit stands gets the finished slab
   (order 38) unless it is concrete already; its bit is cleared and the
   next item is to be picked. Without a placement under way, the first
   wanted quadrant where concrete cannot go is dropped; with none left the
   slab is cancelled (order 37). */
static void place_concrete_step(World *world, Opponent *opponent, int concrete_template)
{
    Side *side = own_side(world, opponent);
    for (int q = 0; q < CONCRETE_QUADRANTS; q++) {
        if (!(opponent->concrete_mask & QUADRANT_BIT[q])) continue;
        int x, y;
        quadrant_position(opponent, q, &x, &y);
        bool spot = can_place_concrete(world, opponent, concrete_template, x, y) || concrete_already(world, x, y);
        if (!spot || !no_friendly_units(world, opponent, concrete_template, x, y)) continue;
        if (!concrete_already(world, x, y) && !side->building_build.placement_pending) {
            parameter_order(world, opponent, ORDER_PLACE_BUILDING, concrete_template, x, y);
            side->building_build.placement_pending = 1;
        }
        opponent->concrete_mask &= (uint8_t)~QUADRANT_BIT[q];
        opponent->pick_next = true;
        break;
    }
    if (side->building_build.placement_pending) return;
    for (int q = 0; q < CONCRETE_QUADRANTS; q++) {
        if (!(opponent->concrete_mask & QUADRANT_BIT[q])) continue;
        int x, y;
        quadrant_position(opponent, q, &x, &y);
        if (can_place_concrete(world, opponent, concrete_template, x, y)) continue;
        opponent->concrete_mask &= (uint8_t)~QUADRANT_BIT[q];
        if (opponent->concrete_mask == 0) parameter_order(world, opponent, ORDER_BUILD_CANCEL, concrete_template, 0, 0);
        return;
    }
}

/* The building step of 0x405a10: where the building fits it is placed
   (order 38) and the slot cancelled behind it (order 37, refunding a
   building that could not go down after all); after 50 failed passes a
   random spot near the base replaces the pending one. */
static void place_building_step(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    ProductionRecord *build = &side->building_build;
    int template_index = opponent->pending_template;
    if (can_place_building(world, opponent, template_index, opponent->pending_x, opponent->pending_y) == 0) {
        if (++opponent->failed_attempts > FAILED_PLACEMENTS_BEFORE_MOVE) {
            int x, y;
            if (random_building_position(world, opponent, template_index, ALTERNATIVE_RANDOM_ATTEMPTS, &x, &y)) {
                opponent->pending_x = x;
                opponent->pending_y = y;
            }
        }
        return;
    }
    /* 0x405f73: the record (a template) against the pending template */
    if (build->type == template_index && !build->placement_pending) {
        parameter_order(world, opponent, ORDER_PLACE_BUILDING, build->type, opponent->pending_x, opponent->pending_y);
        build->placement_pending = 1;
    }
    opponent->placement_pending = false;
    parameter_order(world, opponent, ORDER_BUILD_CANCEL, (uint8_t)build->type, 0, 0);    /* 0x405fb8: as a byte */
    opponent->concrete_mask = 0;
    opponent->pick_next = false;
    opponent->params[P_SPREAD_AVOIDS_BOX] = 0;     /* 0x405fd6 */
}

/* 0x406040: the next item for the pending building - another slab while
   quadrants are wanted, else the building itself (order 36). */
static void pick_next_item(World *world, Opponent *opponent, int concrete_template)
{
    int template_index = opponent->concrete_mask != 0 ? concrete_template : opponent->pending_template;
    parameter_order(world, opponent, ORDER_BUILD_PICK, template_index, 0, 0);
    opponent->pick_next = false;
}

/* Start a pending building at (x, y): the slab is picked first (order 36)
   and the quadrants it needs are noted, TL always, TR / BL / BR for a
   template wider and / or taller than 64 pixels (0x40588a..0x4059f9). */
static void start_pending_building(World *world, Opponent *opponent, int template_index, int x, int y,
                                   int concrete_template)
{
    const BuildingTemplate *template = &world->data->templates.buildings[template_index];
    opponent->pending_x = x;
    opponent->pending_y = y;
    opponent->pending_template = template_index;
    opponent->placement_pending = true;
    opponent->failed_attempts = 0;
    parameter_order(world, opponent, ORDER_BUILD_PICK, concrete_template, 0, 0);
    opponent->concrete_mask = QUADRANT_BIT[0];
    opponent->box_x1 = x;
    opponent->box_x2 = x + 2;
    opponent->box_y1 = y;
    opponent->box_y2 = y + 2;
    if (template->width_px > 64) {
        opponent->concrete_mask |= QUADRANT_BIT[1];
        opponent->box_x2 += 2;
    }
    if (template->height_px > 64) {
        opponent->concrete_mask |= QUADRANT_BIT[2];
        opponent->box_y2 += 2;
        if (template->width_px > 64) opponent->concrete_mask |= QUADRANT_BIT[3];
    }
}

/* RebuildBuildings (0x4056a0), on the side's own sixteenth of the ticks
   while the side has building icons: with credits above the stash the
   pressure flag drops. A pending building keeps its box clear of own
   units, is given up when the slot stays empty too long, has its slabs
   and then itself placed as they finish, and picks the next item once
   the previous one went down. Otherwise GetBestBuildingToBuild chooses a
   type, FindNewPositonForBuilding (FindRandomBuildingPosition in practice
   games) a spot, and the slab is picked. */
static void rebuild_buildings(World *world, Opponent *opponent)
{
    if (((world->ticks + opponent->side) & 15) != 0) return;
    Side *side = own_side(world, opponent);
    int concrete_template = first_building_icon(side);
    if (concrete_template < 0) return;
    ProductionRecord *build = &side->building_build;
    if (credits_real(side) > (uint32_t)opponent_param_i32(opponent, P_CASH_STASH + JOB_BUILD_BUILDINGS * 4)) {
        opponent->pressure = false;
    }
    if (opponent->placement_pending) {
        kick_units_out_of_area(world, opponent, opponent->box_x1, opponent->box_y1, opponent->box_x2, opponent->box_y2, NO_OBJECT);
        if (give_up_pending_building(world, opponent)) return;
        if (build->type != -1 && build->progress == PROGRESS_COMPLETE && !build->placement_pending) {
            if (opponent->concrete_mask != 0) {
                place_concrete_step(world, opponent, concrete_template);
            } else {
                place_building_step(world, opponent);
            }
        }
        if (opponent->pick_next && build->type == -1) pick_next_item(world, opponent, concrete_template);
        return;
    }
    opponent->pick_next = false;
    int type = best_building_to_build(world, opponent);
    if (type < 0) return;
    int template_index = building_house_version(world, side, type);
    if (template_index < 0) return;
    int x = 0, y = 0;
    bool found = opponent_param_u8(opponent, P_ENABLE_PRACTICE)
               ? random_building_position(world, opponent, template_index, ALTERNATIVE_RANDOM_ATTEMPTS, &x, &y)
               : find_new_position(world, opponent, template_index, &x, &y);
    if (!found || build->type != -1) return;
    start_pending_building(world, opponent, template_index, x, y, concrete_template);
}

/* UpgradeBuildings (0x408720, every 64 ticks while the upgrade queue is
   empty): the first of the eight upgrade icons whose building type
   CanUpgrade (0x42b0b0) allows is picked (order 45). No money test. */
static void upgrade_buildings(World *world, Opponent *opponent)
{
    if ((world->ticks & 63) != 0) return;
    Side *side = own_side(world, opponent);
    if (side->upgrade_build.type != -1) return;
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int template_index = side->starport_upgrades[slot];
        if (template_index == 0xff) continue;
        /* 0x408783: the slot template's group (+0x88) is tested and ordered */
        int group = world->data->templates.buildings[template_index].type_id;
        if (!production_can_upgrade(world, side, group)) continue;
        parameter_order(world, opponent, ORDER_UPGRADE_PICK, group, 0, 0);
        return;
    }
}

/* ---- MCVs (spec 9.6) ---- */

#define KICK_SEARCH_RADIUS 8                /* GetPlaceToMoveTo leg limit 2 * 8 + 2 (0x409d3e) */
#define MCV_SEARCH_LEGS 14                  /* DealWithMCV gives up at a leg of 14 (0x409a7a) */

static const int SPIRAL_STEP_X[4] = {-1, 0, 1, 0};      /* 0x4e710c */
static const int SPIRAL_STEP_Y[4] = {0, 1, 0, -1};      /* 0x4e7110 */
static const int SPIRAL_LEG_GROWTH[4] = {0, 1, 0, 1};   /* 0x4e7114 */

static bool place_to_move_to(const World *world, int x1, int y1, int x2, int y2, int radius, int *x, int *y);

/* CanIDeployMCVHere (0x409b00): (x, y) at least two cells from the left
   and top edge and at most two from the right and bottom, and each of the
   3 x 3 cells around it drivable and build-on (0xa000) and free of
   anything but the side's own occupants. */
static bool can_deploy_mcv_here(const World *world, const Opponent *opponent, int x, int y)
{
    if (x < 2 || y < 2 || x > world->map.width - 2 || y > world->map.height - 2) return false;
    for (int cy = y - 1; cy < y + 2; cy++) {
        for (int cx = x - 1; cx < x + 2; cx++) {
            uint32_t flags = world->map.cells[cy * world->map.width + cx].flags;
            if ((flags & (CELL_DRIVE_ON | CELL_BUILD_ON)) != (CELL_DRIVE_ON | CELL_BUILD_ON)) return false;
            if ((flags & 0x3f8u) && (int)(flags & CELL_OCCUPANT_SIDE_MASK) != opponent->side) return false;
        }
    }
    return true;
}

/* KickUnitsOutofArea (0x409be0): the first unit of the side - not
   `except` - standing in the box that may be displaced and is idle or
   hunting (states 2 and 3) is marked alone and sent to the nearest free
   cell outside the box (GetPlaceToMoveTo); without one it is sent to its
   own tile. One unit per call. */
static void kick_units_out_of_area(World *world, Opponent *opponent, int x1, int y1, int x2, int y2, uint16_t except)
{
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        const Unit *unit = &object->as.unit;
        int tile_x = (uint8_t)unit_cell_x(unit), tile_y = (uint8_t)unit_cell_y(unit);
        if (tile_x < (uint8_t)x1 || tile_x > (uint8_t)x2 || tile_y < (uint8_t)y1 || tile_y > (uint8_t)y2) continue;
        if (i == except || !unit_can_be_displaced(world, object, false)) continue;
        if (unit->state != UNIT_STATE_IDLE && unit->state != UNIT_STATE_HUNT) continue;
        clear_marks(world, opponent);
        side_object(side, i)->as.unit.selected = 1;
        int x = tile_x, y = tile_y;
        place_to_move_to(world, (uint8_t)(x1 - 1), (uint8_t)(y1 - 1), (uint8_t)(x2 + 1), (uint8_t)(y2 + 1), KICK_SEARCH_RADIUS, &x, &y);
        queue_marked_order(world, opponent, ORDER_MOVE, x, y, 0, NO_OBJECT);
        return;
    }
}

/* DealWithMCV (0x4099a0): where the MCV stands it may deploy, own units are
   kicked out of the 3 x 3 box. Otherwise a square spiral (legs below 14)
   looks for a spot; there the box becomes the pending-placement box
   (+0xf2c..), the MCV is marked and driven to it, the pending-placement
   flag of RebuildBuildings (+0x1d49) is raised and the box is cleared of
   other units. A dying MCV is left alone. */
static void deal_with_mcv(World *world, Opponent *opponent, uint16_t index)
{
    Unit *mcv = &side_object(own_side(world, opponent), index)->as.unit;
    int x = unit_cell_x(mcv), y = unit_cell_y(mcv);
    if (can_deploy_mcv_here(world, opponent, x, y)) {
        kick_units_out_of_area(world, opponent, x - 1, y - 1, x + 1, y + 1, index);
        return;
    }
    int direction = 0, leg = 1, steps_left = 1;
    bool found = false;
    while (!found) {
        x += SPIRAL_STEP_X[direction];
        y += SPIRAL_STEP_Y[direction];
        if (can_deploy_mcv_here(world, opponent, x, y)) {
            found = true;
            break;
        }
        if (--steps_left == 0) {
            leg = (uint8_t)(leg + SPIRAL_LEG_GROWTH[direction]);
            direction = (direction + 1) & 3;
            steps_left = leg;
        }
        if (leg >= MCV_SEARCH_LEGS) return;
    }
    clear_marks(world, opponent);
    if (mcv->state == UNIT_STATE_DYING) return;
    mcv->selected = 1;
    opponent->box_x1 = x - 1;
    opponent->box_x2 = x + 1;
    opponent->box_y1 = y - 1;
    opponent->box_y2 = y + 1;
    queue_marked_order(world, opponent, ORDER_MOVE, x, y, 0, NO_OBJECT);
    opponent->placement_pending = true;
    kick_units_out_of_area(world, opponent, x - 1, y - 1, x + 1, y + 1, index);
}

/* DoMCVs (0x408c20): while the side has building icons the record's
   sidebar flag (+0x19ec) is raised. Every 64 ticks an idle MCV that may
   take orders deploys (order 47) where 0x42b130 allows it - only when the
   side has no building icons or the MCV's +0x2e is set - and otherwise
   DealWithMCV finds it a spot. */
static void do_mcvs(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    bool icons = first_building_icon(side) >= 0;
    if (icons) opponent->has_sidebar = true;
    if ((world->ticks & 63) != 0) return;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        Unit *unit = &object->as.unit;
        if (unit_template(world, unit)->special_kind != KIND_MCV || unit->state != UNIT_STATE_IDLE) continue;
        if (!unit_can_be_displaced(world, object, false)) continue;
        if (!building_mcv_area_free(world, unit_cell_x(unit), unit_cell_y(unit))) {
            deal_with_mcv(world, opponent, i);
            continue;
        }
        if (unit->deviation_timer != 0 || !icons) unit_order(world, opponent, i, ORDER_SPECIAL_ACTION, 0, 0, 0, NO_OBJECT);
    }
}

/* DoRepairs (0x4029e0): each real building on its own phase (index %
   BuildingRepairTicks against the tick) whose hit points are below
   BuildingRepairValue of its template's gets the repair flag while the
   side holds more than 10 credits. A zero BuildingRepairTicks divides by
   zero in the original; nothing is repaired here. */
static void do_repairs(World *world, Opponent *opponent)
{
    uint32_t ticks = (uint32_t)opponent_param_i32(opponent, P_BUILDING_REPAIR_TICKS);
    if (ticks == 0) return;
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        if (i % ticks != world->ticks % ticks) continue;
        Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
        if (!(template->initial_flags & BUILDING_REAL)) continue;
        float value = opponent_param_f32(opponent, P_BUILDING_REPAIR_VALUE + building->template_index * 4);
        if (building->hit_points >= ftol32((double)(uint32_t)template->hit_points * (double)value)) continue;
        if ((uint32_t)(side->spice + side->cash) > 10u) building->flags |= BUILDING_REPAIR_ON;
    }
}

/* ---- DoProtection and DoSpecialWeapons (9.6) ---- */

/* NumberOfGroupsDoingTask (0x4071a0): the groups in use with the purpose,
   the reserved group 0 included. */
static int groups_with_purpose(const Opponent *opponent, int purpose)
{
    int count = 0;
    for (int g = 0; g < OPPONENT_GROUPS; g++) {
        if (opponent->groups[g].active && opponent->groups[g].purpose == purpose) count++;
    }
    return count;
}

/* DoAttackApproachers (0x406fe0), called by DoAI only while GuardBuildings
   (+0xf56) is set, which ActivateAI clears (a dead path in the retail
   game): while fewer GuardBuilding groups than MaxGuardGroups exist, the
   side of the tick (tick & 7) is asked for a hostile unit inside the base
   (GetUnitInBase); guardSizePercent (+0xf40) of the base group splits off
   as a GuardBuilding group with that unit as its target and the group,
   busy units included, is ordered to attack it. */
static void do_attack_approachers(World *world, Opponent *opponent)
{
    if (groups_with_purpose(opponent, PURPOSE_GUARD_BUILDING) >= opponent_param_u8(opponent, P_MAX_GUARD_GROUPS)) return;
    int target_side = (int)(world->ticks & 7);
    uint16_t intruder = unit_in_base(world, opponent, target_side);
    if (intruder == NO_OBJECT) return;
    int from = opponent->base_group;
    int32_t amount = strength_share(opponent, from, opponent_param_u8(opponent, P_GUARD_PERCENT));
    int group = free_group(opponent);
    if (group < 0) return;
    splinter_into(world, opponent, from, group, amount);
    OpponentGroup *record = &opponent->groups[group];
    record->purpose = PURPOSE_GUARD_BUILDING;
    record->stage = STAGE_FORMING;
    record->target_index = intruder;
    record->target_side = (uint8_t)target_side;
    mark_group(world, opponent, group, true);
    queue_marked_order(world, opponent, ORDER_ATTACK_UNIT, 0, 0, target_side, intruder);
}

/* DoProtection (0x402b50): a unit on its own phase of ProtectTicks whose
   template is a ProtectUnit is looked at while fewer Protect groups
   (purpose 3) than MaxProtectGroups exist. Hit within ProtectTicks and not
   yet flagged or waiting for a carryall, it is flagged; with probability
   AirliftPercentage a carryall lifts it to the base position, otherwise
   (or with AirliftAndAttack as well) ProtectStrength percent of the base
   group splits off and goes rampaging at its tile. */
static void do_protection(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    uint32_t protect_ticks = (uint32_t)opponent_param_i32(opponent, P_PROTECT_TICKS);
    if (protect_ticks == 0) return;     /* divides by zero in the original */
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        Unit *unit = &object->as.unit;
        if (world->ticks % protect_ticks != i % protect_ticks) continue;
        if (opponent_param_u8(opponent, P_PROTECT_UNIT + unit->template_index) == 0) continue;
        if (groups_with_purpose(opponent, PURPOSE_PROTECT) >= opponent_param_u8(opponent, P_MAX_PROTECT_GROUPS)) return;
        if (unit->ticks_since_hit >= protect_ticks) continue;
        if ((unit->flags & UNIT_PROTECTION_DONE) || unit->state == UNIT_STATE_WAIT_CARRYALL) continue;
        unit->flags |= UNIT_PROTECTION_DONE;
        bool airlifted = false;
        /* 0x402c33: only with a free pickup slot (0x455bc0) does the unit get
           the map centre and then the base position as its destination */
        if (rng_next(&world->rng) % 100 <= opponent_param_u8(opponent, P_AIRLIFT_PERCENTAGE)
            && transport_free_request_slot(side, unit) != NO_REQUEST) {
            unit->destination_x = (uint8_t)(world->map.width / 2);
            unit->destination_y = (uint8_t)(world->map.height / 2);
            int x, y;
            base_position(world, opponent, &x, &y);
            unit->destination_x = (uint8_t)x;
            unit->destination_y = (uint8_t)y;
            /* 0x402c7f: byte 1, and the unit keeps its state */
            airlifted = transport_request(world, side, object, unit->state, TRANSPORT_KIND_AIRLIFT);
        }
        if (airlifted && opponent_param_u8(opponent, P_AIRLIFT_AND_ATTACK) == 0) continue;
        int32_t strength = strength_share(opponent, opponent->base_group, opponent_param_u8(opponent, P_PROTECT_STRENGTH));
        int group = free_group(opponent);
        if (group < 0) continue;
        splinter_into(world, opponent, opponent->base_group, group, strength);
        OpponentGroup *record = &opponent->groups[group];
        record->purpose = PURPOSE_RAMPAGING;
        record->budget = RAMPAGE_BUDGET;
        record->stage = STAGE_IDLE;
        record->target_index = NO_OBJECT;
        record->point_x = (uint8_t)unit_cell_x(unit);
        record->point_y = (uint8_t)unit_cell_y(unit);
    }
}

/* ItemReady (0x409210): the unit queue slot of a special kind that is complete; -1 when none. */
static int item_ready(const World *world, const Side *side, int kind)
{
    const Templates *templates = &world->data->templates;
    bool buildable = false;
    for (int t = 0; t < TYPE_COUNT; t++) {
        int template_index = side->buildable_unit[t];
        if (template_index >= 0 && templates->units[template_index].special_kind == kind) buildable = true;
    }
    if (!buildable) return -1;
    int slot = -1;
    for (int q = 0; q < UNIT_QUEUE_SLOTS; q++) {
        int type = side->unit_queue[q].type;
        if (type >= 0 && templates->units[type].special_kind == kind) slot = q;
    }
    if (slot < 0 || side->unit_queue[slot].progress < PROGRESS_COMPLETE) return -1;
    return slot;
}

/* GetBestTarget (0x4092e0): a random building (walls excluded)
   of the target side, else a random ground unit; the odds depend on the weapon. */
static GameObject *best_target(World *world, int target_side, int kind)
{
    if (target_side < 0 || target_side >= SIDE_COUNT) return NULL;
    Side *side = &world->sides[target_side];
    int building_odds = 5, unit_odds = 5;
    if (kind == KIND_ORNITHOPTER) { building_odds = 10; unit_odds = 5; }
    if (kind == KIND_DEATH_HAND) { building_odds = 15; unit_odds = 1; }
    const Templates *templates = &world->data->templates;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        if (templates->buildings[object->as.building.template_index].kind == BUILDING_KIND_WALL) continue;
        if ((rng_next(&world->rng) & 0x7f) < (uint32_t)building_odds) return object;
    }
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        Unit *unit = &object->as.unit;
        if ((rng_next(&world->rng) & 0x7f) >= (uint32_t)unit_odds) continue;
        if (unit->flags & UNIT_FLAGS_UNTARGETABLE) continue;
        if (templates->units[unit->template_index].special_kind == KIND_SANDWORM) continue;
        return object;
    }
    return NULL;
}

/* The target tile of an air strike or the Death Hand: the pixel position
   of the target, (x / 65536) / 32 (0x40908e, 0x409158); false for a record
   that is neither unit nor building. */
static bool strike_tile(const GameObject *target, int *x, int *y)
{
    if (target->kind == OBJECT_UNIT) {
        *x = target->as.unit.x / 65536 / 32;
        *y = target->as.unit.y / 65536 / 32;
        return true;
    }
    if (target->kind == OBJECT_BUILDING) {
        *x = target->as.building.x / 65536 / 32;
        *y = target->as.building.y / 65536 / 32;
        return true;
    }
    *x = 0;
    *y = 0;
    return false;
}

/* Phase 0 of DoSpecialWeapons (0x408dca): the first engineer of the base
   group takes the first free group with up to rand & 7 armed infantry of
   the base group; the group is activated with its strike strength. With a
   side to attack, the best building (weight 2.0) from the group's
   average position becomes its target and the group a strike group
   (purpose 16) whose units, attackers included, are sent; without a
   building the group merges into the base group. Without a side the group
   stays as it is. */
static void do_engineer_strike(World *world, Opponent *opponent, uint8_t target_side)
{
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    Unit *engineer = NULL;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && engineer == NULL; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        if (templates->units[unit->template_index].special_kind == KIND_ENGINEER && unit->group == opponent->base_group) engineer = unit;
    }
    if (engineer == NULL) return;
    int group = free_group(opponent);
    if (group < 0) return;
    engineer->group = (uint8_t)group;
    int escorts = rng_next(&world->rng) & 7;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT && escorts > 0; i = side_object(side, i)->next) {
        Unit *unit = &side_object(side, i)->as.unit;
        const UnitTemplate *template = &templates->units[unit->template_index];
        if (!template->infantry || unit->group != opponent->base_group || template->primary_weapon == 0xff) continue;
        unit->group = (uint8_t)group;
        escorts--;
    }
    OpponentGroup *record = &opponent->groups[group];
    record->strength = record->initial_strength = group_strength_for(world, opponent, group, PURPOSE_STRIKE);
    record->active = true;
    int x, y;
    group_average(world, opponent, group, &x, &y);
    if (target_side == NO_SIDE) return;
    GameObject *building = target_side < SIDE_COUNT ? best_building(world, opponent, target_side, x, y, 2.0f) : NULL;
    if (building == NULL) {
        merge_groups(world, opponent, group, opponent->base_group);
        return;
    }
    record->target_index = (uint16_t)(building - world->sides[target_side].pool);
    record->target_side = target_side;
    record->point_x = (uint8_t)building_cell_x(&building->as.building);
    record->point_y = (uint8_t)building_cell_y(&building->as.building);
    record->stage = STAGE_MOVING;
    record->idle_passes = 0;
    record->purpose = PURPOSE_STRIKE;
    record->strength = group_strength_for(world, opponent, group, PURPOSE_STRIKE);
    clear_marks(world, opponent);
    mark_group(world, opponent, group, true);
    commence_operation(world, opponent, group);
}

/* 0x4096d0: a factory of the side can deliver the template now (0x42ab00
   with its exit test). */
static bool factory_can_deliver(World *world, const Opponent *opponent, int template_index)
{
    if (template_index < 0 || template_index >= world->data->templates.unit_count) return false;
    return production_find_factory(world, own_side(world, opponent), template_index, true, NULL) != NO_OBJECT;
}

/* DoSpecialWeapons (0x408d50), unless berserk: on the side's own 32nd of
   the ticks once SpecialWeaponDelay has passed, GetBestSideToAttack is
   asked and the phase ((tick + side) >> 5) & 7 picks the weapon: 0 the
   engineer strike; 1 / 2 a ready saboteur / Fremen that a palace can
   deliver (order 48); 3 / 4 a ready air strike / Death Hand at a random
   target of the side to attack (asked again), the Death Hand only at a
   unit or building. Each ready slot is launched once. */
static void do_special_weapons(World *world, Opponent *opponent)
{
    if (opponent_param_u8(opponent, P_BESERK) != 0) return;
    if (((world->ticks + opponent->side) & 0x1f) != 0) return;
    if (world->ticks < (uint32_t)opponent_param_i32(opponent, P_SPECIAL_WEAPON_DELAY)) return;
    Side *side = own_side(world, opponent);
    uint8_t target_side = best_side_to_attack(world, opponent);
    int phase = (int)(((world->ticks + opponent->side) >> 5) & 7);
    if (phase == 0) {
        do_engineer_strike(world, opponent, target_side);
        return;
    }
    static const int KINDS[5] = {0, KIND_SABOTEUR, KIND_FREMEN, KIND_ORNITHOPTER, KIND_DEATH_HAND};
    if (phase > 4) return;
    int kind = KINDS[phase];
    int slot = item_ready(world, side, kind);
    if (slot < 0) return;
    const Templates *templates = &world->data->templates;
    if (kind == KIND_SABOTEUR && !factory_can_deliver(world, opponent, templates->special_ids[SPECIAL_ID_SABOTEUR_TEMPLATE])) return;
    if (kind == KIND_FREMEN && !factory_can_deliver(world, opponent, templates->special_ids[SPECIAL_ID_FREMEN_TEMPLATE])) return;
    if (side->unit_queue[slot].launched) return;
    int x = 0, y = 0;
    if (kind == KIND_ORNITHOPTER || kind == KIND_DEATH_HAND) {
        GameObject *target = best_target(world, best_side_to_attack(world, opponent), kind);
        if (target == NULL) return;
        if (!strike_tile(target, &x, &y) && kind == KIND_DEATH_HAND) return;
    }
    generate_special_weapon_order(world, opponent->side, (uint32_t)kind, (uint32_t)x, (uint32_t)y);   /* 0x409026, 0x4090f0, 0x4091d4 */
    side->unit_queue[slot].launched = 1;
}

/* MonitorHarvesters (0x408a80), on the side's own 32nd of the ticks:
   an unarmed crushing unit hit within 10 counts by an infantry unit that
   may be ordered drives onto the attacker (marked alone); an idle,
   uncarried harvester is put to work (SetUnitState 11), and one hit within
   10 counts below a quarter of its hit points heads home (state 13). */
static void monitor_harvesters(World *world, Opponent *opponent)
{
    if (((world->ticks + opponent->side) & 0x1f) != 0) return;
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        Unit *unit = &object->as.unit;
        const UnitTemplate *template = unit_template(world, unit);
        if (template->primary_weapon == 0xff && template->crusher && unit->ticks_since_hit < 10 && unit->attacker_index != NO_OBJECT) {
            const GameObject *attacker = object_of(world, unit->attacker_side, unit->attacker_index);
            if (attacker != NULL && attacker->kind == OBJECT_UNIT && unit_template(world, &attacker->as.unit)->infantry
                && unit_can_be_displaced(world, object, false) && unit->state != UNIT_STATE_DYING) {
                clear_marks(world, opponent);
                unit->selected = 1;
                queue_marked_order(world, opponent, ORDER_MOVE, unit_cell_x(&attacker->as.unit), unit_cell_y(&attacker->as.unit), 0, NO_OBJECT);
            }
        }
        if (template->special_kind != KIND_HARVESTER || (unit->flags & UNIT_CARRIED)) continue;
        if (unit->state == UNIT_STATE_IDLE) unit_set_state(world, object, UNIT_STATE_HARVESTER_DRIVE);
        if (unit->ticks_since_hit < 10 && (uint32_t)unit->hit_points < (uint32_t)template->hit_points >> 2
            && unit->state != UNIT_STATE_RETURN_TO_REFINERY) {
            unit_set_state(world, object, UNIT_STATE_RETURN_TO_REFINERY);
        }
    }
}

/* DoOverrides (0x409700, every 8 ticks): broke / storage flags, emergency windtrap repair, emergency sale. */
static void do_overrides(World *world, Opponent *opponent)
{
    /* DoOverrides (0x409700): on the side's own eighth of the ticks. */
    if ((world->ticks & 7) != opponent->side || opponent_param_u8(opponent, P_DONT_SELL)) return;
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    /* storage exactly full: build without minding the stash */
    opponent->ignore_stash = opponent->pressure = side->spice == side->spice_capacity;
    bool can_build = false;
    for (int t = 0; t < TYPE_COUNT; t++) can_build |= side->buildable_building[t] >= 0;
    if (!can_build) return;
    /* 0x4097a9: with no money at all the side is broke and stops here while
       it owns a refinery or has no harvester left */
    uint32_t credits = credits_real(side);    /* 0x409794: spice + cash, without the drips */
    if (credits == 0) {
        opponent->broke = true;
        if (refinery_count(world, opponent) > 0 || side->live_harvesters == 0) return;
    }
    opponent->broke = false;
    /* 0x4097c5: the rest only while the supply falls short of the demand */
    if (side->power_supply >= side->power_demand) return;
    bool repairing = false;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        if (template->power < 0 && building->hit_points < template->hit_points) {
            building->flags |= BUILDING_REPAIR_ON;
            repairing = true;
        }
    }
    opponent->pressure = true;
    if (repairing || credits >= 400u) return;
    /* the emergency sale (0x40983f): a building that needs power (the large
       gun turret), else one below 10 % hp younger than 10, else the highest
       sell priority */
    uint16_t victim = NO_OBJECT;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT && victim == NO_OBJECT; i = side_object(side, i)->next) {
        if (templates->buildings[side_object(side, i)->as.building.template_index].needs_power) victim = i;
    }
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT && victim == NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        /* 0x409881: the maximum read unsigned times 0.1f (0x4bb378) at x87
           precision against the signed hit points; +0x41 unsigned below 10 */
        if ((double)(uint32_t)template->hit_points * (double)0.1f > (double)building->hit_points && building->age < 10) victim = i;
    }
    int best_priority = 0;
    if (victim == NO_OBJECT) {
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
            int priority = templates->buildings[side_object(side, i)->as.building.template_index].sell_priority;
            if (priority > best_priority) {
                best_priority = priority;
                victim = i;
            }
        }
    }
    if (victim == NO_OBJECT) return;
    Building *building = &side_object(side, victim)->as.building;
    if (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION | BUILDING_REMOVE_NOW | BUILDING_OPPONENT_SOLD)) return;
    building_sell(world, side, side_object(side, victim));
    building->flags |= BUILDING_OPPONENT_SOLD;
}

/* DoAttackBuildings (0x403400): when the timer runs out it is reloaded
   with TimeBetweenBuildingAttacks spread by TimingRandomPercentage (the
   unsigned spread, so about half the reloads wrap to an arbitrary 32-bit
   value), and the first free group takes AttackBuildingStrength percent of
   the base group, becomes an AttackBuilding group (purpose 5) and goes for
   the best building of the side to attack; AttackBestBuilding then runs a
   second time for the group's own target side (0x403518). There is no
   limit on the number of attack groups and no minimum strength. */
static void do_attack_buildings(World *world, Opponent *opponent)
{
    if (opponent->attack_timer-- > 0) return;
    opponent->attack_timer = spread_around(world, opponent_param_i32(opponent, P_TIME_BETWEEN_ATTACKS),
                                           opponent_param_u8(opponent, P_TIMING_RANDOM));
    int group = free_group(opponent);
    if (group < 0) return;
    int base = opponent->base_group;
    splinter_into(world, opponent, base, group,
                  strength_share(opponent, base, opponent_param_u8(opponent, P_ATTACK_BUILDING_STRENGTH)));
    opponent->groups[group].purpose = PURPOSE_ATTACK_BUILDING;
    int x, y;
    group_average(world, opponent, group, &x, &y);
    attack_best_building(world, opponent, group, best_side_to_attack(world, opponent), x, y);
    group_average(world, opponent, group, &x, &y);
    attack_best_building(world, opponent, group, opponent->groups[group].target_side, x, y);
}

/* DoDefence (0x402d50): each building on its own phase of DefendTicks
   (index % DefendTicks against the tick) hit within DefendTicks counts
   sets the "ignore the cash stash" flag (+0x08) that ShouldIBuildUnit
   reads; with DefendArea on, a ground unit attacker gets SendNearestUnit
   from the defend group (+0x1d07) to its tile. A zero DefendTicks divides
   by zero in the original; nothing happens here. */
static void do_defence(World *world, Opponent *opponent)
{
    uint32_t defend_ticks = (uint32_t)opponent_param_i32(opponent, P_DEFEND_TICKS);
    if (defend_ticks == 0) return;
    Side *side = own_side(world, opponent);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        if (i % defend_ticks != world->ticks % defend_ticks || building->age >= defend_ticks) continue;
        opponent->ignore_stash = true;
        if (!opponent_param_u8(opponent, P_DEFEND_AREA_FLAG) || building->attacker_index == NO_OBJECT) continue;
        const GameObject *attacker = object_of(world, building->attacker_side, building->attacker_index);
        if (attacker == NULL || attacker->kind != OBJECT_UNIT || (attacker->as.unit.flags & UNIT_AIR)) continue;
        send_nearest_unit(world, opponent, opponent->defend_group, attacker->as.unit.tile_x, attacker->as.unit.tile_y);
    }
}
#define UNIT_TEMPLATE_SLOTS 60     /* the unit priority table (+0x19f8, 60 floats) */
#define UNIT_CHOICE_SENTINEL 100000.0f  /* 0x4bb38c */

/* ShouldIBuildNow (0x402980): the counter climbs once per tick and fires
   at the build rate (EmergencyBuildRate in an emergency), compared
   unsigned, so a negative rate never fires. */
static bool should_build_now(Opponent *opponent)
{
    int32_t rate = opponent->emergency ? opponent_param_i32(opponent, P_EMERGENCY_BUILD_RATE)
                                       : opponent_param_i32(opponent, P_UNIT_BUILD_RATE);
    opponent->unit_build_counter++;
    if ((uint32_t)opponent->unit_build_counter < (uint32_t)rate) return false;
    opponent->unit_build_counter = 0;
    return true;
}

/* InIconList (0x409940): the template sits in the side's unit icon list,
   which holds the side's version of each buildable unit type. */
static bool unit_in_icon_list(const World *world, const Side *side, int template_index)
{
    if (template_index < 0 || template_index >= world->data->templates.unit_count) return false;
    int type = world->data->templates.units[template_index].type_id;
    return type < TYPE_COUNT && side->buildable_unit[type] == template_index;
}

/* CanBuildUnit (0x402330): the factory takes it (0x42afb0), the price is
   at most spice + cash (the drips do not count) and the template is in
   the unit icon list. */
static bool can_build_unit(World *world, const Opponent *opponent, int template_index)
{
    Side *side = own_side(world, opponent);
    if (!unit_in_icon_list(world, side, template_index)) return false;
    if (!production_can_build_unit(world, side, template_index)) return false;
    return (uint32_t)production_unit_cost(world, side, template_index) <= credits_real(side);
}

/* ShouldIBuildUnit (0x406e30): spice + cash above CashStash[BuildUnits]
   plus the price (unsigned), or storage full, or an emergency. */
static bool should_build_unit(World *world, const Opponent *opponent, int template_index)
{
    Side *side = own_side(world, opponent);
    uint32_t threshold = (uint32_t)opponent_param_i32(opponent, P_CASH_STASH + JOB_BUILD_UNITS * 4)
                       + (uint32_t)production_unit_cost(world, side, template_index);
    return credits_real(side) > threshold || opponent->ignore_stash || opponent->emergency;
}

/* The general unit choice of FindBestUnitToBuild (0x4024de..0x402628):
   over the icon-list templates in template order, the lowest
   live share / priority share x (100 + rand % spread) x 0.01, where a zero
   priority share scores 100000 and the comparison is a strict "below"
   starting at 100000. With no live unit at all the live share is 0 / 0, a
   NaN that wins every comparison, so the last candidate is chosen
   (kept as the original). A zero spread byte (+0x0a) divides by zero in the
   original; here the factor is then 100. -1 when nothing scores. */
static int best_general_unit(World *world, const Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    bool listed[UNIT_TEMPLATE_SLOTS];
    float total_priority = 0.0f;
    int32_t total_live = 0;
    for (int t = 0; t < UNIT_TEMPLATE_SLOTS; t++) {
        listed[t] = unit_in_icon_list(world, side, t);
        if (!listed[t]) continue;
        total_priority += opponent_param_f32(opponent, P_UNIT_BUILD_PRIORITY + t * 4);
        total_live += side->live_units_per_template[t];
    }
    uint32_t spread = opponent_param_u8(opponent, P_UNIT_SPREAD);
    int best = -1;
    float best_score = UNIT_CHOICE_SENTINEL;
    for (int t = 0; t < UNIT_TEMPLATE_SLOTS; t++) {
        if (!listed[t]) continue;
        float priority_share = opponent_param_f32(opponent, P_UNIT_BUILD_PRIORITY + t * 4) / total_priority;
        float live_share = (float)((double)side->live_units_per_template[t] / (double)total_live);
        double score;
        if (priority_share == 0.0f || isnan(priority_share)) {
            score = UNIT_CHOICE_SENTINEL;
        } else {
            uint32_t roll = rng_next(&world->rng);
            int bonus = spread != 0 ? (uint8_t)(roll % spread) : 0;
            score = (double)live_share / (double)priority_share * (double)(100 + bonus) * ONE_PERCENT;
        }
        if (!((double)best_score <= score)) {     /* x87 fcom: an unordered compare counts as below */
            best_score = (float)score;
            best = t;
        }
    }
    return best;
}

/* FindBestUnitToBuild (0x4023f0): a harvester first while there are fewer
   than refineries x HarvestersPerRefinery and it can be built (the cash
   stash does not apply); in practice games without a construction yard
   and without an MCV, an MCV one time in eight; otherwise the general
   choice, which needs ShouldIBuildUnit and, while harvesters are short,
   CanBuildUnit as well. -1 for nothing. */
static int find_best_unit_to_build(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    const Templates *templates = &world->data->templates;
    int harvester = templates->special_ids[SPECIAL_ID_HARVESTER_TEMPLATE];
    /* 0x40243b: the live harvester count is compared as its low byte; the result is kept in +0xf54 */
    opponent->need_harvesters = (uint8_t)side->live_harvesters < refinery_count(world, opponent) * opponent_param_u8(opponent, P_HARVESTERS_PER_REFINERY);
    bool harvesters_short = opponent->need_harvesters;
    if (harvesters_short && can_build_unit(world, opponent, harvester)) return harvester;
    int mcv = templates->special_ids[SPECIAL_ID_MCV_TYPE];
    if (opponent_param_u8(opponent, P_ENABLE_PRACTICE)
        && side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)] == NO_OBJECT
        && mcv != 0xff && side->live_units_per_template[mcv] == 0
        && (rng_next(&world->rng) & 7) == 1) {
        return mcv;
    }
    int best = best_general_unit(world, opponent);
    if (best < 0 || !should_build_unit(world, opponent, best)) return -1;
    if (harvesters_short && !can_build_unit(world, opponent, best)) return -1;
    return best;
}

/* DoBuildUnits (0x402ac0): at the build rate, the chosen unit is picked
   (order 39) when CanBuildUnit takes it and a factory with a free exit
   cell (0x42ab00 with its exit test, 0x402b0a) can deliver it. */
static void do_build_units(World *world, Opponent *opponent)
{
    if (!should_build_now(opponent)) return;
    int wanted = find_best_unit_to_build(world, opponent);
    if (wanted < 0 || !can_build_unit(world, opponent, wanted)) return;
    Side *side = own_side(world, opponent);
    if (production_find_factory(world, side, wanted, true, NULL) == NO_OBJECT) return;
    parameter_order(world, opponent, ORDER_UNIT_PICK, wanted, 0, 0);
}

/* DoBuildCarryalls (0x406eb0), every tick: with credits at or above
   CashStash[BuildCarryalls] (the price is not added) and fewer carryalls
   than refineries x CarryallsPerRefinery, the side's carryall is picked
   when CanBuildUnit takes it and a harvester exists (ShouldIBuildCarryall
   0x406e00). */
static void do_build_carryalls(World *world, Opponent *opponent)
{
    Side *side = own_side(world, opponent);
    if (credits_real(side) < (uint32_t)opponent_param_i32(opponent, P_CASH_STASH + JOB_BUILD_CARRYALLS * 4)) return;
    int wanted = refinery_count(world, opponent) * opponent_param_u8(opponent, P_CARRYALLS_PER_REFINERY);
    if ((uint8_t)side->live_carryalls >= wanted) return;
    int carryall_type = world->data->templates.special_ids[SPECIAL_ID_CARRYALL_TYPE];
    int template_index = unit_house_version(world, side, carryall_type);
    if (!can_build_unit(world, opponent, template_index)) return;
    if (side->live_harvesters == 0) return;
    parameter_order(world, opponent, ORDER_UNIT_PICK, template_index, 0, 0);
}


/* The number of unit icons on the side's sidebar (+0x261ac): the
   buildable unit types. */
static int unit_icon_count(const Side *side)
{
    int count = 0;
    for (int type = 0; type < TYPE_COUNT; type++) count += side->buildable_unit[type] >= 0;
    return count;
}

#define STARPORT_KINDS_PER_PASS 6       /* 0x408857 */
#define STARPORT_FEW_ICONS_FACTOR 1.2f  /* 0x4bb36c */
#define STARPORT_STORAGE_FACTOR 5.0f    /* 0x4bb3a0 */
#define STARPORT_STORAGE_MARGIN 200     /* 0x408994 */

/* ShouldIBuyUnit (0x408930): the starport price may be at most the build
   price x the record's factor (+0xf68; 1.2 with fewer than 4 unit icons;
   5.0 with the spice within 200 of the storage). Then an armed unit is
   wanted, a harvester while the record's need flag (+0xf54) is set, and in
   practice games the MCV one time in eight (rand & 7 == 5) while the side
   has no construction yard and neither owns nor has ordered an MCV. */
static bool should_buy_unit(World *world, const Opponent *opponent, int template_index)
{
    Side *side = own_side(world, opponent);
    const UnitTemplate *template = &world->data->templates.units[template_index];
    uint32_t cost = (uint32_t)production_unit_cost(world, side, template_index);
    float factor = opponent->starport_factor;
    if (unit_icon_count(side) < 4) factor = STARPORT_FEW_ICONS_FACTOR;
    if ((uint32_t)side->spice >= (uint32_t)(side->spice_capacity - STARPORT_STORAGE_MARGIN)) factor = STARPORT_STORAGE_FACTOR;
    if ((double)cost * (double)factor < (double)(uint32_t)side->starport_price[template_index]) return false;
    if (template->primary_weapon != 0xff) return true;
    if (template->special_kind == KIND_HARVESTER && opponent->need_harvesters) return true;
    int mcv = world->data->templates.special_ids[SPECIAL_ID_MCV_TYPE];
    if (template_index != mcv || side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)] != NO_OBJECT) return false;
    if (side->live_units_per_template[mcv] != 0 || side->starport_ordered[mcv] != 0) return false;
    if (!opponent_param_u8(opponent, P_ENABLE_PRACTICE)) return false;
    return (rng_next(&world->rng) & 7) == 5;
}

/* BuyUnitsFromStarport (0x4087d0, every 128 ticks, with BuyUnits): with a
   starport and no order pending, each of the 8 offers that ShouldIBuyUnit
   wants - at most 6 of them - is picked (order 41) once per unit of its
   stock (an MCV at most once) while the credits less its price stay above
   CashStash[Starport]; the credits only change when the orders run, so the
   whole stock is taken. Any pick raises the pending flag and sends the
   purchase (order 43). */
static void buy_units_from_starport(World *world, Opponent *opponent)
{
    if ((world->ticks & 127) != 0) return;
    Side *side = own_side(world, opponent);
    if (side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == NO_OBJECT || side->starport_order_pending) return;
    uint32_t stash = (uint32_t)opponent_param_i32(opponent, P_CASH_STASH + JOB_STARPORT * 4);
    int mcv_kind = world->data->templates.special_ids[SPECIAL_ID_MCV_TYPE];
    int kinds = 0;
    bool picked = false;
    for (int slot = 0; slot < STARPORT_OFFERS; slot++) {
        int template_index = side->starport_offers[slot];
        if (template_index >= world->data->templates.unit_count || !should_buy_unit(world, opponent, template_index)) continue;
        if (kinds >= STARPORT_KINDS_PER_PASS) continue;
        kinds++;
        uint8_t stock = (uint8_t)side->starport_stock[template_index];
        /* 0x40887d: the template's kind byte against the MCV template id */
        if (world->data->templates.units[template_index].special_kind == mcv_kind && stock >= 1) stock = 1;
        while (credits_real(side) - (uint32_t)side->starport_price[template_index] > stash && stock > 0) {
            parameter_order(world, opponent, ORDER_STARPORT_PICK, template_index, 0, 0);
            picked = true;
            stock--;
        }
    }
    if (!picked) return;
    side->starport_order_pending = true;
    generate_starport_purchase_order(world, opponent->side);    /* 0x40891d: 0x441c40, one purchase at a time (+0x262a4) */
}

/* DoAI (0x4020f0), for an active record: the human's selection of a unit
   of this side is set aside; then DoMCVs, GroupNewUnits, DoRepairs,
   MonitorHarvesters, DoBuildUnits, DoOverrides, DoAttackApproachers
   (GuardBuildings, cleared at activation), DoRepairUnits (RepairUnits and
   a repair pad), DoAttackBuildings, DoProtection, DoSpecialWeapons,
   DoDefence, MonitorGroups twice, MonitorBuildings, DoDefendChecks,
   DoBuildCarryalls, RebuildBuildings, UpgradeBuildings, the starport, the
   berserk check and the berserk sales; the marks are cleared and the
   selection restored. */
void opponent_tick(World *world, Opponent *opponent)
{
    if (!opponent->active) return;
    Side *side = own_side(world, opponent);
    save_selection(world, opponent);
    do_mcvs(world, opponent);
    group_new_units(world, opponent, opponent->base_group, false);
    do_repairs(world, opponent);
    monitor_harvesters(world, opponent);
    do_build_units(world, opponent);
    do_overrides(world, opponent);
    if (opponent_param_u8(opponent, P_GUARD_BUILDINGS)) do_attack_approachers(world, opponent);
    if (opponent_param_u8(opponent, P_REPAIR_UNITS) && opponent->repair_pad_group != NO_GROUP
        && side->buildings_of_type[opponent->repair_pad_group] != 0) {
        do_repair_units(world, opponent);
    }
    do_attack_buildings(world, opponent);
    do_protection(world, opponent);
    do_special_weapons(world, opponent);
    do_defence(world, opponent);
    monitor_groups(world, opponent, 0);
    monitor_groups(world, opponent, 16);
    monitor_buildings(world, opponent);
    do_defend_checks(world, opponent);
    do_build_carryalls(world, opponent);
    if (opponent_param_u8(opponent, P_REBUILD_BUILDINGS)) rebuild_buildings(world, opponent);
    if (opponent_param_u8(opponent, P_UPGRADE_BUILDINGS)) upgrade_buildings(world, opponent);
    if (opponent_param_u8(opponent, P_BUY_UNITS)) buy_units_from_starport(world, opponent);
    berserk_check(world, opponent);
    berserk_tick(world, opponent);
    clear_marks(world, opponent);
    restore_selection(world, opponent);
}
