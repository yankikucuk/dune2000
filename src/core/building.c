#include "core/building.h"
#include "core/bullet.h"
#include "core/combat.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/explosion.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"

#include <stdlib.h>

#define FOOTPRINT_SIZE 4
#define CONCRETE_TILE_COUNT 3
#define DEATH_COUNTDOWN 30
#define SURVIVOR_COUNTDOWN 25
#define OCCUPANCY_MASK 0x3f8u
#define CONCRETE_FREE_MASK 0x13f8u
#define SPECIAL_ID_HARVESTER_UNIT 16        /* 0x6cec28: the free refinery harvester */
#define SPECIAL_ID_BARREL_EXPLOSION 8       /* 0x6cec20 */
#define SPECIAL_ID_BARREL_BULLET 22         /* 0x6cec2e */
#define SPECIAL_ID_DEBRIS_FIRST 25          /* 0x6cec31.. */
#define SPECIAL_ID_DEBRIS_COUNT 49          /* 0x6cec49 */

static const uint16_t CONCRETE_TILES[CONCRETE_TILE_COUNT] = {0x28b, 0x29f, 0x2b3};
static const uint16_t WALL_FRAME[16] = {0, 3, 4, 5, 2, 12, 13, 9, 1, 11, 15, 8, 6, 7, 10, 14};

/* Primary slots 0x26098.. hold the kinds in this order (spec 7.3.3). */
static const int PRIMARY_KINDS[11] = {2, 7, 8, 9, 10, 11, 12, 13, 19, 17, 18};

static const BuildingTemplate *template_of(const World *world, const Building *building)
{
    return &world->data->templates.buildings[building->template_index];
}

int building_primary_slot(int kind)
{
    for (int i = 0; i < 11; i++) {
        if (PRIMARY_KINDS[i] == kind) return i;
    }
    return -1;
}

int building_tile_y(const World *world, const Building *building)
{
    return ((building->y >> 16) - template_of(world, building)->height_px) / TILE_PIXELS;
}

int building_house_version(const World *world, const Side *side, int type_id)
{
    const Templates *templates = &world->data->templates;
    int fallback = -1;
    for (int i = 0; i < templates->building_count; i++) {
        const BuildingTemplate *template = &templates->buildings[i];
        if (template->type_id != type_id) continue;
        if (template->house_mask & (1u << side->house)) return i;
        if (fallback < 0) fallback = i;
    }
    return fallback;
}

int unit_house_version(const World *world, const Side *side, int type_id)
{
    const Templates *templates = &world->data->templates;
    int fallback = -1;
    for (int i = 0; i < templates->unit_count; i++) {
        const UnitTemplate *template = &templates->units[i];
        if (template->type_id != type_id) continue;
        if (template->house_mask & (1u << side->house)) return i;
        if (fallback < 0) fallback = i;
    }
    return fallback;
}

static bool footprint_bit(uint32_t mask, int column, int row)
{
    return (mask >> (row * FOOTPRINT_SIZE + column)) & 1u;
}

bool building_footprint_free(const World *world, int template_index, int x, int y)
{
    const BuildingTemplate *template = &world->data->templates.buildings[template_index];
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            if (!footprint_bit(template->footprint, column, row)) continue;
            int cx = x + column, cy = y + row;
            if (!map_contains(&world->map, cx, cy)) return false;
            const MapCell *cell = map_cell((Map *)&world->map, cx, cy);
            if (cell->flags & OCCUPANCY_MASK) return false;
        }
    }
    return true;
}

bool building_mcv_area_free(const World *world, int x, int y)
{
    for (int cy = y - 1; cy <= y + 1; cy++) {
        for (int cx = x - 1; cx <= x + 1; cx++) {
            if (!map_contains(&world->map, cx, cy)) return false;
            const MapCell *cell = map_cell((Map *)&world->map, cx, cy);
            bool ok = (cell->flags & CELL_BUILD_ON) && (cell->flags & OCCUPANCY_MASK) == 0;
            if (!ok && !(cx == x && cy == y)) return false;
        }
    }
    return true;
}

GameObject *building_on_cell(World *world, int x, int y, int *out_side)
{
    const MapCell *cell = map_cell(&world->map, x, y);
    if (!(cell->flags & CELL_BUILDING)) return NULL;
    int side_index = (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK);
    Side *side = &world->sides[side_index];
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        GameObject *object = side_object(side, i);
        const Building *building = &object->as.building;
        const BuildingTemplate *template = template_of(world, building);
        if (template->kind == BUILDING_KIND_CONCRETE) continue;
        int ox = building->origin_x, oy = building->origin_y;
        if (x < ox || y < oy || x >= ox + FOOTPRINT_SIZE || y >= oy + FOOTPRINT_SIZE) continue;
        if (footprint_bit(template->solid_mask, x - ox, y - oy)) {
            if (out_side) *out_side = side_index;
            return object;
        }
    }
    return NULL;
}

uint32_t building_placement_mask(const BuildingTemplate *template)
{
    return template->kind == BUILDING_KIND_CONCRETE ? template->solid_mask : template->footprint;
}

void building_lay_concrete(World *world, int side, uint32_t mask, int x, int y)
{
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            if (!footprint_bit(mask, column, row)) continue;
            int cx = x + column, cy = y + row;
            if (!map_contains(&world->map, cx, cy)) continue;
            MapCell *cell = map_cell(&world->map, cx, cy);
            if ((cell->flags & CONCRETE_FREE_MASK) || !(cell->flags & CELL_BUILD_ON) || (cell->flags & CELL_CONCRETE)) {
                continue;
            }
            cell->concrete_damage = 0;
            cell->tile = CONCRETE_TILES[rng_next(&world->rng) % CONCRETE_TILE_COUNT];
            cell->flags = (cell->flags & ~(7u << CELL_CONCRETE_SIDE_SHIFT)) | ((uint32_t)side << CELL_CONCRETE_SIDE_SHIFT)
                        | CELL_CONCRETE;
        }
    }
}

/* 0x435770: solid cells and those with concrete. */
static void count_concrete(const World *world, const BuildingTemplate *template, int x, int y, int *solid, int *concrete)
{
    *solid = 0;
    *concrete = 0;
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            if (!footprint_bit(template->solid_mask, column, row)) continue;
            int cx = x + column, cy = y + row;
            if (!map_contains(&world->map, cx, cy)) continue;
            (*solid)++;
            if (map_cell((Map *)&world->map, cx, cy)->flags & CELL_CONCRETE) (*concrete)++;
        }
    }
}

/* TidyMap (0x436210): wall frame from the four neighbours' origin bits. */
static void tidy_wall(World *world, int x, int y)
{
    int side_index;
    GameObject *object = building_on_cell(world, x, y, &side_index);
    if (object == NULL) return;
    const BuildingTemplate *template = template_of(world, &object->as.building);
    if (template->kind != BUILDING_KIND_WALL && template->kind != BUILDING_KIND_TURRET) return;
    unsigned mask = 0;
    if (map_contains(&world->map, x, y - 1) && (map_cell(&world->map, x, y - 1)->flags & CELL_WALL_ORIGIN)) mask |= 1;
    if (map_contains(&world->map, x, y + 1) && (map_cell(&world->map, x, y + 1)->flags & CELL_WALL_ORIGIN)) mask |= 2;
    if (map_contains(&world->map, x - 1, y) && (map_cell(&world->map, x - 1, y)->flags & CELL_WALL_ORIGIN)) mask |= 4;
    if (map_contains(&world->map, x + 1, y) && (map_cell(&world->map, x + 1, y)->flags & CELL_WALL_ORIGIN)) mask |= 8;
    object->as.building.frame = (uint8_t)WALL_FRAME[mask];
}

static void tidy_neighbourhood(World *world, int x, int y)
{
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (map_contains(&world->map, x + dx, y + dy)) tidy_wall(world, x + dx, y + dy);
        }
    }
}

/* The ground laid where concrete wore away or a skirt was removed
   (0x4daca8, picked with rand & 7). */
static const uint16_t BARE_GROUND_TILES[8] = {552, 553, 554, 555, 556, 572, 573, 574};

uint16_t building_bare_ground_tile(World *world)
{
    return BARE_GROUND_TILES[rng_next(&world->rng) & 7];
}

/* Skirt tiles (0x436e40) and their removal (0x436f60): the two bottom rows
   of the building's own area, `width_px / 32` columns (2 or 3) from the
   origin and starting `height_px / 32 - 2` rows down. Laying writes tile
   base + row * 20 + column (base 0x269 for width 2, 0x263 for width 3;
   + 0x20 on concrete); removal puts concrete tile 0x28b back on concrete
   cells and bare ground elsewhere. */
static void lay_skirt(World *world, const BuildingTemplate *template, int x, int y, bool restore)
{
    int width = template->width_px >> 5;
    int height = template->height_px >> 5;
    if (width != 2 && width != 3) return;    /* "Building %s can't have a skirt to add" */
    uint16_t base = width == 2 ? 0x269 : 0x263;
    for (int row = 0; row < 2; row++) {
        for (int column = 0; column < width; column++) {
            int cx = x + column, cy = y + height - 2 + row;
            if (!map_contains(&world->map, cx, cy)) continue;
            MapCell *cell = map_cell(&world->map, cx, cy);
            bool concrete = (cell->flags & CELL_CONCRETE) != 0;
            if (restore) {
                cell->tile = concrete ? 0x28b : building_bare_ground_tile(world);
            } else {
                cell->tile = (uint16_t)(base + (concrete ? 0x20 : 0) + row * 20 + column);
            }
        }
    }
}

/* 0x435880: write the footprint into the cell flags. */
static void claim_cells(World *world, Side *side, GameObject *object)
{
    Building *building = &object->as.building;
    const BuildingTemplate *template = template_of(world, building);
    int ox = building->origin_x, oy = building->origin_y;
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            int cx = ox + column, cy = oy + row;
            if (!map_contains(&world->map, cx, cy)) continue;
            MapCell *cell = map_cell(&world->map, cx, cy);
            if (footprint_bit(template->footprint, column, row)) {
                cell->flags &= ~(uint32_t)CELL_BUILD_ON;
            }
            if (!footprint_bit(template->solid_mask, column, row)) continue;
            /* foreign units standing here are handed over by the combat milestone */
            cell->flags = (cell->flags & ~0x8007u) | (uint32_t)side->index | CELL_BUILDING;
            bool drive_on = false;
            if (template->kind == BUILDING_KIND_REPAIR_PAD) drive_on = !(column == 1 && row == 1);
            if (template->kind == BUILDING_KIND_HEAVY_FACTORY) drive_on = column == 0 && row == 2;
            if (template->kind == BUILDING_KIND_LIGHT_FACTORY) drive_on = column == 2 && row == 1;
            if (drive_on) cell->flags |= CELL_BUILDING_DRIVE_ON;
            radar_set_pixel(&world->radar, &world->map, cx, cy);
        }
    }
    if (template->kind == BUILDING_KIND_WALL || template->kind == BUILDING_KIND_TURRET) {
        map_cell(&world->map, ox, oy)->flags |= CELL_WALL_ORIGIN;
    }
}

/* 0x435b90: release the cells of a removed building. */
static void release_cells(World *world, GameObject *object)
{
    Building *building = &object->as.building;
    const BuildingTemplate *template = template_of(world, building);
    int ox = building->origin_x, oy = building->origin_y;
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            int cx = ox + column, cy = oy + row;
            if (!map_contains(&world->map, cx, cy)) continue;
            MapCell *cell = map_cell(&world->map, cx, cy);
            if (footprint_bit(template->footprint, column, row)) {
                cell->flags |= CELL_BUILD_ON;
            }
            if (!footprint_bit(template->solid_mask, column, row)) continue;
            cell->flags &= ~(uint32_t)(CELL_BUILDING | CELL_VEHICLE_OR_BUILDING | CELL_BUILDING_DRIVE_ON | CELL_OCCUPANT_SIDE_MASK);
            if (!(template->initial_flags & BUILDING_NO_CONCRETE)) {
                cell->flags |= CELL_DRIVE_ON | CELL_WALK_ON;
            }
            radar_set_pixel(&world->radar, &world->map, cx, cy);
        }
    }
    map_cell(&world->map, ox, oy)->flags &= ~(uint32_t)CELL_WALL_ORIGIN;
    if (template->kind == BUILDING_KIND_WALL || template->kind == BUILDING_KIND_TURRET) {
        tidy_neighbourhood(world, ox, oy);
    }
    if (template->initial_flags & BUILDING_HAS_SKIRT) {
        lay_skirt(world, template, ox, oy, true);
    }
}

uint16_t building_spawn(World *world, int side_index, int template_index, int x, int y, bool preplaced,
                        bool no_extras, bool no_yard_animation)
{
    const Templates *templates = &world->data->templates;
    if (template_index < 0 || template_index >= templates->building_count) return NO_OBJECT;
    const BuildingTemplate *template = &templates->buildings[template_index];
    Side *side = &world->sides[side_index];
    if (!side->active) return NO_OBJECT;
    uint16_t index = side_allocate(side, OBJECT_BUILDING);
    if (index == NO_OBJECT) return NO_OBJECT;    /* "ReachedUnitLimit" */
    side->buildings_created_per_template[template_index]++;
    GameObject *object = side_object(side, index);
    Building *building = &object->as.building;
    building->template_index = (uint8_t)template_index;
    building->state = BUILDING_STATE_IDLE;
    building->hit_points = template->hit_points;
    building->owner_side = (uint8_t)side_index;
    building->target_side = (uint8_t)side_index;
    building->target_index = NO_OBJECT;
    building->attacker_index = NO_OBJECT;
    building->attacker_side = 0xff;
    building->turret_turn_countdown = template->turret_turn_delay;
    building->reload_countdown = template->rate_of_fire;
    building->own_index = index;
    building->origin_x = (uint8_t)x;
    building->origin_y = (uint8_t)y;
    building->x = (x * TILE_PIXELS) << 16;
    building->y = ((y * TILE_PIXELS) + template->height_px) << 16;
    building->creation_tick = (int32_t)world->ticks;
    int far_x = x, far_y = y;
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            if (footprint_bit(template->solid_mask, column, row)) {
                if (x + column > far_x) far_x = x + column;
                if (y + row > far_y) far_y = y + row;
            }
        }
    }
    building->far_x = (uint8_t)far_x;
    building->far_y = (uint8_t)far_y;

    if (!(template->initial_flags & BUILDING_NO_CONCRETE)
        && (preplaced || template->kind == BUILDING_KIND_CONSTRUCTION_YARD)) {
        building_lay_concrete(world, side_index, template->footprint, x, y);
    }
    building->flags = template->initial_flags;
    if (!(template->initial_flags & BUILDING_NO_CONCRETE)) {
        int solid, concrete;
        count_concrete(world, template, x, y, &solid, &concrete);
        if (solid > 0) {
            building->hit_points = building->hit_points / 2 + building->hit_points * concrete / 2 / solid;
            if (concrete < solid) building->flags |= BUILDING_PARTIAL_CONCRETE;
        }
    }
    if (!preplaced) world_sound_at(world, 41, x, y);    /* S_BUILDUP */
    if (!preplaced && templates->building_buildup_frames[template->buildup_set] > 0) {
        building->flags |= BUILDING_BUILD_UP_ANIMATION;
        building->build_up_counter = 0;
        building->animation_start_tick = (int32_t)world->ticks;
    }
    side->buildings_of_type[template->type_id]++;
    production_recompute_buildable(world, side);
    int slot = building_primary_slot(template->kind);
    if (slot >= 0 && side->primary[slot] == NO_OBJECT) {
        side->primary[slot] = index;
        building->flags |= BUILDING_PRIMARY;
    }
    if (!no_yard_animation) {
        int yard_slot = building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD);
        if (side->primary[yard_slot] != NO_OBJECT && side->primary[yard_slot] != index) {
            side_object(side, side->primary[yard_slot])->as.building.flags |= BUILDING_ONE_SHOT_ACTIVITY;
        }
    }
    if (side_index == world->local_side) {
        int centre_x = x + (far_x - x) / 2;
        int centre_y = y + (far_y - y) / 2;
        shroud_reveal_circle(&world->map, &world->data->circles, centre_x, centre_y, template->sight_range, &world->radar);
    }
    claim_cells(world, side, object);
    if (template->kind == BUILDING_KIND_REFINERY && !no_extras) {
        int harvester = templates->special_ids[SPECIAL_ID_HARVESTER_UNIT];
        if (harvester != 0xff) {
            uint8_t units[2] = {(uint8_t)harvester, 0xff};
            delivery_add(world, side, x + 2, y + 1, DELIVERY_CARRYALL, 4, units, (int32_t)world->ticks);
        }
    }
    if (template->kind == BUILDING_KIND_WALL || template->kind == BUILDING_KIND_TURRET) {
        tidy_neighbourhood(world, x, y);
    }
    if (template->initial_flags & BUILDING_HAS_SKIRT) {
        lay_skirt(world, template, x, y, false);
    }
    return index;
}

void building_reelect_primary(World *world, Side *side, int kind)
{
    int slot = building_primary_slot(kind);
    if (slot < 0) return;
    side->primary[slot] = NO_OBJECT;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
        Building *building = &side_object(side, i)->as.building;
        if (template_of(world, building)->kind == kind && building->state != BUILDING_STATE_DYING) {
            side->primary[slot] = i;
            building->flags |= BUILDING_PRIMARY;
            return;
        }
    }
}

/* SpawnSurvivors (0x47fa70): min(4, cost / 3 / infantry cost) infantry. */
static void spawn_survivors(World *world, Side *side, Building *building)
{
    const Templates *templates = &world->data->templates;
    const BuildingTemplate *template = template_of(world, building);
    int infantry = -1;
    for (int i = 0; i < templates->unit_count; i++) {
        if (templates->units[i].infantry && (templates->units[i].house_mask & (1u << side->house))) {
            infantry = i;
            break;
        }
    }
    if (infantry < 0 || templates->units[infantry].cost <= 0) return;
    int count = template->cost[0] / 3 / templates->units[infantry].cost;
    if (count > 4) count = 4;
    for (int n = 0; n < count; n++) {
        for (int attempt = 0; attempt < 8; attempt++) {
            int column = rng_next(&world->rng) & 3, row = rng_next(&world->rng) & 3;
            if (!footprint_bit(template->solid_mask, column, row)) continue;
            int cx = building->origin_x + column, cy = building->origin_y + row;
            if (map_contains(&world->map, cx, cy)) {
                unit_spawn(world, side->index, infantry, cx, cy, cx, cy, 0, 0);
                break;
            }
        }
    }
}

void building_destroy(World *world, int side_index, uint16_t index, bool no_survivors)
{
    Side *side = &world->sides[side_index];
    GameObject *object = side_object(side, index);
    Building *building = &object->as.building;
    const Templates *templates = &world->data->templates;
    const BuildingTemplate *template = template_of(world, building);
    if (building->state == BUILDING_STATE_DYING) return;
    if (template->death_explosion != 0xff) {
        explosion_spawn(world, side_index, template->death_explosion, building->x, building->y, 0, 0, 0, 0, 0);
    }
    int solid = 0, concrete = 0;
    count_concrete(world, template, building->origin_x, building->origin_y, &solid, &concrete);
    for (int n = 0; n < 2 * solid; n++) {
        int column = rng_next(&world->rng) & 3, row = rng_next(&world->rng) & 3;
        if (!footprint_bit(template->solid_mask, column, row)) continue;
        int32_t px = ((building->origin_x + column) * TILE_PIXELS + 16) << 16;
        int32_t py = ((building->origin_y + row) * TILE_PIXELS + 16) << 16;
        if (template->death_explosion != 0xff) {
            explosion_spawn(world, side_index, template->death_explosion, px, py, 0, 0, 0, 0, 0);
        }
        int debris_count = templates->special_ids[SPECIAL_ID_DEBRIS_COUNT];
        if (debris_count > 0 && debris_count != 0xff) {
            int debris = templates->special_ids[SPECIAL_ID_DEBRIS_FIRST + rng_next(&world->rng) % debris_count];
            int tx = (px >> 16) + (rng_next(&world->rng) & 31) - 16;
            int ty = (py >> 16) + (rng_next(&world->rng) & 31) - 16;
            bullet_spawn(world, side_index, debris, 0, NO_OBJECT, px >> 16, py >> 16, tx, ty, NO_OBJECT, NO_SIDE);
        }
    }
    building->death_countdown = DEATH_COUNTDOWN;
    building->state = BUILDING_STATE_DYING;
    if (no_survivors) building->flags |= BUILDING_NO_SURVIVORS;
}

/* Removal common to death, sale and capture (0x483f96 tail). */
static void remove_building(World *world, Side *side, GameObject *object)
{
    Building *building = &object->as.building;
    const BuildingTemplate *template = template_of(world, building);
    side->buildings_of_type[template->type_id]--;
    if (building->flags & BUILDING_PRIMARY) {
        building->flags &= ~(uint32_t)BUILDING_PRIMARY;
        building_reelect_primary(world, side, template->kind);
        if (template->kind == BUILDING_KIND_STARPORT && side->primary[building_primary_slot(BUILDING_KIND_STARPORT)] == NO_OBJECT) {
            production_starport_refund(world, side);
        }
    }
    if (!(building->flags & BUILDING_SILENT_REMOVAL)) {
        release_cells(world, object);
    }
    production_recompute_buildable(world, side);
}

/* Guard (0x47ea70): fire at the target or find one with the spiral search. */
static void building_guard(World *world, Side *side, GameObject *object)
{
    Building *building = &object->as.building;
    const BuildingTemplate *template = template_of(world, building);
    if (template->primary_weapon == 0xff || building->reload_countdown > 0) return;
    int x = (building->x >> 16) + 16;
    int y = (building->y >> 16) - template->height_px + 16;
    if (building->target_index != NO_OBJECT && building->target_side != side->index) {
        GameObject *target = side_object(&world->sides[building->target_side], building->target_index);
        if (target->kind == OBJECT_UNIT) {
            const Unit *unit = &target->as.unit;
            if (building_can_attack_tile(world, object, unit->tile_x, unit->tile_y, (unit->flags & UNIT_AIR) != 0)) {
                building_shoot(world, side, object, unit->x >> 16, unit->y >> 16, building->target_index, building->target_side, OBJECT_UNIT);
            } else if (building->state != BUILDING_STATE_IDLE) {
                building->target_index = NO_OBJECT;      /* "Building out of range" */
                building->state = BUILDING_STATE_IDLE;
            }
            return;
        }
        if (target->kind == OBJECT_BUILDING && template_of(world, &target->as.building)->kind == BUILDING_KIND_TURRET) {
            int tx = target->as.building.origin_x, ty = target->as.building.origin_y;
            if (building_can_attack_tile(world, object, tx, ty, false)) {
                building_shoot(world, side, object, tx * TILE_PIXELS + 16, ty * TILE_PIXELS + 16, building->target_index,
                               building->target_side, OBJECT_BUILDING);
            }
            return;
        }
        return;
    }
    TargetSearch found;
    if (combat_find_enemy_unit(world, side->index, x, y, 0, template->primary_weapon, template->secondary_weapon, true, &found)) {
        building->target_side = found.side;
        building->target_index = found.index;
        building_shoot(world, side, object, found.x, found.y, found.index, found.side, OBJECT_UNIT);
        return;
    }
    if (combat_find_enemy_building(world, side->index, x, y, 0, template->primary_weapon, template->secondary_weapon, &found)) {
        building->target_side = found.side;
        building->target_index = found.index;
        building_shoot(world, side, object, found.x, found.y, found.index, found.side, OBJECT_BUILDING);
    }
}

static void state_dying(World *world, Side *side, GameObject *object, bool *alive)
{
    Building *building = &object->as.building;
    const Templates *templates = &world->data->templates;
    if (building->death_countdown > SURVIVOR_COUNTDOWN) {
        building->death_countdown--;
        return;
    }
    if (building->death_countdown == SURVIVOR_COUNTDOWN && !(building->flags & (BUILDING_NO_SURVIVORS | BUILDING_SURVIVORS_SPAWNED))
        && (building->flags & BUILDING_REAL)) {
        building->flags |= BUILDING_SURVIVORS_SPAWNED;
        spawn_survivors(world, side, building);
    }
    if (building->death_countdown > 0) {
        building->death_countdown--;
        return;
    }
    if (!(building->flags & (BUILDING_SOLD | BUILDING_SILENT_REMOVAL))) {
        int barrel = templates->special_ids[SPECIAL_ID_BARREL_EXPLOSION];
        if (barrel != 0xff) {
            explosion_spawn(world, side->index, barrel, building->x, building->y, 0, 0, 0, 0, 0);
        }
        int barrel_bullet = templates->special_ids[SPECIAL_ID_BARREL_BULLET];
        if (barrel_bullet != 0xff) combat_damage_tiles(world, building->x >> 16, building->y >> 16, barrel_bullet, side->index, NO_OBJECT);
    }
    remove_building(world, side, object);
    *alive = false;
}

bool building_update(World *world, Side *side, GameObject *object)
{
    Building *building = &object->as.building;
    const Templates *templates = &world->data->templates;
    const BuildingTemplate *template = template_of(world, building);
    bool alive = true;
    if (building->flags & BUILDING_BUILD_UP_ANIMATION) {
        building->build_up_counter++;
        if (building->build_up_counter / 3 >= templates->building_buildup_frames[template->buildup_set]) {
            building->flags &= ~(uint32_t)(BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION);
        }
    } else if (building->flags & BUILDING_SELL_ANIMATION) {
        if (building->build_up_counter > 0) building->build_up_counter--;
        int end = template->kind == BUILDING_KIND_CONSTRUCTION_YARD ? 60 : 1;
        if (building->build_up_counter / 3 == template->buildup_body_frame && !(building->flags & BUILDING_SURVIVOR_TRIGGER)) {
            building->flags |= BUILDING_SURVIVOR_TRIGGER;
            if (building->flags & BUILDING_REAL) spawn_survivors(world, side, building);
        }
        if (building->build_up_counter <= end) {
            building->state = BUILDING_STATE_DYING;
            building->flags |= BUILDING_REMOVE_NOW;
            building->flags &= ~(uint32_t)BUILDING_SELL_ANIMATION;
        }
    }
    if ((building->flags & (BUILDING_FACTORY_BUSY | BUILDING_ONE_SHOT_ACTIVITY)) && (building->flags & BUILDING_HAS_ACTIVITY)
        && building->hit_points >= template->hit_points / 2) {
        building->activity_counter++;
        int rate = template->activity_rate > 0 ? template->activity_rate : 1;
        if (building->activity_counter / rate >= templates->building_activity_frames[template->activity_set]) {
            building->activity_counter = 0;
            building->flags &= ~(uint32_t)BUILDING_ONE_SHOT_ACTIVITY;
        }
    }
    if (building->reload_countdown > 0) building->reload_countdown--;
    if ((building->flags & BUILDING_PARTIAL_CONCRETE) && building->hit_points > template->hit_points / 2
        && (world->ticks & 15) == 0) {
        building->hit_points--;
    }
    if ((building->flags & BUILDING_REMOVE_NOW) && !(building->flags & BUILDING_SOLD)) {
        building->state = BUILDING_STATE_DYING;
        building->flags |= BUILDING_SOLD;
        building->death_countdown = 0;
    }
    if ((world->ticks & 7) == 0 && building->age < 0xff) building->age++;
    if (building->flags & BUILDING_AGE_RESET) {
        building->age = 0;
        building->flags &= ~(uint32_t)BUILDING_AGE_RESET;
    }
    if (building->smoke_timer > 0 && (template->initial_flags & BUILDING_REAL)) {
        const SmokeEmitters *emitters = &world->data->smoke[building->template_index];
        for (int e = 0; e < emitters->count && e < 8; e++) {
            if (!(building->smoke_emitters & (1u << e))) continue;
            int period = emitters->period[e] > 0 ? emitters->period[e] : 1;
            if (world->ticks % (uint32_t)period == 0) {
                explosion_spawn(world, side->index, emitters->explosion[e],
                                building->x + (emitters->x[e] << 16),
                                building->y + ((emitters->y[e] - template->height_px) << 16), 0, 0, 0, 0, 0);
            }
            if (building->hit_points > template->hit_points / 2
                || (building->smoke_timer < 50 && (rng_next(&world->rng) & 127) == 0)) {
                building->smoke_emitters &= ~(1u << e);
            }
        }
        if ((world->ticks & 3) == 0) building->smoke_timer--;
    }
    if (building->target_index != NO_OBJECT) {
        GameObject *target = building->target_side < SIDE_COUNT ? side_object(&world->sides[building->target_side], building->target_index) : NULL;
        bool gone = target == NULL || target->kind == OBJECT_FREE
                 || (target->kind == OBJECT_UNIT && (target->as.unit.state == UNIT_STATE_DYING || unit_is_hidden(&target->as.unit)))
                 || (target->kind == OBJECT_BUILDING && target->as.building.state == BUILDING_STATE_DYING);
        if (gone) {
            building->target_index = NO_OBJECT;
            if (building->state != BUILDING_STATE_DYING) building->state = BUILDING_STATE_IDLE;
        }
    }
    switch (building->state) {
    case BUILDING_STATE_DYING:
        state_dying(world, side, object, &alive);
        break;
    case BUILDING_STATE_IDLE:
        if (template->is_turret && ((world->ticks & 7) == (uint32_t)(object->index & 7) || building->target_index != NO_OBJECT)) {
            building_guard(world, side, object);
        }
        break;
    case BUILDING_STATE_ATTACK_UNIT:
    case BUILDING_STATE_ATTACK_BUILDING:
        building_guard(world, side, object);
        break;
    case BUILDING_STATE_ATTACK_TILE:
        if (building_can_attack_tile(world, object, building->target_tile_x, building->target_tile_y, false)
            && building->reload_countdown == 0) {
            building_shoot(world, side, object, building->target_tile_x * TILE_PIXELS + 16,
                           building->target_tile_y * TILE_PIXELS + 16, NO_OBJECT, NO_SIDE, OBJECT_FREE);
        }
        break;
    default:
        break;
    }
    return alive;
}

void building_sell(World *world, Side *side, GameObject *object)
{
    Building *building = &object->as.building;
    const BuildingTemplate *template = template_of(world, building);
    if (building->flags & (BUILDING_BEING_ENTERED | BUILDING_SELL_ANIMATION | BUILDING_REMOVE_NOW)) return;
    int frames = world->data->templates.building_buildup_frames[template->buildup_set];
    if (frames > 0) {
        building->build_up_counter = (uint8_t)(frames * 3);
        building->flags |= BUILDING_SELL_ANIMATION;
        building->animation_start_tick = (int32_t)world->ticks;
    } else {
        building->flags |= BUILDING_REMOVE_NOW;
    }
    (void)side;
}

bool building_capture(World *world, int victim_side, int new_side, uint16_t index)
{
    Side *victim = &world->sides[victim_side];
    GameObject *old = side_object(victim, index);
    Building *old_building = &old->as.building;
    if (old_building->flags & (BUILDING_SELL_ANIMATION | BUILDING_REMOVE_NOW)) return false;
    const BuildingTemplate *template = template_of(world, old_building);
    int x = old_building->origin_x, y = old_building->origin_y;
    int32_t hit_points = old_building->hit_points;
    release_cells(world, old);
    old_building->flags |= BUILDING_SILENT_REMOVAL;
    uint16_t copy = building_spawn(world, new_side, old_building->template_index, x, y, false, true, true);
    if (copy == NO_OBJECT) return false;
    Building *new_building = &side_object(&world->sides[new_side], copy)->as.building;
    new_building->hit_points = hit_points;
    new_building->flags = (new_building->flags & ~(uint32_t)(BUILDING_PRIMARY | BUILDING_FACTORY_BUSY)) | BUILDING_CAPTURED;
    if (template->kind == BUILDING_KIND_REFINERY || template->kind == BUILDING_KIND_SILO) {
        int32_t capacity = victim->spice_capacity > 0 ? victim->spice_capacity : 1;
        int32_t moved = victim->spice * 2000 / capacity;
        victim->spice -= moved;
        credits_add_spice(&world->sides[new_side], moved);
    }
    old_building->death_countdown = 1;
    old_building->state = BUILDING_STATE_DYING;
    old_building->flags |= BUILDING_NO_SURVIVORS;
    world->sides[new_side].buildings_captured++;
    return true;
}
