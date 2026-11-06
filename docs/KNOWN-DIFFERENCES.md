# Known differences from the original

Behaviour of the retail game (v1.03) that audits found in the disassembly
but the port does not reproduce yet, or reproduces differently on purpose.
Every entry names the original code address so the work can be picked up
without searching again. When an entry is implemented, delete it here and
mention it in the commit message.

Status words: **open** (should be done), **deferred** (waits for a larger
feature), **not copied** (an original defect left out on purpose, per the
faithfulness rule in [ADR 0001](adr/0001-c17-sdl3-software-renderer.md)), **unverified** (needs checking).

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
- **not copied — debug keys.** W and L win / lose a mission only when the
  debug byte `0x794160` is set; retail never sets it (`0x4319a6`,
  `0x431bd3`).
- **port only — quick save keys.** F5 / F8 save and load a quick save
  only when the game is started with `--save` (a development option in
  `src/main.c`); the retail game has no such keys.
- **unverified — macOS keyboard.** Command acting as Ctrl and the
  key-up of digits while Command is held were not tried on hardware;
  the tests do not cover the platform layer.

## Units and transport

- **not copied — stray frame under an empty carryall.** After a delivery
  the original keeps flag `0x20000000` and reads `units[0] = 0xfe`, which
  most likely draws a light-infantry frame under the climbing and leaving
  carryall (`0x411f71`). Not confirmed at runtime.
- **not copied — lost delivery after a failed carrier spawn.** The
  original leaves the delivery marked launched, so it never arrives, and
  skips the remaining slots of that pass (`je 0x4572f2`); the port
  retries.
