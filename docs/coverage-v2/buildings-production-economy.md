# Coverage against engine-spec-v2: buildings, production, economy

Area 5 of engine-spec-v2 (`05-buildings-production-economy/`, its
`scope.tsv`, 56 functions) held against the port on 2026-11-13, branch by
branch: conditions, constants, call order, random draws, integer widths
and signedness, float arithmetic and record fields. Every difference
found was fixed or is listed in [KNOWN-DIFFERENCES](../KNOWN-DIFFERENCES.md).

Status words: **EXACT** (already did what the transcription does),
**FIXED** (changed in this pass), **MISSING->ADDED**, **DIFFERENT-kept**
(with the reason), **N/A-in-port** (transcribed with another area or not
code).

## Summary

| Status | Rows |
|---|---:|
| EXACT | 19 |
| FIXED | 29 |
| MISSING->ADDED | 2 |
| DIFFERENT-kept | 1 |
| N/A-in-port | 5 |
| **total** | **56** |

## Functions

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x483a80 | UpdateBuilding | src/core/building.c:973 `building_update` (+ `animate` :837, `smoke` :928, `state_dying` :802) | FIXED | State 2 tests the first weapon (+0xc) instead of the turret byte +0xf. The smoke emitters use the image byte +0x19 (uncropped height, now read by `src/data/resource.c`) instead of the cropped height, and the whole-pixel position (the fraction of +0x0 / +0x4 dropped). Kept guards: activity rate 0, smoke period 0, more than 8 emitters (KNOWN-DIFFERENCES). |
| 0x432fb0 | FinishSale | building.c:986..992 (inline in `building_update`) | EXACT | state 0x11, flag 0x20000, the tick ends. |
| 0x4863a0 | SetBuildingState | - | N/A-in-port | area 3 (03-units/set-state.md); the port writes the state where the original calls it (never away from 0x11 in this area's paths). |
| 0x47f370 | BuildingAttackTile | - | N/A-in-port | area 3 / units agent. |
| 0x47fa70 | SpawnBuildingInfantry | building.c `building_spawn_survivors` | N/A-in-port | area 3 / units agent. |
| 0x47fc70 | FreeCellAround | building.c `survivor_destination` | N/A-in-port | area 3 / units agent. |
| 0x42e650 | DoIconBuild | src/core/production.c:918 `production_tick` (`tick_building_record` :785, `tick_unit_record` :830, `tick_upgrade_record` :882), `production_local_announcements` :376 | FIXED | A step of 0 is no longer skipped (its charge, possibly negative, is paid); a held unit entry clears its factory's busy flag; a finished unit waiting for an exit leaves the flag alone on later ticks; the entry is emptied whenever an exit was found (ModelAddUnit's answer ignored); only the record type is cleared; the upgrade adds `charge & 0xffff`, keeps the progress unclamped and reads its step from dword +0x30 + level * 4; the palace items are announced on the finishing tick (no port-only pending mark); the previous progress (+0x26520) is kept. The building record holds the group, the template is MyVersionOfBuilding's (DIFFERENT representation, same template). The status speech was EXACT. |
| 0x43da00 | ModelBuildBuildingPick | production.c:479 | FIXED | Port-only "icon listed" test removed (the original accepts any type below 100); fills only the original's fields. |
| 0x43db30 | ModelBuildBuildingCancel | production.c:504 | FIXED | Refund `(uint32)(progress * price) / 0x5a00` at the record's template, only the type cleared. |
| 0x43cf80 | ModelBuildUnitPick | production.c:589 | FIXED | Port-only "icon listed" test removed; the new entry is the first with type -1; the launch byte +0x11 is not cleared. |
| 0x43d1c0 | ModelBuildUnitCancel | production.c:622 | FIXED | Hold test is `progress != 0x5a00`; unsigned refund; only the type cleared (entries 0..7 as before). |
| 0x43ed70 | ModelUpgradePick | production.c:644 | FIXED | Busy test is `type < 0`; fills only the original's fields. |
| 0x43eeb0 | ModelUpgradeCancel | production.c:668 | FIXED | Unsigned refund through the unclamped BuildingCost index; only the type cleared; the wrong-level defect is kept. |
| 0x42e550 | QueueSpecialUnits | production.c:569 `production_charge_palace_items` | FIXED | Picks in unit icon list order (was group order). |
| 0x42e5d0 | AnyUpgradeAvailable | src/interface/interface.c:1877 `any_upgrade_possible` | EXACT | Called for the local side only, as the original's test always asks for it. |
| 0x454d70 | BuildableSet | production.c:345 `production_recompute_buildable` | FIXED | The icon lists are kept in template order (`Side.building_icons` / `unit_icons`, additive fields), one icon per group through MyVersionOf...(group, 1); the refunds compare the old and new lists. Base box, masks, marks and unit rules were EXACT. The sidebar still lists by group (KNOWN-DIFFERENCES, interface). |
| 0x455370 | MyVersionOfBuilding | production.c:245 `my_version_of_building`, building.c:52 `building_house_version` | MISSING->ADDED | The "not listed" form and the group-0xff answer added; the lookup itself was EXACT. |
| 0x455490 | MyVersionOfUnit | production.c:260 `my_version_of_unit`, building.c:67 `unit_house_version` | MISSING->ADDED | As above, without the 0xff shortcut. |
| 0x4555a0 | AddBuildingIcon | production.c:275 `add_building_icon` | FIXED | Ordered list, at most 60; was a per-group map. |
| 0x4555f0 | AddUnitIcon | production.c:285 `add_unit_icon` | FIXED | As above. |
| 0x4576c0 | ISideList | production.c:1049 `production_starport_offers` | FIXED | A starport group is listed when any of its templates has +0x25, with the side's version, in template order (was: group order, flag tested on the version); clears the order, stock and price arrays. Upgrade list kept as group ids (the readers take the group). |
| 0x42a7f0 | HasBuildingOfClass | production.c:959 `side_has_kind` | EXACT | |
| 0x42a840 | SpeedHandicap | src/core/credits.c:128 `credits_speed_percent` | FIXED | Byte 0 / 1 / anything else (was clamped to 0..2). |
| 0x42a890 | CostHandicap | credits.c:121 `credits_cost_percent` | FIXED | As above. |
| 0x42a8e0 | UnitBuildSpeed | production.c:106 `production_unit_factor` | FIXED | Counts the side's buildings of the factory group in its list (dying ones too) and adds HIGH_TECH only for an AT_HIGH_TECH unit (was both ways, by counters); unsigned. |
| 0x42a9f0 | BuildingBuildSpeed | production.c:84 `production_building_factor` | FIXED | Counts class-2 buildings in the list (was the counter of the first yard template's group). |
| 0x42aa90 | UnitCost | production.c:34 | FIXED | Unsigned `pct * cost / 100`. |
| 0x42aac0 | BuildingCost | production.c:54 | FIXED | Reads dword +0x1c + index * 4 without clamping (index 4 = first build step). |
| 0x42ab00 | FindExitBuilding | production.c:755 `production_find_factory` | EXACT | The unknown-group error is fatal in the original; the port finds no factory (KNOWN-DIFFERENCES). |
| 0x42afb0 | CanUnitBeBuilt | production.c:552 `production_can_build_unit` | EXACT | |
| 0x42b0b0 | CanUpgrade | production.c:1080 `production_can_upgrade` | EXACT | |
| 0x42b130 | GroundFreeAround | building.c:107 `building_mcv_area_free` | FIXED | The row test `&row[y] >= &row[1]` is kept: a box touching row 0 fails (original defect, kept as original). |
| 0x42b250 | HasStarportOrder | production.c:1090 `starport_order_open` | EXACT | |
| 0x455640 | Spend | credits.c:16 `credits_take` | FIXED | The spice drip pays whenever spice + drip is above the price, a negative price included (was clipped to 0 and charged to the cash drip). |
| 0x4556b0 | AddSpiceIncome | credits.c:31 | EXACT | |
| 0x4556d0 | AddCash | credits.c:36 | EXACT | |
| 0x4556f0 | UpdateCashDrip | credits.c:76 `credits_update_drip` | EXACT | Netting, step and both drains match; the two fatal checks are not reproduced (KNOWN-DIFFERENCES). |
| 0x455920 | UpdatePower | production.c:1006 `production_update_power` | FIXED | Unsigned sums and divisions; template hp 0 guarded (KNOWN-DIFFERENCES). |
| 0x43ea00 | ModelStarportPick | production.c:1149 | FIXED | The total counts only the eight offered types; stock `== 0` and count tests as the original. |
| 0x43eb00 | ModelStarportUnpick | production.c:1167 | FIXED | Refuses only a count of 0. |
| 0x43ed10 | ModelStarportCancel | production.c:1188 | EXACT | |
| 0x43eb70 | ModelStarportPurchase | production.c:1200 | EXACT | Entry 10 overflow and +0x262a4 not modelled (KNOWN-DIFFERENCES). |
| 0x4579e0 | RefundStarportOrder | production.c:1177 `production_starport_refund` | EXACT | Now also called by DeliveryTick. |
| 0x456ce0 | UpdateStarportMarket | production.c:1098 `production_starport_tick` | DIFFERENT-kept | Exact for eight filled offer slots (the shipped data); empty slots draw nothing and write nothing here (the original reads and writes out of bounds, KNOWN-DIFFERENCES). |
| 0x456e10 | DeliveryTick | src/core/delivery.c:187 `delivery_tick` | FIXED | A carryall that cannot be created ends the pass and its entry stays dispatched; a frigate that cannot be created loses the order; the frigate flag +0x262a5 only for a created frigate; an unknown carrier kind ends the pass; the single-unit flag counts every listed unit. |
| 0x435770 | GetBuildingOnConcreteCount | building.c:226 `count_concrete` | EXACT | Fatal errors not reproduced. |
| 0x436210 | TidyMap | building.c:253 `tidy_map` | FIXED | Separate from the neighbour pass; the new wall gets its own frame from it (0x43e38d). |
| 0x436314 | TidyMap jump table | - | N/A-in-port | Data (`WALL_FRAME`, building.c:28). |
| 0x436360 | UpdateWallsAround | building.c:263 `update_walls_around` | FIXED | Skips the centre and needs cell bit 10 before looking up the building (was all nine cells by building only). |
| 0x436e40 | AddBuildingSkirt | building.c:292 `lay_skirt` | EXACT | |
| 0x436f60 | RemoveBuildingSkirt | building.c:292 `lay_skirt` (restore) | EXACT | One rand per non-concrete cell. |
| 0x43e910 | SellBuilding | building.c:1033 `building_sell` | FIXED | +0x3e is stored before the test, so a sale without animation sets it to 0. |
| 0x43e9e0 | ToggleRepair | src/core/orders.c:508 | EXACT | |
| 0x432fd0 | SetPrimaryBuilding | orders.c:492 | EXACT | An empty slot is fatal in the original (KNOWN-DIFFERENCES). |
| 0x436ba0 | EruptSpiceMound | src/core/specials.c:93 `specials_spread_spice` | FIXED | The owner counter starts at side 0 (was the local side). |
| 0x436da0 | RearmOrFreeBloom | specials.c:75 `bloom_reset` | EXACT | |

The capture (0x4565f0), the building allocator (0x43dde0), the cell
stamping (0x435880, 0x435b90, 0x435c10) and the primary re-election
(0x4568c0, 0x457660) belong to area 1 (foundations); they live in
`src/core/building.c` but were not compared here. Two small edits touched
them: the allocator's wall branch now calls TidyMap and
UpdateWallsAround as 0x43e37f..0x43e399 do, and 0x435c10's tail calls
UpdateWallsAround.

## Tests

`tests/test_economy.c` (ctest `economy`) holds one synthetic test per
behaviour change: smoke height and position, wall frames and the sale
counter, the GroundFreeAround row, the one-way HIGH_TECH count, the
unclamped BuildingCost index and the handicap bytes, the Spend paths,
the zero step, the unit entry's busy flag, the upgrade record, the icon
list order, the starport list by group, the starport pick total, the
refused carryall and the spice mound owner.

## What remains

* The sidebar order (interface, `interface_buildable_buildings` /
  `interface_buildable_units`) should read `Side.building_icons` /
  `unit_icons` (KNOWN-DIFFERENCES, "the sidebar shows the icons in group
  order").
* The awaiting-decision entries of KNOWN-DIFFERENCES for this area
  (fatal errors, divisions by zero, out-of-bounds reads and writes).
