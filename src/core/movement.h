/* Movement (spec 10): passability, route finding and the per-tick
   stepping of ground units. */
#ifndef DUNE2000_CORE_MOVEMENT_H
#define DUNE2000_CORE_MOVEMENT_H

#include "core/objects.h"

#include <stdbool.h>
#include <stdint.h>

struct World;
struct Side;

#define ROUTE_MAX_WAYPOINTS 12
#define PATH_MAX_NODES 1000

/* Route modes passed to CanUnitUseSquare (spec 10.4). */
enum RouteMode {
    ROUTE_STRICT = 0,
    ROUTE_PLANNING = 1,
    ROUTE_ATTACK_MOVE = 2,
    ROUTE_GIVE_UP = 3
};

/* CanUnitUseSquare (0x445ed0). */
bool can_unit_use_square(struct World *world, int x, int y, const GameObject *object, int side, int route_mode);

/* GetNextSquareInDirection (0x446370): the tile one step along a facing
   that is a multiple of 4. */
void next_square_in_direction(int x, int y, int facing, int *out_x, int *out_y);

/* Tile-to-tile facing rounded to a multiple of 4 (0x446560). */
int facing_between_tiles(int x, int y, int tx, int ty);

/* GetNextSquareOnLineToTarget (0x4465a0). */
void next_square_on_line(int x, int y, int tx, int ty, int *out_x, int *out_y);

/* FindFreeNeighbour (0x446420): the facing direction first, then
   alternately clockwise and counter-clockwise; false when none is free.
   Every caller in the original passes route mode 0 except the scatter
   order (0x43f090), which falls back to mode 2. */
bool find_free_neighbour_in_mode(struct World *world, const GameObject *object, int side, int route_mode, int *out_x,
                                 int *out_y);

/* FindFreeNeighbour with route mode 0, as every other caller uses it. */
bool find_free_neighbour(struct World *world, const GameObject *object, int side, int *out_x, int *out_y);

/* 0x4a2ce0: walk a square spiral outwards from (*x, *y), the centre
   itself skipped, for a cell that can be driven and walked on and holds
   nothing (flags & 0x63f8 == 0x6000), up to `radius` rings; true and the
   cell in (*x, *y) when found. */
bool movement_free_cell_spiral(const struct World *world, int *x, int *y, int radius);

/* UnitOnTile (0x4a1e70): the first unit of `side` standing on (x, y) or
   reserving it as its next tile; NULL when there is none. */
GameObject *movement_unit_on_tile(struct World *world, int side, int x, int y);

/* First free infantry slot mask (0x435740): 0x200 .. 0x20, or 0 when full. */
unsigned free_infantry_slot_mask(uint32_t cell_flags);

typedef struct PathResult {
    int status;            /* 1 complete, 3 dead end, 4 partial */
    int length;            /* nodes in x[] / y[] */
    int remaining;         /* Chebyshev distance of the last node to the destination */
    int x[PATH_MAX_NODES];
    int y[PATH_MAX_NODES];
} PathResult;

/* FindPath (0x447030) followed by the clean-up pass 0x448200. */
void find_path(struct World *world, const GameObject *object, int side, int from_x, int from_y, int to_x, int to_y,
               int route_mode, PathResult *out);

/* GetNextSquare (0x47b9d0): choose the next tile of the unit from its route
   (re-planning when needed); writes next_tile_x / y only. */
void get_next_square(struct World *world, struct Side *side, GameObject *object, int random_word);

/* MoveUnit (0x47c580): false when no step is in progress and the unit
   stands on its destination tile. */
bool move_unit(struct World *world, struct Side *side, GameObject *object, int random_word);

/* MoveUnitSimple (0x47d880): straight stepping without a route. */
bool move_unit_simple(struct World *world, struct Side *side, GameObject *object, bool unblock_from, bool block_to);

/* GetSpeed (0x487610) with the damage scaling of MoveUnit (spec 10.3). */
int32_t unit_step_speed(const struct World *world, const Unit *unit, bool scale_for_damage);

/* Claim the current tile for a unit set down by a carryall or transferred. */
void unit_claim_cells(struct World *world, GameObject *object, int side);

/* Release the cell occupancy bits of a unit (death, side transfer). */
void unit_release_cells(struct World *world, GameObject *object, int side);

#endif
