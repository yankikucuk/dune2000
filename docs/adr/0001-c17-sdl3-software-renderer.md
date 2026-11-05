# ADR 0001: C17 core, software renderer, SDL3 platform layer

Date: 2026-11-05

## Context

Dune 2000 is a 640 × 400 2-D game that draws everything in software and
runs a deterministic lock-step simulation. The rewrite must build for
macOS, Windows and Linux from one code base.

## Decision

- The whole program is C17. The simulation (`src/core`), the data readers
  (`src/data`) and the software renderer (`src/render`) contain no
  platform code and are linked into both the game and the tests.
- SDL3 is the only platform dependency: window, input, audio and
  presenting the 8-bit frame buffer as one streaming texture per frame.
  The GPU API underneath (Metal, Direct3D, Vulkan, OpenGL) is SDL's
  choice; no backend is written by hand.
- The game reads the original data files with the formats of the
  specification instead of a converted asset pack, so an installed copy
  of the game is the only runtime input.
- The simulation follows the specified formulas and tick order,
  including documented quirks, unless a quirk is a defect; deviations
  are recorded in an ADR and in the code comment.

## Consequences

- One renderer path to maintain; GPU work is limited to a texture upload.
- Determinism is easy to test: the core has no platform calls.
- SDL3 is fetched from source when the system has no package, so CI
  needs only a compiler and CMake (Linux needs the X11 / Wayland headers).
