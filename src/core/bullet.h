/* Bullets (ModelAddBullet 0x43e460, BulletTick 0x4840f0): creation (ModelAddBullet) and the per-tick
   flight of straight, ballistic, dropped, sound-wave and homing bullets
   with their landing, damage and hit explosions (0x4840f0). */
#ifndef DUNE2000_CORE_BULLET_H
#define DUNE2000_CORE_BULLET_H

#include "core/objects.h"

#include <stdbool.h>
#include <stdint.h>

struct World;
struct Side;

/* ModelAddBullet (0x43e460): pixel coordinates; types above 63 rejected. */
uint16_t bullet_spawn(struct World *world, int side, int type, int start_delay, uint16_t firer_index,
                      int x, int y, int target_x, int target_y, uint16_t target_index, int target_side);

/* 0x4840f0: advance one bullet; false when it is to be unlinked. */
bool bullet_tick(struct World *world, struct Side *side, GameObject *object);

#endif
