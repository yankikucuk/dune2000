/* Sand particles (particle.cpp: spawn 0x4459b0, add 0x4456e0, tick
   0x445770, draw 0x4457d0). A moving sandworm throws up specks of the sand
   under it; each speck drifts outwards and fades after its life. The
   original keeps 4,096 records of 24 bytes at 0x6b2460 with float
   positions and speeds; the colour is the tile pixel under the spawn
   point, which the port resolves when it draws (the tile and the pixel
   are stored instead). */
#ifndef DUNE2000_CORE_PARTICLES_H
#define DUNE2000_CORE_PARTICLES_H

#include "core/map.h"
#include "core/rng.h"

#include <stdbool.h>
#include <stdint.h>

#define PARTICLE_COUNT 4096

typedef struct Particle {
    float x, y;                 /* map pixels */
    float velocity_x, velocity_y;
    int32_t life;               /* ticks left */
    uint16_t tile;              /* the tile the colour comes from */
    uint8_t tile_x, tile_y;     /* the pixel of that tile (0..31) */
    bool active;
} Particle;

typedef struct ParticleList {
    Particle items[PARTICLE_COUNT];
    int count;                  /* 0x6ca460 */
} ParticleList;

/* 0x4459b0: four tries at a point within 12 px of (x, y); each hit adds two
   specks there: one moving outwards at up to 0.2 px per tick for 10..39
   ticks, one standing still for 50..79 ticks. */
void particles_spawn_sand(ParticleList *list, Rng *rng, const Map *map, int x, int y);

/* 0x445770: move every speck by its speed, remove those whose life ran out. */
void particles_tick(ParticleList *list);

#endif
