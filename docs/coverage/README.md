# Coverage of the original code (audit of 2026-11-12)

This folder records which parts of the port were ported from the original
binary (`DUNE2000.DAT`, retail v1.03) branch by branch, and which were not.
Five read-only audits classified every original function by area. Each
area file has a function-by-function table with addresses, the ranked
findings with port `file:line` references, the port-only behaviour, and
corrections to the specification.

Status words used in the tables:

| Status | Meaning |
|---|---|
| EXACT | ported branch by branch (key branches re-read in the audit) |
| PARTIAL | ported, but branches, constants, order or random draws differ |
| DESCRIBED | written from the specification's prose or a guess, not from the code |
| MISSING | no counterpart in the port |
| N/A | not needed: network and lobby, DirectX / Win32, C runtime, CD check, the text-form loaders retail never runs |

## Summary

| Area | File | Functions | EXACT | PARTIAL | DESCRIBED | MISSING | N/A |
|---|---|---:|---:|---:|---:|---:|---:|
| Units and combat | [units-combat.md](units-combat.md) | 123 | 60 | 51 | 5 | 5 | 2 |
| Buildings, economy, mission script | [buildings-economy.md](buildings-economy.md) | ~119 | 47 | 54 | 6 | 6 | 6 |
| Computer opponent | [opponent.md](opponent.md) | 109 | 48 | 29 | 8 | 15 | 9 |
| In-game interface, renderer, audio | [ingame-interface-render-audio.md](ingame-interface-render-audio.md) | 120 | 56 | 30 | 9 | 11 | 14 |
| Menus, data readers, main loop | [menus-data-mainloop.md](menus-data-mainloop.md) | 569 | 13 | 50 | 209 | 14 | 274 |

The menus file also assigns every uncited original function of 200 bytes
or more to one of the five areas, so no game function is unaccounted for
(nine small helpers without gameplay strings or callers remain
unidentified). Movement and route finding were ported from the binary in
the same week (ADR 0006) and are not repeated here.

## Highest-impact findings

Mission script and flow (buildings-economy, menus):

- SETFLAG writes the wrong condition (`0x43bec2`), mission messages read
  the wrong text id (`+0x44`, `0x43be88`), TIMER operators 0 and 3 are
  swapped (`0x43ab5c`), CASUALTIES uses the wrong formula, and campaign
  missions get the skirmish-only automatic win / lose (`0x43b9bf`).
- Mission end: lose movie, end movie after mission 9, REPLAY_MISSION after
  a skirmish loss, the score page on top of the globe (`0x431b37..0x431e2b`);
  the skirmish score screen (`0x4258f0`, `0x425dc0`) is missing.
- `dune2000.cfg` is never read or written (`0x460d90`, `0x461110`).

Combat and units (units-combat):

- Splash damage falls off with distance in a round area
  (`0x485729`, `0x485ad5`); buildings are hit from the nearest solid tile
  (`0x4853c0`).
- Crates: explosive crate, pick-up effects, unit-crate choice (`0x486e70`).
- Sandworms: never auto-targeted (`0x4a1979`), never killed by damage
  (`0x485c35`), target choice described rather than ported.
- Spice bloom hits (`0x485550`); occupancy cleared by used-up units
  (`0x4820f2`).

Computer opponent (opponent):

- DoDefence (`0x402d50`), DoStopStartStuff (`0x406150`) and
  MonitorHarvesters (`0x408a80`) are guesses; attack groups switch to
  rampaging with the wrong probability; AttackObject writes the wrong
  fields; RecalculateSideToAttack and starport buying differ.

In-game interface (ingame-interface-render-audio):

- Move markers (`0x42d8f1`) and craters (`0x40b5b0`) are not drawn; the
  message lines show captions the original never shows; saboteur,
  carryall-wait and upgrade markers are missing; unit answers are dropped
  during announcements (`0x4587a5`); radar plots cloaked enemies.

Production (buildings-economy):

- Losing the construction yard removes unit production in the port only
  (`0x4550c9`); icon removal refunds (`0x4551c3`).

## Relation to KNOWN-DIFFERENCES

[KNOWN-DIFFERENCES.md](../KNOWN-DIFFERENCES.md) holds the items being worked
on and the owner's decisions. The findings in this folder are the backlog:
when one is implemented it is marked done in its area file; when it turns
out to be an original defect it moves to KNOWN-DIFFERENCES as "kept as
original, awaiting decision". The area files also list corrections to
existing KNOWN-DIFFERENCES entries and to the specification.
