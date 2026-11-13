# Area 3, units: port against engine-spec-v2 (2026-11-13)

Every function of `engine-spec-v2/03-units/scope.tsv`, the part blocks of
UpdateUnit 0x47fe60 (one row per state handler) and of ProcessOrder
0x43f230 (one row per order kind), plus ModelAddUnit 0x43d2e0 (area 1 by
the inventory, compared here because unit creation belongs to this
comparison), checked branch by branch against the transcription.

Status words: **EXACT** (same branches, constants, order of calls and
random draws), **FIXED** (differed; changed in this round), **MISSING->ADDED**
(no counterpart before; added), **DIFFERENT-kept** (differs on purpose,
reason given and recorded in `docs/KNOWN-DIFFERENCES.md`), **N/A-in-port**
(not needed in the port: debug output, network, or another area's port
file owns it).

Line numbers refer to the state after commit `fix: ProcessOrder unit,
alliance and building orders` of this round.

## Counts

| Status | Rows |
|---|---:|
| EXACT | 48 |
| FIXED | 41 |
| MISSING->ADDED | 3 |
| DIFFERENT-kept | 6 |
| N/A-in-port | 5 |
| **total** | **103** (the ProcessOrder row is split by kind below) |

## UpdateUnit 0x47fe60: prologue, tail and states

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x47fe60..0x480392 | prologue | src/core/unit.c:2300 `prologue` | FIXED | non-infantry units clear flag 0x1000000 (0x47fef7); smoke at whole pixels (0x4801e8). Attacker / target drop, regeneration, saboteur meter, +0x2c, +0x2a / deviation, +0x2b exact. The fatal checks ('Invalid unit, NULL', esDummyState, 'myIndex >= kMaxUnitsPerSide', 'Attacked by strange type') are not reproduced |
| 0x480392 | state switch | unit.c:2348 `unit_update` | FIXED | state 33 added; state 20 and invalid states no longer sweep the turret (the original stops with 'Invalid unit state %d', not reproduced) |
| 0x4838b8..0x483a80 | carry tail | unit.c `unit_update` | FIXED | no longer asks for flag 0x40; empty +0xc ('enemyIndex out of raneg (5)') skipped instead of stopping |
| 0x4803a8 | state 2 waiting | unit.c:734 `state_idle` | FIXED | a loaded delivery carrier that starts its descent or travels on leaves the switch without the target search (0x4804b5, 0x481473); the 'To and From blocks different' check is not reproduced |
| 0x480da3 | state 3 | unit.c:1572 `state_hunt` | EXACT | EnemyUnitInRange's 13th argument (1) is not part of the port's call (combat area) |
| 0x48107c | state 4 | unit.c:1634 | EXACT | AttackUnit 0x47ede0 itself is area 4 (combat) |
| 0x4810a2 | state 5 | unit.c:1644 | EXACT | AttackBuilding 0x47eff0 itself is area 4 |
| 0x4810ee | state 6 | unit.c:1654 | EXACT | |
| 0x481117 | state 7 | unit.c:772 `state_travel` | EXACT | |
| 0x481240 | state 8 | unit.c:811 `state_move_to_tile` | FIXED | occupant by UnitOnTile 0x4a1e70 at the cell corner; a refused MoveUnitSimple no longer returns, so the end state is set twice (0x48137f..0x4813b1) |
| 0x4813f2 | state 9 | unit.c:862 `state_step_aside` | FIXED | neighbours by UnitOnTile, off-map cells clamped as the original |
| 0x481555 | state 10 | unit.c:1659 | EXACT | |
| 0x4815cd | state 11 | unit.c:904 | EXACT | continues in the state-13 request code (`maybe_request_lift`, 0x481cad) |
| 0x481603 | state 12 harvest | unit.c:913 `state_harvest` | FIXED | occupant of a refused richer cell by UnitOnTile; dust explosion at whole pixels, height 0, types 0x40 and up skipped (0x4819e4) |
| 0x481a9c | state 13 return | unit.c:995 | FIXED | dock occupant by UnitOnTile with 0x487700 (0x481ba9); nearest refinery's entry cell from the top-left tile (0x4a2b80) |
| 0x481cef | state 14 dock | unit.c:1059 | DIFFERENT-kept | the original reads the dock frame count `g_6ceb10[g_6cec58]` without testing 0xff; the port uses 1 then (out-of-bounds read) |
| 0x481e60 | state 15 unload | unit.c:1089 | FIXED | refinery smoke at whole pixels (0x481fbe); 'refineryIndex out of range (1)' not reproduced |
| 0x482035 | state 16 undock | unit.c:1122 | FIXED | without spice FindDropTarget 0x486510 round the current target, not 0x446420 |
| 0x4820b2 | state 17 dying | unit.c:1148 `state_dying` | FIXED | only flag 0x40 units move while dying, the Death Hand test inside it (0x48231d); 'Invalid unitType' and 'Error with unit code' not reproduced |
| 0x48235b | state 18 AwaitingPickup | src/core/transport.c:363 | EXACT | spec erratum: the phase is `myIndex % 8`, not `side % 8` (0x4823cd reads [esp+0x60]) |
| 0x4838b8 | state 19 | unit.c `unit_update` | EXACT | |
| 0x4806ef | state 21 | transport.c:318 / :217 | FIXED | the passenger takes the state kept in +0x26 (0x480b26); entry freed by the unsigned index (0x480be2) |
| 0x4806d4 | state 22 climb | unit.c:1171 `state_rise` | EXACT | |
| 0x482423 | state 23 enter building | unit.c:2133 | DIFFERENT-kept | side +0x25418 (buildings killed per type and side, written only) is not kept |
| 0x482725 | state 24 to repair pad | unit.c:1705 | FIXED | nearest pad's entry cell from the top-left tile (0x4a2b80) |
| 0x482a5a | state 25 repaired | unit.c:1750 | EXACT | |
| 0x482c3a | state 26 leave cell | unit.c:1349 `state_leave_pad` | FIXED | byte cells and UnitOnTile for the random neighbour (0x482c95) |
| 0x482d63 | state 27 worm hunt | unit.c:1923, 1854 | FIXED | meal and worm-sign explosions at whole pixels |
| 0x4831e2 | state 28 worm target | unit.c:1950 | EXACT | |
| 0x48334d | state 29 worm rest | unit.c:1983 | EXACT | |
| 0x4833d9 | state 30 MCV deploy | unit.c:1385 | DIFFERENT-kept | no yard template: the original reads past the table and stops ('Cannot find correct construction yard'); the port gives up |
| 0x48358c | state 31 countdown | unit.c:2002 | FIXED | sparks, EX_DEVDEATH and DamageTiles at whole pixels divided toward zero |
| 0x4836e2 | state 32 thumper | unit.c:2034 | FIXED | puff at whole pixels, sound cell divided toward zero; 'Invalid type for thumper' not reproduced |
| 0x481102 | state 33 wait | unit.c:762 `state_wait` | MISSING->ADDED | counts +0x29 down, then state 2 |

## Helpers of scope.tsv

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x486130 | SetUnitState | unit.c:97 | EXACT | |
| 0x47c380 | SetInfantryAnimation | unit.c:200 | EXACT | |
| 0x47c400 | AnimateInfantry | unit.c:226 `infantry_fidget` | FIXED | turns with 0x47d7d0, fidget sequence is 14 + r |
| 0x47c530 | TurretIdleScan | unit.c:278 | EXACT | |
| 0x47d7d0 | TurnBodyToward | unit.c:1184 `unit_turn_aircraft` | EXACT | |
| 0x47d2f0 | FlyUnit | unit.c:1205 | FIXED | bombs from the pixel divided toward zero; bit 23 cleared at the old blockTo |
| 0x47d7c0 | SetUnitSpeed | unit.c `unit_fly_to_target` | EXACT | inlined (`unit->step = speed`) |
| 0x47cff0 | FlyDeathHandMissile | unit.c:2069 | FIXED | whole-pixel explosions, death explosion without pre-check, row test toward zero, 40 bombs drawn without a weapon too |
| 0x47f2d0 | UnitAttackTile | unit.c:1558 `attack_tile` | EXACT | |
| 0x486660 | DeliveryDropUnit | src/core/delivery.c:216 | EXACT | spec erratum: FindDropTarget starts from the refinery entry cell when NearestBuildingOfClass found one (both use [esp+0x10] / [esp+0x14], 0x486862..0x4868af) |
| 0x486510 | FindDropTarget | delivery.c:27 `landing_cell` | EXACT | |
| 0x486930 | PointBeyondNearestEdge | delivery.c:82 | EXACT | |
| 0x4869f0 | LaunchOrnithopters | src/core/orders.c:485 | EXACT | |
| 0x486ae0 | LaunchDeathHand | orders.c:400 | FIXED | palace cell divided toward zero, no clamp; state 7 through SetUnitState; no extra flag clear |
| 0x486e70 | PickUpCrate | src/core/specials.c:324 | FIXED | unit crate: the group is drawn as rand % the unit group count (`0x4870f8`, Templates.bin block 29; the port drew % the template count and drew again on a miss); the hide crate writes shroud byte 1, not the load value 0x11 (`0x4870b1`); a group without a template or a count of 0 (fatal or a division by zero in the original) gives no unit (KNOWN-DIFFERENCES) |
| 0x487410 | CrateCloakNearbyUnits | specials.c:285 | EXACT | |
| 0x487730 | RevealAllAfterShroudCrate | src/core/shroud.c:113 | EXACT | |
| 0x4877c0 | StartCloak | src/core/combat.c:1034 | MISSING->ADDED | was inlined without the permission test |
| 0x487800 | Uncloak | combat.c:989 `unit_decloak` | EXACT | |
| 0x487830 | IsUnitHidden | combat.c:997 | EXACT | |
| 0x487850 | UpdateCloak | combat.c:1042 | FIXED | cloaks only with flag 0x10; the low-hit-point uncloak asks IsUnitHidden |
| 0x487990 | EnemyNearCell | combat.c:1009 `enemy_nearby` | EXACT | |
| 0x487700 | order filter | unit.c:558 `unit_can_be_displaced` | EXACT | |
| 0x487d80 | deviated unit test | unit.c:2240 | EXACT | 'oldSide illegal' not reproduced |
| 0x4854d0 | UnitOnBuildingCell | unit.c:551 | EXACT | |
| 0x487590 | ClearCellBit23 | unit.c `unit_fly_to_target`, movement.c `unit_release_cells` | EXACT | inlined |
| 0x4875d0 | SetCellBit23 | unit.c `unit_fly_to_target` | EXACT | inlined |
| 0x487ab0 | MakeSidesHostile | combat.c:601 | EXACT | |
| 0x4a2350 | deselect a side | src/interface | N/A-in-port | selection lives in the interface |
| 0x4a2a80 | least-loaded refinery | unit.c:300 | FIXED | counts in each refinery's +0x37 byte, unsigned against 0xff |
| 0x4a2b80 | NearestBuildingOfClass | unit.c:337 | FIXED | returns the entry cell (top-left tile + template +0x60/+0x61) |
| 0x43f230 | ProcessOrder | orders.c:552 | FIXED | dispatch exact; the order kinds one by one in the table below |
| 0x43ce50 | AllyLeavesHostility | orders.c:238 | MISSING->ADDED | |
| 0x43f0d0 | SendUnitToBlockTo | orders.c:177 `do_stop` | EXACT | |
| 0x43f130 | SetBuildingStateTwo | orders.c `order_execute` | FIXED | keeps the target |
| 0x43f160 | FootprintFreeOfUnits | src/core/building.c:87 | EXACT | |
| 0x436450 | SpawnCrate | specials.c:50 | EXACT | |
| 0x436490 | PickCrateCellAndType | specials.c:50 | EXACT | |
| 0x436570 | AddCrate | specials.c:32 | EXACT | |
| 0x436600 | FindCrateOnCell | specials.c:171 | EXACT | |
| 0x436660 | TakeCrateOnCell | specials.c:206 | EXACT | |
| 0x436700 | UpdateCratesAndBlooms | specials.c:120 | FIXED | crates of types below 6 count; timers end at exactly 0; a new crate only while the count is below the limit byte alone (`0x4368c0`, the separate crate flag removed) |
| 0x4368e0 | RefreshSpiceTiles | unit.c:622 | EXACT | inclusive rectangle in the port, same cells |
| 0x455e30 | GetSideViewOrigin | orders.c:442 `home_view_origin` | DIFFERENT-kept | without buildings or units the original keeps the current view (0x7941c8 / 0x7941cc), which the core does not track; the selection side effect is the interface's |
| 0x4560a0 | UpdateUnitTimers | transport.c:101 | EXACT | |
| 0x455bc0 | FindFreePickupEntry | transport.c:33 | FIXED | answers 0 for a unit already in state 18 |
| 0x455c20 | AddToQueue | transport.c:43 | EXACT | |
| 0x455d20 | FindPickupForCarrier | transport.c:80 | FIXED | distances by 0x4082e0 from the 16.16 position |
| 0x455d90 | IsNearestIdleCarrier | transport.c:80 | FIXED | as above |
| 0x43d2e0 | ModelAddUnit (area 1) | unit.c:423 | FIXED | Death Hand state 7 through SetUnitState; a bird is tested against buildings and marks its cell (0x43d7b3) |

## ProcessOrder 0x43f230 by order kind

| Kind | Block | Port | Status | Notes |
|---|---|---|---|---|
| 0x13 move | 0x43f253 | orders.c:68 | EXACT | |
| 0x14 attack unit | 0x43f533 | orders.c:84 | FIXED | target must be a unit without 0x400140 |
| 0x15 attack building | 0x43f676 | orders.c:90 | FIXED | target must be a building |
| 0x16 attack cell | 0x43f78f | orders.c:98 | FIXED | fields after acceptance, +0x14 = 1 |
| 0x17 to refinery | 0x43f384 | orders.c:111 | FIXED | as above |
| 0x18 guard | 0x43f86c | orders.c:122, unit.c:2492 | FIXED | weapon test; guard point = blockTo; +0x14 = 1 |
| 0x19 scatter | 0x43f94f | orders.c:153 | N/A-in-port | 0x43efa0 is area 2 (movement) |
| 0x1a retreat | 0x43f9ef | orders.c:193 | EXACT | |
| 0x1b alliance | 0x43fae8 | orders.c:287 | FIXED | full rule; the single-player lines "<player> Ally / BreakAlly <UI_Computer>" and the reverse BreakAlly line (0x43fbb0, 0x43fc9f, 0x43fd4b) composed by the interface with gNetPlayerName (added 2026-11-13) |
| 0x1c stop units | 0x43fde9 | orders.c:177 | EXACT | |
| 0x1d stop buildings | 0x43fe89 | orders.c `order_execute` | FIXED | target kept |
| 0x1e / 0x1f buildings attack | 0x43ff14 / 0x440021 | orders.c `order_execute` | FIXED | target test, turret picture +0x18, self test, state before target |
| 0x20 primary | 0x44011c | orders.c `order_execute` | N/A-in-port | 0x432fd0 is area 5 |
| 0x21 repair | 0x43f45a | orders.c:214 | FIXED | fields after acceptance, +0x14 = 1 |
| 0x22..0x2e building / production | 0x4402ac .. 0x440351 | orders.c `order_execute` | N/A-in-port | the called functions are area 5; dispatch exact |
| 0x2f special action | 0x44036a | orders.c:307 | FIXED | first listed unit only; +0x14 = 1; countdown after acceptance; S_STEALTHUP |
| 0x30 side powers | 0x44049a | orders.c:539 | EXACT | DeathHandAccuracy 0 divides by zero in the original (already recorded) |
| 0x31 player left | 0x4406e5 | orders.c `order_execute` | N/A-in-port | network (RemoveSideObjects 0x4575d0) |
| 0x32 computer takes over | 0x440735 | - | DIFFERENT-kept | network only; no order type in the port |

## Errata for engine-spec-v2

- `awaiting-pickup.md`, 0x4823cd: the phase test reads `[esp+0x60]`,
  myIndex, not `side`.
- `delivery-drop.md`, 0x486862..0x4868af: FindDropTarget is called on the
  same locals NearestBuildingOfClass wrote, so a harvester dropped by a
  carryall walks next to its refinery's entry cell, not the drop cell.
- `repair-pad.md`: the prologue sets `sideRec = GetSide(side)` for every
  unit at 0x47ff37 (update-unit.md shows it), so the UNVERIFIED note about
  class 8 is moot.

## What remains

- AttackUnit 0x47ede0, AttackBuilding 0x47eff0 and the target search
  0x47e760 live in unit.c but are area 4: compared in `combat.md` (all
  three FIXED there).
- Side +0x25418 (write-only statistics) is kept by neither the enter
  state nor DamageTiles.
- World set-up keeps `crate_limit` at NumberOfCrates when crates are off;
  the original sets 0x540ba8 to 0 (game-loop 0x4305b8), which the mission
  outcome test 0x43b9bf (campaign.c:344) reads. Area 1 / 6.
