# Port against engine-spec-v2, area 07: the computer opponent

Comparison of 2026-11-13. Reference: `engine-spec-v2/07-opponent/`
(`scope.tsv`, 112 entries) and `SUMMARY.md` (quirks of area 7). Port files:
`src/core/opponent.c` / `opponent.h`, the opponent record bytes of
`src/data/mission_file.c` (copied whole, `MIS_OPPONENT` 0x58), the base
centre in `src/core/building.c` and the pickup-slot query in
`src/core/transport.c`.

Every function of the scope was read in the transcription and compared
with its port counterpart branch by branch: conditions, constants, call
order, random draws (number and order), integer widths and signedness,
x87 arithmetic and the record fields. Line numbers are those of the
commit that adds this file.

## Status words

| Status | Meaning |
|---|---|
| EXACT | does what the transcription does, nothing changed in this pass |
| FIXED | differed; changed in this pass to do what the transcription does |
| MISSING->ADDED | had no counterpart; added in this pass |
| DIFFERENT-kept | still differs, with the reason (recorded in docs/KNOWN-DIFFERENCES.md) |
| N/A-in-port | not needed in the port (debug trace sinks, network play) |

## Summary

| Status | Rows |
|---|---:|
| EXACT | 78 |
| FIXED | 24 |
| MISSING->ADDED | 2 |
| DIFFERENT-kept | 4 |
| N/A-in-port | 4 |
| **total** | **112** |

`scope.tsv` lists 112 entries (111 functions and the jump table of
DoSpecialWeapons). The stage-7 branch of MonitorGroups, also added in
this pass, is counted in the MonitorGroups row (FIXED).

## Function by function

Port names are `static` functions of `src/core/opponent.c` unless a file
is given.

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x401a30 | InitAI | `opponent_init` 207 | FIXED | `+0xf1c` 6000, `+0xf20` 5000, `+0xf3c` 15, `+0x1d22` 0xffff and the distance factors `+0xf60` / `+0xf64` 1.0 were not written; the port-only defaults of the base group (0xff), pending template and repair pad (-1) are gone, every mirrored field now comes from the record (`load_working_fields` 166, groups 123, initial list 147). |
| 0x401d30 | ActivateAI | `opponent_activate` 2207 | FIXED | repair pad group from FindBuildingGroupOfClass (below); `+0xf24` stored; both delays and the hard build rate truncated by `_ftol` (`spread_activation` 679, `+0xf1c` read unsigned); starting units grouped when the game type is not skirmish. The fatal 'not initialised' check (tech level or starting cash 0, 0x401d79) and FreePercentage (0x402091) are DIFFERENT-kept in KNOWN-DIFFERENCES. |
| 0x4020f0 | DoAI | `opponent_tick` 3926 | FIXED | DoAttackApproachers is called while GuardBuildings is set; the repair condition reads the repair pad group (0xff none). Order of calls, berserk sales (order 0x23) and the rampage turn of the tick's group match. |
| 0x402330 | CanBuildUnit | `can_build_unit` 3723 | FIXED | money is spice + cash without the drips (0x40237e). |
| 0x4023f0 | FindBestUnitToBuild | `find_best_unit_to_build` 3790, `best_general_unit` 3749 | EXACT | byte harvester count (0x40243b), MCV draw `(r & 7) == 1`, float sum, x87 score, NaN handling and the final tests match. |
| 0x402690 | GetBestBuilding | `best_building` 697 | EXACT | unsigned spread, zero-value skip, 199 candidates, strict `>` from 0.0. |
| 0x402890 | GetBestUnit | `best_unit` 734 | FIXED | an unordered compare (NaN priority) takes the unit (0x4028d3). Dead in retail (no AttackUnit group is created). |
| 0x402980 | ShouldIBuildNow | `should_build_now` 3701 | EXACT | |
| 0x4029e0 | DoRepairs | `do_repairs` 3284 | EXACT | phase per slot, template flag 0x200, unsigned max hp x value, money > 10 unsigned. |
| 0x402ac0 | DoBuildUnits | `do_build_units` 3815 | EXACT | |
| 0x402b40 | DoBuildBuildings | none | N/A-in-port | empty apart from the debug trace. |
| 0x402b50 | DoProtection | `do_protection` 3347 | FIXED | the airlift touches the unit (map centre, then GetBestBasePosition, which also remembers the base) only after FindFreePickupEntry found a slot (`transport_free_request_slot`, transport.c 47). |
| 0x402d50 | DoDefence | `do_defence` 3680 | EXACT | |
| 0x402e20 | GetGroupStrength | `group_strength_for` 378 | EXACT | |
| 0x402e80 | FindFirstFreeGroup | `free_group` 396 | EXACT | returns -1 for the original's 0. |
| 0x402ec0 | GroupNewUnits | `group_new_units` 2504 and helpers 2407..2468 | EXACT | berserk and normal walks, pending count, deviated units' own groups (budget 2, the class-7 draw), deliveries, the deploy actions and the guard order match. |
| 0x403400 | DoAttackBuildings | `do_attack_buildings` 3656 | EXACT | the unsigned timer spread and the double AttackBestBuilding are kept. |
| 0x403540 | CreateSplinterGroup | `splinter_into` 871 | EXACT | |
| 0x403650 | GetUnitStrength | `unit_strength` 364 | FIXED | template dwords read unsigned and truncated through `_ftol`; no signed overflow left (same results). |
| 0x403700 | GetSelected | `save_selection` 461 | EXACT | the warning for a second selected unit is a debug output (N/A). |
| 0x403770 | ResetSelected | `restore_selection` 474 | EXACT | |
| 0x4037c0 | SelectedGroup | `mark_group` 444 | EXACT | |
| 0x403830 | SelectUnit | `mark_unit` 434 | EXACT | |
| 0x403890 | ClearUnits | `clear_marks` 425 | EXACT | |
| 0x4038d0 | GetBestSideToAttack | `best_side_to_attack` 850 | EXACT | |
| 0x403930 | RecalculateSideToAttack | `recalculate_side_to_attack` 812 | DIFFERENT-kept | the building count tests byte `+0x08` of the building record, which the port does not model: every building counts 1 (in the original "almost every building"; spec UNVERIFIED). The rest, the weight clamp and the draws, match. |
| 0x403b50 | MonitorGroups | `monitor_groups` 2029, `monitor_group_sizes` 1706, `check_group_targets` 1734 and the purpose parts 1765..2007 | FIXED | stage-7 branch added (MISSING->ADDED, dead path); patrol box test fixed (below). The scan's unused row computation is not made, so a grown area without rows does not divide by zero (DIFFERENT-kept). |
| 0x404c60 | GetBestBasePosition | `base_position` 579 | EXACT | |
| 0x404d00 | GroupStable | `group_stable` 1120 | EXACT | |
| 0x404d50 | RecentlyInAction | `group_in_action` 1163 | EXACT | |
| 0x404da0 | UnitRecentlyInAction | `unit_in_action` 1149 | EXACT | |
| 0x404df0 | UnitRecentlyHit | `unit_recently_hit` 1157 | EXACT | |
| 0x404e20 | ReturnToBase | `return_to_base` 909 | EXACT | |
| 0x404ea0 | SendGroupToPoint | `send_group_to_point` 897 | EXACT | |
| 0x404f00 | MoraleCheck | `morale_holds` 1107 | FIXED | 32-bit unsigned product, signed division and compare made explicit (same results). |
| 0x404f70 | SetGroupToGuard | `set_group_to_guard` 2326 | EXACT | includes SetUnitToGuard. |
| 0x404fc0 | GroupNearTarget | `group_near_target` 1132 | EXACT | |
| 0x4050b0 | GetPercentage | `strength_share` 1692 | FIXED | 32-bit product made explicit (same results). |
| 0x405130 | DoRepairUnits | `do_repair_units` 1651 | EXACT | |
| 0x405340 | GroupAtFullHealth | `group_at_full_health` 1968 | EXACT | |
| 0x4053a0 | CanSpendCash | `can_spend_cash` 1636 | EXACT | |
| 0x405400 | GetInitialBuildingPositions | `gather_initial_buildings` 2096 | DIFFERENT-kept | the 150th entry ends the original with a fatal error; the port stops filling the list (KNOWN-DIFFERENCES). |
| 0x405590 | MonitorBuildings | `monitor_buildings` 2893 | DIFFERENT-kept | the original reads the state dword of whatever object holds the slot; the port only looks at a building (KNOWN-DIFFERENCES). |
| 0x4056a0 | RebuildBuildings | `rebuild_buildings` 3109 | FIXED | money without the drips. |
| 0x405a10 | PlaceConcreteOrBuilding | `place_concrete_step` 3003, `place_building_step` 3037 | FIXED | placing the building clears record byte `+0x0b` (0x405fd6). |
| 0x406040 | QueueConcreteOrBuilding | `pick_next_item` 3065 | EXACT | |
| 0x4060a0 | BuildStalled | `give_up_pending_building` 2975 | EXACT | |
| 0x406150 | DoStopStartStuff | `stop_start_stuff` 1347 and helpers 1212..1313 | EXACT | chase test `d2 - R`, the ClearUnits quirk and the crate probe are kept; the unarmed weapon read at index -1 is not (KNOWN-DIFFERENCES). |
| 0x406710 | GroupExists | `group_has_units` 405 | EXACT | |
| 0x406760 | CommenceOperation | `commence_operation` 962 | EXACT | |
| 0x406980 | SetUnitToGuard | inside `set_group_to_guard` 2326 | EXACT | |
| 0x4069c0 | AttackBestBuilding | `attack_best_building` 1045 | EXACT | |
| 0x406af0 | AttackObject | `attack_object` 1012 | EXACT | |
| 0x406c20 | FindMostAppropriateTarget | `most_appropriate_target` 1180 | EXACT | the attacker-side hostility byte is used for both branches; side 0xff reads as 0 (KNOWN-DIFFERENCES). |
| 0x406de0 | ShouldIBuildHarvester | inside `find_best_unit_to_build` 3790 | EXACT | always 1. |
| 0x406e00 | ShouldIBuildCarryall | inside `do_build_carryalls` 3830 | EXACT | |
| 0x406e30 | ShouldIBuildUnit | `should_build_unit` 3733 | FIXED | money without the drips. |
| 0x406eb0 | DoBuildCarryalls | `do_build_carryalls` 3830 | FIXED | money without the drips. |
| 0x406f60 | FindGroupForDelivery | `find_group_for_delivery` 2279, `set_up_group_minus_one` 2264 | FIXED | with every group taken, "group -1" (the record's bytes +0x00..+0x2b) is set up as in 0x406fa6; the callers' writes beyond the record are not made. |
| 0x406fe0 | DoAttackApproachers | `do_attack_approachers` 3320 | MISSING->ADDED | dead in retail (ActivateAI clears GuardBuildings). |
| 0x4070d0 | GetUnitInBase | `unit_in_base` 1898 | EXACT | |
| 0x4071a0 | NumberOfGroupsDoingTask | `groups_with_purpose` 3304 | FIXED | counts group 0 too. |
| 0x4071e0 | GetNearestHostileThing | `nearest_hostile` 758 | EXACT | |
| 0x407450 | AttackBestUnit | `attack_best_unit` 1079 | EXACT | |
| 0x407550 | GetAveragePositionOfGroup | `group_average` 623 | EXACT | |
| 0x407600 | GetEnemyBaseWaypoint | `enemy_base_waypoint` 1799 | MISSING->ADDED | reached only from the stage-7 branch; its unused random draw is made. |
| 0x407740 | NoHostileUnitsWithinRange | inside `enemy_base_waypoint` 1799 | EXACT | a stub that returns 1, so the waypoint loop runs once. |
| 0x407760 | DoUnitFacings | `do_unit_facings` 2142 | EXACT | |
| 0x407830 | GetBestBuildingToBuild | `best_building_to_build` 2947 | FIXED | ratio divided and compared at x87 precision, NaN taken; money without the drips. |
| 0x407970 | FindRandomBuildingPosition | `random_building_position` 2778 | EXACT | a zero span divides by zero in the original (KNOWN-DIFFERENCES). |
| 0x407ae0 | CanAIPlaceBuilding | `can_place_building` 2681 | EXACT | |
| 0x407d80 | CanAIPlaceConcrete | `can_place_concrete` 2718 | EXACT | |
| 0x407f80 | DoDefendChecks | `do_defend_checks` 1590 | EXACT | a zero period is skipped (KNOWN-DIFFERENCES). |
| 0x4081f0 | MergeGroups | `merge_groups` 2313 | EXACT | |
| 0x408250 | UnitDistanceSquared | `unit_distance_squared` 328 | EXACT | |
| 0x4082e0 | UnitCellDistanceSquared | `unit_tile_distance_squared` 335 | EXACT | |
| 0x408340 | IsSandworm | `is_sandworm` 348 | EXACT | |
| 0x408380 | UnitRefusesOrders | `is_untargetable_unit` 355 | EXACT | |
| 0x4083c0 | NeedBuilding | `needs_building` 2932 | EXACT | |
| 0x408430 | FindNewPositonForBuilding | `find_new_position` 2829 | EXACT | pass 2 walks on from pass 1's last position, as transcribed. |
| 0x408570 | ConcreteAlready | `concrete_already` 2746 | EXACT | |
| 0x408640 | FindAlternativePlace | `find_alternative_place` 2808 | EXACT | |
| 0x408720 | UpgradeBuildings | `upgrade_buildings` 3148 | FIXED | asks CanUpgrade (`production_can_upgrade`) only; the port-only "next level costs nothing" refusal is gone. |
| 0x4087d0 | BuyUnitsFromStarport | `buy_units_from_starport` 3889 | FIXED | money without the drips; the MCV cap quirk (class against type index) is kept. |
| 0x408930 | ShouldIBuyUnit | `should_buy_unit` 3864 | EXACT | |
| 0x408a80 | MonitorHarvesters | `monitor_harvesters` 3558 | EXACT | |
| 0x408c20 | DoMCVs | `do_mcvs` 3260 | EXACT | |
| 0x408d10 | GetDefendGroupId | `defend_group_of_area` 1385 | EXACT | |
| 0x408d50 | DoSpecialWeapons | `do_special_weapons` 3522, `do_engineer_strike` 3462, `strike_tile` 3437 | EXACT | |
| 0x409202 | (jump table of DoSpecialWeapons) | none | N/A-in-port | table and padding, no code. |
| 0x409210 | ItemReady | `item_ready` 3390 | DIFFERENT-kept | with an empty unit icon list the original still reads icon entry 0 (a stale value); the port has no icon array and answers "not listed". |
| 0x4092e0 | GetBestTarget | `best_target` 3410 | EXACT | |
| 0x4093e0 | DoSaboteur | `do_saboteur` 2371, `send_raid` 2343 | FIXED | SelectedGroup(g, 1): busy units are selected too. A side to attack of 0xff is not passed to GetBestBuilding (KNOWN-DIFFERENCES). |
| 0x409560 | DoFremen | `do_fremen` 2389, `send_raid` 2343 | FIXED | as DoSaboteur. |
| 0x4096d0 | HasExitForUnit | `factory_can_deliver` 3509 | EXACT | |
| 0x409700 | DoOverrides | `do_overrides` 3585 | FIXED | money without the drips (both tests unsigned); the emergency sale's 10 % test at x87 precision with the maximum read unsigned (0x409881). |
| 0x409940 | InIconList | `unit_in_icon_list` 3713 | EXACT | |
| 0x4099a0 | DealWithMCV | `deal_with_mcv` 3219 | EXACT | |
| 0x409b00 | CanIDeployMCVHere | `can_deploy_mcv_here` 3176 | EXACT | |
| 0x409be0 | KickUnitsOutofArea | `kick_units_out_of_area` 3194 | EXACT | |
| 0x409d00 | GetPlaceToMoveTo | `place_to_move_to` 2863 | EXACT | |
| 0x409e40 | SendNearestUnit | `send_nearest_unit` 1399 | EXACT | |
| 0x409f20 | SendSomeUnitsToAttackBuilding | `send_some_units_to_attack_building` 1426 | EXACT | |
| 0x409fe0 | NoFriendlyUnits | `no_friendly_units` 2759 | EXACT | |
| 0x40a0c0 | TakeOver | none | N/A-in-port | reached only through LetAITakeOver from the network code. |
| 0x40a280 | CheckGroupTargetUnit | `drop_unfit_unit_target` 926 | EXACT | |
| 0x40a300 | RampageTime | `RAMPAGE_BUDGET` 74 | EXACT | the constant 10000. |
| 0x40a330 | CheckBerserk | `berserk_check` 2575 | FIXED | "poor" reads spice + cash without the drips. |
| 0x410410 | CellOwnBuildingOrConcrete | `mark_own_cell` 2659 | EXACT | |
| 0x457310 | GetBaseCentre | `building_retreat_point`, building.c 136 | EXACT | |
| 0x4578e0 | LetAITakeOver | none | N/A-in-port | network play only. |
| 0x4a2c70 | FindBuildingGroupOfClass | `repair_pad_group` 2188 | FIXED | the first repair pad template whose house mask has the bit of the side index (the original's quirk), else 0xff; the port took the last repair pad of any house. |

## Record

`src/data/mission_file.c` copies each side's 0x1db8-byte record whole
from file offset 0x58 (`MIS_OPPONENT`); `opponent_load_parameters` and
`opponent_copy_record` now fill every mirrored field from it, the
32 group records (+0x2c) and the initial building list (+0x5ac, count
+0xf0c) included. Fields the port reads straight from the record:
every parameter, `+0x0b`, `+0x1d`, `+0x1e`, the defend areas, `+0xf24`.
Fields mirrored as named members (written back nowhere, as before): the
cached target side and its timer, the flags `+0x06`, `+0x08`, `+0x09`,
the counters `+0x0c`, `+0x10`, `+0x1d28`, the remembered base position,
the attack timer, the build box, the pending building, the groups and
the initial list.

## Quirks of SUMMARY.md, area 7

All are reproduced except where noted: the unread keywords and
TimeBeforeRebuilding; MaxBuildings overwritten outside practice;
GuardBuildings cleared at activation; `+0xf24` written and never read;
FindBuildingGroupOfClass testing the side index; the airlift `<=`;
MaxProtectGroups counting Protect groups and returning from the whole
function; the double AttackBestBuilding and the unsigned timer factor;
the weight clamp and the wrong-record flag tests of
RecalculateSideToAttack (building `+0x08` not modelled, see above);
FindMostAppropriateTarget's hostility tests (an attacker side of 0xff
reads as 0, not past the table); the 32 CheckGroupTargetUnit calls; the
record copy of a split; GuardBuilding's low byte as the side; the dead
"stage 2 becomes 3"; the patrol's reserved-box test; the target cleared
without the stage change; the unit-class choice of the scan;
DoStopStartStuff's chase test and its ClearUnits quirk. Not reproduced:
the scan's unused remainder, which divides by zero for an area without
rows (KNOWN-DIFFERENCES).

## Errata for engine-spec-v2

- `activation.md`, ActivateAI prose: "split off into a new free group
  (CreateSplinterGroup with purpose 0xff)" - the 0xff is CreateSplinterGroup's
  destination group argument, not a purpose (the code block is right).
- `base-building.md`, GetBestBasePosition notes: "with no buildings it
  writes 0, 0 (UNVERIFIED beyond a glance)" contradicts the transcription
  of GetBaseCentre in `activation.md` (first ground unit's cell, else the
  middle of the base box).
- `defence-and-repair.md`, first bullet: "the guard group
  `guardGroup_1d15`" names the RepairGuardingUnits byte; the guard group
  is `guardGroup_1d3d` (the sentence corrects itself).

## What remains

Nothing of the scope is left unread. Open items are the DIFFERENT-kept
rows above and the "awaiting decision" entries of
docs/KNOWN-DIFFERENCES.md, section "Opponent (computer side)".
