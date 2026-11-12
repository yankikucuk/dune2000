#include "core/bullet.h"
#include "core/combat.h"
#include "core/explosion.h"
#include "core/shroud.h"
#include "core/unit.h"
#include "core/world.h"

#include <math.h>
#include <stdlib.h>

#define MAX_BULLET_TYPES 64
#define DEFAULT_HEIGHT (6 << 16)
#define GRAVITY 0x2000
#define SPICE_TILE 0x31a
#define SPICE_THIN_FLAGS 0x200000u
#define SPICE_THICK_FLAGS 0x400000u

uint16_t bullet_spawn(World *world, int side_index, int type, int start_delay, uint16_t firer_index,
                      int x, int y, int target_x, int target_y, uint16_t target_index, int target_side)
{
    if (type < 0 || type >= MAX_BULLET_TYPES) {
        return NO_OBJECT;
    }
    Side *side = &world->sides[side_index];
    const BulletTemplate *template = &world->data->templates.bullets[type];
    int dx = target_x - x;
    int dy = target_y - y;
    int distance = (int)sqrt((double)dx * dx + (double)dy * dy);
    if (distance == 0 && !(template->flags & BULLET_DROPPED)) {
        return NO_OBJECT;
    }
    uint16_t index = side_allocate(side, OBJECT_BULLET);
    if (index == NO_OBJECT) {
        return NO_OBJECT;
    }
    Bullet *bullet = &side_object(side, index)->as.bullet;
    int32_t speed = template->speed;
    bullet->speed = speed;
    bullet->flags = template->flags;
    if (bullet->flags & (BULLET_BALLISTIC | BULLET_DROPPED)) {
        bullet->flags |= BULLET_ARC;
    }
    int32_t range_for_steps = (bullet->flags & BULLET_SOUND) ? template->range : distance;
    bullet->steps = speed > 0 ? (int32_t)(((int64_t)range_for_steps << 16) / speed) : 0;
    if (bullet->flags & BULLET_HOMING) {
        bullet->steps *= 2;
    }
    if (distance > 0) {
        bullet->velocity_x = (int32_t)((int64_t)speed * dx / distance);
        bullet->velocity_y = (int32_t)((int64_t)speed * dy / distance);
    }
    bullet->firer_index = firer_index;
    bullet->target_index = target_index;
    bullet->type = (uint8_t)type;
    bullet->target_side = (uint8_t)target_side;
    bullet->owner_side = (uint8_t)side_index;
    bullet->class_byte = template->class_byte;
    bullet->target_x = (uint16_t)target_x;
    bullet->target_y = (uint16_t)target_y;
    bullet->start_delay = start_delay;
    bullet->x = x << 16;
    bullet->y = y << 16;
    bullet->height = DEFAULT_HEIGHT;
    if (bullet->flags & BULLET_DROPPED) {
        /* released from the firer's altitude (ornithopter bombs) */
        bullet->height = 0;
        if (firer_index != NO_OBJECT && side_object(side, firer_index)->kind == OBJECT_UNIT) {
            bullet->height = side_object(side, firer_index)->as.unit.altitude;
        }
        bullet->vertical_velocity = 0;
    } else if (bullet->flags & BULLET_BALLISTIC) {
        bullet->vertical_velocity = -((bullet->steps << 13) >> 1);
    }
    int32_t frames = world->data->templates.bullet_facing_frames[type];
    if (frames > 1 && !(bullet->flags & BULLET_SPINS)) {
        bullet->facing = (uint8_t)facing_towards(x, y, target_x, target_y);
        bullet->previous_facing = bullet->facing;
        bullet->frame = (uint8_t)(bullet->facing / (32 / frames));
    }
    return index;
}

static bool cell_has_spice(const Map *map, int x, int y)
{
    return map_contains(map, x, y) && (map_cell((Map *)map, x, y)->flags & CELL_SPICE_MASK) != 0;
}

/* Spice landing of the SpiceExpl bullet (0x4849e0..0x484b2a). */
static void seed_spice(World *world, int tile_x, int tile_y)
{
    Map *map = &world->map;
    if (!map_contains(map, tile_x, tile_y)) {
        return;
    }
    MapCell *cell = map_cell(map, tile_x, tile_y);
    /* "Spice falling onto non-sandy surface" is a warning only */
    bool surrounded = cell_has_spice(map, tile_x, tile_y);
    for (int dy = -1; dy <= 1 && surrounded; dy++) {
        for (int dx = -1; dx <= 1 && surrounded; dx++) {
            surrounded = cell_has_spice(map, tile_x + dx, tile_y + dy);
        }
    }
    cell->tile = SPICE_TILE;
    cell->concrete_damage = 0;
    if (surrounded) {
        cell->flags = (cell->flags & ~0x300000u) | SPICE_THICK_FLAGS;
    } else {
        cell->flags = (cell->flags & ~0x500000u) | SPICE_THIN_FLAGS;
    }
    radar_set_pixel(&world->radar, map, tile_x, tile_y);
}

static bool outside_map(const World *world, const Bullet *bullet);

static void land(World *world, Side *side, Bullet *bullet)
{
    const Templates *templates = &world->data->templates;
    if (bullet->type == templates->special_ids[SPECIAL_ID_SPICE_BULLET]) {
        seed_spice(world, bullet->target_x / TILE_PIXELS, bullet->target_y / TILE_PIXELS);
    }
    combat_damage_tiles_deviating(world, bullet->target_x, bullet->target_y, bullet->height, bullet->type, side->index,
                                  bullet->firer_index, (bullet->flags & BULLET_DEVIATES) != 0);
    int hit = templates->bullets[bullet->type].hit_explosion;
    if (hit >= 0) {
        explosion_spawn_audible(world, side->index, hit, (int32_t)bullet->target_x << 16, (int32_t)bullet->target_y << 16,
                        bullet->height, 0, 0, 0, 0);
    }
}

/* Homing missiles (spec 8.5 step 4): follow the target, turn by a facing
   allowance that shrinks with the distance, hit on the target's 8-pixel block. */
static bool homing_tick(World *world, Side *side, Bullet *bullet)
{
    int32_t frames = world->data->templates.bullet_facing_frames[bullet->type];
    if (frames <= 0) frames = 1;
    int32_t target_altitude = 0;
    if (bullet->target_index != NO_OBJECT && bullet->target_side < SIDE_COUNT) {
        GameObject *target = side_object(&world->sides[bullet->target_side], bullet->target_index);
        if (target->kind == OBJECT_UNIT && target->as.unit.state != UNIT_STATE_DYING) {
            bullet->target_x = (uint16_t)(target->as.unit.x >> 16);
            bullet->target_y = (uint16_t)(target->as.unit.y >> 16);
            target_altitude = target->as.unit.altitude;
        } else {
            bullet->target_index = NO_OBJECT;
        }
    }
    int x = bullet->x >> 16, y = bullet->y >> 16;
    int dx = (bullet->target_x - x) / TILE_PIXELS, dy = (bullet->target_y - y) / TILE_PIXELS;
    int distance = dx * dx + dy * dy;
    int allowance = distance > 16 ? 1 : distance > 14 ? 2 : distance > 12 ? 3 : distance > 10 ? 4 : distance > 8 ? 6 : distance > 6 ? 8 : 32;
    int wanted = (trig_angle(x - bullet->target_x, bullet->target_y - y) * frames / 4096) % frames;
    int current = bullet->facing % frames;
    int diff = ((wanted - current) % frames + frames) % frames;
    if (diff > frames / 2) diff -= frames;
    if (abs(diff) == frames / 2 && current == bullet->previous_facing) {
        bullet->steps = 1;    /* a 180 degree flip */
    }
    if (diff > allowance) diff = allowance;
    if (diff < -allowance) diff = -allowance;
    bullet->previous_facing = bullet->facing;
    bullet->facing = (uint8_t)(((current + diff) % frames + frames) % frames);
    bullet->frame = bullet->facing;
    int facing32 = bullet->facing * 32 / frames;
    int radius = (bullet->speed >> 11) & 511;
    bullet->x += world->trig.sine[facing32 & 31][radius];
    bullet->y -= world->trig.cosine[facing32 & 31][radius];
    int32_t climb = (target_altitude - bullet->height) / 2;
    if (climb > 2 << 16) climb = 2 << 16;
    if (climb < -(2 << 16)) climb = -(2 << 16);
    bullet->height += climb;
    bool arrived = bullet->steps <= 0
                || (((bullet->x >> 16) >> 3) == (bullet->target_x >> 3) && ((bullet->y >> 16) >> 3) == (bullet->target_y >> 3));
    bullet->steps--;
    if (arrived) {
        bullet->target_x = (uint16_t)(bullet->x >> 16);
        bullet->target_y = (uint16_t)(bullet->y >> 16);
        land(world, side, bullet);
        return false;
    }
    return !outside_map(world, bullet);
}

static bool outside_map(const World *world, const Bullet *bullet)
{
    int x = bullet->x >> 16;
    int y = bullet->y >> 16;
    return x < 0 || y < 0 || x >= world->map.width * TILE_PIXELS || y >= world->map.height * TILE_PIXELS;
}

bool bullet_tick(World *world, Side *side, GameObject *object)
{
    Bullet *bullet = &object->as.bullet;
    if (bullet->firer_index != NO_OBJECT) {
        const GameObject *firer = side_object(side, bullet->firer_index);
        bool dead = (firer->kind == OBJECT_UNIT && firer->as.unit.state == 17)
                 || (firer->kind == OBJECT_BUILDING && firer->as.building.state == 17)
                 || firer->kind == OBJECT_FREE;
        if (dead) {
            bullet->firer_index = NO_OBJECT;
        }
    }
    if (bullet->start_delay > 0) {
        bullet->start_delay--;
        return true;
    }
    if (outside_map(world, bullet)) {
        return false;
    }
    const BulletTemplate *template = &world->data->templates.bullets[bullet->type];
    if (bullet->flags & BULLET_DETONATES_ON_WALL) {
        const MapCell *cell = map_cell(&world->map, (bullet->x >> 16) / TILE_PIXELS, (bullet->y >> 16) / TILE_PIXELS);
        if (cell->flags & CELL_WALL_ORIGIN) {
            bullet->target_x = (uint16_t)(bullet->x >> 16);
            bullet->target_y = (uint16_t)(bullet->y >> 16);
            land(world, side, bullet);
            return false;
        }
    }
    if (bullet->flags & BULLET_TRAIL) {
        explosion_spawn(world, side->index, template->trail_explosion, bullet->x, bullet->y, bullet->height, 0, 0, 0, 0);
    }
    if ((bullet->flags & BULLET_SOUND) && bullet->steps * 2 < ((int64_t)template->range << 16) / (bullet->speed > 0 ? bullet->speed : 1)) {
        combat_damage_tiles(world, bullet->x >> 16, bullet->y >> 16, bullet->height, bullet->type, side->index, bullet->firer_index);
    }
    if (bullet->flags & BULLET_HOMING) {
        return homing_tick(world, side, bullet);
    }
    if (bullet->flags & BULLET_SPINS) {
        int32_t frames = world->data->templates.bullet_facing_frames[bullet->type];
        bullet->frame = (uint8_t)(frames > 0 ? (bullet->frame + 1) % frames : 0);
    }
    bool landed = false;
    if (bullet->flags & BULLET_DROPPED) {
        bullet->vertical_velocity += GRAVITY;
        bullet->height -= bullet->vertical_velocity;
        bullet->target_x = (uint16_t)(bullet->x >> 16);
        bullet->target_y = (uint16_t)(bullet->y >> 16);
        if (bullet->height <= 0) {
            bullet->height = 0;
            if ((bullet->flags & BULLET_BOUNCES) && bullet->vertical_velocity > 6553 && (rng_next(&world->rng) & 3) != 0) {
                bullet->vertical_velocity = -bullet->vertical_velocity / 2;
            } else {
                landed = true;
            }
        }
    } else {
        if (bullet->flags & BULLET_BALLISTIC) {
            bullet->vertical_velocity += GRAVITY;
            bullet->height -= bullet->vertical_velocity;
        }
        bullet->steps--;
        if (bullet->steps <= 0) {
            landed = true;
        }
    }
    bullet->x += bullet->velocity_x;
    bullet->y += bullet->velocity_y;
    if (landed) {
        land(world, side, bullet);
        return false;
    }
    return !outside_map(world, bullet);
}
