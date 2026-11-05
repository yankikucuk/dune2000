/* Explosions (spec 8.6): animation records in the side pool. */
#ifndef DUNE2000_CORE_EXPLOSION_H
#define DUNE2000_CORE_EXPLOSION_H

#include "core/objects.h"

#include <stdbool.h>
#include <stdint.h>

struct World;
struct Side;

/* 0x43e820(side, type, x, y, height, flagsXor, delay, vx, vy): create a
   record; types above 63 are rejected. Positions are 16.16 pixels. */
uint16_t explosion_spawn(struct World *world, int side, int type, int32_t x, int32_t y, int32_t height,
                         uint32_t flags_xor, int delay, int32_t velocity_x, int32_t velocity_y);

/* 0x485fd0: advance one explosion; false when it ended. */
bool explosion_tick(struct World *world, struct Side *side, GameObject *object);

#endif
