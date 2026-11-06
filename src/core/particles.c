/* Sand particles (particle.cpp). */
#include "core/particles.h"

#define SPAWN_TRIES 4
#define SPAWN_RADIUS_SQUARED 144     /* 12 px */
#define SPEED_STEP 0.001f            /* 0x4c6418 */

/* 0x4456e0: the first free record, while fewer than 4,096 are in use. */
static void add(ParticleList *list, float x, float y, float velocity_x, float velocity_y, int life, uint16_t tile,
                int tile_x, int tile_y)
{
    if (list->count >= PARTICLE_COUNT) return;
    for (int i = 0; i < PARTICLE_COUNT; i++) {
        Particle *particle = &list->items[i];
        if (particle->active) continue;
        *particle = (Particle){x, y, velocity_x, velocity_y, life, tile, (uint8_t)tile_x, (uint8_t)tile_y, true};
        list->count++;
        return;
    }
}

void particles_spawn_sand(ParticleList *list, Rng *rng, const Map *map, int x, int y)
{
    for (int attempt = 0; attempt < SPAWN_TRIES; attempt++) {
        int dx = 12 - (int)(rng_next(rng) % 25);
        int dy = 12 - (int)(rng_next(rng) % 25);
        if (dx * dx + dy * dy >= SPAWN_RADIUS_SQUARED) continue;
        int px = (x + dx) & 0xffff, py = (y + dy) & 0xffff;
        float velocity_x = (float)(rng_next(rng) % 200) * SPEED_STEP;
        float velocity_y = (float)(rng_next(rng) % 200) * SPEED_STEP;
        if (dx < 0) velocity_x = -velocity_x;
        if (dy < 0) velocity_y = -velocity_y;
        /* the colour: the pixel of the tile under the worm itself (0x445b04) */
        int cell_x = (x & 0xffff) >> 5, cell_y = (y & 0xffff) >> 5;
        uint16_t tile = map_contains(map, cell_x, cell_y) ? map->cells[cell_y * map->width + cell_x].tile : 0;
        int short_life = (int)(rng_next(rng) % 30) + 10;
        add(list, (float)px, (float)py, velocity_x, velocity_y, short_life, tile, x & 31, y & 31);
        int long_life = (int)(rng_next(rng) % 30) + 50;
        add(list, (float)px, (float)py, velocity_x, velocity_y, long_life, tile, x & 31, y & 31);
    }
}

void particles_tick(ParticleList *list)
{
    if (list->count == 0) return;
    for (int i = 0; i < PARTICLE_COUNT; i++) {
        Particle *particle = &list->items[i];
        if (!particle->active) continue;
        if (particle->life == 0) {
            particle->active = false;
            list->count--;
            continue;
        }
        particle->x += particle->velocity_x;
        particle->y += particle->velocity_y;
        particle->life--;
    }
}
