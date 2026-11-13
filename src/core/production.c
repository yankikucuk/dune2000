#include "core/production.h"

#define SOUND_BUILD_CONCRETE 42    /* samples.uib S_BUILDCONC */
#define SOUND_BUILD_UP 41          /* samples.uib S_BUILDUP */
#include "core/building.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/unit.h"
#include "core/world.h"

#include <math.h>
#include <string.h>

#define OCCUPANCY_MASK 0x3e8u
#define STARPORT_MAX_TOTAL 6
#define STARPORT_MAX_PER_TYPE 5
#define STARPORT_MAX_STOCK 5
#define SPECIAL_ID_REFINERY_TYPE 7    /* 0x6cec1f */
/* Height of the power bar images (POWERG / POWERY / POWERR): the bar never
   remembers a ratio above it (0x40d0d5). */
#define POWER_BAR_HEIGHT 200

static const Templates *templates_of(const World *world)
{
    return &world->data->templates;
}

int production_level(const World *world, const Side *side)
{
    return side->index == world->local_side ? world->difficulty : 1;
}

/* UnitCost (0x42aa90): template +0x1c x CostHandicap / 100, unsigned. */
int32_t production_unit_cost(const World *world, const Side *side, int template_index)
{
    uint32_t percent = (uint32_t)credits_cost_percent(production_level(world, side));
    return (int32_t)(percent * (uint32_t)templates_of(world)->units[template_index].cost / 100u);
}

/* The dword +0x1c + index * 4 of a building template (0x6d509c): the four
   prices, then the four build steps, then the power value. BuildingCost
   reads the index unchecked; the callers pass at most 4 (an upgrade at
   level 3), which lands on the first build step. */
static int32_t building_price_dword(const BuildingTemplate *template, int index)
{
    if (index >= 0 && index < 4) return template->cost[index];
    if (index >= 4 && index < 8) return template->build_step[index - 4];
    if (index == 8) return template->power;
    return 0;    /* past +0x3c: not reached by any caller */
}

/* BuildingCost (0x42aac0): the dword +0x1c + index * 4 x CostHandicap / 100,
   unsigned. Index 0 is the price, index level + 1 the next upgrade's. */
int32_t production_building_cost(const World *world, const Side *side, int template_index, int index)
{
    uint32_t percent = (uint32_t)credits_cost_percent(production_level(world, side));
    uint32_t raw = (uint32_t)building_price_dword(&templates_of(world)->buildings[template_index], index);
    return (int32_t)(percent * raw / 100u);
}

/* The power scaling of both build speeds (0x42a9b4, 0x42aa4f): below 10 %
   power the percentage is shifted right by 3, below 50 % by 2, below
   100 % by 1 (unsigned compares, logical shifts). */
static uint32_t power_scaled(const Side *side, uint32_t percent)
{
    uint32_t power = (uint32_t)side->power_ratio;
    if (power < 10) return percent >> 3;
    if (power < 50) return percent >> 2;
    if (power < 100) return percent >> 1;
    return percent;
}

/* One more counted building: 0 -> 100 -> 150 -> 200, then it stays. */
static uint32_t next_count_percent(uint32_t percent)
{
    if (percent == 0) return 100;
    if (percent == 100) return 150;
    if (percent == 150) return 200;
    return percent;
}

/* BuildingBuildSpeed (0x42a9f0): the side's buildings of class 2 in its
   list (dying ones too), power, then SpeedHandicap / 100. */
int production_building_factor(const World *world, const Side *side)
{
    const Templates *templates = templates_of(world);
    uint32_t percent = 0;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const BuildingTemplate *template = &templates->buildings[side_object_const(side, i)->as.building.template_index];
        if (template->kind == BUILDING_KIND_CONSTRUCTION_YARD) percent = next_count_percent(percent);
    }
    percent = power_scaled(side, percent);
    return (int)((uint32_t)credits_speed_percent(production_level(world, side)) * percent / 100u);
}

/* Special id 6 (0x6cec1e, AT_HIGH_TECH) and 5 (0x6cec1d, HIGH_TECH). */
#define SPECIAL_ID_AT_HIGH_TECH 6
#define SPECIAL_ID_HIGH_TECH 5

/* UnitBuildSpeed (0x42a8e0): classes 9, 4 and 0xc build at 100 %, class
   0xa at 100 % only with full power, both without the power scaling;
   every other unit counts the side's buildings of its factory group
   (template +0x28 read as a byte, 0x42a950), and of the HIGH_TECH group
   too when that group is AT_HIGH_TECH (one way only), then the power
   scaling. Finally SpeedHandicap / 100. */
int production_unit_factor(const World *world, const Side *side, int template_index)
{
    const Templates *templates = templates_of(world);
    const UnitTemplate *template = &templates->units[template_index];
    int kind = template->special_kind;
    uint32_t percent = 0;
    if (kind == KIND_ORNITHOPTER || kind == KIND_SABOTEUR || kind == KIND_FREMEN) {
        percent = 100;    /* 0x42a928 */
    } else if (kind == KIND_DEATH_HAND) {
        percent = (uint32_t)side->power_ratio < 100 ? 0 : 100;
    } else {
        uint8_t group = (uint8_t)template->factory_type;
        uint8_t other = group == templates->special_ids[SPECIAL_ID_AT_HIGH_TECH] ? templates->special_ids[SPECIAL_ID_HIGH_TECH]
                                                                                 : group;
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            uint8_t building_group = templates->buildings[side_object_const(side, i)->as.building.template_index].type_id;
            if (building_group == group || building_group == other) percent = next_count_percent(percent);
        }
        percent = power_scaled(side, percent);
    }
    return (int)((uint32_t)credits_speed_percent(production_level(world, side)) * percent / 100u);
}

/* A building template whose tech byte +0x10 is 9 (the construction yards
   of the shipped Templates.bin) lets the side build (0x454e44). */
#define YARD_TECH_LEVEL 9
/* Progress of a finished record: refunds pay cost x progress / 0x5a00. */
#define REFUND_DIVISOR 0x5a00u
/* Special id 19 (0x6cec2b): the Death Hand missile's unit template. */
#define SPECIAL_ID_DEATH_HAND_TEMPLATE 19

/* Owner house masks (+0x04) of every building in the side's list, dying
   ones included, OR-ed per type id; true when one of them is a yard
   (0x454e27..0x454f00). */
static bool owned_house_masks(const World *world, const Side *side, uint8_t masks[TYPE_COUNT])
{
    const Templates *templates = templates_of(world);
    bool yard = false;
    memset(masks, 0, TYPE_COUNT);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const BuildingTemplate *template = &templates->buildings[side_object_const(side, i)->as.building.template_index];
        if (template->tech_level[0] == YARD_TECH_LEVEL) yard = true;
        if (template->type_id < TYPE_COUNT) masks[template->type_id] |= template->house_mask;
    }
    return yard;
}

static int clamp_low(int value) { return value > 0 ? value : 0; }
static int clamp_high(int value, int limit) { return value < limit ? value : limit; }

/* The side's base box (0x454e27..0x454ff4): every building widened by two
   tiles; when the top-left corner comes out at exactly (0, 0), the unit
   tiles widen it instead (x..x + 1, y..y + 1). Stored clamped to the map. */
static void update_base_box(const World *world, Side *side)
{
    const Templates *templates = templates_of(world);
    int width = world->map.width, height = world->map.height;
    int left = width, top = height, right = 0, bottom = 0;
    if (side_first(side, OBJECT_BUILDING) == NO_OBJECT) {
        left = 0;
        top = 0;
    }
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const Building *building = &side_object_const(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        int x = (building->x / 65536) / TILE_PIXELS, bottom_row = (building->y / 65536) / TILE_PIXELS;
        if (x - 2 < left) left = x - 2;
        if (x + (template->width_px >> 5) + 2 > right) right = x + (template->width_px >> 5) + 2;
        if (bottom_row - (template->height_px >> 5) - 2 < top) top = bottom_row - (template->height_px >> 5) - 2;
        if (bottom_row + 2 > bottom) bottom = bottom_row + 2;
    }
    if (left == 0 && top == 0) {
        left = width;
        top = height;
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
            const Unit *unit = &side_object_const(side, i)->as.unit;
            int x = (unit->x / 65536) / TILE_PIXELS, y = (unit->y / 65536) / TILE_PIXELS;
            if (x < left) left = x;
            if (x + 1 > right) right = x + 1;
            if (y < top) top = y;
            if (y + 1 > bottom) bottom = y + 1;
        }
    }
    side->base_top = (uint8_t)clamp_low(top);
    side->base_bottom = (uint8_t)clamp_high(bottom, height - 1);
    side->base_left = (uint8_t)clamp_low(left);
    side->base_right = (uint8_t)clamp_high(right, width - 1);
}

/* One dependency of a building template (0x45501a..0x455076): a type id
   of -1 fails the first dependency and passes the second. */
static bool building_dependency(const Side *side, const uint8_t masks[TYPE_COUNT], int type_id, uint8_t houses,
                                uint8_t level, bool first)
{
    if (type_id < 0 || type_id >= TYPE_COUNT) return !first;
    return (masks[type_id] & houses) != 0 && side->upgrade_level[type_id] >= level;
}

/* Templates that pass their dependencies and the tech level become
   available for good (0x45507c); nothing here takes it back. */
static void mark_available_buildings(const World *world, Side *side, const uint8_t masks[TYPE_COUNT])
{
    const Templates *templates = templates_of(world);
    for (int i = 0; i < templates->building_count; i++) {
        const BuildingTemplate *template = &templates->buildings[i];
        bool ok = building_dependency(side, masks, template->prerequisite1, template->prerequisite1_houses,
                                      template->prerequisite1_level, true);
        if (template->tech_level[0] > side->tech_level) ok = false;
        if (!building_dependency(side, masks, template->prerequisite2, template->prerequisite2_houses,
                                 template->prerequisite2_level, false)) ok = false;
        if (ok) side->building_available[i] = 1;
    }
}

/* The unit pass (0x4550c9) runs with or without a yard. */
static bool unit_available(const World *world, const Side *side, const uint8_t masks[TYPE_COUNT], const UnitTemplate *template)
{
    int factory = template->factory_type;
    if (factory < 0 || factory >= TYPE_COUNT) return false;
    if ((masks[factory] & template->factory_house_mask) == 0 || side->upgrade_level[factory] < template->factory_level) return false;
    int second = template->second_dependency;
    if (second >= 0 && second < TYPE_COUNT && masks[second] == 0) return false;
    if (template->tech_level > side->tech_level) return false;
    if (template->multiplayer_only) {
        /* 0x45512a: multiplayer units only in skirmish (and network)
           games, and among them the thumper only with the worms option */
        if (world->game_type != GAME_SKIRMISH) return false;
        if (template->special_kind == KIND_THUMPER && !world->worms_option) return false;
    }
    return true;
}

/* 0x4551c3..0x4552b2: a build whose icon went away is refunded
   cost x progress / 0x5a00 to cash and dropped; for the building record
   the level-0 cost, for every unit queue slot of a lost unit icon the
   unit cost. Only the record's type is cleared, as in the original. */
static void refund_lost_icons(World *world, Side *side, const int8_t old_buildings[TYPE_COUNT], const int8_t old_units[TYPE_COUNT])
{
    ProductionRecord *record = &side->building_build;
    for (int t = 0; t < TYPE_COUNT; t++) {
        if (old_buildings[t] < 0 || side->buildable_building[t] == old_buildings[t]) continue;
        if (record->type != t) continue;
        uint32_t cost = (uint32_t)production_building_cost(world, side, old_buildings[t], 0);
        credits_add_cash(side, (int32_t)(cost * (uint16_t)record->progress / REFUND_DIVISOR));
        record->type = -1;
    }
    for (int t = 0; t < TYPE_COUNT; t++) {
        if (old_units[t] < 0 || side->buildable_unit[t] == old_units[t]) continue;
        for (int slot = 0; slot < UNIT_QUEUE_SLOTS; slot++) {
            record = &side->unit_queue[slot];
            if (record->type != old_units[t]) continue;
            uint32_t cost = (uint32_t)production_unit_cost(world, side, old_units[t]);
            credits_add_cash(side, (int32_t)(cost * (uint16_t)record->progress / REFUND_DIVISOR));
            record->type = -1;
        }
    }
}

static bool icons_hold(const int8_t icons[TYPE_COUNT], int template_index)
{
    for (int t = 0; t < TYPE_COUNT; t++) {
        if (icons[t] == template_index) return true;
    }
    return false;
}

/* 0x4552ca: the local side hears DEATHPREPPING when the Death Hand's
   icon appears. */
static void announce_death_prepping(World *world, const Side *side, const int8_t old_units[TYPE_COUNT])
{
    int death_hand = templates_of(world)->special_ids[SPECIAL_ID_DEATH_HAND_TEMPLATE];
    if (side->index != world->local_side || death_hand == 0xff) return;
    if (!icons_hold(old_units, death_hand) && icons_hold(side->buildable_unit, death_hand)) {
        world_announce(world, side->index, MESSAGE_DEATH_PREPPING);
    }
}

void production_recompute_buildable(World *world, Side *side)
{
    /* BuildableSet (0x454d70). The sidebar holds the side's own version
       (MyVersionOfBuilding 0x455370 / MyVersionOfUnit 0x455490, one icon
       per type) of every type with an available template; the house
       masks of the dependencies are matched against the owners of the
       buildings the side actually has. */
    const Templates *templates = templates_of(world);
    int8_t old_buildings[TYPE_COUNT], old_units[TYPE_COUNT];
    memcpy(old_buildings, side->buildable_building, sizeof old_buildings);
    memcpy(old_units, side->buildable_unit, sizeof old_units);
    memset(side->buildable_building, -1, sizeof side->buildable_building);
    memset(side->buildable_unit, -1, sizeof side->buildable_unit);
    side->building_icon_count = 0;
    side->unit_icon_count = 0;
    uint8_t masks[TYPE_COUNT];
    bool yard = owned_house_masks(world, side, masks);
    update_base_box(world, side);
    if (yard) mark_available_buildings(world, side, masks);
    else memset(side->building_available, 0, sizeof side->building_available);
    for (int i = 0; i < templates->building_count; i++) {
        int type = templates->buildings[i].type_id;
        if (!side->building_available[i] || type >= TYPE_COUNT || side->buildable_building[type] >= 0) continue;
        int version = building_house_version(world, side, type);
        if (version < 0) continue;
        side->buildable_building[type] = (int8_t)version;
        side->building_icon_count++;
    }
    for (int i = 0; i < templates->unit_count; i++) {
        const UnitTemplate *template = &templates->units[i];
        int type = template->type_id;
        if (type >= TYPE_COUNT || side->buildable_unit[type] >= 0 || !unit_available(world, side, masks, template)) continue;
        int version = unit_house_version(world, side, type);
        if (version < 0) continue;
        side->buildable_unit[type] = (int8_t)version;
        side->unit_icon_count++;
    }
    refund_lost_icons(world, side, old_buildings, old_units);
    announce_death_prepping(world, side, old_units);
}

void production_local_announcements(World *world)
{
    /* the end of ProductionTick (0x42eb78), for the local side only */
    Side *side = &world->sides[world->local_side];
    /* 0x42eb8a: more unit icons or more building icons than last tick */
    if ((uint32_t)side->unit_icon_count > (uint32_t)side->announced_unit_icons
        || (uint32_t)side->building_icon_count > (uint32_t)side->announced_building_icons) {
        world_announce(world, side->index, MESSAGE_NEW_OPTIONS);
    }
    side->announced_unit_icons = side->unit_icon_count;
    side->announced_building_icons = side->building_icon_count;
    /* 0x42ebf2: checked every tick; the voice queue's 2000-tick interval
       spaces the warnings, so the first one comes the moment power drops */
    if ((uint32_t)side->power_ratio < 100 && (uint32_t)side->power_supply > 0) {
        world_announce(world, side->index, MESSAGE_LOW_POWER);
    }
    int refinery_type = templates_of(world)->special_ids[SPECIAL_ID_REFINERY_TYPE];
    if ((uint32_t)side->spice + 100 > (uint32_t)side->spice_capacity && refinery_type != 0xff
        && side->buildings_of_type[refinery_type] > 0) {
        world_announce(world, side->index, MESSAGE_SILOS_NEEDED);
    }
    /* 0x42eca4: LOWMONEY once when the real pools are empty (one-shot
       flag 0x50eff0), armed again at 100 credits */
    uint32_t money = (uint32_t)side->cash + (uint32_t)side->spice;
    if (money == 0) {
        if (!side->low_money_announced) {
            side->low_money_announced = true;
            world_announce(world, side->index, MESSAGE_LOW_MONEY);
        }
    } else if (money >= 100) {
        side->low_money_announced = false;
    }
}

void production_forget_new_options(Side *side)
{
    side->announced_unit_icons = side->unit_icon_count;
    side->announced_building_icons = side->building_icon_count;
}

/* ---- the production records ---- */

/* A pick fills a record (0x43da36, 0x43cffe, 0x43edb6): the type, the
   progress, the previous progress, both paid totals and the hold mark;
   the building pick also clears its pending-placement byte +0x2652d.
   Byte +0x11 of a unit entry (the launch mark) is not touched. */
static void start_record(ProductionRecord *record, int type)
{
    record->type = (int16_t)type;
    record->progress = 0;
    record->previous_progress = 0;
    record->paid_running_total = 0;
    record->paid = 0;
    record->on_hold = 0;
}

static uint16_t record_progress(const ProductionRecord *record)
{
    return (uint16_t)record->progress;
}

/* The float at 0x4c6378 (0x38360b61), 1 / 0x5a00 rounded to float. */
#define SLICE_SCALE 4.340277882874943e-05f

/* The money of one production step (0x42e6ad..0x42e75f, 0x42e84a..0x42e8e5,
   0x42ea52..0x42eb09): x = step x scale x cost in x87 extended precision
   (exact in a double for every step and price that fits the records), the
   charge is the truncated x plus the float total minus the whole credits
   paid, and the step that reaches 0x5a00 (a 32-bit sum) pays the rest.
   On a paid step the float total becomes (float)((float)x + total).
   Returns false (nothing changed) when Spend refuses. */
static bool pay_step(Side *side, ProductionRecord *record, uint32_t step, int32_t cost, int32_t *charge_out)
{
    double x = (double)step * (double)SLICE_SCALE * (double)cost;
    float slice = (float)x;
    int32_t charge = (int32_t)(x + (double)record->paid_running_total) - record->paid;
    if (step + record_progress(record) >= PROGRESS_COMPLETE) charge = cost - record->paid;
    if (!credits_take(side, charge)) return false;
    record->paid_running_total = (float)((double)slice + (double)record->paid_running_total);
    *charge_out = charge;
    return true;
}

/* A cancel's refund (0x43dbc6, 0x43d25c, 0x43eee2, 0x4551ea, 0x455289,
   0x42e9dc): price x progress / 0x5a00 in unsigned 32 bits, to the cash
   drip, whatever was really charged. */
static void refund_by_progress(Side *side, int32_t price, const ProductionRecord *record)
{
    uint32_t product = (uint32_t)record_progress(record) * (uint32_t)price;
    credits_add_cash(side, (int32_t)(product / (uint32_t)PROGRESS_COMPLETE));
}

/* The building record keeps the building type (the group); the original
   keeps the side's template of it, MyVersionOfBuilding's answer. */
static int building_record_template(const World *world, const Side *side, const ProductionRecord *record)
{
    return building_house_version(world, side, record->type);
}

/* ModelBuildBuildingPick (0x43da00): an empty record starts with the
   type, on hold with LOWMONEY (urgent) when the real pools are empty,
   else BUILDING; a busy record of any type is only resumed from hold,
   and only with money. */
bool production_pick_building(World *world, Side *side, int type_id)
{
    ProductionRecord *record = &side->building_build;
    /* 'buildingType >= kMaxAllowableBuildingTypes' ends the program */
    if (type_id < 0 || type_id >= TYPE_COUNT) return false;
    if (record->type < 0) {
        start_record(record, type_id);
        record->placement_pending = 0;    /* +0x2652d */
        if (credits_real(side) == 0) {
            record->on_hold = 1;
            world_announce(world, side->index, MESSAGE_LOW_MONEY_AT_ONCE);
            return true;
        }
        world_announce(world, side->index, MESSAGE_BUILDING);
        return true;
    }
    if (!record->on_hold || credits_real(side) == 0) return false;    /* 0x43dac8 */
    record->on_hold = 0;
    world_announce(world, side->index, MESSAGE_BUILDING);
    return true;
}

/* ModelBuildBuildingCancel (0x43db30): a running, unfinished record goes
   on hold (ONHOLD); a held or finished one is refunded by progress at the
   record's own price and emptied (only its type), CANCELLED. */
void production_cancel_building(World *world, Side *side, int type_id)
{
    ProductionRecord *record = &side->building_build;
    if (type_id != record->type) return;    /* 0x43db52 */
    if (!record->on_hold && record_progress(record) < PROGRESS_COMPLETE) {
        record->on_hold = 1;
        world_announce(world, side->index, MESSAGE_ON_HOLD);
        return;
    }
    if (record->type < 0) return;    /* 'Invalid index' ends the program */
    int template_index = building_record_template(world, side, record);
    if (template_index >= 0) refund_by_progress(side, production_building_cost(world, side, template_index, 0), record);
    record->type = -1;
    world_announce(world, side->index, MESSAGE_CANCELLED);
}

bool production_place_building(World *world, Side *side, int type_id, int x, int y)
{
    /* order 38 (0x44018c): the order's building is placed whatever the
       record holds; the record's pending mark goes first, its type before
       ModelAddBuilding (a building refused by the unit limit is lost) */
    ProductionRecord *record = &side->building_build;
    int template_index = building_house_version(world, side, type_id);
    if (template_index < 0) return false;
    const BuildingTemplate *template = &templates_of(world)->buildings[template_index];
    record->placement_pending = 0;
    if (template->kind == BUILDING_KIND_CONCRETE) {
        record->type = -1;
        building_lay_concrete(world, side->index, template_index, template->solid_mask, x, y);
        if (side->index == world->local_side) world_sound_at(world, SOUND_BUILD_CONCRETE, x, y);    /* S_BUILDCONC, 0x44020a */
        return true;
    }
    /* a footprint that filled up in the meantime leaves the finished
       building waiting, silently; "can't build" is the interface's answer
       to an invalid click (0x42cce2) */
    if (!building_footprint_free(world, template_index, x, y)) return false;
    record->type = -1;
    bool placed = building_spawn(world, side->index, template_index, x, y, false, false, false) != NO_OBJECT;
    if (side->index == world->local_side) world_sound_at(world, SOUND_BUILD_UP, x, y);    /* S_BUILDUP, 0x440260, placed or not */
    return placed;
}

/* Palace items are produced side by side with everything else (0x42aff7). */
static bool is_palace_item(int kind)
{
    return kind == KIND_ORNITHOPTER || kind == KIND_DEATH_HAND || kind == KIND_SABOTEUR || kind == KIND_FREMEN;
}

bool production_can_build_unit(const World *world, const Side *side, int template_index)
{
    /* CanUnitBeBuilt (0x42afb0, flag 1): a factory trains one unit at a
       time, so a unit waits while another unit of the same factory type is
       in the queue, finished or not; palace items are exempt */
    const Templates *templates = templates_of(world);
    const UnitTemplate *template = &templates->units[template_index];
    if (is_palace_item(template->special_kind)) return true;
    for (int i = 0; i < UNIT_QUEUE_SLOTS; i++) {
        int queued = side->unit_queue[i].type;
        if (queued < 0) continue;
        const UnitTemplate *other = &templates->units[queued];
        if (other->factory_type == template->factory_type && !is_palace_item(other->special_kind)) return false;
    }
    return true;
}

void production_charge_palace_items(World *world, Side *side)
{
    /* 0x42e550, every tick for every side: each palace item of the sidebar
       is picked (order 39 0x43cf80 directly), so the air strike, the
       saboteur, the Fremen and the Death Hand charge on their own and
       start again after use */
    const Templates *templates = templates_of(world);
    for (int type = 0; type < TYPE_COUNT; type++) {
        int template_index = side->buildable_unit[type];
        if (template_index < 0 || !is_palace_item(templates->units[template_index].special_kind)) continue;
        production_pick_unit(world, side, template_index);
    }
}

/* ModelBuildUnitPick (0x43cf80): a template already in one of the ten
   entries is only resumed (from hold, with money unless the unit is free;
   TRAINING or BUILDING for any class); a new one needs CanUnitBeBuilt and
   the first entry whose type is -1, starts on hold without money
   (LOWMONEY) and is announced, palace items silently. */
bool production_pick_unit(World *world, Side *side, int template_index)
{
    if (template_index < 0 || template_index >= templates_of(world)->unit_count) return false;
    const UnitTemplate *template = &templates_of(world)->units[template_index];
    for (int i = 0; i < UNIT_QUEUE_SLOTS; i++) {
        ProductionRecord *record = &side->unit_queue[i];
        if (record->type != template_index) continue;
        /* 0x43d13f */
        if (!record->on_hold) return false;
        if (credits_real(side) == 0 && template->cost != 0) return false;
        record->on_hold = 0;
        world_announce(world, side->index, template->infantry ? MESSAGE_TRAINING : MESSAGE_BUILDING);
        return true;
    }
    if (!production_can_build_unit(world, side, template_index)) return false;
    int free_entry = 0;
    while (free_entry < UNIT_QUEUE_SLOTS && side->unit_queue[free_entry].type != -1) free_entry++;
    if (free_entry >= UNIT_QUEUE_SLOTS) return false;    /* 'MAX_BUILDABLE_UNITS exceeded' ends the program */
    ProductionRecord *record = &side->unit_queue[free_entry];
    start_record(record, template_index);
    bool silent = is_palace_item(template->special_kind);
    if (credits_real(side) == 0) {
        record->on_hold = 1;
        if (!silent) world_announce(world, side->index, MESSAGE_LOW_MONEY_AT_ONCE);
        return true;
    }
    if (!silent) world_announce(world, side->index, template->infantry ? MESSAGE_TRAINING : MESSAGE_BUILDING);
    return true;
}

/* ModelBuildUnitCancel (0x43d1c0): only entries 0..7 are searched; a
   running entry short of 0x5a00 goes on hold, a held or finished one is
   refunded by progress and emptied (only its type). */
void production_cancel_unit(World *world, Side *side, int template_index)
{
    for (int i = 0; i < 8; i++) {
        ProductionRecord *record = &side->unit_queue[i];
        if (record->type != template_index) continue;
        if (!record->on_hold && record_progress(record) != PROGRESS_COMPLETE) {
            record->on_hold = 1;
            world_announce(world, side->index, MESSAGE_ON_HOLD);
            return;
        }
        refund_by_progress(side, production_unit_cost(world, side, template_index), record);
        record->type = -1;
        world_announce(world, side->index, MESSAGE_CANCELLED);
        return;
    }
}

/* ModelUpgradePick (0x43ed70): refused unless CanUpgrade; an empty
   record starts (on hold with LOWMONEY without money), a busy one is only
   resumed from hold with money; BUILDUPGRADE. The original keeps the
   side's template of the group in the record (0x43edc4); the port keeps
   the group, which names it. */
bool production_pick_upgrade(World *world, Side *side, int type_id)
{
    ProductionRecord *record = &side->upgrade_build;
    if (type_id >= TYPE_COUNT) return false;    /* 'buildingGroupType >= ...' ends the program */
    if (!production_can_upgrade(world, side, type_id)) return false;
    if (record->type < 0) {
        start_record(record, type_id);
        if (credits_real(side) == 0) {
            record->on_hold = 1;
            world_announce(world, side->index, MESSAGE_LOW_MONEY_AT_ONCE);
            return true;
        }
        world_announce(world, side->index, MESSAGE_BUILD_UPGRADE);
        return true;
    }
    if (!record->on_hold || credits_real(side) == 0) return false;    /* 0x43ee4a */
    record->on_hold = 0;
    world_announce(world, side->index, MESSAGE_BUILD_UPGRADE);
    return true;
}

/* ModelUpgradeCancel (0x43eeb0): no progress test; a held upgrade is
   refunded and emptied (only its type, CANCELLED), a running one goes on
   hold (ONHOLD). */
void production_cancel_upgrade(World *world, Side *side, int type_id)
{
    ProductionRecord *record = &side->upgrade_build;
    if (type_id != record->type) return;    /* 0x43eecd */
    if (record->on_hold) {
        int template_index = building_house_version(world, side, record->type);
        if (template_index >= 0) {
            /* 0x43eee2: the order's parameter is the slot's template index
               (0x42e1a4), and the level is read with it as if it were the
               group, so the price is that of the level after
               upgrade_level[template index] (original defect, kept as
               original, docs/KNOWN-DIFFERENCES.md) */
            int level = side->upgrade_level[template_index] + 1;
            refund_by_progress(side, production_building_cost(world, side, template_index, level), record);
        }
        record->type = -1;
        world_announce(world, side->index, MESSAGE_CANCELLED);
        return;
    }
    record->on_hold = 1;
    world_announce(world, side->index, MESSAGE_ON_HOLD);
}

/* The primary factories 0x42ab00 tries for a unit's factory type id
   (+0x28), in its order of tests (0x42ab33 .. 0x42ac42): the type id is
   compared with special ids (0x6cec18 + id) and each match names primary
   slots (+0x26098 + 2 * slot) to try in turn. */
typedef struct FactoryRoute {
    int special_id;
    int kinds[3];      /* building kinds in the order tried, 0 = none */
} FactoryRoute;

static const FactoryRoute FACTORY_ROUTES[] = {
    {3, {BUILDING_KIND_LIGHT_FACTORY, 0, 0}},                                   /* 0x6cec1b -> 0x2609a */
    {4, {BUILDING_KIND_HEAVY_FACTORY, 0, 0}},                                   /* 0x6cec1c -> 0x2609c */
    {5, {BUILDING_KIND_HIGH_TECH, BUILDING_KIND_ATREIDES_HIGH_TECH, 0}},        /* 0x6cec1d -> 0x2609e, 0x260a0 */
    {6, {BUILDING_KIND_HIGH_TECH, BUILDING_KIND_ATREIDES_HIGH_TECH, 0}},        /* 0x6cec1e */
    {2, {BUILDING_KIND_WOR, 0, 0}},                                             /* 0x6cec1a -> 0x260a4 */
    {1, {BUILDING_KIND_BARRACKS, 0, 0}},                                        /* 0x6cec19 -> 0x260a2 */
    {10, {BUILDING_KIND_PALACE_C, BUILDING_KIND_PALACE_A, BUILDING_KIND_PALACE_B}}, /* 0x6cec22 -> 0x260a8, 0x260aa, 0x260ac */
    {11, {BUILDING_KIND_PALACE_A, BUILDING_KIND_PALACE_C, BUILDING_KIND_PALACE_B}}, /* 0x6cec23 -> 0x260aa, 0x260a8, 0x260ac */
    {12, {BUILDING_KIND_PALACE_B, BUILDING_KIND_PALACE_A, BUILDING_KIND_PALACE_C}}, /* 0x6cec24 -> 0x260ac, 0x260aa, 0x260a8 */
};

static uint16_t primary_of_kind(const Side *side, int kind)
{
    int slot = building_primary_slot(kind);
    return slot >= 0 ? side->primary[slot] : NO_OBJECT;
}

/* The primary factory 0x42ab00 starts from: the first route whose special
   id equals the type id, its first primary that exists. Any other type id
   only warns ("Unit expects to arrive from unknown building type") and has
   no factory at all, not even through the list search; FR NON STEALTH
   (factory type 5, the Fremen barracks) is such a unit (recorded in
   docs/KNOWN-DIFFERENCES.md as kept as original). */
static uint16_t primary_factory_for(const World *world, const Side *side, const UnitTemplate *template)
{
    const Templates *templates = templates_of(world);
    for (size_t r = 0; r < sizeof FACTORY_ROUTES / sizeof FACTORY_ROUTES[0]; r++) {
        const FactoryRoute *route = &FACTORY_ROUTES[r];
        if (template->factory_type != templates->special_ids[route->special_id]) continue;
        for (int k = 0; k < 3 && route->kinds[k] != 0; k++) {
            uint16_t factory = primary_of_kind(side, route->kinds[k]);
            if (factory != NO_OBJECT) return factory;
        }
        return NO_OBJECT;
    }
    return NO_OBJECT;
}

/* One candidate factory of 0x42ab00: owner mask against the unit's factory
   house mask; when spawning, the exit tile must be free of 0x3e8. */
static bool factory_serves(World *world, Side *side, uint16_t index, const UnitTemplate *unit, bool spawn,
                           int *exit_x, int *exit_y, int *waypoint_x, int *waypoint_y)
{
    const Building *building = &side_object(side, index)->as.building;
    const BuildingTemplate *template = &templates_of(world)->buildings[building->template_index];
    if (!(template->house_mask & unit->factory_house_mask)) return false;
    *exit_x = building_tile_x(building) + template->exit_x;
    *exit_y = building_tile_y(world, building) + template->exit_y;
    *waypoint_x = building_tile_x(building) + template->exit2_x;
    *waypoint_y = building_tile_y(world, building) + template->exit2_y;
    if (!spawn) return true;
    return map_contains(&world->map, *exit_x, *exit_y) && !(map_cell(&world->map, *exit_x, *exit_y)->flags & OCCUPANCY_MASK);
}

uint16_t production_find_factory(World *world, Side *side, int template_index, bool spawn, FactoryExit *exit)
{
    const Templates *templates = templates_of(world);
    const UnitTemplate *template = &templates->units[template_index];
    uint16_t factory = primary_factory_for(world, side, template);
    if (factory == NO_OBJECT) return NO_OBJECT;
    /* 0x42ac9e: the primary serves when its owner mask meets the unit's
       factory house mask (+0x2c) and, when spawning, its exit tile is free
       of 0x3e8; otherwise the side's buildings are searched in list order
       for one of the unit's factory type (+0x28) that passes the same tests
       (0x42ada8 .. 0x42aef7) */
    FactoryExit found = {0, 0, 0, 0};
    if (factory_serves(world, side, factory, template, spawn, &found.exit_x, &found.exit_y, &found.waypoint_x,
                       &found.waypoint_y)) {
        if (exit) *exit = found;
        return factory;
    }
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *other = &side_object(side, i)->as.building;
        if (templates->buildings[other->template_index].type_id != template->factory_type) continue;
        if (factory_serves(world, side, i, template, spawn, &found.exit_x, &found.exit_y, &found.waypoint_x,
                           &found.waypoint_y)) {
            if (exit) *exit = found;
            return i;
        }
    }
    return NO_OBJECT;
}

/* The building record of DoIconBuild (0x42e670..0x42e7d4). */
static void tick_building_record(World *world, Side *side)
{
    ProductionRecord *record = &side->building_build;
    if (record->type < 0 || record_progress(record) >= PROGRESS_COMPLETE || record->on_hold) return;
    int template_index = building_record_template(world, side, record);
    if (template_index < 0) return;    /* MyVersionOfBuilding's error ends the program */
    uint32_t speed = (uint32_t)production_building_factor(world, side);
    uint32_t step = (uint32_t)templates_of(world)->buildings[template_index].build_step[0] * speed / 100u;
    int32_t cost = production_building_cost(world, side, template_index, 0);
    int32_t charge;
    if (!pay_step(side, record, step, cost, &charge)) return;
    uint16_t old = record_progress(record);
    record->paid += charge;
    record->previous_progress = (int16_t)old;
    uint16_t next = (uint16_t)(old + step);
    record->progress = (int16_t)next;
    if (next >= PROGRESS_COMPLETE) {
        record->progress = PROGRESS_COMPLETE;
        world_announce(world, side->index, MESSAGE_BUILD_READY);
    }
}

/* A finished unit leaves its factory (0x42ee56, 0x42ed72): FindExitBuilding
   with the exit test; ModelAddUnit's answer is not looked at, the entry is
   emptied and UNITREADY said whenever a factory was found. Returns false
   when every exit is blocked. */
static bool place_finished_unit(World *world, Side *side, ProductionRecord *record)
{
    FactoryExit exit;
    if (production_find_factory(world, side, record->type, true, &exit) == NO_OBJECT) return false;
    unit_spawn(world, side->index, record->type, exit.exit_x, exit.exit_y, exit.waypoint_x, exit.waypoint_y, 0, 0);
    record->type = -1;
    world_announce(world, side->index, MESSAGE_UNIT_READY);
    return true;
}

/* The local side's text line for a charged palace item (0x42e921..0x42e98d). */
static void announce_palace_text(World *world, const Side *side, const char *key)
{
    if (side->index != world->local_side) return;
    int text = uib_find_key_nocase(&world->data->text, key);
    if (text >= 0) world_announce_text(world, text);
}

/* One unit entry of DoIconBuild (0x42e7e8..0x42e995, 0x42ed1d..0x42ef05). */
static void tick_unit_record(World *world, Side *side, ProductionRecord *record)
{
    if (record->type < 0) return;
    const UnitTemplate *template = &templates_of(world)->units[record->type];
    uint16_t factory_index = production_find_factory(world, side, record->type, false, NULL);
    if (factory_index == NO_OBJECT) {
        record->type = -1;    /* 0x42eeff: dropped without a refund */
        return;
    }
    Building *factory = &side_object(side, factory_index)->as.building;
    if (record->on_hold) {
        factory->flags &= ~(uint32_t)BUILDING_FACTORY_BUSY;    /* 0x42eef6 */
        return;
    }
    int kind = template->special_kind;
    if (record_progress(record) >= PROGRESS_COMPLETE) {
        /* 0x42ee16: finished on an earlier tick */
        if (record_progress(record) != PROGRESS_COMPLETE) {
            factory->flags &= ~(uint32_t)BUILDING_FACTORY_BUSY;
            return;
        }
        if (is_palace_item(kind)) return;    /* charged, waits for its launch */
        place_finished_unit(world, side, record);    /* the busy flag stays */
        return;
    }
    if (kind != KIND_DEATH_HAND) factory->flags |= BUILDING_FACTORY_BUSY;    /* 0x42e846 */
    uint32_t speed = (uint32_t)production_unit_factor(world, side, record->type);
    uint32_t step = (uint32_t)template->build_step * speed / 100u;
    int32_t cost = production_unit_cost(world, side, record->type);
    int32_t charge;
    if (!pay_step(side, record, step, cost, &charge)) return;
    record->paid += charge;
    record->previous_progress = record->progress;
    uint16_t next = (uint16_t)(record_progress(record) + step);
    record->progress = (int16_t)next;
    if (next < PROGRESS_COMPLETE) return;
    record->progress = PROGRESS_COMPLETE;
    if (kind == KIND_ORNITHOPTER) {
        announce_palace_text(world, side, "AirStrikeReady");
    } else if (kind == KIND_SABOTEUR) {
        announce_palace_text(world, side, "SaboteurReady");
    } else if (kind == KIND_FREMEN) {
        announce_palace_text(world, side, "FremenReady");
    } else if (kind == KIND_DEATH_HAND) {
        world_announce(world, side->index, MESSAGE_DEATH_READY);
    } else {
        place_finished_unit(world, side, record);
        factory->flags &= ~(uint32_t)BUILDING_FACTORY_BUSY;    /* 0x42ee09, placed or not */
    }
}

/* The upgrade record of DoIconBuild (0x42e9ab..0x42eb5e). */
static void tick_upgrade_record(World *world, Side *side)
{
    ProductionRecord *record = &side->upgrade_build;
    if (record->type < 0) return;
    int group = record->type;
    int template_index = building_house_version(world, side, group);
    if (template_index < 0) return;    /* MyVersionOfBuilding's error ends the program */
    if (side->buildings_of_type[group] == 0) {
        /* every building of the group is gone: refunded by progress, dropped */
        int32_t price = production_building_cost(world, side, template_index, side->upgrade_level[group] + 1);
        refund_by_progress(side, price, record);
        record->type = -1;
        return;
    }
    if (record_progress(record) >= PROGRESS_COMPLETE || record->on_hold) return;
    int level = side->upgrade_level[group];
    /* the step is the template dword +0x30 + level * 4, not scaled */
    const BuildingTemplate *template = &templates_of(world)->buildings[template_index];
    uint32_t step = (uint32_t)building_price_dword(template, 5 + level);
    int32_t cost = production_building_cost(world, side, template_index, level + 1);
    int32_t charge;
    if (!pay_step(side, record, step, cost, &charge)) return;
    uint16_t old = record_progress(record);
    record->previous_progress = (int16_t)old;
    record->paid += charge & 0xffff;    /* 0x42eb19: only the low 16 bits */
    uint16_t next = (uint16_t)(old + step);
    record->progress = (int16_t)next;    /* not clamped */
    if (next >= PROGRESS_COMPLETE) {
        side->upgrade_level[group]++;
        record->type = -1;
        production_recompute_buildable(world, side);
    }
}

/* DoIconBuild (0x42e650) for one side: the building record, the ten unit
   entries in order, then the upgrade record. */
void production_tick(World *world, Side *side)
{
    tick_building_record(world, side);
    for (int i = 0; i < UNIT_QUEUE_SLOTS; i++) tick_unit_record(world, side, &side->unit_queue[i]);
    tick_upgrade_record(world, side);
}

void production_repairs(World *world, Side *side)
{
    /* DoRepairs (0x4327d0): BuildingRepairValue hit points per pass for
       (level-0 cost x value / 2) / max hp credits, at least 1, tested
       against the real pools; the payment's result is not looked at. A
       repair the side cannot pay, or one that reaches full health,
       switches itself off at once. No activity animation. */
    const Templates *templates = templates_of(world);
    int32_t repair = world->data->vars.building_repair_value;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (!(building->flags & BUILDING_REPAIR_ON)) continue;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        if (building->hit_points >= template->hit_points) {
            building->flags &= ~(uint32_t)BUILDING_REPAIR_ON;
            continue;
        }
        uint32_t cost = ((uint32_t)production_building_cost(world, side, building->template_index, 0) * (uint32_t)repair >> 1)
                      / (uint32_t)template->hit_points;
        if (cost < 1) cost = 1;
        if (cost > credits_real(side)) {
            building->flags &= ~(uint32_t)BUILDING_REPAIR_ON;
            continue;
        }
        credits_take(side, (int32_t)cost);
        building->hit_points += repair;
        if (building->hit_points >= template->hit_points) {
            building->hit_points = template->hit_points;
            building->flags &= ~(uint32_t)BUILDING_REPAIR_ON;
        }
    }
}

/* 0x42a7f0(side, kind): the side owns a building of the kind. */
static bool side_has_kind(const World *world, const Side *side, int kind)
{
    const Templates *templates = templates_of(world);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        if (templates->buildings[side_object_const(side, i)->as.building.template_index].kind == kind) return true;
    }
    return false;
}

/* 0x4328c0 (local side only): the ratio against the one the power bar
   showed last (0xffff after loading: silent). Falling below 100 % plays
   S_POWERDOWN; rising to 100 % plays S_RADARONLINE when an outpost stands,
   else S_POWERUP; at full power an outpost that has not announced itself
   yet (a new outpost, or one owned at the start) plays S_RADARONLINE once
   (flag 0x50eff1, cleared while there is no outpost). */
static void power_transition_sounds(World *world, Side *side)
{
    int32_t shown = side->shown_power_ratio;
    int32_t ratio = side->power_ratio;
    if (shown != POWER_RATIO_UNSHOWN) {
        if (ratio < 100 && shown >= 100) world_announce(world, side->index, MESSAGE_POWER_DOWN);
        if (ratio >= 100) {
            bool outpost = side_has_kind(world, side, BUILDING_KIND_OUTPOST);
            if (shown < 100) {
                if (outpost) {
                    world_announce(world, side->index, MESSAGE_RADAR_ONLINE);
                    world->radar_announced = true;
                } else {
                    world_announce(world, side->index, MESSAGE_POWER_UP);
                }
            } else if (!outpost) {
                world->radar_announced = false;
            } else if (!world->radar_announced) {
                world_announce(world, side->index, MESSAGE_RADAR_ONLINE);
                world->radar_announced = true;
            }
        }
    }
    /* the power bar (0x40d1e4) remembers the ratio it drew, at most its height */
    side->shown_power_ratio = ratio < POWER_BAR_HEIGHT ? ratio : POWER_BAR_HEIGHT;
}

/* UpdatePower (0x455920): producers (template +0x3c negative) give |power|
   scaled by their whole hit point percentage, both divisions unsigned and
   truncating; consumers take their full value; every building in the list
   counts, dying ones included. Anything produced adds 200 to both sums; no
   use gives 200 %, no buildings at all 0 %. */
void production_update_power(World *world, Side *side)
{
    const Templates *templates = templates_of(world);
    uint32_t made = 0, used = 0;
    bool any = false;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        any = true;
        if (template->power < 0) {
            /* a template with 0 hit points divides by zero in the original
               (docs/KNOWN-DIFFERENCES.md) */
            uint32_t maximum = template->hit_points != 0 ? (uint32_t)template->hit_points : 1u;
            uint32_t percent = (uint32_t)building->hit_points * 100u / maximum;
            made += (uint32_t)(-template->power) * percent / 100u;
        } else {
            used += (uint32_t)template->power;
        }
    }
    if (made != 0) {
        made += 200;
        used += 200;
    }
    side->power_supply = (int32_t)made;
    side->power_demand = (int32_t)used;
    if (!any) side->power_ratio = 0;
    else side->power_ratio = used == 0 ? 200 : (int32_t)(made * 100u / used);
    if (side->index == world->local_side) power_transition_sounds(world, side);
}

/* ---- starport ---- */

void production_starport_offers(World *world, Side *side)
{
    const Templates *templates = templates_of(world);
    int count = 0;
    for (int i = 0; i < STARPORT_OFFERS; i++) side->starport_offers[i] = 0xff;
    for (int type = 0; type < TYPE_COUNT && count < STARPORT_OFFERS; type++) {
        int version = unit_house_version(world, side, type);
        if (version < 0 || !templates->units[version].starport) continue;
        side->starport_offers[count++] = (uint8_t)version;
    }
    /* the eight upgrade slots: every building type with a tech level for upgrade
       level 1 (template +0x11 != 0xff), in template order, once per type */
    bool listed[TYPE_COUNT] = {false};
    count = 0;
    for (int i = 0; i < STARPORT_OFFERS; i++) side->starport_upgrades[i] = 0xff;
    for (int i = 0; i < templates->building_count && count < STARPORT_OFFERS; i++) {
        const BuildingTemplate *template = &templates->buildings[i];
        if (template->tech_level[1] == 0xff || template->type_id >= TYPE_COUNT || listed[template->type_id]) continue;
        listed[template->type_id] = true;
        side->starport_upgrades[count++] = template->type_id;
    }
}

bool production_can_upgrade(const World *world, const Side *side, int type_id)
{
    if (type_id < 0 || type_id >= TYPE_COUNT || side->buildings_of_type[type_id] == 0) return false;
    int level = side->upgrade_level[type_id];
    if (level >= 3) return false;
    int template_index = building_house_version(world, side, type_id);
    if (template_index < 0) return false;
    return templates_of(world)->buildings[template_index].tech_level[level + 1] <= side->tech_level;
}

static bool starport_order_open(const Side *side)
{
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) {
        if (side->starport_ordered[i] != 0) return true;
    }
    return false;
}

void production_starport_tick(World *world, Side *side)
{
    /* 0x456ce0 for the phase side. The original fills all eight offer
       slots with the shipped data; the port skips empty ones. A price of
       variation 0 would divide by zero in the original. */
    const GameVars *vars = &world->data->vars;
    if (side->starport_timer > 0) {
        side->starport_timer--;
    } else {
        /* 0x456cf7: prices are frozen while anything is ordered, and the
           stock timer waits with them */
        if (starport_order_open(side)) return;
        for (int i = 0; i < STARPORT_OFFERS; i++) {
            int template_index = side->starport_offers[i];
            if (template_index == 0xff) continue;
            uint32_t cost = (uint32_t)production_unit_cost(world, side, template_index);
            uint32_t variation = cost * (uint32_t)vars->starport_cost_variation_percent / 100;
            side->starport_price[template_index] = variation > 0
                ? (int32_t)(cost + rng_next(&world->rng) % variation - variation) : (int32_t)cost;
        }
        side->starport_timer = vars->starport_update_delay / 8;
    }
    if (side->stock_timer > 0) {
        side->stock_timer--;
        return;
    }
    for (int i = 0; i < STARPORT_OFFERS; i++) {
        int template_index = side->starport_offers[i];
        if (template_index == 0xff) continue;
        /* 0x456db4: a random number only for an offer below 5 in stock */
        if ((uint32_t)side->starport_stock[template_index] >= STARPORT_MAX_STOCK) continue;
        if ((rng_next(&world->rng) & 100) <= (uint32_t)vars->starport_stock_increase_prob) side->starport_stock[template_index]++;
    }
    side->stock_timer = vars->starport_stock_increase_delay / 8;
}

static int starport_ordered_total(const Side *side)
{
    int total = 0;
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) total += side->starport_ordered[i];
    return total;
}

bool production_starport_pick(World *world, Side *side, int template_index)
{
    if (starport_ordered_total(side) >= STARPORT_MAX_TOTAL) return false;
    if (side->starport_ordered[template_index] >= STARPORT_MAX_PER_TYPE) return false;
    if (side->starport_stock[template_index] <= 0) return false;
    int32_t price = side->starport_price[template_index];
    if (!credits_take(side, price)) {
        world_announce(world, side->index, MESSAGE_LOW_MONEY_AT_ONCE);    /* 0x43eab1..0x43eab9: no interval */
        return false;
    }
    side->starport_stock[template_index]--;
    side->starport_ordered[template_index]++;
    side->starport_order_total += price;
    return true;
}

void production_starport_unpick(World *world, Side *side, int template_index)
{
    (void)world;
    if (side->starport_ordered[template_index] <= 0) return;
    side->starport_ordered[template_index]--;
    side->starport_stock[template_index]++;
    credits_add_cash(side, side->starport_price[template_index]);
    side->starport_order_total -= side->starport_price[template_index];
}

void production_starport_refund(World *world, Side *side)
{
    /* 0x4579e0: the stored order total goes back as cash and is cleared;
       counts and stock stay. As the purchase never clears the total
       (0x43eb70), money of delivered purchases comes back too. */
    (void)world;
    if (side->starport_order_total == 0) return;
    credits_add_cash(side, side->starport_order_total);
    side->starport_order_total = 0;
}

void production_starport_cancel(World *world, Side *side)
{
    /* order 44 (0x43ed10): every pick back to stock, its price as cash */
    (void)world;
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) {
        side->starport_stock[i] += side->starport_ordered[i];
        credits_add_cash(side, side->starport_price[i] * side->starport_ordered[i]);
        side->starport_ordered[i] = 0;
    }
    side->starport_order_total = 0;
}

bool production_starport_purchase(World *world, Side *side)
{
    /* order 43 (0x43eb70): without a primary starport only the total is
       refunded; otherwise the picks in template order go into a frigate
       delivery due after StarportFrigateDelay, its cell chosen on
       arrival. The order total is not cleared (original defect). The
       order is silent: S_PORTORDER is the ORDER button's (0x42c58d). */
    if (side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == NO_OBJECT) {
        production_starport_refund(world, side);
        return false;
    }
    uint8_t units[DELIVERY_UNITS];
    int count = 0;
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) {
        for (int n = 0; n < side->starport_ordered[i] && count < DELIVERY_UNITS - 1; n++) {
            units[count++] = (uint8_t)i;
        }
        side->starport_ordered[i] = 0;
    }
    if (count == 0) return false;
    units[count] = 0xff;
    delivery_add(world, side, 0, 0, DELIVERY_FRIGATE, 0, units, (int32_t)world->ticks + world->data->vars.starport_frigate_delay);
    side->starport_order_pending = true;
    return true;
}
