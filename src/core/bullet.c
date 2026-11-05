#include "core/bullet.h"
#include "core/explosion.h"
#include "core/shroud.h"
#include "core/world.h"

#include <math.h>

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

static void land(World *world, Side *side, Bullet *bullet)
{
    const Templates *templates = &world->data->templates;
    if (bullet->type == templates->special_ids[SPECIAL_ID_SPICE_BULLET]) {
        seed_spice(world, bullet->target_x / TILE_PIXELS, bullet->target_y / TILE_PIXELS);
    }
    /* DamageTiles (spec 8.4) is applied here by the combat milestone. */
    int hit = templates->bullets[bullet->type].hit_explosion;
    if (hit >= 0) {
        explosion_spawn(world, side->index, hit, (int32_t)bullet->target_x << 16, (int32_t)bullet->target_y << 16,
                        bullet->height, 0, 0, 0, 0);
    }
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
    /* Homing (flag bit 5) follows its target in the combat milestone; until
       then homing bullets fly straight to the target point. */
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
