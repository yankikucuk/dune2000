#include "core/building.h"
#include "core/bullet.h"
#include "core/combat.h"
#include "core/credits.h"
#include "core/delivery.h"
#include "core/explosion.h"
#include "core/movement.h"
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
#define SPECIAL_ID_BARREL_TYPE 8            /* 0x6cec20: the BARREL building type id (0x450e6e) */
#define SPECIAL_ID_BARREL_BULLET 22         /* 0x6cec2e */
#define SPECIAL_ID_DEBRIS_FIRST 25          /* 0x6cec31.. */
#define SPECIAL_ID_DEBRIS_COUNT 49          /* 0x6cec49 */

static const uint16_t CONCRETE_TILES[CONCRETE_TILE_COUNT] = {0x28b, 0x29f, 0x2b3};
static const uint16_t WALL_FRAME[16] = {0, 3, 4, 5, 2, 12, 13, 9, 1, 11, 15, 8, 6, 7, 10, 14};

/* Primary slots 0x26098.. hold the kinds in this order (spec 7.3.3). */
#define PRIMARY_SLOT_COUNT 11
static const int PRIMARY_KINDS[PRIMARY_SLOT_COUNT] = {2, 7, 8, 9, 10, 11, 12, 13, 19, 17, 18};

static const BuildingTemplate *template_of(const World *world, const Building *building)
{
    return &world->data->templates.buildings[building->template_index];
}

int building_primary_slot(int kind)
{
    for (int i = 0; i < PRIMARY_SLOT_COUNT; i++) {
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
    /* MyVersionOfBuilding (0x455370): the LAST template of the type whose owner mask
       holds the side's house, else the first template of the type (both
       carryall templates carry every house, so the second one is used) */
    const Templates *templates = &world->data->templates;
    int found = -1;
    for (int i = 0; i < templates->building_count; i++) {
        const BuildingTemplate *template = &templates->buildings[i];
        if (template->type_id != type_id) continue;
        if ((template->house_mask & (1u << side->house)) || found < 0) found = i;
    }
    return found;
}

int unit_house_version(const World *world, const Side *side, int type_id)
{
    /* MyVersionOfUnit (0x455490): the LAST template of the type whose owner mask
       holds the side's house, else the first template of the type (both
       carryall templates carry every house, so the second one is used) */
    const Templates *templates = &world->data->templates;
    int found = -1;
    for (int i = 0; i < templates->unit_count; i++) {
        const UnitTemplate *template = &templates->units[i];
        if (template->type_id != type_id) continue;
        if ((template->house_mask & (1u << side->house)) || found < 0) found = i;
    }
    return found;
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

/* 0x4574de..0x4575b7, a side without buildings: the tile of the first
   unit in the list that does not fly ((x / 65536) / 32, each coordinate
   kept below the map size through its low byte), else the centre of the
   base box, left + (right - left) / 2 and top + (bottom - top) / 2 with
   the division rounded toward zero, without a clamp. */
static void retreat_point_without_buildings(const World *world, const Side *side, int *x, int *y)
{
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const Unit *unit = &side_object_const(side, i)->as.unit;
        if (unit->flags & UNIT_AIR) continue;
        int tile_x = (uint8_t)(unit->x / 65536 / TILE_PIXELS), tile_y = (uint8_t)(unit->y / 65536 / TILE_PIXELS);
        if (tile_x > world->map.width - 1) tile_x = (uint8_t)(world->map.width - 1);
        if (tile_y > world->map.height - 1) tile_y = (uint8_t)(world->map.height - 1);
        *x = tile_x;
        *y = tile_y;
        return;
    }
    *x = (uint8_t)(side->base_left + (side->base_right - side->base_left) / 2);
    *y = (uint8_t)(side->base_top + (side->base_bottom - side->base_top) / 2);
}

bool building_retreat_point(const World *world, const Side *side, int *x, int *y)
{
    uint16_t anchor = side->primary[building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD)];
    if (anchor == NO_OBJECT) anchor = side_first(side, OBJECT_BUILDING);
    if (side_first(side, OBJECT_BUILDING) == NO_OBJECT) {
        retreat_point_without_buildings(world, side, x, y);
        return false;
    }
    const Building *centre = &side_object_const(side, anchor)->as.building;
    int ax = (centre->x >> 16) / TILE_PIXELS, ay = (centre->y >> 16) / TILE_PIXELS;
    int sum_x = 0, sum_y = 0, count = 0;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object_const(side, i)->next) {
        const Building *building = &side_object_const(side, i)->as.building;
        int bx = (building->x >> 16) / TILE_PIXELS, by = (building->y >> 16) / TILE_PIXELS;
        if ((ax - bx) * (ax - bx) + (ay - by) * (ay - by) >= 100) continue;
        sum_x += bx;
        sum_y += by;
        count++;
    }
    *x = count > 0 ? sum_x / count : ax;
    *y = count > 0 ? sum_y / count : ay;
    if (*x > world->map.width - 1) *x = world->map.width - 1;
    if (*y > world->map.height - 1) *y = world->map.height - 1;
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

void building_reveal_shroud(World *world, int template_index, int x, int y)
{
    const BuildingTemplate *template = &world->data->templates.buildings[template_index];
    shroud_reveal_circle(&world->map, &world->data->circles, (x & 0xff) + (template->width_px >> 6),
                         (y & 0xff) + (template->height_px >> 6), template->sight_range, &world->radar);
}

uint32_t building_placement_mask(const BuildingTemplate *template)
{
    return template->kind == BUILDING_KIND_CONCRETE ? template->solid_mask : template->footprint;
}

void building_lay_concrete(World *world, int side, int template_index, uint32_t mask, int x, int y)
{
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            if (!footprint_bit(mask, column, row)) continue;
            int cx = x + column, cy = y + row;
            if (!map_contains(&world->map, cx, cy)) continue;
            if (side == world->local_side) building_reveal_shroud(world, template_index, cx, cy);
            MapCell *cell = map_cell(&world->map, cx, cy);
            /* cells under units, buildings, crates or blooms are left out,
               and so is row 0 of the map (0x43dd01) */
            if ((cell->flags & CONCRETE_FREE_MASK) || !(cell->flags & CELL_BUILD_ON) || (cell->flags & CELL_CONCRETE) || cy == 0) {
                continue;
            }
            cell->concrete_damage = 0;
            cell->tile = CONCRETE_TILES[rng_next(&world->rng) % CONCRETE_TILE_COUNT];
            cell->flags = (cell->flags & ~(7u << CELL_CONCRETE_SIDE_SHIFT)) | ((uint32_t)side << CELL_CONCRETE_SIDE_SHIFT)
                        | CELL_CONCRETE;
        }
    }
}

/* GetBuildingOnConcreteCount (0x435770): the solid cells and those of
   them with concrete; on the way every footprint cell loses its wear
   (byte +9). */
static void count_concrete(World *world, const BuildingTemplate *template, int x, int y, int *solid, int *concrete)
{
    *solid = 0;
    *concrete = 0;
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            int cx = x + column, cy = y + row;
            if (!map_contains(&world->map, cx, cy)) continue;
            MapCell *cell = map_cell(&world->map, cx, cy);
            if (footprint_bit(template->footprint, column, row)) cell->concrete_damage = 0;
            if (!footprint_bit(template->solid_mask, column, row)) continue;
            (*solid)++;
            if (cell->flags & CELL_CONCRETE) (*concrete)++;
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

/* GetNextUnitOnTile (0x4a20a0): a unit standing on (x, y) or bound for
   it, sandworms, aircraft, carried and consumed units left out. */
static bool unit_on_cell(const World *world, const Unit *unit, int x, int y)
{
    if (world->data->templates.units[unit->template_index].special_kind == KIND_SANDWORM) return false;
    if (unit->flags & (UNIT_AIR | UNIT_CARRIED | UNIT_CONSUMED)) return false;
    return (unit->next_tile_x == x && unit->next_tile_y == y) || (unit->tile_x == x && unit->tile_y == y);
}

/* 0x43592d..0x435a14: when UnitOnTile (0x4a1e70) finds a unit on a solid
   cell the building claims, every unit of that cell's occupant side on
   the cell (0x4a20a0) that is not the new owner's is counted as lost by
   its side and handed to the owner (0x456200 with keep_state 0). */
static void take_over_units_on_cell(World *world, int new_side, int x, int y)
{
    uint32_t flags = map_cell(&world->map, x, y)->flags;
    int occupant = (int)(flags & CELL_OCCUPANT_SIDE_MASK);
    if (!(flags & OCCUPANCY_MASK) || occupant == new_side) return;
    if (movement_unit_on_tile(world, occupant, x, y) == NULL) return;
    Side *owner = &world->sides[occupant];
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
        const Unit *unit = &side_object(owner, i)->as.unit;
        if (!unit_on_cell(world, unit, x, y)) continue;
        owner->units_lost++;
        owner->units_lost_per_template[unit->template_index]++;
        unit_transfer_side(world, occupant, i, new_side, false);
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
            take_over_units_on_cell(world, side->index, cx, cy);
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

/* 0x435b90 / 0x435c10: release the cells of a removed building. Footprint
   cells lose the wall-origin bit (10) and, unless the template carries
   0x400000 (Fremen barracks), become buildable again. Solid cells lose
   only the building bits 4 and 28 (`and 0xefffffef`): a vehicle standing
   on a drive-on cell keeps bit 3 and its side, so its cell stays taken.
   Without 0x400000 they also get walk, drive and build-on back (0xe000).
   The wall tidy 0x436360 runs for every building; it only touches
   neighbouring walls and turrets. */
static void release_cells(World *world, GameObject *object)
{
    Building *building = &object->as.building;
    const BuildingTemplate *template = template_of(world, building);
    bool restores_ground = !(template->initial_flags & BUILDING_NO_CONCRETE);
    int ox = building->origin_x, oy = building->origin_y;
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            int cx = ox + column, cy = oy + row;
            if (!map_contains(&world->map, cx, cy)) continue;
            if (!footprint_bit(template->footprint, column, row)) continue;
            MapCell *cell = map_cell(&world->map, cx, cy);
            if (restores_ground) cell->flags |= CELL_BUILD_ON;
            cell->flags &= ~(uint32_t)CELL_WALL_ORIGIN;
        }
    }
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            int cx = ox + column, cy = oy + row;
            if (!map_contains(&world->map, cx, cy)) continue;
            if (!footprint_bit(template->solid_mask, column, row)) continue;
            MapCell *cell = map_cell(&world->map, cx, cy);
            cell->flags &= ~(uint32_t)(CELL_BUILDING | CELL_BUILDING_DRIVE_ON);
            if (restores_ground) cell->flags |= CELL_DRIVE_ON | CELL_WALK_ON | CELL_BUILD_ON;
            /* 0x435c10 paints every released solid cell in the drive-on
               colour, whatever the ground underneath */
            radar_set_pixel_colour(&world->radar, &world->map, cx, cy, world->radar.colours.drive_on);
        }
    }
    tidy_neighbourhood(world, ox, oy);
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
    if (index == NO_OBJECT) {
        world_announce_text_key(world, "ReachedUnitLimit");    /* 0x43e3de */
        return NO_OBJECT;
    }
    side->buildings_created++;    /* 0x43de19 */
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

    /* 0x43dea3: a pre-placed building, or a yard that is not captured
       (no_extras), lays concrete under its footprint */
    if (!(template->initial_flags & BUILDING_NO_CONCRETE)
        && (preplaced || (template->kind == BUILDING_KIND_CONSTRUCTION_YARD && !no_extras))) {
        building_lay_concrete(world, side_index, template_index, template->footprint, x, y);
    }
    building->flags = template->initial_flags;
    building->age = 0xff;    /* 0x43df80 */
    if (!(template->initial_flags & BUILDING_NO_CONCRETE)) {
        int solid, concrete;
        count_concrete(world, template, x, y, &solid, &concrete);
        if (solid > 0) {
            building->hit_points = building->hit_points / 2 + building->hit_points * concrete / 2 / solid;
            if (concrete < solid) building->flags |= BUILDING_PARTIAL_CONCRETE;
        }
    }
    /* the build-up runs when the frame count of 0x70d5d8 read with the
       template index (not the set) is not 0 (0x43e066): walls, concrete and
       the sietch appear at once; S_BUILDUP is played by the place order */
    if (!preplaced && templates->building_buildup_frames[template_index] > 0) {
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
    if (!no_yard_animation && !preplaced) {
        /* the primary construction yard animates for every new building
           (0x43e23a; a new yard animates itself) */
        int yard_slot = building_primary_slot(BUILDING_KIND_CONSTRUCTION_YARD);
        if (side->primary[yard_slot] != NO_OBJECT) {
            side_object(side, side->primary[yard_slot])->as.building.flags |= BUILDING_ONE_SHOT_ACTIVITY;
        }
    }
    if (side_index == world->local_side) building_reveal_shroud(world, template_index, x, y);    /* 0x43e28c */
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

/* 0x456ba0: the last starport is gone: no order pending, the stored
   starport total refunded (0x4579e0) and every queued frigate delivery
   cancelled, paid purchases and REINFORCE events alike. */
static void lose_last_starport(World *world, Side *side)
{
    side->starport_order_pending = false;
    production_starport_refund(world, side);
    for (int i = 0; i < DELIVERY_SLOTS; i++) {
        if (side->deliveries[i].kind == DELIVERY_FRIGATE) side->deliveries[i].active = 0;
    }
}

void building_reelect_primary(World *world, Side *side, uint16_t index, int template_index)
{
    int type_id = world->data->templates.buildings[template_index].type_id;
    for (int slot = 0; slot < PRIMARY_SLOT_COUNT; slot++) {
        if (side->primary[slot] != index) continue;
        /* 0x457660: the first building of the same type id other than
           the one going, a dying one too */
        side->primary[slot] = NO_OBJECT;
        for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = side_object(side, i)->next) {
            Building *building = &side_object(side, i)->as.building;
            if (i == index || template_of(world, building)->type_id != type_id) continue;
            side->primary[slot] = i;
            building->flags |= BUILDING_PRIMARY;
            break;
        }
        if (side->primary[slot] == NO_OBJECT && PRIMARY_KINDS[slot] == BUILDING_KIND_STARPORT) lose_last_starport(world, side);
    }
}

/* 0x47fc70: the cell a survivor walks to. The cells round (x, y) are
   scanned row by row, rows max(y - 1, 0) .. min(y + 2, height - 1) - 1 and
   columns max(x - 1, 0) .. min(x + 2, width - 1) - 1 (so the map's last
   row and column are never chosen). Every free (no 0x3f8) drive-on cell is
   written back and then kept when rand & 1 is 1, ending the scan; past the
   scan the last candidate stands. False when no candidate changed (x, y). */
static bool survivor_destination(World *world, int *x, int *y)
{
    int start_x = *x, start_y = *y;
    int first_row = start_y - 1 > 0 ? start_y - 1 : 0;
    int end_row = start_y + 2 < world->map.height - 1 ? start_y + 2 : world->map.height - 1;
    int first_column = start_x - 1 > 0 ? start_x - 1 : 0;
    int end_column = start_x + 2 < world->map.width - 1 ? start_x + 2 : world->map.width - 1;
    for (int row = first_row; row < end_row; row++) {
        for (int column = first_column; column < end_column; column++) {
            uint32_t flags = map_cell(&world->map, column, row)->flags;
            if ((flags & OCCUPANCY_MASK) || !(flags & CELL_DRIVE_ON)) continue;
            *x = column;
            *y = row;
            if (rng_next(&world->rng) & 1) return true;
        }
    }
    return *x != start_x || *y != start_y;
}

/* One try of SpawnSurvivors (0x47fb7e .. 0x47fc0d): rand & 15 picks a
   footprint cell (column & 3, row >> 2) and 0x47fc70 a free drive-on
   neighbour for it, drawing its own rand values. The try succeeds on a
   solid cell (template +0x54 bit) with such a neighbour and no unit on the
   cell itself (0x3e8). */
static bool survivor_try(World *world, const Building *building, int *x, int *y, int *exit_x, int *exit_y)
{
    const BuildingTemplate *template = template_of(world, building);
    int pick = rng_next(&world->rng) & 15;
    *x = (building_tile_x(building) + (pick & 3)) & 0xff;
    *y = (building_tile_y(world, building) + (pick >> 2)) & 0xff;
    *exit_x = *x;
    *exit_y = *y;
    bool has_exit = survivor_destination(world, exit_x, exit_y);
    if (!((template->solid_mask >> pick) & 1u) || !has_exit) return false;
    /* the map test only guards the port's cell read; a solid cell lies on the map */
    return map_contains(&world->map, *x, *y) && !(map_cell(&world->map, *x, *y)->flags & 0x3e8u);
}

void building_spawn_survivors(World *world, Side *side, Building *building)
{
    const Templates *templates = &world->data->templates;
    const BuildingTemplate *template = template_of(world, building);
    if (!(template->initial_flags & BUILDING_REAL) || (building->flags & BUILDING_NO_SURVIVORS)) return;
    building->flags |= BUILDING_SURVIVORS_SPAWNED;
    int infantry = -1;
    for (int i = 0; i < templates->unit_count && infantry < 0; i++) {
        if (templates->units[i].infantry) infantry = i;
    }
    if (infantry < 0) return;
    int32_t soldier_cost = production_unit_cost(world, side, infantry);
    if (soldier_cost <= 0) return;
    int count = production_building_cost(world, side, building->template_index, 0) / 3 / soldier_cost;
    if (count > 4) count = 4;
    /* the 20 tries are shared by all the soldiers; once they are used up,
       every remaining soldier still makes one try (with its rand draws)
       and is not added, and neither is a soldier found on the 20th try */
    int attempts = 0;
    for (int n = 0; n < count; n++) {
        int x, y, exit_x, exit_y;
        bool found;
        do {
            found = survivor_try(world, building, &x, &y, &exit_x, &exit_y);
            attempts++;
        } while (!found && attempts < 20);
        if (attempts < 20) unit_spawn(world, side->index, infantry, x, y, exit_x, exit_y, 0, 0);
    }
}

/* DestroyBuilding (0x484c70). With a death explosion (template +0x4f, a
   negative value means none) the explosion's sound plays once at the top
   left tile, the screen shakes for 10 frames when template +0x08 is set,
   and for twice the number of solid cells: an explosion on a random solid
   cell (x + column * 32 + rand & 31, top + row * 32 + rand & 31), held
   for rand & 31 ticks so they go off one after another, and a piece of
   debris launched from the middle of the body image with a random
   sideways speed and an upward kick (bullet flag 0x400, it may bounce). */
void building_destroy(World *world, int side_index, uint16_t index, bool no_survivors)
{
    Side *side = &world->sides[side_index];
    GameObject *object = side_object(side, index);
    Building *building = &object->as.building;
    const Templates *templates = &world->data->templates;
    const BuildingTemplate *template = template_of(world, building);
    if (building->state == BUILDING_STATE_DYING) return;
    building->selected = 0;
    int death = (int8_t)template->death_explosion;
    if (death >= 0) {
        int left = building->x >> 16;
        int top = (building->y >> 16) - template->height_px;
        int solid = 0;
        for (int bit = 0; bit < 16; bit++) solid += (template->solid_mask >> bit) & 1;
        world_sound_at(world, templates->explosions[death].sound, left / TILE_PIXELS, top / TILE_PIXELS);
        if (template->screen_shake) world->screen_shake = 10;
        /* the debris start: the middle of the body frame 0 image, or the base */
        int centre_x = left, centre_y = top;
        int element = template->element;
        if (element >= 0 && element < MAX_GRAPHICS_ELEMENTS) {
            int sprite = world->data->sprite_index.building_frame[element][0];
            if (sprite < 0 || (size_t)sprite >= world->data->sprites.count || world->data->sprites.images[sprite].pixels == NULL) {
                sprite = world->data->sprite_index.building_base[element];
            }
            if (sprite >= 0 && (size_t)sprite < world->data->sprites.count) {
                centre_x += world->data->sprites.images[sprite].width / 2;
                centre_y += world->data->sprites.images[sprite].height / 2;
            }
        }
        int debris_count = templates->special_ids[SPECIAL_ID_DEBRIS_COUNT];
        for (int n = 0; n < 2 * solid; n++) {
            int column, row;
            do {
                column = rng_next(&world->rng) & 3;
                row = rng_next(&world->rng) & 3;
            } while (!footprint_bit(template->solid_mask, column, row));
            int px = left + column * TILE_PIXELS + (int)(rng_next(&world->rng) & 31);
            int py = top + row * TILE_PIXELS + (int)(rng_next(&world->rng) & 31);
            int delay = (int)(rng_next(&world->rng) & 31);
            explosion_spawn(world, side_index, death, px << 16, py << 16, 0, EXPLOSION_FRAME_HOLD, delay, 0, 0);
            if (debris_count == 0 || debris_count == 0xff) continue;
            int debris = templates->special_ids[SPECIAL_ID_DEBRIS_FIRST + rng_next(&world->rng) % (uint32_t)debris_count];
            int start_delay = (int)(rng_next(&world->rng) & 15) + 8;
            uint16_t piece = bullet_spawn(world, side_index, debris, start_delay, NO_OBJECT, centre_x, centre_y,
                                          centre_x, centre_y, NO_OBJECT, NO_SIDE);
            if (piece == NO_OBJECT) continue;
            Bullet *bullet = &side_object(side, piece)->as.bullet;
            bullet->velocity_x = ((int32_t)(rng_next(&world->rng) & 31) - 16) << 13;
            bullet->velocity_y = ((int32_t)(rng_next(&world->rng) & 31) - 16) << 13;
            bullet->height = (int32_t)(rng_next(&world->rng) & 3) << 16;
            bullet->vertical_velocity = (-2 - (int32_t)(rng_next(&world->rng) & 1)) << 16;
            bullet->flags |= BULLET_BOUNCES;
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
    /* 0x435b90 (count and cells) ran already for a captured building */
    if (!(building->flags & BUILDING_SILENT_REMOVAL)) side->buildings_of_type[template->type_id]--;
    building->flags &= ~(uint32_t)BUILDING_PRIMARY;
    building_reelect_primary(world, side, object->index, building->template_index);    /* 0x48402b, always */
    if (!(building->flags & BUILDING_SILENT_REMOVAL)) {
        release_cells(world, object);
    }
    production_recompute_buildable(world, side);
}

/* 0x47f670: the solid cell of a building nearest (squared distance, the
   first one on a tie) to a tile. */
static void nearest_solid_cell(const World *world, const Building *building, int from_x, int from_y, int *out_x, int *out_y)
{
    const BuildingTemplate *template = template_of((World *)world, building);
    int best = -1;
    *out_x = building->origin_x;
    *out_y = building->origin_y;
    for (int row = 0; row < FOOTPRINT_SIZE; row++) {
        for (int column = 0; column < FOOTPRINT_SIZE; column++) {
            if (!footprint_bit(template->solid_mask, column, row)) continue;
            int cx = building->origin_x + column, cy = building->origin_y + row;
            int distance = (cx - from_x) * (cx - from_x) + (cy - from_y) * (cy - from_y);
            if (best < 0 || distance < best) {
                best = distance;
                *out_x = cx;
                *out_y = cy;
            }
        }
    }
}

/* Guard (0x47ea70): keep shooting a unit in range, or a turret building at
   its nearest solid cell; otherwise (out of range, another kind of
   building, or no target) search again, units first (0x4a14f0, a sandworm
   with something on its cell is left alone), then buildings (0x4a1bd0). */
static void building_guard(World *world, Side *side, GameObject *object)
{
    Building *building = &object->as.building;
    const BuildingTemplate *template = template_of(world, building);
    if (building->reload_countdown > 0) return;
    if (template->primary_weapon == 0xff && template->secondary_weapon == 0xff) return;
    int x = (building->x >> 16) + 16;
    int y = (building->y >> 16) - template->height_px + 16;
    int tile_x = x / TILE_PIXELS, tile_y = y / TILE_PIXELS;
    if (building->target_index != NO_OBJECT && building->target_side != side->index && building->target_side < SIDE_COUNT) {
        GameObject *target = side_object(&world->sides[building->target_side], building->target_index);
        if (target->kind == OBJECT_UNIT) {
            const Unit *unit = &target->as.unit;
            int ux = unit->x >> 16, uy = unit->y >> 16;
            if (building_can_attack_tile(world, object, ux / TILE_PIXELS, uy / TILE_PIXELS, false)) {
                building_shoot(world, side, object, ux, uy, building->target_index, building->target_side, OBJECT_UNIT);
                return;
            }
        } else if (target->kind == OBJECT_BUILDING && template_of(world, &target->as.building)->kind == BUILDING_KIND_TURRET) {
            int cx, cy;
            nearest_solid_cell(world, &target->as.building, tile_x, tile_y, &cx, &cy);
            if (building_can_attack_tile(world, object, cx, cy, false)) {
                building_shoot(world, side, object, cx * TILE_PIXELS + 16, cy * TILE_PIXELS + 16, building->target_index,
                               building->target_side, OBJECT_BUILDING);
                return;
            }
        }
    }
    TargetSearch found;
    if (combat_find_enemy_unit(world, side->index, x, y, 0, template->primary_weapon, template->secondary_weapon, true, &found)) {
        const Unit *unit = &side_object(&world->sides[found.side], found.index)->as.unit;
        if (world->data->templates.units[unit->template_index].special_kind == KIND_SANDWORM) {
            /* a worm with something standing on its cell is not shot at (0x47ed00) */
            const MapCell *cell = map_cell(&world->map, unit->tile_x, unit->tile_y);
            if (cell->flags & (CELL_VEHICLE_OR_BUILDING | CELL_INFANTRY_SLOTS)) return;
        }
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

/* Attack building, state 5 (0x47f980): any building that is not dying,
   at its nearest solid cell, whenever the turret has reloaded. False (no
   target, not a building, dying) sends the building back to state 2; out
   of range only warns ("Building out of range - should never happen"). */
static bool building_attack_building(World *world, Side *side, GameObject *object)
{
    Building *building = &object->as.building;
    if (building->target_index == NO_OBJECT || building->target_side >= SIDE_COUNT) return false;
    GameObject *target = side_object(&world->sides[building->target_side], building->target_index);
    if (target->kind != OBJECT_BUILDING || target->as.building.state == BUILDING_STATE_DYING) return false;
    const BuildingTemplate *template = template_of(world, building);
    int tile_x = ((building->x >> 16) + 16) / TILE_PIXELS;
    int tile_y = ((building->y >> 16) - template->height_px + 16) / TILE_PIXELS;
    int cx, cy;
    nearest_solid_cell(world, &target->as.building, tile_x, tile_y, &cx, &cy);
    if (!building_can_attack_tile(world, object, cx, cy, false)) return true;
    if (building->reload_countdown != 0) return true;
    building_shoot(world, side, object, cx * TILE_PIXELS + 16, cy * TILE_PIXELS + 16, building->target_index,
                   building->target_side, OBJECT_BUILDING);
    return true;
}

static void state_dying(World *world, Side *side, GameObject *object, bool *alive)
{
    Building *building = &object->as.building;
    const Templates *templates = &world->data->templates;
    if (building->death_countdown > SURVIVOR_COUNTDOWN) {
        building->death_countdown--;
        return;
    }
    /* 0x483f96: at countdown 25 unless removed silently (0x10000);
       SpawnSurvivors makes its own template 0x200 and 0x2000 tests. Flag
       0x80000 is not tested, so a building destroyed during its sale,
       after the sale let its survivors out, gets a second batch (an
       original defect kept as original, docs/KNOWN-DIFFERENCES.md). */
    if (building->death_countdown == SURVIVOR_COUNTDOWN && !(building->flags & BUILDING_SILENT_REMOVAL)) {
        building_spawn_survivors(world, side, building);
    }
    if (building->death_countdown > 0) {
        building->death_countdown--;
        return;
    }
    /* a barrel (its type id is special 0x6cec20) damages the tiles round
       it with BARRELHIT when it goes, sold or silently removed too
       (0x483fcc .. 0x48400f) */
    const BuildingTemplate *template = template_of(world, building);
    if (template->type_id == templates->special_ids[SPECIAL_ID_BARREL_TYPE]) {
        int barrel_bullet = templates->special_ids[SPECIAL_ID_BARREL_BULLET];
        if (barrel_bullet != 0xff) combat_damage_tiles(world, building->x >> 16, building->y >> 16, 0, barrel_bullet, side->index, NO_OBJECT);
    }
    remove_building(world, side, object);
    *alive = false;
}

/* The build-up, sell and activity animations (0x483a88..0x483b8f). A sale
   ends at counter 1 (60 for a construction yard) with state 17 and
   flag 8. */
static void animate(World *world, Building *building, const BuildingTemplate *template)
{
    const Templates *templates = &world->data->templates;
    if (building->flags & BUILDING_BUILD_UP_ANIMATION) {
        building->build_up_counter++;
        if (building->build_up_counter / 3 >= templates->building_buildup_frames[template->buildup_set]) {
            building->flags &= ~(uint32_t)(BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION);
        }
    } else if (building->flags & BUILDING_SELL_ANIMATION) {
        bool yard_end = template->kind == BUILDING_KIND_CONSTRUCTION_YARD && building->build_up_counter == 60;
        if (building->build_up_counter == 1 || yard_end) {
            building->state = BUILDING_STATE_DYING;
            building->flags |= BUILDING_REMOVE_NOW;
        } else {
            building->build_up_counter--;
        }
    } else if ((building->flags & (BUILDING_FACTORY_BUSY | BUILDING_ONE_SHOT_ACTIVITY)) && (building->flags & BUILDING_HAS_ACTIVITY)
               && (uint32_t)building->hit_points >= (uint32_t)template->hit_points / 2) {
        /* the activity counter runs only when not building up or selling;
           a rate of 0 divides by zero in the original */
        building->activity_counter++;
        int rate = template->activity_rate > 0 ? template->activity_rate : 1;
        if (building->activity_counter / rate >= templates->building_activity_frames[template->activity_set]) {
            building->activity_counter = 0;
            building->flags &= ~(uint32_t)BUILDING_ONE_SHOT_ACTIVITY;
        }
    }
}

/* 0x483b9e: the target is forgotten (only the index, the state handlers
   fall back themselves) when it is no unit or building any more, a unit
   that is dying, cloaked, not drawn or carried on the ground, or a dying
   building. */
static void drop_lost_target(World *world, Building *building)
{
    if (building->target_index == NO_OBJECT || building->target_side >= SIDE_COUNT) return;
    const GameObject *target = side_object(&world->sides[building->target_side], building->target_index);
    bool gone;
    if (target->kind == OBJECT_UNIT) {
        const Unit *unit = &target->as.unit;
        gone = unit->state == UNIT_STATE_DYING || (unit->flags & (UNIT_NOT_DRAWN | UNIT_HIDDEN))
            || ((unit->flags & UNIT_CARRIED) && !(unit->flags & UNIT_AIR));
    } else if (target->kind == OBJECT_BUILDING) {
        gone = target->as.building.state == BUILDING_STATE_DYING;
    } else {
        gone = true;
    }
    if (gone) building->target_index = NO_OBJECT;
}

/* 0x483c17..0x483c88: while selling, the sell counter reaching the body
   frame raises 0x40000, which lets the survivors out once (0x47fa70
   sets 0x80000). */
static void let_sale_survivors_out(World *world, Side *side, Building *building, const BuildingTemplate *template)
{
    if (!(building->flags & BUILDING_SURVIVORS_SPAWNED) && (building->flags & BUILDING_SELL_ANIMATION)
        && building->build_up_counter / 3 == template->buildup_body_frame) {
        building->flags |= BUILDING_SURVIVOR_TRIGGER;
    }
    if ((building->flags & BUILDING_SURVIVOR_TRIGGER) && !(building->flags & BUILDING_SURVIVORS_SPAWNED)) {
        building_spawn_survivors(world, side, building);
        building->flags &= ~(uint32_t)BUILDING_SURVIVOR_TRIGGER;
    }
}

/* Smoke of a damaged building (0x483d3c): not while dying, building up or
   selling. Every emitter draws two random numbers each pass, whatever its
   bit: the first decides the puff ((tick + (rand & 1)) % period == 0, at
   its offset from the building's corner, measured up from the body
   image's height), the second may put it out (1 in 128 below timer 50);
   above half health it goes out anyway. */
static void smoke(World *world, Side *side, Building *building, const BuildingTemplate *template)
{
    if (building->smoke_timer == 0 || !(template->initial_flags & BUILDING_REAL) || building->state == BUILDING_STATE_DYING
        || (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION))) {
        return;
    }
    const SmokeEmitters *emitters = &world->data->smoke[building->template_index];
    int image_height = template->height_px;
    int element = template->element;
    if (element >= 0 && element < MAX_GRAPHICS_ELEMENTS) {
        int sprite = world->data->sprite_index.building_frame[element][0];
        if (sprite < 0 || (size_t)sprite >= world->data->sprites.count || world->data->sprites.images[sprite].pixels == NULL) {
            sprite = world->data->sprite_index.building_base[element];
        }
        if (sprite >= 0 && (size_t)sprite < world->data->sprites.count) image_height = world->data->sprites.images[sprite].height;
    }
    for (int e = 0; e < emitters->count && e < 8; e++) {
        int period = emitters->period[e] > 0 ? emitters->period[e] : 1;    /* 0 divides by zero in the original */
        bool due = ((world->ticks + (rng_next(&world->rng) & 1)) % (uint32_t)period) == 0;
        if (due && (building->smoke_emitters & (1u << e))) {
            explosion_spawn(world, side->index, emitters->explosion[e],
                            building->x + (emitters->x[e] << 16),
                            building->y + ((emitters->y[e] - image_height) << 16), 0, 0, 0, 0, 0);
        }
        bool put_out = (rng_next(&world->rng) & 127) == 0 && building->smoke_timer < 50;
        if (put_out || building->hit_points > (int32_t)((uint32_t)template->hit_points / 2)) {
            building->smoke_emitters &= ~(1u << e);
        }
    }
    if ((world->ticks & 3) == 0) building->smoke_timer--;
}

/* Attack unit, state 4 (0x47f8b0): the ordered unit while it lives and is
   in range (its tile and air flag, 0x47f420), shot whenever the turret
   has reloaded. False sends the building back to state 2. */
static bool building_attack_unit(World *world, Side *side, GameObject *object)
{
    Building *building = &object->as.building;
    if (building->target_index == NO_OBJECT || building->target_side >= SIDE_COUNT) return false;
    const GameObject *target = side_object(&world->sides[building->target_side], building->target_index);
    if (target->kind != OBJECT_UNIT || target->as.unit.state == UNIT_STATE_DYING) return false;
    const Unit *unit = &target->as.unit;
    if (!building_can_attack_tile(world, object, unit->tile_x, unit->tile_y, (unit->flags & UNIT_AIR) != 0)) return false;
    if (building->reload_countdown != 0) return true;
    building_shoot(world, side, object, unit->x >> 16, unit->y >> 16, building->target_index, building->target_side, OBJECT_UNIT);
    return true;
}

bool building_update(World *world, Side *side, GameObject *object)
{
    /* the building tick 0x483a80, in its order */
    Building *building = &object->as.building;
    const BuildingTemplate *template = template_of(world, building);
    bool alive = true;
    animate(world, building, template);
    if (building->reload_countdown > 0) building->reload_countdown--;
    drop_lost_target(world, building);
    let_sale_survivors_out(world, side, building, template);
    if ((uint32_t)building->hit_points > (uint32_t)template->hit_points / 2 && (building->flags & BUILDING_PARTIAL_CONCRETE)
        && (world->ticks & 15) == 0) {
        building->hit_points--;
    }
    if ((building->flags & BUILDING_REMOVE_NOW) && !(building->flags & BUILDING_SOLD)) {
        /* 0x432fb0, then the tick ends: the building goes in the next
           tick, or when a death countdown that runs ends */
        building->state = BUILDING_STATE_DYING;
        building->flags |= BUILDING_SOLD;
        return true;
    }
    /* the age counts on the building's own phase, (tick ^ index) & 7 == 0 */
    if (((world->ticks ^ object->index) & 7) == 0 && building->age < 0xff) building->age++;
    if (building->flags & BUILDING_AGE_RESET) {
        building->age = 0;
        building->flags &= ~(uint32_t)BUILDING_AGE_RESET;
    }
    smoke(world, side, building, template);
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
        if (!building_attack_unit(world, side, object)) building->state = BUILDING_STATE_IDLE;
        break;
    case BUILDING_STATE_ATTACK_BUILDING:
        if (!building_attack_building(world, side, object)) building->state = BUILDING_STATE_IDLE;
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
    /* 0x43e910: not while entered or dying; a sale already running starts
       over. The counter is the frame count of 0x70d5d8 (read with the
       template index) times 3 in a byte, minus 1; without frames (walls,
       concrete, the sietch) flag 8 removes the building at once, and
       only the animated sale deselects it. The local side hears SELL for
       anything but a wall. */
    Building *building = &object->as.building;
    if ((building->flags & BUILDING_BEING_ENTERED) || building->state == BUILDING_STATE_DYING) return;
    uint8_t counter = (uint8_t)(world->data->templates.building_buildup_frames[building->template_index] * 3);
    if (counter != 0) {
        building->flags |= BUILDING_SELL_ANIMATION;
        building->build_up_counter = (uint8_t)(counter - 1);
        building->owner_side = side->index;
        building->animation_start_tick = (int32_t)world->ticks;
        building->own_index = object->index;
        building->selected = 0;
    } else {
        building->flags |= BUILDING_REMOVE_NOW;
    }
    if (template_of(world, building)->kind != BUILDING_KIND_WALL) world_announce(world, side->index, MESSAGE_SELL);
}

bool building_capture(World *world, int victim_side, int new_side, uint16_t index)
{
    /* 0x4565f0 */
    Side *victim = &world->sides[victim_side];
    GameObject *old = side_object(victim, index);
    Building *old_building = &old->as.building;
    if (old_building->flags & (BUILDING_SELL_ANIMATION | BUILDING_REMOVE_NOW)) return false;
    const BuildingTemplate *template = template_of(world, old_building);
    int x = building_tile_x(old_building), y = building_tile_y(world, old_building);
    /* 0x435b90: the victim's count of the type and the cells go now */
    victim->buildings_of_type[template->type_id]--;
    release_cells(world, old);
    uint16_t copy = building_spawn(world, new_side, old_building->template_index, x, y, false, true, true);
    if (copy == NO_OBJECT) return false;
    /* the old record's first 0x7c bytes cover the new one: flags,
       counters, smoke, state, target, turret and animation carry over, so
       the captured building does not replay its build-up; its own index
       and owner are the new ones, the attacker is forgotten */
    Building *new_building = &side_object(&world->sides[new_side], copy)->as.building;
    *new_building = *old_building;
    new_building->own_index = copy;
    new_building->owner_side = (uint8_t)new_side;
    new_building->attacker_side = 0xff;
    new_building->attacker_index = NO_OBJECT;
    world_update_credits(world);    /* 0x456773: a drip step and the silo capacity of every side */
    if (template->kind == BUILDING_KIND_REFINERY || template->kind == BUILDING_KIND_SILO) {
        /* the spice share of a storage building: AddSpice for the captor,
           TakeCredits from the victim (refused as a whole when it cannot
           pay); the original divides by a capacity of 0 */
        uint32_t capacity = (uint32_t)victim->spice_capacity;
        uint32_t moved = capacity != 0 ? (uint32_t)victim->spice * 2000u / capacity : 0;
        credits_add_spice(&world->sides[new_side], (int32_t)moved);
        credits_take(victim, (int32_t)moved);
    }
    old_building->death_countdown = 1;
    old_building->state = BUILDING_STATE_DYING;
    old_building->flags |= BUILDING_SILENT_REMOVAL | BUILDING_CAPTURE_MARK;    /* 0x4567e2: 0x110000 */
    /* 0x4567eb: a primary loses that mark together with the busy flag; the
       repair and "being entered" marks go, the captured mark comes */
    uint32_t flags = new_building->flags;
    if (flags & BUILDING_PRIMARY) flags &= ~(uint32_t)(BUILDING_PRIMARY | BUILDING_FACTORY_BUSY);
    new_building->flags = (flags & ~(uint32_t)(BUILDING_REPAIR_ON | BUILDING_BEING_ENTERED)) | BUILDING_CAPTURED;
    /* 0x456807: the victim's harvesters unloading at a captured refinery
       change sides with it and stay docked at the new record */
    for (uint16_t i = side_first(victim, OBJECT_UNIT); i != NO_OBJECT;) {
        uint16_t next = side_object(victim, i)->next;
        Unit *unit = &side_object(victim, i)->as.unit;
        if (world->data->templates.units[unit->template_index].special_kind == KIND_HARVESTER
            && unit->state == UNIT_STATE_UNLOAD && unit->refinery_index == index) {
            victim->units_lost++;
            victim->units_lost_per_template[unit->template_index]++;
            uint16_t moved = unit_transfer_side(world, victim_side, i, new_side, true);
            if (moved != NO_OBJECT) side_object(&world->sides[new_side], moved)->as.unit.refinery_index = copy;
        }
        i = next;
    }
    /* SetState 2 (0x4568a9), refused only by a dying record */
    if (new_building->state != BUILDING_STATE_DYING) new_building->state = BUILDING_STATE_IDLE;
    return true;
}
