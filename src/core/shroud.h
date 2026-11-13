/* Shroud (spec 6.10): per-cell visibility byte, circle reveals and the edge
   shapes computed from the eight neighbours. */
#ifndef DUNE2000_CORE_SHROUD_H
#define DUNE2000_CORE_SHROUD_H

#include "core/map.h"
#include "data/game_tables.h"

#include <stdbool.h>

struct Radar;
struct World;

#define SHROUD_INITIAL 0x11
#define SHROUD_MAX_RADIUS 7

static inline bool shroud_is_revealed(const MapCell *cell)
{
    return (cell->shroud & 0xf) == 0;
}

static inline bool shroud_is_hidden(const MapCell *cell)
{
    return (cell->shroud & 0xf) == 1;
}

/* RevealShroud (0x436040): AND the circle mask of CIRCLES.BIN into the
   square around (x, y), then recompute the edges of the surrounding
   rectangle. Radius above 7 is clamped ("Shroud circles only defined up
   to size 7"). The radar, when given, receives the newly visible pixels. */
void shroud_reveal_circle(Map *map, const CircleBitmaps *circles, int x, int y, int radius,
                          struct Radar *radar);

/* 0x4349d0: recompute the edge shape of every not-revealed cell of the
   rectangle [x0, x1] x [y0, y1] (inclusive, clipped to the map). */
void shroud_recompute_edges(Map *map, int x0, int y0, int x1, int y1, struct Radar *radar);

/* 0x487730: the full reveal of a side's surroundings, at mission start,
   after a load and after the hide crate: eight unit passes (0x434cc0,
   every eighth of the units each) and the circle of every building of the
   side (0x435fe0). */
void shroud_reveal_side(struct World *world, int side);

/* 0x434260: reveal the whole map (every shroud byte 0). */
void shroud_reveal_all(Map *map, struct Radar *radar);

/* Hide crate (0x48707c..0x4870e1): every cell's shroud byte becomes 1,
   hidden with picture variant 0; the map load writes 0x11 instead. */
void shroud_hide_all(Map *map);

#endif
