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

static GameObject *unit_on_tile(World *world, int side, int x, int y)
{
    Side *owner = &world->sides[side];
    for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
        GameObject *object = side_object(owner, i);
        const Unit *unit = &object->as.unit;
        if (unit->flags & UNIT_AIR) continue;
        if ((unit->tile_x == x && unit->tile_y == y) || (unit->next_tile_x == x && unit->next_tile_y == y)) return object;
    }
    return NULL;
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
    bool air;
    bool air_capable;
    TargetSearch *out;
} UnitSearch;

static bool visit_ground_unit(World *world, int x, int y, void *context)
{
    UnitSearch *search = context;
    const MapCell *cell = map_cell(&world->map, x, y);
    if (!(cell->flags & OCCUPANCY_MASK)) return false;
    int occupant = (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK);
    if (world->diplomacy[search->side][occupant] != 1) return false;
    GameObject *object = unit_on_tile(world, occupant, x, y);
    if (object == NULL || object->as.unit.state == UNIT_STATE_DYING) return false;
    /* 0x4a1f8e: only a fully cloaked unit (bit 2) is skipped; one that is
       fading in can be targeted */
    if (object->as.unit.flags & UNIT_HIDDEN) return false;
    int px = x * TILE_PIXELS + 16, py = y * TILE_PIXELS + 16;
    if (!combat_in_range(search->x, search->y, px, py, search->range)) return false;
    search->out->x = object->as.unit.x >> 16;
    search->out->y = object->as.unit.y >> 16;
    search->out->index = object->index;
    search->out->side = (uint8_t)occupant;
    search->out->kind = OBJECT_UNIT;
    return true;
}

static bool visit_air_unit(World *world, int x, int y, void *context)
{
    UnitSearch *search = context;
    const MapCell *cell = map_cell(&world->map, x, y);
    if (!(cell->flags & CELL_DEATH_MARK)) return false;
    const Templates *templates = templates_of(world);
    int frigate = templates->special_ids[14];
    for (int s = 0; s < SIDE_COUNT; s++) {
        if (world->diplomacy[search->side][s] != 1) continue;
        Side *owner = &world->sides[s];
        for (uint16_t i = side_first(owner, OBJECT_UNIT); i != NO_OBJECT; i = side_object(owner, i)->next) {
            const Unit *unit = &side_object(owner, i)->as.unit;
            if (!(unit->flags & UNIT_AIR) || unit->template_index == frigate) continue;
            if (!((unit->next_tile_x == x || unit->tile_x == x) && (unit->next_tile_y == y || unit->tile_y == y))) continue;
            if (!combat_in_range(search->x, search->y, x * TILE_PIXELS + 16, y * TILE_PIXELS + 16, search->range)) continue;
            search->out->x = unit->x >> 16;
            search->out->y = unit->y >> 16;
            search->out->index = i;
            search->out->side = (uint8_t)s;
            search->out->kind = OBJECT_UNIT;
            return true;
        }
    }
    return false;
}

bool combat_find_enemy_unit(World *world, int side, int x, int y, int range, int primary, int secondary,
                            bool include_air, TargetSearch *out)
{
    out->index = NO_OBJECT;
    if (primary == NO_WEAPON && range == 0) return false;
    UnitSearch search = {side, x, y, range, false, false, out};
    if (range == 0) {
        int r1 = weapon_range(world, primary), r2 = weapon_range(world, secondary);
        search.range = r1 > r2 ? r1 : r2;
    }
    /* the walk stops once the leg length reaches 2r / 32 + 2 (0x4a16f9) */
    int legs = (2 * search.range / TILE_PIXELS + 1) * 2;
    if (spiral_search(world, x / TILE_PIXELS, y / TILE_PIXELS, legs, visit_ground_unit, &search)) return true;
    if (!include_air) return false;
    bool aa1 = weapon_anti_air(world, primary), aa2 = weapon_anti_air(world, secondary);
    if (!aa1 && !aa2) return false;
    int r1 = aa1 ? weapon_range(world, primary) : 0, r2 = aa2 ? weapon_range(world, secondary) : 0;
    search.range = r1 > r2 ? r1 : r2;
    legs = (2 * search.range / TILE_PIXELS + 1) * 2;
    return spiral_search(world, x / TILE_PIXELS, y / TILE_PIXELS, legs, visit_air_unit, &search);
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
    UnitSearch search = {side, x, y, range, false, false, out};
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

bool unit_guard_fire(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    if (unit->reload_countdown > 0) return true;
    if (template->primary_weapon == NO_WEAPON && template->secondary_weapon == NO_WEAPON) return false;
    if (unit->target_index != NO_OBJECT && unit->target_side != side->index) {
        GameObject *target = object_of(world, unit->target_side, unit->target_index);
        if (target != NULL && target->kind == OBJECT_UNIT) {
            int tx = target->as.unit.x >> 16, ty = target->as.unit.y >> 16;
            if (unit_can_attack_tile(world, object, tx / TILE_PIXELS, ty / TILE_PIXELS, (target->as.unit.flags & UNIT_AIR) != 0)) {
                unit_shoot(world, side, object, tx, ty, unit->target_index, unit->target_side, OBJECT_UNIT);
                return true;
            }
        } else if (target != NULL && target->kind == OBJECT_BUILDING
                   && templates_of(world)->buildings[target->as.building.template_index].kind == BUILDING_KIND_TURRET) {
            int tx = target->as.building.origin_x, ty = target->as.building.origin_y;
            if (unit_can_attack_tile(world, object, tx, ty, false)) {
                unit_shoot(world, side, object, tx * TILE_PIXELS + 16, ty * TILE_PIXELS + 16, unit->target_index,
                           unit->target_side, OBJECT_BUILDING);
                return true;
            }
        }
    }
    TargetSearch found;
    int x = unit->x >> 16, y = unit->y >> 16;
    if (combat_find_enemy_unit(world, side->index, x, y, 0, template->primary_weapon, template->secondary_weapon, true, &found)) {
        unit->target_side = found.side;
        unit->target_index = found.index;
        GameObject *target = object_of(world, found.side, found.index);
        if (target != NULL && unit_template(world, &target->as.unit)->special_kind == KIND_SANDWORM) {
            for (int s = 0; s < SIDE_COUNT; s++) {
                if (s != found.side && unit_on_tile(world, s, found.x / TILE_PIXELS, found.y / TILE_PIXELS) != NULL) return true;
            }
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
    if (world->diplomacy[victim_side][attacker_side] == 2) {
        world->diplomacy[victim_side][attacker_side] = 1;
        world->diplomacy[attacker_side][victim_side] = 1;
    }
}

void unit_kill(World *world, int side_index, uint16_t index, int killer_side, uint16_t killer_index, int animation)
{
    Side *side = &world->sides[side_index];
    GameObject *object = side_object(side, index);
    Unit *unit = &object->as.unit;
    if (object->kind != OBJECT_UNIT || unit->state == UNIT_STATE_DYING) return;
    const UnitTemplate *template = unit_template(world, unit);
    unit->attacker_side = (uint8_t)killer_side;
    unit->attacker_index = killer_index;
    side->units_lost++;
    side->units_lost_per_template[unit->template_index]++;
    if (killer_side >= 0 && killer_side < SIDE_COUNT && killer_side != side_index) {
        world->sides[killer_side].enemy_units_destroyed++;
        combat_neutral_becomes_hostile(world, side_index, killer_side);
    }
    if (side_index == world->local_side) {
        world_announce(world, side_index, MESSAGE_UNIT_LOST);
    }
    if ((unit->flags & (UNIT_CARRIED | UNIT_AIR)) == (UNIT_CARRIED | UNIT_AIR) && template->special_kind == KIND_CARRYALL
        && unit->target_index != NO_OBJECT) {
        unit_kill(world, side_index, unit->target_index, killer_side, killer_index, animation);   /* the cargo dies too */
    }
    unit_kill_body(world, side_index, index, killer_side, animation);
}

void unit_kill_body(World *world, int side_index, uint16_t index, int killer_side, int animation)
{
    /* KillUnit (0x485030): the counters and the "unit lost" voice belong
       to its callers */
    Side *side = &world->sides[side_index];
    GameObject *object = side_object(side, index);
    Unit *unit = &object->as.unit;
    if (object->kind != OBJECT_UNIT || unit->state == UNIT_STATE_DYING) return;
    const UnitTemplate *template = unit_template(world, unit);
    if (template->infantry) {
        /* a death animation 9..13, a random one of 9..12 when none was chosen */
        if (animation < ANIMATION_DEATH_FIRST || animation > ANIMATION_DEATH_LAST) {
            animation = (unit->animation_id >= ANIMATION_DEATH_FIRST && unit->animation_id <= ANIMATION_DEATH_LAST)
                      ? unit->animation_id : ANIMATION_DEATH_FIRST + (int)(rng_next(&world->rng) & 3);
        }
        unit_set_animation(world, unit, animation);
    }
    if (template->special_kind == KIND_CARRYALL) {
        /* 0x485103: a unit this carryall was sent for gets its old state back */
        for (int r = 0; r < CARRYALL_REQUEST_SLOTS; r++) {
            CarryallRequest *request = &side->requests[r];
            if (request->status != REQUEST_ASSIGNED || request->carrier != index) continue;
            if (request->unit != NO_OBJECT) unit_set_state(world, side_object(side, request->unit), request->saved_state);
            request->status = REQUEST_CANCELLED;
        }
    }
    int death = (int8_t)template->death_explosion;
    if (death >= 0) {
        /* EX_WHITEN1 on the ground and the death explosion at the unit's
           height, both drifting with the unit's speed along its facing;
           aircraft explosions keep moving (flag 0x1000) */
        uint32_t moving = (unit->flags & UNIT_AIR) ? EXPLOSION_MOVES : 0;
        int radius = (unit->step >> 11) & (TRIG_RADIUS_COUNT - 1);
        int32_t velocity_x = world->trig.sine[unit->facing & 31][radius];
        int32_t velocity_y = -world->trig.cosine[unit->facing & 31][radius];
        int whiten = templates_of(world)->special_ids[SPECIAL_ID_WHITEN];
        if (whiten != 0xff) {
            explosion_spawn(world, side_index, whiten, unit->x, unit->y, 0, moving, 0, velocity_x, velocity_y);
        }
        explosion_spawn_audible(world, side_index, death, unit->x, unit->y, unit->altitude, moving, 0, velocity_x, velocity_y);
    }
    if (template->infantry && unit->state != UNIT_STATE_ENTER_BUILDING) {
        /* one of the nine death cries */
        char cry[16];
        snprintf(cry, sizeof cry, "S_MANDYING%d", (int)(rng_next(&world->rng) % 9) + 1);
        int sound = uib_find_key(&world->data->samples, cry);
        if (sound >= 0) world_sound_at(world, sound, (unit->x >> 16) / TILE_PIXELS, (unit->y >> 16) / TILE_PIXELS);
    }
    unit->flags |= UNIT_CONSUMED;
    unit->selected = 0;
    unit->state = UNIT_STATE_DYING;    /* forced, as 0x4863a0 */
    unit->previous_state = 1;
    unit->waypoint_count = 0;
    /* the blast comes after the unit is marked dying (0x48535e before
       0x4853a2), so it cannot hit the dying unit again; the other order
       recursed without end when a saboteur or Sardaukar died */
    if (template->special_kind == KIND_SARDAUKAR || template->special_kind == KIND_SABOTEUR) {
        /* Sardaukar and saboteurs damage their tile as they die (SARDDEATH) */
        int blast = templates_of(world)->special_ids[SPECIAL_ID_SARDAUKAR_DEATH];
        if (blast != 0xff) {
            combat_damage_tiles(world, unit->tile_x * TILE_PIXELS, unit->tile_y * TILE_PIXELS, 0, blast, killer_side, NO_OBJECT);
        }
    }
}

/* ---- damage ---- */

static void damage_building(World *world, int victim_side, GameObject *object, int32_t damage, int firer_side,
                            uint16_t firer_index)
{
    Side *side = &world->sides[victim_side];
    Building *building = &object->as.building;
    const BuildingTemplate *template = &templates_of(world)->buildings[building->template_index];
    if (building->flags & (BUILDING_BUILD_UP_ANIMATION | BUILDING_SELL_ANIMATION)) return;
    if (firer_side != victim_side) {
        building->flags |= BUILDING_AGE_RESET;
        world_announce(world, victim_side, MESSAGE_UNDER_ATTACK);
    }
    if (damage >= building->hit_points && building->death_countdown == 0) {
        if (template->kind != BUILDING_KIND_WALL) world_announce(world, victim_side, MESSAGE_BUILDING_LOST);
        if (firer_side >= 0 && firer_side != victim_side) {
            combat_neutral_becomes_hostile(world, victim_side, firer_side);
            world->sides[firer_side].enemy_buildings_destroyed++;
        }
        building->attacker_side = (uint8_t)firer_side;
        building->attacker_index = firer_index;
        side->buildings_lost++;
        building_destroy(world, victim_side, object->index, false);
        return;
    }
    building->hit_points -= damage;
    if (building->hit_points < 0) building->hit_points = 0;
    if (building->hit_points < template->hit_points / 2 && (template->initial_flags & BUILDING_REAL)) {
        building->smoke_timer = (uint8_t)((rng_next(&world->rng) & 0x7f) + 0x40);
        building->smoke_emitters |= (uint32_t)rng_next(&world->rng);
    }
    building->attacker_side = (uint8_t)firer_side;
    building->attacker_index = firer_index;
}

/* The unit part of DamageTiles (0x485bf2 .. 0x485e9d). */
static void damage_unit(World *world, int victim_side, GameObject *object, int32_t damage, int warhead, int bullet_type,
                        int firer_side, uint16_t firer_index)
{
    Unit *unit = &object->as.unit;
    const UnitTemplate *template = unit_template(world, unit);
    const Templates *templates = templates_of(world);
    unit->flags |= UNIT_JUST_HIT;
    unit->ticks_since_hit = 0;
    if (damage >= unit->hit_points) {
        int animation = ANIMATION_DEATH_FIRST + world->data->armour.infantry_death[warhead];
        unit_kill(world, victim_side, object->index, firer_side, firer_index, animation);
        return;
    }
    unit->hit_points -= damage;
    bool quiet_bullet = bullet_type == templates->special_ids[SPECIAL_ID_QUIET_BULLET];
    bool foreign = firer_side >= 0 && firer_side < SIDE_COUNT;
    if (foreign && !quiet_bullet && world->diplomacy[victim_side][firer_side] == 2) {
        combat_neutral_becomes_hostile(world, victim_side, firer_side);
    }
    /* "harvester under attack" for the local side's harvester hit by a firer;
       the one-shot suppression bit swallows a single announcement */
    if (unit->flags & UNIT_SUPPRESS_HARVATTACK) {
        unit->flags &= ~(uint32_t)UNIT_SUPPRESS_HARVATTACK;
    } else if (template->special_kind == KIND_HARVESTER && victim_side == world->local_side && firer_index != NO_OBJECT) {
        world_announce(world, victim_side, MESSAGE_HARVESTER_ATTACKED);
    }
    if (!template->infantry && unit->hit_points < template->hit_points / 2) {
        unit->smoke_timer = (uint8_t)((rng_next(&world->rng) & 0x7f) + 0x40);
    }
    /* the first foreign attacker is remembered */
    if (unit->attacker_index == NO_OBJECT && !quiet_bullet && foreign && firer_side != victim_side) {
        unit->attacker_side = (uint8_t)firer_side;
        unit->attacker_index = firer_index;
    }
    /* the Deviator's bullet (flag 0x40) turns vehicles over to the firer for
       240 ticks, not on building cells; an already deviated unit keeps its
       first original side */
    if (bullet_type >= 0 && (templates->bullets[bullet_type].flags & BULLET_DEVIATES) && !template->infantry) {
        unit->flags &= ~(uint32_t)UNIT_JUST_HIT;
        if (!foreign || firer_side == victim_side
            || (map_cell(&world->map, unit->tile_x, unit->tile_y)->flags & CELL_BUILDING)) {
            unit->ticks_since_hit = 1;
            return;
        }
        if (!(unit->flags & UNIT_DEVIATED)) unit->original_side = (uint8_t)victim_side;
        int original = unit->original_side;
        uint16_t copy = unit_transfer_side(world, victim_side, object->index, firer_side, false);
        if (copy != NO_OBJECT) {
            Unit *deviated = &side_object(&world->sides[firer_side], copy)->as.unit;
            deviated->flags |= UNIT_DEVIATED;
            deviated->original_side = (uint8_t)original;
            deviated->deviation_timer = 240;
        }
    }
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

void combat_damage_tiles(World *world, int x, int y, int32_t height, int bullet_type, int firer_side, uint16_t firer_index)
{
    bool air_burst = (uint32_t)height > (6u << 16);    /* 0x48553a */
    const Templates *templates = templates_of(world);
    if (bullet_type < 0 || bullet_type >= MAX_BULLET_TEMPLATES) return;    /* "Invalid bulletType" */
    const BulletTemplate *bullet = &templates->bullets[bullet_type];
    int warhead = bullet->warhead;
    if (warhead >= 30) warhead = 0;
    int radius = world->data->armour.radius[warhead];
    const ArmourTable *armour = &world->data->armour;
    for (int s = 0; s < SIDE_COUNT; s++) {
        Side *side = &world->sides[s];
        if (!side->active) continue;
        uint16_t next;
        for (uint16_t i = air_burst ? NO_OBJECT : side_first(side, OBJECT_BUILDING); i != NO_OBJECT; i = next) {
            GameObject *object = side_object(side, i);
            next = object->next;
            const Building *building = &object->as.building;
            if (building->state == BUILDING_STATE_DYING) continue;
            const BuildingTemplate *template = &templates->buildings[building->template_index];
            int left = building->x >> 16, top = (building->y >> 16) - template->height_px;
            int right = left + template->width_px, bottom = building->y >> 16;
            if (x < left - radius || x > right + radius || y < top - radius || y > bottom + radius) continue;
            int32_t damage = (int32_t)((double)bullet->damage * armour->percent[warhead][template->armour_class] / 100.0);
            damage_building(world, s, object, damage, firer_side, firer_index);
        }
        for (uint16_t i = side_first(side, OBJECT_UNIT); i != NO_OBJECT; i = next) {
            GameObject *object = side_object(side, i);
            next = object->next;
            Unit *unit = &object->as.unit;
            if (unit->state == UNIT_STATE_DYING || unit->state == UNIT_STATE_ENTER_BUILDING || unit->state == UNIT_STATE_MOVE_TO_TILE) continue;
            if (((unit->flags & UNIT_AIR) != 0) != air_burst) continue;    /* 0x485a38: aircraft only by air bursts */
            if (unit->flags & (UNIT_CARRIED | UNIT_DELIVERY_CARRIER)) continue;
            if (abs((unit->x >> 16) - x) >= radius || abs((unit->y >> 16) - y) >= radius) continue;
            const UnitTemplate *template = unit_template(world, unit);
            int32_t damage = (int32_t)((double)bullet->damage * armour->percent[warhead][template->armour_class] / 100.0);
            damage_unit(world, s, object, damage, warhead, bullet_type, firer_side, firer_index);
        }
    }
    wear_ground(world, x / TILE_PIXELS, y / TILE_PIXELS, bullet, air_burst);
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

void unit_cloak_tick(World *world, int side, Unit *unit, int x, int y)
{
    if (!(unit->flags & UNIT_CAN_CLOAK) && unit->cloak_timer == 0) {
        unit->flags &= ~(uint32_t)UNIT_HIDDEN;
        return;
    }
    if ((unit->flags & UNIT_HIDDEN) && side != world->local_side) unit->selected = 0;
    if (unit->cloak_timer > 0) unit->cloak_timer--;
    if (unit->cloak_timer > 0) return;
    const UnitTemplate *template = unit_template(world, unit);
    bool stay_visible = false;
    if (unit->flags & UNIT_HIDDEN) {
        bool fresh_hit = unit->ticks_since_hit < 5;
        bool special_state = unit->state == STATE_SELF_DESTRUCT || unit->state == STATE_THUMPER;
        if (fresh_hit || special_state || enemy_nearby(world, x, y, side)) {
            unit->flags &= ~(uint32_t)UNIT_HIDDEN;      /* decloak 0x487800 */
            unit->cloak_timer = CLOAK_TRANSITION;
            stay_visible = true;
        }
    } else if (enemy_nearby(world, x, y, side)) {
        stay_visible = true;
    }
    if (unit->hit_points < template->hit_points / 3 && (unit->flags & UNIT_HIDDEN)) {
        unit->flags &= ~(uint32_t)UNIT_HIDDEN;
        unit->cloak_timer = CLOAK_TRANSITION;
        return;
    }
    if (stay_visible || (unit->flags & UNIT_HIDDEN)) return;
    if (unit->ticks_since_hit < 5 || unit->state == STATE_SELF_DESTRUCT || unit->state == STATE_THUMPER) return;
    if (unit->ticks_since_shot <= (template->rate_of_fire >> 3) + 1) return;
    if (unit->state == UNIT_STATE_WAIT_CARRYALL || unit->state == 19) return;
    unit->flags |= UNIT_HIDDEN;        /* cloak 0x4877c0 */
    unit->cloak_timer = CLOAK_TRANSITION;
}

/* ---- crushing ---- */

void combat_crush_check(World *world, Side *side, GameObject *object)
{
    Unit *unit = &object->as.unit;
    const MapCell *cell = map_cell(&world->map, unit->tile_x, unit->tile_y);
    if (!(cell->flags & CELL_VEHICLE_OR_BUILDING) || (cell->flags & CELL_BUILDING)) {
        unit->flags &= ~(uint32_t)UNIT_UNDER_VEHICLE;
        return;
    }
    unit->flags |= UNIT_UNDER_VEHICLE;
    /* 0x487c90: a unit of the cell's occupant side on the same tile whose
       centre is within 16 pixels (Chebyshev) crushes the soldier; the
       original tests neither the crusher byte nor the diplomacy */
    int occupant = (int)(cell->flags & CELL_OCCUPANT_SIDE_MASK);
    Side *other = &world->sides[occupant];
    for (uint16_t i = side_first(other, OBJECT_UNIT); i != NO_OBJECT; i = side_object(other, i)->next) {
        if (occupant == side->index && i == object->index) continue;
        const Unit *vehicle = &side_object(other, i)->as.unit;
        if (vehicle->tile_x != unit->tile_x || vehicle->tile_y != unit->tile_y) continue;
        int dx = abs((vehicle->x >> 16) - (unit->x >> 16)), dy = abs((vehicle->y >> 16) - (unit->y >> 16));
        if ((dx > dy ? dx : dy) >= 16) continue;
        unit_kill(world, side->index, object->index, occupant, i, ANIMATION_DEATH_LAST);
        world_sound_at(world, 40, unit->tile_x, unit->tile_y);    /* S_CRUSHMAN */
        return;
    }
}
