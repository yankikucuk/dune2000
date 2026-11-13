/* Facing tables (spec 8.2, built by 0x432e70 at start-up): for each of the
   32 facings and 512 radii, radius * 2048 * sin / cos(2 * pi * facing / 32)
   truncated to an integer. Shifting a value right by 11 gives the offset
   in the radius unit; the muzzle and spice spread code index the radius in
   tiles or in pixels as they see fit. */
#ifndef DUNE2000_CORE_TRIG_H
#define DUNE2000_CORE_TRIG_H

#include <stdbool.h>
#include <stdint.h>

#define FACING_COUNT 32
#define TRIG_RADIUS_COUNT 512

typedef struct TrigTables {
    int32_t sine[FACING_COUNT][TRIG_RADIUS_COUNT];     /* 0x6e2380: x offsets */
    int32_t cosine[FACING_COUNT][TRIG_RADIUS_COUNT];   /* 0x6fd5d8: y offsets */
} TrigTables;

void trig_init(TrigTables *tables);

/* An entry of the sine (or cosine) table of 0x432e70 by the linear index
   the original computes (facing * 512 + column). An index past the table
   reads other memory in the original; the port answers 0 (awaiting
   decision, docs/KNOWN-DIFFERENCES.md). The tables are taken through a
   const TrigTables pointer, so callers with a mutable world compile
   without a qualifier conversion of a two-dimensional array. */
static inline int32_t trig_entry(const TrigTables *tables, bool cosine, uint32_t index)
{
    if (index >= FACING_COUNT * TRIG_RADIUS_COUNT) return 0;
    const int32_t (*table)[TRIG_RADIUS_COUNT] = cosine ? tables->cosine : tables->sine;
    return table[index / TRIG_RADIUS_COUNT][index % TRIG_RADIUS_COUNT];
}

/* 12-bit angle of (dx, dy) from the fixed-point arctangent polynomial of
   0x4863e0 (coefficients 0x4e3b10, 1.15 format) with quadrant folding. */
int trig_angle(int dx, int dy);

/* Facing 0..31 from (x, y) towards (tx, ty) (0x446520): 0 up, 8 right,
   16 down, 24 left. */
int facing_towards(int x, int y, int tx, int ty);

#endif
