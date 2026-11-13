# ADR 0005: Three editions on one deterministic core

Date: 2026-11-06

## Context

The project is for the owner's personal use and is not distributed. The
owner wants the game in three editions:

1. **Dune 2000** - an exact copy of the retail game (v1.03), changed only
   as far as it must be to run in 2026. Original defects are fixed or
   left out only by the owner's decision; they are listed in
   [KNOWN-DIFFERENCES.md](../KNOWN-DIFFERENCES.md). On 2026-11-13 the owner
   decided them as a list: fatal error exits of the original continue in
   the port, out-of-bounds and similar faults stay guarded, original
   defects stay reproduced in this edition, port-only differences needed
   to run are accepted, and port-only extras are removed from it. Fixes
   and extras become Classic candidates.
2. **Dune 2000 - Classic** - the exact copy plus modernisation: editable
   keyboard shortcuts, small gameplay improvements, full-screen play and
   similar.
3. **Dune 2000 - Forever** - graphics and content independent of the
   original (own art, own videos), built with current technology,
   possibly in 3-D. It may get its own name and houses, inspired by the
   original's logic and ideas; that is decided when its time comes.

## Decision

- **One repository, one core.** The deterministic simulation in
  `src/core` (ticks, units, buildings, combat, opponent, economy) is
  shared by all three editions. It stays free of rendering, input and
  file formats, as it is today.
- **One build target per edition**: `Dune 2000.app`,
  `Dune 2000 - Classic.app`, `Dune 2000 - Forever.app` (and their
  Windows / Linux counterparts).
- **Classic changes are named options.** Each one is approved by the
  owner individually and documented; the exact copy is built without
  them and must stay unaffected, which the tests check.
- **Forever has its own renderer and content pipeline** in modern
  formats. The two original editions keep reading the original data
  files unconverted; nothing of the original data is converted.
- **Order of work.** The exact copy is finished first. It is the
  reference the other two editions are tested against.

## Consequences

- No original data format is converted for the first two editions; the
  readers in `src/data` remain the only way they load content.
- Gameplay options for Classic need a place in the core (rule switches
  read by the simulation) that defaults to the original behaviour; their
  design is part of the Classic work.
- The exact copy stays windowed: 640 x 400 at a whole-number scale with
  sharp pixels (owner's decision, 2026-11-06). The original ran full
  screen, but on 1998 screens; on today's displays full screen would only
  enlarge the pixels. Full screen, if wanted, is a Classic option.
- Open: Forever's technology (3-D engine), its name and house names.
