# Area 4, combat: the port against engine-spec-v2

Comparison of the port with the transcription in
`engine-spec-v2/04-combat/` (and the two area-3 wrappers it uses, plus the
sine / cosine table builder of area 1), done 2026-11-13. Every function of
`04-combat/scope.tsv` was compared branch by branch: conditions,
constants, call order, random draws, integer widths and signedness, the
x87 arithmetic and the record fields. Where the transcription was in
doubt the disassembly (`engine-spec/build/text.asm`) decided.

Status words: **EXACT** (already did what the original does), **FIXED**
(changed in this round to do so), **MISSING->ADDED** (had no counterpart,
added), **DIFFERENT-kept** (differs on purpose, with the reason; each one
is in `docs/KNOWN-DIFFERENCES.md`), **N/A-in-port**.

## Functions

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x4575d0 | RemoveSideObjects | `src/core/combat.c:1016` `combat_remove_side_objects`, called from `src/core/orders.c:533` | MISSING->ADDED | Order kind 0x31 only cleared the side's in-use flag. Now every building not dying goes to DestroyBuilding with flag 1, every unit not dying and not of class 5 to KillUnit, next links read first. |
| 0x47c300 | TurnBuildingTurret | `src/core/combat.c:694` `building_turn_turret` | EXACT | Was inlined in the building shot; moved into its own function, same steps (+0x1f / +0x21, signed % 32, delay from template +0x6). |
| 0x47deb0 | ShootTarget | `src/core/combat.c:633` `unit_shoot` | FIXED | Returns at once when the unit's pixel equals the aim point (0x47df32); facing from the low 16 bits; the flash and muzzle facing follow template +0x18 == -1 (body) instead of +0x26; muzzle offset by the linear table index `facing * 512 + column * 32` (no mask); NewBestBullet gets `(dist & 0xffff)²` of the truncated square root of the unsigned squared distance; scatter on 16 bits; `+0x2b` cleared before the draws; sound cell by unsigned shift; the reveal rectangle is x-2..x+1 (right / bottom exclusive). |
| 0x47e330 | BuildingShootTarget | `src/core/combat.c:722` `building_shoot` | FIXED | NewBestBullet now gets the building's own stored target with kind 2 (0x47e4b6); unsigned power compare; scatter before the flash; distance, scatter, sound and reveal as in ShootTarget; flash position from whole pixels with the low 16 bits kept. |
| 0x47e760 | UnitAutoTarget | `src/core/combat.c:763` `unit_guard_fire` | FIXED | Reload tested `!= 0`; the building search now excludes walls and takes class 0x10 only (it took any non-dying building). |
| 0x47ea70 | BuildingAutoTarget | `src/core/combat.c:822` `combat_building_auto_target` (was `building_guard` in building.c) | FIXED | Class-only search for a side the computer does not play (opponent byte +0x1); the kept building target uses NearestFootprintCell 0x47f670 (it had its own tie rule from `origin_x`); the sandworm test asks UnitOnTile at the found point (it tested the worm cell's bits); the new target is stored after the shot, and not at all when the worm test holds. |
| 0x47ede0 | AttackUnit | `src/core/combat.c:892` `combat_unit_attack_unit` (unit.c keeps a wrapper) | FIXED | Ground range even for an aircraft target (air argument 0, 0x47eef6); a target whose next cell is off the map takes the "gone" path, which still finishes a running step. |
| 0x47eff0 | AttackBuilding | `src/core/combat.c:947` `combat_unit_attack_building` | FIXED | Shooters use CanUnitAttackBuilding (nearest cell by squared distance from the pixel cell) and set the destination to their blockTo cell when they fire (it was blockFrom); engineers and saboteurs use FootprintCellNear from the building's own top-left cell; the walk goes to the nearest cell from the pixel cell (it was Manhattan from `tile_x`). |
| 0x47f3d0 | InRange | `src/core/combat.c:88` `combat_in_range` | FIXED | Low 16 bits of all five arguments, 32-bit wrapping products, signed compare (it used 64-bit products on full values). |
| 0x47f420 | CanBuildingAttackTile | `src/core/combat.c:150` `building_can_attack_tile` | FIXED | The target cell as a byte; aim point by signed division; the anti-air range choice written as the original's branches. |
| 0x47f550 | CanUnitAttackTile | `src/core/combat.c:136` `unit_can_attack_tile` | FIXED | The target cell as a byte; same range choice. |
| 0x47f670 | NearestFootprintCell | `src/core/combat.c:514` `combat_nearest_building_cell` | FIXED | Outputs now written only when a solid cell exists (it preset the top-left cell); unsigned 32-bit distances. `src/interface/interface.c:1103` keeps an equal copy for the cursor. |
| 0x47f770 | BuildingAttackBuilding | `src/core/combat.c:550` `building_can_attack_building` | MISSING->ADDED | The combat side had no counterpart (building.c used its own nearest-cell copy from `origin_x` with a first-wins tie); `src/interface/interface.c:1129` has an equal private copy for 0x47f810. |
| 0x47f810 | CanBuildingAttackBuilding | `src/interface/interface.c:1129` `building_reaches_building` | EXACT | Interface area code; same cell and range test. |
| 0x47f830 | CanUnitAttackBuilding | `src/core/combat.c:536` `unit_can_attack_building` | MISSING->ADDED | Was approximated inside AttackBuilding by Manhattan distance from `tile_x / tile_y`. |
| 0x47f8b0 | BuildingAttackUnit | `src/core/combat.c:982` `combat_building_attack_unit` (was in building.c) | FIXED | Aim point by signed division (`/ 0x10000`, it used `>> 16`); otherwise as before. |
| 0x47f980 | BuildingAttackBuildingTarget | `src/core/combat.c:1000` `combat_building_attack_building` (was in building.c) | FIXED | Aims through 0x47f770 / 0x47f670 (its own nearest-cell copy started from `origin_x` with a first-wins tie). |
| 0x4840f0 | BulletTick | `src/core/bullet.c:281` `bullet_tick` | FIXED | Launch delay tested `!= 0`; the sound-wave step total in unsigned 32-bit (`(range << 16) / speed`); the trail explosion on whole pixels; the homing step by the linear table index (no masks); the homing turn starts from the direction frame ModelAddBullet now stores (2026-11-13). The homing angle arguments `(x - target, target_y - y)` were already right (see errata). |
| 0x484c70 | DestroyBuilding | `src/core/building.c:615` `building_destroy` | FIXED | No longer refuses a building that is already dying (the original explodes it again and restarts the countdown); the debris bullets name the building as firer; position by signed division and a 16-bit y. The debris start point uses the port's frame-0 image size (the original's full uncropped size, +0x1a / +0x19). |
| 0x485030 | KillUnit | `src/core/combat.c:1074` `unit_kill` | FIXED | Both explosions on whole pixels (the fraction was kept); the velocity entry by the linear index `facing * 512 + ((speed << 5) >> 16)`; sound cells by signed division. |
| 0x4853c0 | ClosestBuildingTile | `src/core/combat.c:1134` `closest_building_tile` | EXACT | With no solid cell the original leaves its outputs unset; the port answers the top-left cell (awaiting decision, recorded before this round). |
| 0x485530 | DamageTiles | `src/core/combat.c:1422` `combat_damage_tiles_deviating` | FIXED | All eight sides, in use or not (it skipped unused sides, so a removed side's worm was safe); the hit cell by unsigned shift; kills counted per victim side and template (side +0x24c98 / +0x25418, added to `Side`); the building smoke test signed against `hp >> 1`. |
| 0x485fd0 | ExplosionTick | `src/core/explosion.c:51` `explosion_tick` | FIXED | An ended explosion resets its frame to 0 (0x4860dc). |
| 0x486c50 | NewBestBullet | `src/core/combat.c:181` `combat_best_bullet` | FIXED | Equal ranges out of reach answer the primary (0x486dfe); a tie in value goes to the secondary in both branches; unsigned 32-bit products; a kind-2 target is read as a building whatever the slot holds (`slot_byte_34`); kind 1 reads armour and the air flag. |
| 0x4a13e0 | FootprintCellNear | `src/core/combat.c:492` `combat_building_cell_near` | MISSING->ADDED | Was approximated inside AttackBuilding from `origin_x / origin_y`. |
| 0x4a14f0 | EnemyUnitInRange | `src/core/combat.c:430` `combat_find_enemy_unit` | EXACT | The three passes, ranges and visit order already matched; the spiral now runs on byte cells and the 16-bit InRange like the original. |
| 0x4a1bd0 | EnemyBuildingInRange | `src/core/combat.c:479` `combat_find_enemy_building` | FIXED | Tests the start cell first and stops before the last stepped cell; excludes class 0xe and, with the class switch, keeps class 0x10 only; no longer skips dying buildings; no range argument (the original has none). |
| 0x432e70 | sine / cosine tables | `src/core/trig.c:5` `trig_init` | EXACT | Same order of the x87 operations and truncation. The 91-entry tangent table of the same function is built in `src/interface/hud.c` (production clock). Facings 16 and 24: the program runs at 53-bit precision (`_controlfp(_PC_53, _MCW_PC)` at start-up, `0x4acd4f`), so they are `-2048 r` as in the port (settled 2026-11-13). |
| 0x4459b0.. | sand particles | `src/core/particles.c` | N/A-in-port | Area 10 (render) in engine-spec-v2, not compared here. |

Counts: EXACT 5 (0x47c300, 0x47f810, 0x4853c0, 0x4a14f0, 0x432e70),
FIXED 19, MISSING->ADDED 4 (0x4575d0, 0x47f770, 0x47f830, 0x4a13e0),
DIFFERENT-kept 0 as whole functions (the out-of-table guards inside them
are listed in KNOWN-DIFFERENCES), N/A 1.

## Kept as the original does (KNOWN-DIFFERENCES)

* The building shot weighs its own stored target as a building, and
  BuildingAutoTarget stores the new target after that shot.
* The never-taken 'Invalid obj' tests, the dead stores of the pixel
  values (SUMMARY.md quirks of 0x47ede0, 0x47eff0, 0x47f980) and the
  'AttackUnit' labels have no effect and are not modelled.

## Not reproduced (awaiting decision, KNOWN-DIFFERENCES)

Out-of-table reads of the original: bullet -1 for a missing primary in
NewBestBullet, the shots and both searches; table entries past
32 x 512; armour classes 12 and up; building templates 100 and up; side
255 for a firer of none; division by zero for a sound wave of speed 0
and for 0 bullet frames; byte spiral counters that would never end. The
homing bullet reads its target slot only while it holds a unit.

## Errata for engine-spec-v2

1. `04-combat/bullets.md`, homing block (0x484570..0x484594): the angle
   is `sub_4863e0(PIX(b->x_24 - tx16), PIX(ty16 - b->y_28))`; `ebp` holds
   `b->x_24` (0x484475) and the code is `mov eax, ebp; sub eax, ecx`
   with `ecx = tx16`. The text has `PIX(tx16 - b->x_24)`.
2. `03-units/attack-wrappers.md`, 0x47f770: `outX` / `outY` are written
   as dwords (`mov dword ptr [edx], eax` at 0x47f7eb and 0x47f7f6), not
   through `uint8_t *`.
3. `04-combat/target-search.md`, introduction: the spiral bound
   `(2 * range) / 32 + 2` limits the leg length, not the number of legs
   (2 * (limit - 1) legs are walked).
4. `04-combat/destruction-and-explosions.md`, DestroyBuilding: the caller
   list omits DamageTiles (`DestroyBuilding_484c70(s, slot, 0)` in
   `damage.md`, 0x48590b..).

## What remains

Nothing of the area's functions. Outside the area but found here and
recorded in KNOWN-DIFFERENCES: UpdateShroudEdges (0x4349d0, area 1)
copies the radar pixel of every cell of its rectangle whose shroud is
not 1, the port's `shroud_recompute_edges` only of cells that were
hidden (the shots work around it for the shooter's cell).
