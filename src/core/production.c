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
#define BUILDING_REPAIR_VALUE 12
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

int32_t production_unit_cost(const World *world, const Side *side, int template_index)
{
    return templates_of(world)->units[template_index].cost * credits_cost_percent(production_level(world, side)) / 100;
}

int32_t production_building_cost(const World *world, const Side *side, int template_index, int level)
{
    if (level < 0) level = 0;
    if (level > 3) level = 3;
    return templates_of(world)->buildings[template_index].cost[level] * credits_cost_percent(production_level(world, side)) / 100;
}

static int power_scaled(const Side *side, int factor)
{
    if (side->power_ratio < 10) return factor / 8;
    if (side->power_ratio < 50) return factor / 4;
    if (side->power_ratio < 100) return factor / 2;
    return factor;
}

static int factor_for_count(int count)
{
    if (count <= 0) return 0;
    if (count == 1) return 100;
    if (count == 2) return 150;
    return 200;
}

static int construction_yard_type(const World *world)
{
    const Templates *templates = templates_of(world);
    for (int i = 0; i < templates->building_count; i++) {
        if (templates->buildings[i].kind == BUILDING_KIND_CONSTRUCTION_YARD) return templates->buildings[i].type_id;
    }
    return -1;
}

int production_building_factor(const World *world, const Side *side)
{
    int yard_type = construction_yard_type(world);
    int yards = yard_type >= 0 ? side->buildings_of_type[yard_type] : 0;
    int factor = power_scaled(side, factor_for_count(yards));
    return factor * credits_speed_percent(production_level(world, side)) / 100;
}

static int factory_count(const World *world, const Side *side, const UnitTemplate *template)
{
    const Templates *templates = templates_of(world);
    if (template->factory_type < 0) return 0;
    int count = side->buildings_of_type[template->factory_type];
    /* an Atreides high-tech factory also counts the other high-tech kind */
    for (int i = 0; i < templates->building_count; i++) {
        const BuildingTemplate *building = &templates->buildings[i];
        if (building->type_id != template->factory_type) continue;
        if (building->kind == BUILDING_KIND_HIGH_TECH || building->kind == BUILDING_KIND_ATREIDES_HIGH_TECH) {
            for (int j = 0; j < templates->building_count; j++) {
                const BuildingTemplate *other = &templates->buildings[j];
                if (other->type_id != template->factory_type
                    && (other->kind == BUILDING_KIND_HIGH_TECH || other->kind == BUILDING_KIND_ATREIDES_HIGH_TECH)) {
                    count += side->buildings_of_type[other->type_id];
                    break;
                }
            }
        }
        break;
    }
    return count;
}

int production_unit_factor(const World *world, const Side *side, int template_index)
{
    const UnitTemplate *template = &templates_of(world)->units[template_index];
    int kind = template->special_kind;
    int factor;
    if (kind == KIND_ORNITHOPTER || kind == KIND_SABOTEUR || kind == KIND_FREMEN) {
        factor = 100;    /* palace items ignore factories and power (0x42a928) ... */
    } else if (kind == KIND_DEATH_HAND) {
        factor = side->power_ratio < 100 ? 0 : 100;    /* ... except the Death Hand, which stops below 100 % */
    } else {
        factor = power_scaled(side, factor_for_count(factory_count(world, side, template)));
    }
    /* all of them still follow the difficulty speed (0x42a92d -> 0x42a840) */
    return factor * credits_speed_percent(production_level(world, side)) / 100;
}

/* Owner house masks (+0x04) of the side's buildings, OR-ed per type id
   (0x454e27 .. 0x454f00). A type whose count already dropped to zero is
   left out, so a building being removed no longer counts. */
static void owned_house_masks(const World *world, const Side *side, uint8_t masks[TYPE_COUNT])
{
    const Templates *templates = templates_of(world);
    memset(masks, 0, TYPE_COUNT);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const BuildingTemplate *template = &templates->buildings[side_object_const(side, i)->as.building.template_index];
        if (side->buildings_of_type[template->type_id] > 0) masks[template->type_id] |= template->house_mask;
    }
}

/* A dependency is met when a building of the type is owned whose owner
   house mask intersects `houses` and that type reached the upgrade
   `level` (0x45501a .. 0x455076). */
static bool dependency_met(const Side *side, const uint8_t masks[TYPE_COUNT], int type_id, uint8_t houses, uint8_t level)
{
    if (type_id < 0 || type_id >= TYPE_COUNT) return true;
    return (masks[type_id] & houses) != 0 && side->upgrade_level[type_id] >= level;
}

void production_recompute_buildable(World *world, Side *side)
{
    /* BuildableSet (0x454d70): every template is tested, not just the
       side's own version; a template that passes makes its type buildable
       and the side's own version of that type (MyVersionOfBuilding 0x455370,
       MyVersionOfUnit 0x455490) goes into the sidebar. The house masks of
       the dependencies are matched against the owners of the buildings the
       side actually has, so a unit whose factory house mask (+0x2c) misses
       every owned factory never appears (the computer otherwise chose it
       and waited for it forever). */
    const Templates *templates = templates_of(world);
    int before = 0, after = 0;
    for (int t = 0; t < TYPE_COUNT; t++) {
        before += side->buildable_building[t] >= 0;
        before += side->buildable_unit[t] >= 0;
        side->buildable_building[t] = -1;
        side->buildable_unit[t] = -1;
    }
    int yard_type = construction_yard_type(world);
    if (yard_type < 0 || side->buildings_of_type[yard_type] == 0) return;
    uint8_t masks[TYPE_COUNT];
    owned_house_masks(world, side, masks);
    for (int i = 0; i < templates->building_count; i++) {
        const BuildingTemplate *template = &templates->buildings[i];
        if (template->tech_level[0] > side->tech_level) continue;
        if (!dependency_met(side, masks, template->prerequisite1, template->prerequisite1_houses, template->prerequisite1_level)) continue;
        if (!dependency_met(side, masks, template->prerequisite2, template->prerequisite2_houses, template->prerequisite2_level)) continue;
        int version = building_house_version(world, side, template->type_id);
        if (version >= 0) side->buildable_building[template->type_id] = (int8_t)version;
    }
    for (int i = 0; i < templates->unit_count; i++) {
        const UnitTemplate *template = &templates->units[i];
        if (template->tech_level > side->tech_level) continue;
        if (template->factory_type < 0 || template->factory_type >= TYPE_COUNT) continue;
        if (!dependency_met(side, masks, template->factory_type, template->factory_house_mask, template->factory_level)) continue;
        if (template->second_dependency >= 0 && template->second_dependency < TYPE_COUNT
            && masks[template->second_dependency] == 0) continue;
        if (template->multiplayer_only && world->game_type == GAME_CAMPAIGN) continue;
        if (template->special_kind == KIND_THUMPER && !world->worms_option) continue;
        int version = unit_house_version(world, side, template->type_id);
        if (version >= 0) side->buildable_unit[template->type_id] = (int8_t)version;
    }
    for (int t = 0; t < TYPE_COUNT; t++) {
        after += side->buildable_building[t] >= 0;
        after += side->buildable_unit[t] >= 0;
    }
    if (after > before) {
        world_announce(world, side->index, MESSAGE_NEW_OPTIONS);
    }
}

/* ---- the production records ---- */

static void clear_record(ProductionRecord *record)
{
    record->type = -1;
    record->progress = 0;
    record->drawn_progress = 0;
    record->fraction_paid = 0;
    record->paid = 0;
    record->on_hold = 0;
    record->placement_pending = 0;
}

/* Advance a record by `step` and pay the slice (spec 6.6). Returns false
   when the side could not pay. */
static bool advance_record(World *world, Side *side, ProductionRecord *record, int step, int32_t cost)
{
    if (record->on_hold || record->progress >= PROGRESS_COMPLETE || step <= 0) return true;
    int next = record->progress + step;
    if (next > PROGRESS_COMPLETE) next = PROGRESS_COMPLETE;
    int32_t due;
    if (next == PROGRESS_COMPLETE) {
        due = cost - record->paid;
    } else {
        double exact = (double)step / 23040.0 * (double)cost + record->fraction_paid;
        due = (int32_t)floor(exact);
        record->fraction_paid = (float)(exact - due);
    }
    if (due > 0 && !credits_take(side, due)) {
        if (!side->low_money_announced) {
            world_announce(world, side->index, MESSAGE_LOW_MONEY);
            side->low_money_announced = true;
        }
        return false;
    }
    if (credits_total(side) >= 100) side->low_money_announced = false;
    record->paid += due;
    record->progress = (int16_t)next;
    return true;
}

bool production_pick_building(World *world, Side *side, int type_id)
{
    ProductionRecord *record = &side->building_build;
    if (type_id < 0 || type_id >= TYPE_COUNT || side->buildable_building[type_id] < 0) return false;
    if (record->type != -1) {
        /* 0x43dac8: a click on any building icon resumes the held record,
           but only with money; a running one is left alone */
        if (!record->on_hold || credits_total(side) <= 0) return false;
        record->on_hold = 0;
        world_announce(world, side->index, MESSAGE_BUILDING);
        return true;
    }
    clear_record(record);
    record->type = (int16_t)type_id;
    if (credits_total(side) <= 0) {
        record->on_hold = 1;
        world_announce(world, side->index, MESSAGE_LOW_MONEY);
    } else {
        world_announce(world, side->index, MESSAGE_BUILDING);
    }
    return true;
}

static void refund_record(World *world, Side *side, ProductionRecord *record, int32_t cost)
{
    (void)world;
    credits_add_cash(side, (int32_t)((int64_t)cost * record->progress / PROGRESS_COMPLETE));
}

void production_cancel_building(World *world, Side *side, int type_id)
{
    ProductionRecord *record = &side->building_build;
    if (record->type == -1 || record->type != type_id) return;    /* 0x43db52 */
    if (!record->on_hold && record->progress < PROGRESS_COMPLETE) {
        record->on_hold = 1;
        world_announce(world, side->index, MESSAGE_ON_HOLD);
        return;
    }
    int template_index = side->buildable_building[record->type];
    if (template_index >= 0) {
        refund_record(world, side, record, production_building_cost(world, side, template_index, 0));
    }
    clear_record(record);
    world_announce(world, side->index, MESSAGE_CANCELLED);
}

bool production_place_building(World *world, Side *side, int type_id, int x, int y)
{
    ProductionRecord *record = &side->building_build;
    int template_index = building_house_version(world, side, type_id);
    if (template_index < 0) return false;
    const BuildingTemplate *template = &templates_of(world)->buildings[template_index];
    if (record->type != type_id || record->progress < PROGRESS_COMPLETE) return false;
    if (template->kind == BUILDING_KIND_CONCRETE) {
        building_lay_concrete(world, side->index, template_index, template->solid_mask, x, y);
        world_sound_at(world, SOUND_BUILD_CONCRETE, x, y);    /* S_BUILDCONC, 0x44020a */
    } else {
        /* order 38 (0x440220): a footprint that filled up in the meantime
           leaves the finished building waiting, silently; "can't build" is
           the interface's answer to an invalid click (0x42cce2) */
        if (!building_footprint_free(world, template_index, x, y)) return false;
        if (building_spawn(world, side->index, template_index, x, y, false, false, false) == NO_OBJECT) return false;
        /* the place order plays S_BUILDUP for the local side (0x440260) */
        if (side->index == world->local_side) world_sound_at(world, SOUND_BUILD_UP, x, y);
    }
    clear_record(record);
    return true;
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

bool production_pick_unit(World *world, Side *side, int template_index)
{
    /* order 39 (0x43cf80) */
    if (template_index < 0 || template_index >= templates_of(world)->unit_count) return false;
    const UnitTemplate *template = &templates_of(world)->units[template_index];
    if (side->buildable_unit[template->type_id] != template_index) return false;
    for (int i = 0; i < UNIT_QUEUE_SLOTS; i++) {
        ProductionRecord *record = &side->unit_queue[i];
        if (record->type != template_index) continue;
        /* already queued: a click resumes it when it is on hold (not without
           money for a unit that costs something, 0x43d154), else nothing */
        if (!record->on_hold) return false;
        if (credits_total(side) == 0 && template->cost != 0) return false;
        record->on_hold = 0;
        if (side->index == world->local_side && !is_palace_item(template->special_kind)) {
            world_announce(world, side->index, template->infantry ? MESSAGE_TRAINING : MESSAGE_BUILDING);
        }
        return true;
    }
    if (!production_can_build_unit(world, side, template_index)) return false;
    for (int i = 0; i < UNIT_QUEUE_SLOTS; i++) {
        ProductionRecord *record = &side->unit_queue[i];
        if (record->type != -1) continue;
        clear_record(record);
        record->type = (int16_t)template_index;
        /* without money the record waits on hold; palace items start
           without a word (0x43d06b, 0x43d0c8) */
        bool silent = is_palace_item(template->special_kind);
        if (credits_total(side) <= 0) {
            record->on_hold = 1;
            if (!silent) world_announce(world, side->index, MESSAGE_LOW_MONEY);
        } else if (!silent) {
            world_announce(world, side->index, template->infantry ? MESSAGE_TRAINING : MESSAGE_BUILDING);
        }
        return true;
    }
    return false;    /* "MAX_BUILDABLE_UNITS exceeded" */
}

void production_cancel_unit(World *world, Side *side, int template_index)
{
    for (int i = 0; i < 8; i++) {
        ProductionRecord *record = &side->unit_queue[i];
        if (record->type != template_index) continue;
        if (!record->on_hold && record->progress < PROGRESS_COMPLETE) {
            record->on_hold = 1;
            world_announce(world, side->index, MESSAGE_ON_HOLD);
            return;
        }
        refund_record(world, side, record, production_unit_cost(world, side, template_index));
        clear_record(record);
        world_announce(world, side->index, MESSAGE_CANCELLED);
        return;
    }
}

bool production_pick_upgrade(World *world, Side *side, int type_id)
{
    /* ModelUpgradePick (0x43ed70): a new upgrade starts with S_BUILDUPGRADE,
       or waits on hold with S_LOWMONEY when the side has no money; a click
       while one is on hold resumes it (with money) and says the same */
    ProductionRecord *record = &side->upgrade_build;
    if (!production_can_upgrade(world, side, type_id)) return false;    /* 0x42b0b0 */
    if (record->type != -1) {
        if (!record->on_hold || credits_total(side) <= 0) return false;
        record->on_hold = 0;
        world_announce(world, side->index, MESSAGE_BUILD_UPGRADE);
        return true;
    }
    clear_record(record);
    record->type = (int16_t)type_id;
    if (credits_total(side) <= 0) {
        record->on_hold = 1;
        world_announce(world, side->index, MESSAGE_LOW_MONEY);
    } else {
        world_announce(world, side->index, MESSAGE_BUILD_UPGRADE);
    }
    return true;
}

void production_cancel_upgrade(World *world, Side *side, int type_id)
{
    ProductionRecord *record = &side->upgrade_build;
    if (record->type == -1 || record->type != type_id) return;    /* 0x43eecd */
    if (!record->on_hold && record->progress < PROGRESS_COMPLETE) {
        record->on_hold = 1;
        world_announce(world, side->index, MESSAGE_ON_HOLD);
        return;
    }
    int template_index = building_house_version(world, side, record->type);
    if (template_index >= 0) {
        refund_record(world, side, record, production_building_cost(world, side, template_index, side->upgrade_level[record->type] + 1));
    }
    clear_record(record);
    world_announce(world, side->index, MESSAGE_CANCELLED);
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

uint16_t production_factory_for(World *world, Side *side, int template_index, bool spawn, uint16_t *out_unit)
{
    if (out_unit) *out_unit = NO_OBJECT;
    FactoryExit exit;
    uint16_t chosen = production_find_factory(world, side, template_index, spawn, &exit);
    if (!spawn) return chosen;
    /* every exit blocked: retried next tick; the caller still gets the
       factory that animates, for its busy flag */
    if (chosen == NO_OBJECT) return production_find_factory(world, side, template_index, false, NULL);
    uint16_t unit = unit_spawn(world, side->index, template_index, exit.exit_x, exit.exit_y, exit.waypoint_x,
                               exit.waypoint_y, 0, 0);
    if (out_unit) *out_unit = unit;
    return chosen;
}

void production_tick(World *world, Side *side)
{
    const Templates *templates = templates_of(world);
    /* building */
    ProductionRecord *record = &side->building_build;
    if (record->type != -1 && record->progress < PROGRESS_COMPLETE) {
        int template_index = side->buildable_building[record->type];
        if (template_index < 0) {
            refund_record(world, side, record, 0);
            clear_record(record);
        } else {
            const BuildingTemplate *template = &templates->buildings[template_index];
            int step = template->build_step[0] * production_building_factor(world, side) / 100;
            bool was_incomplete = record->progress < PROGRESS_COMPLETE;
            advance_record(world, side, record, step, production_building_cost(world, side, template_index, 0));
            if (was_incomplete && record->progress >= PROGRESS_COMPLETE) {
                world_announce(world, side->index, MESSAGE_BUILD_READY);
            }
        }
    }
    /* unit queue */
    for (int i = 0; i < UNIT_QUEUE_SLOTS; i++) {
        record = &side->unit_queue[i];
        if (record->type == -1) continue;
        int template_index = record->type;
        const UnitTemplate *template = &templates->units[template_index];
        uint16_t factory = production_factory_for(world, side, template_index, false, NULL);
        if (factory == NO_OBJECT) {
            clear_record(record);    /* no factory: dropped without refund */
            continue;
        }
        if (record->progress < PROGRESS_COMPLETE) {
            /* the factory animates while it builds, except for the Death Hand (0x42e83d) */
            if (template->special_kind != KIND_DEATH_HAND) side_object(side, factory)->as.building.flags |= BUILDING_FACTORY_BUSY;
            int step = template->build_step * production_unit_factor(world, side, template_index) / 100;
            advance_record(world, side, record, step, production_unit_cost(world, side, template_index));
            if (record->progress < PROGRESS_COMPLETE) continue;
        }
        int kind = template->special_kind;
        if (kind == KIND_ORNITHOPTER || kind == KIND_SABOTEUR || kind == KIND_FREMEN || kind == KIND_DEATH_HAND) {
            /* a palace item stays in the queue once charged and waits for
               order 48 (0x42ee36); the moment it is ready the local side is
               told: a text line for the air strike, saboteur and Fremen
               (0x42e921 .. 0x42e98d), the voice for the Death Hand (0x42ed35) */
            if (!record->placement_pending) {
                record->placement_pending = 1;
                if (kind == KIND_DEATH_HAND) {
                    world_announce(world, side->index, MESSAGE_DEATH_READY);
                } else if (side->index == world->local_side) {
                    const char *key = kind == KIND_ORNITHOPTER ? "AirStrikeReady" : kind == KIND_SABOTEUR ? "SaboteurReady" : "FremenReady";
                    int text = uib_find_key_nocase(&world->data->text, key);
                    if (text >= 0) world_announce_text(world, text);
                }
            }
            continue;
        }
        uint16_t unit;
        production_factory_for(world, side, template_index, true, &unit);
        /* the busy flag goes after every attempt, blocked or not (0x42ee09) */
        side_object(side, factory)->as.building.flags &= ~(uint32_t)BUILDING_FACTORY_BUSY;
        if (unit != NO_OBJECT) {
            clear_record(record);
            world_announce(world, side->index, MESSAGE_UNIT_READY);
        }
    }
    /* upgrade */
    record = &side->upgrade_build;
    if (record->type != -1) {
        int type = record->type;
        int template_index = building_house_version(world, side, type);
        if (side->buildings_of_type[type] == 0 || template_index < 0) {
            if (template_index >= 0) {
                refund_record(world, side, record, production_building_cost(world, side, template_index, side->upgrade_level[type] + 1));
            }
            clear_record(record);
        } else if (record->progress < PROGRESS_COMPLETE) {
            int level = side->upgrade_level[type] + 1;
            int step = templates->buildings[template_index].build_step[level > 3 ? 3 : level];
            advance_record(world, side, record, step, production_building_cost(world, side, template_index, level));
            if (record->progress >= PROGRESS_COMPLETE) {
                side->upgrade_level[type]++;
                clear_record(record);
                production_recompute_buildable(world, side);
            }
        }
    }
    /* 0x42ebf2: checked every tick; the voice queue's 2000-tick interval
       spaces the warnings, so the first one comes the moment power drops */
    if (side->power_ratio < 100 && side->power_supply > 0) {
        world_announce(world, side->index, MESSAGE_LOW_POWER);
    }
    int refinery_type = templates->special_ids[SPECIAL_ID_REFINERY_TYPE];
    if (side->spice + 100 > side->spice_capacity && refinery_type != 0xff && side->buildings_of_type[refinery_type] > 0) {
        world_announce(world, side->index, MESSAGE_SILOS_NEEDED);
    }
}

void production_repairs(World *world, Side *side)
{
    const Templates *templates = templates_of(world);
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (!(building->flags & BUILDING_REPAIR_ON)) continue;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        if (building->hit_points >= template->hit_points) {
            building->flags &= ~(uint32_t)BUILDING_REPAIR_ON;
            continue;
        }
        /* DoRepairs (0x4327d0): BuildingRepairValue from the rules; a repair the
           side cannot pay switches itself off; no activity animation */
        int32_t repair = world->data->vars.building_repair_value > 0 ? world->data->vars.building_repair_value : BUILDING_REPAIR_VALUE;
        int32_t cost = production_building_cost(world, side, building->template_index, 0) * repair / 2
                     / (template->hit_points > 0 ? template->hit_points : 1);
        if (cost < 1) cost = 1;
        if (cost > credits_total(side)) {
            building->flags &= ~(uint32_t)BUILDING_REPAIR_ON;
            continue;
        }
        credits_take(side, cost);
        building->hit_points += repair;
        if (building->hit_points > template->hit_points) building->hit_points = template->hit_points;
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

void production_update_power(World *world, Side *side)
{
    /* 0x455920: producers give |power| scaled by their whole hit point
       percentage, consumers take their full value; every building in the
       list counts, dying ones included. Supply > 0 adds 200 to both sides
       of the ratio; no demand gives 200 %, no buildings at all 0 %. */
    const Templates *templates = templates_of(world);
    int32_t supply = 0, demand = 0;
    bool any = false;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &templates->buildings[building->template_index];
        any = true;
        if (template->power < 0) {
            int32_t percent = building->hit_points * 100 / (template->hit_points > 0 ? template->hit_points : 1);
            supply += -template->power * percent / 100;
        } else {
            demand += template->power;
        }
    }
    if (supply > 0) {
        supply += 200;
        demand += 200;
    }
    side->power_supply = supply;
    side->power_demand = demand;
    side->power_ratio = !any ? 0 : demand > 0 ? supply * 100 / demand : 200;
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

void production_starport_tick(World *world, Side *side)
{
    const GameVars *vars = &world->data->vars;
    if (side->starport_timer > 0) {
        side->starport_timer--;
    } else {
        side->starport_timer = vars->starport_update_delay / 8;
        for (int i = 0; i < STARPORT_OFFERS; i++) {
            int template_index = side->starport_offers[i];
            if (template_index == 0xff) continue;
            int32_t cost = production_unit_cost(world, side, template_index);
            int32_t variation = cost * vars->starport_cost_variation_percent / 100;
            side->starport_price[template_index] = variation > 0 ? cost - variation + rng_next(&world->rng) % variation : cost;
        }
    }
    if (side->stock_timer > 0) {
        side->stock_timer--;
    } else {
        side->stock_timer = vars->starport_stock_increase_delay / 8;
        for (int i = 0; i < STARPORT_OFFERS; i++) {
            int template_index = side->starport_offers[i];
            if (template_index == 0xff) continue;
            if ((rng_next(&world->rng) & 100) <= vars->starport_stock_increase_prob
                && side->starport_stock[template_index] < STARPORT_MAX_STOCK) {
                side->starport_stock[template_index]++;
            }
        }
    }
}

static int starport_ordered_total(const Side *side)
{
    int total = 0;
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) total += side->starport_ordered[i];
    return total;
}

bool production_starport_pick(World *world, Side *side, int template_index)
{
    (void)world;
    if (starport_ordered_total(side) >= STARPORT_MAX_TOTAL) return false;
    if (side->starport_ordered[template_index] >= STARPORT_MAX_PER_TYPE) return false;
    if (side->starport_stock[template_index] <= 0) return false;
    int32_t price = side->starport_price[template_index];
    if (!credits_take(side, price)) return false;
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
    for (int i = 0; i < MAX_UNIT_TEMPLATES; i++) {
        while (side->starport_ordered[i] > 0) production_starport_unpick(world, side, i);
    }
}

void production_starport_cancel(World *world, Side *side)
{
    production_starport_refund(world, side);
}

bool production_starport_purchase(World *world, Side *side)
{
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
    const Building *starport = &side_object(side, side->primary[building_primary_slot(BUILDING_KIND_STARPORT)])->as.building;
    delivery_add(world, side, building_tile_x(starport) + 1, building_tile_y(world, starport) - 2, DELIVERY_FRIGATE, 0,
                 units, (int32_t)world->ticks + world->data->vars.starport_frigate_delay);
    side->starport_order_pending = true;
    world_announce(world, side->index, MESSAGE_PORT_ORDER);
    return true;
}
