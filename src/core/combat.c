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

static const Templates *templates_of(const World *world)
{
    return &world->data->templates;
}

static const UnitTemplate *unit_template(const World *world, const Unit *unit)
{
    return &templates_of(world)->units[unit->template_index];
}

static GameObject *object_of(World *world, int side, uint16_t index)
{
    if (side < 0 || side >= SIDE_COUNT || index >= SIDE_POOL_SIZE) return NULL;
    return side_object(&world->sides[side], index);
}

bool combat_in_range(int x, int y, int tx, int ty, int range)
{
    int64_t dx = tx - x, dy = ty - y;
    return (int64_t)range * range >= dx * dx + dy * dy;
}

static int weapon_range(const World *world, int weapon)
{
    return weapon == NO_WEAPON ? 0 : templates_of(world)->bullets[weapon].range;
}

static bool weapon_anti_air(const World *world, int weapon)
{
    return weapon != NO_WEAPON && templates_of(world)->bullets[weapon].anti_air != 0;
}

/* The range to test with (CanUnitAttackTile / 0x47f420): the larger
   range, or for an air target the larger anti-air range. */
static bool effective_range(const World *world, int primary, int secondary, bool air_target, int *range)
{
    if (primary == NO_WEAPON) return false;
    int r1 = weapon_range(world, primary), r2 = weapon_range(world, secondary);
    if (!air_target) {
        *range = r1 > r2 ? r1 : r2;
        return true;
    }
    bool aa1 = weapon_anti_air(world, primary), aa2 = weapon_anti_air(world, secondary);
    if (!aa1 && !aa2) return false;
    if (aa1 && aa2) *range = r1 > r2 ? r1 : r2;
    else *range = aa1 ? r1 : r2;
    return true;
}

bool unit_can_attack_tile(World *world, const GameObject *object, int tile_x, int tile_y, bool air_target)
{
    const Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    int range;
    if (!effective_range(world, template->primary_weapon, template->secondary_weapon, air_target, &range)) return false;
    return combat_in_range(unit->tile_x * TILE_PIXELS + 16, unit->tile_y * TILE_PIXELS + 16,
                           tile_x * TILE_PIXELS + 16, tile_y * TILE_PIXELS + 16, range);
}

bool building_can_attack_tile(World *world, const GameObject *object, int tile_x, int tile_y, bool air_target)
{
    const Building *building = &object->as.building;
    const BuildingTemplate *template = &templates_of(world)->buildings[building->template_index];
    int range;
    if (!effective_range(world, template->primary_weapon, template->secondary_weapon, air_target, &range)) return false;
    int x = (building->x >> 16) + 16;
    int y = (building->y >> 16) - template->height_px + 16;
    return combat_in_range(x, y, tile_x * TILE_PIXELS + 16, tile_y * TILE_PIXELS + 16, range);
}

int combat_best_bullet(World *world, int primary, int secondary, int64_t distance_squared, int target_side,
                       uint16_t target_index, ObjectKind target_kind)
{
    const Templates *templates = templates_of(world);
    if (primary == NO_WEAPON) return secondary;    /* "no primary weapon" */
    if (secondary == NO_WEAPON) return primary;
    int armour = 0;
    bool air = false;
    GameObject *target = object_of(world, target_side, target_index);
    if (target != NULL && target_kind == OBJECT_UNIT && target->kind == OBJECT_UNIT) {
        armour = unit_template(world, &target->as.unit)->armour_class;
        air = (target->as.unit.flags & UNIT_AIR) != 0;
    } else if (target != NULL && target_kind == OBJECT_BUILDING && target->kind == OBJECT_BUILDING) {
        armour = templates->buildings[target->as.building.template_index].armour_class;
    }
    if (air) {
        if (weapon_anti_air(world, primary)) return primary;
        if (weapon_anti_air(world, secondary)) return secondary;
        return primary;    /* "Trying to shoot air unit with no AA weapon" */
    }
    int short_weapon = weapon_range(world, primary) <= weapon_range(world, secondary) ? primary : secondary;
    int long_weapon = short_weapon == primary ? secondary : primary;
    int64_t short_range = weapon_range(world, short_weapon);
    if (short_range * short_range >= distance_squared) {
        const ArmourTable *armour_table = &world->data->armour;
        int64_t value_primary = (int64_t)armour_table->percent[templates->bullets[primary].warhead][armour] * templates->bullets[primary].damage;
        int64_t value_secondary = (int64_t)armour_table->percent[templates->bullets[secondary].warhead][armour] * templates->bullets[secondary].damage;
        return value_primary > value_secondary ? primary : secondary;    /* a tie goes to the secondary (0x486df1) */
    }
    return long_weapon;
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
    if (!map_contains(&world->map, (int)x, (int)y)) return NULL;
    uint32_t flags = map_cell(&world->map, (int)x, (int)y)->flags;
    int side_index = (int)(flags & CELL_OCCUPANT_SIDE_MASK);
    if (!(flags & 0x3f8u)) return NULL;
    Side *owner = &world->sides[side_index];
    const uint32_t gone = UNIT_CONSUMED | UNIT_CARRIED | UNIT_AIR;
    if (flags & CELL_VEHICLE_OR_BUILDING) {
        for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
            GameObject *object = side_object(owner, i);
            const Unit *unit = &object->as.unit;
            if (!stands_on(unit, (int)x, (int)y) || !is_vehicle_cell_occupant(unit_template(world, unit))
                || (unit->flags & gone)) continue;
            if (skip_hidden && (unit->flags & UNIT_HIDDEN)) return NULL;
            *out_side = side_index;
            return object;
        }
        return NULL;
    }
    if (!(flags & INFANTRY_SLOT_MASK)) return NULL;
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
    if (nearest != NULL) *out_side = side_index;
    return nearest;
}

/* Square spiral around a tile (tables 0x4e710c..), as in EnemyUnitInRange
   (0x4a15ca): each cell is reached by a step before it is examined, so the
   centre tile is never visited; `legs` legs are walked, two of each length
   1, 2, ... The callback returns true to stop. */
typedef bool (*SpiralVisitor)(World *world, int x, int y, void *context);

static bool spiral_search(World *world, int centre_x, int centre_y, int legs, SpiralVisitor visit, void *context)
{
    static const int DX[4] = {-1, 0, 1, 0};
    static const int DY[4] = {0, 1, 0, -1};
    static const int LEG_GROWTH[4] = {0, 1, 0, 1};
    int x = centre_x, y = centre_y;
    int leg = 1, direction = 0;
    for (int walked = 0; walked < legs; walked++) {
        for (int step = 0; step < leg; step++) {
            x += DX[direction];
            y += DY[direction];
            if (map_contains(&world->map, x, y) && visit(world, x, y, context)) return true;
        }
        leg += LEG_GROWTH[direction];
        direction = (direction + 1) & 3;
    }
    return false;
}

typedef struct UnitSearch {
    int side;
    int x, y;
    int range;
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
    if (!combat_in_range(search->x, search->y, px, py, search->range)) return false;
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
            if (!combat_in_range(search->x, search->y, x * TILE_PIXELS + 16, y * TILE_PIXELS + 16, search->range)) continue;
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
            if (!combat_in_range(search->x, search->y, x * TILE_PIXELS + 16, y * TILE_PIXELS + 16, search->range)) continue;
            return found_unit(search, unit, i, s);
        }
    }
    return false;
}

/* The air pass range (0x4a171d..0x4a17a5): both weapons anti-air, the
   larger range; only the primary, its range; only the secondary, the
   ground search range (the larger of both) is kept. False when neither
   weapon reaches aircraft. */
static bool air_search_range(const World *world, int primary, int secondary, int ground_range, int *range)
{
    bool aa1 = weapon_anti_air(world, primary), aa2 = weapon_anti_air(world, secondary);
    if (!aa1 && !aa2) return false;
    if (aa1 && aa2) {
        int r1 = weapon_range(world, primary), r2 = weapon_range(world, secondary);
        *range = r1 > r2 ? r1 : r2;
    } else {
        *range = aa1 ? weapon_range(world, primary) : ground_range;
    }
    return true;
}

static int spiral_legs(int range)
{
    /* the walk stops once the leg length reaches 2r / 32 + 2 (0x4a16f9) */
    return (2 * range / TILE_PIXELS + 1) * 2;
}

bool combat_find_enemy_unit(World *world, int side, int x, int y, int range, int primary, int secondary,
                            bool include_air, TargetSearch *out)
{
    out->index = NO_OBJECT;
    /* "Primary bullet invalid" only warns in the original, which then
       reads the range of bullet -1 before its table; the port stops */
    if (primary == NO_WEAPON && range == 0) return false;
    int r1 = weapon_range(world, primary), r2 = weapon_range(world, secondary);
    int ground_range = range != 0 ? range : (r1 > r2 ? r1 : r2);
    UnitSearch search = {side, x, y, ground_range, out};
    int centre_x = x / TILE_PIXELS, centre_y = y / TILE_PIXELS;
    if (spiral_search(world, centre_x, centre_y, spiral_legs(ground_range), visit_ground_unit, &search)) return true;
    /* the air and sandworm passes run only without an explicit range (0x4a1709) */
    if (range != 0 || !include_air) return false;
    if (air_search_range(world, primary, secondary, ground_range, &search.range)
        && spiral_search(world, centre_x, centre_y, spiral_legs(search.range), visit_air_unit, &search)) {
        return true;
    }
    search.range = r1 > r2 ? r1 : r2;
    return spiral_search(world, centre_x, centre_y, spiral_legs(search.range), visit_sandworm, &search);
}

static bool visit_building(World *world, int x, int y, void *context)
{
    UnitSearch *search = context;
    const MapCell *cell = map_cell(&world->map, x, y);
    if (!(cell->flags & CELL_BUILDING)) return false;
    int occupant = (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK);
    if (world->diplomacy[search->side][occupant] != 1) return false;
    int owner;
    GameObject *object = building_on_cell(world, x, y, &owner);
    if (object == NULL || object->as.building.state == BUILDING_STATE_DYING) return false;
    if (!combat_in_range(search->x, search->y, x * TILE_PIXELS + 16, y * TILE_PIXELS + 16, search->range)) return false;
    search->out->x = x * TILE_PIXELS + 16;
    search->out->y = y * TILE_PIXELS + 16;
    search->out->index = object->index;
    search->out->side = (uint8_t)owner;
    search->out->kind = OBJECT_BUILDING;
    return true;
}

bool combat_find_enemy_building(World *world, int side, int x, int y, int range, int primary, int secondary,
                                TargetSearch *out)
{
    out->index = NO_OBJECT;
    if (primary == NO_WEAPON && range == 0) return false;
    UnitSearch search = {side, x, y, range, out};
    if (range == 0) {
        int r1 = weapon_range(world, primary), r2 = weapon_range(world, secondary);
        search.range = r1 > r2 ? r1 : r2;
    }
    int legs = (2 * search.range / TILE_PIXELS + 1) * 2;
    return spiral_search(world, x / TILE_PIXELS, y / TILE_PIXELS, legs, visit_building, &search);
}

#define SPECIAL_ID_WHITEN 58             /* 0x6cec52: EX_WHITEN1 */
#define SPECIAL_ID_SARDAUKAR_DEATH 24    /* 0x6cec30: the SARDDEATH bullet */
#define SPECIAL_ID_QUIET_BULLET 50       /* 0x6cec4a: a bullet that makes no enemies and no attacker record */

/* ---- firing ---- */

/* The common part of ShootTarget (0x47deb0) and the turret's shot
   (0x47e370): the best bullet for the squared distance from the origin,
   the spread ((distance >> 5) << 2 pixels each way), the fire sound at the
   origin tile, the firer's own cell uncovered when it shoots at the local
   side (argument 6 of ShootTarget is the target side, 0x47e1e3 / 0x47e644:
   an enemy unit or turret firing out of the shroud shows where it stands;
   that cell cleared, the 5 x 5 edges recomputed, 0x4349d0) and the bullet
   leaving the origin. */
static void launch(World *world, Side *side, int firer_index, int origin_x, int origin_y, int primary, int secondary,
                   int target_x, int target_y, uint16_t target_index, int target_side, ObjectKind target_kind,
                   int reveal_x, int reveal_y)
{
    const Templates *templates = templates_of(world);
    int64_t ddx = target_x - origin_x, ddy = target_y - origin_y;
    int bullet = combat_best_bullet(world, primary, secondary, ddx * ddx + ddy * ddy, target_side, target_index, target_kind);
    if (bullet == NO_WEAPON) return;
    int distance = (int)sqrt((double)(ddx * ddx + ddy * ddy));
    int spread = (distance >> 5) << 2;
    if (spread > 0) {
        target_x += (int)(rng_next(&world->rng) % (uint32_t)(2 * spread)) - spread;
        target_y += (int)(rng_next(&world->rng) % (uint32_t)(2 * spread)) - spread;
    }
    world_sound_at(world, templates->bullets[bullet].fire_sound, origin_x / TILE_PIXELS, origin_y / TILE_PIXELS);
    if (target_side == world->local_side && map_contains(&world->map, reveal_x, reveal_y)) {
        MapCell *cell = map_cell(&world->map, reveal_x, reveal_y);
        if (cell->shroud & 0xf) {
            cell->shroud = 0;
            radar_set_pixel(&world->radar, &world->map, reveal_x, reveal_y);
        }
        shroud_recompute_edges(&world->map, reveal_x - 2, reveal_y - 2, reveal_x + 2, reveal_y + 2, &world->radar);
    }
    uint16_t bullet_target = target_kind == OBJECT_UNIT ? target_index : NO_OBJECT;
    int bullet_target_side = target_kind == OBJECT_UNIT ? target_side : NO_SIDE;
    bullet_spawn(world, side->index, bullet, 0, (uint16_t)firer_index, origin_x, origin_y, target_x, target_y,
                 bullet_target, bullet_target_side);
}

/* A muzzle explosion whose frame is the facing it fires along (the
   original writes the facing into the record byte the frame lives in). */
static void spawn_muzzle(World *world, Side *side, int type, int x, int y, int facing)
{
    if (type == 0xff) return;
    uint16_t flash = explosion_spawn(world, side->index, type, x << 16, y << 16, 0, 0, 0, 0, 0);
    if (flash != NO_OBJECT) side_object(side, flash)->as.explosion.frame = (uint8_t)(facing & 31);
}

/* Rounds a 16.16 value towards zero (the original's cdq / and / sar). */
static int fixed_to_int(int32_t value)
{
    return (value + (value < 0 ? 0xffff : 0)) >> 16;
}

void unit_shoot(World *world, Side *side, GameObject *object, int target_x, int target_y, uint16_t target_index,
                int target_side, ObjectKind target_kind)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    if (template->primary_weapon == NO_WEAPON) return;
    int x = unit->x >> 16, y = unit->y >> 16;
    int wanted = facing_towards(x, y, target_x, target_y);
    int current = template->has_turret ? unit->turret_facing : unit->facing;
    if (current != wanted) {
        if (template->has_turret) {
            unit_turn_turret(world, unit, wanted);
            if (unit->flags & UNIT_TURRET_LOCKED) {
                unit->body_turn_countdown = 0;
                unit_turn_body(world, unit, wanted);
            }
        } else {
            unit_turn_body(world, unit, wanted);
        }
        return;
    }
    if (unit_is_hidden(unit)) {
        /* 0x47df9e: a hidden or still fading unit does not fire; it starts
           to decloak (0x487800, only once no transition runs) and shoots
           when the fade is nearly over */
        unit_decloak(unit);
        return;
    }
    /* the flash at the unit's centre along the body (or turret) facing, the
       bullet from the muzzle point tpl+0x37 * 32 out along that facing */
    int facing = (template->has_turret ? unit->turret_facing : unit->facing) & 31;
    spawn_muzzle(world, side, template->muzzle_explosion, x, y, facing);
    int radius = (template->muzzle_distance * 32) & (TRIG_RADIUS_COUNT - 1);
    int muzzle_x = x + fixed_to_int(world->trig.sine[facing][radius]);
    int muzzle_y = y - fixed_to_int(world->trig.cosine[facing][radius]);
    launch(world, side, object->index, muzzle_x, muzzle_y, template->primary_weapon, template->secondary_weapon,
           target_x, target_y, target_index, target_side, target_kind, unit->next_tile_x, unit->next_tile_y);
    unit->flags |= UNIT_FIRED;
    unit->reload_countdown = template->rate_of_fire;
    unit->ticks_since_shot = 0;
    if (template->infantry) unit_set_animation(world, unit, ANIMATION_FIRE);
}

void building_shoot(World *world, Side *side, GameObject *object, int target_x, int target_y, uint16_t target_index,
                    int target_side, ObjectKind target_kind)
{
    Building *building = &object->as.building;
    const BuildingTemplate *template = &templates_of(world)->buildings[building->template_index];
    if (template->primary_weapon == NO_WEAPON) return;
    /* aim and fire from 16 pixels inside the top-left corner of the
       building's area (0x47e377 .. 0x47e3bf) */
    int x = (building->x >> 16) + 16;
    int y = (building->y >> 16) - template->height_px + 16;
    int wanted = facing_towards(x, y, target_x, target_y);
    if (!template->is_turret) return;
    /* low power silences the turrets whose template byte +0x4e is set (the
       large gun turret), 0x47e40b */
    if (side->power_ratio < 100 && template->needs_power) return;
    if (building->turret_facing != wanted) {
        if (building->turret_turn_countdown > 0) {
            building->turret_turn_countdown--;
            return;
        }
        int diff = abs(building->turret_facing - wanted);
        int next = diff < 16 ? (building->turret_facing > wanted ? building->turret_facing - 1 : building->turret_facing + 1)
                             : (building->turret_facing > wanted ? building->turret_facing + 1 : building->turret_facing - 1);
        building->turret_facing = (uint8_t)((next + 32) & 31);
        building->turret_turn_countdown = template->turret_turn_delay;
        return;
    }
    if (template->muzzle_explosion != 0xff) {
        /* the flash at the turret image: (x + ex + w / 2, y + ey - w / 2), w the
           turret frame's width (0x47e5aa) */
        int half_width = 0;
        int turret = template->turret_element;
        if (turret >= 0 && turret < MAX_GRAPHICS_ELEMENTS) {
            int facing_frame = template->turret_facing_frame[building->turret_facing & 31];
            int sprite = world->data->sprite_index.building_frame[turret][facing_frame < BUILDING_FRAMES ? facing_frame : 0];
            if (sprite >= 0 && (size_t)sprite < world->data->sprites.count) half_width = world->data->sprites.images[sprite].width / 2;
        }
        spawn_muzzle(world, side, template->muzzle_explosion, (building->x >> 16) + template->exit_x + half_width,
                     (building->y >> 16) + template->exit_y - half_width, building->turret_facing);
    }
    launch(world, side, object->index, x, y, template->primary_weapon, template->secondary_weapon, target_x, target_y,
           target_index, target_side, target_kind, x / TILE_PIXELS, y / TILE_PIXELS);
    building->reload_countdown = template->rate_of_fire;
}

void combat_nearest_building_cell(const World *world, const Building *building, int from_x, int from_y, int *out_x,
                                  int *out_y)
{
    const BuildingTemplate *template = &templates_of(world)->buildings[building->template_index];
    int left = (building->x / 65536 + 16) / TILE_PIXELS;
    int top = (building->y / 65536 - template->height_px + 16) / TILE_PIXELS;
    unsigned best = 0;
    *out_x = left;
    *out_y = top;
    for (int row = 0; row < 4; row++) {
        for (int column = 0; column < 4; column++) {
            if (!(template->solid_mask & (1u << (row * 4 + column)))) continue;
            int dx = left + column - from_x, dy = top + row - from_y;
            unsigned distance = (unsigned)(dx * dx) + (unsigned)(dy * dy);
            /* 0x47f72c: while the best is 0 every later cell wins */
            if (distance >= best && best != 0) continue;
            best = distance;
            *out_x = left + column;
            *out_y = top + row;
        }
    }
}

/* GuardFire's kept target (0x47e7a5..0x47e8ec): a unit is shot at while
   it is in ground range (CanUnitAttackTile with air 0, whatever the
   target is); a building only when it is a turret, aimed at its cell
   nearest to the guard's tile (0x47f670). */
static bool fire_at_kept_target(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    GameObject *target = object_of(world, unit->target_side, unit->target_index);
    if (target == NULL) return false;
    if (target->kind == OBJECT_UNIT) {
        int tx = target->as.unit.x / 65536, ty = target->as.unit.y / 65536;
        if (!unit_can_attack_tile(world, object, tx / TILE_PIXELS, ty / TILE_PIXELS, false)) return false;
        unit_shoot(world, side, object, tx, ty, unit->target_index, unit->target_side, OBJECT_UNIT);
        return true;
    }
    if (target->kind != OBJECT_BUILDING
        || templates_of(world)->buildings[target->as.building.template_index].kind != BUILDING_KIND_TURRET) {
        return false;
    }
    int cx, cy;
    combat_nearest_building_cell(world, &target->as.building, unit->tile_x, unit->tile_y, &cx, &cy);
    if (!unit_can_attack_tile(world, object, cx, cy, false)) return false;
    unit_shoot(world, side, object, cx * TILE_PIXELS + 16, cy * TILE_PIXELS + 16, unit->target_index, unit->target_side,
               OBJECT_BUILDING);
    return true;
}

bool unit_guard_fire(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    if (unit->reload_countdown > 0) return true;
    if (template->primary_weapon == NO_WEAPON && template->secondary_weapon == NO_WEAPON) return false;
    if (unit->target_index != NO_OBJECT && unit->target_side != side->index && fire_at_kept_target(world, side, object)) {
        return true;
    }
    /* the searches start from the centre of the unit's tile (0x47e92e) */
    int x = unit->tile_x * TILE_PIXELS + 16, y = unit->tile_y * TILE_PIXELS + 16;
    TargetSearch found;
    if (combat_find_enemy_unit(world, side->index, x, y, 0, template->primary_weapon, template->secondary_weapon, true, &found)) {
        unit->target_side = found.side;
        unit->target_index = found.index;
        GameObject *target = object_of(world, found.side, found.index);
        if (target == NULL || target->kind != OBJECT_UNIT) return true;
        /* a worm is not shot at while a unit shares its tile (0x47e9a8) */
        int occupant;
        if (unit_template(world, &target->as.unit)->special_kind == KIND_SANDWORM
            && combat_unit_on_tile(world, found.x, found.y, false, &occupant) != NULL) {
            return true;
        }
        unit_shoot(world, side, object, found.x, found.y, found.index, found.side, OBJECT_UNIT);
        return true;
    }
    if (combat_find_enemy_building(world, side->index, x, y, 0, template->primary_weapon, template->secondary_weapon, &found)) {
        unit->target_side = found.side;
        unit->target_index = found.index;
        unit_shoot(world, side, object, found.x, found.y, found.index, found.side, OBJECT_BUILDING);
        return true;
    }
    return false;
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
   its facing; only aircraft explosions keep moving (flag 0x1000). */
static void death_explosions(World *world, int side_index, const Unit *unit, int death)
{
    uint32_t moving = (unit->flags & UNIT_AIR) ? EXPLOSION_MOVES : 0;
    int radius = (unit->step >> 11) & (TRIG_RADIUS_COUNT - 1);
    int32_t velocity_x = world->trig.sine[unit->facing & 31][radius];
    int32_t velocity_y = -world->trig.cosine[unit->facing & 31][radius];
    int whiten = templates_of(world)->special_ids[SPECIAL_ID_WHITEN];
    explosion_spawn(world, side_index, whiten, unit->x, unit->y, 0, moving, 0, velocity_x, velocity_y);
    world_sound_at(world, templates_of(world)->explosions[death].sound, (unit->x >> 16) / TILE_PIXELS,
                   (unit->y >> 16) / TILE_PIXELS);
    explosion_spawn(world, side_index, death, unit->x, unit->y, unit->altitude, moving, 0, velocity_x, velocity_y);
}

void unit_kill(World *world, int side_index, uint16_t index)
{
    Side *side = &world->sides[side_index];
    GameObject *object = side_object(side, index);
    if (object->kind != OBJECT_UNIT) return;    /* 0x4a12a0 found no unit */
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    /* 0x485066: a carried unit is consumed with its carrier */
    if (!(unit->flags & UNIT_AIR) && (unit->flags & UNIT_CARRIED)) unit->flags |= UNIT_CONSUMED;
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
    if (death >= 0 && unit->state != UNIT_STATE_DYING) death_explosions(world, side_index, unit, death);
    if (template->infantry && unit->state != UNIT_STATE_ENTER_BUILDING) {
        /* one of the nine death cries */
        char cry[16];
        snprintf(cry, sizeof cry, "S_MANDYING%d", (int)(rng_next(&world->rng) % 9) + 1);
        int sound = uib_find_key(&world->data->samples, cry);
        if (sound >= 0) world_sound_at(world, sound, (unit->x >> 16) / TILE_PIXELS, (unit->y >> 16) / TILE_PIXELS);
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
            /* own kills count too; the original indexes side 255 out of
               its table for a missing firer, the port skips that write */
            if (valid_side(firer_side)) world->sides[firer_side].enemy_buildings_destroyed++;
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
    if ((uint32_t)building->hit_points < (uint32_t)template->hit_points / 2 && (template->initial_flags & BUILDING_REAL)) {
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
        if (valid_side(firer_side)) world->sides[firer_side].enemy_units_destroyed++;    /* own kills count too */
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
        closest_building_tile(world, building, burst->x / TILE_PIXELS, burst->y / TILE_PIXELS, &cell_x, &cell_y);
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
    if (!air_burst && specials_hit_bloom(world, x / TILE_PIXELS, y / TILE_PIXELS)) return;
    const Templates *templates = templates_of(world);
    if (bullet_type < 0 || bullet_type >= MAX_BULLET_TEMPLATES) return;    /* "Invalid bulletType" */
    Burst burst = {x, y, 0, 0, &templates->bullets[bullet_type], false, deviates, firer_side, firer_index};
    burst.warhead = burst.bullet->warhead < 30 ? burst.bullet->warhead : 0;
    burst.radius = world->data->armour.radius[burst.warhead];
    burst.quiet = bullet_type == templates->special_ids[SPECIAL_ID_QUIET_BULLET];
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (!world->sides[s].active) continue;
        if (!air_burst) burst_buildings(world, s, &burst);
        burst_units(world, s, &burst, air_burst);
    }
    wear_ground(world, x / TILE_PIXELS, y / TILE_PIXELS, burst.bullet, air_burst);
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
   soldiers too), the soldier dies in animation 13 with S_CRUSHMAN, is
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
