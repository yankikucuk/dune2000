/* Combat (spec 8): weapon choice, range tests, target search, firing,
   damage, deaths, cloaking. */
#ifndef DUNE2000_CORE_COMBAT_H
#define DUNE2000_CORE_COMBAT_H

#include "core/objects.h"

#include <stdbool.h>
#include <stdint.h>

struct World;
struct Side;

typedef struct TargetSearch {
    int x, y;              /* target pixel position */
    uint16_t index;
    uint8_t side;
    ObjectKind kind;
} TargetSearch;

/* NewBestBullet (0x486c50): the bullet template to fire at the target. */
int combat_best_bullet(struct World *world, int primary, int secondary, int64_t distance_squared,
                       int target_side, uint16_t target_index, ObjectKind target_kind);

/* 0x47f3d0: is (tx, ty) within `range` pixels of (x, y)? */
bool combat_in_range(int x, int y, int tx, int ty, int range);

/* CanUnitAttackTile (0x47f550) / the building range test (0x47f420). */
bool unit_can_attack_tile(struct World *world, const GameObject *object, int tile_x, int tile_y, bool air_target);
bool building_can_attack_tile(struct World *world, const GameObject *object, int tile_x, int tile_y, bool air_target);

/* EnemyUnitInRange (0x4a14f0) and the building variant (0x4a1bd0):
   spiral search around the pixel position; range 0 = the weapons' range.
   Units: the ground pass first; only without an explicit range and with
   include_air (arguments 11 and 12, which every such caller sets
   together) come the air pass and the sandworm pass. */
bool combat_find_enemy_unit(struct World *world, int side, int x, int y, int range, int primary, int secondary,
                            bool include_air, TargetSearch *out);
bool combat_find_enemy_building(struct World *world, int side, int x, int y, int range, int primary, int secondary,
                                TargetSearch *out);

/* UnitOnTile (0x4a1e70): what occupies the cell under the pixel (px, py).
   On a vehicle cell the first unit of the cell's side standing on it or
   reserving it (bit 28) that is no infantry, carryall, frigate,
   ornithopter, Death Hand or sandworm and not used up, carried or
   airborne; a cloaked one makes the answer NULL when skip_hidden is set.
   On an infantry cell the soldier nearest to the probe point (Manhattan
   pixel distance). *out_side receives the cell's side or NO_SIDE. */
GameObject *combat_unit_on_tile(struct World *world, int px, int py, bool skip_hidden, int *out_side);

/* 0x47f670: the solid cell of a building nearest to (from_x, from_y) by
   squared distance, from the building's top-left tile rounded to the
   nearest tile. While the best distance is 0 every later cell wins, so a
   unit standing on a solid cell gets the building's last solid cell. */
void combat_nearest_building_cell(const struct World *world, const Building *building, int from_x, int from_y,
                                  int *out_x, int *out_y);

/* ShootTarget for units (0x47deb0) and buildings (0x47e330): turn, then
   fire at the pixel target; target_kind 1 unit, 2 building, 0 tile. */
void unit_shoot(struct World *world, struct Side *side, GameObject *object, int target_x, int target_y,
                uint16_t target_index, int target_side, ObjectKind target_kind);
void building_shoot(struct World *world, struct Side *side, GameObject *object, int target_x, int target_y,
                    uint16_t target_index, int target_side, ObjectKind target_kind);

/* GuardFire (0x47e760): fire at the current target or find one. True when
   the unit is busy (reloading or fired). */
bool unit_guard_fire(struct World *world, struct Side *side, GameObject *object);

/* DamageTiles (0x485530): a hit at pixel (x, y) with the bullet's warhead.
   `height` is the burst's height in 16.16 pixels: above 6 pixels it is an
   air burst that hurts only aircraft, otherwise only buildings and ground
   units are hit, and a ground burst on a mature spice bloom only sets the
   bloom off. Damage falls off with the distance (see splash_damage). */
void combat_damage_tiles(struct World *world, int x, int y, int32_t height, int bullet_type, int firer_side,
                         uint16_t firer_index);

/* DamageTiles with its last argument, the Deviator bit (bullet flags
   0x40, passed by the bullet's hit paths): hit vehicles of another side
   change over to the firer. */
void combat_damage_tiles_deviating(struct World *world, int x, int y, int32_t height, int bullet_type, int firer_side,
                                   uint16_t firer_index, bool deviates);

/* KillUnit (0x485030): a carried unit is used up, a carryall's cargo dies
   with it, the death animation, explosions and cry, hit points 0, state
   17, and the Sardaukar / saboteur blast. The loss and kill counters and
   the "unit lost" voice belong to the callers. */
void unit_kill(struct World *world, int side, uint16_t index);

/* Cloaking (0x487850) and the hidden test (0x487830). */
void unit_cloak_tick(struct World *world, int side, Unit *unit, int x, int y);
bool unit_is_hidden(const Unit *unit);

/** 0x487800: a fully cloaked unit with no transition running starts to
    show itself (bit 2 cleared, 22-tick fade); anything else is left alone. */
void unit_decloak(Unit *unit);

/* 0x487ab0: a neutral side that is attacked becomes hostile. */
void combat_neutral_becomes_hostile(struct World *world, int victim_side, int attacker_side);

/* Crush check of the prologue (0x487c90): infantry under a hostile vehicle. */
void combat_crush_check(struct World *world, struct Side *side, GameObject *object);

#endif
