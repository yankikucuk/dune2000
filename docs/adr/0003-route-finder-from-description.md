# ADR 0003: Route finder rebuilt from the specification, not instruction by instruction

Date: 2026-11-05

Status: superseded by [ADR 0006](0006-route-finder-from-the-binary.md)
(2026-11-12): the route finder now follows the binary.

## Context

`FindPath` (`0x447030`, 3,712 bytes) and its helpers are the largest
piece of the movement code. The specification (chapter 10.5) describes
the scheme precisely: a Bresenham line walk, exit points collected in a
pre-pass, two edge followers (clockwise and counter-clockwise) racing to
the next sub-target, and a clean-up pass over the first twelve nodes.
It does not list every branch of the original.

## Decision

`src/core/movement.c` implements the described scheme with the same
inputs, outputs and limits (1000 nodes, 12 stored waypoints, status
codes 1 / 3 / 4, 8 probes per step, 135-degree turn-back). Routes are
therefore plausible and deterministic, but a unit may pick a different
detour than the original would in rare obstacle layouts.

The surrounding logic that decides *when* to plan (`GetNextSquare`), how
a step is reserved and executed (`MoveUnit`, `MoveUnitSimple`) and who
may enter a cell (`CanUnitUseSquare`) follows the specification
branch by branch.

## Consequences

- Replays of the original game are not expected to match tick for tick;
  this port never claimed that (ADR 0002 already changed the memory
  layout).
- If a later comparison against the original shows a systematic
  difference in route choice, the follower loop is the place to refine,
  and this note is updated.
