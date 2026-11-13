/* Explosions (allocator 0x43e820, ExplosionTick 0x485fd0): animation records in the side pool. */
#ifndef DUNE2000_CORE_EXPLOSION_H
#define DUNE2000_CORE_EXPLOSION_H

#include "core/objects.h"

#include <stdbool.h>
#include <stdint.h>

struct World;
struct Side;

/* 0x43e820(side, type, x, y, height, flagsXor, delay, vx, vy): create a
   record; types above 63 are rejected. The original takes x and y as
   16-bit whole pixels and shifts them left by 16 (0x43e872); the port's
   callers pass 16.16 values, of which only the low 16 bits of the whole
   pixel are kept, so a fraction is dropped as in the original. */
uint16_t explosion_spawn(struct World *world, int side, int type, int32_t x, int32_t y, int32_t height,
                         uint32_t flags_xor, int delay, int32_t velocity_x, int32_t velocity_y);

/* explosion_spawn plus the explosion template's sound at its tile. The
   creator 0x43e820 plays nothing; only the bullet hit, unit and building
   deaths, the worm, the thumper and the crates play the sound themselves. */
uint16_t explosion_spawn_audible(struct World *world, int side_index, int type, int32_t x, int32_t y, int32_t height,
                                 uint32_t flags_xor, int delay, int32_t velocity_x, int32_t velocity_y);

/* 0x485fd0: advance one explosion; false when it ended. */
bool explosion_tick(struct World *world, struct Side *side, GameObject *object);

#endif
