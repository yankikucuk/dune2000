# ADR 0006: Route finder and route following ported from the binary

Date: 2026-11-12

Supersedes [ADR 0003](0003-route-finder-from-description.md).

## Context

ADR 0003 rebuilt `FindPath` (`0x447030`) and its helpers from the
specification's description. A later project decision requires the port
to behave exactly like the original, and a play-test showed units of a
mixed group staying behind after a move order. A headless harness
(seven to ten mixed units, group moves on thirteen campaign and skirmish
maps, 200 seeds each) found 16.4 % of the units ending more than five
tiles from a reachable target. The causes, all in the movement chain:

- the described route finder differed from the binary in the Bresenham
  walk (ties go diagonal in the original), the first probe of the edge
  followers (turned one step before testing), their limits (no step
  limit; 1000 nodes and the near-origin counter only), the rescue through
  exit points, the closest-node truncation and every exit status, and in
  the clean-up pass (`0x447eb0` searches the whole list for the repeat,
  `0x447f50` and `0x448040` work on twelve anchors with their own rules);
- `GetNextSquare` (`0x47b9d0`) counted failed searches in the blocked
  flag instead of the route mode, so units gave up after a few ticks
  next to their start; it stored routes one node too long, reset the
  mode on every step, never used the long wait `0x320 + (index & 0x3f)`
  (the waits are spread by the unit's record index, not by a random word)
  and kept routes the original drops;
- `MoveUnit` (`0x47c580`) reserved the next tile while flag bit 30 asked
  for a re-check, handed tiles over only with bit 28, snapped positions
  onto the tile centre, turned the turret towards the next tile instead
  of the destination, and picked crates up on arrival instead of when
  the tile is chosen (`0x486e70`);
- order 19 hopped through state 11 and left the follow-up state
  untouched, so units resumed earlier states on arrival; order 28 stopped
  units on their current tile instead of the next one; and every unit
  order skipped units waiting for a carryall, which the original only
  does for order 33.

## Decision

`src/core/route_finder.c` ports `FindPath`, `GetBestAngle`, the
Bresenham set-up and step, the pre-pass, both followers, the closest-node
search and the clean-up pass instruction by instruction, one named
helper per original function or block. The static node lists stay static
(as the original's globals), including their stale contents, which the
original reads in a few edge cases. `GetNextSquare`, `MoveUnit` and the
two orders follow the binary branch by branch. The unit's route budget
(`+0x76`) and wait (`+0x78`) are 16-bit as in the original; the save
format version is 2.

Where the original would loop forever, divide by zero or read or write
outside its tables, the port does not; each such place is listed in
[KNOWN-DIFFERENCES.md](../KNOWN-DIFFERENCES.md) as awaiting decision.

## Consequences

- The harness now finds 4 of 20,615 units more than five tiles from the
  target (0.02 %); in a sample of four maps 97.8 % end within one tile
  (43.8 % before). The remaining cases are
  the original algorithm's own limits (a unit shuttling between two
  tiles whose routes lead to each other, a unit giving up its
  destination behind a crowd); they are recorded as original defects.
- `find_path` and `PathResult` are gone; callers use
  `route_find_path` and `route_clean_path` (`src/core/route_finder.h`).
- `move_unit` and `get_next_square` no longer take a random word.
- Saves of format 1 are no longer offered (the World layout changed).
