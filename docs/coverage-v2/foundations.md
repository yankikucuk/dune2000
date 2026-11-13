# Coverage v2: foundations (area 1)

Comparison of the port with `engine-spec-v2/01-foundations/`
(`entry-and-tick.md`, `game-loop.md`, `sides.md`, `objects.md`,
`map.md`, `occupancy.md`, `order-queue.md`, `side-lists.md`), 2026-11-13.
One row per function of the area's `scope.tsv`. Status words as in
`mission-script-campaign.md`: **EXACT**, **FIXED**, **MISSING->ADDED**,
**DIFFERENT-kept** (reason given; listed in `docs/KNOWN-DIFFERENCES.md`),
**N/A-in-port**. Fatal-error paths of the original (Error_412d70 never
returns) are not reproduced anywhere; they are listed in
KNOWN-DIFFERENCES ("fatal paths of the allocators and cell helpers",
"fatal paths of the mission set-up") and not repeated per row.

## Summary

| Status | Functions |
|---|---:|
| EXACT | 43 |
| FIXED | 12 |
| MISSING->ADDED | 1 |
| DIFFERENT-kept | 9 |
| N/A-in-port | 21 |
| **Total** | **86** |

## Entry, game loop, tick and pacing

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x432650 | main | `src/main.c:1572` `main`, `:1406` `run_game` | N/A-in-port | Outer state switch, DirectX / sound start-up and shutdown: platform and menu code (decision 3); the colour bytes and side colour identity are set by `world_init` / `world_start`. |
| 0x432e70 | sub_432e70 (trig tables) | `src/core/trig.c:5` `trig_init`; tangents `src/interface/hud.c:162` | EXACT | Same constants and evaluation order, truncation. UNVERIFIED: x87 `fsin` / `fcos` against the C library's last bit at truncation boundaries. |
| 0x4303c0 | GameLoop | `src/main.c:372` `start_mission`, `src/core/world.c:361` `world_begin_mission`, `:421` `world_tick` | FIXED | Mission start in GameLoop's order: skirmish slot colours after LoadGraphics' draws (`0x432328`, rejection draw `rand & 7`, not 4 / 7, unique; the port shuffled), mission and map, SetupMission, then BuildableSet + starting cash + heard icon counts per side (`0x4308d3`), ActivateAI per marked record (`0x43095a`, was before BuildableSet), the icon tables again (`0x4309dd`), the local reveal (`0x430a6e`), ISideList per side after the set-up (`0x430bc4`, was before the skirmish houses were drawn), RefreshAllSideStatus; crate limit 0 in the campaign and with crates off (`0x4305b8`, `0x4325ee`). The tick order `0x43183c..0x431e59` matches. Kept: the time / never seed (KNOWN-DIFFERENCES "the random seed of a mission"); the quick save every 250 ticks with `g_794178` (`0x431e75`) is not in the port (no FastSave option); the outcome speech does not hold the world (existing entry); UI, music, network parts belong to areas 8 to 11. |
| 0x432a80 | ModelTick | `src/core/world.c:402` `model_tick_all` | FIXED | Repairs, power and cash drip now run for the eight created sides regardless of the in-use flag (the port tested `active`). |
| 0x4327d0 | DoRepairs | `src/core/production.c:817` `production_repairs` | FIXED | Side `ticks & 7` is repaired whatever its in-use flag (`0x4327f0` tests only `side > count`). Cost, affordability against spice + cash, clamp, flag clears exact. |
| 0x4328c0 | sub_4328c0 (power, speech) | `src/core/production.c:866` `production_update_power` + `power_transition_sounds` | FIXED | UpdatePower for all eight sides. The local side's speech runs inside its own pass; it reads only that side, so the outcome is the same. The reference ratio `+0x245b4` is written by the power-bar draw `0x40d1e4` in the original and at the end of the tick in the port; in single player every tick follows exactly one draw, so the outcome is the same (settled 2026-11-13, KNOWN-DIFFERENCES "no difference"). |
| 0x4329c0 | sub_4329c0 (cash drip, storage) | `src/core/world.c:387` `world_update_credits`, `src/core/credits.c:89` | FIXED | All eight sides (was in-use sides only); capacities 2000 / 1500, clip and drip rule exact. |
| 0x440830 | sub_440830 (object update) | `src/core/world.c:311` `model_tick` | FIXED | All created sides; BuildableSet after every released building (`0x440a0b`, missing); the sale refund unsigned `(cost - harvester) >> 1` (was signed `/ 2`). Counter decrements of harvesters, carryalls (flag 0x800), requests and per-template counts exact. The debug checksums (`g_794138`) are N/A. |
| 0x445370 | sub_445370 (order step) | `src/core/orders.c:24` `orders_process` | EXACT | Single player: queue 0 only. The network queues are deferred. |
| 0x445260 | ProcessOrderQueue | `src/core/orders.c:24` | EXACT | With one latency all orders are due in insertion order; the port runs those due (`<=`), the original those equal to the tick, which in single player is the same. The out-of-sync report is network only. |
| 0x4302d0 | rand_4302d0 | `src/core/rng.h` `rng_next` | EXACT | |
| 0x4ae050 | srand | `src/core/rng.h` `rng_seed` | DIFFERENT-kept | The function is exact; where the seed is set differs (KNOWN-DIFFERENCES "the random seed of a mission"). |
| 0x4ae060 | rand | `src/core/rng.h` `rng_next` | EXACT | `seed * 214013 + 2531011`, `(seed >> 16) & 0x7fff`. |
| 0x442ea0 | GetTickCount wrapper | `platform_ticks_ms` (`src/platform`) | N/A-in-port | Platform call. |
| 0x443aa0 | sub_443aa0 (run a tick?) | `src/core/game_clock.c:66` `game_clock_should_tick` | FIXED | The 100-frame pattern position runs on across seconds (the port restarted it every second); network wait N/A. |
| 0x443920 | sub_443920 (pattern, limit) | `src/core/game_clock.c` `game_clock_rebuild_schedule` | FIXED | Step `frames / (rate - slowdown)` with `frames` the word 0x4ddccc (100 after the reset 0x442bea, then the frames GameLoop drew in the last second, set through 0x443880 from the timer 0x49ff8f), double arithmetic and truncation as the x87 code; built at the mission start, on a speed change and when the measured frame rate changes. |
| 0x443880 | sub_443880 (set frame rate) | `src/core/game_clock.c` `set_frame_rate` | MISSING->ADDED | A non-zero frame count that differs from 0x4ddccc replaces it and rebuilds the pattern. The frames are counted as GameLoop does (0x430e2e, cleared under a menu page at 0x430dbb; `count_game_frame` in `src/main.c`). |
| 0x443af0 | sub_443af0 (pacing reset) | `src/core/game_clock.c:12` `game_clock_init` (from `enter_game`) | EXACT | Pacing globals reset at the mission start; the misc order queue is network only. |
| 0x442ae0 | sub_442ae0 (pacing globals, latency) | `src/core/orders.h` `ORDER_LATENCY_SINGLE`, `game_clock_init` | DIFFERENT-kept | Latency 2 for game types 0 / 1 exact. `frig.txt` (latency and mask overrides read from the working directory, `0x442b0f`) is not read: a developer file, not shipped. Network constants deferred. |
| 0x442d90 | sub_442d90 (sync slots) | - | N/A-in-port | Network out-of-sync check. |
| 0x442890 | sub_442890 | - | N/A-in-port | Raises waiting orders' due tick to `g_6b2358`, which stays 0 outside network games. |
| 0x444f60 | sub_444f60 (misc queue) | - | N/A-in-port | Queue-leave and latency-change system orders: network only. |

## Sides, slots and memory

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a11c0 | CreateSide | `src/core/world.c:30` `world_init` -> `side_create` | EXACT | Eight sides at the mission start, in use. |
| 0x43cf70 | CreateSideThunk | - | N/A-in-port | `jmp` thunk. |
| 0x4a1250 | GetSide | `world->sides[i]` | N/A-in-port | Array index; the range error is fatal in the original. |
| 0x4a12a0 | GetUnit | `side_object` + kind tests | N/A-in-port | Pointer arithmetic; callers test the kind. |
| 0x4a1330 | GetBuilding | `side_object` + kind tests | DIFFERENT-kept | The original also returns null for a side out of use (`0x4a1384`); in the port only the network leave clears `active`, which is deferred. The 'AttackUnit' label quirk is message text only. |
| 0x4548b0 | InitSide | `src/core/side.c:5` `side_create`, `world_start` | EXACT | Free list 0..999 popped from the tail (slot 999 first), lists empty, in use, eleven primary words `0xffff`, power reference `0xffff`, production records `0xffff`. The impossible 'Delivery list improperly initialised' checks are dead (SUMMARY quirk). |
| 0x455560 | sub_455560 | `production_recompute_buildable` | EXACT | Icon tables rebuilt from scratch. |
| 0x457a10 | sub_457a10 | `Side.starport_order_total` cleared by `side_create` | EXACT | |
| 0x454c40 | sub_454c40 | `src/core/world.c:361` `world_begin_mission` | FIXED | Cash from the starting-cash table at GameLoop's place (`0x4308f2`, after SetupMission); the skirmish table now comes from LoadObjectives' tail. |
| 0x454c60 | PopFreeSlot | `src/core/side.c:30` `side_allocate` | EXACT | LIFO: the last freed slot is taken first. The stale head pointer has no effect on allocation. |
| 0x454c80 | LinkSlot | `src/core/side.c:30` | EXACT | Appended at the list tail. |
| 0x454cd0 | FreeSlot | `src/core/side.c:53` `side_release` | EXACT | Payload zeroed, pushed on the free tail. |
| 0x457a20 | sub_457a20 | `src/core/campaign.c:195` `drop_targets_on_side` | EXACT | |
| 0x4370f0 | MemAlloc | - | N/A-in-port | Tracked heap; the port's records are static. |
| 0x437250 | MemFree | - | N/A-in-port | |
| 0x437310 | MemFreeAll | - | N/A-in-port | |
| 0x434200 | sub_434200 (pointer mode) | `src/interface` | N/A-in-port | Area 9 (SetPointerMode). |
| 0x4342b0 | sub_4342b0 | `src/core/campaign.c:397` | EXACT | |
| 0x4342e0 | sub_4342e0 | `src/core/campaign.c:397` `campaign_record_eliminations` | EXACT | Unused sides are numbered too. |

## Object allocation

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x43d2e0 | ModelAddUnit | `src/core/unit.c:382` `unit_spawn` | FIXED | A unit of a side other than the local one starts hunting outside network games (`0x43d708`; the port did it only in the campaign, so skirmish computer units stood idle); the Death Hand enters state 7 through SetUnitState (`0x43d5b4`, fresh-state flag). Birds (class 15) are checked against the map and the building cells and mark their cell like vehicles (`0x43d2fc`, `0x43d7b3`). Kept (KNOWN-DIFFERENCES): signed cell bytes of the position (`0x43d494`), the request count clamp is equivalent. |
| 0x43dc40 | sub_43dc40 (lay concrete) | `src/core/building.c:202` `building_lay_concrete` | EXACT | Also called for the map's values 60..62 since 2026-11-13 (unreachable with the shipped TILEDATA.BIN). |
| 0x43dde0 | building allocator | `src/core/building.c:400` `building_spawn` | EXACT | Field by field fill of the delivery vs the port's memset gives the same record; harvester id 0xff skipped (shipped id is valid). |
| 0x43e460 | ModelAddBullet | `src/core/bullet.c:19` `bullet_spawn` | FIXED | Homing steps doubled after the ballistic fall speed (`0x43e6c8`); the velocity is the 32-bit product `speed * dx` (`0x43e63d`). The facing bytes `+0x44..+0x46` all hold `dir / (32 / frames)` (`0x43e6d8..0x43e73c`, 2026-11-13; the port kept the raw direction in `+0x45` / `+0x46`, so the homing turn started from a wrong frame unless the bullet had 32). Kept: the lost slot at distance 0 (`0x43e62f`, existing entry), the dropped bomb's altitude from a non-unit firer. |
| 0x43e780 | AddClickPuff | `src/interface/interface.c:57` | DIFFERENT-kept | The stray clear of `0x50f0ac` (SUMMARY quirk) is left out (existing entry). |
| 0x43e820 | explosion allocator | `src/core/explosion.c:8` `explosion_spawn` | FIXED | The position keeps the low 16 bits of the whole pixel shifted by 16 (`0x43e872`), dropping any fraction; every port caller was checked against its original call (2026-11-13) and passes the same whole pixels. |

## Map, cells, shroud

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4a1e70 | UnitAtPoint | `src/core/combat.c:244` `combat_unit_on_tile` | FIXED | The side output: the cell's side is written before the search and kept for a skipped hidden vehicle (`0x4a1f82`) and an infantry cell without a match (`0x4a2072`); 0xff only on the "none" exits and a vehicle search without a match (2026-11-13). |
| 0x4a1e00 | UnitStandsOn | `src/core/movement.c:143` `unit_covers_tile` | EXACT | |
| 0x4a20a0 | GetNextUnitOnTile | `src/core/building.c:315` `unit_on_cell`, `src/core/unit.c:531` | EXACT | |
| 0x4a2170 | BuildingCoversCell | `src/core/movement.c:158` | EXACT | |
| 0x4a2240 | BuildingOnCell | `src/core/building.c:161` `building_on_cell` | EXACT | |
| 0x4a22f0 | sub_4a22f0 | - | N/A-in-port | Wrapper; callers use `building_on_cell`. |
| 0x4a2320 | BuildingAtCell | - | N/A-in-port | Wrapper. |
| 0x4349d0 | UpdateShroudEdges | `src/core/shroud.c` `shroud_recompute_edges` | FIXED | Neighbour mask with off-map cells shrouded, parity nibble, table `0x4dacd0` exact. Fixed: the radar pixel of every cell of the rectangle whose shape is not 1 is copied, revealed cells included (`0x434bd1`); RevealCircle no longer copies on its own. |
| 0x434cc0 | RevealAroundUnits | `src/core/unit.c:2469` `units_reveal_shroud` | EXACT | |
| 0x435fe0 | RevealAroundBuilding | `src/core/building.c:183` | EXACT | |
| 0x436040 | RevealCircle | `src/core/shroud.c:67` | EXACT | A radius of 8 or more is fatal; the port clamps to 7. |
| 0x4361a0 | CellInBounds | `src/core/map.h` `map_contains` | EXACT | |
| 0x436160 | sub_436160 | `src/core/bullet.c` `cell_has_spice` | EXACT | |
| 0x4361d0 | sub_4361d0 | `src/core/building.c` `tidy_wall` | EXACT | Inlined. |
| 0x435740 | FreeInfantrySpot | `src/core/movement.c:45` | EXACT | |
| 0x434260 | ClearShroudAll | `src/core/shroud.c:96` `shroud_reveal_all` | EXACT | With the crate's full radar redraw (`0x486f75`) folded in. |
| 0x436400 | ClearCrateSlots | `world_init` memset | N/A-in-port | The table is cleared with the world. |
| 0x436420 | FindFreeCrateSlot | `src/core/specials.c:22` | EXACT | |
| 0x4a2ce0 | FindCellSpiral | `src/core/movement.c:65` `movement_free_cell_spiral` | EXACT | Tables `0x4e710c..0x4e7114`, mask `0x63f8 == 0x6000`, map edge `< size - 1`. |

## Occupancy

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x4351b0 | sub_4351b0 | `src/core/unit.c:1781` | EXACT | |
| 0x4352e0 | sub_4352e0 | `src/core/unit.c:1807` | EXACT | |
| 0x435410 | sub_435410 | `src/core/unit.c:647` | EXACT | |
| 0x435620 | sub_435620 | `src/core/unit.c:621` | EXACT | |
| 0x435880 | MarkBuildingCells | `src/core/building.c:345` `claim_cells` | FIXED | The take-over gate is UnitAtPoint at the cell's top-left pixel with its kind filter and its side (2026-11-13; the port's own `movement_unit_on_tile`, which had no kind filter, is removed). |
| 0x435b90 | RemoveBuildingCells | `src/core/building.c:676`, `:1029`, `:365` | EXACT | |
| 0x435c10 | UnmarkBuildingCells | `src/core/building.c:365` `release_cells` | EXACT | |
| 0x435dd0 | RemoveUnitTileData | `src/core/movement.c` `unit_remove_tile_data` | FIXED | Infantry clear their slot bits in both cells, every other unit (aircraft, birds, sandworms included) bit 3 with the side reloaded from bits 25..27; bit 28 of the unit stays. Its only caller is the entry into a building (`0x47f20a`); the fatal empty-cell errors are not reproduced (KNOWN-DIFFERENCES, allocators). 2026-11-13. |

## Order queue

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x442800 | sub_442800 | - | N/A-in-port | Network counters. |
| 0x442910 | sub_442910 | - | N/A-in-port | Returns 0. |
| 0x442920 | sub_442920 | - | N/A-in-port | System-order merge (network). |
| 0x443b40 | sub_443b40 | - | N/A-in-port | Misc queue (network). |
| 0x443cb0 | sub_443cb0 | `src/core/orders.c:13` `orders_queue` | EXACT | Due tick = tick + latency; sorted by due tick and sequence equals insertion order in single player. The port's 256-order array replaces the heap list. |
| 0x443fc0 | sub_443fc0 | - | N/A-in-port | Network send. |
| 0x444110 | sub_444110 | `src/core/orders.c:13` | EXACT | Sequence stamp. |
| 0x444500 | sub_444500 | `ORDER_LATENCY_SINGLE` | N/A-in-port | Callers are network paths. |

## Side lists

| Address | Name | Port | Status | Notes |
|---------|------|------|--------|-------|
| 0x456200 | sub_456200 (unit to side) | `src/core/unit.c:2321` `unit_transfer_side` | FIXED | The cell code `0x45625c..0x456416` is RemoveUnitTileData's (`unit_remove_tile_data`): an aircraft clears bit 3, not bit 23, as in the original (2026-11-13). |
| 0x4565f0 | sub_4565f0 (building to side) | `src/core/building.c:952` `building_capture` | FIXED | A copy that is selected (`+0x35 == 1`) clears every side's selection and stays selected (`0x456760`, 2026-11-13). |
| 0x4568c0 | sub_4568c0 | `src/core/building.c:514` `building_reelect_primary` | EXACT | |
| 0x457660 | sub_457660 | `src/core/building.c:519` | EXACT | Inlined. |

## Errata for engine-spec-v2

* `entry-and-tick.md`, "Tick pacing": correct as written; worth stating
  that the pattern makes the tick rate follow the frame rate below the
  limit (`0x4ddccc` is a frame count, not a time).
* `sides.md` 0x434200: the scope line's "local side" wording is already
  corrected in the text.
* No transcription error found in this area.

## What remains

* Birds at creation and RemoveUnitTileData's bit 3 rule (together).
* The bullet facing bytes with BulletTick's homing turn.
* The captured building's selection; UnitAtPoint's side output; the
  take-over filter of MarkBuildingCells.
* Owner's decisions: the random seed, the frame pacing consequence, the
  fatal paths.
