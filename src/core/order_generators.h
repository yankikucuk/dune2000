/* The order generators of Model.cpp (0x440df0 .. 0x441dd0,
   engine-spec-v2/09-interface-ingame/order-generators.md): each turns one
   command of the player or of the computer opponent into an order record
   and queues it (0x444110, orders_queue).

   Two kinds exist. The selection generators walk the ordering side's unit
   list (or building list) and take every object whose selected byte
   (unit +0x19, building +0x35) is set and that is not dying (state 0x11),
   at most 64, in list order; they queue nothing for an empty list. The
   others take an explicit slot, type or cell.

   Field mapping of the original record to the port's Order: f_1a / f_1c
   (cell x / y) -> tile_x / tile_y, f_1e (target slot) -> target_index,
   f_22 (target side) -> target_side, f_14 / f_18 (the building's cell) ->
   building_x / building_y, count_20 -> count, slots_26 -> list. The port's
   ProcessOrder reads the slot of the sell, repair-toggle and primary orders
   from target_index and the special weapon's cell from building_x /
   building_y, so those generators fill these fields as well. */
#ifndef DUNE2000_CORE_ORDER_GENERATORS_H
#define DUNE2000_CORE_ORDER_GENERATORS_H

#include <stdint.h>

struct World;

/** 0x440df0: order 0x13, the selected units move to cell (x, y); only the
    low bytes of x and y count. A cell outside the map is the original's
    fatal 'Invalid targetX' / 'Invalid targetY'; nothing is queued then. */
void generate_unit_move_order(struct World *world, int side, uint32_t x, uint32_t y);

/** 0x440ee0: order 0x17, the selected units go to the refinery `slot`. */
void generate_harvester_refinery_order(struct World *world, int side, uint16_t slot);

/** 0x440f80: order 0x21, the selected non-infantry units go to the repair
    pad `pad_slot` (0xffff: none chosen). */
void generate_unit_repair_order(struct World *world, int side, uint16_t pad_slot);

/** 0x441030: order 0x21 for one unit, with no pad chosen. */
void generate_one_unit_repair_order(struct World *world, int side, uint16_t unit_slot);

/** 0x441090: order 0x14, the selected armed units attack a unit. A target
    that is not a unit, or is flying, carried or untargetable (flags
    0x400140), is the original's fatal error; nothing is queued then. */
void generate_unit_attack_unit_order(struct World *world, int side, int target_side, uint16_t target_slot);

/** 0x4411a0: order 0x15, the selected units attack a building; harvesters,
    MCVs and thumpers (classes 1, 6, 0xe) never, engineers and saboteurs
    (3, 4) not an own building. */
void generate_unit_attack_building_order(struct World *world, int side, int target_side, uint16_t target_slot);

/** 0x441270: order 0x16, the selected armed units attack the cell. */
void generate_unit_attack_tile_order(struct World *world, int side, uint16_t x, uint16_t y);

/** 0x441320: order 0x18, the selected armed units guard. */
void generate_unit_guard_order(struct World *world, int side);

/** 0x4413c0: order 0x19, the selected units scatter. */
void generate_unit_scatter_order(struct World *world, int side);

/** 0x441450: order 0x1a, the selected units retreat to cell (x, y), low bytes. */
void generate_unit_retreat_order(struct World *world, int side, uint32_t x, uint32_t y);

/** 0x4414f0: order 0x1b with the first other side (lowest index) that owns
    a selected, living unit or building; nothing once the mission is lost. */
void generate_ally_order(struct World *world, int side);

/** 0x4415e0: order 0x1c for the selected units, then order 0x1d from the
    same record with the selected buildings appended after the unit slots
    (the counter is not reset, the 64 limit is shared): selected units
    alone give two orders (original quirk). */
void generate_stop_order(struct World *world, int side);

/** 0x4416c0: order 0x1e, the selected buildings with a turret attack a unit. */
void generate_building_attack_unit_order(struct World *world, int side, int target_side, uint16_t target_slot);

/** 0x441780: order 0x1f, the selected buildings with a turret attack a building. */
void generate_building_attack_building_order(struct World *world, int side, int target_side, uint16_t target_slot);

/** 0x441840: order 0x20 listing every selected building; ProcessOrder makes
    only the first one primary. */
void generate_set_primary_order(struct World *world, int side);

/** 0x4418d0: order 0x24, pick a building type to build. */
void generate_build_building_pick_order(struct World *world, int side, uint32_t type);

/** 0x441920: order 0x25, hold or cancel the building being built. */
void generate_build_building_cancel_order(struct World *world, int side, uint32_t type);

/** 0x441970: order 0x26, place the finished building at cell (x, y). A type
    other than the one in the side's building record is the original's
    fatal error; nothing is queued then. */
void generate_build_place_building_order(struct World *world, int side, uint32_t type, uint32_t x, uint32_t y);

/** 0x441a50: order 0x27, pick a unit template to build. */
void generate_build_unit_pick_order(struct World *world, int side, uint32_t type);

/** 0x441aa0: order 0x28, hold or cancel a unit being built. */
void generate_build_unit_cancel_order(struct World *world, int side, uint32_t type);

/** 0x441af0: order 0x22, switch the repair of building `slot`. */
void generate_toggle_repair_order(struct World *world, int side, uint16_t slot);

/** 0x441b40: order 0x23, sell building `slot`; refused for the local side
    once the mission is lost. */
void generate_sell_order(struct World *world, int side, uint16_t slot);

/** 0x441ba0: order 0x29, add one unit of `type` to the starport order. */
void generate_starport_pick_order(struct World *world, int side, uint32_t type);

/** 0x441bf0: order 0x2a, take one unit of `type` off the starport order. */
void generate_starport_unpick_order(struct World *world, int side, uint32_t type);

/** 0x441c40: order 0x2b, send the starport order; at most one is queued
    until ProcessOrder runs it (side +0x262a4). */
void generate_starport_purchase_order(struct World *world, int side);

/** 0x441ca0: order 0x2c, cancel the starport order. */
void generate_starport_cancel_order(struct World *world, int side);

/** 0x441ce0: order 0x2d, start an upgrade of `type`. */
void generate_upgrade_pick_order(struct World *world, int side, uint32_t type);

/** 0x441d30: order 0x2e, hold or cancel the upgrade of `type`. */
void generate_upgrade_cancel_order(struct World *world, int side, uint32_t type);

/** 0x441d80: order 0x2f, the special action of unit `slot`. */
void generate_unit_special_action_order(struct World *world, int side, uint16_t slot);

/** 0x441dd0: order 0x30, the side power of unit class `class_id` at cell (x, y). */
void generate_special_weapon_order(struct World *world, int side, uint32_t class_id, uint32_t x, uint32_t y);

#endif
