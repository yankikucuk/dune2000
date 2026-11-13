/* Units (spec 7.1): creation, state changes, turning, animation and the
   per-tick state machine. Combat states arrive with the combat milestone. */
#ifndef DUNE2000_CORE_UNIT_H
#define DUNE2000_CORE_UNIT_H

#include "core/objects.h"

#include <stdbool.h>
#include <stdint.h>

struct World;
struct Side;

/* Unit states (the numbers are also the operations of SetUnitState). */
enum UnitState {
    UNIT_STATE_DEAD = 1,
    UNIT_STATE_IDLE = 2,
    UNIT_STATE_HUNT = 3,
    UNIT_STATE_ATTACK_UNIT = 4,
    UNIT_STATE_ATTACK_BUILDING = 5,
    UNIT_STATE_ATTACK_TILE = 6,
    UNIT_STATE_TRAVEL = 7,
    UNIT_STATE_MOVE_TO_TILE = 8,
    UNIT_STATE_STEP_ASIDE = 9,
    UNIT_STATE_ATTACK_TILE_ON_ROUTE = 10,
    UNIT_STATE_HARVESTER_DRIVE = 11,
    UNIT_STATE_HARVEST = 12,
    UNIT_STATE_RETURN_TO_REFINERY = 13,
    UNIT_STATE_ENTER_REFINERY = 14,
    UNIT_STATE_UNLOAD = 15,
    UNIT_STATE_LEAVE_REFINERY = 16,
    UNIT_STATE_DYING = 17,
    UNIT_STATE_WAIT_CARRYALL = 18,
    UNIT_STATE_CARRYALL_JOB = 21,
    UNIT_STATE_RISE = 22,
    UNIT_STATE_ENTER_BUILDING = 23,
    UNIT_STATE_GO_TO_REPAIR = 24,
    UNIT_STATE_REPAIRING = 25,
    UNIT_STATE_LEAVE_PAD = 26,
    UNIT_STATE_WORM_HUNT = 27,
    UNIT_STATE_WORM_TARGET = 28,
    UNIT_STATE_WORM_SLEEP = 29,
    UNIT_STATE_MCV_DEPLOY = 30,
    UNIT_STATE_SELF_DESTRUCT = 31,
    UNIT_STATE_THUMPER = 32,
    UNIT_STATE_WAIT = 33,          /* counts +0x29 down, then 2 (0x481102) */
    UNIT_STATE_LAST = 33
};

/* Infantry animation ids (ranges 0x4e3a90). */
enum UnitAnimation {
    ANIMATION_STAND = 0,
    ANIMATION_WALK = 1,
    ANIMATION_FIRE = 2,
    ANIMATION_HIT_GROUND = 4,
    ANIMATION_CRAWL = 5,
    ANIMATION_THUMPER = 8,
    ANIMATION_DEATH_FIRST = 9,
    ANIMATION_DEATH_LAST = 13,
    ANIMATION_FIDGET_OFFSET = 14
};

/** 0x4a2b80: the side's refinery whose far corner tile is nearest to
    (x, y) (Manhattan, strictly less, starting from 0x4000), or NO_OBJECT.
    Used for a harvester whose refinery has gone and for a harvester a
    carryall has just delivered. */
uint16_t unit_nearest_refinery(struct World *world, struct Side *side, int x, int y);

/* ModelAddUnit (spec 6.4, 0x43d2e0): create a unit of `template_index` on
   tile (x, y) with a pixel offset; a destination different from the tile
   sends it there. A ground unit is refused on another side's building
   cell (0x43d354); infantry takes the tile's next free sub-slot and stands
   at that slot's position (0x43d813). Returns the pool index or
   NO_OBJECT. */
uint16_t unit_spawn(struct World *world, int side, int template_index, int x, int y, int destination_x,
                    int destination_y, int offset_x, int offset_y);

/* SetUnitState (0x486130): apply the transition rules; false when refused. */
bool unit_set_state(struct World *world, GameObject *object, int operation);

/* TurnBody (0x47c1e0): one facing step towards `wanted` every delay + 1
   ticks; false when already facing it. */
bool unit_turn_body(struct World *world, Unit *unit, int wanted);

/* TurnTurret (0x47c270). */
void unit_turn_turret(struct World *world, Unit *unit, int wanted);

/* 0x47c380: select an infantry animation (ignored for vehicles). */
void unit_set_animation(struct World *world, Unit *unit, int animation);

/* The saboteur's stealth meter (+0x29) is full at 160: only then can it
   cloak (0x42d38a, MonitorGroups 0x403eed). */
#define SABOTEUR_STEALTH_FULL 160

/* 0x487700: may the unit be asked to step aside? `waiting_too` admits a
   unit waiting for a carryall (state 18). */
bool unit_can_be_displaced(const struct World *world, const GameObject *object, bool waiting_too);

/* ScatterUnitsOnTile (0x47fdc0): when UnitAtPoint finds a unit on (x, y),
   send the displaceable units of the cell's occupant side standing on or
   bound for (x, y) into the step-aside state, travellers and the mover
   excepted. `side` is not read (the original's second argument is not
   either); the occupant side comes from the cell. */
void unit_scatter_on_tile(struct World *world, struct Side *side, GameObject *mover, int x, int y);

/* UpdateUnit (0x47fe60): one tick; false when the unit is to be removed. */
bool unit_update(struct World *world, struct Side *side, GameObject *object);

/* FlyToTarget (0x47d2f0): move an air unit towards its destination tile;
   false only when it is centred on that tile. */
bool unit_fly_to_target(struct World *world, struct Side *side, GameObject *object, bool cruise);

/* 0x47d7d0: an aircraft's body turn, one facing step per body turn delay
   the shorter way round, counter-clockwise on a tie; true once facing. */
bool unit_turn_aircraft(struct World *world, Unit *unit, int wanted);

/* FindFreeNeighbour for a freshly dropped unit (0x486510 stand-in). */
bool find_free_neighbour_of(struct World *world, const GameObject *object, int side, int *out_x, int *out_y);

/* Orders 20 / 21 (attack a unit or building) and 24 (guard / hunt). */
bool unit_order_attack(struct World *world, struct Side *side, GameObject *object, int target_side, uint16_t target_index,
                       ObjectKind kind);
bool unit_order_guard(struct World *world, struct Side *side, GameObject *object);

/* Order 19 (move, 0x43f344): travel to a tile; false when SetUnitState
   refuses state 7. */
bool unit_order_move(struct World *world, struct Side *side, GameObject *object, int x, int y);

/* 0x456200: hand a unit to another side (deviation, capture). Returns the new index. */
uint16_t unit_transfer_side(struct World *world, int side, uint16_t index, int new_side, bool keep_state);

/* 0x4854d0: the unit stands on a building cell, or has reserved one as
   its next tile while that reservation is marked (bit 28). */
bool unit_on_building_cell(struct World *world, const Unit *unit);

/* 0x434cc0: reveal the shroud around one eighth of the friendly units. */
void units_reveal_shroud(struct World *world);

/* 0x4368e0: fit the tile of every spice cell in the inclusive rectangle
   (x0, y0) .. (x1, y1), clipped to the map, to the spice round it: level 3
   and up takes a thick tile by the 8 x 8 spice pattern, levels 1 and 2 a
   thin edge tile by the mask of spice neighbours (off the map counts as
   spice). Cells without spice keep their tile; the radar is not touched. */
void spice_redraw_tiles(struct World *world, int x0, int y0, int x1, int y1);

/* 0x435410: the nearest spice cell for a harvester; false when none. */
bool harvester_find_spice(struct World *world, struct Side *side, const Unit *unit, int *out_x, int *out_y);

#endif
