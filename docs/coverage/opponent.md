# Coverage audit: computer opponent (spec 09, opponent parts of 03 / 06)

Port files: `src/core/opponent.c` (2482 lines), `src/core/opponent.h`,
`src/core/skirmish.c:176-182`, `src/core/world.c:47-50, 338-340`.
Original: the opponent module `0x401a30`..`0x40a463` (its source file is
named with the two-letter abbreviation) plus the text reader `0x437c00`.
Every routine below was read in `text.asm` (helpers dumped with the
function index); constants read from the image (`0x4bb310`, `0x4bb36c` =
1.2, `0x4bb378` = 0.1, `0x4bb37c` = 0.01, `0x4bb38c` = 100000,
`0x4bb390` = -1.0, `0x4bb394` = 0.0078125, `0x4bb3a0` = 5.0).
"EXACT (cited)" means the port cites the address branch by branch and the
key branches were spot-checked, not re-traced line by line.

## 1. Summary

| Status | Functions | Bytes |
|---|---:|---:|
| EXACT | 48 | 12,384 |
| PARTIAL | 29 | 14,962 |
| DESCRIBED | 8 | 3,920 |
| MISSING | 15 | 3,248 |
| N/A | 9 | 9,436 (8,572 of it the text-mission reader) |
| **total** | **109** | **43,950** |

Most of what the player sees in a fight (how attack groups behave once
they arrive, how units pick targets, how the base reacts to being hit,
harvester behaviour) sits in the PARTIAL / DESCRIBED rows:
MonitorGroups, DoStopStartStuff, DoDefence, MonitorHarvesters,
RecalculateSideToAttack, GetBestBuilding. Base building, rebuilding,
unit choice, carryalls, upgrades, DoOverrides and the berserk logic are
close to the original.

## 2. Function by function

| Address | Name | Bytes | Status | Port / notes |
|---|---|---:|---|---|
| `0x401a30` | Init | 768 | PARTIAL | `opponent_init` 81-145. Port-only defaults: `RebuildBuildings` (+0x1d45), `SquishInfantry` (+0x1c) and `RepairUnits` (+0x1d14) set to 1 (135-137); the original writes 0 (`bl`, `0x401bc7`, `0x401bd3`, `0x401cd7`). Harmless while every game loads a mission record over it. |
| `0x401d30` | ActivateAI | 960 | PARTIAL | `opponent_activate` 809-846. FreePercentage not reproduced (known). `has_sidebar` is set once from `buildings_of_type[0]` (845); the original's `+0x19ec` is rewritten every tick by DoMCVs from the building icon count. |
| `0x4020f0` | DoAI | 576 | PARTIAL | `opponent_tick` 2456-2482. Order matches except: DoRepairUnits and DoDefendChecks absent (known); berserk sale calls `building_sell` directly instead of queuing order 35 (`0x441b40`); the berserk group conversion also zeroes passes (`make_rampaging` 914) and keeps the old point when the group is empty; port-only early return when `side->active` is false (2460). |
| `0x402330` | CanBuildUnit | 192 | EXACT (cited) | `can_build_unit` 2313. |
| `0x4023f0` | FindBestUnitToBuild | 672 | EXACT (cited) | `find_best_unit_to_build` 2380, `best_general_unit` 2339. |
| `0x402690` | GetBestBuilding | 512 | PARTIAL | `best_building` 401-423. Spread formula and distance term known-open. Not in KNOWN-DIFFERENCES: original keeps every building in the list (walls, concrete, dying ones) and skips only those whose spread priority is exactly 0.0 (`0x40273d`); the best score starts at 0.0 (strict `>`). Port skips walls / concrete / dying (412) and starts at -1.0 (405), so a building with AttackBuildingPriority 0 can be chosen. Distance is Euclidean from the building's pixel tile (bottom row), not Manhattan from the origin. Max 199 candidates. |
| `0x402890` | GetBestUnit | 240 | MISSING | Only reached through AttackBestUnit (purpose 6, never created). Port substitutes GetNearestHostileThing (1634-1647). |
| `0x402980` | ShouldIBuildNow | 96 | EXACT | `should_build_now` 2292. Reads emergency `+0x1d1d`, which the port sets from the wrong place (finding 1). |
| `0x4029e0` | DoRepairs | 224 | PARTIAL | `do_repairs` 1194-1207. Original phases per building (`index % BuildingRepairTicks == tick % BuildingRepairTicks`, `0x402a21`); port runs all buildings when `tick % ticks == 0` (1197). Original threshold is `trunc(maxHp × value)` compared signed; port compares against the float. |
| `0x402ac0` | DoBuildUnits | 128 | PARTIAL | `do_build_units` 2402. Factory exit test without the free-cell check (known). |
| `0x402b40` | DoBuildBuildings | 16 | N/A | empty in the original. |
| `0x402b50` | DoProtection | 512 | PARTIAL | `do_protection` 1225-1259. Strength from a recomputed base strength × pct instead of GetPercentage (stored `+0x0c` or MaxBaseStrength); empty splinter dropped (known). Airlift: original asks `0x455bc0` for a carryall then `0x455c20`; destination first set to the map centre then overwritten by GetBestBasePosition. |
| `0x402d50` | DoDefence | 208 | DESCRIBED | `do_defence` 1503-1531 is not the original (finding 1). |
| `0x402e20` | GetGroupStrength | 96 | EXACT | `group_strength_for` 218. |
| `0x402e80` | free group | 64 | EXACT | `free_group` 245. |
| `0x402ec0` | GroupNewUnits | 1344 | PARTIAL | `group_new_units` 994-1100. Close. A fresh delivery of kind 2 joins the base group `+0x1d3c` (`0x4030d7`); the port joins the `group` argument (same in DoAI, differs during ActivateAI). Final order 0x441320 (order 24) as in the port. |
| `0x403400` | DoAttackBuildings | 320 | EXACT | `do_attack_buildings` 1487. First AttackBestBuilding with side `0xff` → ReturnToBase in the original, Rampaging in the port (via AttackBestBuilding, below). |
| `0x403540` | CreateSplinterGroup | 272 | PARTIAL | `splinter_into` 463 is exact; `create_splinter_group` 490 (reset + drop when empty) is port-only (known). |
| `0x403650` | GetUnitStrength | 176 | EXACT | `unit_strength` 206. |
| `0x403700` / `0x403770` | GetSelected / ResetSelected | 112 / 80 | N/A | preserve the human's selection across DoAI; the port does not share the selection flag. |
| `0x4037c0` / `0x403830` / `0x403890` | SelectedGroup / SelectUnit / ClearUnits | 112 / 96 / 64 | PARTIAL | modelled as explicit unit lists in `group_order` / `unit_order` (known for KickUnitsOutofArea / SendNearestUnit). Lost side effect: DoStopStartStuff's final CommenceOperation orders only the selected (jobless) units; the port orders the whole group. |
| `0x4038d0` | GetBestSideToAttack | 96 | EXACT | `best_side_to_attack` 428-431 (25-call cache). |
| `0x403930` | RecalculateSideToAttack | 544 | DESCRIBED | 432-454. See finding 7. |
| `0x403b50` | MonitorGroups | 4368 | PARTIAL | `monitor_groups` 1557-1732. See findings 2, 3, 4, 9. |
| `0x404c60` | GetBestBasePosition | 160 | PARTIAL | `base_position` 313-324 uses the yard origin + 1; original uses the retreat point `0x457310` (the port has `building_retreat_point`), falls back to the remembered point only when that is (0,0), remembers only the first value (`+0x24 == -1`), clamps to the map. |
| `0x404d00` | group stable | 80 | PARTIAL | `group_stable` 619 matches the test; the Protect/Defend caller uses it inverted (stage 0 → 1 when **not** stable, `0x404423`). Unreachable purpose. |
| `0x404d50` | any unit recently in action | 80 | MISSING | the stage-4 gate of purposes 5/6/7 (finding 3). |
| `0x404da0` | UnitRecentlyInAction | 80 | MISSING | `+0x2b` against `3 × (rate of fire >> 4)`. |
| `0x404df0` | UnitRecentlyHit | 48 | PARTIAL | inlined at 647 with extra conditions (diplomacy must be 1 and the side active; the original only rejects diplomacy 0). |
| `0x404e20` | ReturnToBase | 128 | EXACT | `return_to_base` 503. |
| `0x404ea0` | SendGroupToPoint | 96 | MISSING | only after GetEnemyBaseWaypoint (dead code) and CommenceOperation purpose 10 (port inlines a move). |
| `0x404f00` | MoraleCheck | 112 | EXACT | `morale_holds` 610 (see the KNOWN-DIFFERENCES correction). |
| `0x404f70` | SetGroupToGuard | 80 | EXACT | `set_group_to_guard` 902. |
| `0x404fc0` | GroupNearTarget | 240 | MISSING | Protect/Defend → Rampaging transition; purposes never created. |
| `0x4050b0` | GetPercentage | 128 | EXACT | `strength_share` 1467. |
| `0x405130` | DoRepairUnits | 528 | MISSING | known. |
| `0x405340` | all units at full hp | 96 | EXACT | inlined 1675-1684. |
| `0x4053a0` | DoRepairUnits helper | 96 | MISSING | with DoRepairUnits. |
| `0x405400` | GetInitialBuildingPositions | 400 | EXACT (cited) | 706. |
| `0x405590` | MonitorBuildings | 272 | EXACT (cited) | 2019. |
| `0x4056a0` | RebuildBuildings | 880 | EXACT (cited) | 2231. |
| `0x405a10` | placement walker | 1584 | EXACT (cited) | 2126-2183. |
| `0x406040` / `0x4060a0` | pick next / give up | 96 / 176 | EXACT (cited) | 2187, 2098. |
| `0x406150` | DoStopStartStuff | 1472 | DESCRIBED | `stop_start_stuff` 630-691. See finding 2. |
| `0x406710` | group has units | 80 | MISSING | stage-4 gate. |
| `0x406760` | CommenceOperation | 544 | PARTIAL | `commence_operation` 566. Rampaging: original searches only when the group has no target, writes the hostile's tile into the group point, and calls `0x40a280` first; purpose 6 calls `0x40a280` first. |
| `0x406980` | SetUnitToGuard | 64 | EXACT | via 902. |
| `0x4069c0` | AttackBestBuilding | 304 | PARTIAL | `attack_best_building` 543-563. Side `0xff` → ReturnToBase (port: Rampaging); point from the building pixel (`x >> 21`, bottom row; port: origin); also sets idle 0, purpose 5 and runs CommenceOperation; the no-building branch sets stage 4, active, strength and runs CommenceOperation (port sets only purpose and budget). |
| `0x406af0` | AttackObject | 304 | PARTIAL | `attack_object` 517-540. See finding 6. |
| `0x406c20` | FindMostAppropriateTarget | 448 | DESCRIBED | inlined 670-684. Original: other units of the group that are recently in action, squared distance `< 0xfff`, whose current target is not a hidden unit; pending target `+0x30/+0x32` first, else current target; neither a sandworm nor an air unit; the **last** match wins. Port: first comrade with a current target, no in-action filter, `> 0xfff`. |
| `0x406de0` | ShouldIBuildHarvester | 32 | N/A | returns 1. |
| `0x406e00` / `0x406e30` | ShouldIBuildCarryall / ShouldIBuildUnit | 48 / 128 | EXACT | 2426, 2323 (but `+0x08` is also set by DoDefence in the original, finding 1). |
| `0x406eb0` | DoBuildCarryalls | 176 | EXACT | 2417 (checked). |
| `0x406f60` | FindGroupForDelivery | 128 | EXACT (cited) | 859. |
| `0x406fe0` | DoAttackApproachers | 240 | N/A | gated by GuardBuildings, which ActivateAI clears. |
| `0x4070d0` | GetUnitInBase | 208 | MISSING | callers unreachable (purpose 7, DoAttackApproachers). |
| `0x4071a0` | count groups of a purpose | 64 | EXACT | `groups_with_purpose` 1212. |
| `0x4071e0` | GetNearestHostileThing | 624 | PARTIAL | `nearest_hostile` 360. Distance from the building origin instead of its pixel tile; port also excludes `UNIT_CARRIED`, which the original's `0x400144` mask does not contain. |
| `0x407450` | AttackBestUnit | 256 | DESCRIBED | replaced by nearest-hostile code at 1634-1647; purpose 6 is never created, so unreachable in both. |
| `0x407550` | GetAveragePositionOfGroup | 176 | PARTIAL | `group_average` 342; port excludes dying units and returns false when empty. |
| `0x407600` / `0x407740` | GetEnemyBaseWaypoint / stub | 320 / 32 | N/A | only reached from stage 7, which nothing writes (spec correction). |
| `0x407760` | DoUnitFacings | 208 | EXACT (cited) | 752. |
| `0x407830` .. `0x408640` | GetBestBuildingToBuild, FindRandomBuildingPosition, CanAIPlaceBuilding, CanAIPlaceConcrete, NeedBuilding, FindNewPositonForBuilding, ConcreteAlready, FindAlternativePlace | 2,412 | EXACT (cited) | 1784-2094. |
| `0x407f80` | DoDefendChecks | 624 | MISSING | known. |
| `0x4081f0` | MergeGroups | 96 | EXACT | 890. |
| `0x408250` / `0x4082e0` | squared distances | 144 / 96 | PARTIAL | inlined with tile coordinates and differing `<` / `<=` edges. |
| `0x408340` / `0x408380` | is sandworm / is air | 64 / 64 | EXACT | inlined. |
| `0x408720` | UpgradeBuildings | 176 | EXACT | 2268. |
| `0x4087d0` | BuyUnitsFromStarport | 352 | PARTIAL | `buy_units_from_starport` 2431-2454. See finding 8. |
| `0x408930` | ShouldIBuyUnit | 336 | PARTIAL | inlined 2442-2448. See finding 8. |
| `0x408a80` | MonitorHarvesters | 416 | DESCRIBED | `monitor_harvesters` 1386-1401. See finding 5. |
| `0x408c20` | DoMCVs | 240 | PARTIAL | `do_mcvs` 1160-1191. See finding 10. |
| `0x408d10` | defend-area group lookup | 64 | MISSING | DefendArea plumbing. |
| `0x408d50` | DoSpecialWeapons | 1202 | PARTIAL | `do_special_weapons` 1363-1383. Phase gate `(tick + side) & 31` and berserk gate missing (1365 uses `tick & 31`, no `+0x1e` check); GetBestSideToAttack is called on every pass before the switch (RNG order); saboteur / fremen also need `0x4096d0` (a factory can build it). Engineer strike: original keeps the group when no side is found and merges into the base group when no building is found; port sends it home (1343, 1349). Target tile from the object's pixel position, not its origin. |
| `0x409210` / `0x4092e0` | ItemReady / GetBestTarget | 208 / 256 | EXACT | 1262, 1282. |
| `0x4093e0` / `0x409560` | DoSaboteur / DoFremen | 384 / 368 | EXACT | 948, 966, 922. |
| `0x4096d0` | factory can build | 48 | MISSING | see DoSpecialWeapons. |
| `0x409700` | DoOverrides | 576 | EXACT | 1404 (checked branch by branch). |
| `0x409940` | InIconList | 96 | EXACT | 2304. |
| `0x4099a0` / `0x409b00` | DealWithMCV / CanIDeployMCVHere | 352 / 224 | DESCRIBED | inlined spiral 1172-1189 with `building_mcv_area_free`; see finding 10. |
| `0x409be0` | KickUnitsOutofArea | 288 | PARTIAL | known (one unit per pass). |
| `0x409d00` | GetPlaceToMoveTo | 320 | EXACT (cited) | 1966. |
| `0x409e40` | SendNearestUnit | 224 | MISSING | DoDefence and DefendArea. |
| `0x409f20` | SendSomeUnitsToAttackBuilding | 192 | MISSING | DefendArea. |
| `0x409fe0` | NoFriendlyUnits | 224 | EXACT (cited) | 1862. |
| `0x40a0c0` | LetAITakeOver | 448 | MISSING | called from `0x4578e0` (side module; callers `0x440747`, `0x44505f`): ActivateAI, then armed units outside the base go into Rampaging groups of 20. No port counterpart; looks multiplayer-only (a player leaving), not verified. |
| `0x40a280` | drop bad unit target | 128 | PARTIAL | merged into the drop loop 1583-1596 (finding 9). |
| `0x40a300` | rampage budget | 16 | EXACT | `RAMPAGE_BUDGET`. |
| `0x40a310` | debug log | 32 | N/A | |
| `0x40a330` | berserk trigger | 320 | EXACT | `berserk_check` 1106. |
| `0x437c00` | text `[opponent]` reader | 8572 | N/A | retail ships only compiled `.MIS`; the port copies the binary record (`opponent_load_parameters` 147). |

### Parameter block (spec 3.5): read and used by the port?

Used: FirstAttackBuildingDelay, TimeBetweenBuildingAttacks,
AttackBuildingStrength, ProtectStrength, MaxBaseStrength (+ flag
`+0x1d20`), GuardGroupSize (only to clear DefendArea), the random
percentages except BuildUnitRandomPercentage, MaxProtectGroups,
EmergencyBuildRate, HarvestersPerRefinery, CarryallsPerRefinery,
BuildingRepairTicks, SpecialWeaponDelay, MoraleModifier,
AirliftPercentage, UnitBuildRate, ProtectTicks, DefendTicks (wrongly,
finding 1), AirliftAndAttack, RebuildBuildings, SquishInfantry,
SquishRange, BESERK, EnablePractice, BuyUnits, UpgradeBuildings,
DontSell, SpeedWeight, HPWeight, Morale, CashStash (jobs 4, 5, 6, 8),
UnitBuildPriority, ProtectUnit, BuildingRepairValue,
AttackBuildingPriority, BuildRatio, MaxBuildings, TimeBeforeRebuilding
(stored, unread, as in the original), `+0x0a` unit spread.

Loaded but without effect in the port although the original uses them:
the DefendArea list and count (needs DoDefendChecks), UnitRepairTicks,
RepairUnits, RepairGuardingUnits, UnitRepairValue, CashStash[RepairUnits]
and `+0x1d08` max repairs per pass (DoRepairUnits), BaseDefenceRadius /
MaxGuardGroups (only on code paths that are off), FreePercentage
(awaiting decision).

Ignored by the original as well (no reader outside Init and the text
reader, searched over the whole `.text`): BuildUnitRandomPercentage
`+0xf6d`, MinBaseStrength `+0xf48`, DefendStrength `+0xf3f`,
MaxAttackUnitGroups `+0xf41`, MaxAttackBuildingGroups `+0xf42`,
MaxDefendGroups `+0xf44`, RecogniseThreat `+0x1d06`, MinMorale `+0x1d1e`,
FirePowerWeight `+0x1008`, DefendBuildingPriority `+0x108c`,
AttackSidePriority `+0x19ed`. AttackChance `+0xf47` is read only in the
dead stage-7 branch.

## 3. Findings ranked by player-visible impact

### High

1. **DoDefence (`0x402d50`) is a guess and turns on emergency production
   (port-only).** Original: per building on its own phase
   (`index % DefendTicks == tick % DefendTicks`), when `+0x41` (time since
   hit, the port's `age`) `< DefendTicks` it sets opponent byte `+0x08`
   (the "build units regardless of the cash stash" flag that DoOverrides
   clears every 8 ticks and ShouldIBuildUnit reads at `0x406e8a`); then,
   only with DefendArea (`+0x1d`), SendNearestUnit moves one unit of group
   `+0x1d07` (order 19, not an attack) to the attacker's tile when the
   attacker is a ground unit. It never touches `+0x1d1d`. Port
   (1503-1531): one building per call, gated on `tick % DefendTicks == 0`,
   sets `opponent->emergency` (the `+0x1d1d` model), which makes
   ShouldIBuildNow use EmergencyBuildRate (default 1: a unit pick every
   tick) and bypass the stash, and sends the nearest armed base / guard
   unit to attack. In the original `+0x1d1d` is written only by the
   DefendArea case of MonitorGroups (`0x4047fc`), which needs
   DoDefendChecks. Effect: in the port any hit on a computer building
   floods production; in the original it only lifts the cash stash.
   `src/core/opponent.c:1503-1531`, `2294`.

2. **DoStopStartStuff (`0x406150`) differs in ways that decide how
   groups fight.** `opponent.c:630-691`.
   - The comrade-retarget roll is inverted: the original skips the unit
     when `rand % divisor == index % divisor` (`0x4064ba`, `je` skip), so
     7 of 8 idle units retarget each pass; the port retargets only on
     equality (668), 1 in 8.
   - Return value: the original returns 1 only when a recently hit unit
     reacted (step 2). The port also returns true for every unit with an
     opponent attack order and a target (643), which suppresses the
     rest of the group logic.
   - Step 1 (attack order on a unit target) is missing: out of weapon
     range by more than `IgnoreDistance` (`0x6b13bc`) → clear the order
     bit and pending target and rerun CommenceOperation for that unit.
   - Step 3: a unit with the order bit that is not recently in action is
     released (bit cleared, counted jobless); missing.
   - Step 4 (every 256 ticks per unit, a unit without a target walks to a
     spice-bloom / crate cell, stage < 7 or > 11, in the 11 × 11 cells
     around it, `0x406584`..`0x40669d`): missing entirely.
   - Unarmed hit units move away only in state 2 (`0x406317`); port
     always. Retarget is not limited to armed units in the original.
   - Only jobless units are selected for the final CommenceOperation;
     the port orders the whole group.

3. **MonitorGroups attack-group handling (`0x403eff`..`0x40425c`).**
   `opponent.c:1612-1653`.
   - The Rampaging conversion is inverted: the original converts a
     purpose-5 group whose DoStopStartStuff returned 1 after more than 10
     passes with probability 63/64 (`test al, 0x3f; je skip`,
     `0x403f33`); the port with 1/64 (1622). Spec 9.3 says 63/64.
   - DoStopStartStuff runs only after more than 10 passes for purposes
     5, 6, 14 and 10 (`0x403f08`, `0x404199`, `0x404283`, `0x40436e`);
     the port runs it every pass and returns early when it reports busy
     (1620-1627), skipping morale and stage logic. The original goes on:
     a morale failure calls ReturnToBase and falls through.
   - Stage 4 (idle) re-target needs `0x404d50` false (no unit recently in
     action) and `0x406710` (group has units); then a detached
     defend-area group returns to its area, else three idle passes →
     AttackBestBuilding with the group's own target side and average
     position. Port uses `stage == IDLE || no target` and its own side
     choice; purpose 6 uses a nearest-hostile search with no original
     basis (1634-1647).
   - The empty-group test uses the stored strength `+0x0c == 0`, before
     the strength is recomputed (`0x403dd5`); the port counts units
     (1605).
   - Rampaging (`0x404274`): budget 0 → ReturnToBase but continues;
     retarget only in stage 4, through GetNearestHostileThing into the
     group point, budget decremented only when > 0, stage set to 2. The
     port retargets every pass the group is not busy (1690-1700) and
     re-issues the attack order every 16 ticks.

4. **Returning groups release their units at a different place.**
   Original: unit tile inside the side's base box exactly
   (`x` in `+0x262ea..eb`, `y` in `+0x262e8..e9`, `0x404393`), after a
   DoStopStartStuff pass when passes > 10. Port: own building bounding
   box grown by 2 tiles (1663-1673). With GetBestBasePosition (yard
   origin + 1 instead of the retreat point `0x457310`,
   `opponent.c:313-324`), returning and airlifted units end up elsewhere.

5. **MonitorHarvesters (`0x408a80`) is a guess.** `opponent.c:1386-1401`.
   Original on `(tick + side) & 31` (port `tick & 31`): (a) an unarmed
   crushing unit (template `+0x35`) hit within 10 by an infantry unit
   drives onto the attacker (squish), missing in the port; (b) an idle
   (state 2) uncarried harvester is put in state 11 directly
   (`0x486130`); the port searches spice itself and sends a move order;
   (c) a harvester hit within **10** below a quarter of its hp goes to
   state 13; the port uses `< 2` (1394), so it almost never retreats,
   and issues order 23 instead.

### Medium

6. **AttackObject (`0x406af0`) writes the wrong fields and squishes
   differently.** The original stores the target in `+0x26` / `+0x0c`
   (`target_side` / `target_index`); the port writes `attacker_side` /
   `attacker_index` (`+0x30` / `+0x32`, 522-523), the fields that
   DoStopStartStuff reads as "who hit me". Air target: the original
   clears `+0x32` and returns. Squish: squared distance `< SquishRange`
   and only the attacker's template byte `+0x31` is tested (no infantry
   check on the target); the move is issued without setting order bit
   20. Unit attacks do not set bit 20 inside AttackObject (callers do).
   Port: Manhattan `<=`, needs an infantry target, always sets the bit.

7. **RecalculateSideToAttack (`0x403930`) is described, not ported.**
   Original: score = buildings (flag filter `& 0x44`) + 3 × units;
   distance = truncated Euclidean distance between the centres of the two
   sides' base boxes; when > 0, `score = trunc(score / (distance ×
   0.0078125))`; clamped to at least 1; then `× (80 + rand % 40) / 100`
   (unsigned); × 4 when the side's opponent record is inactive (any human
   side, not just `local_side`). Port (432-454): Manhattan from the first
   building to the opponent's base point, `/128 + 1`, no clamp,
   `local_side` only.

8. **Starport purchases.** BuyUnitsFromStarport buys the whole stock of
   a wanted slot while `credits − price > CashStash[Starport]`
   (unsigned), at most 6 kinds per pass, an MCV capped at 1; the port
   picks one unit per slot (2450). ShouldIBuyUnit's factor is 1.2 when
   the side has fewer than 4 unit icons (`+0x261ac`) and 5.0 when spice
   is within 200 of capacity (not only exactly full); the practice-mode
   MCV case (no yard, no MCV, `rand & 7 == 5`) is missing.

9. **MonitorGroups bookkeeping.** `opponent.c:1560-1607`.
   - Every 16 ticks: the empty-group deactivation also covers group 0
     and does **not** exempt the Guarding group (`+0x1d3d`); the
     exemptions are the base group and `+0x1d07` (the port exempts the
     guard group and purpose 15, 1565). The oversize split runs for every
     group (active or not), takes GetPercentage(g, 50) and then copies
     the whole 44-byte record onto the clone (`0x403c81`); the port
     builds a fresh record and copies four fields (1571-1580).
   - Target drop: a dead target sets stage 4; a free record only clears
     the index; the air / sandworm drop (`0x40a280`) clears the index
     without stage 4 and runs only for the group of the tick. The port
     sets stage 4 in every case (1592-1595).
   - The berserk base-group conversion needs `+0x1e == 1` exactly and
     also sets stage 4, passes 0, no target and the point (`0x403d4e`).

10. **DoMCVs / DealWithMCV.** An idle (state 2 only) MCV on a valid spot
    deploys only if the side has no building icons or the MCV's `+0x2e`
    is set (`0x408cd6`); a side with a sidebar keeps its MCV. The port
    deploys any idle or hunting MCV (1167-1170). DealWithMCV kicks own
    units out of the 3 × 3 box, records it in `+0xf2c..` and sets
    `+0x1d49` (the pending-placement flag of RebuildBuildings) as a side
    effect; none of this is in the port. CanIDeployMCVHere needs bits 13
    and 15 on all nine cells and allows own occupants; the port uses
    `building_mcv_area_free`.

11. **DoSpecialWeapons phase and berserk gate** (table): wrong tick phase
    for sides other than 0 and no berserk check, so special weapons fire
    on different ticks and also while berserk.

### Low

12. DoRepairs per-building phase, DoProtection airlift details,
    ActivateAI `has_sidebar` (845), GetNearestHostileThing distance
    origin, CommenceOperation for Rampaging, Init defaults, LetAITakeOver
    missing, and the purposes 3 / 4 / 6 / 7 / 15 code paths written from
    prose but unreachable in both programs until DoDefendChecks exists.

## 4. Port-only behaviour

- `do_defence` sets `emergency` and orders attacks (1514, 1527, 1530).
- `opponent_tick` returns when `side->active` is false (2460).
- MonitorGroups exempts the Guarding group and purpose 15 from
  deactivation (1565, 1606).
- `create_splinter_group` resets the destination and drops it when empty
  (490-500; known).
- Returning box margin of 2 tiles (1669).
- Purpose 6 retarget by nearest hostile unit (1634-1647).
- Purpose 15 case (1703-1727): attacks with two units per intruder, no
  buildings, no emergency, no box refresh, no `+0xf18` delay;
  unreachable.
- `make_rampaging` zeroes `passes` (914) where the berserk conversion in
  DoAI does not.
- Init defaults 1 for RebuildBuildings, SquishInfantry, RepairUnits
  (135-137).
- Skirmish (`skirmish.c:176-182`) copies record 0 of `prac.mis` to every
  computer side and activates them; the original activates the records
  whose byte `+1` the mission file sets (`0x43095a`). Whether the
  original's skirmish setup copies records the same way was not traced.

## 5. Corrections

KNOWN-DIFFERENCES.md (Opponent):
- **The MoraleCheck entry is not a real difference.** MonitorGroups
  recomputes `+0x0c` with GetGroupStrength right before the purpose
  switch (`0x403e1a`..`0x403e1f`), so the stored value MoraleCheck
  compares is the fresh one; the port's recompute is equivalent. The
  second half of the entry (splinter callers) stays valid.
- **The GetBestBuilding entry is incomplete:** add the filter differences
  (walls / concrete / dying excluded in the port, zero-priority buildings
  skipped in the original, start value 0.0 vs -1.0, Euclidean distance
  from the pixel tile).
- **The DoDefendChecks entry:** add that the port's DoDefence sets the
  emergency flag itself, and that the original's emergency `+0x1d1d`
  comes only from the base defend area (`0x4047f4`..`0x404805`), together
  with the `+0xf18` attack-delay bump every 16 ticks while the base area
  is threatened (`0x404b28`).

Spec 09:
- 9.3: stage 7 is never written (the only `+0x1d, 7` store, `0x487574`,
  is another record); the stage 7 / 8 branch of purposes 5 / 16 / 18,
  AttackChance `+0xf47`, GetEnemyBaseWaypoint and SendGroupToPoint from
  it are dead code.
- 9.3, Protect / Defend: stage 0 → 1 happens when the group is **not**
  stable (`0x404423`).
- 9.3, "Every call": the air / sandworm test is `0x40a280` and only for
  the group of the tick; a free target record clears the index without
  stage 4.
- 9.4 DoStopStartStuff step 3: the retarget roll skips on equality
  (7 / 8 retarget); the return value is set only by step 2.
- 9.2 / 9.5: FirePowerWeight, DefendBuildingPriority, MinMorale,
  RecogniseThreat, MinBaseStrength, DefendStrength,
  BuildUnitRandomPercentage and the Max{AttackUnit, AttackBuilding,
  Defend}Groups limits have no reader; "used elsewhere" for
  FirePowerWeight is wrong.
- 9.5 working fields: `+0x08` is "ignore the cash stash" (storage full
  or, from DoDefence, a building hit recently), not only "spice storage
  full".
- 9.5 MonitorHarvesters: the squish case needs an infantry attacker and
  a crushing unarmed unit; the timers count in 8-tick units.

## 6. Fix status (2026-11-12)

Every PARTIAL, DESCRIBED and MISSING row of section 2 was re-read in
`text.asm` and ported in `src/core/opponent.c`; the rows below give the
new state. "done" means the port now follows the routine branch by
branch; the remaining differences are entries of
`docs/KNOWN-DIFFERENCES.md` (Opponent).

| Address | Name | Now |
|---|---|---|
| `0x401a30` | Init | done: the record is cleared and given the original defaults (RebuildBuildings, AirliftAndAttack, RepairUnits, SquishInfantry 0; DefendArea, `+0x19ec`, `+0x18` 1; `+0x24` / `+0x28` −1; `+0x02`, `+0x1d07`, `+0x1d3d` 0xff); the named working fields are read from the record, also after the mission record replaces it. |
| `0x401d30` | ActivateAI | done: `+0x19ec` is cleared only in practice games (DoMCVs raises it), the base defend area is written into the record (`+0x1d54 + n × 20`, `+0x1d51`, `+0x1d52`), the marks are cleared. FreePercentage stays awaiting decision. |
| `0x4020f0` | DoAI | done: GetSelected first, DoRepairUnits and DoDefendChecks in place, the berserk sale queues order 35, the berserk conversion as `0x402233`, ClearUnits and ResetSelected last; the port-only return on an inactive side is gone. |
| `0x402690` | GetBestBuilding | done: every building is a candidate unless its spread priority is 0, unsigned spread, Euclidean distance to the pixel tile, the `+0xf64` term (1.0 in every mission), strict comparison from 0.0. |
| `0x402890` | GetBestUnit | done (`best_unit`). |
| `0x4029e0` | DoRepairs | done: per-building phase, truncated threshold. |
| `0x402ac0` | DoBuildUnits | done: the exit test through `production_find_factory(…, true, …)`, which already searches without spawning (no change to `production.c` was needed). |
| `0x402b50` | DoProtection | done: GetPercentage, no reset or drop of the splinter group, purpose-3 count, pixel tile. The airlift still asks `transport_request` for both `0x455bc0` and `0x455c20`, so the base position is computed before the carryall check. |
| `0x402d50` | DoDefence | done (finding 1). |
| `0x402ec0` | GroupNewUnits | done: marks, kind-2 deliveries to the base group, harvester deliveries clear the group flags, deviated units' group fields, berserk joining. |
| `0x403540` | CreateSplinterGroup | done: the port-only wrapper is gone; the unsigned spread. |
| `0x403700` / `0x403770` / `0x4037c0` / `0x403830` / `0x403890` | selection marker | done: `+0x19` is the marker, with GetSelected / ResetSelected; every unit order goes to the marked units through generators that filter as the originals do. |
| `0x403930` | RecalculateSideToAttack | done (finding 7); GetBestSideToAttack now recomputes on the 25th call. |
| `0x403b50` | MonitorGroups | done (findings 2, 3, 4, 9); inactive groups go through their purpose as in the original; the stage-7 waypoint branch is dead code and not ported. |
| `0x404c60` | GetBestBasePosition | done. |
| `0x404d00` | group stable | done (Protect / Defend use it inverted). |
| `0x404d50` / `0x404da0` / `0x404df0` / `0x406710` / `0x40a280` | in action / recently hit / group exists / drop target | done. |
| `0x404ea0` | SendGroupToPoint | done. |
| `0x404fc0` | GroupNearTarget | done. |
| `0x405130` / `0x4053a0` | DoRepairUnits / CanSpendCash | done. |
| `0x406150` | DoStopStartStuff | done (finding 2), including the special-cell probe (`specials_take_at`, `0x436660`) and the landing cell (`delivery_landing_cell`, `0x486510`). |
| `0x406760` | CommenceOperation | done. |
| `0x4069c0` | AttackBestBuilding | done. |
| `0x406af0` | AttackObject | done (finding 6). |
| `0x406c20` | FindMostAppropriateTarget | done. |
| `0x4070d0` | GetUnitInBase | done. |
| `0x4071e0` | GetNearestHostileThing | done: pixel tiles, mask `0x400144`, index written even when only a building was found. |
| `0x407450` | AttackBestUnit | done. |
| `0x407550` | GetAveragePositionOfGroup | done. |
| `0x407f80` | DoDefendChecks | done. |
| `0x408250` / `0x4082e0` | squared distances | done. |
| `0x4087d0` / `0x408930` | starport | done (finding 8). |
| `0x408a80` | MonitorHarvesters | done (finding 5). |
| `0x408c20` / `0x4099a0` / `0x409b00` | DoMCVs / DealWithMCV / CanIDeployMCVHere | done (finding 10). |
| `0x408d10` | GetDefendGroupId | done. |
| `0x408d50` / `0x4096d0` | DoSpecialWeapons | done (finding 11): berserk gate, `(tick + side) & 31`, GetBestSideToAttack before the phase, the factory test for saboteur and Fremen, the engineer group as in the original, target tile from the pixel position. |
| `0x409be0` / `0x409e40` / `0x409f20` | Kick / SendNearestUnit / SendSomeUnitsToAttackBuilding | done. |
| `0x40a0c0` | LetAITakeOver | not applicable: only the player-left handling of network games (`0x440747`, `0x44505f`) calls it through `0x4578e0`. |
| `0x4093e0` / `0x409560` | DoSaboteur / DoFremen | the marks and CommenceOperation of the original added. |

Findings 1 to 12: done; the base box (finding 4) is the one BuildableSet
(`0x454d70`) keeps in `Side.base_*`. Section 4: every port-only behaviour
is gone. Section 5: the MoraleCheck, GetBestBuilding and DoDefendChecks
entries of KNOWN-DIFFERENCES are replaced by the port itself.

The retreat point without buildings (`0x4574de..0x4575b7`) is ported in
`building_retreat_point`: the first non-flying unit's tile, else the base
box centre, with a false result. The count-0 branch of the building path
(`0x45744e`) cannot run, because the anchor building is always within
reach of itself. Spec 09 claims GetBestBasePosition takes "the primary
construction yard"; it takes this retreat point.

Further spec 09 corrections found while porting: the DefendArea intruder
scan covers the whole grown area four times per pass (not four rows);
`+0xf60` / `+0xf64` are 1.0 in Init (`0x4bb370`) and in every mission, so
the distance term of GetBestBuilding is active; the random spread offsets
are loaded unsigned; GetBestSideToAttack keeps a side for 24 calls; the
empty-group test of MonitorGroups skips inactive groups, which then run
their purpose; the DefendArea idle spread moves units to random cells of
the area, guarded only against a zero height.
