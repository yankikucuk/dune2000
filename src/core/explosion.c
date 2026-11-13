#include "core/explosion.h"
#include "core/world.h"

#define MAX_EXPLOSION_TYPES 64
#define DEAD_UNIT_STATE 17
#define MUZZLE_PATTERN_TICKS 8

uint16_t explosion_spawn(World *world, int side_index, int type, int32_t x, int32_t y, int32_t height,
                         uint32_t flags_xor, int delay, int32_t velocity_x, int32_t velocity_y)
{
    if (type < 0 || type >= MAX_EXPLOSION_TYPES) {
        return NO_OBJECT;    /* "explosionType >= kMaxAllowableExplosionTypes" */
    }
    Side *side = &world->sides[side_index];
    uint16_t index = side_allocate(side, OBJECT_EXPLOSION);
    if (index == NO_OBJECT) {
        return NO_OBJECT;
    }
    Explosion *explosion = &side_object(side, index)->as.explosion;
    explosion->type = (uint8_t)type;
    explosion->frame = 0;
    explosion->flags = world->data->templates.explosion_default_flags[type] ^ flags_xor;
    explosion->delay = (flags_xor & EXPLOSION_FRAME_HOLD) ? (uint8_t)delay : 0;
    explosion->attached_unit = NO_OBJECT;
    /* 0x43e872 / 0x43e87c: (uint32_t)(uint16_t)pixels << 16 */
    explosion->x = (int32_t)((uint32_t)(uint16_t)((uint32_t)x >> 16) << 16);
    explosion->y = (int32_t)((uint32_t)(uint16_t)((uint32_t)y >> 16) << 16);
    explosion->height = height;
    if (explosion->flags & EXPLOSION_MOVES) {
        explosion->velocity_x = velocity_x;
        explosion->velocity_y = velocity_y;
    }
    return index;
}

uint16_t explosion_spawn_audible(World *world, int side_index, int type, int32_t x, int32_t y, int32_t height,
                                 uint32_t flags_xor, int delay, int32_t velocity_x, int32_t velocity_y)
{
    uint16_t index = explosion_spawn(world, side_index, type, x, y, height, flags_xor, delay, velocity_x, velocity_y);
    if (type >= 0 && type < MAX_EXPLOSION_TYPES) {
        world_sound_at(world, world->data->templates.explosions[type].sound, (x >> 16) / TILE_PIXELS, (y >> 16) / TILE_PIXELS);
    }
    return index;
}

static int32_t decay_velocity(int32_t velocity)
{
    /* velocity *= 0.92 (double constant 0x4d40c8), truncated towards zero by _ftol */
    return (int32_t)((double)velocity * 0.92);
}

bool explosion_tick(World *world, Side *side, GameObject *object)
{
    Explosion *explosion = &object->as.explosion;
    if (explosion->attached_unit != NO_OBJECT) {
        const GameObject *attached = side_object(side, explosion->attached_unit);
        if (attached->kind != OBJECT_UNIT) {
            explosion->attached_unit = NO_OBJECT;
        } else if (attached->as.unit.state == DEAD_UNIT_STATE) {
            return false;
        }
    }
    if (explosion->flags & EXPLOSION_MOVES) {
        explosion->x += explosion->velocity_x;
        explosion->y += explosion->velocity_y;
        explosion->velocity_x = decay_velocity(explosion->velocity_x);
        explosion->velocity_y = decay_velocity(explosion->velocity_y);
    }
    if (explosion->flags & EXPLOSION_MUZZLE_PATTERN) {
        /* 0x486065: the frame never changes; bit `tick` of the template
           byte +0x01 shows the flash (0x800 cleared), a clear bit hides it,
           for eight ticks, and the flash never rises */
        uint8_t pattern = world->data->templates.explosions[explosion->type].frame_mask;
        if (pattern & (1u << explosion->delay)) {
            explosion->flags &= ~(uint32_t)EXPLOSION_MUZZLE_HIDDEN;
        } else {
            explosion->flags |= EXPLOSION_MUZZLE_HIDDEN;
        }
        explosion->delay++;
        return explosion->delay != MUZZLE_PATTERN_TICKS;
    } else if (explosion->delay > 0) {
        explosion->delay--;
    } else {
        explosion->delay = 2;
        explosion->flags &= ~(uint32_t)EXPLOSION_FRAME_HOLD;
        explosion->frame++;
        if (explosion->frame >= world->data->templates.explosion_frames[explosion->type]) {
            explosion->frame = 0;    /* 0x4860dc */
            return false;
        }
    }
    if (explosion->flags & EXPLOSION_RISES) {
        explosion->height += 2 << 16;
    }
    return true;
}
