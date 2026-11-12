# Known differences from the original

Behaviour of the retail game (v1.03) that audits found in the disassembly
but the port does not reproduce yet, or reproduces differently on purpose.
Every entry names the original code address so the work can be picked up
without searching again. When an entry is implemented, delete it here and
mention it in the commit message.

The rule (owner's decision, 2026-11-06): the port behaves exactly like the
original and differs only where it must to run in 2026. An original defect
is fixed or left out only when the owner decides so; until then it is
marked **awaiting decision** here, and so is every behaviour that exists
only in the port.

Status words: **open** (original behaviour still to implement),
**deferred** (waits for a larger feature, e.g. network play),
**unverified** (needs checking), **awaiting decision** (an original defect
or a port-only behaviour; the owner decides whether it stays),
**decided** (with the date and the decision).

## Interface and input

- **open — selecting other sides' objects for viewing.** A plain click on
  an ally's unit selects it (`0x4a2650` from `0x42d3ec`), an ally's
  building with template flag `0x200` likewise (`0x4a26b0` from
  `0x42d6ef`), and with nothing selected a click on an enemy building with
  flag `0x200` selects it (`0x42d85d`); a selected turret that cannot reach
  a building selects that building instead (`0x42d748`). The port's
  selection holds own objects only, so such clicks just clear the
  selection. Needs a selection that can point at another side, plus the
  selection box, health bar and sidebar/tooltip display for it.
- **open — the full cursor routine.** Only the modifier rules (Ctrl, Alt,
  allies) and the foreign-building rules were matched (`0x42b50e`,
  `0x42b6b5`). Not yet checked line by line against `0x42b3xx..0x42bc13`:
  the arrow (0) over an already selected own unit without a special
  action (the port shows the select cursor); own-building cursors (repair
  pad 4 via `0x4a2540`, refinery 4 for an all-harvester selection,
  building kind 16 → 5, else 3, `0x42b5d4..0x42b65f`); ground cursors
  (`0x42b747`: drivable / walkable cells, spice with harvesters → 2,
  `0x4a2580` → cursor `0x20`); every cursor while a turret is the
  selection (`0x42b794..`).
- **unverified — CANTDEPLOY voice.** Clicking a selected MCV where the
  yard does not fit plays `H_CANTDEPLOY` (`0x42d2b7`); check the port's
  order path does the same.
- **unverified — sell-mode capture cheat.** In single player without the
  debug flag, sell mode on an enemy building captures it (`0x4565f0`,
  spec 7.2.3, mode 3). Check whether the port has it; if added, keep it
  single player only.
- **unverified — Escape after the mission ended.** Besides cutting the
  end delay short (done), Escape then sends widget command `0xdb`
  (`0x431667`); what that command does was not looked up.
- **deferred — network keys.** F1..F5 message one player, F6 everyone,
  F7 / F8 paging (internet games), A alliance (`0x42d94a`,
  `0x42de8e..0x42e10e`); in multiplayer Escape after the end opens
  `ABORT_VM`. Waits for network play.
- **unverified — menu widget keys.** The widget engine's special keys
  (`0x424ed0`: arrows in list boxes, Backspace, Delete, Tab focus
  cycling) were not compared with `src/interface/menu.c`.
- **no difference — debug keys.** W and L win / lose a mission only when
  the debug byte `0x794160` is set; retail never sets it (`0x4319a6`,
  `0x431bd3`), and the port has no such keys either.
- **awaiting decision — quick save keys (port only).** F5 / F8 save and
  load a quick save when the game is started with `--save` (a
  development option in `src/main.c`); the retail game has no such keys.
- **awaiting decision — Command as Ctrl on macOS (port only).** macOS
  keeps Control + digits / arrows for Mission Control and Control + click
  for the context click, so Command was made to act as Ctrl as well
  (`src/platform/sdl_platform.c`). Not tried on hardware.
- **awaiting decision — sorted jukebox list (port only).** The retail
  build lists tracks in FindFirstFile order (alphabetical on NTFS); the
  port sorts them so every file system shows that order. The skirmish map
  list is not sorted and follows the file system's order.

## Map set-up

- **decided 2026-11-06: keep as original for now — duplicate sandworms
  in skirmish (original defect, reproduced).** The skirmish set-up adds the map's sandworms after each
  player's units while a worm count, kept across the players, stays within
  the worms option (`0x4530b4`). With more worms allowed than the map
  holds, the next player's pass adds the first worms again on the same
  cells. The port does the same.
- **open — concrete markers.** Map special values 60..62 place side-7
  concrete slabs of 2 x 2, 3 x 3 and 4 x 4 in campaign missions
  (`0x452ae0..0x452be4`, `0x43dc40`, template `0x6cec25` CONCRETE). The
  port skips them; of the shipped maps only `TEST.MAP` uses them.

## Production, palace items and survivors

- **awaiting decision — factory lookup by kind instead of type id (port
  only).** `0x42ab00` maps the unit's factory type id (`+0x28`) through
  the special ids `0x6cec19..0x6cec24` to a primary slot
  (`0x42ab29..0x42ac56`); any other type id only warns ("Unit expects to
  arrive from unknown building type") and finds no factory. FR NON
  STEALTH (template 22) has factory type 5, the Fremen barracks, which no
  special id names, so in the original it has no factory: its queue
  record is dropped and the opponent never queues it. The port maps the
  type id to a building kind (`src/core/production.c`,
  `production_find_factory`), so the side's primary barracks (kind 11,
  which the Fremen barracks is) builds it. The palace fallback order also
  differs (original 19 → 17 → 18, 17 → 19 → 18, 18 → 17 → 19; port the
  ordered kind, then 18, 17, 19) but the owner-mask test and the list
  search make that unobservable. Making the port exact makes the unit
  unbuildable, which looks like an original defect, so it waits for the
  owner.
- **awaiting decision — second survivors after a sale (original defect,
  not reproduced).** The death countdown spawns survivors at 25 unless
  the building is removed silently (`0x483f96`: only flag `0x10000` is
  tested); it does not test `0x80000`, so a building destroyed during its
  sell animation, after the sale already let its survivors out
  (`0x483c61`), gets a second batch. The port keeps the `0x80000` test
  (`src/core/building.c`, `state_dying`).
- **open — Death Hand launch details.** Found while checking order 48,
  not changed: (a) the target is `order − rand % (2 × accuracy) +
  accuracy` per axis (`0x440506..0x44055a`), the port adds `rand % (2 ×
  accuracy) − accuracy`; (b) `0x486ae0` launches only from the primary
  palace of kind 17 (slot `0x260aa`, `0x486afc`) and does nothing at all
  without one, no unit and no "Death Hand launched" (`0x486b0b`), while
  the port also tries kinds 18 and 19 and, with no palace, launches from
  the target tile and always announces (`src/core/orders.c`,
  `launch_death_hand`).
- **awaiting decision — Death Hand with accuracy 0 (original defect, not
  reproduced).** With `DeathHandAccuracy` 0 the original divides by zero
  (`div` at `0x440522`); the port skips the offset. The shipped value is
  not 0.
- **awaiting decision — unit added outside the map (original defect, not
  reproduced).** `ModelAddUnit` only warns ("Unit added at %d %d, outside
  map area", `0x43d336`) and goes on, reading and writing a cell outside
  the map; the port refuses a ground unit off the map
  (`src/core/unit.c`, `unit_spawn`).

## Units and transport

- **awaiting decision — stray frame under an empty carryall (original
  defect, not reproduced).** After a delivery
  the original keeps flag `0x20000000` and reads `units[0] = 0xfe`, which
  most likely draws a light-infantry frame under the climbing and leaving
  carryall (`0x411f71`). Not confirmed at runtime.
- **awaiting decision — lost delivery after a failed carrier spawn
  (original defect, not reproduced).** The original leaves the delivery
  marked launched, so it never arrives, and skips the remaining slots of
  that pass (`je 0x4572f2`); the port retries.

## Platform

- **unverified — Windows.** The game and all tests cross-compile with
  MinGW-w64 (SDL3 linked statically, only system DLLs imported) but have
  not been run on Windows; CI's windows-latest job (MSVC) has not run
  either, as nothing is pushed.

## Earlier substitutions recorded as ADRs

These were decided before the rule above and are listed so the owner can
review them: [ADR 0003](adr/0003-route-finder-from-description.md) (route
finder rebuilt from the description), [ADR 0004](adr/0004-menu-engine-deviations.md)
(menu engine substitutions).
