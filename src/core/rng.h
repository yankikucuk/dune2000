/* Deterministic random numbers (rand_4302d0 jumps to the C runtime rand
   0x4ae060; srand 0x4ae050 writes the seed): the C runtime
   rand() of the original compiler, so replays and the network sync value
   match the original sequence for a given seed. */
#ifndef DUNE2000_CORE_RNG_H
#define DUNE2000_CORE_RNG_H

#include <stdint.h>

typedef struct Rng {
    uint32_t seed;
} Rng;

static inline void rng_seed(Rng *rng, uint32_t seed)
{
    rng->seed = seed;
}

/* seed = seed * 214013 + 2531011; result = (seed >> 16) & 0x7fff. */
static inline int rng_next(Rng *rng)
{
    rng->seed = rng->seed * 214013u + 2531011u;
    return (int)((rng->seed >> 16) & 0x7fff);
}

#endif
