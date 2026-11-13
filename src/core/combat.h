/* Combat (engine-spec-v2 area 4): weapon choice, range tests, target
   search, firing, the attack decisions of units and buildings, damage,
   deaths, the removal of a side, cloaking. The comparison with the
   original, function by function, is docs/coverage-v2/combat.md. */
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

/* NewBestBullet (0x486c50): which of the two bullet types to fire. A
   unit target (kind 1) brings its armour and, as an aircraft, asks for an
   anti-air type; a kind-2 target is read as a building whatever its slot
   holds. Otherwise the type whose range reaches the squared distance and,
   when both reach, the one doing more damage to the armour (the
   secondary on a tie). */
int combat_best_bullet(struct World *world, int primary, int secondary, uint32_t distance_squared,
                       int target_side, uint16_t target_index, ObjectKind target_kind);

/* InRange (0x47f3d0): range * range >= dx * dx + dy * dy on the low 16
   bits of every argument, 32-bit signed arithmetic. */
bool combat_in_range(int x, int y, int tx, int ty, int range);

/* CanUnitAttackTile (0x47f550, from the unit's blockFrom cell) and
   CanBuildingAttackTile (0x47f420, from the building's aim point): is the
   centre of the cell (taken as a byte) within the weapons' range? With
   air_target only the anti-air weapons count. */
bool unit_can_attack_tile(struct World *world, const GameObject *object, int tile_x, int tile_y, bool air_target);
bool building_can_attack_tile(struct World *world, const GameObject *object, int tile_x, int tile_y, bool air_target);

/* EnemyUnitInRange (0x4a14f0): spiral search around the pixel position;
   range 0 = the weapons' range. The ground pass first; only without an
   explicit range and with include_air (arguments 12 and 13, which every
   such caller sets together) come the air pass and the sandworm pass. */
bool combat_find_enemy_unit(struct World *world, int side, int x, int y, int range, int primary, int secondary,
                            bool include_air, TargetSearch *out);

/* EnemyBuildingInRange (0x4a1bd0): the first hostile building cell in
   the weapons' range, walls excluded, only turrets (class 0x10) with
   class_only. */
bool combat_find_enemy_building(struct World *world, int side, int x, int y, int primary, int secondary,
                                bool class_only, TargetSearch *out);

/* UnitOnTile (0x4a1e70): what occupies the cell under the pixel (px, py).
   On a vehicle cell the first unit of the cell's side standing on it or
   reserving it (bit 28) that is no infantry, carryall, frigate,
   ornithopter, Death Hand or sandworm and not used up, carried or
   airborne; a cloaked one makes the answer NULL when skip_hidden is set.
   On an infantry cell the soldier nearest to the probe point (Manhattan
   pixel distance). *out_side receives the cell's side, also when a
   cloaked vehicle is skipped or no soldier of an infantry cell matches;
   NO_SIDE for a cell without occupant bits and for a vehicle cell
   without a matching unit (0x4a1f82, 0x4a2072, 0x4a2091). */
GameObject *combat_unit_on_tile(struct World *world, int px, int py, bool skip_hidden, int *out_side);

/* NearestFootprintCell (0x47f670): the solid cell of a building nearest
   to the cell (from_x, from_y) by squared distance, from the building's
   top-left tile rounded to the nearest tile. While the best distance is 0
   every later cell wins, so a unit standing on a solid cell gets the
   building's last solid cell. The outputs are written only when the
   building has a solid cell. */
void combat_nearest_building_cell(const struct World *world, const Building *building, int from_x, int from_y,
                                  int *out_x, int *out_y);

/* FootprintCellNear (0x4a13e0): the first solid cell of the building
   (row by row) within one cell, diagonals included, of the cell under
   the pixel point. */
bool combat_building_cell_near(const struct World *world, const Building *building, int px, int py, int *out_x,
                               int *out_y);

/* CanUnitAttackBuilding (0x47f830) and BuildingAttackBuilding (0x47f770):
   the target's nearest solid cell (from the unit's pixel cell, or the
   attacking building's aim cell) and the ground range test on it. */
bool unit_can_attack_building(struct World *world, const GameObject *object, const Building *building, int *out_x,
                              int *out_y);
bool building_can_attack_building(struct World *world, const GameObject *object, const Building *target,
                                  int *out_x, int *out_y);

/* ShootTarget for units (0x47deb0) and buildings (0x47e330): turn, then
   fire at the pixel target; target_kind 1 unit, 2 building, 0 tile. The
   building shot chooses its bullet for its own stored target. */
void unit_shoot(struct World *world, struct Side *side, GameObject *object, int target_x, int target_y,
                uint16_t target_index, int target_side, ObjectKind target_kind);
void building_shoot(struct World *world, struct Side *side, GameObject *object, int target_x, int target_y,
                    uint16_t target_index, int target_side, ObjectKind target_kind);

/* UnitAutoTarget (0x47e760): fire at the current target or find one. True
   when the unit is busy (reloading, holding or fired). */
bool unit_guard_fire(struct World *world, struct Side *side, GameObject *object);

/* BuildingAutoTarget (0x47ea70): the building twin; false while
   reloading or when nothing is found. */
bool combat_building_auto_target(struct World *world, struct Side *side, GameObject *object);

/* AttackUnit (0x47ede0) and AttackBuilding (0x47eff0): fire when in
   range, else move closer; engineers and saboteurs enter the building.
   False when the target is gone and the unit stands. */
bool combat_unit_attack_unit(struct World *world, struct Side *side, GameObject *object);
bool combat_unit_attack_building(struct World *world, struct Side *side, GameObject *object);

/* BuildingAttackUnit (0x47f8b0) and BuildingAttackBuildingTarget
   (0x47f980): a building fires at its ordered target; false when the
   target is gone (or, for a unit, out of range). */
bool combat_building_attack_unit(struct World *world, struct Side *side, GameObject *object);
bool combat_building_attack_building(struct World *world, struct Side *side, GameObject *object);

/* RemoveSideObjects (0x4575d0, order kind 0x31): destroys every building
   and kills every unit but sandworms of the side, then marks it unused. */
void combat_remove_side_objects(struct World *world, int side_index);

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
