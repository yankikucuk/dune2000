# ADR 0002: Index-linked object pool and an own save format

Date: 2026-11-05

## Context

The original engine keeps every unit, building, bullet and explosion of a
side in one pool of 1000 records of 148 bytes (spec 6.3 / 6.4). The records
are linked with raw pointers, and a saved game is a memory image of the
side structures with the pointers converted to indexes on the way out and
back (spec 6.9). The network code checksums the first 0x90 bytes of each
record (spec 12).

## Decision

- `src/core/objects.h` keeps one `GameObject` record per pool slot with a
  typed body per kind inside a union; the four kinds therefore still share
  one pool and one allocator, and the allocation order of the original
  (pop from the tail, freed records reused first) is reproduced so index
  assignment matches.
- List links are pool indexes (`next`, `previous`), never pointers. The
  side keeps head and tail per kind. This removes the pointer conversion
  of the original saver and makes records copyable as they are.
- Saved games of this port use their own format written from the typed
  structures. Loading original `.sav` files is out of scope: their layout
  is the memory image of a 32-bit build and would tie the port to the
  original field offsets.

## Consequences

- Field offsets of the specification are cited in comments, not mirrored
  in memory; tests check behaviour, not byte layout.
- A save is a `SaveHeader` (`src/core/save_game.h`: magic, version,
  World size, view position, menu description, mission, and from version
  3 the interface block `SavedInterface`, the port's counterparts of the
  original's `0x50efa0..0x50eff3`) followed by the World image. A save of
  another version or World size is neither listed nor loaded.
- The network milestone (deferred) will checksum the typed records in a
  fixed serialisation order instead of raw bytes.
