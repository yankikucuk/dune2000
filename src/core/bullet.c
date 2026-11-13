#include "core/bullet.h"
#include "core/building.h"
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
    /* 0x43e4b7..0x43e5bd: the start and the target are 16-bit words (the
       target kept at +0x1c / +0x1e), so a coordinate off the map's left or
       top edge counts as 65536 less a few pixels; the start becomes the
       16.16 position, and the offset is the target word less that
       position's pixel (divided toward zero). The squares add up in 32
       bits; a sum that wraps negative has no square root, and __ftol
       (0x4acdb0) turns the NaN into 0, a distance of 0. */
    uint16_t from_x = (uint16_t)x, from_y = (uint16_t)y;
    uint16_t to_x = (uint16_t)target_x, to_y = (uint16_t)target_y;
    int32_t position_x = (int32_t)((uint32_t)from_x << 16);
    int32_t position_y = (int32_t)((uint32_t)from_y << 16);
    int32_t dx = (int32_t)to_x - position_x / 65536;
    int32_t dy = (int32_t)to_y - position_y / 65536;
    int32_t square_sum = (int32_t)((uint32_t)dx * (uint32_t)dx + (uint32_t)dy * (uint32_t)dy);
    int32_t distance = square_sum < 0 ? 0 : (int32_t)sqrt((double)square_sum);
    if (distance == 0 && !(template->flags & BULLET_DROPPED)) {
        /* 0x43e628 .. 0x43e76f: the slot was taken from the free list
           first (0x43e4a8) and is neither linked nor given back: it leaks */
        side_leak_free_slot(side);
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
    /* 0x43e5d5..0x43e608: steps = (distance << 16) / speed, a 32-bit shift
       and a signed division; a sonic bullet takes (range << 16) / speed,
       unsigned. A speed of 0 would divide by zero in the original. */
    if (speed != 0 && (bullet->flags & BULLET_SOUND)) {
        bullet->steps = (int32_t)(((uint32_t)template->range << 16) / (uint32_t)speed);
    } else if (speed != 0) {
        bullet->steps = (int32_t)((uint32_t)distance << 16) / speed;
    } else {
        bullet->steps = 0;
    }
    if (distance != 0) {
        /* 0x43e63d: speed * dx is a 32-bit product, then a signed division */
        bullet->velocity_x = (int32_t)((uint32_t)speed * (uint32_t)dx) / distance;
        bullet->velocity_y = (int32_t)((uint32_t)speed * (uint32_t)dy) / distance;
    }
    bullet->firer_index = firer_index;
    bullet->target_index = target_index;
    bullet->type = (uint8_t)type;
    bullet->target_side = (uint8_t)target_side;
    bullet->owner_side = (uint8_t)side_index;
    bullet->class_byte = template->class_byte;
    bullet->target_x = to_x;
    bullet->target_y = to_y;
    bullet->start_delay = start_delay;
    bullet->x = position_x;
    bullet->y = position_y;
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
    /* 0x43e6c8: a homing bullet's steps are doubled only now, after the
       ballistic fall speed was taken from the single count (0x43e657) */
    if (bullet->flags & BULLET_HOMING) {
        bullet->steps *= 2;
    }
    /* 0x43e6d8..0x43e73c: +0x44, +0x45 and +0x46 all hold the direction
       frame dir / (32 / frames), the unit the homing turn works in; a
       bullet of one frame or a spinning one keeps 0 in all three */
    int32_t frames = world->data->templates.bullet_facing_frames[type];
    if (frames > 1 && !(bullet->flags & BULLET_SPINS)) {
        int32_t direction_frame = (int32_t)facing_towards(from_x, from_y, to_x, to_y) / (32 / frames);   /* the words (0x43e6ea) */
        bullet->frame = (uint8_t)direction_frame;
        bullet->facing = (uint8_t)direction_frame;
        bullet->previous_facing = bullet->facing;
    }
    return index;
}

static bool cell_has_spice(const Map *map, int x, int y)
{
    return map_contains(map, x, y) && (map_cell((Map *)map, x, y)->flags & CELL_SPICE_MASK) != 0;
}

/* Spice landing of the SpiceExpl bullet (0x4849c7..0x484b4b): the cell
   becomes tile 0x31a with its wear cleared, thick spice when it and its
   eight neighbours all hold spice, else thin spice with its radar pixel
   repainted; then the spice tiles of the 3 x 3 block are fitted anew
   (0x4368e0). "Spice falling onto non-sandy surface" (0x484a04) ends the
   original through 0x412d70; the port goes on (docs/KNOWN-DIFFERENCES.md). */
static void seed_spice(World *world, int tile_x, int tile_y)
{
    Map *map = &world->map;
    if (!map_contains(map, tile_x, tile_y)) return;
    MapCell *cell = map_cell(map, tile_x, tile_y);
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
        /* SetPixelOnRadar8 / 16 with the spice colour 0x5102e8 / 0x510400 */
        radar_set_pixel_colour(&world->radar, map, tile_x, tile_y, world->radar.colours.spice);
    }
    spice_redraw_tiles(world, tile_x - 1, tile_y - 1, tile_x + 1, tile_y + 1);
}

static bool outside_map(const World *world, int32_t x, int32_t y)
{
    return x < 0 || y < 0 || (x / 65536) / TILE_PIXELS >= world->map.width || (y / 65536) / TILE_PIXELS >= world->map.height;
}

/* The hit explosion of a bullet with its template's sound at the
   explosion's tile; false when the template has none. */
static void hit_explosion(World *world, int side, const Bullet *bullet, int x, int y, int32_t height)
{
    int hit = world->data->templates.bullets[bullet->type].hit_explosion;
    if (hit < 0) return;
    world_sound_at(world, world->data->templates.explosions[hit].sound, x / TILE_PIXELS, y / TILE_PIXELS);
    explosion_spawn(world, side, hit, x << 16, y << 16, height, 0, 0, 0, 0);
}

/* A burst at the bullet's own position (the wall path 0x48421c and the
   homing hit 0x4847c8): the damage carries the Deviator bit and the hit
   explosion keeps the bullet's 16.16 height. */
static void burst_here(World *world, Side *side, const Bullet *bullet)
{
    int x = bullet->x / 65536, y = bullet->y / 65536;
    combat_damage_tiles_deviating(world, x, y, bullet->height, bullet->type, side->index, bullet->firer_index,
                                  (bullet->flags & BULLET_DEVIATES) != 0);
    hit_explosion(world, side->index, bullet, x, y, bullet->height);
}

/* The landing of a straight or dropped bullet (0x48494f..0x484c08). Off
   the map it vanishes silently; spice bullets seed spice at the target;
   the damage applies only when the target tile lies on the map; the hit
   explosion goes to the target with the height in pixels passed as a
   16.16 value, so it sits at about height 0 (kept as in the original). */
static void land(World *world, Side *side, Bullet *bullet)
{
    if (outside_map(world, bullet->x, bullet->y)) return;
    const Templates *templates = &world->data->templates;
    if (bullet->type == templates->special_ids[SPECIAL_ID_SPICE_BULLET]) {
        seed_spice(world, bullet->target_x / TILE_PIXELS, bullet->target_y / TILE_PIXELS);
    }
    if (bullet->target_x / TILE_PIXELS < world->map.width && bullet->target_y / TILE_PIXELS < world->map.height) {
        combat_damage_tiles_deviating(world, bullet->target_x, bullet->target_y, bullet->height, bullet->type, side->index,
                                      bullet->firer_index, (bullet->flags & BULLET_DEVIATES) != 0);
    }
    hit_explosion(world, side->index, bullet, bullet->target_x, bullet->target_y, bullet->height / 65536);
}

/* 0x4845ba: `allowance` single steps towards the wanted facing, each the
   shorter way round and counter-clockwise on a tie. */
static int turn_missile(int current, int wanted, int frames, int allowance)
{
    for (int i = 0; i < allowance; i++) {
        if (current == wanted) continue;
        int clockwise = (wanted + frames - current) % frames;
        int counter = (current - wanted + frames) % frames;
        current = clockwise < counter ? (current + frames + 1) % frames : (current + frames - 1) % frames;
    }
    return current;
}

/* The 8-pixel block of a 16.16 coordinate as 0x484743 forms it. */
static int32_t block_of(int32_t fixed)
{
    return ((fixed + 4) / 8) / 65536;
}

/* Homing missiles (BulletTick 0x484379..0x48488e). A living target
   lends its position and altitude (a target found dying is copied once
   more and then let go). The missile turns towards it by an allowance
   that shrinks with the squared tile distance, flies one step, leaves
   when it is off the map, climbs or sinks half-way to a non-zero target
   altitude (at most 2 pixels), and bursts where it is once its steps are
   used up or it reaches the target's 8-pixel block. */
static bool homing_tick(World *world, Side *side, Bullet *bullet)
{
    const Templates *templates = &world->data->templates;
    int32_t target_altitude = 0;
    if (bullet->target_index != NO_OBJECT && bullet->target_side != NO_SIDE && bullet->target_side < SIDE_COUNT) {
        const GameObject *target = side_object(&world->sides[bullet->target_side], bullet->target_index);
        if (target->kind == OBJECT_UNIT) {
            bullet->target_x = (uint16_t)(target->as.unit.x / 65536);
            bullet->target_y = (uint16_t)(target->as.unit.y / 65536);
            target_altitude = target->as.unit.altitude;
            if (target->as.unit.state == UNIT_STATE_DYING) {
                bullet->target_index = NO_OBJECT;
                bullet->target_side = NO_SIDE;
            }
        }
    }
    int frames = templates->bullet_facing_frames[bullet->type];
    if (frames <= 0) frames = 1;
    bullet->speed = templates->bullets[bullet->type].speed;
    int32_t target_x = (int32_t)bullet->target_x << 16, target_y = (int32_t)bullet->target_y << 16;
    int dx = (target_x / 65536) / TILE_PIXELS - (bullet->x / 65536) / TILE_PIXELS;
    int dy = (target_y / 65536) / TILE_PIXELS - (bullet->y / 65536) / TILE_PIXELS;
    int distance = dx * dx + dy * dy;
    int allowance = distance > 16 ? 1 : distance > 14 ? 2 : distance > 12 ? 3 : distance > 10 ? 4 : distance > 8 ? 6 : distance > 6 ? 8 : 32;
    int angle = trig_angle((bullet->x - target_x) / 65536, (target_y - bullet->y) / 65536);
    int wanted = angle / (0x1000 / frames);
    int current = turn_missile(bullet->facing, wanted, frames, allowance);
    /* 0x48460b: a half turn against last tick's facing (constant 16)
       makes the missile burst on its next step */
    if (abs(bullet->previous_facing - current) == 16 && bullet->steps != 0) bullet->steps = 1;
    bullet->facing = bullet->previous_facing = (uint8_t)current;
    bullet->frame = (uint8_t)((bullet->flags & BULLET_SPINS) ? (bullet->frame + 1) % frames : current);
    /* 0x48465b: entry ((32 / frames) * facing << 9) + (speed << 5) / 0x10000
       of the offset tables */
    uint32_t entry = ((uint32_t)((uint8_t)(32 / frames) * current) << 9) + (uint32_t)((int32_t)((uint32_t)bullet->speed << 5) / 65536);
    bullet->x += trig_entry(&world->trig, false, entry);
    bullet->y -= trig_entry(&world->trig, true, entry);
    if (outside_map(world, bullet->x, bullet->y)) return false;
    if (target_altitude != 0) {
        int32_t climb = (target_altitude - bullet->height) / 2;
        if (climb > 2 << 16) climb = 2 << 16;
        if (climb < -(2 << 16)) climb = -(2 << 16);
        bullet->height += climb;
    }
    int32_t steps = bullet->steps--;
    if (steps != 0 && (block_of(target_x) != block_of(bullet->x) || block_of(target_y) != block_of(bullet->y))) return true;
    burst_here(world, side, bullet);
    return false;
}

/* 0x48410d: the firer is forgotten once its record is dying or holds
   anything but a unit or a building. */
static void forget_dead_firer(Side *side, Bullet *bullet)
{
    if (bullet->firer_index == NO_OBJECT) return;
    const GameObject *firer = side_object(side, bullet->firer_index);
    bool alive = (firer->kind == OBJECT_UNIT && firer->as.unit.state != UNIT_STATE_DYING)
              || (firer->kind == OBJECT_BUILDING && firer->as.building.state != BUILDING_STATE_DYING);
    if (!alive) bullet->firer_index = NO_OBJECT;
}

/* A dropped bullet (bit 8, 0x4848b3..0x48494a) falls under gravity onto
   its own position. On the ground a bouncing one (bit 10) draws a number
   first and bounces back up with half its speed when that number & 3 is
   not 1 and it falls faster than 6553.6, its height staying below 0;
   otherwise it lands at height 0. True when it landed. */
static bool fall(World *world, Bullet *bullet)
{
    bullet->vertical_velocity += GRAVITY;
    bullet->target_x = (uint16_t)(bullet->x / 65536);
    bullet->target_y = (uint16_t)(bullet->y / 65536);
    bullet->height -= bullet->vertical_velocity;
    if (bullet->height > 0) return false;
    if (bullet->flags & BULLET_BOUNCES) {
        uint32_t roll = rng_next(&world->rng);
        if ((roll & 3) != 1 && (double)bullet->vertical_velocity > 6553.6) {
            bullet->vertical_velocity = -(bullet->vertical_velocity / 2);
            return false;
        }
    }
    bullet->height = 0;
    return true;
}

bool bullet_tick(World *world, Side *side, GameObject *object)
{
    Bullet *bullet = &object->as.bullet;
    forget_dead_firer(side, bullet);
    if (bullet->start_delay != 0) {
        bullet->start_delay--;
        return true;
    }
    if (outside_map(world, bullet->x, bullet->y)) return false;
    const BulletTemplate *template = &world->data->templates.bullets[bullet->type];
    if ((bullet->flags & BULLET_DETONATES_ON_WALL)
        && (map_cell(&world->map, (bullet->x / 65536) / TILE_PIXELS, (bullet->y / 65536) / TILE_PIXELS)->flags & CELL_WALL_ORIGIN)) {
        burst_here(world, side, bullet);
        return false;
    }
    /* a sound wave damages along the second half of its range, without
       the Deviator bit (0x4842d9): its total steps are (range << 16) /
       speed in unsigned 32-bit arithmetic. A speed of 0 divides by zero in
       the original; the port skips the damage (awaiting decision). */
    if ((bullet->flags & BULLET_SOUND) && template->speed != 0
        && (uint32_t)bullet->steps * 2 < ((uint32_t)template->range << 16) / (uint32_t)template->speed) {
        combat_damage_tiles(world, bullet->x / 65536, bullet->y / 65536, bullet->height, bullet->type, side->index,
                            bullet->firer_index);
    }
    if (bullet->flags & BULLET_TRAIL) {
        /* 0x484326: the trail gets whole pixels, which the allocator
           shifts left by 16 */
        explosion_spawn(world, side->index, template->trail_explosion, (bullet->x / 65536) << 16,
                        (bullet->y / 65536) << 16, bullet->height, 0, 0, 0, 0);
    }
    if (bullet->flags & BULLET_HOMING) return homing_tick(world, side, bullet);
    if (bullet->flags & BULLET_SPINS) {
        int32_t frames = world->data->templates.bullet_facing_frames[bullet->type];
        bullet->frame = (uint8_t)(frames > 0 ? (bullet->frame + 1) % frames : 0);
    }
    bool landed;
    if (bullet->flags & BULLET_DROPPED) {
        landed = fall(world, bullet);
    } else {
        /* 0x484c57: a straight bullet lands on the tick after its last step, without moving */
        landed = bullet->steps == 0;
        if (!landed) bullet->steps--;
    }
    if (landed) {
        land(world, side, bullet);
        return false;
    }
    if (bullet->flags & BULLET_BALLISTIC) {
        bullet->vertical_velocity += GRAVITY;
        bullet->height -= bullet->vertical_velocity;
    }
    bullet->x += bullet->velocity_x;
    bullet->y += bullet->velocity_y;
    return true;
}
