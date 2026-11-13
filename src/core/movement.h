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

/* Route modes passed to CanUnitUseSquare (0x445ed0, 'Invalid routeMode'). */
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

/* First free infantry slot mask (0x435740): 0x200 .. 0x20, or 0 when full. */
unsigned free_infantry_slot_mask(uint32_t cell_flags);

/* GetNextSquare (0x47b9d0): choose the next tile of the unit from its
   route, re-planning with FindPath when needed; writes next_tile_x / y
   and the route fields, never cell flags. The waits it sets are spread
   by the unit's record index, which the original passes in. */
void get_next_square(struct World *world, struct Side *side, GameObject *object);

/* MoveUnit (0x47c580): one tick of route movement. False only when no
   step is in progress and the unit stands on its destination tile; the
   state handlers then decide what follows. */
bool move_unit(struct World *world, struct Side *side, GameObject *object);

/* MoveUnitSimple (0x47d880): one tick of straight stepping towards the
   destination, without a route. A new step starts only on a usable
   destination (any destination in state 0x17); the unit turns until it
   faces the step exactly, then moves by the template speed. mark_to
   reserves the next cell when the step starts, unmark_from frees the old
   cell when the unit enters the next one. False only when no step is in
   progress and the unit stands on its destination. */
bool move_unit_simple(struct World *world, struct Side *side, GameObject *object, bool unmark_from, bool mark_to);

/* GetSpeed (0x487610); with scale_for_damage also the scaling MoveUnit
   applies (crawling infantry, damaged vehicles, 0x47c997..0x47ca45). */
int32_t unit_step_speed(const struct World *world, const Unit *unit, bool scale_for_damage);

/* Claim the current tile for a unit set down by a carryall or transferred. */
void unit_claim_cells(struct World *world, GameObject *object, int side);

/* Release the cell occupancy bits of a unit (death, side transfer). */
void unit_release_cells(struct World *world, GameObject *object, int side);

/* RemoveUnitTileData (0x435dd0), and the same cell code of the side
   transfer 0x456200 (0x45625c..0x456416): infantry clear their slot bit
   in the current cell (+0x53) and, while bit 28 holds, in the next one
   (+0x52); every other unit, aircraft, birds and sandworms included,
   clears bit 3 in those cells and, where soldiers remain, takes the side
   bits back from bits 25..27. Nothing else changes: the unit keeps bit 28
   and bits 23 / 24 stay. The original's fatal 'blockFrom empty' /
   'blockTo empty' errors are not reproduced (docs/KNOWN-DIFFERENCES.md). */
void unit_remove_tile_data(struct World *world, GameObject *object);

#endif
