#include "core/unit.h"
#include "core/building.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/production.h"
#include "core/transport.h"
#include "core/bullet.h"
#include "core/combat.h"
#include "core/explosion.h"
#include "core/movement.h"
#include "core/shroud.h"
#include "core/world.h"

#include <stdlib.h>
#include <string.h>

#define AIR_ALTITUDE (60 << 16)
#define SPECIAL_ID_DEATH_HAND_TRAIL 61         /* 0x6cec55: the missile's smoke trail */
#define SPECIAL_ID_DEATH_HAND_BURST 62         /* 0x6cec56: the second burst explosion */
#define INFANTRY_DEATH_DELAY 50
#define VEHICLE_DEATH_DELAY 10
#define REFINERY_KIND 4
#define REFINERY_DOCK_FACING 12
#define HARVESTER_FULL 7
#define THIN_SPICE_TILE 0x319
#define THICK_SPICE_TILE 0x2ed
#define ENTER_FRAME_TICKS 5
#define SPECIAL_ID_HARVESTER_EXPLOSION 64      /* 0x6cec58 EX_HARV */
#define SPECIAL_ID_HARVEST_DUST 65             /* 0x6cec59.. EX_HARVDUST0..7 */
#define SPECIAL_ID_REFINERY_SMOKE 80           /* 0x6cec68 EX_REF */

/* Animation frame ranges per id (table 0x4e3a90): start, end. */
static const int ANIMATION_RANGE[16][2] = {
    {0, 0}, {1, 6}, {7, 11}, {12, 12}, {13, 13}, {14, 16}, {17, 21}, {12, 12},
    {7, 11}, {22, 33}, {22, 29}, {22, 29}, {22, 29}, {22, 29}, {22, 29}, {22, 29}
};

/* Random sand tiles that replace an exhausted spice cell (0x4e3a80). */
static const uint16_t SAND_TILES[8] = {48, 49, 50, 51, 68, 69, 70, 71};

/* Thick spice tiles chosen by the 8 x 8 pattern (table 0x4dacc8). */
static const uint16_t THICK_TILES[4] = {300, 301, 320, 321};

/* Thin-spice edge tile by neighbour mask (table 0x4dadd0). */
static const uint16_t THIN_EDGE_TILE[256] = {
    794, 794, 765, 765, 794, 794, 765, 765, 767, 767, 753, 763, 767, 767, 753, 763, 766, 766, 752, 752, 766, 766, 762, 762,
    792, 792, 757, 798, 792, 792, 799, 771, 794, 794, 765, 765, 794, 794, 765, 765, 767, 767, 753, 763, 767, 767, 753, 763,
    766, 766, 752, 762, 766, 766, 762, 762, 792, 792, 757, 798, 792, 792, 799, 771, 764, 764, 791, 791, 764, 764, 791, 791,
    751, 751, 755, 777, 751, 751, 755, 777, 750, 750, 754, 754, 750, 750, 776, 776, 756, 756, 790, 780, 756, 756, 781, 788,
    764, 764, 791, 791, 764, 764, 791, 791, 761, 761, 797, 769, 761, 761, 797, 769, 750, 750, 754, 754, 750, 750, 776, 776,
    778, 778, 782, 784, 778, 778, 789, 775, 794, 794, 765, 765, 794, 794, 765, 765, 767, 767, 753, 763, 767, 767, 753, 763,
    766, 766, 752, 752, 766, 766, 762, 762, 792, 792, 757, 798, 792, 792, 799, 771, 794, 794, 765, 765, 794, 794, 765, 765,
    767, 767, 753, 763, 767, 767, 753, 763, 766, 766, 752, 752, 766, 766, 762, 762, 792, 792, 757, 798, 792, 792, 799, 771,
    764, 764, 791, 791, 764, 764, 791, 791, 751, 751, 755, 777, 751, 751, 755, 777, 760, 760, 796, 796, 760, 760, 770, 770,
    779, 779, 783, 786, 779, 779, 787, 774, 764, 764, 791, 791, 764, 764, 791, 791, 761, 761, 797, 769, 761, 761, 797, 769,
    760, 760, 796, 796, 760, 760, 770, 770, 768, 768, 785, 773, 768, 768, 772, 793
};

/* Pixel position of each infantry sub-slot inside a tile, from the tile's
   top left corner (table 0x4c63a8, the same values as movement.c's
   SLOT_OFFSET_X / SLOT_OFFSET_Y); ModelAddUnit moves a new soldier from the
   tile centre to its slot (0x43d922 .. 0x43d953). */
static const int SPAWN_SLOT_X[5] = {16, 23, 23, 7, 7};
static const int SPAWN_SLOT_Y[5] = {21, 14, 26, 26, 14};

static const UnitTemplate *template_of(const World *world, const Unit *unit)
{
    return &world->data->templates.units[unit->template_index];
}

/* The explosion allocator 0x43e820 takes pixel positions as 16-bit words
   and stores them shifted into 16.16 (01-foundations/objects.md); this
   gives the 16.16 value it stores for a pixel. */
static int32_t pixel_to_fixed(int pixel)
{
    return (int32_t)((uint32_t)(uint16_t)pixel << 16);
}

static void maybe_request_lift(World *world, Side *side, GameObject *object);
static GameObject *object_by_index(World *world, int side, uint16_t index);
static bool death_hand_flight(World *world, Side *side, GameObject *object);

/* ---- SetUnitState ---- */

/* Operation permission tables of 0x486310..0x4863a0: 0 = refused, 1 = accepted. */
static bool air_kind_allows(int op)
{
    return op == 7 || op == 17 || op == 20 || op == 21 || op == 22 || op < 3 || op > 32;
}

static bool bird_kind_allows(int op)
{
    if (op < 11 || op > 32) return true;
    return (op >= 17 && op <= 20) || (op >= 24 && op <= 26);
}

bool unit_set_state(World *world, GameObject *object, int op)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    int kind = template->special_kind;
    if (kind == KIND_CARRYALL || kind == KIND_FRIGATE || kind == KIND_ORNITHOPTER || kind == KIND_DEATH_HAND) {
        if (!air_kind_allows(op)) return false;
    } else if (kind == KIND_BIRD || kind == KIND_NONE) {
        if (!bird_kind_allows(op)) return false;
    }
    if (template->primary_weapon == 0xff) {
        if (op == 3 || op == 4 || op == 6 || op == 10) return false;
        if (op == 5 && kind != KIND_ENGINEER && kind != KIND_SABOTEUR) return false;
    }
    unit->flags = (unit->flags & 0x3fffffffu) | UNIT_FRESH_STATE;
    unit->waypoint_count = 0;
    unit->route_budget = 0;
    unit->route_blocked = 0;
    if (op != UNIT_STATE_ATTACK_TILE_ON_ROUTE) {
        unit->route_mode = 0;
    }
    unit->route_wait = 0;
    int state = unit->state;
    if (state == op) {
        return true;
    }
    if (state == UNIT_STATE_DYING) return false;
    if ((state == UNIT_STATE_SELF_DESTRUCT || state == UNIT_STATE_ENTER_BUILDING || state == UNIT_STATE_MCV_DEPLOY)
        && op != UNIT_STATE_DYING) return false;
    if (op == UNIT_STATE_STEP_ASIDE
        && (state == UNIT_STATE_REPAIRING || state == UNIT_STATE_LEAVE_PAD || state == UNIT_STATE_HARVESTER_DRIVE)) {
        return false;
    }
    if (state == UNIT_STATE_ENTER_REFINERY && op != UNIT_STATE_DYING && op != UNIT_STATE_UNLOAD
        && op != UNIT_STATE_LEAVE_REFINERY) return false;
    if (state == UNIT_STATE_UNLOAD && op != UNIT_STATE_DYING && op != UNIT_STATE_LEAVE_REFINERY) return false;
    if (state == UNIT_STATE_LEAVE_REFINERY) {
        if (op != UNIT_STATE_DYING && op != UNIT_STATE_HARVESTER_DRIVE) return false;
        if (op == UNIT_STATE_HARVESTER_DRIVE && unit->animation_frame != 0) return false;
    }
    if (op == UNIT_STATE_DYING) {
        unit->selected = 0;
    }
    if (op == UNIT_STATE_STEP_ASIDE) {
        unit->previous_state = state == UNIT_STATE_WAIT_CARRYALL ? UNIT_STATE_IDLE : state;
    }
    if (op == UNIT_STATE_IDLE && unit->previous_state != 1) {
        /* op 2 restores the state saved by step-aside; a saved 18 becomes idle */
        unit->state = unit->previous_state == UNIT_STATE_WAIT_CARRYALL ? UNIT_STATE_IDLE : unit->previous_state;
        unit->previous_state = 1;
        return true;
    }
    unit->state = op;
    return true;
}

/* ---- turning and animation ---- */

static int step_facing(int current, int wanted)
{
    int diff = abs(current - wanted);
    int next;
    if (diff < 16) {
        next = current > wanted ? current - 1 : current + 1;
    } else {
        next = current > wanted ? current + 1 : current - 1;
    }
    return (next + 32) & 31;
}

bool unit_turn_body(World *world, Unit *unit, int wanted)
{
    if (unit->facing == wanted) {
        return false;
    }
    unit_set_animation(world, unit, ANIMATION_STAND);
    if (unit->body_turn_countdown > 0) {
        unit->body_turn_countdown--;
        return true;
    }
    unit->facing = (uint8_t)step_facing(unit->facing, wanted);
    unit->body_turn_countdown = template_of(world, unit)->body_turn_delay;
    return true;
}

void unit_turn_turret(World *world, Unit *unit, int wanted)
{
    if (unit->flags & UNIT_TURRET_LOCKED) {
        unit->turret_facing = unit->facing;
        return;
    }
    unit->wanted_turret_facing = (uint8_t)wanted;
    if (unit->turret_facing == wanted) {
        return;
    }
    if (unit->turret_turn_countdown > 0) {
        unit->turret_turn_countdown--;
        return;
    }
    unit->turret_facing = (uint8_t)step_facing(unit->turret_facing, wanted);
    unit->turret_turn_countdown = template_of(world, unit)->turret_turn_delay;
}

void unit_set_animation(World *world, Unit *unit, int animation)
{
    if (template_of(world, unit)->infantry == 0) {
        return;
    }
    if (animation == ANIMATION_STAND) {
        if (unit->animation_id >= ANIMATION_FIDGET_OFFSET) {
            return;    /* a fidget runs to its end */
        }
        if ((unit->animation_id == ANIMATION_FIRE || unit->animation_id == ANIMATION_FIRE + 4)
            && unit->target_index != NO_OBJECT) {
            return;
        }
    }
    unit->animation_id = animation;
    if (unit->prone && animation <= ANIMATION_FIRE) {
        unit->animation_id += 4;
    }
    int id = unit->animation_id < 16 ? unit->animation_id : 0;
    if (unit->animation_frame < ANIMATION_RANGE[id][0] || unit->animation_frame > ANIMATION_RANGE[id][1]) {
        unit->animation_frame = (uint8_t)ANIMATION_RANGE[id][0];
    }
}

/* 0x47c400: the infantry animation step (a frame every 3 ticks; at the end of
   the range the stand / prone / fidget choice). Runs from the prologue. */
static void infantry_fidget(World *world, Unit *unit)
{
    if (template_of(world, unit)->infantry == 0) {
        return;
    }
    if (++unit->countdown < 3) {
        return;
    }
    unit->countdown = 0;
    unit->animation_frame++;
    int id = unit->animation_id < 16 ? unit->animation_id : 0;
    if (unit->animation_frame >= ANIMATION_RANGE[id][0] && unit->animation_frame <= ANIMATION_RANGE[id][1]) {
        return;
    }
    if (id >= ANIMATION_DEATH_FIRST && id <= ANIMATION_DEATH_LAST) {
        unit->animation_frame = (uint8_t)ANIMATION_RANGE[id][1];
        return;
    }
    if (unit->ticks_since_hit == 0) {
        if (rng_next(&world->rng) % 5 == 0) {
            unit->prone = 1;
            unit->animation_id = ANIMATION_HIT_GROUND;
        }
    } else if (unit->prone != 1 || unit->ticks_since_hit >= 40) {
        unit->prone = 0;
        unit->animation_id = ANIMATION_STAND;
    }
    if (unit->ticks_since_hit == 0xff) {
        /* 0x47c4b3: TurnBodyToward (0x47d7d0, not the ground turn 0x47c1e0)
           one step towards a facing the fidget frames are drawn for, then
           restart the current animation; facing 8 .. 24 picks fidget
           sequence 14 + r for the draw r of 0 or 1 */
        uint32_t roll = (uint32_t)rng_next(&world->rng) % 400u;
        if (roll <= 1) {
            if (unit->facing < 8) {
                unit_turn_aircraft(world, unit, 8);
                unit->animation_frame = (uint8_t)ANIMATION_RANGE[unit->animation_id < 16 ? unit->animation_id : 0][0];
                return;
            }
            if (unit->facing > 24) {
                unit_turn_aircraft(world, unit, 24);
                unit->animation_frame = (uint8_t)ANIMATION_RANGE[unit->animation_id < 16 ? unit->animation_id : 0][0];
                return;
            }
            unit->animation_id = (int32_t)roll + ANIMATION_FIDGET_OFFSET;
        }
    }
    id = unit->animation_id < 16 ? unit->animation_id : 0;
    unit->animation_frame = (uint8_t)ANIMATION_RANGE[id][0];
}

/* 0x47c530: the idle turret sweep. */
static void turret_sweep(World *world, Unit *unit)
{
    if (!template_of(world, unit)->has_turret) {
        return;
    }
    if (unit->turret_facing == unit->wanted_turret_facing) {
        int roll = rng_next(&world->rng);
        if (roll < 31) {
            unit->wanted_turret_facing = (uint8_t)(roll & 31);
        }
    }
    unit_turn_turret(world, unit, unit->wanted_turret_facing);
}

/* ---- creation ---- */

/* 0x4a2a80: the refinery with the fewest harvesters assigned to it (the
   first one on a tie), for a harvester that is being created. The
   original counts in each refinery's reload byte (+0x37, which a
   refinery never uses otherwise): it is zeroed for every refinery, raised
   once per harvester whose refinery slot names it, and compared unsigned
   against 0xff; the counts stay in the records afterwards. */
static uint16_t least_used_refinery(World *world, Side *side)
{
    bool any = false;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (world->data->templates.buildings[building->template_index].kind != REFINERY_KIND) continue;
        building->reload_countdown = 0;
        any = true;
    }
    if (!any) return NO_OBJECT;
    for (uint16_t u = side_first(side, OBJECT_UNIT); u != NO_OBJECT; u = side_object(side, u)->next) {
        const Unit *unit = &side_object(side, u)->as.unit;
        if (world->data->templates.units[unit->template_index].special_kind != KIND_HARVESTER) continue;
        GameObject *refinery = object_by_index(world, side->index, unit->refinery_index);
        if (refinery == NULL || refinery->kind != OBJECT_BUILDING) continue;
        Building *building = &refinery->as.building;
        if (world->data->templates.buildings[building->template_index].kind == REFINERY_KIND) building->reload_countdown++;
    }
    uint16_t best = NO_OBJECT;
    uint8_t fewest = 0xff;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        if (world->data->templates.buildings[building->template_index].kind != REFINERY_KIND) continue;
        if (building->reload_countdown < fewest) {
            fewest = building->reload_countdown;
            best = i;
        }
    }
    return best;
}

/* NearestBuildingOfClass (0x4a2b80): the side's building of a template
   class nearest to (x, y) by Manhattan distance from its far corner
   (+0x18 / +0x19), below 0x4000, the first one on a tie; NO_OBJECT when
   there is none. The entry cell, the building's top-left tile (+0x16 /
   +0x17) plus the template's offset bytes (+0x60 / +0x61), goes to
   *dock_x / *dock_y, which stay untouched without a building. */
static uint16_t nearest_building_of_kind(World *world, Side *side, int x, int y, int kind, int *dock_x, int *dock_y)
{
    uint16_t best = NO_OBJECT;
    int best_distance = 0x4000;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        const Building *building = &side_object(side, i)->as.building;
        const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
        if (template->kind != kind) continue;
        int distance = abs(building->far_x - x) + abs(building->far_y - y);
        if (distance >= best_distance) continue;
        best_distance = distance;
        best = i;
        *dock_x = (uint8_t)(building->origin_x + template->exit_x);
        *dock_y = (uint8_t)(building->origin_y + template->exit_y);
    }
    return best;
}

uint16_t unit_nearest_refinery(World *world, Side *side, int x, int y)
{
    int dock_x = 0, dock_y = 0;
    return nearest_building_of_kind(world, side, x, y, REFINERY_KIND, &dock_x, &dock_y);
}

/* The template classes ModelAddUnit leaves off the cell flags (0x43d2fc,
   0x43d7b3): carryall, frigate, ornithopter, Death Hand and sandworm
   (kinds 2, 8, 9, 10, 5). A bird (15) is not among them although it flies:
   it is tested against buildings and marks its first cell like a vehicle. */
static bool spawn_marks_cell(int kind)
{
    return kind != KIND_CARRYALL && kind != KIND_FRIGATE && kind != KIND_ORNITHOPTER && kind != KIND_DEATH_HAND
        && kind != KIND_SANDWORM;
}

/* 0x43d2fc .. 0x43d374: every unit that marks its cell is refused on a
   building cell (bit 4) whose occupant side (bits 0..2) is another
   side's. */
static bool spawn_refused_on_building(const World *world, int kind, int side_index, int x, int y)
{
    if (!spawn_marks_cell(kind)) return false;
    if (!map_contains(&world->map, x, y)) return false;
    uint32_t flags = map_cell((Map *)&world->map, x, y)->flags;
    return (flags & CELL_BUILDING) && (int)(flags & CELL_OCCUPANT_SIDE_MASK) != side_index;
}

/* ModelAddUnit's infantry branch (0x43d813 .. 0x43d956): the first free
   sub-slot from bit 0x200 (slot 4) down to 0x20 (slot 0) is taken; the
   cell's occupant side bits 0..2 and infantry side bits 25..27 are
   replaced by the new soldier's side, and the soldier moves from the tile
   centre to its slot's position. On a full tile the original only warns
   ("Couldn't find free slot for bloke"): no cell write, no offset, slot 0. */
static void occupy_infantry_slot(World *world, Unit *unit, int side_index, int x, int y)
{
    MapCell *cell = map_cell(&world->map, x, y);
    unsigned mask = free_infantry_slot_mask(cell->flags);
    if (mask == 0) return;
    int slot = 0;
    while ((0x20u << slot) != mask) slot++;
    unit->slot_current = unit->slot_next = (uint8_t)slot;
    uint32_t flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | (uint32_t)side_index | mask;
    flags &= ~(7u << CELL_INFANTRY_SIDE_SHIFT);
    cell->flags = flags | ((uint32_t)side_index << CELL_INFANTRY_SIDE_SHIFT);
    unit->x += (SPAWN_SLOT_X[slot] - 16) << 16;
    unit->y += (SPAWN_SLOT_Y[slot] - 16) << 16;
}

/* ModelAddUnit's carryall branch (0x43d63a..0x43d6a9): a new carryall
   starts on the map edge nearest to its destination argument, at the
   corner of that edge tile, facing into the map, and flies (state 7) to
   the tile it was added at. The arguments are bytes, so an edge tile of
   -4 passed in again reads as 252. */
static void carryall_enters_from_edge(World *world, GameObject *object, int x, int y, int destination_x, int destination_y)
{
    Unit *unit = &object->as.unit;
    int edge_x = (uint8_t)destination_x, edge_y = (uint8_t)destination_y;
    int facing = delivery_map_edge(world, &edge_x, &edge_y, 0);
    unit->facing = unit->turret_facing = (uint8_t)facing;
    unit->x = (int32_t)edge_x * (1 << 21);
    unit->y = (int32_t)edge_y * (1 << 21);
    unit->tile_x = unit->next_tile_x = unit->saved_destination_x = (uint8_t)edge_x;
    unit->tile_y = unit->next_tile_y = unit->saved_destination_y = (uint8_t)edge_y;
    unit->destination_x = (uint8_t)x;
    unit->destination_y = (uint8_t)y;
    unit_set_state(world, object, UNIT_STATE_TRAVEL);
}

uint16_t unit_spawn(World *world, int side_index, int template_index, int x, int y, int destination_x,
                    int destination_y, int offset_x, int offset_y)
{
    const Templates *templates = &world->data->templates;
    if (template_index < 0 || template_index >= templates->unit_count) {
        return NO_OBJECT;
    }
    const UnitTemplate *template = &templates->units[template_index];
    int kind = template->special_kind;
    bool ground = spawn_marks_cell(kind);
    if (ground && !map_contains(&world->map, x, y)) {
        return NO_OBJECT;    /* "Unit added at %d %d, outside map area" */
    }
    if (spawn_refused_on_building(world, kind, side_index, x, y)) {
        return NO_OBJECT;
    }
    Side *side = &world->sides[side_index];
    if (!side->active) {
        return NO_OBJECT;
    }
    uint16_t index = side_allocate(side, OBJECT_UNIT);
    if (index == NO_OBJECT) {
        world_announce_text_key(world, "ReachedUnitLimit");    /* 0x43d9d1 */
        return NO_OBJECT;
    }
    side->units_created++;
    side->units_created_per_template[template_index]++;
    side->live_units_per_template[template_index]++;
    Unit *unit = &side_object(side, index)->as.unit;
    unit->template_index = (uint8_t)template_index;
    unit->state = UNIT_STATE_IDLE;
    unit->previous_state = 1;
    unit->hit_points = template->hit_points;
    unit->step = template->speed;
    unit->flags = template->initial_flags;    /* copied whole (0x43d3d5); shipped templates hold 0x8000 / 0x800000 only */
    unit->body_turn_countdown = template->body_turn_delay;
    unit->turret_turn_countdown = template->turret_turn_delay;
    unit->reload_countdown = template->rate_of_fire;
    unit->death_delay = template->infantry ? INFANTRY_DEATH_DELAY : VEHICLE_DEATH_DELAY;
    unit->group = 0xff;
    unit->target_index = NO_OBJECT;
    unit->target_side = (uint8_t)side_index;
    unit->ticks_since_hit = 0xff;
    unit->ticks_since_shot = 0xff;
    unit->ticks_stationary = 0xff;
    unit->attacker_index = NO_OBJECT;
    unit->attacker_side = 0xff;
    unit->refinery_index = NO_OBJECT;
    unit->repair_pad_index = NO_OBJECT;
    unit->x = (x * TILE_PIXELS + offset_x + 16) << 16;
    unit->y = (y * TILE_PIXELS + offset_y + 16) << 16;
    unit->tile_x = unit->next_tile_x = unit->saved_destination_x = (uint8_t)x;
    unit->tile_y = unit->next_tile_y = unit->saved_destination_y = (uint8_t)y;
    unit->destination_x = (uint8_t)x;
    unit->destination_y = (uint8_t)y;
    unit->facing = (x == destination_x && y == destination_y)
                 ? 0 : (uint8_t)facing_between_tiles(x, y, destination_x, destination_y);
    side->last_unit_added = index;
    if (kind == KIND_FREMEN) {
        unit->flags |= UNIT_CAN_CLOAK;
    }
    switch (kind) {
    case KIND_DEATH_HAND:
        unit->flags |= UNIT_AIR | UNIT_DEATH_HAND_FLIGHT;
        unit->altitude = AIR_ALTITUDE;
        unit->facing = 0;
        unit->cargo = 8;
        unit_set_state(world, side_object(side, index), UNIT_STATE_TRAVEL);    /* 0x43d5a5 */
        unit->destination_x = (uint8_t)(world->map.width / 2);
        unit->destination_y = (uint8_t)(world->map.height / 2);
        break;
    case KIND_HARVESTER:
        side->live_harvesters++;
        unit->refinery_index = least_used_refinery(world, side);
        break;
    case KIND_CARRYALL:
        side->live_carryalls++;
        if (side->request_count < CARRYALL_REQUEST_SLOTS) side->request_count++;
        side->carryalls_in_requests++;
        unit->flags |= UNIT_AIR;
        unit->altitude = AIR_ALTITUDE;
        carryall_enters_from_edge(world, side_object(side, index), x, y, destination_x, destination_y);
        break;
    case KIND_SANDWORM:
        unit->flags |= UNIT_NOT_DRAWN;
        break;
    case KIND_FRIGATE:
    case KIND_ORNITHOPTER:
    case KIND_BIRD:
        unit->flags |= UNIT_AIR;
        unit->altitude = AIR_ALTITUDE;
        break;
    default:
        break;
    }
    GameObject *object = side_object(side, index);
    if ((x != destination_x || y != destination_y) && kind != KIND_DEATH_HAND && kind != KIND_CARRYALL) {
        unit->destination_x = (uint8_t)destination_x;
        unit->destination_y = (uint8_t)destination_y;
        unit_set_state(world, object, UNIT_STATE_MOVE_TO_TILE);
    } else if (kind == KIND_HARVESTER) {
        unit_set_state(world, object, UNIT_STATE_HARVEST);
    } else if (side_index != world->local_side && world->game_type == GAME_CAMPAIGN
               && kind != KIND_CARRYALL && kind != KIND_FRIGATE && kind != KIND_DEATH_HAND) {
        unit_set_state(world, object, UNIT_STATE_HUNT);
    }
    if (kind == KIND_SANDWORM) {
        unit->countdown = world->data->vars.sandworm_initial_sleep;
        unit_set_state(world, object, UNIT_STATE_WORM_SLEEP);
        unit->flags |= UNIT_NOT_DRAWN;
    }
    if (ground) {
        MapCell *cell = map_cell(&world->map, x, y);
        if (template->infantry) {
            occupy_infantry_slot(world, unit, side_index, x, y);
        } else {
            /* "Tile already occupied by unit" is a warning only */
            cell->flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | (uint32_t)side_index
                        | CELL_VEHICLE_OR_BUILDING;
        }
    }
    return index;
}

/* ---- helpers shared by the states ---- */

/* 0x4854d0: the unit stands on a building cell, or reserved one as its
   next tile while that reservation is marked. */
bool unit_on_building_cell(World *world, const Unit *unit)
{
    if (map_cell(&world->map, unit->tile_x, unit->tile_y)->flags & CELL_BUILDING) return true;
    return (unit->flags & UNIT_BLOCK_TO_MARKED)
        && (map_cell(&world->map, unit->next_tile_x, unit->next_tile_y)->flags & CELL_BUILDING);
}

bool unit_can_be_displaced(const World *world, const GameObject *object, bool waiting_too)
{
    /* 0x487700: not while moving to a tile (8) or carried (20), not while
       waiting for a carryall (18) unless asked, never an aircraft, a carried
       unit or a consumed one (flags 0x400140) */
    const Unit *unit = &object->as.unit;
    (void)world;
    if (unit->flags & (UNIT_AIR | UNIT_CARRIED | UNIT_CONSUMED)) return false;
    if (unit->state == UNIT_STATE_WAIT_CARRYALL && !waiting_too) return false;
    return unit->state != UNIT_STATE_MOVE_TO_TILE && unit->state != 20;
}

/* GetNextUnitOnTile (0x4a20a0): a unit standing on (x, y) or bound for it
   (+0x4c / +0x4d, without the bit-28 test of 0x4a1e00), sandworms,
   aircraft, carried and consumed units left out. */
static bool unit_counts_on_tile(const World *world, const Unit *unit, int x, int y)
{
    if (template_of(world, unit)->special_kind == KIND_SANDWORM) return false;
    if (unit->flags & (UNIT_AIR | UNIT_CARRIED | UNIT_CONSUMED)) return false;
    return (unit->next_tile_x == x && unit->next_tile_y == y) || (unit->tile_x == x && unit->tile_y == y);
}

void unit_scatter_on_tile(World *world, Side *side, GameObject *mover, int x, int y)
{
    /* 0x47fdc0: the side comes from the cell, through UnitAtPoint
       (0x4a1e70) at the cell's top-left pixel; no unit found there ends
       the call. Then every unit of that side on the cell (0x4a20a0) that
       may be displaced, does not travel (state 7) and is not the mover
       steps aside. The original's second argument is not read either. */
    (void)side;
    int occupant_side;
    if (combat_unit_on_tile(world, x << 5, y << 5, false, &occupant_side) == NULL) return;
    Side *occupant = &world->sides[occupant_side];
    for (uint16_t i = side_first(occupant, OBJECT_UNIT); i != NO_OBJECT; i = side_object(occupant, i)->next) {
        GameObject *other = side_object(occupant, i);
        Unit *unit = &other->as.unit;
        if (!unit_counts_on_tile(world, unit, x, y)) continue;
        if (!unit_can_be_displaced(world, other, false) || unit->state == UNIT_STATE_TRAVEL || other == mover) continue;
        unit_set_state(world, other, UNIT_STATE_STEP_ASIDE);
    }
}

static GameObject *object_by_index(World *world, int side, uint16_t index)
{
    if (side < 0 || side >= SIDE_COUNT || index == NO_OBJECT || index >= SIDE_POOL_SIZE) {
        return NULL;
    }
    return side_object(&world->sides[side], index);
}

/* Dock tile of a building (spec 7.1.1). */
static void building_dock(const World *world, const Building *building, int *dock_x, int *dock_y)
{
    const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
    *dock_x = ((building->x >> 16) / TILE_PIXELS) + template->exit_x;
    *dock_y = (((building->y >> 16) - template->height_px) / TILE_PIXELS) + template->exit_y;
}

static bool at_dock(const Unit *unit, int dock_x, int dock_y)
{
    if (unit->tile_x == dock_x && unit->tile_y == dock_y) return true;
    return (unit->flags & UNIT_BLOCK_TO_MARKED) && unit->next_tile_x == dock_x && unit->next_tile_y == dock_y;
}

/* ---- spice ---- */

/* 0x4368e0. The original takes a half-open rectangle and clamps it to the
   map; every caller passes the 3 x 3 block (x - 1 .. x + 2) or the whole
   map (Setup 0x452a95), which is the inclusive rectangle here. The thick
   tile is word 0x4dacc8[pattern[(y & 7) * 8 + (x & 7)]] (0x4369c7); the
   thin one word 0x4dadd0[mask] (0x436a1d .. 0x436b49). */
void spice_redraw_tiles(World *world, int x0, int y0, int x1, int y1)
{
    Map *map = &world->map;
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (!map_contains(map, x, y)) continue;
            MapCell *cell = map_cell(map, x, y);
            unsigned level = map_spice_level(cell);
            if (level >= 3) {
                cell->tile = THICK_TILES[world->spice_pattern[(y & 7) * 8 + (x & 7)] & 3];
            } else if (level >= 1) {
                unsigned mask = 0;
                int bit = 0;
                for (int dy = -1; dy <= 1; dy++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        if (dx == 0 && dy == 0) continue;
                        bool spice = !map_contains(map, x + dx, y + dy) || map_spice_level(map_cell(map, x + dx, y + dy)) > 0;
                        if (spice) mask |= 1u << bit;
                        bit++;
                    }
                }
                cell->tile = THIN_EDGE_TILE[mask];
            }
        }
    }
}

/* 0x435620: when (x, y) is not already at level 3 or 4, look at the 3 x 3
   block round it (clipped to the map) in row order and move (x, y) to every
   cell of level 3 or more that is not the cell (x, y) points to at that
   moment, so the last such cell wins; true when it moved. */
static bool thicker_spice_nearby(World *world, int *x, int *y)
{
    Map *map = &world->map;
    int level = map_spice_level(map_cell(map, *x, *y));
    if (level == 3 || level == 4) return false;
    int left = *x - 1 < 0 ? 0 : *x - 1, right = *x + 2 > map->width ? map->width : *x + 2;
    int top = *y - 1 < 0 ? 0 : *y - 1, bottom = *y + 2 > map->height ? map->height : *y + 2;
    bool moved = false;
    for (int row = top; row < bottom; row++) {
        for (int column = left; column < right; column++) {
            if (map_spice_level(map_cell(map, column, row)) < 3) continue;
            if (column == *x && row == *y) continue;
            *x = column;
            *y = row;
            moved = true;
        }
    }
    return moved;
}

/* 0x435410: the spice target. The remembered target (+0x50) while it still
   holds spice; otherwise the free spice cell (no occupant bits 0x3f8)
   nearest (Manhattan) to the remembered target, ties going to the one
   nearest to the refinery's tile (x >> 21, y >> 21; the remembered target
   again without a refinery); none closer than width + height means no
   spice. The result is moved onto thicker spice next to it (0x435620). */
bool harvester_find_spice(World *world, Side *side, const Unit *unit, int *out_x, int *out_y)
{
    Map *map = &world->map;
    int target_x = unit->saved_destination_x, target_y = unit->saved_destination_y;
    if (map_contains(map, target_x, target_y) && map_spice_level(map_cell(map, target_x, target_y)) > 0) {
        *out_x = target_x;
        *out_y = target_y;
        return true;
    }
    int anchor_x = target_x, anchor_y = target_y;
    GameObject *refinery = object_by_index(world, side->index, unit->refinery_index);
    if (refinery != NULL && refinery->kind == OBJECT_BUILDING
        && world->data->templates.buildings[refinery->as.building.template_index].kind == BUILDING_KIND_REFINERY) {
        anchor_x = refinery->as.building.x >> 21;
        anchor_y = refinery->as.building.y >> 21;
    }
    int limit = map->width + map->height;
    int best = limit, best_tie = limit;
    int best_x = -1, best_y = -1;
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            const MapCell *cell = map_cell(map, x, y);
            if (map_spice_level(cell) == 0 || (cell->flags & 0x3f8u)) continue;
            int distance = abs(target_x - x) + abs(target_y - y);
            int tie = abs(anchor_x - x) + abs(anchor_y - y);
            if (distance < best || (distance == best && tie < best_tie)) {
                best = distance;
                best_tie = tie;
                best_x = x;
                best_y = y;
            }
        }
    }
    if (best >= limit || best_x < 0) return false;
    thicker_spice_nearby(world, &best_x, &best_y);
    *out_x = best_x;
    *out_y = best_y;
    return true;
}

static void start_drive_to(World *world, Unit *unit, GameObject *object, int x, int y)
{
    unit->destination_x = unit->saved_destination_x = (uint8_t)x;
    unit->destination_y = unit->saved_destination_y = (uint8_t)y;
    unit_set_state(world, object, UNIT_STATE_HARVESTER_DRIVE);
}

/* ---- the states ---- */

/* State 2, idle (0x4803a8). Soldiers stand (animation 0) every idle tick,
   the Death Hand travels on, a bird flies to a random tile, a carrier
   takes its next job; then a harvester on spice harvests and one off
   spice does nothing more, while every other unit, on its phase tick or
   with a target and when not hidden or fading (0x487830), guards, and
   sweeps its turret when GuardFire finds nothing (0x48106e). */
static void state_idle(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    if (template->infantry) unit_set_animation(world, unit, 0);
    if (template->special_kind == KIND_DEATH_HAND) {
        unit_set_state(world, object, UNIT_STATE_TRAVEL);    /* 0x480409: the missile never rests */
    }
    if (template->special_kind == KIND_BIRD) {
        unit->destination_x = (uint8_t)(rng_next(&world->rng) % (uint32_t)world->map.width);
        unit->destination_y = (uint8_t)(rng_next(&world->rng) % (uint32_t)world->map.height);
        unit_set_state(world, object, UNIT_STATE_TRAVEL);
    } else if (template->special_kind == KIND_CARRYALL || template->special_kind == KIND_FRIGATE) {
        if (transport_carryall_idle(world, side, object)) return;
    }
    if (template->special_kind == KIND_HARVESTER) {
        if (map_spice_level(map_cell(&world->map, unit->tile_x, unit->tile_y)) > 0) {
            unit_set_state(world, object, UNIT_STATE_HARVEST);
        }
        return;
    }
    if ((world->ticks & 7) != (uint32_t)(object->index & 7) && unit->target_index == NO_OBJECT) return;
    if (unit_is_hidden(unit)) return;
    if (unit_guard_fire(world, side, object)) return;
    turret_sweep(world, unit);
}

/* State 33 (0x481102): count +0x29 down one per tick, then state 2. */
static void state_wait(World *world, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->cargo == 0) {
        unit_set_state(world, object, UNIT_STATE_IDLE);
        return;
    }
    unit->cargo--;
}

static void state_travel(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->flags & UNIT_DEATH_HAND_FLIGHT) {
        /* 0x481138: after the burst the missile turns dying through
           SetUnitState and flies on for its dying delay */
        if (!death_hand_flight(world, side, object)) unit_set_state(world, object, UNIT_STATE_DYING);
        return;
    }
    if (unit->flags & UNIT_AIR) {
        const UnitTemplate *template = template_of(world, unit);
        if (template->special_kind == KIND_FRIGATE && (unit->flags & UNIT_CARRIED)) {
            /* 0x481150: the primary starport animates while a loaded frigate is inbound */
            uint16_t starport = side->primary[building_primary_slot(BUILDING_KIND_STARPORT)];
            if (starport != NO_OBJECT) side_object(side, starport)->as.building.flags |= BUILDING_ONE_SHOT_ACTIVITY;
        }
        if ((unit->flags & (UNIT_HEADING_TO_PICKUP | UNIT_CARRIED)) == UNIT_HEADING_TO_PICKUP
            && unit->cargo < CARRYALL_REQUEST_SLOTS && side->requests[unit->cargo].status == REQUEST_CANCELLED) {
            /* 0x4811ab: the request was called off on the way; back to idle */
            unit->flags &= ~(uint32_t)UNIT_HEADING_TO_PICKUP;
            unit_set_state(world, object, UNIT_STATE_IDLE);
            return;
        }
        if (!unit_fly_to_target(world, side, object, false)) {
            /* 0x4811ec: arrived aircraft always go idle; a delivery carrier
               starts its descent from the idle state a tick later (0x48049b) */
            unit_set_state(world, object, UNIT_STATE_IDLE);
        }
        return;
    }
    /* 0x481213: on arrival the follow-up state +0x14 is set as it is, and
       1, 7 and 18 become op 2, which itself restores a saved +0x14 */
    if (!move_unit(world, side, object)) {
        int next = unit->previous_state;
        if (next == 1 || next == UNIT_STATE_TRAVEL || next == UNIT_STATE_WAIT_CARRYALL) next = UNIT_STATE_IDLE;
        unit_set_state(world, object, next);
    }
}

static void state_move_to_tile(World *world, Side *side, GameObject *object)
{
    /* esMoveToTile (0x481240): UnitOnTile (0x4a1e70) at the destination's
       top-left corner names the occupant. Same-side infantry next to an
       infantry mover is ignored while the cell has a free sub-slot or is
       the mover's reserved next tile; a hostile occupant is ignored when
       CanUnitUseSquare (mode 0) lets the mover in; the mover itself is no
       obstacle. A remaining friendly occupant is asked to scatter
       (0x47fdc0), a hostile one is waited for. */
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    bool harvester = template->special_kind == KIND_HARVESTER;
    if (template->special_kind == KIND_CARRYALL) {
        unit_set_state(world, object, UNIT_STATE_IDLE);
        return;
    }
    int dest_x = unit->destination_x, dest_y = unit->destination_y;
    int occupant_side = NO_SIDE;
    GameObject *blocker = combat_unit_on_tile(world, dest_x * TILE_PIXELS, dest_y * TILE_PIXELS, false, &occupant_side);
    if (blocker != NULL) {
        if (occupant_side == side->index) {
            if (template_of(world, &blocker->as.unit)->infantry && template->infantry
                && (free_infantry_slot_mask(map_cell(&world->map, dest_x, dest_y)->flags) != 0
                    || (unit->next_tile_x == dest_x && unit->next_tile_y == dest_y))) {
                blocker = NULL;
            }
        } else if (world->diplomacy[side->index][occupant_side] != 0
                   && can_unit_use_square(world, dest_x, dest_y, object, side->index, ROUTE_STRICT)) {
            blocker = NULL;
        }
    }
    if (blocker == NULL || blocker == object) {
        /* 0x48137f: a refused straight move sets the end state, and the
           standing test below runs as well, so the state is set twice */
        if (!move_unit_simple(world, side, object, true, true)) {
            unit_set_state(world, object, harvester ? UNIT_STATE_HARVEST : UNIT_STATE_IDLE);
        }
    } else if (world->diplomacy[side->index][occupant_side] == 0) {
        unit_scatter_on_tile(world, &world->sides[occupant_side], object, dest_x, dest_y);
    }
    /* 0x4813b1: a unit that is not mid-step gives up unless it still stands
       on a building cell (0x4854d0), so a unit leaving a factory keeps
       waiting at the exit while one blocked in the open goes idle */
    if (unit->steps_left == 0 && !unit_on_building_cell(world, unit)) {
        unit_set_state(world, object, harvester ? UNIT_STATE_HARVEST : UNIT_STATE_IDLE);
    }
}

/* State 9 (0x4813f2): step aside to a free neighbour; with none free, ask
   the friendly neighbours to step aside first (the crowd grows outward)
   and try again next tick; nobody to ask: back to the previous state. */
static void state_step_aside(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->steps_left > 0) {
        move_unit(world, side, object);
        return;
    }
    int x, y;
    if (find_free_neighbour(world, object, side->index, &x, &y)) {
        unit->destination_x = (uint8_t)x;
        unit->destination_y = (uint8_t)y;
        if (unit->previous_state == UNIT_STATE_HUNT) {
            unit->saved_destination_x = (uint8_t)x;    /* 0x481449: a hunter keeps the new spot */
            unit->saved_destination_y = (uint8_t)y;
        }
        if (move_unit(world, side, object)) {
            if (unit->flags & UNIT_BLOCK_TO_MARKED) unit_set_state(world, object, UNIT_STATE_TRAVEL);
            return;
        }
    } else {
        bool pushed = false;
        for (int facing = 0; facing < 32; facing += 4) {
            int nx, ny;
            next_square_in_direction(unit->tile_x, unit->tile_y, facing, &nx, &ny);
            /* 0x4814c0: UnitOnTile at the cell's top-left corner */
            int occupant = NO_SIDE;
            GameObject *neighbour = combat_unit_on_tile(world, nx * TILE_PIXELS, ny * TILE_PIXELS, false, &occupant);
            if (neighbour == NULL || world->diplomacy[side->index][occupant] != 0) continue;
            if (!unit_can_be_displaced(world, neighbour, false)) continue;
            int state = neighbour->as.unit.state;
            if (state == UNIT_STATE_TRAVEL || state == UNIT_STATE_LEAVE_PAD || state == UNIT_STATE_HARVESTER_DRIVE
                || state == UNIT_STATE_STEP_ASIDE) continue;
            unit_set_state(world, neighbour, UNIT_STATE_STEP_ASIDE);
            pushed = true;
        }
        if (pushed) return;
    }
    /* 0x481531 */
    int previous = unit->previous_state;
    unit_set_state(world, object, previous == UNIT_STATE_DEAD || previous == UNIT_STATE_WAIT_CARRYALL ? UNIT_STATE_IDLE : previous);
}

static void state_harvester_drive(World *world, Side *side, GameObject *object)
{
    if (!move_unit(world, side, object)) {
        unit_set_state(world, object, UNIT_STATE_HARVEST);
        return;
    }
    maybe_request_lift(world, side, object);
}

static void state_harvest(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->countdown > 0) {
        unit->countdown--;
        return;
    }
    if (unit->cargo >= HARVESTER_FULL) {
        unit_set_state(world, object, UNIT_STATE_RETURN_TO_REFINERY);
        return;
    }
    int x = unit->tile_x, y = unit->tile_y;
    if (thicker_spice_nearby(world, &x, &y)) {
        /* 0x481652: thicker spice next door. Free (strict test): drive there.
           Taken by a unit that is not a harvester: drive there anyway. Taken
           by a harvester or by nothing found: drive on to the old target */
        if (can_unit_use_square(world, x, y, object, side->index, ROUTE_STRICT)) {
            start_drive_to(world, unit, object, x, y);
            return;
        }
        int occupant_side = NO_SIDE;
        GameObject *occupant = combat_unit_on_tile(world, (x & 0xff) << 5, (y & 0xff) << 5, false, &occupant_side);
        if (occupant != NULL && template_of(world, &occupant->as.unit)->special_kind != KIND_HARVESTER) {
            start_drive_to(world, unit, object, x, y);
        } else {
            unit_set_state(world, object, UNIT_STATE_HARVESTER_DRIVE);    /* 0x4820a2: the target is kept */
        }
        return;
    }
    /* the tile being worked is remembered as the spice target (0x481713) */
    unit->saved_destination_x = unit->tile_x;
    unit->saved_destination_y = unit->tile_y;
    MapCell *cell = map_cell(&world->map, unit->tile_x, unit->tile_y);
    unsigned level = map_spice_level(cell);
    if (level == 0) {
        int sx, sy;
        if (harvester_find_spice(world, side, unit, &sx, &sy)) {
            start_drive_to(world, unit, object, sx, sy);
        } else {
            unit_set_state(world, object, unit->cargo > 0 ? UNIT_STATE_RETURN_TO_REFINERY : UNIT_STATE_IDLE);
        }
        return;
    }
    /* 0x481746 .. 0x48198d: one level less, the tile set to stand in until
       the 3 x 3 block is fitted (0x4819c2); only the cell emptied of spice
       gets a random sand tile and its radar pixel painted the sand colour
       (SetPixelOnRadar8 / 16 with 0x5102f4 / 0x50ff60) */
    unsigned new_level;
    if (level == 1) {
        new_level = 0;
        cell->tile = SAND_TILES[rng_next(&world->rng) & 7];
    } else if (level <= 3) {
        new_level = level - 1;
        cell->tile = THIN_SPICE_TILE;
    } else if (level <= 5) {
        new_level = level - 1;
        cell->tile = THICK_SPICE_TILE;
    } else {
        new_level = 2;    /* sic (0x481914) */
        cell->tile = THICK_SPICE_TILE;
    }
    cell->flags = (cell->flags & ~(uint32_t)CELL_SPICE_MASK) | (new_level << CELL_SPICE_SHIFT);
    if (new_level == 0) {
        radar_set_pixel_colour(&world->radar, &world->map, unit->tile_x, unit->tile_y, world->radar.colours.sand);
    }
    spice_redraw_tiles(world, unit->tile_x - 1, unit->tile_y - 1, unit->tile_x + 1, unit->tile_y + 1);
    unit->countdown = (uint8_t)world->data->vars.harvest_load_spice_delay;
    unit->cargo++;
    /* 0x4819e4: the dust of the facing's eighth at the unit's pixel, on
       the ground; types of 0x40 and up make none */
    int dust = world->data->templates.special_ids[SPECIAL_ID_HARVEST_DUST + (unit->facing >> 2)];
    if (dust < 0x40) {
        explosion_spawn(world, side->index, dust, pixel_to_fixed(unit->x / 65536), pixel_to_fixed(unit->y / 65536), 0, 0, 0, 0, 0);
    }
}

/* State 13 (0x481a9c): drive to the refinery's dock and start docking on
   it (or while moving into it); an allied unit idling or attacking on the
   dock is told to step aside. Without a refinery the nearest one to the
   harvester's tile is taken (docking at once when the move ends there);
   with none at all a step in progress is finished, then the harvester
   idles. A long way from the target asks for a carryall. */
static void state_return_to_refinery(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    GameObject *refinery = object_by_index(world, side->index, unit->refinery_index);
    bool valid = refinery != NULL && refinery->kind == OBJECT_BUILDING
              && world->data->templates.buildings[refinery->as.building.template_index].kind == REFINERY_KIND;
    if (valid) {
        int dock_x, dock_y;
        building_dock(world, &refinery->as.building, &dock_x, &dock_y);
        unit->destination_x = (uint8_t)dock_x;
        unit->destination_y = (uint8_t)dock_y;
        move_unit(world, side, object);
        if (at_dock(unit, dock_x, dock_y)) {
            unit->animation_frame = 0;
            unit_set_state(world, object, UNIT_STATE_ENTER_REFINERY);
        }
        /* 0x481ba9: UnitOnTile at the dock's top-left corner; an allied
           unit there that may be moved and stands idle or hunts steps
           aside (the mover itself included) */
        int other_side = NO_SIDE;
        GameObject *other = combat_unit_on_tile(world, (dock_x & 0xff) << 5, (dock_y & 0xff) << 5, false, &other_side);
        if (other != NULL && unit_can_be_displaced(world, other, false)
            && (other->as.unit.state == UNIT_STATE_IDLE || other->as.unit.state == UNIT_STATE_HUNT)
            && world->diplomacy[side->index][other_side] == 0) {
            unit_set_state(world, other, UNIT_STATE_STEP_ASIDE);
        }
    } else {
        int dock_x = 0, dock_y = 0;
        uint16_t found = nearest_building_of_kind(world, side, unit->tile_x, unit->tile_y, REFINERY_KIND, &dock_x, &dock_y);
        if (found != NO_OBJECT) {
            unit->destination_x = (uint8_t)dock_x;
            unit->destination_y = (uint8_t)dock_y;
            unit->refinery_index = found;
            if (!move_unit(world, side, object)) {
                unit->animation_frame = 0;
                unit_set_state(world, object, UNIT_STATE_ENTER_REFINERY);
            }
        } else if (unit->steps_left > 0) {
            move_unit(world, side, object);
        } else {
            unit_set_state(world, object, UNIT_STATE_IDLE);
        }
    }
    maybe_request_lift(world, side, object);
}

/* The harvester sits on its refinery's dock: the refinery still exists, is
   a refinery and the harvester's current tile is the dock. */
static bool on_refinery_dock(World *world, Side *side, const Unit *unit, GameObject **out_refinery)
{
    GameObject *refinery = object_by_index(world, side->index, unit->refinery_index);
    if (refinery == NULL || refinery->kind != OBJECT_BUILDING
        || world->data->templates.buildings[refinery->as.building.template_index].kind != REFINERY_KIND) {
        return false;
    }
    int dock_x, dock_y;
    building_dock(world, &refinery->as.building, &dock_x, &dock_y);
    if (out_refinery != NULL) *out_refinery = refinery;
    return unit->tile_x == dock_x && unit->tile_y == dock_y;
}

/* State 14 (0x481cef): finish the step, leave with an empty load, turn to
   facing 12 on the dock, then run the EX_HARV frames up, one every six
   ticks starting at once, and unload at the last but one. */
static void state_enter_refinery(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->steps_left > 0) {
        move_unit(world, side, object);
        return;
    }
    if (unit->cargo == 0 || !on_refinery_dock(world, side, unit, NULL)) {
        unit_set_state(world, object, UNIT_STATE_LEAVE_REFINERY);
        return;
    }
    if (unit_turn_body(world, unit, REFINERY_DOCK_FACING)) return;
    if (unit->countdown > 0) {
        unit->countdown--;
        return;
    }
    unit->countdown = ENTER_FRAME_TICKS;
    unit->animation_frame++;
    int type = world->data->templates.special_ids[SPECIAL_ID_HARVESTER_EXPLOSION];
    int frames = type != 0xff ? world->data->templates.explosion_frames[type] : 1;
    if (unit->animation_frame >= frames - 1) {
        unit_set_state(world, object, UNIT_STATE_UNLOAD);
        unit->countdown = (uint8_t)world->data->vars.harvest_unload_delay;
    }
}

/* State 15 (0x481e60): after the delay, while the refinery stands and the
   harvester is on its dock, reload the delay and unload one blob (spice,
   the harvested total, EX_REF at the refinery's offset); empty or off the
   dock: leave (the load stays when the refinery went). */
static void state_unload(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->countdown > 0) {
        unit->countdown--;
        return;
    }
    GameObject *refinery = NULL;
    if (!on_refinery_dock(world, side, unit, &refinery)) {
        unit_set_state(world, object, UNIT_STATE_LEAVE_REFINERY);
        return;
    }
    unit->countdown = (uint8_t)world->data->vars.harvest_unload_delay;
    if (unit->cargo == 0) {
        unit_set_state(world, object, UNIT_STATE_LEAVE_REFINERY);
        return;
    }
    credits_add_spice(side, world->data->vars.harvest_blob_value);
    side->spice_harvested += world->data->vars.harvest_blob_value;
    unit->cargo--;
    int type = world->data->templates.special_ids[SPECIAL_ID_REFINERY_SMOKE];
    if (type != 0xff && refinery != NULL) {
        const Building *building = &refinery->as.building;
        explosion_spawn(world, side->index, type,
                        pixel_to_fixed(building->x / 65536 + world->data->vars.refinery_explosion_offset_x),
                        pixel_to_fixed(building->y / 65536 + world->data->vars.refinery_explosion_offset_y), 0, 0, 0, 0, 0);
    }
}

/* State 16 (0x482035): run the frames back down, one every six ticks;
   then the spice target becomes the destination (the remembered target is
   left as it is), or with no spice a free cell next to the harvester; it
   drives off in either case. */
static void state_leave_refinery(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->countdown > 0) {
        unit->countdown--;
        return;
    }
    unit->countdown = ENTER_FRAME_TICKS;
    if (unit->animation_frame > 0) {
        unit->animation_frame--;
        return;
    }
    int sx, sy;
    if (harvester_find_spice(world, side, unit, &sx, &sy)) {
        unit->destination_x = (uint8_t)sx;
        unit->destination_y = (uint8_t)sy;
    } else {
        /* 0x482091: FindDropTarget (0x486510) round the current target */
        int fx = unit->destination_x, fy = unit->destination_y;
        delivery_landing_cell(world, side->index, &fx, &fy);
        unit->destination_x = (uint8_t)fx;
        unit->destination_y = (uint8_t)fy;
    }
    unit_set_state(world, object, UNIT_STATE_HARVESTER_DRIVE);
}

static bool state_dying(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->death_delay > 0) {
        unit->death_delay--;
        /* 0x48231d: a dying aircraft flies on; the Death Hand keeps its
           smoke trail going south through DeathHandFlight (0x47cff0) */
        if (!(unit->flags & UNIT_AIR)) return true;
        if (unit->flags & UNIT_DEATH_HAND_FLIGHT) {
            death_hand_flight(world, side, object);
        } else {
            unit_fly_to_target(world, side, object, false);
        }
        return true;
    }
    /* 0x4820dc: an aircraft clears its bit 23; a used-up unit (0x400000)
       or an aircraft (0x40) leaves the ground cells alone, so an MCV that
       became a yard or a unit that changed sides does not free the cell
       its successor now holds */
    if ((unit->flags & UNIT_AIR) || !(unit->flags & UNIT_CONSUMED)) unit_release_cells(world, object, side->index);
    return false;
}

static void state_rise(World *world, GameObject *object)
{
    /* 0x4806d4: the height test comes before the climb, so the carrier
       turns idle one tick after reaching cruising height */
    Unit *unit = &object->as.unit;
    if (unit->altitude >= AIR_ALTITUDE) {
        unit_set_state(world, object, UNIT_STATE_IDLE);
        return;
    }
    unit->altitude += 1 << 16;
}

/* 0x47d7d0: see unit.h. */
bool unit_turn_aircraft(World *world, Unit *unit, int wanted)
{
    if (unit->facing == wanted) return true;
    if (unit->body_turn_countdown > 0) {
        unit->body_turn_countdown--;
        return false;
    }
    unit->body_turn_countdown = template_of(world, unit)->body_turn_delay;
    int clockwise = (wanted - unit->facing + 32) % 32;
    int counter = (unit->facing - wanted + 32) % 32;
    /* 0x47d83a: a tie (16 steps both ways) turns counter-clockwise */
    unit->facing = (uint8_t)((clockwise < counter ? unit->facing + 1 : unit->facing - 1) & 31);
    return false;
}

/* FlyToTarget converts 16.16 positions to pixels and pixels to tiles
   rounding toward zero (cdq; and edx, mask; add; sar), unlike an
   arithmetic shift, which matters 4 tiles outside the left / top edge. */
static int32_t pixel_toward_zero(int32_t fixed) { return fixed / 65536; }
static int tile_toward_zero(int32_t pixel) { return pixel / TILE_PIXELS; }

bool unit_fly_to_target(World *world, Side *side, GameObject *object, bool cruise)
{
    /* 0x47d2f0. A dying aircraft keeps its step and heading (0x47d309); a
       cruising one flies at template speed and still turns towards its
       turret facing (0x47d6e7); otherwise it steers to the target. */
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    int32_t speed = unit->step;
    bool dying = unit->state == UNIT_STATE_DYING;
    bool done = cruise || dying;
    bool turn = !dying;
    (void)side;
    if (!done) {
        int kind = template->special_kind;
        if (kind == KIND_ORNITHOPTER || kind == KIND_BIRD) {
            /* wing flap: frames 0..2 and back, with a pause at the top */
            if (unit->countdown > 0) {
                unit->countdown--;
            } else {
                unit->countdown = 4;
                if (unit->prone == 0) {
                    if (unit->animation_frame >= 2) {
                        unit->prone = 1;
                        unit->countdown = 20;
                    } else {
                        unit->animation_frame++;
                    }
                } else if (unit->animation_frame == 0) {
                    unit->prone = 0;
                } else {
                    unit->animation_frame--;
                }
            }
        }
        /* 0x47d378: the tile bytes are compared unsigned, so a carrier
           leaves once a byte reaches width + 4 / height + 4 (a tile left of
           or above the map wraps to 255) */
        int margin = 4;
        bool outside = unit->next_tile_x >= world->map.width + margin || unit->next_tile_y >= world->map.height + margin;
        if (outside && (unit->flags & UNIT_DELIVERY_FLIGHT) && (unit->flags & UNIT_LEAVING)) {
            unit_set_state(world, object, UNIT_STATE_DYING);
            return true;
        }
        /* 0x47d3cf: the destination bytes are zero-extended, so a map-edge
           exit of -4 (stored as 252) lies 252 tiles to the east or south:
           a carrier leaving towards the west or north edge crosses the
           whole map and dies once it passes width + 4 / height + 4 */
        int32_t target_x = ((int32_t)unit->destination_x << 21) + 0x100000;
        int32_t target_y = ((int32_t)unit->destination_y << 21) + 0x100000;
        int32_t px = pixel_toward_zero(unit->x), tx = pixel_toward_zero(target_x);
        int32_t py = pixel_toward_zero(unit->y), ty = pixel_toward_zero(target_y);
        int tile_x = tile_toward_zero(px), tile_y = tile_toward_zero(py);
        int target_tile_x = tile_toward_zero(tx), target_tile_y = tile_toward_zero(ty);
        if (kind != KIND_ORNITHOPTER && tile_x == target_tile_x && tile_y == target_tile_y) {
            bool moved = false;
            if (px / 2 < tx / 2) { unit->x += 1 << 16; moved = true; }
            else if (px / 2 > tx / 2) { unit->x -= 1 << 16; moved = true; }
            if (py / 2 < ty / 2) { unit->y += 1 << 16; moved = true; }
            else if (py / 2 > ty / 2) { unit->y -= 1 << 16; moved = true; }
            return moved;
        }
        int dx = target_tile_x - tile_x, dy = target_tile_y - tile_y;
        int distance = dx * dx + dy * dy;
        if (!(unit->flags & UNIT_STRIKE) && (unit->flags & (UNIT_CARRIED | UNIT_HEADING_TO_PICKUP | UNIT_DELIVERY_FLIGHT))
            && distance <= 16) {
            speed = speed > 0x10000 ? (int32_t)((double)speed * 0.95) : 0x10000;    /* decelerate by 0.95 a tick (0x4d40b8) */
        } else {
            speed = template->speed;
        }
        if (kind == KIND_ORNITHOPTER) {
            /* 0x47d5ec: within 32 (squared tiles) it stops steering and flies
               straight over the target, dropping a bomb every eighth tick
               below 16; with the bombs gone it stops steering anywhere and
               leaves along its heading (0x47d641) */
            if (distance < 32) {
                /* the bomb is used up even when the primary weapon is
                   missing and no bullet is made (0x47d637) */
                if (distance < 16 && (world->ticks & 7) == 0 && unit->cargo > 0) {
                    bullet_spawn(world, side->index, template->primary_weapon, 0, object->index, px, py, px, py, NO_OBJECT,
                                 NO_SIDE);
                    unit->cargo--;
                }
                done = true;
            }
            if (unit->cargo == 0) {
                done = true;
                unit->flags |= UNIT_LEAVING;
            }
        }
        if (tile_x == target_tile_x || tile_y == target_tile_y) {
            unit->flags &= ~(uint32_t)UNIT_ON_COURSE;
        }
        /* 0x47d6aa: both differences are divided toward zero */
        unit->turret_facing = (uint8_t)(trig_angle(pixel_toward_zero(unit->x - target_x),
                                                   pixel_toward_zero(target_y - unit->y)) / 128);
        unit->flags |= UNIT_ON_COURSE;
        turn = !done;
    } else if (!dying) {
        speed = template->speed;
    }
    unit->step = speed;
    if (turn) {
        unit_turn_aircraft(world, unit, unit->turret_facing);
    }
    int radius = (speed >> 11) & 511;
    unit->x += world->trig.sine[unit->facing & 31][radius];
    unit->y -= world->trig.cosine[unit->facing & 31][radius];
    /* 0x47d75a: ClearCellBit23 (0x487590) at the old blockTo */
    if (map_contains(&world->map, unit->next_tile_x, unit->next_tile_y)) {
        map_cell(&world->map, unit->next_tile_x, unit->next_tile_y)->flags &= ~(uint32_t)CELL_AIRCRAFT;
    }
    unit->tile_x = unit->next_tile_x = (uint8_t)tile_toward_zero(pixel_toward_zero(unit->x));
    unit->tile_y = unit->next_tile_y = (uint8_t)tile_toward_zero(pixel_toward_zero(unit->y));
    if (map_contains(&world->map, unit->tile_x, unit->tile_y)) {
        map_cell(&world->map, unit->tile_x, unit->tile_y)->flags |= CELL_AIRCRAFT;
    }
    unit->steps_left = 0;    /* 0x47d7aa */
    return true;
}

bool find_free_neighbour_of(World *world, const GameObject *object, int side, int *out_x, int *out_y)
{
    return find_free_neighbour(world, object, side, out_x, out_y);
}

/* State 21: a delivery carrier unloads over its drop tile. */
static void state_carryall_job(World *world, Side *side, GameObject *object)
{
    transport_carryall_job(world, side, object);
}

/* The carryall request of states 11 and 13 (0x482a04). */
static void maybe_request_lift(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    /* 0x481cdd: not mid-step, not with a reserved next tile */
    if (unit->steps_left > 0 || (unit->flags & UNIT_BLOCK_TO_MARKED)) return;
    int64_t dx = unit->destination_x - unit->tile_x, dy = unit->destination_y - unit->tile_y;
    if (dx * dx + dy * dy > world->data->vars.harvester_drive_distance) {
        transport_request(world, side, object, unit->state);
    }
}

/* State 26: leave the repair pad or the starport through a free neighbour. */
static void state_leave_pad(World *world, Side *side, GameObject *object)
{
    /* 0x482c3a: a free neighbour becomes the destination of a state-8
       move; with none free, a random tile of the 3 x 3 block around the
       unit is tried and its friendly occupant asked to step aside, then
       the unit waits 50 ticks */
    Unit *unit = &object->as.unit;
    if (unit->countdown > 0) unit->countdown--;
    int x, y;
    if (find_free_neighbour(world, object, side->index, &x, &y)) {
        unit->destination_x = (uint8_t)x;
        unit->destination_y = (uint8_t)y;
        unit_set_state(world, object, UNIT_STATE_MOVE_TO_TILE);
        return;
    }
    if (unit->countdown > 0) return;
    /* 0x482c95: byte cells, so -1 wraps to 255 before UnitOnTile clamps it */
    uint8_t nx = (uint8_t)((uint32_t)rng_next(&world->rng) % 3u + unit->tile_x - 1);
    uint8_t ny = (uint8_t)((uint32_t)rng_next(&world->rng) % 3u + unit->tile_y - 1);
    int occupant = NO_SIDE;
    GameObject *neighbour = combat_unit_on_tile(world, nx << 5, ny << 5, false, &occupant);
    if (neighbour == NULL || neighbour == object || world->diplomacy[side->index][occupant] != 0) return;
    if (!unit_can_be_displaced(world, neighbour, false)) return;
    unit_set_state(world, neighbour, UNIT_STATE_STEP_ASIDE);
    unit->countdown = 50;
}

/* State 30: MCV deploy into a construction yard (0x4833d9, spec 7.1.2).
   A step in progress is finished towards the saved destination first;
   then the MCV turns to facing 29 and the side's first construction-yard
   template (house mask holds the side's house) is placed one tile up and
   left. The original searches past the template count without end when
   no template fits; the port gives up. A blocked area writes state 2
   directly (no SetUnitState). The yard takes the MCV's share of hit
   points through a float ratio (0x4834cb); the MCV is used up and dies
   with its usual dying delay. */
static void state_mcv_deploy(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->steps_left > 0) {
        unit->destination_x = unit->saved_destination_x;
        unit->destination_y = unit->saved_destination_y;
        move_unit(world, side, object);
        return;
    }
    if (unit_turn_body(world, unit, 29)) return;
    const Templates *templates = &world->data->templates;
    int yard = -1;
    for (int i = 0; i < templates->building_count; i++) {
        const BuildingTemplate *template = &templates->buildings[i];
        if ((template->house_mask & (1u << side->house)) && template->kind == BUILDING_KIND_CONSTRUCTION_YARD) {
            yard = i;
            break;
        }
    }
    if (yard < 0) return;    /* "Cannot find correct construction yard" */
    if (!building_mcv_area_free(world, unit->tile_x, unit->tile_y)) {
        unit->state = UNIT_STATE_IDLE;
        return;
    }
    map_cell(&world->map, unit->tile_x, unit->tile_y)->flags &= ~(uint32_t)CELL_VEHICLE_OR_BUILDING;
    float share = (float)((double)unit->hit_points / (double)template_of(world, unit)->hit_points);
    /* ModelAddBuilding with the yard animation on (0x4834a0) and S_BUILDUP
       for the local side (0x48350c) */
    uint16_t index = building_spawn(world, side->index, yard, unit->tile_x - 1, unit->tile_y - 1, false, false, false);
    if (side->index == world->local_side) {
        int sound = uib_find_key(&world->data->samples, "S_BUILDUP");
        if (sound >= 0) world_sound_at(world, sound, unit->tile_x, unit->tile_y);
    }
    if (index != NO_OBJECT) {
        side_object(side, index)->as.building.hit_points = (int32_t)((double)templates->buildings[yard].hit_points * (double)share);
    }
    unit->flags |= UNIT_NOT_DRAWN | UNIT_CONSUMED;    /* 0x483575: 0x600000 goes to the unit */
    unit_set_state(world, object, UNIT_STATE_DYING);
}

static GameObject *target_of(World *world, const Unit *unit)
{
    return object_by_index(world, unit->target_side, unit->target_index);
}

static bool target_alive(World *world, const Unit *unit, ObjectKind kind)
{
    GameObject *target = target_of(world, unit);
    if (target == NULL || target->kind != kind) return false;
    if (kind == OBJECT_UNIT) return target->as.unit.state != UNIT_STATE_DYING;
    return target->as.building.state != BUILDING_STATE_DYING;
}

static void go_to_destination_then_idle(World *world, GameObject *object)
{
    Unit *unit = &object->as.unit;
    unit->target_index = NO_OBJECT;
    unit_set_state(world, object, UNIT_STATE_TRAVEL);
    unit->previous_state = 1;
}

/* AttackUnit (0x47ede0): false when the target is gone. */
static bool attack_unit(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->target_index == NO_OBJECT || !target_alive(world, unit, OBJECT_UNIT)) {
        if (unit->steps_left > 0) {
            move_unit(world, side, object);
            return true;
        }
        return false;
    }
    const Unit *target = &target_of(world, unit)->as.unit;
    if (!map_contains(&world->map, target->next_tile_x, target->next_tile_y)) return false;
    if (unit_can_attack_tile(world, object, target->tile_x, target->tile_y, (target->flags & UNIT_AIR) != 0)
        && unit->steps_left == 0) {
        if (unit->reload_countdown > 0) return true;
        unit->destination_x = unit->tile_x;
        unit->destination_y = unit->tile_y;
        unit_shoot(world, side, object, target->x >> 16, target->y >> 16, unit->target_index, unit->target_side, OBJECT_UNIT);
        return true;
    }
    unit->destination_x = target->next_tile_x;
    unit->destination_y = target->next_tile_y;
    move_unit(world, side, object);
    return true;
}

/* AttackBuilding (0x47eff0). */
static bool attack_building(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->target_index == NO_OBJECT || !target_alive(world, unit, OBJECT_BUILDING)) {
        if (unit->steps_left > 0) {
            move_unit(world, side, object);
            return true;
        }
        return false;
    }
    GameObject *target = target_of(world, unit);
    const Building *building = &target->as.building;
    int kind = template_of(world, unit)->special_kind;
    /* the nearest solid cell of the building (0x47f670 stand-in) */
    const BuildingTemplate *template = &world->data->templates.buildings[building->template_index];
    int best_x = building->origin_x, best_y = building->origin_y, best = 0x7fffffff;
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            if (!((template->solid_mask >> (row * 4 + column)) & 1u)) continue;
            int cx = building->origin_x + column, cy = building->origin_y + row;
            int d = abs(cx - unit->tile_x) + abs(cy - unit->tile_y);
            if (d < best) { best = d; best_x = cx; best_y = cy; }
        }
    }
    if (kind == KIND_ENGINEER || kind == KIND_SABOTEUR) {
        /* 0x47f177: once a solid cell of the building lies within one tile,
           diagonals included (0x4a13e0), and no step is pending, the unit
           goes in - or idles when the building is being entered, sold or
           removed, or is not one it may enter (engineers 0x400, saboteurs
           0x200). Going in releases its cells, uses it up, marks the
           building and drops any cloak (0x487800). */
        int cell_x = 0, cell_y = 0;
        bool touching = false;
        int unit_tile_x = (unit->x >> 16) / TILE_PIXELS, unit_tile_y = (unit->y >> 16) / TILE_PIXELS;
        for (int row = 0; row < 4 && !touching; row++) {
            for (int column = 0; column < 4 && !touching; column++) {
                if (!((template->solid_mask >> (row * 4 + column)) & 1u)) continue;
                int cx = building->origin_x + column, cy = building->origin_y + row;
                if (abs(cx - unit_tile_x) <= 1 && abs(cy - unit_tile_y) <= 1) {
                    touching = true;
                    cell_x = cx;
                    cell_y = cy;
                }
            }
        }
        if (touching && unit->steps_left == 0) {
            uint32_t needed = kind == KIND_ENGINEER ? BUILDING_CAPTURABLE : BUILDING_REAL;
            if ((building->flags & (BUILDING_BEING_ENTERED | BUILDING_SELL_ANIMATION | BUILDING_REMOVE_NOW))
                || !(building->flags & needed)) {
                unit_set_state(world, object, UNIT_STATE_IDLE);
                return true;
            }
            unit_release_cells(world, object, side->index);
            unit->destination_x = (uint8_t)cell_x;
            unit->destination_y = (uint8_t)cell_y;
            unit_set_state(world, object, UNIT_STATE_ENTER_BUILDING);
            unit->flags |= UNIT_CONSUMED;
            target->as.building.flags |= BUILDING_BEING_ENTERED;
            if ((unit->flags & UNIT_HIDDEN) && unit->cloak_timer == 0) {
                unit->flags &= ~(uint32_t)UNIT_HIDDEN;
                unit->cloak_timer = 22;
            }
            return true;
        }
        unit->destination_x = (uint8_t)best_x;
        unit->destination_y = (uint8_t)best_y;
        move_unit(world, side, object);
        return true;
    }
    if (unit_can_attack_tile(world, object, best_x, best_y, false) && unit->steps_left == 0) {
        if (unit->reload_countdown > 0) return true;
        unit->destination_x = unit->tile_x;
        unit->destination_y = unit->tile_y;
        unit_shoot(world, side, object, best_x * TILE_PIXELS + 16, best_y * TILE_PIXELS + 16, unit->target_index,
                   unit->target_side, OBJECT_BUILDING);
        return true;
    }
    unit->destination_x = (uint8_t)best_x;
    unit->destination_y = (uint8_t)best_y;
    move_unit(world, side, object);
    return true;
}

/* 0x47f2d0: shoot the destination tile when in range; false when standing on it. */
static bool attack_tile(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->steps_left == 0 && unit_can_attack_tile(world, object, unit->destination_x, unit->destination_y, false)) {
        if (unit->reload_countdown > 0) return true;
        if (unit->tile_x == unit->destination_x && unit->tile_y == unit->destination_y) return false;
        unit_shoot(world, side, object, unit->destination_x * TILE_PIXELS + 16, unit->destination_y * TILE_PIXELS + 16,
                   NO_OBJECT, NO_SIDE, OBJECT_FREE);
        return true;
    }
    move_unit(world, side, object);
    return true;
}

static void state_hunt(World *world, Side *side, GameObject *object)
{
    /* State 9, hunt (0x480da3). With a target and no step pending: a unit
       target 6 tiles or more away (Euclidean, 16.16 difference / 32 rounded
       toward zero) or a sandworm is dropped; an aircraft or carried one is
       shot at directly, any other goes to AttackUnit; a building goes to
       AttackBuilding. Otherwise the unit heads for its hunt point, guarding
       on its phase tick or while it has a target, and attacks the first
       enemy unit within 0xc0 of that point straight away. Once there it
       guards and sweeps its turret, except a unit that can cloak. */
    Unit *unit = &object->as.unit;
    uint16_t target_at_start = unit->target_index;
    if (unit->target_index != NO_OBJECT && unit->steps_left == 0) {
        GameObject *target = target_of(world, unit);
        if (target != NULL && target->kind == OBJECT_UNIT) {
            const Unit *enemy = &target->as.unit;
            int dx = (unit->x - enemy->x) / 32 / 65536, dy = (unit->y - enemy->y) / 32 / 65536;
            if (dx * dx + dy * dy >= 36 || template_of(world, enemy)->special_kind == KIND_SANDWORM) {
                unit->target_index = NO_OBJECT;
                unit->target_side = 0xff;
            } else if (enemy->flags & (UNIT_AIR | UNIT_CARRIED)) {
                if (unit->reload_countdown == 0) {
                    unit_shoot(world, side, object, enemy->x / 65536, enemy->y / 65536, unit->target_index, unit->target_side,
                               OBJECT_UNIT);
                }
            } else {
                attack_unit(world, side, object);
            }
        } else if (target != NULL && target->kind == OBJECT_BUILDING) {
            attack_building(world, side, object);
        }
        return;
    }
    if (unit->steps_left > 0) {
        unit->destination_x = unit->saved_destination_x;
        unit->destination_y = unit->saved_destination_y;
        move_unit(world, side, object);
        return;
    }
    bool phase_tick = (world->ticks & 7) == (uint32_t)(object->index & 7);
    if ((!phase_tick && target_at_start == NO_OBJECT) || unit_guard_fire(world, side, object)) {
        move_unit(world, side, object);
        return;
    }
    TargetSearch found;
    const UnitTemplate *template = template_of(world, unit);
    int cx = unit->saved_destination_x * TILE_PIXELS + 16, cy = unit->saved_destination_y * TILE_PIXELS + 16;
    if (combat_find_enemy_unit(world, side->index, cx, cy, 0xc0, template->primary_weapon, template->secondary_weapon, false, &found)) {
        unit->target_side = found.side;
        unit->target_index = found.index;
        attack_unit(world, side, object);
        return;
    }
    unit->destination_x = unit->saved_destination_x;
    unit->destination_y = unit->saved_destination_y;
    unit->waypoint_count = 0;
    if (move_unit(world, side, object)) return;
    if (template->infantry) unit_set_animation(world, unit, 0);
    if (unit->flags & UNIT_CAN_CLOAK) return;
    if (!unit_guard_fire(world, side, object)) turret_sweep(world, unit);
}

static void state_attack_unit(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->steps_left > 0) {
        move_unit(world, side, object);
        return;
    }
    if (!attack_unit(world, side, object)) go_to_destination_then_idle(world, object);
}

static void state_attack_building(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->steps_left > 0) {
        move_unit(world, side, object);
        return;
    }
    if (!attack_building(world, side, object)) go_to_destination_then_idle(world, object);
}

static void state_attack_tile(World *world, Side *side, GameObject *object)
{
    if (!attack_tile(world, side, object)) unit_set_state(world, object, UNIT_STATE_IDLE);
}

static void state_attack_tile_on_route(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    if (unit->steps_left > 0) {
        move_unit(world, side, object);
        return;
    }
    const MapCell *cell = map_cell(&world->map, unit->destination_x, unit->destination_y);
    int occupant = (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK);
    if ((cell->flags & 0x3f8u) && occupant != side->index) {
        attack_tile(world, side, object);
        return;
    }
    unit->destination_x = unit->saved_destination_x;
    unit->destination_y = unit->saved_destination_y;
    unit->route_mode = 0;
    /* 0x4815ab: SetUnitState(+0x14) as it is, +0x14 kept (op 1 is no
       state SetUnitState refuses; the state handler of 1 does nothing) */
    unit_set_state(world, object, unit->previous_state);
}

static void state_wait_carryall(World *world, Side *side, GameObject *object)
{
    transport_wait_for_lift(world, side, object);
}

/* States 24 .. 26: the repair pad (spec 7.1.2). */
/* The arrival at the pad's dock (0x4828ed): "repair unit" and, without
   any credits, "low money" for the local side, then state 25. */
static void arrive_at_repair_pad(World *world, Side *side, GameObject *object)
{
    if (side->index == world->local_side) {
        world_announce(world, side->index, MESSAGE_REPAIR_UNIT);
        if (side->cash + side->spice == 0) world_announce(world, side->index, MESSAGE_LOW_MONEY);
    }
    unit_set_state(world, object, UNIT_STATE_REPAIRING);
}

/* State 24 (0x482725): drive to the repair pad's dock. The stored pad
   (+0x5a) is used while it is a repair pad: the unit arrives when the move
   ends or it stands on (or has reserved) the dock. Otherwise the nearest
   pad is taken (0x4a2b80) and only the end of the move counts. With no
   pad a moving unit finishes its step, a standing one idles. Between steps
   and without a marked reservation, a unit still farther than
   RepairDriveDistance (squared) from its destination asks for a carryall
   (0x4829b9 -> 0x482a04). */
static void state_go_to_repair(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    GameObject *pad = unit->repair_pad_index < SIDE_POOL_SIZE ? side_object(side, unit->repair_pad_index) : NULL;
    int dock_x, dock_y;
    if (pad != NULL && pad->kind == OBJECT_BUILDING
        && world->data->templates.buildings[pad->as.building.template_index].kind == BUILDING_KIND_REPAIR_PAD) {
        building_dock(world, &pad->as.building, &dock_x, &dock_y);
        unit->destination_x = (uint8_t)dock_x;
        unit->destination_y = (uint8_t)dock_y;
        if (!move_unit(world, side, object) || at_dock(unit, dock_x, dock_y)) {
            arrive_at_repair_pad(world, side, object);
            return;
        }
    } else {
        uint16_t found = nearest_building_of_kind(world, side, unit->tile_x, unit->tile_y, BUILDING_KIND_REPAIR_PAD, &dock_x, &dock_y);
        if (found != NO_OBJECT) {
            unit->destination_x = (uint8_t)dock_x;
            unit->destination_y = (uint8_t)dock_y;
            unit->repair_pad_index = found;
            if (!move_unit(world, side, object)) {
                arrive_at_repair_pad(world, side, object);
                return;
            }
        } else if (unit->steps_left > 0) {
            move_unit(world, side, object);
        } else {
            unit_set_state(world, object, UNIT_STATE_IDLE);
        }
    }
    if (unit->steps_left > 0 || (unit->flags & UNIT_BLOCK_TO_MARKED)) return;
    int64_t dx = unit->tile_x - unit->destination_x, dy = unit->tile_y - unit->destination_y;
    if (dx * dx + dy * dy > world->data->vars.repair_drive_distance) {
        transport_request(world, side, object, unit->state);
    }
}

/* State 25 (0x482a5a): repair on the pad. A step in progress is finished
   first. Fully repaired, the unit says "unit repaired" (local side) and
   leaves (26) with +0x14 = 2. The pad is the building under the unit's
   own tile (0x4a2240) and must belong to its side, else it leaves. Each
   tick costs cost * RepairValue / hp / 2 credits (at least 1); a failed
   payment is silent. A paid tick animates the pad and adds RepairValue
   hit points; below the maximum the local side hears "low money" once
   when the credits run out, and the flag clears again at 100 credits. */
static void state_repairing(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    if (unit->steps_left > 0) {
        move_unit(world, side, object);
        return;
    }
    if (unit->hit_points == template->hit_points) {
        unit->previous_state = 2;
        world_announce(world, side->index, MESSAGE_UNIT_REPAIRED);
        unit_set_state(world, object, UNIT_STATE_LEAVE_PAD);
        return;
    }
    int owner;
    GameObject *pad = building_on_cell(world, unit->tile_x, unit->tile_y, &owner);
    if (pad == NULL || owner != side->index) {
        unit_set_state(world, object, UNIT_STATE_LEAVE_PAD);
        return;
    }
    uint32_t value = (uint32_t)world->data->vars.unit_repair_value;
    uint32_t share = (uint32_t)production_unit_cost(world, side, unit->template_index) * value / (uint32_t)template->hit_points;
    int32_t cost = (share & ~1u) < 2 ? 1 : (int32_t)(share >> 1);
    if (!credits_take(side, cost)) return;
    pad->as.building.flags |= BUILDING_ONE_SHOT_ACTIVITY;
    unit->hit_points += (int32_t)value;
    if ((uint32_t)unit->hit_points > (uint32_t)template->hit_points) {
        unit->hit_points = template->hit_points;
        return;
    }
    if (side->index != world->local_side) return;
    int32_t credits = side->cash + side->spice;
    if (credits == 0) {
        if (!side->low_money_announced) {
            side->low_money_announced = true;
            world_announce(world, side->index, MESSAGE_LOW_MONEY);
        }
    } else if ((uint32_t)credits >= 100) {
        side->low_money_announced = false;
    }
}

/* States 27 .. 29: the sandworm (spec 7.1.2). */

/* 0x4351b0: the active thumper nearest to (x, y) by Manhattan tile
   distance. The cells are scanned in row order; a sand cell with
   infantry counts when UnitOnTile, probed at its top-left corner, answers
   a thumper (kind 14) in state 32. The first one wins a tie, and only
   distances below width + height count. */
static bool worm_nearest_thumper(World *world, int x, int y, int *out_x, int *out_y)
{
    const Map *map = &world->map;
    unsigned best = (unsigned)(map->width + map->height);
    for (int cy = 0; cy < map->height; cy++) {
        for (int cx = 0; cx < map->width; cx++) {
            uint32_t flags = map_cell(&world->map, cx, cy)->flags;
            if (!(flags & CELL_SAND) || !(flags & CELL_INFANTRY_SLOTS)) continue;
            int side;
            GameObject *object = combat_unit_on_tile(world, cx * TILE_PIXELS, cy * TILE_PIXELS, false, &side);
            if (object == NULL || template_of(world, &object->as.unit)->special_kind != KIND_THUMPER
                || object->as.unit.state != UNIT_STATE_THUMPER) continue;
            unsigned distance = (unsigned)(abs(y - cy) + abs(x - cx)) & 0xffff;
            if (distance >= best) continue;
            best = distance;
            *out_x = cx;
            *out_y = cy;
        }
    }
    return best < (unsigned)(map->width + map->height);
}

/* 0x4352e0: the vehicle nearest to (x, y): a vehicle cell at (x, y)
   itself wins at once; otherwise the sand cells holding a vehicle (bits
   16 and 3) are scanned in row order by Manhattan distance, the first
   one winning a tie. */
static bool worm_nearest_vehicle(World *world, int x, int y, int *out_x, int *out_y)
{
    const Map *map = &world->map;
    if (map_contains(map, x, y) && (map_cell(&world->map, x, y)->flags & CELL_VEHICLE_OR_BUILDING)) {
        *out_x = x;
        *out_y = y;
        return true;
    }
    unsigned best = (unsigned)(map->width + map->height);
    for (int cy = 0; cy < map->height; cy++) {
        for (int cx = 0; cx < map->width; cx++) {
            uint32_t flags = map_cell(&world->map, cx, cy)->flags;
            if (!(flags & CELL_SAND) || !(flags & CELL_VEHICLE_OR_BUILDING)) continue;
            unsigned distance = (unsigned)(abs(x - cx) + abs(y - cy)) & 0xffff;
            if (distance >= best) continue;
            best = distance;
            *out_x = cx;
            *out_y = cy;
        }
    }
    return best < (unsigned)(map->width + map->height);
}

/* 0x482d92..0x482f74: the worm arrived. UnitOnTile at the top-left corner
   of its tile names the victim; a vehicle just turns dying (no death
   explosion, its body shows for the dying delay) and its side books the
   loss, the worm surfaces, waits 50 ticks, its two explosions go off with
   one sound and the local victim hears WORMATTACK. With nothing to eat
   the worm surfaces and chooses again on the next tick. */
static void worm_arrived(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    int victim_side;
    GameObject *victim = combat_unit_on_tile(world, unit->tile_x * TILE_PIXELS, unit->tile_y * TILE_PIXELS, false,
                                             &victim_side);
    unit->flags &= ~(uint32_t)UNIT_HIDDEN;
    if (victim == NULL || template_of(world, &victim->as.unit)->infantry) {
        unit->countdown = 0;
        unit_set_state(world, object, UNIT_STATE_WORM_TARGET);
        return;
    }
    Side *loser = &world->sides[victim_side];
    unit_set_state(world, victim, UNIT_STATE_DYING);
    loser->units_lost++;
    loser->units_lost_per_template[victim->as.unit.template_index]++;
    unit->countdown = 50;
    unit_set_state(world, object, UNIT_STATE_WORM_TARGET);
    int death = (int8_t)template->death_explosion;
    if (death >= 0) {
        world_sound_at(world, world->data->templates.explosions[death].sound, (unit->x / 65536) / TILE_PIXELS,
                       (unit->y / 65536) / TILE_PIXELS);
    }
    if (victim_side == world->local_side) world_announce(world, victim_side, MESSAGE_WORM_ATTACK);
    explosion_spawn(world, side->index, death, pixel_to_fixed(unit->x / 65536), pixel_to_fixed(unit->y / 65536), 0, 0, 0, 0, 0);
    explosion_spawn(world, side->index, death + 1, pixel_to_fixed(unit->x / 65536), pixel_to_fixed(unit->y / 65536), 0, 0, 0, 0, 0);
    unit->cargo++;
}

/* 0x482f96..0x482ff5: a worm whose route got stuck (route mode set)
   surfaces and heads for a free neighbour, or goes to sleep when there
   is none. */
static void worm_blocked(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    unit->flags &= ~(uint32_t)UNIT_HIDDEN;
    unit->route_mode = 0;
    unit->countdown = 0;
    int x, y;
    if (find_free_neighbour(world, object, side->index, &x, &y)) {
        unit->destination_x = (uint8_t)x;
        unit->destination_y = (uint8_t)y;
        return;
    }
    unit_set_state(world, object, UNIT_STATE_WORM_SLEEP);
    unit->countdown = world->data->vars.sandworm_shot_sleep;
}

/* 0x483004..0x4831dd: a surfaced worm on the move throws up sand when it
   has no step or less than two half steps are left, and one tick in 80
   shows a worm sign; seen by the player it says WORMSIGN and plays the
   sign's sound unless that is already playing. */
static void worm_sand_and_sign(World *world, Side *side, Unit *unit)
{
    if (unit->half_step != 0 && unit->steps_left >= unit->half_step * 2) return;
    particles_spawn_sand(&world->particles, &world->rng, &world->map, unit->x / 65536, unit->y / 65536);
    if ((rng_next(&world->rng) % 80) != 0) return;
    int sign = world->data->templates.special_ids[73 + rng_next(&world->rng) % 6];   /* EX_WORMSN1..6 0x6cec61 */
    explosion_spawn(world, side->index, sign, pixel_to_fixed(unit->x / 65536), pixel_to_fixed(unit->y / 65536), 0, 0, 0, 0, 0);
    if (sign == 0xff) return;
    world_voice_if_seen(world, 88, unit->tile_x, unit->tile_y, 2000);   /* S_WORMSIGN */
    world_sound_if_seen(world, world->data->templates.explosions[sign].sound, unit->tile_x, unit->tile_y);
}

/* State 27 (0x482d63): hunt. Below half its hit points the worm dives for
   the shot sleep; otherwise it moves, eats on arrival, recovers from a
   stuck route, and while surfaced stirs the sand. A worm still hidden
   after waking (flag 4 is kept) shows no sand and no sign. */
static void state_worm_hunt(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    if ((uint32_t)unit->hit_points < (uint32_t)template->hit_points / 2) {
        unit_set_state(world, object, UNIT_STATE_WORM_SLEEP);
        unit->countdown = world->data->vars.sandworm_shot_sleep;
        return;
    }
    if (!move_unit(world, side, object)) {
        worm_arrived(world, side, object);
        return;
    }
    if (unit->route_mode != 0) {
        worm_blocked(world, side, object);
        return;
    }
    if (unit->flags & UNIT_HIDDEN) return;
    worm_sand_and_sign(world, side, unit);
}

/* State 28 (0x4831e2): choose. After the countdown the worm makes for
   the nearest active thumper, or for the vehicle nearest to that thumper
   when it is within 4 tiles of it on both axes; without a thumper it
   makes for the nearest vehicle, unless it has eaten its fill, then it
   sleeps (the meal count is never reset, so a fed worm sleeps whenever
   it sees a vehicle again); with nothing at all a random tile. */
static void state_worm_target(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    (void)side;
    if (unit->countdown > 0) {
        unit->countdown--;
        return;
    }
    int x, y, vx, vy;
    if (worm_nearest_thumper(world, unit->tile_x, unit->tile_y, &x, &y)) {
        if (worm_nearest_vehicle(world, x, y, &vx, &vy) && abs(x - vx) < 5 && abs(y - vy) < 5) {
            x = vx;
            y = vy;
        }
    } else if (worm_nearest_vehicle(world, unit->tile_x, unit->tile_y, &x, &y)) {
        if (unit->cargo >= world->data->vars.sandworm_appetite) {
            unit_set_state(world, object, UNIT_STATE_WORM_SLEEP);
            unit->countdown = world->data->vars.sandworm_fed_sleep;
            return;
        }
    } else {
        x = (int)(rng_next(&world->rng) % (uint32_t)world->map.width);
        y = (int)(rng_next(&world->rng) % (uint32_t)world->map.height);
    }
    unit->destination_x = (uint8_t)x;
    unit->destination_y = (uint8_t)y;
    unit_set_state(world, object, UNIT_STATE_WORM_HUNT);
}

/* State 29 (0x48334d): sleep. The worm stays hidden; every 101 ticks the
   countdown drops by one, and on the tick after it reaches 0 the worm
   wakes with full hit points for a random tile. Its meal count and its
   hidden flag stay as they are. */
static void state_worm_sleep(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    (void)side;
    unit->flags |= UNIT_HIDDEN;
    if (unit->countdown > 0) {
        if (++unit->turret_turn_countdown > 100) {
            unit->countdown--;
            unit->turret_turn_countdown = 0;
        }
        return;
    }
    unit->hit_points = template_of(world, unit)->hit_points;
    unit->destination_x = (uint8_t)(rng_next(&world->rng) % (uint32_t)world->map.width);
    unit->destination_y = (uint8_t)(rng_next(&world->rng) % (uint32_t)world->map.height);
    unit_set_state(world, object, UNIT_STATE_WORM_HUNT);
}

/* State 31: the Devastator self-destruct. */
static void state_self_destruct(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const Templates *templates = &world->data->templates;
    /* a step in progress is finished first (0x48358c) */
    if (unit->steps_left > 0) {
        unit->destination_x = unit->saved_destination_x;
        unit->destination_y = unit->saved_destination_y;
        move_unit(world, side, object);
        return;
    }
    if ((rng_next(&world->rng) % 3) == 0) {
        int spark = templates->special_ids[81 + rng_next(&world->rng) % 3];   /* EX_DEVSPARK1..3 */
        explosion_spawn(world, side->index, spark, pixel_to_fixed(unit->x / 65536), pixel_to_fixed(unit->y / 65536), 0, 0, 0, 0, 0);
    }
    if (unit->cargo > 0) {
        unit->cargo--;
        return;
    }
    /* 0x483630: the Devastator turns dying first, so its own blast passes
       it by: EX_DEVDEATH (silent), the loss booked to its side without a
       "unit lost" voice or a death explosion, then the blast */
    unit_set_state(world, object, UNIT_STATE_DYING);
    int death = templates->special_ids[84];    /* EX_DEVDEATH 0x6cec6c */
    explosion_spawn(world, side->index, death, pixel_to_fixed(unit->x / 65536), pixel_to_fixed(unit->y / 65536), 0, 0, 0, 0, 0);
    side->units_lost++;
    side->units_lost_per_template[unit->template_index]++;
    int bullet = templates->special_ids[51];   /* the Devastator bullet 0x6cec4b */
    if (bullet != 0xff) combat_damage_tiles(world, unit->x / 65536, unit->y / 65536, 6, bullet, side->index, object->index);    /* raw 6: a ground blast */
}

/* State 32: the thumper. */
static void state_thumper(World *world, Side *side, GameObject *object)
{
    /* 0x4836e2: finish a step, face east, then thump; the frame itself is
       stepped by the prologue's animation step. On the second frame of the
       range the beat counter holds the frame (countdown 0) for 60 ticks and
       then lets it go (countdown 3); on the first frame a puff rises and its
       sound plays when the thumper is seen */
    Unit *unit = &object->as.unit;
    if (unit->steps_left > 0) {
        unit->destination_x = unit->saved_destination_x;
        unit->destination_y = unit->saved_destination_y;
        move_unit(world, side, object);
        return;
    }
    if (unit_turn_body(world, unit, 8)) return;
    unit_set_animation(world, unit, ANIMATION_THUMPER);
    int first = ANIMATION_RANGE[ANIMATION_THUMPER][0];
    if (unit->animation_frame == first + 1) {
        if (++unit->cargo < 60) {
            unit->countdown = 0;
        } else {
            unit->cargo = 0;
            unit->countdown = 3;
        }
    }
    if (unit->animation_frame != first) return;
    int puff = world->data->templates.special_ids[79];   /* EX_THPUFF */
    if (puff == 0xff) return;
    explosion_spawn(world, side->index, puff, pixel_to_fixed(unit->x / 65536), pixel_to_fixed(unit->y / 65536), 0, 0, 0, 0, 0);
    world_sound_if_seen(world, world->data->templates.explosions[puff].sound, (unit->x / 65536) / TILE_PIXELS,
                        (unit->y / 65536) / TILE_PIXELS);
}

/* Death Hand flight (0x47cff0): north off the map, back in above the
   target column, then a burst of 40 bullets of the primary weapon. */
static bool death_hand_flight(World *world, Side *side, GameObject *object)
{
    /* FlyDeathHandMissile (0x47cff0): hidden for the launch delay (flag
       0x200000, +0x29 ticks), then a smoke trail along a straight flight
       at a fixed height: north off the map, turned south above the target
       column once more than two tiles past the top edge, and the burst
       once its y reaches the target row's top edge. Pixels are the 16.16
       positions divided toward zero (cdq; and 0xffff; add; sar 0x10). */
    Unit *unit = &object->as.unit;
    const Templates *templates = &world->data->templates;
    const UnitTemplate *template = template_of(world, unit);
    if (unit->flags & UNIT_NOT_DRAWN) {
        if (unit->cargo == 0) unit->flags &= ~(uint32_t)UNIT_NOT_DRAWN;
        else unit->cargo--;
        return true;
    }
    int smoke = templates->special_ids[SPECIAL_ID_DEATH_HAND_TRAIL];
    if (smoke != 0xff) {
        explosion_spawn(world, side->index, smoke, pixel_to_fixed(unit->x / 65536), pixel_to_fixed(unit->y / 65536),
                        unit->altitude, 0, 0, 0, 0);
    }
    int radius = (unit->step >> 11) & (TRIG_RADIUS_COUNT - 1);
    int32_t step_x = world->trig.sine[unit->facing & 31][radius];
    int32_t step_y = world->trig.cosine[unit->facing & 31][radius];
    unit->x += step_x;
    unit->y -= step_y;
    if (unit->facing == 0) {
        if ((unit->y / 32) / 65536 >= -2) return true;
        unit->facing = 16;
        unit->x = (int32_t)((uint32_t)unit->destination_x << 21);
        return true;
    }
    if (unit->y < (int32_t)((uint32_t)unit->destination_y << 21)) return true;
    if (unit->flags & UNIT_TURRET_LOCKED) return true;
    unit->flags |= UNIT_TURRET_LOCKED;    /* bit 15: the burst happened */
    /* 0x47d0fe: the template's death explosion (the allocator refuses
       0x40 and up), then EX_DEATHHAND unless its byte is 0xff, both moving
       with the last step */
    explosion_spawn(world, side->index, template->death_explosion, pixel_to_fixed(unit->x / 65536),
                    pixel_to_fixed(unit->y / 65536), unit->altitude, EXPLOSION_MOVES, 0, step_x, -step_y);
    int burst = templates->special_ids[SPECIAL_ID_DEATH_HAND_BURST];
    if (burst != 0xff) {
        explosion_spawn(world, side->index, burst, pixel_to_fixed(unit->x / 65536), pixel_to_fixed(unit->y / 65536),
                        unit->altitude, EXPLOSION_MOVES, 0, step_x, -step_y);
    }
    /* 0x47d1c1: 40 bombs, each along one of 32 directions with a 0..7 tick
       delay and a random first fall speed; the three draws are made even
       when the primary weapon is missing and ModelAddBullet refuses */
    int x = unit->x / 65536, y = unit->y / 65536;
    for (int i = 0; i < 40; i++) {
        int facing = (int)(rng_next(&world->rng) & 31);
        int delay = (int)(rng_next(&world->rng) & 7);
        int spread = (int)(rng_next(&world->rng) & 0xff);
        uint16_t bomb = bullet_spawn(world, side->index, template->primary_weapon, delay, object->index, x, y,
                                     x + world->trig.sine[facing][spread], y + world->trig.cosine[facing][spread],
                                     NO_OBJECT, NO_SIDE);
        if (bomb != NO_OBJECT) {
            side_object(side, bomb)->as.bullet.vertical_velocity = (int32_t)(rng_next(&world->rng) & 0xffff);
        }
    }
    return false;
}

/* State 23: the engineer captures, the saboteur destroys (spec 7.1.2). */
static void state_enter_building(World *world, Side *side, GameObject *object)
{
    /* State 23 (0x482423): first the unit walks onto the building cell; then,
       if the building still stands and is not being sold or removed, the
       engineer captures it (0x4565f0) or the saboteur blows it up
       (0x484c70); either way the unit is used up (KillUnit 0x485030, the
       saboteur's own blast included) */
    Unit *unit = &object->as.unit;
    if (move_unit_simple(world, side, object, false, false)) return;
    GameObject *target = target_of(world, unit);
    int victim_side = unit->target_side;
    if (target != NULL && target->kind == OBJECT_BUILDING
        && !(target->as.building.flags & (BUILDING_SELL_ANIMATION | BUILDING_REMOVE_NOW))) {
        int kind = template_of(world, unit)->special_kind;
        Side *victim = &world->sides[victim_side];
        if (kind == KIND_ENGINEER) {
            if (building_capture(world, victim_side, side->index, unit->target_index)) {
                victim->buildings_lost++;
                side->enemy_buildings_destroyed++;
                side->buildings_created++;
                combat_neutral_becomes_hostile(world, victim_side, side->index);
                if (side->index == world->local_side) {
                    world_announce(world, side->index, MESSAGE_CAPTURE);
                } else if (victim_side == world->local_side) {
                    world_announce(world, victim_side, MESSAGE_BUILDING_LOST);
                    int text = uib_find_key_nocase(&world->data->text, "BuildingEngineered");
                    if (text >= 0) world_announce_text(world, text);
                }
            }
        } else {
            victim->buildings_lost++;
            side->enemy_buildings_destroyed++;
            combat_neutral_becomes_hostile(world, victim_side, side->index);
            building_destroy(world, victim_side, unit->target_index, false);
            world_announce(world, victim_side, MESSAGE_BUILDING_LOST);
        }
    }
    unit->flags |= UNIT_NOT_DRAWN;
    unit_set_animation(world, unit, 0);
    side->units_lost++;
    side->units_lost_per_template[unit->template_index]++;
    unit_kill(world, side->index, object->index);
}

/* 0x47ff55, every 16 ticks: while stealth is on the meter drains by 4 and,
   once empty, the saboteur drops its stealth and shows itself (0x487800);
   while it is off the meter fills by one up to 160. */
static void saboteur_stealth_meter(Unit *unit)
{
    if (unit->flags & UNIT_CAN_CLOAK) {
        if (unit->cargo > 4) {
            unit->cargo -= 4;
        } else if (unit->cargo > 0) {
            unit->cargo = 0;
        } else if (unit->flags & UNIT_HIDDEN) {
            unit->flags &= ~(uint32_t)UNIT_CAN_CLOAK;
            if (unit->cloak_timer == 0) {
                unit->flags &= ~(uint32_t)UNIT_HIDDEN;
                unit->cloak_timer = 22;    /* the decloak transition (0x487816) */
            }
        }
    } else if (unit->cargo < SABOTEUR_STEALTH_FULL) {
        unit->cargo++;
    }
}

/* 0x47ffb5..0x48005f: the attacker record is let go once that unit or
   building is dying. A record of another kind only draws the warning
   "Attacked by strange type" and stays. */
static void drop_dead_attacker(World *world, Unit *unit)
{
    if (unit->attacker_index == NO_OBJECT) return;
    GameObject *attacker = object_by_index(world, unit->attacker_side, unit->attacker_index);
    if (attacker == NULL) return;
    if ((attacker->kind == OBJECT_UNIT && attacker->as.unit.state == UNIT_STATE_DYING)
        || (attacker->kind == OBJECT_BUILDING && attacker->as.building.state == BUILDING_STATE_DYING)) {
        unit->attacker_index = NO_OBJECT;
    }
}

/* 0x480063..0x480114: the target is let go when it is dying or no longer
   a unit or building; a unit target also when it is used up, carried or
   cloaked and its side is not friendly, or when it rides a carryall. A
   friendly target stays, so a forced attack on an own or allied object
   goes on. Carryalls keep their cargo in this field. */
static void drop_lost_target(World *world, Side *side, Unit *unit)
{
    if (unit->target_index == NO_OBJECT || template_of(world, unit)->special_kind == KIND_CARRYALL) return;
    GameObject *target = target_of(world, unit);
    bool drop;
    if (target == NULL) {
        drop = true;
    } else if (target->kind == OBJECT_UNIT) {
        uint32_t flags = target->as.unit.flags;
        drop = target->as.unit.state == UNIT_STATE_DYING
            || ((flags & (UNIT_CONSUMED | UNIT_CARRIED | UNIT_HIDDEN)) && world->diplomacy[side->index][unit->target_side] != 0)
            || ((flags & UNIT_CARRIED) && !(flags & UNIT_AIR));
    } else if (target->kind == OBJECT_BUILDING) {
        drop = target->as.building.state == BUILDING_STATE_DYING;
    } else {
        drop = true;
    }
    if (drop) unit->target_index = NO_OBJECT;
}

/* 0x487d80: a deviated unit whose original side still plays (it has a
   base or units, the flags of 0x43cd00). */
static bool deviated_and_home_alive(const World *world, const Unit *unit)
{
    if (!(unit->flags & UNIT_DEVIATED) || unit->original_side >= SIDE_COUNT) return false;
    return world->campaign.has_base[unit->original_side] || world->campaign.has_units[unit->original_side];
}

/* 0x48029f..0x48035c: +0x2a counts the ticks since the last hit (reset
   by a hit, else counted on the unit's phase tick unless it rides a
   carryall; past 100 the opponent's protection mark lapses). A
   deviated unit whose home side still plays has its deviation timer
   cut by 30 per hit, else run down by one per phase tick; at 0, off a
   building cell and not used up, it is marked returned and goes home. */
static void count_hits_and_deviation(World *world, Side *side, GameObject *object, bool phase_tick)
{
    Unit *unit = &object->as.unit;
    if (unit->flags & UNIT_JUST_HIT) {
        unit->flags &= ~(uint32_t)UNIT_JUST_HIT;
        unit->ticks_since_hit = 0;
        if (deviated_and_home_alive(world, unit)) {
            unit->deviation_timer = unit->deviation_timer < 30 ? 0 : (uint8_t)(unit->deviation_timer - 30);
        }
        return;
    }
    if (!phase_tick || (unit->flags & UNIT_CARRIED)) return;
    if (unit->ticks_since_hit < 0xff) unit->ticks_since_hit++;
    if (unit->ticks_since_hit > 100) unit->flags &= ~(uint32_t)UNIT_PROTECTION_DONE;
    if (!deviated_and_home_alive(world, unit)) return;
    if (unit->deviation_timer != 0) {
        unit->deviation_timer--;
        return;
    }
    if (unit_on_building_cell(world, unit) || (unit->flags & UNIT_CONSUMED)) return;
    unit->flags = (unit->flags & ~(uint32_t)UNIT_DEVIATED) | UNIT_RETURNED_FROM_DEVIATION;
    if (unit->original_side != side->index) {
        unit_transfer_side(world, side->index, object->index, unit->original_side, false);
    }
}

/* Smoke of a damaged vehicle (0x480151): none above half hit points;
   otherwise a puff when ((rand & 1) + tick) & 3 is 0, jittered by
   (rand & 7) - 4 / (rand & 3) - 2 pixels, and the timer runs down every
   fourth tick. */
static void vehicle_smoke(World *world, Side *side, Unit *unit, const UnitTemplate *template)
{
    if (template->infantry || unit->smoke_timer == 0) return;
    if ((uint32_t)unit->hit_points > (uint32_t)template->hit_points / 2) {
        unit->smoke_timer = 0;
        return;
    }
    if ((((rng_next(&world->rng) & 1) + world->ticks) & 3) == 0) {
        int jitter_y = (int)(rng_next(&world->rng) & 3) - 2;
        int jitter_x = (int)(rng_next(&world->rng) & 7) - 4;
        int smoke = world->data->templates.special_ids[59];   /* 0x6cec53 */
        explosion_spawn(world, side->index, smoke, pixel_to_fixed(unit->x / 65536 + jitter_x),
                        pixel_to_fixed(unit->y / 65536 + jitter_y), unit->altitude, 0, 0, 0, 0);
    }
    if ((world->ticks & 3) == 0) unit->smoke_timer--;
}

/* Prologue of UpdateUnit (0x47fe60..0x480392, spec 7.1.2). */
static void prologue(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = template_of(world, unit);
    if (template->infantry) {
        combat_crush_check(world, side, object);
        /* 0x47ff03: the frame of every infantry animation (walking, firing,
           crawling, dying, fidgeting) advances here, once per tick in every
           state, not only while idle */
        infantry_fidget(world, unit);
    } else {
        unit->flags &= ~(uint32_t)UNIT_UNDER_VEHICLE;    /* 0x47fef7: every unit that is no soldier */
    }
    /* 0x47ff0b: regeneration below half (hp * 2 < max) every fourth tick */
    if ((unit->flags & UNIT_REGENERATES) && (uint32_t)unit->hit_points * 2 < (uint32_t)template->hit_points
        && (world->ticks & 3) == 0) {
        unit->hit_points++;
    }
    if (template->special_kind == KIND_SABOTEUR && (world->ticks & 15) == 0) saboteur_stealth_meter(unit);
    if (unit->reload_countdown > 0) unit->reload_countdown--;
    unit_cloak_tick(world, side->index, unit, unit->tile_x, unit->tile_y);
    drop_dead_attacker(world, unit);
    drop_lost_target(world, side, unit);
    vehicle_smoke(world, side, unit, template);
    bool phase_tick = (world->ticks & 7) == (uint32_t)(object->index & 7);
    /* +0x2c (0x480231): on the phase tick a ground unit whose pixel
       position lies in its own tile counts up, else restarts (aircraft
       reuse the byte as their delivery slot) */
    if (phase_tick && !(unit->flags & UNIT_AIR)) {
        int pixel_tile_x = (unit->x / 65536) / TILE_PIXELS, pixel_tile_y = (unit->y / 65536) / TILE_PIXELS;
        if (pixel_tile_x == unit->tile_x && pixel_tile_y == unit->tile_y) {
            if (unit->ticks_stationary < 0xff) unit->ticks_stationary++;
        } else {
            unit->ticks_stationary = 0;
        }
    }
    count_hits_and_deviation(world, side, object, phase_tick);
    /* +0x2b (0x48035f): reset in the tick a shot is fired, else counted up
       on the unit's phase tick, delivery carriers included; the turret is
       drawn recoiled while it is 0 */
    if (unit->flags & UNIT_FIRED) {
        unit->flags &= ~(uint32_t)UNIT_FIRED;
        unit->ticks_since_shot = 0;
    } else if (phase_tick && unit->ticks_since_shot < 0xff) {
        unit->ticks_since_shot++;
    }
}

bool unit_update(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    prologue(world, side, object);
    switch (unit->state) {
    case UNIT_STATE_HUNT: state_hunt(world, side, object); break;
    case UNIT_STATE_ATTACK_UNIT: state_attack_unit(world, side, object); break;
    case UNIT_STATE_ATTACK_BUILDING: state_attack_building(world, side, object); break;
    case UNIT_STATE_ATTACK_TILE: state_attack_tile(world, side, object); break;
    case UNIT_STATE_ATTACK_TILE_ON_ROUTE: state_attack_tile_on_route(world, side, object); break;
    case UNIT_STATE_WAIT_CARRYALL: state_wait_carryall(world, side, object); break;
    case UNIT_STATE_ENTER_BUILDING: state_enter_building(world, side, object); break;
    case UNIT_STATE_IDLE: state_idle(world, side, object); break;
    case UNIT_STATE_TRAVEL: state_travel(world, side, object); break;
    case UNIT_STATE_MOVE_TO_TILE: state_move_to_tile(world, side, object); break;
    case UNIT_STATE_STEP_ASIDE: state_step_aside(world, side, object); break;
    case UNIT_STATE_HARVESTER_DRIVE: state_harvester_drive(world, side, object); break;
    case UNIT_STATE_HARVEST: state_harvest(world, side, object); break;
    case UNIT_STATE_RETURN_TO_REFINERY: state_return_to_refinery(world, side, object); break;
    case UNIT_STATE_ENTER_REFINERY: state_enter_refinery(world, side, object); break;
    case UNIT_STATE_UNLOAD: state_unload(world, side, object); break;
    case UNIT_STATE_LEAVE_REFINERY: state_leave_refinery(world, side, object); break;
    case UNIT_STATE_DYING: return state_dying(world, side, object);
    case UNIT_STATE_RISE: state_rise(world, object); break;
    case UNIT_STATE_CARRYALL_JOB: state_carryall_job(world, side, object); break;
    case UNIT_STATE_LEAVE_PAD: state_leave_pad(world, side, object); break;
    case UNIT_STATE_MCV_DEPLOY: state_mcv_deploy(world, side, object); break;
    case UNIT_STATE_GO_TO_REPAIR: state_go_to_repair(world, side, object); break;
    case UNIT_STATE_REPAIRING: state_repairing(world, side, object); break;
    case UNIT_STATE_WORM_HUNT: state_worm_hunt(world, side, object); break;
    case UNIT_STATE_WORM_TARGET: state_worm_target(world, side, object); break;
    case UNIT_STATE_WORM_SLEEP: state_worm_sleep(world, side, object); break;
    case UNIT_STATE_SELF_DESTRUCT: state_self_destruct(world, side, object); break;
    case UNIT_STATE_THUMPER: state_thumper(world, side, object); break;
    case UNIT_STATE_WAIT: state_wait(world, object); break;
    case 19: break;    /* being carried: the carrier moves the record */
    default:
        /* 0x4838a5: state 20 and states outside 2 .. 33 end the original
           with 'Invalid unit state %d'; the port leaves the unit as it is */
        break;
    }
    /* the common tail (0x4838b8): a loaded carryall carries its cargo along.
       The original stops with 'enemyIndex out of raneg (5)' when the
       cargo slot is empty; the port skips the copy then */
    if (template_of(world, unit)->special_kind == KIND_CARRYALL && !(unit->flags & UNIT_DELIVERY_FLIGHT)
        && (unit->flags & UNIT_CARRIED) && unit->target_index != NO_OBJECT) {
        GameObject *cargo = side_object(side, unit->target_index);
        if (cargo->kind == OBJECT_UNIT && (cargo->as.unit.flags & UNIT_CARRIED)) {
            Unit *load = &cargo->as.unit;
            load->next_tile_x = unit->next_tile_x;
            load->next_tile_y = unit->next_tile_y;
            load->tile_x = unit->tile_x;
            load->tile_y = unit->tile_y;
            load->x = unit->x;
            load->steps_left = 0;
            load->y = unit->y;
            load->altitude = unit->altitude - (10 << 16);
            load->facing = unit->facing;
            load->turret_facing = unit->turret_facing;    /* 0x4839c7 */
        }
    }
    return true;
}

/* 0x456200 for a vehicle: the old record's next-tile reservation (bit 28)
   is marked again for the new side, as a vehicle cell. */
static void mark_transferred_next_tile(World *world, const Unit *unit, int new_side)
{
    if (!(unit->flags & UNIT_BLOCK_TO_MARKED) || !map_contains(&world->map, unit->next_tile_x, unit->next_tile_y)) return;
    MapCell *cell = map_cell(&world->map, unit->next_tile_x, unit->next_tile_y);
    cell->flags = (cell->flags & ~(uint32_t)CELL_OCCUPANT_SIDE_MASK) | (uint32_t)new_side | CELL_VEHICLE_OR_BUILDING;
}

uint16_t unit_transfer_side(World *world, int side_index, uint16_t index, int new_side, bool keep_state)
{
    Side *side = &world->sides[side_index];
    GameObject *old = side_object(side, index);
    Unit *unit = &old->as.unit;
    if (unit->flags & UNIT_CONSUMED) return NO_OBJECT;
    /* the cells are released first; the flags (bit 28 included) stay
       as they were for the copy */
    uint32_t flags = unit->flags;
    unit_release_cells(world, old, side_index);
    unit->flags = flags;
    if (template_of(world, unit)->infantry) {
        /* soldiers do not change sides: they vanish, uncounted (0x4562e0) */
        unit->flags |= UNIT_NOT_DRAWN | UNIT_CONSUMED;
        unit_set_state(world, old, UNIT_STATE_DYING);
        return NO_OBJECT;
    }
    uint16_t copy = unit_spawn(world, new_side, unit->template_index, unit->tile_x, unit->tile_y, unit->tile_x, unit->tile_y, 0, 0);
    if (copy == NO_OBJECT) return NO_OBJECT;    /* the old unit stays, its cells already released (as the original) */
    GameObject *fresh_object = side_object(&world->sides[new_side], copy);
    Unit *fresh = &fresh_object->as.unit;
    *fresh = *unit;    /* rep movsd of the whole record (0x45645b) */
    fresh->selected = 0;
    fresh->attacker_side = NO_SIDE;
    fresh->attacker_index = NO_OBJECT;
    fresh->ticks_since_hit = 0xff;
    fresh->target_side = NO_SIDE;
    fresh->target_index = NO_OBJECT;
    unit->flags |= UNIT_NOT_DRAWN | UNIT_CONSUMED;
    fresh->previous_state = 2;
    fresh->destination_x = fresh->next_tile_x;
    fresh->destination_y = fresh->next_tile_y;
    fresh->group = 0xff;
    if (!keep_state) unit_set_state(world, fresh_object, UNIT_STATE_TRAVEL);
    mark_transferred_next_tile(world, fresh, new_side);
    fresh->flags |= UNIT_SUPPRESS_HARVATTACK;
    unit_set_state(world, old, UNIT_STATE_DYING);
    return copy;
}

bool unit_order_move(World *world, Side *side, GameObject *object, int x, int y)
{
    /* order 19 (0x43f344): state 7, and only once it is accepted the
       follow-up state 1 and the destination; the next tile stays as it is,
       so a unit half-way into a reserved cell finishes that step first,
       and the saved destination (+0x50) is not touched */
    Unit *unit = &object->as.unit;
    (void)side;
    if (!unit_set_state(world, object, UNIT_STATE_TRAVEL)) return false;
    unit->previous_state = 1;
    unit->destination_x = (uint8_t)x;
    unit->destination_y = (uint8_t)y;
    return true;
}

bool unit_order_attack(World *world, Side *side, GameObject *object, int target_side, uint16_t target_index, ObjectKind kind)
{
    /* orders 20 / 21 (0x43f6c8): no weapon test here - SetUnitState refuses
       unarmed units except engineers and saboteurs against buildings; only
       a unit that may be moved now takes the order, and the target is set
       once the state was accepted */
    Unit *unit = &object->as.unit;
    (void)side;
    if (!unit_can_be_displaced(world, object, true)) return false;
    if (!unit_set_state(world, object, kind == OBJECT_UNIT ? UNIT_STATE_ATTACK_UNIT : UNIT_STATE_ATTACK_BUILDING)) return false;
    unit->previous_state = 1;
    unit->target_side = (uint8_t)target_side;
    unit->target_index = target_index;
    return true;
}

bool unit_order_guard(World *world, Side *side, GameObject *object)
{
    /* order 24 (0x43f86c): once state 3 is accepted, +0x14 becomes 1, the
       guard point (+0x50) the unit's next tile (blockTo) and the target
       is dropped */
    Unit *unit = &object->as.unit;
    (void)side;
    if (!unit_set_state(world, object, UNIT_STATE_HUNT)) return false;
    unit->previous_state = 1;
    unit->saved_destination_x = unit->next_tile_x;
    unit->saved_destination_y = unit->next_tile_y;
    unit->target_index = NO_OBJECT;
    return true;
}

void units_reveal_shroud(World *world)
{
    world->reveal_counter++;
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (world->diplomacy[s][world->local_side] != 0) {
            continue;
        }
        Side *side = &world->sides[s];
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object(side, i)->next) {
            const Unit *unit = &side_object(side, i)->as.unit;
            int sight = template_of(world, unit)->sight_range;
            if ((i & 7) != (world->reveal_counter & 7) || sight == 0 || (unit->flags & UNIT_CARRIED)) {
                continue;
            }
            shroud_reveal_circle(&world->map, &world->data->circles, unit->next_tile_x, unit->next_tile_y, sight,
                                 &world->radar);
        }
    }
}
