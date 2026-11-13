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

/* Defined with the production records below. */
static void refund_by_progress(Side *side, int32_t price, const ProductionRecord *record);

/* MyVersionOfBuilding (0x455370) with its "not listed" argument: 0xff when
   a building icon of the group is already in the list; group 0xff gives
   template 0. Otherwise the last template of the group whose owner mask
   holds the side's house, else the first; none is the fatal 'didn't find
   a building', answered 0xff (nothing added) here. */
static int my_version_of_building(const World *world, const Side *side, int group, bool not_listed)
{
    const Templates *templates = templates_of(world);
    if (group == 0xff) return 0;
    if (not_listed) {
        for (int k = 0; k < side->building_icon_count; k++) {
            if (templates->buildings[side->building_icons[k]].type_id == group) return 0xff;
        }
    }
    int found = building_house_version(world, side, group);
    return found < 0 ? 0xff : found;
}

/* MyVersionOfUnit (0x455490) with "not listed": as the building twin, but
   without the early answer for group 0xff ('didn't find a unit' is fatal). */
static int my_version_of_unit(const World *world, const Side *side, int group, bool not_listed)
{
    const Templates *templates = templates_of(world);
    if (not_listed) {
        for (int k = 0; k < side->unit_icon_count; k++) {
            if (templates->units[side->unit_icons[k]].type_id == group) return 0xff;
        }
    }
    int found = unit_house_version(world, side, group);
    return found < 0 ? 0xff : found;
}

/* AddBuildingIcon (0x4555a0): appends a template unless it is 0xff; more
   than 60 is the fatal 'Too many building icons' (refused here). The
   per-group map the interface reads follows the list. */
static void add_building_icon(const World *world, Side *side, int template_index)
{
    if (template_index == 0xff) return;
    if (side->building_icon_count >= ICON_LIST_SIZE) return;
    side->building_icons[side->building_icon_count++] = (uint8_t)template_index;
    int group = templates_of(world)->buildings[template_index].type_id;
    if (group < TYPE_COUNT) side->buildable_building[group] = (int8_t)template_index;
}

/* AddUnitIcon (0x4555f0), the same for the unit list. */
static void add_unit_icon(const World *world, Side *side, int template_index)
{
    if (template_index == 0xff) return;
    if (side->unit_icon_count >= ICON_LIST_SIZE) return;
    side->unit_icons[side->unit_icon_count++] = (uint8_t)template_index;
    int group = templates_of(world)->units[template_index].type_id;
    if (group < TYPE_COUNT) side->buildable_unit[group] = (int8_t)template_index;
}

static bool list_holds(const uint8_t *list, int count, int template_index)
{
    for (int k = 0; k < count; k++) {
        if (list[k] == template_index) return true;
    }
    return false;
}

/* 0x455188..0x4552c4: an old icon missing from the new list refunds its
   production by progress at the price (not at the money charged) and
   empties it: the building record when it holds that template, every unit
   entry of that template. Only the types are cleared. */
static void refund_lost_icons(World *world, Side *side, const uint8_t *old_buildings, int old_building_count,
                              const uint8_t *old_units, int old_unit_count)
{
    ProductionRecord *record = &side->building_build;
    for (int i = 0; i < old_building_count; i++) {
        if (list_holds(side->building_icons, side->building_icon_count, old_buildings[i])) continue;
        if (record->type < 0 || record->type != old_buildings[i]) continue;
        refund_by_progress(side, production_building_cost(world, side, old_buildings[i], 0), record);
        record->type = -1;
    }
    for (int i = 0; i < old_unit_count; i++) {
        if (list_holds(side->unit_icons, side->unit_icon_count, old_units[i])) continue;
        for (int slot = 0; slot < UNIT_QUEUE_SLOTS; slot++) {
            record = &side->unit_queue[slot];
            if (record->type < 0 || record->type != old_units[i]) continue;
            refund_by_progress(side, production_unit_cost(world, side, old_units[i]), record);
            record->type = -1;
        }
    }
}

/* 0x4552ca: the local side hears DEATHPREPPING when the Death Hand's
   template (special id 19, 0x6cec2b) was not in the old unit list and is
   in the new one. */
static void announce_death_prepping(World *world, const Side *side, const uint8_t *old_units, int old_unit_count)
{
    if (side->index != world->local_side) return;
    int death_hand = templates_of(world)->special_ids[SPECIAL_ID_DEATH_HAND_TEMPLATE];
    if (list_holds(old_units, old_unit_count, death_hand)) return;
    if (list_holds(side->unit_icons, side->unit_icon_count, death_hand)) {
        world_announce(world, side->index, MESSAGE_DEATH_PREPPING);
    }
}

/* BuildableSet (0x454d70): the two icon lists are rebuilt in template
   order, one icon per group (the side's own version of it): buildings from
   the availability marks, which only a side without a tech-level-9
   building loses; units from their rules, recomputed every call. Then the
   refunds of lost icons and the Death Hand speech. */
void production_recompute_buildable(World *world, Side *side)
{
    const Templates *templates = templates_of(world);
    uint8_t old_buildings[ICON_LIST_SIZE], old_units[ICON_LIST_SIZE];
    int old_building_count = side->building_icon_count, old_unit_count = side->unit_icon_count;
    memcpy(old_buildings, side->building_icons, sizeof old_buildings);
    memcpy(old_units, side->unit_icons, sizeof old_units);
    side->building_icon_count = 0;    /* 0x455560: both lists emptied, every entry -1 */
    side->unit_icon_count = 0;
    memset(side->building_icons, 0xff, sizeof side->building_icons);
    memset(side->unit_icons, 0xff, sizeof side->unit_icons);
    memset(side->buildable_building, -1, sizeof side->buildable_building);
    memset(side->buildable_unit, -1, sizeof side->buildable_unit);
    uint8_t masks[TYPE_COUNT];
    bool yard = owned_house_masks(world, side, masks);
    if (!yard) memset(side->building_available, 0, sizeof side->building_available);
    update_base_box(world, side);
    if (yard) mark_available_buildings(world, side, masks);
    for (int i = 0; i < templates->building_count; i++) {
        if (side->building_available[i]) {
            add_building_icon(world, side, my_version_of_building(world, side, templates->buildings[i].type_id, true));
        }
    }
    for (int i = 0; i < templates->unit_count; i++) {
        const UnitTemplate *template = &templates->units[i];
        if (unit_available(world, side, masks, template)) {
            add_unit_icon(world, side, my_version_of_unit(world, side, template->type_id, true));
        }
    }
    refund_lost_icons(world, side, old_buildings, old_building_count, old_units, old_unit_count);
    announce_death_prepping(world, side, old_units, old_unit_count);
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

/* ModelBuildBuildingPick (0x43da00): an empty record starts with the
   order's word as is, a building template index (the sidebar's icon,
   0x42ca45; the opponent's MyVersionOfBuilding answer, 0x40606b), on hold
   with LOWMONEY (urgent) when the real pools are empty, else BUILDING; a
   busy record of any template is only resumed from hold, and only with
   money. */
bool production_pick_building(World *world, Side *side, int template_index)
{
    ProductionRecord *record = &side->building_build;
    /* 'buildingType >= kMaxAllowableBuildingTypes' (unsigned word against
       0x64, 0x43da2b) ends the program */
    if ((uint16_t)template_index >= MAX_BUILDING_TEMPLATES) return false;
    if (record->type < 0) {
        start_record(record, (uint16_t)template_index);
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

/* ModelBuildBuildingCancel (0x43db30): only for the template in the
   record (the order's word against the sign-extended record, so an empty
   record never matches); a running, unfinished record goes on hold
   (ONHOLD); a held or finished one is refunded by progress at the
   template's price and emptied (only its type), CANCELLED. */
void production_cancel_building(World *world, Side *side, int template_index)
{
    ProductionRecord *record = &side->building_build;
    if ((int32_t)(uint16_t)template_index != record->type) return;    /* 0x43db52 */
    if (!record->on_hold && record_progress(record) < PROGRESS_COMPLETE) {
        record->on_hold = 1;
        world_announce(world, side->index, MESSAGE_ON_HOLD);
        return;
    }
    if (record->type < 0) return;    /* 'Invalid index' ends the program */
    refund_by_progress(side, production_building_cost(world, side, record->type, 0), record);
    record->type = -1;
    world_announce(world, side->index, MESSAGE_CANCELLED);
}

bool production_place_building(World *world, Side *side, int template_index, int x, int y)
{
    /* order 38 (0x44018c): the order's building template is placed
       whatever the record holds; the record's pending mark goes first, its
       type before ModelAddBuilding (a building refused by the unit limit
       is lost). A word beyond the templates reads past the table in the
       original (0x4401a9, no bounds test); the port places nothing. */
    ProductionRecord *record = &side->building_build;
    if (template_index < 0 || template_index >= templates_of(world)->building_count) return false;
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
    /* QueueSpecialUnits (0x42e550), every tick for every side: each unit
       icon of class 9, 0xa, 4 or 0xc is picked in list order (0x43cf80
       directly), so the air strike, the Death Hand, the saboteur and the
       Fremen charge on their own and start again after use; the count is
       read again each pass */
    const Templates *templates = templates_of(world);
    for (int i = 0; i < side->unit_icon_count; i++) {
        int template_index = side->unit_icons[i];
        if (!is_palace_item(templates->units[template_index].special_kind)) continue;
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

/* ModelUpgradePick (0x43ed70): the order's word is a building group
   (type id); refused unless CanUpgrade; an empty record starts with the
   side's template of the group (MyVersionOfBuilding, 0x43edc4; on hold
   with LOWMONEY without money), a busy one is only resumed from hold with
   money; BUILDUPGRADE. */
bool production_pick_upgrade(World *world, Side *side, int type_id)
{
    ProductionRecord *record = &side->upgrade_build;
    if (type_id >= TYPE_COUNT) return false;    /* 'buildingGroupType >= ...' ends the program */
    if (!production_can_upgrade(world, side, type_id)) return false;
    if (record->type < 0) {
        int template_index = building_house_version(world, side, type_id);
        if (template_index < 0) return false;    /* MyVersionOfBuilding's error ends the program */
        start_record(record, (uint8_t)template_index);    /* movzx ax, al */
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

/* ModelUpgradeCancel (0x43eeb0): the order's word is the upgrade page
   slot's template (0x42e1a4), compared with the record's template; no
   progress test; a held upgrade is refunded and emptied (only its type,
   CANCELLED), a running one goes on hold (ONHOLD). */
void production_cancel_upgrade(World *world, Side *side, int template_index)
{
    ProductionRecord *record = &side->upgrade_build;
    if (template_index != record->type) return;    /* 0x43eecd */
    if (record->on_hold) {
        /* 0x43eee2: the level is read with the template index as if it
           were the group, so the price is that of the level after
           upgrade_level[template index] (original defect, kept as
           original, docs/KNOWN-DIFFERENCES.md) */
        if (template_index < TYPE_COUNT) {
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
   is reported ("Unit expects to arrive from unknown building type",
   0x42ac4e) through 0x412d70, which ends the original; the port finds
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
    int template_index = record->type;    /* a template index (0x42e6c6) */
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
    /* the record holds a template; its group is template byte +0x88 */
    int queued = record->type;
    int group = templates_of(world)->buildings[queued].type_id;
    if (side->buildings_of_type[group] == 0) {
        /* every building of the group is gone: refunded by progress at the
           queued template's price, dropped (0x42e9c4) */
        int32_t price = production_building_cost(world, side, queued, side->upgrade_level[group] + 1);
        refund_by_progress(side, price, record);
        record->type = -1;
        return;
    }
    if (record_progress(record) >= PROGRESS_COMPLETE || record->on_hold) return;
    /* step and price from the side's version of the group (0x42ea3a) */
    int template_index = building_house_version(world, side, group);
    if (template_index < 0) return;    /* MyVersionOfBuilding's error ends the program */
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
}

/* The store at the end of DrawPowerBar (0x40d070), which GameLoop calls in
   the frame draw (0x430ee7) before that frame's tick, never inside the
   tick: the bar remembers the ratio it drew, at most its height (0x40d0d5);
   it returns before the store when the ratio equals the one shown
   (0x40d0c5), and the unshown 0xffff counts as 0 there, so with no power
   the bar stays "unshown" (and the next rise is silent) until the ratio is
   above 0 (original quirk). */
void production_power_bar_drawn(Side *side)
{
    int32_t shown = side->shown_power_ratio;
    int32_t ratio = side->power_ratio;
    int32_t drawn = ratio < POWER_BAR_HEIGHT ? ratio : POWER_BAR_HEIGHT;
    int32_t before = shown == POWER_RATIO_UNSHOWN ? 0 : shown;
    if ((uint32_t)ratio != (uint32_t)before) side->shown_power_ratio = drawn;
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

/* ISideList (0x4576c0), once per mission. The starport list: in template
   order, every unit template the starport sells (+0x25) whose group is not
   listed yet adds the side's version of that group (MyVersionOfUnit 0x455490
   without "not listed"). The upgrade list: in template order, every
   building template with a first upgrade level (+0x11 != 0xff) whose group
   is new adds that group (the original keeps the side's template of it,
   0x457862, whose group is what every reader takes). Both lists stop at
   eight here: the original writes a ninth starport group into the first
   upgrade word and goes on past the eighth upgrade
   (docs/KNOWN-DIFFERENCES.md). Then the order counts, stock and prices
   are cleared (0x4578aa). */
void production_starport_offers(World *world, Side *side)
{
    const Templates *templates = templates_of(world);
    int count = 0;
    for (int i = 0; i < STARPORT_OFFERS; i++) side->starport_offers[i] = 0xff;
    for (int t = 0; t < templates->unit_count && count < STARPORT_OFFERS; t++) {
        const UnitTemplate *template = &templates->units[t];
        if (!template->starport) continue;
        bool listed = false;
        for (int k = 0; k < count; k++) {
            if (templates->units[side->starport_offers[k]].type_id == template->type_id) listed = true;
        }
        if (listed) continue;
        int version = my_version_of_unit(world, side, template->type_id, false);
        if (version == 0xff) continue;    /* 'MyVersionOfUnit didn't find a unit' ends the program */
        side->starport_offers[count++] = (uint8_t)version;
    }
    bool seen[TYPE_COUNT] = {false};
    count = 0;
    for (int i = 0; i < STARPORT_OFFERS; i++) side->starport_upgrades[i] = 0xff;
    for (int i = 0; i < templates->building_count && count < STARPORT_OFFERS; i++) {
        const BuildingTemplate *template = &templates->buildings[i];
        if (template->tech_level[1] == 0xff || template->type_id >= TYPE_COUNT || seen[template->type_id]) continue;
        seen[template->type_id] = true;
        /* 0x45786d: the side's template of the group, as a byte */
        side->starport_upgrades[count++] = (uint8_t)building_house_version(world, side, template->type_id);
    }
    memset(side->starport_ordered, 0, sizeof side->starport_ordered);
    memset(side->starport_stock, 0, sizeof side->starport_stock);
    memset(side->starport_price, 0, sizeof side->starport_price);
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

/* 0x43ea20: the units ordered of the eight offered types (unsigned); an
   empty offer slot (-1) reads the dword before the counts in the
   original, which the shipped data never has. */
static uint32_t starport_ordered_total(const Side *side)
{
    uint32_t total = 0;
    for (int i = 0; i < STARPORT_OFFERS; i++) {
        if (side->starport_offers[i] != 0xff) total += (uint32_t)side->starport_ordered[side->starport_offers[i]];
    }
    return total;
}

/* ModelStarportPick (0x43ea00): at most 6 units of the offered types
   together, the type in stock (not 0) and below 5 ordered (unsigned);
   paid at once at the current price, else LOWMONEY (urgent). */
bool production_starport_pick(World *world, Side *side, int template_index)
{
    if (starport_ordered_total(side) >= STARPORT_MAX_TOTAL) return false;
    if (side->starport_stock[template_index] == 0) return false;
    if ((uint32_t)side->starport_ordered[template_index] >= STARPORT_MAX_PER_TYPE) return false;
    int32_t price = side->starport_price[template_index];
    if (!credits_take(side, price)) {
        world_announce(world, side->index, MESSAGE_LOW_MONEY_AT_ONCE);    /* 0x43eab1..0x43eab9: no interval */
        return false;
    }
    side->starport_order_total += price;
    side->starport_ordered[template_index]++;
    side->starport_stock[template_index]--;
    return true;
}

/* ModelStarportUnpick (0x43eb00): the reverse, refunded at the current
   price (which does not change while an order is open). */
void production_starport_unpick(World *world, Side *side, int template_index)
{
    (void)world;
    if (side->starport_ordered[template_index] == 0) return;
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
       order is silent: S_PORTORDER is the ORDER button's (0x42c58d).
       The generator's one-purchase latch +0x262a4 is cleared first (0x43eb95). */
    side->purchase_queued = false;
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
    /* 0x43ebfc..0x43ec4e: the purchase leaves +0x36 as it was */
    delivery_add(world, side, 0, 0, DELIVERY_FRIGATE, DELIVERY_ACTION_UNCHANGED, units, (int32_t)world->ticks + world->data->vars.starport_frigate_delay);
    side->starport_order_pending = true;
    return true;
}
