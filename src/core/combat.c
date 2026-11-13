/* Combat (engine-spec-v2 area 4): range tests, weapon choice, target
   search, firing, the attack decisions of units and buildings, damage,
   deaths and the removal of a side. Every function names the original
   address it reproduces; docs/coverage-v2/combat.md lists them all. */
#include "core/combat.h"
#include "core/transport.h"
#include "core/building.h"
#include "core/bullet.h"
#include "core/explosion.h"
#include "core/movement.h"
#include "core/production.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define NO_WEAPON 0xff
#define CLOAK_TRANSITION 22
#define STATE_SELF_DESTRUCT 31
#define STATE_THUMPER 32
#define OCCUPANCY_MASK 0x3e8u
#define INFANTRY_SLOT_MASK 0x3e0u
#define ARMOUR_CLASSES 12                  /* bytes per warhead row before its radius (0x789090) */

static const Templates *templates_of(const World *world)
{
    return &world->data->templates;
}

static const UnitTemplate *unit_template(const World *world, const Unit *unit)
{
    return &templates_of(world)->units[unit->template_index];
}

static const BuildingTemplate *building_template(const World *world, const Building *building)
{
    return &templates_of(world)->buildings[building->template_index];
}

static const BulletTemplate *bullet_template(const World *world, int type)
{
    return &templates_of(world)->bullets[type];
}

/* The object slot `index` of side `side` (GetSide 0x4a1250 + 0x30 +
   index * 0x94), whatever it holds. The original ends the program for a
   side of 8 or more and reads past the pool for a slot of 1000 or more;
   the port answers NULL for both. */
static GameObject *object_of(World *world, int side, uint16_t index)
{
    if (side < 0 || side >= SIDE_COUNT || index >= SIDE_POOL_SIZE) return NULL;
    return side_object(&world->sides[side], index);
}

/* A 16.16 position in pixels, rounded toward zero like the original's
   cdq / and 0xffff / add / sar 0x10. */
static int pixels_of(int32_t fixed)
{
    return fixed / 65536;
}

/* The warhead row of 0x789090 read at `armour`. Classes 12 and up fall
   into the radius bytes of the row in the original; the port answers 0
   for them and for warheads past the 30 rows (awaiting decision). */
static uint32_t warhead_percent(const World *world, int warhead, int armour)
{
    if (warhead < 0 || warhead >= 30 || armour < 0 || armour >= ARMOUR_CLASSES) return 0;
    return world->data->armour.percent[warhead][armour];
}

/* 0x47f3d0: range * range >= dx * dx + dy * dy. All five arguments are
   cut to their low 16 bits; the products and the compare are 32-bit and
   signed, so they wrap like the original's. */
bool combat_in_range(int x, int y, int tx, int ty, int range)
{
    int32_t dx = (int32_t)((uint32_t)x & 0xffff) - (int32_t)((uint32_t)tx & 0xffff);
    int32_t dy = (int32_t)((uint32_t)y & 0xffff) - (int32_t)((uint32_t)ty & 0xffff);
    uint32_t radius = (uint32_t)range & 0xffff;
    int32_t reach = (int32_t)(radius * radius);
    int32_t distance = (int32_t)((uint32_t)dx * (uint32_t)dx + (uint32_t)dy * (uint32_t)dy);
    return reach >= distance;
}

/* The range choice shared by CanUnitAttackTile (0x47f591..0x47f654) and
   CanBuildingAttackTile (0x47f456..0x47f53b): without a primary weapon
   the test fails; otherwise the larger range of both weapons, or with
   `only_anti_air` (a target with unit flag 0x40) only the weapons whose
   byte +0x14 is set, failing when neither has it. */
static bool weapon_test_range(const World *world, int primary, int secondary, bool only_anti_air, uint32_t *range)
{
    if (primary == NO_WEAPON) return false;
    uint8_t flag1 = bullet_template(world, primary)->anti_air;
    uint32_t range1 = (uint32_t)bullet_template(world, primary)->range;
    uint8_t flag2 = 0;
    uint32_t range2 = 0;
    if (secondary != NO_WEAPON) {
        flag2 = bullet_template(world, secondary)->anti_air;
        range2 = (uint32_t)bullet_template(world, secondary)->range;
    }
    if (!only_anti_air) {
        *range = range1 > range2 ? range1 : range2;
        return true;
    }
    if (flag1 == 0) {
        if (flag2 == 0) return false;
        *range = range2;
        return true;
    }
    *range = (flag2 != 0 && range2 > range1) ? range2 : range1;
    return true;
}

/* The aim point of a building: the centre of its top-left cell,
   x / 0x10000 + 16 and y / 0x10000 - template +0x86 + 16 (0x47e377,
   0x47eae6, 0x47f456). */
static void building_aim_point(const World *world, const Building *building, int *x, int *y)
{
    *x = pixels_of(building->x) + 16;
    *y = pixels_of(building->y) - building_template(world, building)->height_px + 16;
}

bool unit_can_attack_tile(World *world, const GameObject *object, int tile_x, int tile_y, bool air_target)
{
    /* 0x47f550: from the centre of the unit's blockFrom cell (+0x4a) to
       the centre of the target cell, which arrives as a byte; the
       'unit->pos.steps not zero' check (0x47f569) ends the original through
       0x412d70; the port goes on (docs/KNOWN-DIFFERENCES.md) */
    const Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    uint32_t range;
    if (!weapon_test_range(world, template->primary_weapon, template->secondary_weapon, air_target, &range)) return false;
    int target_x = (uint8_t)tile_x * TILE_PIXELS + 16, target_y = (uint8_t)tile_y * TILE_PIXELS + 16;
    return combat_in_range(unit->tile_x * TILE_PIXELS + 16, unit->tile_y * TILE_PIXELS + 16, target_x, target_y,
                           (int)(range & 0xffff));
}

bool building_can_attack_tile(World *world, const GameObject *object, int tile_x, int tile_y, bool air_target)
{
    /* 0x47f420 (transcribed with area 3): the building's aim point to the
       centre of the target cell, which arrives as a byte */
    const Building *building = &object->as.building;
    const BuildingTemplate *template = building_template(world, building);
    uint32_t range;
    if (!weapon_test_range(world, template->primary_weapon, template->secondary_weapon, air_target, &range)) return false;
    int x, y;
    building_aim_point(world, building, &x, &y);
    return combat_in_range(x, y, (uint8_t)tile_x * TILE_PIXELS + 16, (uint8_t)tile_y * TILE_PIXELS + 16,
                           (int)(range & 0xffff));
}

/* Byte +0x34 of an object slot, which NewBestBullet reads as a
   building's template index for target kind 2 whatever the slot holds:
   the template of a building, the low byte of a unit's x (+0x34), of a
   bullet's vertical speed (+0x34) or of an explosion's y velocity
   (+0x34). The port keeps no stale contents for a free slot and answers
   0 there. */
static int slot_byte_34(const GameObject *record)
{
    switch (record->kind) {
    case OBJECT_BUILDING: return record->as.building.template_index;
    case OBJECT_UNIT: return (uint8_t)(uint32_t)record->as.unit.x;
    case OBJECT_BULLET: return (uint8_t)(uint32_t)record->as.bullet.vertical_velocity;
    case OBJECT_EXPLOSION: return (uint8_t)(uint32_t)record->as.explosion.velocity_y;
    default: return 0;
    }
}

int combat_best_bullet(World *world, int primary, int secondary, uint32_t distance_squared, int target_side,
                       uint16_t target_index, ObjectKind target_kind)
{
    const Templates *templates = templates_of(world);
    /* 0x486c50. "no primary weapon" ends the original through 0x412d70
       (0x486c73); the code after it would read the bullet record before
       the table (-1). The port answers the secondary (awaiting decision,
       docs/KNOWN-DIFFERENCES.md). */
    if (primary == NO_WEAPON) return secondary;
    int armour = 0;
    bool air = false;
    GameObject *target = target_index != NO_OBJECT ? object_of(world, target_side, target_index) : NULL;
    if (target != NULL && target_kind == OBJECT_UNIT) {
        /* the slot is read as a unit: template +0x2 and flag 0x40; the
           callers only pass kind 1 with a slot that holds a unit */
        if (target->kind == OBJECT_UNIT) {
            armour = unit_template(world, &target->as.unit)->armour_class;
            air = (target->as.unit.flags & UNIT_AIR) != 0;
        }
    } else if (target != NULL && target_kind == OBJECT_BUILDING) {
        /* the slot is read as a building (byte +0x34, template +0x5);
           a template index past the 100 templates reads other memory in
           the original, the port takes armour 0 (awaiting decision) */
        int template_index = slot_byte_34(target);
        if (template_index < MAX_BUILDING_TEMPLATES) armour = templates->buildings[template_index].armour_class;
    }
    if (air) {
        if (bullet_template(world, primary)->anti_air) return primary;
        if ((int8_t)secondary >= 0 && bullet_template(world, secondary)->anti_air) return secondary;
        return primary;    /* "Trying to shoot air unit with no AA weapon" */
    }
    if (secondary == NO_WEAPON) return primary;
    const BulletTemplate *first = bullet_template(world, primary), *second = bullet_template(world, secondary);
    uint32_t range1 = (uint32_t)first->range, range2 = (uint32_t)second->range;
    uint32_t value1 = warhead_percent(world, first->warhead, armour) * (uint32_t)first->damage;
    uint32_t value2 = warhead_percent(world, second->warhead, armour) * (uint32_t)second->damage;
    if (range1 < range2) {
        if (range1 * range1 < distance_squared) return secondary;    /* the primary does not reach */
        return value1 <= value2 ? secondary : primary;
    }
    /* 0x486dfe: equal ranges come here, so out of range the primary wins */
    if (range2 * range2 < distance_squared) return primary;
    return value1 <= value2 ? secondary : primary;
}

/* ---- target search ---- */

/* The kinds UnitOnTile never answers for a vehicle cell: carryalls,
   frigates, ornithopters, the Death Hand and sandworms (0x4a1f4b). */
static bool is_vehicle_cell_occupant(const UnitTemplate *template)
{
    int kind = template->special_kind;
    return !template->infantry && kind != KIND_CARRYALL && kind != KIND_FRIGATE && kind != KIND_ORNITHOPTER
        && kind != KIND_DEATH_HAND && kind != KIND_SANDWORM;
}

/* On the probed tile: its current tile, or its next tile while that one
   is reserved (bit 28). */
static bool stands_on(const Unit *unit, int x, int y)
{
    if (unit->tile_x == x && unit->tile_y == y) return true;
    return (unit->flags & UNIT_BLOCK_TO_MARKED) && unit->next_tile_x == x && unit->next_tile_y == y;
}

GameObject *combat_unit_on_tile(World *world, int px, int py, bool skip_hidden, int *out_side)
{
    unsigned x = ((unsigned)px >> 5) & 0xff, y = ((unsigned)py >> 5) & 0xff;
    if (x > 127) x = 127;
    if (y > 127) y = 127;
    *out_side = NO_SIDE;
    /* the original's 128 x 128 cell array is zero outside the map, which
       takes the "none" exit below */
    if (!map_contains(&world->map, (int)x, (int)y)) return NULL;
    uint32_t flags = map_cell(&world->map, (int)x, (int)y)->flags;
    int side_index = (int)(flags & CELL_OCCUPANT_SIDE_MASK);
    if (!(flags & 0x3f8u)) return NULL;
    Side *owner = &world->sides[side_index];
    /* 0x4a1ec5: the cell's side is written before the search; the "none"
       exits (0x4a2091) and a vehicle search without a match put 0xff
       back, the other misses keep it */
    *out_side = side_index;
    const uint32_t gone = UNIT_CONSUMED | UNIT_CARRIED | UNIT_AIR;
    if (flags & CELL_VEHICLE_OR_BUILDING) {
        for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
            GameObject *object = side_object(owner, i);
            const Unit *unit = &object->as.unit;
            if (!stands_on(unit, (int)x, (int)y) || !is_vehicle_cell_occupant(unit_template(world, unit))
                || (unit->flags & gone)) continue;
            if (skip_hidden && (unit->flags & UNIT_HIDDEN)) return NULL;    /* 0x4a1f82: the side stays */
            return object;
        }
        *out_side = NO_SIDE;
        return NULL;
    }
    if (!(flags & INFANTRY_SLOT_MASK)) {
        *out_side = NO_SIDE;
        return NULL;
    }
    /* infantry cells answer the soldier nearest to the probe point by
       Manhattan pixel distance, the first one on a tie (0x4a1fa8) */
    GameObject *nearest = NULL;
    unsigned best = 0x800;
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
        GameObject *object = side_object(owner, i);
        const Unit *unit = &object->as.unit;
        if (!unit_template(world, unit)->infantry || (skip_hidden && (unit->flags & UNIT_HIDDEN))) continue;
        if (!stands_on(unit, (int)x, (int)y) || (unit->flags & gone)) continue;
        unsigned distance = (unsigned)(abs(unit->y / 65536 - py) + abs(unit->x / 65536 - px));
        if (distance >= best) continue;
        best = distance;
        nearest = object;
    }
    return nearest;    /* 0x4a2072: no match keeps the cell's side */
}

/* The square spiral of the target searches (direction tables 0x4e710c,
   0x4e7110, leg growth 0x4e7114): legs of 1, 1, 2, 2, 3, 3 ... cells,
   west, south, east, north, until the leg length reaches
   (2 * range) / 32 + 2. EnemyUnitInRange (0x4a15ca) steps before it
   tests, so its start cell is never examined; EnemyBuildingInRange
   (0x4a1c77) tests before it steps, so it examines the start cell and
   not the last cell reached. The cells are bytes: a step west of column
   0 wraps to 255 and so lies off the map. The visitor returns true to
   stop. */
typedef bool (*SpiralVisitor)(World *world, int x, int y, void *context);

static bool spiral_search(World *world, int centre_x, int centre_y, uint32_t range, bool start_cell_first,
                          SpiralVisitor visit, void *context)
{
    static const int8_t DX[4] = {-1, 0, 1, 0};
    static const int8_t DY[4] = {0, 1, 0, -1};
    static const int8_t LEG_GROWTH[4] = {0, 1, 0, 1};
    int limit = (int)(range * 2) / 32 + 2;
    if (limit <= 1) return false;
    uint8_t x = (uint8_t)centre_x, y = (uint8_t)centre_y;
    int leg = 1, left = 1, direction = 0;
    do {
        if (start_cell_first && x < world->map.width && y < world->map.height && visit(world, x, y, context)) return true;
        x = (uint8_t)(x + DX[direction]);
        y = (uint8_t)(y + DY[direction]);
        if (--left == 0) {
            leg += LEG_GROWTH[direction];
            left = leg;
            direction = (direction + 1) & 3;
        }
        if (!start_cell_first && x < world->map.width && y < world->map.height && visit(world, x, y, context)) return true;
    } while (leg < limit);
    return false;
}

typedef struct UnitSearch {
    int side;
    int x, y;
    uint32_t range;
    bool class_only;
    TargetSearch *out;
} UnitSearch;

static bool found_unit(UnitSearch *search, const Unit *unit, uint16_t index, int side)
{
    search->out->x = unit->x / 65536;
    search->out->y = unit->y / 65536;
    search->out->index = index;
    search->out->side = (uint8_t)side;
    search->out->kind = OBJECT_UNIT;
    return true;
}

/* The ground pass (0x4a161c..0x4a16e5): an occupied cell of a hostile
   side whose UnitOnTile answer (probed at the cell centre, cloaked units
   skipped) is not dying and lies in range. */
static bool visit_ground_unit(World *world, int x, int y, void *context)
{
    UnitSearch *search = context;
    const MapCell *cell = map_cell(&world->map, x, y);
    if (!(cell->flags & OCCUPANCY_MASK)) return false;
    int occupant = (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK);
    if (world->diplomacy[search->side][occupant] != 1) return false;
    int px = x * TILE_PIXELS + 16, py = y * TILE_PIXELS + 16;
    int found_side;
    GameObject *object = combat_unit_on_tile(world, px, py, true, &found_side);
    if (object == NULL || object->as.unit.state == UNIT_STATE_DYING) return false;
    if (!combat_in_range(search->x, search->y, px, py, (int)(search->range & 0xffff))) return false;
    return found_unit(search, &object->as.unit, object->index, found_side);
}

/* The air pass (0x4a182c..0x4a18f6): a cell with the aircraft bit 23, an
   aircraft of a hostile side other than the frigate on it or heading for
   it (current or next tile on each axis), in range. */
static bool visit_air_unit(World *world, int x, int y, void *context)
{
    UnitSearch *search = context;
    const MapCell *cell = map_cell(&world->map, x, y);
    if (!(cell->flags & CELL_AIRCRAFT)) return false;
    int frigate = templates_of(world)->special_ids[14];
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (world->diplomacy[search->side][s] != 1) continue;
        Side *owner = &world->sides[s];
        for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
            const Unit *unit = &side_object(owner, i)->as.unit;
            if (!(unit->flags & UNIT_AIR) || unit->template_index == frigate) continue;
            if (!((unit->next_tile_x == x || unit->tile_x == x) && (unit->tile_y == y || unit->next_tile_y == y))) continue;
            if (!combat_in_range(search->x, search->y, x * TILE_PIXELS + 16, y * TILE_PIXELS + 16,
                                 (int)(search->range & 0xffff))) continue;
            return found_unit(search, unit, i, s);
        }
    }
    return false;
}

/* The sandworm pass (0x4a1a3e..0x4a1aee): a cell with the worm bit 24
   and a hunting (state 27), surfaced worm of any side standing on it,
   in range. The diplomacy is not consulted. */
static bool visit_sandworm(World *world, int x, int y, void *context)
{
    UnitSearch *search = context;
    if (!(map_cell(&world->map, x, y)->flags & CELL_SANDWORM)) return false;
    for (int s = 0; s < SIDE_COUNT; s++) {
        Side *owner = &world->sides[s];
        for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
            const Unit *unit = &side_object(owner, i)->as.unit;
            if (unit->state != UNIT_STATE_WORM_HUNT || (unit->flags & UNIT_HIDDEN)) continue;
            if (unit->tile_x != x || unit->tile_y != y) continue;
            if (!combat_in_range(search->x, search->y, x * TILE_PIXELS + 16, y * TILE_PIXELS + 16,
                                 (int)(search->range & 0xffff))) continue;
            return found_unit(search, unit, i, s);
        }
    }
    return false;
}

static uint32_t weapon_range(const World *world, int weapon)
{
    return weapon == NO_WEAPON ? 0 : (uint32_t)bullet_template(world, weapon)->range;
}

static bool weapon_anti_air(const World *world, int weapon)
{
    return weapon != NO_WEAPON && bullet_template(world, weapon)->anti_air != 0;
}

/* The air pass range (0x4a171d..0x4a17a5): both weapons anti-air, the
   larger range; only the primary, its range; only the secondary, the
   ground search range (the larger of both) is kept. False when neither
   weapon reaches aircraft. */
static bool air_search_range(const World *world, int primary, int secondary, uint32_t ground_range, uint32_t *range)
{
    bool aa1 = weapon_anti_air(world, primary), aa2 = weapon_anti_air(world, secondary);
    if (!aa1 && !aa2) return false;
    if (aa1 && aa2) {
        uint32_t r1 = weapon_range(world, primary), r2 = weapon_range(world, secondary);
        *range = r1 > r2 ? r1 : r2;
    } else {
        *range = aa1 ? weapon_range(world, primary) : ground_range;
    }
    return true;
}

bool combat_find_enemy_unit(World *world, int side, int x, int y, int range, int primary, int secondary,
                            bool include_air, TargetSearch *out)
{
    out->index = NO_OBJECT;
    /* "Primary bullet invalid" ends the original through 0x412d70
       (0x4a1513); the port stops (docs/KNOWN-DIFFERENCES.md) */
    if (primary == NO_WEAPON && range == 0) return false;
    uint32_t r1 = weapon_range(world, primary), r2 = weapon_range(world, secondary);
    uint32_t ground_range = range != 0 ? (uint32_t)range : (r1 > r2 ? r1 : r2);
    UnitSearch search = {side, x, y, ground_range, false, out};
    int centre_x = x / TILE_PIXELS, centre_y = y / TILE_PIXELS;
    if (spiral_search(world, centre_x, centre_y, ground_range, false, visit_ground_unit, &search)) return true;
    /* the air and sandworm passes run only without an explicit range
       (0x4a1709); every caller without one sets both switches */
    if (range != 0 || !include_air) return false;
    if (air_search_range(world, primary, secondary, ground_range, &search.range)
        && spiral_search(world, centre_x, centre_y, search.range, false, visit_air_unit, &search)) {
        return true;
    }
    search.range = r1 > r2 ? r1 : r2;
    return spiral_search(world, centre_x, centre_y, search.range, false, visit_sandworm, &search);
}

/* EnemyBuildingInRange's cell test (0x4a1c77..0x4a1d49): a building cell
   of a hostile side whose building (BuildingOnCell 0x4a2240) is not of
   class 0xe (walls), is of class 0x10 (turrets) when the search asks for
   that class only, and lies in range. A dying building still counts. */
static bool visit_building(World *world, int x, int y, void *context)
{
    UnitSearch *search = context;
    const MapCell *cell = map_cell(&world->map, x, y);
    if (!(cell->flags & CELL_BUILDING)) return false;
    int occupant = (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK);
    if (world->diplomacy[search->side][occupant] != 1) return false;
    int owner;
    GameObject *object = building_on_cell(world, x, y, &owner);
    if (object == NULL) return false;
    int kind = building_template(world, &object->as.building)->kind;
    if (kind == BUILDING_KIND_WALL || (search->class_only && kind != BUILDING_KIND_TURRET)) return false;
    int px = x * TILE_PIXELS + 16, py = y * TILE_PIXELS + 16;
    if (!combat_in_range(search->x, search->y, px, py, (int)(search->range & 0xffff))) return false;
    search->out->x = px & 0xffff;
    search->out->y = py & 0xffff;
    search->out->index = object->index;
    search->out->side = (uint8_t)owner;
    search->out->kind = OBJECT_BUILDING;
    return true;
}

bool combat_find_enemy_building(World *world, int side, int x, int y, int primary, int secondary, bool class_only,
                                TargetSearch *out)
{
    /* 0x4a1bd0: always the larger range of both weapons. Without a
       primary the original reads the range of bullet -1; the port stops */
    out->index = NO_OBJECT;
    out->side = 0;
    if (primary == NO_WEAPON) return false;
    uint32_t r1 = weapon_range(world, primary), r2 = weapon_range(world, secondary);
    UnitSearch search = {side, x, y, r2 > r1 ? r2 : r1, class_only, out};
    return spiral_search(world, x / TILE_PIXELS, y / TILE_PIXELS, search.range, true, visit_building, &search);
}

bool combat_building_cell_near(const World *world, const Building *building, int px, int py, int *out_x, int *out_y)
{
    /* 0x4a13e0: the footprint from the building's top-left cell, the
       point's cell by an unsigned shift, row by row, the first cell
       within one cell (Chebyshev) of the point's cell */
    const BuildingTemplate *template = building_template(world, building);
    int left = pixels_of(building->x) / TILE_PIXELS;
    int top = (pixels_of(building->y) - template->height_px) / TILE_PIXELS;
    int16_t cell_x = (int16_t)((uint32_t)px >> 5), cell_y = (int16_t)((uint32_t)py >> 5);
    uint32_t bit = 1;
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++, bit <<= 1) {
            if (!(template->solid_mask & bit)) continue;
            if (abs(cell_x - column - (int16_t)left) > 1 || abs(cell_y - row - (int16_t)top) > 1) continue;
            *out_x = (int16_t)left + column;
            *out_y = (int16_t)top + row;
            return true;
        }
    }
    return false;
}

void combat_nearest_building_cell(const World *world, const Building *building, int from_x, int from_y, int *out_x,
                                  int *out_y)
{
    /* 0x47f670: the outputs are written only when a cell is found */
    const BuildingTemplate *template = building_template(world, building);
    int left = (pixels_of(building->x) + 16) / TILE_PIXELS;
    int top = (pixels_of(building->y) - template->height_px + 16) / TILE_PIXELS;
    uint32_t best = 0;
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            if (!(template->solid_mask & (1u << (row * 4 + column)))) continue;
            uint32_t dx = (uint32_t)(left + column - from_x), dy = (uint32_t)(top + row - from_y);
            uint32_t distance = dx * dx + dy * dy;
            /* 0x47f72c: while the best is 0 every later cell wins */
            if (distance >= best && best != 0) continue;
            best = distance;
            *out_x = left + column;
            *out_y = top + row;
        }
    }
}

bool unit_can_attack_building(World *world, const GameObject *object, const Building *building, int *out_x, int *out_y)
{
    /* 0x47f830: the footprint cell nearest the cell under the unit's
       pixel position (signed / 0x10000, then an unsigned shift), then the
       ground range test on it */
    const Unit *unit = &object->as.unit;
    int cell_x = 0, cell_y = 0;
    combat_nearest_building_cell(world, building, (int)((uint32_t)pixels_of(unit->x) >> 5),
                                 (int)((uint32_t)pixels_of(unit->y) >> 5), &cell_x, &cell_y);
    *out_x = cell_x;
    *out_y = cell_y;
    return unit_can_attack_tile(world, object, cell_x, cell_y, false);
}

bool building_can_attack_building(World *world, const GameObject *object, const Building *target, int *out_x,
                                  int *out_y)
{
    /* 0x47f770 (transcribed with area 3): the target's footprint cell
       nearest the attacker's own cell; the outputs are whole dwords */
    int x, y;
    building_aim_point(world, &object->as.building, &x, &y);
    int cell_x = 0, cell_y = 0;
    combat_nearest_building_cell(world, target, x / TILE_PIXELS, y / TILE_PIXELS, &cell_x, &cell_y);
    *out_x = cell_x;
    *out_y = cell_y;
    return building_can_attack_tile(world, object, cell_x, cell_y, false);
}

#define SPECIAL_ID_WHITEN 58             /* 0x6cec52: EX_WHITEN1 */
#define SPECIAL_ID_SARDAUKAR_DEATH 24    /* 0x6cec30: the SARDDEATH bullet */
#define SPECIAL_ID_QUIET_BULLET 50       /* 0x6cec4a: a bullet that makes no enemies and no attacker record */

/* ---- firing ---- */

/* The distance part of both shots (0x47e0d1..0x47e157, 0x47e46a..0x47e4d8):
   the squared distance from the low 16 bits of the origin is read as an
   unsigned 32-bit value, its square root truncated; NewBestBullet gets
   the square of its low 16 bits and the scatter is (dist / 32) * 4 on
   16 bits. */
static uint32_t shot_distance(int origin_x, int origin_y, int target_x, int target_y)
{
    int32_t dx = (origin_x & 0xffff) - target_x, dy = (origin_y & 0xffff) - target_y;
    uint32_t squared = (uint32_t)dx * (uint32_t)dx + (uint32_t)dy * (uint32_t)dy;
    return (uint32_t)sqrt((double)squared);
}

static uint16_t shot_spread(uint32_t distance)
{
    return (uint16_t)(((uint16_t)distance >> 5) << 2);
}

/* The scatter of both shots: one unsigned draw per axis, x first,
   rand % (2 * spread) - spread. */
static void scatter(World *world, uint16_t spread, int *target_x, int *target_y)
{
    if (spread == 0) return;
    uint32_t width = (uint32_t)spread * 2;
    *target_x = (int)((uint32_t)*target_x + (rng_next(&world->rng) % width - spread));
    *target_y = (int)((uint32_t)*target_y + (rng_next(&world->rng) % width - spread));
}

/* The local side is shot at: the shooter's cell is uncovered (cell +0x8
   cleared) and the shroud edges of the rectangle (x - 2, y - 2) ..
   (x + 2, y + 2), right and bottom exclusive, are worked out again by
   0x4349d0, which also copies the radar pixel of every cell it leaves
   uncovered (0x47e1e3, 0x47e644). */
static void reveal_shooter(World *world, int cell_x, int cell_y)
{
    if (!map_contains(&world->map, cell_x, cell_y)) return;
    MapCell *cell = map_cell(&world->map, cell_x, cell_y);
    if (cell->shroud & 0xf) radar_set_pixel(&world->radar, &world->map, cell_x, cell_y);
    cell->shroud = 0;
    shroud_recompute_edges(&world->map, cell_x - 2, cell_y - 2, cell_x + 1, cell_y + 1, &world->radar);
}

/* The bullet of a shot: homing on the target slot only for target kind 1
   (0x47e252, 0x47e6be). */
static void add_shot_bullet(World *world, int side_index, int bullet, uint16_t firer_index, int x, int y,
                            int target_x, int target_y, uint16_t target_index, int target_side, ObjectKind target_kind)
{
    if (target_kind == OBJECT_UNIT) {
        bullet_spawn(world, side_index, bullet, 0, firer_index, x, y, target_x, target_y, target_index, target_side);
    } else {
        bullet_spawn(world, side_index, bullet, 0, firer_index, x, y, target_x, target_y, NO_OBJECT, NO_SIDE);
    }
}

/* A muzzle explosion whose frame byte (+0x1) receives the facing it
   fires along. The allocator 0x43e820 keeps the low 16 bits of each
   pixel coordinate. */
static void spawn_muzzle(World *world, int side_index, int type, int x, int y, int facing)
{
    uint16_t flash = explosion_spawn(world, side_index, type, (int32_t)((uint32_t)(uint16_t)x << 16),
                                     (int32_t)((uint32_t)(uint16_t)y << 16), 0, 0, 0, 0, 0);
    if (flash != NO_OBJECT) side_object(&world->sides[side_index], flash)->as.explosion.frame = (uint8_t)facing;
}

void unit_shoot(World *world, Side *side, GameObject *object, int target_x, int target_y, uint16_t target_index,
                int target_side, ObjectKind target_kind)
{
    /* ShootTarget (0x47deb0). 'Unit %s told to shoot' (no primary) and
       'enemyIndex > kMaxUnitsPerSide' end the original through 0x412d70
       (0x47df0f, 0x47df2a); the port goes on (docs/KNOWN-DIFFERENCES.md). */
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    int x = pixels_of(unit->x), y = pixels_of(unit->y);
    if ((x & 0xffff) == target_x && (y & 0xffff) == target_y) return;    /* 0x47df32 */
    int wanted = facing_towards(x & 0xffff, y & 0xffff, target_x, target_y);
    bool turret = template->has_turret != 0;
    int current = turret ? unit->turret_facing : unit->facing;
    if (current != wanted) {
        /* 0x47e2dd: one step of the turret, and of the body too while the
           turret is locked (flag 0x8000); without a turret the body */
        if (turret) {
            unit_turn_turret(world, unit, wanted);
            if (!(unit->flags & UNIT_TURRET_LOCKED)) return;
            unit->body_turn_countdown = 0;
        }
        unit_turn_body(world, unit, wanted);
        return;
    }
    if (unit_is_hidden(unit)) {
        /* 0x47df9e: a hidden or still fading unit does not fire; it starts
           to decloak (0x487800, only once no transition runs) */
        unit_decloak(unit);
        return;
    }
    /* 0x47dfbb: without a turret image (+0x18 == -1) the flash and the
       muzzle follow the body facing, else the turret facing; the flash
       sits at the unit's centre */
    int facing = template->turret_element == -1 ? unit->facing : unit->turret_facing;
    if (template->muzzle_explosion != 0xff) spawn_muzzle(world, side->index, template->muzzle_explosion, x, y, facing);
    /* 0x47e086: the bullet starts at entry facing * 512 + column * 32 of
       the offset tables, column template +0x37 */
    uint32_t entry = (uint32_t)facing * TRIG_RADIUS_COUNT + (uint32_t)template->muzzle_distance * 32;
    x += trig_entry(&world->trig, false, entry) / 65536;
    y += -(trig_entry(&world->trig, true, entry) / 65536);
    uint32_t distance = shot_distance(x, y, target_x, target_y);
    int bullet = combat_best_bullet(world, template->primary_weapon, template->secondary_weapon,
                                    (distance & 0xffff) * (distance & 0xffff), target_side, target_index, target_kind);
    /* "NewBestBullet failed to find weapon" ends the original through
       0x412d70 (0x47e14f). The port does not fire (awaiting decision,
       docs/KNOWN-DIFFERENCES.md). */
    if ((int8_t)bullet < 0) return;
    unit->ticks_since_shot = 0;
    int aim_x = target_x, aim_y = target_y;
    scatter(world, shot_spread(distance), &aim_x, &aim_y);
    world_sound_at(world, bullet_template(world, bullet)->fire_sound, (int)((uint32_t)x >> 5), (int)((uint32_t)y >> 5));
    if (target_side == world->local_side) reveal_shooter(world, unit->next_tile_x, unit->next_tile_y);
    add_shot_bullet(world, side->index, bullet, object->index, x, y, aim_x, aim_y, target_index, target_side, target_kind);
    unit->flags |= UNIT_FIRED;
    unit->reload_countdown = template->rate_of_fire;
    if (template->infantry) unit_set_animation(world, unit, ANIMATION_FIRE);
}

/* TurnBuildingTurret (0x47c300): one step of +0x21 toward `wanted`, the
   shorter way round (an unsigned byte compare picks the direction), then
   the turn delay +0x36 from template +0x6; while the delay runs it only
   counts down. */
static void building_turn_turret(Building *building, const BuildingTemplate *template, int wanted)
{
    int current = building->turret_facing;
    if (current == wanted) return;
    if (building->turret_turn_countdown != 0) {
        building->turret_turn_countdown--;
        return;
    }
    int step;
    if (abs(current - wanted) < 16) step = current > wanted ? current + 0x1f : current + 0x21;
    else step = current > wanted ? current + 0x21 : current + 0x1f;
    building->turret_facing = (uint8_t)(step % 32);
    building->turret_turn_countdown = template->turret_turn_delay;
}

/* The uncropped width of the turret frame the building shows for its
   facing (template +0x64 by facing into the frame table of image +0x18;
   TImage byte +0x1a, 0x47e5a8), halved; 0 when the port has no such
   frame. */
static int turret_half_width(const World *world, const Building *building, const BuildingTemplate *template)
{
    int turret = template->turret_element;
    if (turret < 0 || turret >= MAX_GRAPHICS_ELEMENTS) return 0;
    int frame = template->turret_facing_frame[building->turret_facing & 31];
    int sprite = world->data->sprite_index.building_frame[turret][frame < BUILDING_FRAMES ? frame : 0];
    if (sprite < 0 || (size_t)sprite >= world->data->sprites.count) return 0;
    return world->data->sprites.images[sprite].full_width >> 1;
}

void building_shoot(World *world, Side *side, GameObject *object, int target_x, int target_y, uint16_t target_index,
                    int target_side, ObjectKind target_kind)
{
    /* BuildingShootTarget (0x47e330) */
    Building *building = &object->as.building;
    const BuildingTemplate *template = building_template(world, building);
    int x, y;
    building_aim_point(world, building, &x, &y);
    int wanted = facing_towards(x & 0xffff, y & 0xffff, target_x, target_y);
    if (!template->is_turret) return;                                     /* template +0xf */
    if ((uint32_t)side->power_ratio < 100 && template->needs_power) return;   /* 0x47e40b */
    if (building->turret_facing != wanted) {
        building_turn_turret(building, template, wanted);
        return;
    }
    uint32_t distance = shot_distance(x, y, target_x, target_y);
    /* NewBestBullet gets the building's own target (+0x3c, +0x2c) as
       kind 2 whatever it is (0x47e4b6): a unit target counts by the
       building template its low x byte names, and anti-air does not
       count (kept as original, docs/KNOWN-DIFFERENCES.md) */
    int bullet = combat_best_bullet(world, template->primary_weapon, template->secondary_weapon,
                                    (distance & 0xffff) * (distance & 0xffff), building->target_side,
                                    building->target_index, OBJECT_BUILDING);
    if ((int8_t)bullet < 0) return;    /* "NewBestBullet failed to find weapon", see unit_shoot */
    int aim_x = target_x, aim_y = target_y;
    scatter(world, shot_spread(distance), &aim_x, &aim_y);
    if (template->muzzle_explosion != 0xff) {
        /* 0x47e539: the flash at (x0 + ex + w / 2, y0 + ey - w / 2) from the
           building's own position, w the turret frame's width */
        int half = turret_half_width(world, building, template);
        int x0 = pixels_of(building->x), y0 = pixels_of(building->y);
        spawn_muzzle(world, side->index, template->muzzle_explosion, template->exit_x + x0 + half,
                     template->exit_y + y0 - half, building->turret_facing);
    }
    int cell_x = (uint16_t)x >> 5, cell_y = (uint16_t)y >> 5;
    world_sound_at(world, bullet_template(world, bullet)->fire_sound, cell_x, cell_y);
    if (target_side == world->local_side) reveal_shooter(world, cell_x & 0xff, cell_y & 0xff);
    add_shot_bullet(world, side->index, bullet, object->index, x, y, aim_x, aim_y, target_index, target_side, target_kind);
    building->reload_countdown = template->rate_of_fire;
}

bool unit_guard_fire(World *world, Side *side, GameObject *object)
{
    /* UnitAutoTarget (0x47e760) */
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    if (unit->reload_countdown != 0) return true;
    if (template->primary_weapon == NO_WEAPON && template->secondary_weapon == NO_WEAPON) return false;
    if (unit->target_index != NO_OBJECT && unit->target_side != side->index) {
        /* 0x47e7a5: the kept target; a unit is shot while in ground range,
           a building only when it is of class 0x10, at its footprint cell
           nearest the unit's blockFrom cell */
        GameObject *target = object_of(world, unit->target_side, unit->target_index);
        if (target != NULL && target->kind == OBJECT_UNIT) {
            int fx = pixels_of(target->as.unit.x), fy = pixels_of(target->as.unit.y);
            if (unit_can_attack_tile(world, object, fx / TILE_PIXELS, fy / TILE_PIXELS, false)) {
                unit_shoot(world, side, object, fx, fy, unit->target_index, unit->target_side, OBJECT_UNIT);
                return true;
            }
        } else if (target != NULL && target->kind == OBJECT_BUILDING
                   && building_template(world, &target->as.building)->kind == BUILDING_KIND_TURRET) {
            int cell_x = 0, cell_y = 0;
            combat_nearest_building_cell(world, &target->as.building, unit->tile_x, unit->tile_y, &cell_x, &cell_y);
            if (unit_can_attack_tile(world, object, cell_x, cell_y, false)) {
                unit_shoot(world, side, object, cell_x * TILE_PIXELS + 16, cell_y * TILE_PIXELS + 16, unit->target_index,
                           unit->target_side, OBJECT_BUILDING);
                return true;
            }
        }
    }
    /* 0x47e8fd: search from the centre of the blockFrom cell */
    int x = unit->tile_x * TILE_PIXELS + 16, y = unit->tile_y * TILE_PIXELS + 16;
    TargetSearch found;
    if (combat_find_enemy_unit(world, side->index, x, y, 0, template->primary_weapon, template->secondary_weapon, true,
                               &found)) {
        unit->target_side = found.side;
        unit->target_index = found.index;
        GameObject *target = object_of(world, found.side, found.index);
        if (target == NULL || target->kind != OBJECT_UNIT) return true;
        /* a class-5 target (the sandworm) is not shot while UnitOnTile
           finds a unit at its point (0x47e9a8) */
        int occupant;
        if (unit_template(world, &target->as.unit)->special_kind == KIND_SANDWORM
            && combat_unit_on_tile(world, found.x, found.y, false, &occupant) != NULL) {
            return true;
        }
        unit_shoot(world, side, object, found.x, found.y, found.index, found.side, OBJECT_UNIT);
        return true;
    }
    /* 0x47e9f1: units look only for class-0x10 buildings */
    if (!combat_find_enemy_building(world, side->index, x, y, template->primary_weapon, template->secondary_weapon,
                                    true, &found)) {
        return false;
    }
    unit->target_side = found.side;
    unit->target_index = found.index;
    unit_shoot(world, side, object, found.x, found.y, found.index, found.side, OBJECT_BUILDING);
    return true;
}

bool combat_building_auto_target(World *world, Side *side, GameObject *object)
{
    /* BuildingAutoTarget (0x47ea70). A side the computer does not play
       (opponent record byte +0x1 clear) looks only for class-0x10
       buildings. */
    Building *building = &object->as.building;
    const BuildingTemplate *template = building_template(world, building);
    bool class_only = !world->opponents[side->index].active;
    if (building->reload_countdown != 0) return false;
    if (template->primary_weapon == NO_WEAPON && template->secondary_weapon == NO_WEAPON) return false;
    int x, y;
    building_aim_point(world, building, &x, &y);
    if (building->target_index != NO_OBJECT && building->target_side != side->index) {
        GameObject *target = object_of(world, building->target_side, building->target_index);
        if (target != NULL && target->kind == OBJECT_UNIT) {
            int fx = pixels_of(target->as.unit.x), fy = pixels_of(target->as.unit.y);
            if (building_can_attack_tile(world, object, fx / TILE_PIXELS, fy / TILE_PIXELS, false)) {
                building_shoot(world, side, object, fx, fy, building->target_index, building->target_side, OBJECT_UNIT);
                return true;
            }
        } else if (target != NULL && target->kind == OBJECT_BUILDING
                   && building_template(world, &target->as.building)->kind == BUILDING_KIND_TURRET) {
            int cell_x = 0, cell_y = 0;
            combat_nearest_building_cell(world, &target->as.building, x / TILE_PIXELS, y / TILE_PIXELS, &cell_x, &cell_y);
            if (building_can_attack_tile(world, object, cell_x, cell_y, false)) {
                building_shoot(world, side, object, cell_x * TILE_PIXELS + 16, cell_y * TILE_PIXELS + 16,
                               building->target_index, building->target_side, OBJECT_BUILDING);
                return true;
            }
        }
    }
    /* 0x47eca9: the shot comes before the new target is stored, so the
       shot's weapon choice still sees the old target (0x47edb2) */
    TargetSearch found;
    if (combat_find_enemy_unit(world, side->index, x, y, 0, template->primary_weapon, template->secondary_weapon, true,
                               &found)) {
        GameObject *target = object_of(world, found.side, found.index);
        if (target != NULL && target->kind == OBJECT_UNIT) {
            int occupant;
            if (unit_template(world, &target->as.unit)->special_kind == KIND_SANDWORM
                && combat_unit_on_tile(world, found.x, found.y, false, &occupant) != NULL) {
                return true;    /* the target is not stored either */
            }
            building_shoot(world, side, object, found.x, found.y, found.index, found.side, OBJECT_UNIT);
        }
        building->target_side = found.side;
        building->target_index = found.index;
        return true;
    }
    if (!combat_find_enemy_building(world, side->index, x, y, template->primary_weapon, template->secondary_weapon,
                                    class_only, &found)) {
        return false;
    }
    building_shoot(world, side, object, found.x, found.y, found.index, found.side, OBJECT_BUILDING);
    building->target_side = found.side;
    building->target_index = found.index;
    return true;
}

/* ---- attack decisions ---- */

/* The common "target gone" ending of AttackUnit and AttackBuilding
   (0x47ef88, 0x47f29c): a unit still stepping finishes its step. */
static bool attack_target_gone(World *world, Side *side, GameObject *object)
{
    if (object->as.unit.steps_left == 0) return false;
    move_unit(world, side, object);
    return true;
}

bool combat_unit_attack_unit(World *world, Side *side, GameObject *object)
{
    /* AttackUnit (0x47ede0). Its 'is waiting with To and From blocks
       different' and slot range messages are reports of 0x412d70, which
       ends the original; the port goes on (docs/KNOWN-DIFFERENCES.md). */
    Unit *unit = &object->as.unit;
    if (unit->target_index == NO_OBJECT) return attack_target_gone(world, side, object);
    GameObject *record = object_of(world, unit->target_side, unit->target_index);
    if (record == NULL || record->kind != OBJECT_UNIT) return attack_target_gone(world, side, object);
    const Unit *target = &record->as.unit;
    /* 0x47eeaf: a dying target, or one whose next cell lies off the map, is gone */
    if (target->state == UNIT_STATE_DYING || target->next_tile_x >= world->map.width
        || target->next_tile_y >= world->map.height) {
        return attack_target_gone(world, side, object);
    }
    /* the ground range to the target's blockFrom cell, aircraft or not */
    if (unit_can_attack_tile(world, object, target->tile_x, target->tile_y, false) && unit->steps_left == 0) {
        if (unit->reload_countdown != 0) return true;
        unit->destination_x = unit->tile_x;
        unit->destination_y = unit->tile_y;
        unit_shoot(world, side, object, pixels_of(target->x), pixels_of(target->y), unit->target_index,
                   unit->target_side, OBJECT_UNIT);
        return true;
    }
    /* 0x47ef64: head for the target's next cell */
    unit->destination_x = target->next_tile_x;
    unit->destination_y = target->next_tile_y;
    move_unit(world, side, object);
    return true;
}

/* 0x47f177..0x47f250: an engineer (class 3) or saboteur (class 4) next to
   the building goes in, unless the building is being entered, sold or
   removed (0x100000c), or is not one this class may enter (engineers
   need 0x400, saboteurs 0x200); then it only idles (state 2). Going in
   clears its cell bits (RemoveUnitTileData 0x435dd0, which leaves the
   unit's bit 28 set), heads for the cell, takes state 0x17,
   is used up, marks the building and drops its cloak (0x487800). */
static void enter_building(World *world, GameObject *object, Building *building, int kind, int cell_x, int cell_y)
{
    Unit *unit = &object->as.unit;
    uint32_t flags = building->flags;
    if ((flags & (BUILDING_SELL_ANIMATION | BUILDING_REMOVE_NOW | BUILDING_BEING_ENTERED))
        || (kind == KIND_ENGINEER && !(flags & BUILDING_CAPTURABLE)) || (kind == KIND_SABOTEUR && !(flags & BUILDING_REAL))) {
        unit_set_state(world, object, UNIT_STATE_IDLE);
        return;
    }
    unit_remove_tile_data(world, object);
    unit->destination_x = (uint8_t)cell_x;
    unit->destination_y = (uint8_t)cell_y;
    unit_set_state(world, object, UNIT_STATE_ENTER_BUILDING);
    unit->flags |= UNIT_CONSUMED;
    building->flags |= BUILDING_BEING_ENTERED;
    unit_decloak(unit);
}

bool combat_unit_attack_building(World *world, Side *side, GameObject *object)
{
    /* AttackBuilding (0x47eff0) */
    Unit *unit = &object->as.unit;
    if (unit->target_index == NO_OBJECT) return attack_target_gone(world, side, object);
    GameObject *record = object_of(world, unit->target_side, unit->target_index);
    if (record == NULL || record->kind != OBJECT_BUILDING || record->as.building.state == BUILDING_STATE_DYING) {
        return attack_target_gone(world, side, object);
    }
    Building *building = &record->as.building;
    int px = pixels_of(unit->x), py = pixels_of(unit->y);
    int kind = unit_template(world, unit)->special_kind;
    int cell_x = 0, cell_y = 0;
    if (kind != KIND_ENGINEER && kind != KIND_SABOTEUR) {
        if (unit_can_attack_building(world, object, building, &cell_x, &cell_y) && unit->steps_left == 0) {
            if (unit->reload_countdown != 0) return true;
            /* 0x47f125: the destination becomes the unit's blockTo cell */
            unit->destination_y = unit->next_tile_y;
            unit->destination_x = unit->next_tile_x;
            unit_shoot(world, side, object, cell_x * TILE_PIXELS + 16, cell_y * TILE_PIXELS + 16, unit->target_index,
                       unit->target_side, OBJECT_BUILDING);
            return true;
        }
    } else if (combat_building_cell_near(world, building, px, py, &cell_x, &cell_y) && unit->steps_left == 0) {
        enter_building(world, object, building, kind, cell_x, cell_y);
        return true;
    }
    /* 0x47f256: walk toward the footprint cell nearest the unit's pixel cell */
    combat_nearest_building_cell(world, building, (int)((uint32_t)px >> 5), (int)((uint32_t)py >> 5), &cell_x, &cell_y);
    unit->destination_x = (uint8_t)cell_x;
    unit->destination_y = (uint8_t)cell_y;
    move_unit(world, side, object);
    return true;
}

bool combat_building_attack_unit(World *world, Side *side, GameObject *object)
{
    /* BuildingAttackUnit (0x47f8b0): an aircraft target needs a weapon
       with byte +0x14 */
    Building *building = &object->as.building;
    if (building->target_index == NO_OBJECT) return false;
    GameObject *record = object_of(world, building->target_side, building->target_index);
    if (record == NULL || record->kind != OBJECT_UNIT || record->as.unit.state == UNIT_STATE_DYING) return false;
    const Unit *target = &record->as.unit;
    if (!building_can_attack_tile(world, object, target->tile_x, target->tile_y, (target->flags & UNIT_AIR) != 0)) {
        return false;
    }
    if (building->reload_countdown != 0) return true;
    building_shoot(world, side, object, pixels_of(target->x), pixels_of(target->y), building->target_index,
                   building->target_side, OBJECT_UNIT);
    return true;
}

bool combat_building_attack_building(World *world, Side *side, GameObject *object)
{
    /* BuildingAttackBuildingTarget (0x47f980). Out of range the original
       reports 'Building out of range - should never happen' through
       0x412d70, which ends the program (0x47fa53); the port holds fire
       and goes on (docs/KNOWN-DIFFERENCES.md, awaiting decision). */
    Building *building = &object->as.building;
    if (building->target_index == NO_OBJECT) return false;
    GameObject *record = object_of(world, building->target_side, building->target_index);
    if (record == NULL || record->kind != OBJECT_BUILDING || record->as.building.state == BUILDING_STATE_DYING) return false;
    int cell_x, cell_y;
    if (!building_can_attack_building(world, object, &record->as.building, &cell_x, &cell_y)) return true;
    if (building->reload_countdown != 0) return true;
    building_shoot(world, side, object, cell_x * TILE_PIXELS + 16, cell_y * TILE_PIXELS + 16, building->target_index,
                   building->target_side, OBJECT_BUILDING);
    return true;
}

void combat_remove_side_objects(World *world, int side_index)
{
    /* RemoveSideObjects (0x4575d0, order kind 0x31): every building not
       dying is destroyed with flag 1, every unit not dying and not of
       class 5 is killed; each next link is read before the call */
    Side *side = &world->sides[side_index];
    uint16_t next;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = next) {
        GameObject *object = side_object(side, i);
        next = object->next;
        if (object->as.building.state != BUILDING_STATE_DYING) building_destroy(world, side_index, i, true);
    }
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = next) {
        GameObject *object = side_object(side, i);
        next = object->next;
        if (object->as.unit.state != UNIT_STATE_DYING
            && unit_template(world, &object->as.unit)->special_kind != KIND_SANDWORM) {
            unit_kill(world, side_index, i);
        }
    }
    side->active = false;
}

/* ---- deaths ---- */

void combat_neutral_becomes_hostile(World *world, int victim_side, int attacker_side)
{
    /* 0x487ab0 (its callers test for a neutral pair first): both
       directions turn hostile, and when the local player is the attacker
       the "NeutralBecomeHostile<house>" text names the victim's house */
    if (world->diplomacy[victim_side][attacker_side] != 2) return;
    world->diplomacy[victim_side][attacker_side] = 1;
    world->diplomacy[attacker_side][victim_side] = 1;
    if (attacker_side != world->local_side) return;
    char key[32];
    snprintf(key, sizeof key, "NeutralBecomeHostile%d", (int)world->sides[victim_side].house);
    int text = uib_find_key(&world->data->text, key);
    if (text >= 0) world_announce_text(world, text);
}

/* The two explosions of KillUnit (0x4851a4..0x4852bf): EX_WHITEN1 on the
   ground, the death explosion's sound at the unit's tile, then the death
   explosion at the unit's height. Both drift with the unit's speed along
   its facing (entry facing * 512 + (speed << 5) >> 16 of the tables);
   only aircraft explosions keep moving (flag 0x1000). The positions are
   whole pixels: the allocator 0x43e820 shifts them left by 16. */
static void death_explosions(World *world, int side_index, const Unit *unit, int death, uint32_t moving)
{
    uint32_t entry = (((uint32_t)unit->step << 5) >> 16) + ((uint32_t)unit->facing << 9);
    int32_t velocity_x = trig_entry(&world->trig, false, entry);
    int32_t velocity_y = -trig_entry(&world->trig, true, entry);
    int x = pixels_of(unit->x), y = pixels_of(unit->y);
    int whiten = templates_of(world)->special_ids[SPECIAL_ID_WHITEN];
    explosion_spawn(world, side_index, whiten, x << 16, y << 16, 0, moving, 0, velocity_x, velocity_y);
    world_sound_at(world, templates_of(world)->explosions[death].sound, x / TILE_PIXELS, y / TILE_PIXELS);
    explosion_spawn(world, side_index, death, x << 16, y << 16, unit->altitude, moving, 0, velocity_x, velocity_y);
}

void unit_kill(World *world, int side_index, uint16_t index)
{
    Side *side = &world->sides[side_index];
    GameObject *object = side_object(side, index);
    if (object->kind != OBJECT_UNIT) return;    /* 0x4a12a0 found no unit */
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    /* 0x485066: an aircraft's explosions move on; a carried unit is
       consumed with its carrier */
    uint32_t moving = 0;
    if (unit->flags & UNIT_AIR) moving = EXPLOSION_MOVES;
    else if (unit->flags & UNIT_CARRIED) unit->flags |= UNIT_CONSUMED;
    if ((unit->flags & (UNIT_CARRIED | UNIT_AIR)) == (UNIT_CARRIED | UNIT_AIR) && template->special_kind == KIND_CARRYALL
        && unit->target_index != NO_OBJECT) {
        unit_kill(world, side_index, unit->target_index);    /* the cargo dies too */
    }
    if (template->infantry
        && (unit->animation_id < ANIMATION_DEATH_FIRST || unit->animation_id > ANIMATION_DEATH_LAST)) {
        unit_set_animation(world, unit, ANIMATION_DEATH_FIRST + (int)(rng_next(&world->rng) & 3));
    }
    if (template->special_kind == KIND_CARRYALL) {
        /* 0x485103: a unit this carryall was sent for gets its old state back */
        for (int r = 0; r < side->request_count; r++) {
            CarryallRequest *request = &side->requests[r];
            if (request->status != REQUEST_ASSIGNED || request->carrier != index) continue;
            if (request->unit != NO_OBJECT) unit_set_state(world, side_object(side, request->unit), request->saved_state);
            request->status = REQUEST_CANCELLED;
        }
    }
    int death = (int8_t)template->death_explosion;
    if (death >= 0 && unit->state != UNIT_STATE_DYING) death_explosions(world, side_index, unit, death, moving);
    if (template->infantry && unit->state != UNIT_STATE_ENTER_BUILDING) {
        /* one of the nine death cries */
        char cry[16];
        snprintf(cry, sizeof cry, "S_MANDYING%d", (int)(rng_next(&world->rng) % 9) + 1);
        int sound = uib_find_key(&world->data->samples, cry);
        if (sound >= 0) world_sound_at(world, sound, pixels_of(unit->x) / TILE_PIXELS, pixels_of(unit->y) / TILE_PIXELS);
    }
    unit->hit_points = 0;
    unit_set_state(world, object, UNIT_STATE_DYING);
    /* 0x48536e: Sardaukar and saboteurs damage their tile as they die
       (SARDDEATH), credited to their own side with no firer. The unit is
       already dying, so the blast cannot hit it again. */
    if (template->special_kind == KIND_SARDAUKAR || template->special_kind == KIND_SABOTEUR) {
        int blast = templates_of(world)->special_ids[SPECIAL_ID_SARDAUKAR_DEATH];
        if (blast != 0xff) {
            combat_damage_tiles(world, unit->tile_x * TILE_PIXELS, unit->tile_y * TILE_PIXELS, 0, blast, side_index,
                                NO_OBJECT);
        }
    }
}

/* ---- damage ---- */

/* ClosestBuildingTile (0x4853c0): the solid cell of the building nearest
   to the hit tile by Manhattan distance, the first one in row order on a
   tie. The building's top-left tile is its x and its bottom edge minus
   the template height, both divided toward zero. Every shipped building
   has a solid cell; with none the original warns and leaves the outputs
   unset, the port answers the top-left tile. */
static void closest_building_tile(const World *world, const Building *building, int tile_x, int tile_y, int *out_x,
                                  int *out_y)
{
    const BuildingTemplate *template = &templates_of(world)->buildings[building->template_index];
    int left = (building->x / 65536) / TILE_PIXELS;
    int top = (building->y / 65536 - template->height_px) / TILE_PIXELS;
    unsigned best = 0x800;
    *out_x = left;
    *out_y = top;
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            if (!(template->solid_mask & (1u << (row * 4 + column)))) continue;
            unsigned distance = (unsigned)(abs(left + column - tile_x) + abs(top + row - tile_y));
            if (distance >= best) continue;
            best = distance;
            *out_x = left + column;
            *out_y = top + row;
        }
    }
}

/* The splash rule of DamageTiles for one target (0x485729..0x4857c1 and
   0x485ad5..0x485b5d): with (dx, dy) from the target point to the hit,
   the target must pass |dx| < r and |dy| < r and then the Euclidean
   distance d < r; it takes trunc(base * (r - d) / r) with
   base = percent * damage / 100 (unsigned). The x87 runs at double
   precision under the MSVC start-up control word, so C doubles give the
   same values. Returns -1 when the target is out of reach. */
static int32_t splash_damage(int dx, int dy, int radius, uint32_t base)
{
    if ((unsigned)abs(dx) >= (unsigned)radius || (unsigned)abs(dy) >= (unsigned)radius) return -1;
    double distance = sqrt((double)(dx * dx) + (double)(dy * dy));
    if (!(distance < (double)radius)) return -1;
    return (int32_t)((double)base * (((double)radius - distance) / (double)radius));
}

/* percent[warhead][armour] * damage / 100, the unsigned multiply of
   0x48579e / 0x485b41. */
static uint32_t base_damage(const World *world, const BulletTemplate *bullet, int warhead, int armour_class)
{
    return (uint32_t)world->data->armour.percent[warhead][armour_class] * (uint32_t)bullet->damage / 100u;
}

static bool valid_side(int side)
{
    return side >= 0 && side < SIDE_COUNT;
}

/* The building part of DamageTiles (0x4857c6..0x4859fd). */
static void damage_building(World *world, int victim_side, GameObject *object, uint32_t damage, bool quiet,
                            int firer_side, uint16_t firer_index)
{
    Side *side = &world->sides[victim_side];
    Building *building = &object->as.building;
    const BuildingTemplate *template = &templates_of(world)->buildings[building->template_index];
    /* the owner byte +0x40, not the list the building is in, decides
       whether the firer is a stranger (0x4857c8) */
    if (building->owner_side != firer_side) {
        building->flags |= BUILDING_AGE_RESET;
        world_announce(world, victim_side, MESSAGE_UNDER_ATTACK);
    }
    bool neutral = valid_side(firer_side) && world->diplomacy[victim_side][firer_side] == 2;
    if (damage >= (uint32_t)building->hit_points && building->death_countdown == 0) {
        if (template->kind != BUILDING_KIND_WALL) world_announce(world, victim_side, MESSAGE_BUILDING_LOST);
        if (!quiet) {
            if (neutral) combat_neutral_becomes_hostile(world, victim_side, firer_side);
            building->attacker_side = (uint8_t)firer_side;
            building->attacker_index = firer_index;
            /* own kills count too; for a missing firer the original asks
               GetSide for side 255, which ends the program; the port
               skips the counters */
            if (valid_side(firer_side)) {
                Side *firer = &world->sides[firer_side];
                firer->buildings_killed_per_victim[victim_side + building->template_index * SIDE_COUNT]++;
                firer->enemy_buildings_destroyed++;
            }
        }
        side->buildings_lost++;
        building_destroy(world, victim_side, object->index, false);
        return;
    }
    if (!quiet && neutral) combat_neutral_becomes_hostile(world, victim_side, firer_side);
    /* the first attacker of another side is remembered (0x485962) */
    if (building->attacker_index == NO_OBJECT && !quiet && firer_side != victim_side) {
        building->attacker_side = (uint8_t)firer_side;
        building->attacker_index = firer_index;
    }
    int32_t left = building->hit_points - (int32_t)damage;
    building->hit_points = left > 0 ? left : 0;
    /* 0x4859b3: a signed compare with the template's hit points shifted right */
    if (building->hit_points < (int32_t)((uint32_t)template->hit_points >> 1) && (template->initial_flags & BUILDING_REAL)) {
        building->smoke_timer = (uint8_t)((rng_next(&world->rng) & 0x7f) + 0x40);
        building->smoke_emitters |= (uint32_t)rng_next(&world->rng);
    }
}

/* A unit hit by DamageTiles dies (0x485b77..0x485cf4). A sandworm is
   only brought down to 1 hit point and lives on (0x485c35), after the
   firer has already been credited with the kill. */
static void damage_kills_unit(World *world, int victim_side, GameObject *object, int warhead, bool quiet,
                              int firer_side, uint16_t firer_index)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    if (!quiet) {
        if (valid_side(firer_side) && world->diplomacy[victim_side][firer_side] == 2) {
            combat_neutral_becomes_hostile(world, victim_side, firer_side);
        }
        unit->attacker_side = (uint8_t)firer_side;
        unit->attacker_index = firer_index;
        /* own kills count too; the original ends the program (GetSide's
           range error) for a missing firer, the port skips the counters */
        if (valid_side(firer_side)) {
            Side *firer = &world->sides[firer_side];
            firer->units_killed_per_victim[victim_side + unit->template_index * SIDE_COUNT]++;
            firer->enemy_units_destroyed++;
        }
    }
    if (template->infantry) {
        unit_set_animation(world, unit, ANIMATION_DEATH_FIRST + world->data->armour.infantry_death[warhead]);
    }
    if (template->special_kind == KIND_SANDWORM) {
        unit->hit_points = 1;
        return;
    }
    world_announce(world, victim_side, MESSAGE_UNIT_LOST);
    /* a deviated unit's loss is booked to the side it came from (0x485c85) */
    Side *loser = &world->sides[(unit->flags & UNIT_DEVIATED) ? unit->original_side : victim_side];
    loser->units_lost++;
    loser->units_lost_per_template[unit->template_index]++;
    unit_kill(world, victim_side, object->index);
}

/* The Deviator's gas (0x485e14..0x485e9d): the hit flag is dropped; a
   vehicle of another side standing off building cells changes over to
   the firer for 240 ticks, keeping its first original side; otherwise
   the unit only counts as hit a moment ago (+0x2a = 1). */
static void deviate_unit(World *world, int victim_side, GameObject *object, int firer_side)
{
    Unit *unit = &object->as.unit;
    unit->flags &= ~(uint32_t)UNIT_JUST_HIT;
    if (firer_side == victim_side || unit_template(world, unit)->infantry || unit_on_building_cell(world, unit)
        || !valid_side(firer_side)) {
        unit->ticks_since_hit = 1;
        return;
    }
    if (!(unit->flags & UNIT_DEVIATED)) unit->original_side = (uint8_t)victim_side;
    int original = unit->original_side;
    uint16_t copy = unit_transfer_side(world, victim_side, object->index, firer_side, false);
    if (copy == NO_OBJECT) return;
    Unit *deviated = &side_object(&world->sides[firer_side], copy)->as.unit;
    deviated->original_side = (uint8_t)original;
    deviated->deviation_timer = 240;
    deviated->flags |= UNIT_DEVIATED;
}

/* The unit part of DamageTiles (0x485b62..0x485e9d) for a unit in reach. */
static void damage_unit(World *world, int victim_side, GameObject *object, uint32_t damage, int warhead, bool quiet,
                        bool deviates, int firer_side, uint16_t firer_index)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    bool worm = template->special_kind == KIND_SANDWORM;
    unit->flags |= UNIT_JUST_HIT;
    if (damage >= (uint32_t)unit->hit_points) {
        damage_kills_unit(world, victim_side, object, warhead, quiet, firer_side, firer_index);
        return;
    }
    unit->hit_points -= (int32_t)damage;
    if (!quiet && valid_side(firer_side) && world->diplomacy[victim_side][firer_side] == 2) {
        combat_neutral_becomes_hostile(world, victim_side, firer_side);
    }
    /* "harvester under attack" for the local side's harvester hit by a
       firer; the one-shot suppression bit swallows a single announcement */
    if (unit->flags & UNIT_SUPPRESS_HARVATTACK) {
        unit->flags &= ~(uint32_t)UNIT_SUPPRESS_HARVATTACK;
    } else if (template->special_kind == KIND_HARVESTER && victim_side == world->local_side && firer_index != NO_OBJECT) {
        world_announce(world, victim_side, MESSAGE_HARVESTER_ATTACKED);
    }
    /* every unit but a worm below half its hit points smokes (0x485daf) */
    if (!worm && (uint32_t)unit->hit_points < (uint32_t)template->hit_points / 2) {
        unit->smoke_timer = (uint8_t)((rng_next(&world->rng) & 0x7f) + 0x40);
    }
    /* the first attacker of another side is remembered (0x485de7) */
    if (unit->attacker_index == NO_OBJECT && !quiet && firer_side != victim_side) {
        unit->attacker_side = (uint8_t)firer_side;
        unit->attacker_index = firer_index;
    }
    if (deviates && !worm) deviate_unit(world, victim_side, object, firer_side);
}

/* 0x485a1d..0x485a7d: whether DamageTiles may hit this unit at all.
   Aircraft are hit only by air bursts and ground units only by ground
   bursts; carried units, delivery carriers and units moving onto a tile,
   dying or entering a building are left alone. */
static bool unit_can_be_hit(const Unit *unit, bool air_burst)
{
    if (((unit->flags & UNIT_AIR) != 0) != air_burst) return false;
    if (unit->flags & (UNIT_CARRIED | UNIT_DELIVERY_CARRIER)) return false;
    return unit->state != UNIT_STATE_MOVE_TO_TILE && unit->state != UNIT_STATE_DYING
        && unit->state != UNIT_STATE_ENTER_BUILDING;
}

/* The tail of DamageTiles (0x485ece..0x485fbb): ground hits wear the cell.
   Every walk-on cell without spice and without a building collects wear in
   its byte +9, concrete or not: percent[warhead][armour class 0] * damage
   / 100 / 40. A total of 255 or more stores 0xff and nothing else, so such
   a cell never loses its slab (kept as in the original). Above 16 a
   concrete cell that is also build-on loses the concrete bit only and gets
   a bare ground tile. Air bursts leave the ground alone. The original
   reads the cell even when the hit lies outside the map (after the
   "out of range" warning); the port skips it. */
static void wear_ground(World *world, int tile_x, int tile_y, const BulletTemplate *bullet, bool air_burst)
{
    if (air_burst || !map_contains(&world->map, tile_x, tile_y)) return;
    MapCell *cell = map_cell(&world->map, tile_x, tile_y);
    uint32_t flags = cell->flags;
    if (!(flags & CELL_WALK_ON) || (flags & CELL_SPICE_MASK) || (flags & CELL_BUILDING)) return;
    int warhead = bullet->warhead < 30 ? bullet->warhead : 0;
    int scaled = world->data->armour.percent[warhead][0] * bullet->damage / 100;
    unsigned wear = (unsigned)scaled / 40u;
    if (wear + cell->concrete_damage >= 0xff) {
        cell->concrete_damage = 0xff;
        return;
    }
    cell->concrete_damage = (uint8_t)(cell->concrete_damage + wear);
    if (cell->concrete_damage > 0x10 && (flags & CELL_CONCRETE) && (flags & CELL_BUILD_ON)) {
        cell->flags &= ~(uint32_t)CELL_CONCRETE;
        cell->tile = building_bare_ground_tile(world);
    }
}

/* One DamageTiles call: the hit point, the warhead's reach and who fired. */
typedef struct Burst {
    int x, y;                 /* pixels */
    int radius;
    int warhead;
    const BulletTemplate *bullet;
    bool quiet;               /* the SpiceExpl bullet 0x6cec4a: no enemies, no attacker record, no kill credit */
    bool deviates;
    int firer_side;
    uint16_t firer_index;
} Burst;

static void burst_buildings(World *world, int side_index, const Burst *burst)
{
    Side *side = &world->sides[side_index];
    uint16_t next;
    for (uint16_t i = side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = next) {
        GameObject *object = side_object(side, i);
        next = object->next;
        const Building *building = &object->as.building;
        if (building->state == BUILDING_STATE_DYING
            || (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION))) continue;
        int cell_x, cell_y;
        closest_building_tile(world, building, (int)((uint32_t)burst->x >> 5), (int)((uint32_t)burst->y >> 5), &cell_x,
                              &cell_y);
        const BuildingTemplate *template = &templates_of(world)->buildings[building->template_index];
        uint32_t base = base_damage(world, burst->bullet, burst->warhead, template->armour_class);
        int32_t damage = splash_damage(burst->x - cell_x * TILE_PIXELS - 16, burst->y - cell_y * TILE_PIXELS - 16,
                                       burst->radius, base);
        if (damage < 0) continue;
        damage_building(world, side_index, object, (uint32_t)damage, burst->quiet, burst->firer_side, burst->firer_index);
    }
}

static void burst_units(World *world, int side_index, const Burst *burst, bool air_burst)
{
    Side *side = &world->sides[side_index];
    uint16_t next;
    for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = next) {
        GameObject *object = side_object(side, i);
        next = object->next;
        Unit *unit = &object->as.unit;
        if (!unit_can_be_hit(unit, air_burst)) continue;
        const UnitTemplate *template = unit_template(world, unit);
        uint32_t base = base_damage(world, burst->bullet, burst->warhead, template->armour_class);
        int32_t damage = splash_damage(burst->x - unit->x / 65536, burst->y - unit->y / 65536, burst->radius, base);
        if (damage < 0) continue;
        damage_unit(world, side_index, object, (uint32_t)damage, burst->warhead, burst->quiet, burst->deviates,
                    burst->firer_side, burst->firer_index);
    }
}

void combat_damage_tiles(World *world, int x, int y, int32_t height, int bullet_type, int firer_side, uint16_t firer_index)
{
    combat_damage_tiles_deviating(world, x, y, height, bullet_type, firer_side, firer_index, false);
}

void combat_damage_tiles_deviating(World *world, int x, int y, int32_t height, int bullet_type, int firer_side,
                                   uint16_t firer_index, bool deviates)
{
    bool air_burst = (uint32_t)height > (6u << 16);    /* 0x48553a */
    /* a ground burst on a mature spice bloom sets it off and hurts
       nothing (0x485550..0x4855e3) */
    int cell_x = (int)((uint32_t)x >> 5), cell_y = (int)((uint32_t)y >> 5);
    if (!air_burst && specials_hit_bloom(world, cell_x, cell_y)) return;
    const Templates *templates = templates_of(world);
    if (bullet_type < 0 || bullet_type >= MAX_BULLET_TEMPLATES) return;    /* "Invalid bulletType" */
    Burst burst = {x, y, 0, 0, &templates->bullets[bullet_type], false, deviates, firer_side, firer_index};
    burst.warhead = burst.bullet->warhead < 30 ? burst.bullet->warhead : 0;
    burst.radius = world->data->armour.radius[burst.warhead];
    burst.quiet = bullet_type == templates->special_ids[SPECIAL_ID_QUIET_BULLET];
    /* every one of the eight sides, in use or not (gSideCount_7942d0 is 8
       once a game runs): a removed side's sandworm can still be hit */
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (!air_burst) burst_buildings(world, s, &burst);
        burst_units(world, s, &burst, air_burst);
    }
    wear_ground(world, cell_x, cell_y, burst.bullet, air_burst);
}

/* ---- cloaking ---- */

void unit_decloak(Unit *unit)
{
    if ((unit->flags & UNIT_HIDDEN) && unit->cloak_timer == 0) {
        unit->flags &= ~(uint32_t)UNIT_HIDDEN;
        unit->cloak_timer = CLOAK_TRANSITION;
    }
}

bool unit_is_hidden(const Unit *unit)
{
    if (!(unit->flags & UNIT_CAN_CLOAK)) return false;
    if (unit->flags & UNIT_HIDDEN) return true;
    return unit->cloak_timer > 1;
}

/* 0x487990: whether another side's infantry, or an armed wall / turret
   cell (terrain bit 10 with a building whose template has a weapon),
   stands in the 3 x 3 box around (x, y). Vehicles do not count and
   diplomacy is not consulted; the box is clipped to [0, width - 1) and
   [0, height - 1), so the last column and row are never scanned. */
static bool enemy_nearby(World *world, int x, int y, int side)
{
    int first_x = x - 1 > 0 ? x - 1 : 0;
    int first_y = y - 1 > 0 ? y - 1 : 0;
    int end_x = x + 2 < world->map.width - 1 ? x + 2 : world->map.width - 1;
    int end_y = y + 2 < world->map.height - 1 ? y + 2 : world->map.height - 1;
    for (int cy = first_y; cy < end_y; cy++) {
        for (int cx = first_x; cx < end_x; cx++) {
            const MapCell *cell = map_cell(&world->map, cx, cy);
            if ((int)(cell->flags & CELL_OCCUPANT_SIDE_MASK) == side) continue;
            if (cell->flags & INFANTRY_SLOT_MASK) return true;
            if (!(cell->flags & CELL_WALL_ORIGIN)) continue;
            int owner;
            GameObject *building = building_on_cell(world, cx, cy, &owner);
            if (building != NULL
                && templates_of(world)->buildings[building->as.building.template_index].primary_weapon != NO_WEAPON) {
                return true;
            }
        }
    }
    return false;
}

/* StartCloak (0x4877c0): only a unit that can cloak; a fade under way
   is reversed from where it stands. */
static void start_cloak(Unit *unit)
{
    if (!(unit->flags & UNIT_CAN_CLOAK)) return;
    unit->cloak_timer = unit->cloak_timer == 0 ? CLOAK_TRANSITION : (uint8_t)(CLOAK_TRANSITION - unit->cloak_timer);
    unit->flags |= UNIT_HIDDEN;
}

/* UpdateCloak (0x487850), every unit every tick. */
void unit_cloak_tick(World *world, int side, Unit *unit, int x, int y)
{
    if (!(unit->flags & UNIT_CAN_CLOAK) && unit->cloak_timer == 0) {
        unit->flags &= ~(uint32_t)UNIT_HIDDEN;
        return;
    }
    bool cloaked = (unit->flags & UNIT_HIDDEN) != 0;
    if (cloaked && side != world->local_side) unit->selected = 0;
    if (unit->cloak_timer > 0) unit->cloak_timer--;
    if (unit->cloak_timer > 0) return;
    const UnitTemplate *template = unit_template(world, unit);
    bool special_state = unit->state == STATE_SELF_DESTRUCT || unit->state == STATE_THUMPER;
    bool handled = false;
    if (cloaked) {
        if (unit->ticks_since_hit < 5 || special_state || enemy_nearby(world, x, y, side)) {
            unit_decloak(unit);
            handled = true;
        }
    } else if (enemy_nearby(world, x, y, side)) {
        handled = true;
    }
    /* 0x4878f7: below a third of the hit points (unsigned) a hidden unit shows itself */
    if ((uint32_t)unit->hit_points < (uint32_t)template->hit_points / 3 && unit_is_hidden(unit)) {
        unit_decloak(unit);
        return;
    }
    if (handled || (unit->flags & UNIT_HIDDEN)) return;
    if (unit->ticks_since_hit < 5 || special_state) return;
    if (unit->ticks_since_shot <= (template->rate_of_fire >> 3) + 1) return;
    if (unit->state == UNIT_STATE_WAIT_CARRYALL || unit->state == 19) return;
    start_cloak(unit);
}

/* ---- crushing ---- */

/* 0x487b30: a vehicle crushes a soldier. No "unit lost" voice; the
   soldier's side books the loss, the crusher's side the kill (own
   soldiers too, and in its per-template table), the soldier dies in animation 13 with S_CRUSHMAN, is
   marked used up and leaves its infantry slots at once. */
static void crush_soldier(World *world, int victim_side, GameObject *object, int killer_side, uint16_t killer_index)
{
    Unit *unit = &object->as.unit;
    if (unit->state == UNIT_STATE_DYING || (unit->flags & (UNIT_CONSUMED | UNIT_CARRIED | UNIT_AIR))) return;
    unit->attacker_side = (uint8_t)killer_side;
    unit->attacker_index = killer_index;
    Side *victim = &world->sides[victim_side];
    victim->units_lost++;
    victim->units_lost_per_template[unit->template_index]++;
    /* 0x487baa..0x487bb7: the crusher's side counts the kill at index
       killer side + template * 8 (its own side, where DamageTiles uses the
       victim's) */
    world->sides[killer_side].units_killed_per_victim[killer_side + unit->template_index * SIDE_COUNT]++;
    world->sides[killer_side].enemy_units_destroyed++;
    unit_set_animation(world, unit, ANIMATION_DEATH_LAST);
    unit_kill(world, victim_side, object->index);
    int sound = uib_find_key(&world->data->samples, "S_CRUSHMAN");
    if (sound >= 0) world_sound_at(world, sound, unit->tile_x, unit->tile_y);
    unit->flags |= UNIT_CONSUMED;
    map_cell(&world->map, unit->tile_x, unit->tile_y)->flags &= ~(0x20u << unit->slot_current);
    if (unit->flags & UNIT_BLOCK_TO_MARKED) {
        map_cell(&world->map, unit->next_tile_x, unit->next_tile_y)->flags &= ~(0x20u << unit->slot_next);
    }
}

void combat_crush_check(World *world, Side *side, GameObject *object)
{
    /* the prologue (0x47feb4) runs this for infantry on a cell with bit 3,
       vehicle or building alike */
    Unit *unit = &object->as.unit;
    const MapCell *cell = map_cell(&world->map, unit->tile_x, unit->tile_y);
    if (!(cell->flags & CELL_VEHICLE_OR_BUILDING)) {
        unit->flags &= ~(uint32_t)UNIT_UNDER_VEHICLE;
        return;
    }
    unit->flags |= UNIT_UNDER_VEHICLE;
    /* 0x487c90: every unit of the cell's occupant side on the same tile
       whose centre is within 16 pixels (Chebyshev) crushes the soldier.
       Neither the crusher byte nor the diplomacy is tested, and the loop
       includes the soldier itself, so a soldier whose own side holds the
       cell is crushed by itself (kept as in the original) */
    int occupant = (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK);
    Side *other = &world->sides[occupant];
    uint16_t next;
    for (uint16_t i = side_first(other, OBJECT_UNIT); i != NO_OBJECT; i = next) {
        next = side_object(other, i)->next;
        const Unit *vehicle = &side_object(other, i)->as.unit;
        if (vehicle->tile_x != unit->tile_x || vehicle->tile_y != unit->tile_y) continue;
        int dx = abs(vehicle->x / 65536 - unit->x / 65536), dy = abs(vehicle->y / 65536 - unit->y / 65536);
        if ((dx > dy ? dx : dy) >= 16) continue;
        crush_soldier(world, side->index, object, occupant, i);
    }
}
