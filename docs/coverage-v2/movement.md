# Movement: port against engine-spec-v2 (area 2)

Comparison of 2026-11-13. Reference: `engine-spec-v2/02-movement/`
(`passability.md`, `facings.md`, `free-cells.md`, `crush.md`,
`find-path.md`, `next-square.md`, `step.md`) and its `scope.tsv`, read
with the record layouts of `01-foundations/records.md` and the helpers it
calls (`01-foundations/map.md`: UnitAtPoint 0x4a1e70, UnitStandsOn
0x4a1e00, BuildingCoversCell 0x4a2170, FreeInfantrySpot 0x435740,
GetNextUnitOnTile 0x4a20a0; `01-foundations/sides.md`: GetUnit 0x4a12a0,
GetBuilding 0x4a1330). Every function of the scope was compared branch by
branch: conditions, constants, call order, random draws, integer widths
and signedness, x87 arithmetic and rounding, record fields.

Status words: **EXACT** (the port does what the transcription does),
**FIXED** (differed, corrected in this round), **MISSING->ADDED**,
**DIFFERENT-kept** (differs on purpose, reason given and recorded in
`docs/KNOWN-DIFFERENCES.md`), **N/A-in-port**.

The fatal consistency checks of these functions (`Error_412d70` ends the
program) are not reproduced anywhere in the port; the port goes on with
the code after the check. They are listed once in KNOWN-DIFFERENCES
("fatal consistency checks of the movement code") and not repeated per
row below.

## Summary

| Status | Functions |
|---|---:|
| EXACT | 26 |
| FIXED | 4 |
| MISSING->ADDED | 0 |
| DIFFERENT-kept | 1 |
| N/A-in-port | 1 |
| **total** | **32** |

## Functions

| Address | Name | Port | Status | Notes |
|---|---|---|---|---|
| 0x445ed0 | CanUnitUseSquare | src/core/movement.c:253 (state rules :179, modes :208..:251) | FIXED | Mode 1 with a friendly occupant now asks the unit UnitAtPoint finds at the cell's top-left pixel (`combat_unit_on_tile`, the nearest soldier on an infantry cell; no unit refuses the cell); the port took the first unit of the occupant side on or bound for the cell. Class 5, the bit-28 own-building rule, the state rules 0x18 / 5 / 4, modes 0..3, the hostility table and the terrain bits were already exact. The dead re-test at 0x44622b has no counterpart (no effect). |
| 0x4863c0 | sub_4863c0 (unit on its way) | src/core/movement.c:109 | FIXED | `+0x4f`, `+0x74`, state 7 were exact; it is now applied to the UnitAtPoint result (see 0x445ed0). |
| 0x4863e0 | sub_4863e0 (angle) | src/core/trig.c:29 | EXACT | Polynomial 0x4e3b10 and the four quadrant reflections. The products are formed in 64 bits; for the pixel and cell vectors the callers pass, the 32-bit products of the original cannot overflow, so the results are equal. |
| 0x446520 | sub_446520 (facing 0..31) | src/core/trig.c:62 | EXACT | `(angle + 0x40) % 0x1000 / 128`; the sum is never negative. |
| 0x446560 | sub_446560 (direction) | src/core/movement.c:306 | EXACT | `& 0x1c` equals the original's `& 0xfc` on 0..31. |
| 0x446370 | GetNextSquareInDirection | src/core/movement.c:294 | EXACT | Facing 0x14 takes the `y + 1`, `x - 1` path as in the jump at 0x4463d3. |
| 0x4465a0 | GetNextSquareOnLineToTarget | src/core/movement.c:311 | EXACT | |
| 0x47c1e0 | sub_47c1e0 (turn body) | src/core/unit.c:164 | EXACT | Animation 0 first, delay `+0x1a` from template `+0x3`, tie at 16 turns +1 when the current facing is larger. |
| 0x47c270 | sub_47c270 (turn turret) | src/core/unit.c:179 | EXACT | Flag 0x8000 copies the body facing and skips `+0x56`. |
| 0x446420 | sub_446420 (free neighbour fan) | src/core/movement.c:321 | EXACT | The opposite cell is tried twice, as in the original (no effect). |
| 0x43efa0 | sub_43efa0 (scatter order) | src/core/orders.c:145 (random tries :134) | EXACT | Refused states 0x19, 0x1a, 8, 9, 0x14, 0x13, 0x17; eight draws `(rand & 7) * 4` from the game RNG, then the fan in modes 0 and 2; state 7, or 9 with `+0x14 = 7`. |
| 0x487c90 | sub_487c90 (crush check) | src/core/combat.c:1094 | EXACT | The loop over the cell's occupant side, same cell, Chebyshev pixel distance below 16, every match crushes. The bit-24 flag around it belongs to the UpdateUnit prologue (area 3). |
| 0x487b30 | sub_487b30 (crushed) | src/core/combat.c:1073 | DIFFERENT-kept | Order of the writes, the counters `+0x24a08`, `+0x24a10`, `+0x24c90`, animation 13, KillUnit, 'S_CRUSHMAN', flag 0x400000 and the slot bits are exact. The kill table `+0x24c98` (written, never read) has no field in the port; recorded as "awaiting decision — the kill table +0x24c98". |
| 0x447030 | FindPath | src/core/route_finder.c:566 (detour :527, rescue :456, truncation :490, exits :336..:440) | EXACT | Line walk, both-follower choice (A on ties), both-4 rescue with the re-read counts, truncation (lower raw index on equal distance), all ten exits and their `distLeft` / status writes. Port only, recorded: the start equal to the target returns an empty route (the original loops for ever), spans never go negative, spare list room for the one-past appends; after "Error with route - full" / "Problem with routefind" the port goes on where the original ends. |
| 0x446620 | GetBestAngle | src/core/route_finder.c:75 | EXACT | Equal points answer 4 (the original ends the program; FindPath never passes them). |
| 0x4463f0 | sub_4463f0 (turn by 45 degrees) | src/core/route_finder.c:97 | EXACT | |
| 0x4466e0 | sub_4466e0 (one follower) | src/core/route_finder.c:263 | EXACT | The port's `clockwise` is the original's `clockwise_arg_2c == 0`; list A is called with true, B with false, as 0x4473c1 / 0x447493. |
| 0x4468f0 | sub_4468f0 (two followers) | src/core/route_finder.c:221 | EXACT | A probes before B, appends A then B, anchors, rejoin tests A first, near-start limits 8. |
| 0x446dd0 | sub_446dd0 (nearest entry) | src/core/route_finder.c:291 | EXACT | Unsigned distances, first entry on ties, `seen` stored only with a new best. |
| 0x446ea0 | sub_446ea0 (line pre-pass) | src/core/route_finder.c:156 | EXACT | The entry list is written and never read, as in the original. |
| 0x448280 | sub_448280 (Bresenham set-up) | src/core/route_finder.c:115 | EXACT | |
| 0x448360 | sub_448360 (Bresenham step) | src/core/route_finder.c:137 | EXACT | |
| 0x47b9d0 | GetNextSquare | src/core/movement.c:588 (stored route :512, empty route :562) | EXACT | Wait counter, arrival, the mode-2/3 stop within two cells, the three FindPath calls with their acceptance rules, the `min(count - 1, 12)` copies (from node 1 in the empty-route branch, from the cell before node 0 when node 0 is refused), state 10 for a hostile occupant (table value 1), the reloads `& 0x3f + 0x320`, `& 0xf + 0x50`, `& 7 + 8`. The route display copy (0x47b8c0) and the dead route checks behind byte 0x4e6cc8 have no counterpart. |
| 0x448200 | sub_448200 (route post-pass) | src/core/route_finder.c:705 | EXACT | |
| 0x447eb0 | sub_447eb0 (remove a loop) | src/core/route_finder.c:622 | EXACT | |
| 0x447f50 | sub_447f50 (drop touching cells) | src/core/route_finder.c:642 | EXACT | Absolute anchor positions, shift of start..anchor by one, end test `(c - start) >= count`, twelve rounds. |
| 0x448040 | sub_448040 (straighten dog-legs) | src/core/route_finder.c:690 (one test :669) | EXACT | Route mode 0 with the caller's side; the 8th argument is not read. |
| 0x47fdc0 | sub_47fdc0 (ScatterUnitsOnTile) | src/core/unit.c:539 | FIXED | The side now comes from UnitAtPoint at the cell's top-left pixel and nothing happens when it finds no unit; the port walked the side it was given, which GetNextSquare passed as the mover's own side. The per-unit test (GetNextUnitOnTile, 0x487700, state 7, not the mover, state 9) was exact. |
| 0x47b8c0 | sub_47b8c0 (route display copy) | none | N/A-in-port | Copies the route and FindPath's work lists for DebugDrawRoute 0x40bc80, which draws only while the never-set byte 0x510430 is non-zero; it changes no game state. |
| 0x47c580 | MoveUnit | src/core/movement.c:923 (start :836, reservation :747, refusal :779, tick :893) | EXACT | Target search on the phase tick, GetNextSquare and the crate pick-up, the turn window 7..0x18 with bits 5 / 30 / 31, the slot choice, GetSpeed with the infantry halving and the 0.85 / 0.66 floats, the unsigned step count truncated to a byte, the cell stamps for infantry / class 5 / vehicles, the unsigned-shift axis test, the crossing below the half-way count, and the route re-test after a refused reservation. |
| 0x47d880 | MoveUnitSimple | src/core/movement.c:1019 (infantry :941) | FIXED | Rewritten from the transcription: infantry go to the slot spot and divide by the stored `+0x0` with or without marking; vehicles divide by the template speed; no clamps of the count (a count of 0 wraps to 255 on the first tick); the axis test is the signed `(dest -+ speed / 2) / 65536` on whole pixels; no snap onto the destination; the cell is entered only when the count drops below the half-way count; marking stamps bit 3 for every non-infantry unit; with `unmark_from` false infantry keep their old slot index. Closes the former "open — the MoveUnitSimple step" entry of KNOWN-DIFFERENCES. |
| 0x487610 | GetSpeed | src/core/movement.c:623, :637 | EXACT | Bit 11 times the double 1.1, otherwise the SPEED.BIN factor `[terrain][class]`, truncated; class 4 or more uses class 0 (recorded). |

## Commits of this round

| Commit | Functions |
|---|---|
| `fix: route mode 1 asks the unit UnitAtPoint finds on the cell` | 0x445ed0, 0x4863c0 |
| `fix: MoveUnitSimple steps, counts and crosses as 0x47d880 does` | 0x47d880 |
| `fix: ScatterUnitsOnTile reads the occupant side from the cell` | 0x47fdc0 |
| `docs: record the fatal checks of FindPath and the move code as not reproduced` | 0x447030, 0x446620 and the fatal checks of the area |

## Tests

- `tests/test_terrain.c`: `test_planning_asks_the_nearest_soldier`
  (route mode 1 through UnitAtPoint), `test_scatter_units_of_the_cell_side`
  (0x47fdc0 with an allied occupant, and a vehicle bit UnitAtPoint does
  not accept).
- `tests/test_units.c`: `test_move_unit_simple_vehicle` (template-speed
  count, whole-pixel axis test, no snap, marks only when asked),
  `test_move_unit_simple_infantry` (slot spot and stored speed without a
  reservation, slot index kept without unmarking).

## Notes for engine-spec-v2

- `01-foundations/records.md` describes side `+0x24c98` as indexed
  "victim side + unit type * 8"; in the crush (0x487baa..0x487bb7) the
  inner index is the killer's side, on the killer's own record, as
  `crush.md` states. The record table could say that the inner index
  depends on the writer.
- No other errata were found in area 2; the transcriptions matched the
  port wherever the port was already exact.

## What remains

Nothing in this area's scope. Outside it, the blocker tests of the move
states 8 / 9 in `unit.c` still use `movement_unit_on_tile` instead of
UnitAtPoint (area 3, recorded in KNOWN-DIFFERENCES under "harvester
details").
