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

On 2026-11-13 the owner settled every entry that was awaiting decision with
four rules (decisions 21 to 24 of the project rules); each such entry now
names the rule that settled it. Where an entry mixed two kinds it was split.
Decision 25 then had the original's busy-wait holds reproduced (the outcome
speech, the score's finishing count, the globe's speech waits); what is
left of those three entries is the window kept alive during a hold, under
decision 24.

| Decision | Kind of entry | Status written | Entries |
|---|---|---|---:|
| 21 | the original shows a fatal error box and exits (Error_412d70 / FileError_412f10) | decided (decision 21): the port continues | 24 |
| 22 | out-of-bounds read or write, division by zero, endless loop or hang, heap-dependent read | decided (decision 22): guarded | 54 |
| 23 | an original defect the port reproduces | decided (decision 23): kept as original in the exact edition; Classic candidate | 38, plus 9 that were already kept as original |
| 24 | a port-only difference needed to run in 2026 | decided (decision 24): accepted, needed to run | 38, plus the save format of ADR 0002 |
| 24 | a port-only extra the original lacks, not needed to run | decided (decision 24): removed from the exact edition; Classic candidate | 3 |

The defects of decision 23 and the removed extras of decision 24 are listed
as possible Classic options in [CLASSIC.md](CLASSIC.md) ("Candidates from
the decision list"); none of them is approved. The development options that
run only when asked for on the command line (`--dump` and its companions,
`--difftest`, the `--self-test` modes and the direct starts `--map`,
`--mission`, `--campaign`) are not part of normal play and stay. The
verdicts "awaiting decision" in the audit tables under `coverage/` and
`coverage-v2/` predate this list; the entries here are the current word.

The full coverage audit of 2026-11-12 (every original function classified
as exact, partial, described, missing or not needed, with ranked findings)
lives in [coverage/](coverage/README.md); its findings are the open backlog
alongside the entries below.

Status words: **open** (original behaviour still to implement),
**deferred** (waits for a larger feature, e.g. network play),
**unverified** (needs checking), **awaiting decision** (an original defect
or a port-only behaviour; the owner decides whether it stays; none is left
after 2026-11-13), **no difference** (settled: the port does what the
original does), **decided** (with the date and the decision). The decided
forms of the 2026-11-13 list are **decided 2026-11-13 (decision 21): the
port continues**, **decided 2026-11-13 (decision 22): guarded**, **decided
2026-11-13 (decision 23): kept as original in the exact edition; Classic
candidate**, **decided 2026-11-13 (decision 24): accepted, needed to run**
and **decided 2026-11-13 (decision 24): removed from the exact edition;
Classic candidate**.

## Found by the differential test rig (2026-11-13)

Runs of `~/Developer/experiments/dune/difftest` (owner decision 18): the
original under Wine and the port on the same scenario, state dumps
compared field by field. Reports: `difftest/reports/FIRST-RUNS.md`,
`difftest/reports/ROUND-2.md` and `difftest/reports/ROUND-3.md`. The first
three (the power bar's store, template indexes in the production records,
the campaign's second seed) are fixed; round 3 implemented the owner's
decisions 19 and 20 (FreePercentage's write past the group table, an
unarmed unit's chase range; both under "Opponent" below).

- **decided 2026-11-13 (decision 21): the port continues — "Building out
  of range - should never happen" ends the original (original fatal error,
  not reproduced).** A turret in state 5 (attack a building, order 0x1f)
  whose target building lies out of its reach (BuildingAttackBuilding
  `0x47f770` false) is reported by BuildingAttackBuildingTarget
  (`0x47fa53`) through `0x412d70`, which frees every allocation
  (`0x437310`), shows the message box and calls `exit(1)` (`0x412e2f`;
  `0x4e6cc8` is the constant 1). The order handler (`0x440021`) and
  UpdateBuilding test no range first. The port holds fire and goes on
  (`combat_building_attack_building`, `src/core/combat.c`). The rig met it
  in round 3 (`sk-won-destroy`: a turret 5 cells from a windtrap, ordered
  to attack it); the scenario now orders only turrets in reach.
- **decided 2026-11-13 (decision 21): the port continues — reports the
  port's comments called warnings end the original (original fatal errors,
  not reproduced; found while reading round 3's stall).** Every one of
  these goes through `0x412d70`, which never returns (the 'WARNING!'
  reporter is `0x412e50`, a different function): "Spice falling onto
  non-sandy surface" (`0x484a04`), 'unit->pos.steps not zero' (`0x47f569`,
  `0x47f847`), "no primary weapon" (`0x486c73`), "Primary bullet invalid"
  (`0x4a1513`), 'Unit / Building %s told to shoot' (`0x47df0f`,
  `0x47e36f`), 'enemyIndex > kMaxUnitsPerSide' (`0x47df2a`),
  "NewBestBullet failed to find weapon" (`0x47e14f`, `0x47e4d0`), "Unit
  expects to arrive from unknown building type" (`0x42ac4e`; the FR NON
  STEALTH entry under "Production" calls it a warning), 'GetSpeed: Vehicle
  type is %d' (`0x4876b0`), "Couldn't find free slot for bloke"
  (`0x43d87b`), "Tile already occupied by unit" (`0x43d80b`), AttackUnit's
  "is waiting with 'To' and 'From' blocks different" (`0x47ee3e`,
  `0x47efe3`). The port goes on with the code after each report, as its
  comments now say; the code the original has after these calls is dead.
  None of them was met by a rig run.

## Interface and input

- **decided 2026-11-13 (decision 24): accepted, needed to run — the build
  and upgrade pages' blink counters restart with each mission (port
  only).** `0x50b7c8` (the build page's "HOLD" / "READY" and ready frame)
  and `0x50b7cc` (the upgrade page's "HOLD") are globals that keep their
  phase across missions; the port keeps them in the interface, which each
  mission starts afresh. Accepted as part of the port's model: the
  interface state is built per mission.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — a right click on a scroll button sets the
  column to its last icon until the next draw.** The build page's right
  click pages a column by four (`0x42e323 .. 0x42e477`); down with fewer
  than four icons left below sets the first shown icon to the column's
  last one (`n - 1`, `0x42e36c` / `0x42e422`) instead of `n - 4`.
  GameLoop's clamp before the next sidebar draw (`0x430f0f .. 0x430f5d`)
  brings it back to `n - 4`, so the column is never drawn that way and
  only the rest of that input pass sees `n - 1` (the value is in a state
  dump taken after that pass's tick). The port does the same
  (`src/interface/interface.c`, `page_column` and `interface_draw_steps`;
  the clamp was missing until the rig's `input-a9v2`, round 4).
- **decided 2026-11-13 (decision 22): guarded — a click on an empty
  starport slot (original defect, not reproduced: memory outside the
  side).** An empty offer slot holds -1 (`0x4576e1`); the left release
  (`0x42c99a`) and the right click (`0x42c143`) send it with order 41 /
  42, whose handlers (`0x43ea3e`, `0x43eb12`) take it as 0xffff and read
  the stock, counts and prices far past the side (order 42, when the count
  it reads is not 0, also writes there). The port sends nothing for an
  empty slot (`src/interface/interface.c`, `right_press`,
  `release_on_icons`).

- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — quirks of the input pass** (`0x42b280`,
  docs/coverage-v2/interface-ingame.md): Shift + digit answers and
  deselects the other sides only while the digit's latch is already set,
  then every frame (`0x42dcee`); Ctrl + digit and F9..F12 act every frame
  while held; the Up / Down keys scroll the icon columns every frame
  without the scroll sounds; in repair and sell mode the pointer is set
  twice per pass; the "nothing selected" and repair pointer look-ups use
  the cell's top-left pixel, and a cloaked unit found anyway is ignored
  when the side is hostile; column 0 and row 0 of the radar cannot be
  clicked and an odd `width - map width` admits the column past the map;
  the starport and upgrade icons split at x 561; the diagonal scroll
  arrows are taken from the pointer mode left over from an earlier frame;
  a box dragged over the sidebar keeps scrolling the map right; a building
  placed on map row 0 is sent for row 1; the stop key gives orders 0x1c
  and 0x1d for selected units alone (`0x4415e0`); the primary order lists
  every selected building (`0x441840`); the upgrade cancel goes out for an
  empty slot as 255; the move order reads only the low byte of the cell
  (`0x440df0`); ClearInputState's message drain sets queued latches again
  (`0x42a420`).
- **decided 2026-11-13 (decision 21): the port continues — the fatal
  checks of the input and the order generators (original defects, not
  reproduced: they end the program).** `0x42b280` asserts an even map size
  and the pointer's cell inside the map ('Invalid index to gGameMap.map
  (1)' / '(2)'); the port leaves the pointer mode alone instead.
  `0x440df0` ('Invalid targetX / Y'), `0x441090` ('Enemy is not a valid
  unit / target unit') and `0x441970` ('Invalid buildingType ...') end the
  program; the port queues nothing. `0x4333a0` ('TOOLTIPS: Map item out of
  range', 'TT: INVALID TILE') ends the program; the port shows no tip.
  'Miscalculation in UI' cannot fire inside the tested rows.
- **decided 2026-11-13 (decision 22): guarded — icon list entries past the
  60th (original defect, not reproduced: it reads the next fields of the
  side).** The build page reads `+0x260bc[row + scroll]`; with a scroll of
  `count - 1` (the right-click quirk) and 57 or more icons the index
  passes 60 and the original reads the icon count and the unit list as
  building types. The port reads such entries as empty. No shipped data
  has that many icons.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the power
  bar's store runs in the model tick (port only).** `DrawPowerBar`
  (`0x40d070`) stores the ratio it drew in `+0x245b4` once per drawn
  frame; the port stores it with the same rule once per model tick, right
  after the power sounds (`0x4328c0`) read it (`src/core/production.c`,
  `power_transition_sounds`). Accepted as part of the port's draw / tick
  model (see the "power speech reference" entry below: every tick still
  compares with the tick before).
- **decided 2026-11-13 (decision 24): accepted, needed to run — the input
  pass's speech calls are played after it (port only).** The original
  calls `PlaySpeech` / `PlayUnitResponse` inside `0x42b280`; the port
  keeps the calls in order (`Interface.speech`, a unit response with the
  selection at the call) and the main loop plays them right after the
  pass. Accepted as part of the port's audio model.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — aircraft flash.** The target flash of units
  and buildings runs down only for records of the display list
  (`0x411d41`, `0x411d4f`); aircraft and carried units are never listed,
  so a flash set on them never ends.
- **decided 2026-11-13 (decision 22): guarded — move marker stray write
  (original defect, not reproduced: it writes past the marker records).**
  With all ten markers busy, `0x43e780` reuses the furthest one but clears
  the delay of the slot after the last record (`0x43e7ea` writes
  `0x50f0ac`, the 16-bit red of the health line, and `0x50f0ae`), so from
  then on health lines below a third would be black in 16-bit mode. The
  port keeps the reused record's delay, as the original does, and leaves
  the stray write out.
- **decided 2026-11-13 (decision 21): the port continues — area-9 draws
  that end the original (original fatal errors, not reproduced).**
  SetPixelOnRadar8 / 16 (`0x44b0f0`, `0x44b190`) end the program for a
  cell outside the radar image ('Invalid coord'); the port writes nothing.
  UpdateIconImage (`0x40dba0`) ends it with 'Invalid format' for a source
  that is not 8-bit; the port copies nothing.
- **decided 2026-11-13 (decision 22): guarded — area-9 copies and reads
  out of bounds (original defects, not reproduced).** UpdateIconImage
  (`0x40dba0`) copies `x1 - x0` pixels as an unsigned count, so a sector
  whose start lies past its end (never passed: the progress only grows)
  would copy a huge block; the port copies nothing for it. The starport
  page (`0x40ee80`) indexes the stock, the icons and the digits with an
  empty offer slot's -1; the port shows the blank icon.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the first
  picture of the build clocks (port only).** The eleven clock images
  (`g_781cd4`, `g_6de398[10]`) are read from the resource stream at
  `0x449ba5` / `0x449bfc`; the port starts them all from the construction
  picture of DATA.R8 / .R16. Every clock is painted in full before it is
  first shown (a page's first frame rebuilds), so the start picture shows
  only through a unit clock slot whose entry starts mid-way in the
  incremental mode. Accepted as part of the port's resource model.
- **no difference — the sidebar buttons after a load from the in-game
  menu (settled 2026-11-13).** The load through GameLoop's set-up writes
  +0x15 = 3 for every button record (`0x430814`) before LoadGame
  (`0x430a26`) on a cleared back buffer, so every button is drawn again;
  the load from the in-game menu (`0x45da51`) calls LoadGame without the
  set-up and without touching the back buffer. LoadGame restores only the
  states (+0x14, `0x429bd1`) and clears the page drawn (`0x50efa4`), so a
  button whose loaded state equals the state it was last drawn in is not
  drawn and shows the picture the back buffer kept: no in-game page
  reaches a button rectangle (every one lies inside x 139..469, y
  25..374; the Options button is at 0, 0, 62 x 20, the others at x 493
  and right of it), and GameLoop
  skips DrawSidebarButtons while the menus are open (`0x430e0f`). The
  port keeps the radar area, the buttons with their drawn states and the
  clocks over such a load (`hud_keep_after_menu_load`) and no longer
  advances the drawn states under open menus; in 8-bit colour a kept
  button can show a picture drawn through another remap table than a
  fresh draw would take.
- **decided 2026-11-13 (decision 24): accepted, needed to run — both
  depths of the radar and the build clocks (port only).** The original
  keeps those images at the game's depth; the port keeps an 8-bit and a
  16-bit copy side by side, each with its own mode's rules, so a frame of
  either depth shows what that mode would. Accepted: needed for the port's
  colour-depth switching.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — production clock rows.** `UpdateIconImage`
  (`0x40dba0`) never reaches the top row of an icon nor the rows below `cy
  + cy - 2`; the icon of the record in production keeps them grey even
  when ready.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — long message lines.** The loop of
  `0x40cf30` that should shorten lines wider than the view never runs
  (inverted test, `0x40cfc3`); long lines are kept whole.
- **deferred — message lines under the chat pages.** The lines start 20
  pixels lower while `PAGE_INGAME` or `GAMEMESSAGE` is open
  (`0x40ce8d`); only network chat opens them.
- **no difference — unmodelled variables of the saved interface block.** A saved
  game keeps the interface block `0x50efa0..0x50eff3` (`0x42977c`, read
  back at `0x429bab`); the port saves its counterpart of every variable it
  models (`SavedInterface`, `src/core/save_game.h`). The sidebar page
  drawn last frame `0x50efa4` is kept by the hud (`HudClocks.page_drawn`)
  and cleared at a load as at `0x429bb8`, so it is not part of the saved
  block. `0x50efcc..0x50efeb` (32 bytes) have no instruction referring to
  them in `text.asm`; the port has nothing to keep for them.
- **no difference — sell-mode capture.** The capture path of sell mode
  on another side's building (`0x42cf68`, `0x4565f0`) needs byte
  `0x4e6cc8` at 0, which is 1 in the file and never written; it is dead
  in retail, and the port has none.
- **deferred — network keys.** F1..F5 message one player, F6 everyone,
  F7 / F8 paging (internet games), A alliance (`0x42d94a`,
  `0x42de8e..0x42e10e`); in multiplayer Escape after the end opens
  `ABORT_VM`. Waits for network play.
- **no difference — debug keys.** W and L win / lose a mission only when
  the debug byte `0x794160` is set; retail never sets it (`0x4319a6`,
  `0x431bd3`), and the port has no such keys either.
- **decided 2026-11-13 (decision 24): removed from the exact edition;
  Classic candidate — quick save keys (port only).** F5 / F8 saved and
  loaded a quick save when the game was started with `--save` (a
  development option in `src/main.c`); the retail game has no such keys.
  Removed in 26eaf22 together with `--save`: games are saved and loaded
  through the in-game menu, as in the original. The development options
  that run only when asked for (`--dump` and its companions, `--difftest`,
  `--self-test`, `--self-test-skirmish`, `--self-test-ingame-menu`, the
  direct starts `--map`, `--mission`, `--campaign`) stay.
- **decided 2026-11-13 (decision 24): accepted, needed to run — Command as
  Ctrl on macOS (port only).** macOS keeps Control + digits / arrows for
  Mission Control and Control + click for the context click, so Command
  was made to act as Ctrl as well (`src/platform/sdl_platform.c`). Not
  tried on hardware.
- **decided 2026-11-13 (decision 24): accepted, needed to run — sorted
  jukebox list (port only).** The retail build lists tracks in
  FindFirstFile order (alphabetical on NTFS); the port sorts them so every
  file system shows that order. The skirmish map list is not sorted and
  follows the file system's order. Accepted: the port sorts so that every
  2026 file system gives the original's NTFS / CD order.
- **decided 2026-11-13 (decision 24): accepted, needed to run — sorted
  music folder (port only).** The random next track of a campaign game
  (`0x4698a0`) indexes the accepted `.aud` files in FindFirstFile order;
  the port sorts them by name, which is that order on the CD and on NTFS,
  as for the jukebox list. Accepted: the port sorts so that every 2026
  file system gives the original's NTFS / CD order.
- **decided 2026-11-13 (decision 22): guarded — a music folder with only
  the current track (original defect, not reproduced: it hangs).**
  `0x4698a0` draws again while the pick is the track that ended
  (`0x469a5e`); with no other accepted track it loops forever. The port
  keeps the track playing.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the
  mixer's pan and gain law (port only).** Miles mixes the six sample
  channels and the music; its pan law is not in the binary. The port
  scales every channel and the music by volume / 127 and splits it
  linearly by pan (`src/audio/audio.c`), so the relative levels follow the
  original's volumes (speech `gSFXVolume` or 100, effects 50 / 35 .. 5
  scaled by `gSFXVolume`, music `gCDVolume` or 100, a jukebox track 0x40).

## Renderer (engine-spec-v2 area 10, docs/coverage-v2/render.md)

- **decided 2026-11-13 (decision 24): accepted, needed to run — the areas
  under the pointer and the tool tip are redrawn, not saved and restored
  (port only, the port composes every frame).** BlitClipToImages
  (`0x418720`) copies the screen under the pointer and the tool tip into
  images that put it back on the next frame (`0x40b280`, `0x40b240`); the
  port draws the frame again instead, which shows the same pixels.
- **decided 2026-11-13 (decision 22): guarded — centred text wider than
  its box (original defect, not reproduced: it draws far outside the
  box).** DrawStringCentered (`0x416170`) and DrawStringCenteredBlend
  (`0x416230`) halve `box - width` with a logical shift, so a text wider
  than its box starts about 2^31 pixels to the right (the 'Can't place
  text' check never fires). The port centres with a signed half. No
  shipped text is wider than its box.

- **decided 2026-11-13 (decision 24): accepted, needed to run — the 16-bit
  pixel format (port only).** The port's 16-bit frame is 5-5-5, so every
  blitter takes the original's `gPixelFormat_794014 == 0xcaca` branch. On
  a 5-6-5 display (most hardware) the original draws `BlitTImageTint`
  (`0x41b910`) as a red glow instead of a white one and
  `BlitTImageLighten` (`0x41bdb0`) keeps blue; no shipped explosion uses
  either (explosion flags 0x40 / 0x80), and the other blitters give the
  same colours on both formats.
- **decided 2026-11-13 (decision 21): the port continues — fatal checks of
  the renderer (not reproduced: they end the program).** 'Invalid blit
  ...' of BlitTImage and the clipped blitters, 'Sort list too large'
  (`0x412363`), 'Error with vehicle data', 'BaseImage is NULL',
  'explosionType > gExplosionTypeNum' (off by one), 'Invalid lensImage'.
  The port draws nothing or leaves the object out of the list.
- **decided 2026-11-13 (decision 22): guarded — a negative clipped size
  (not reproduced: fatal or a run-away loop).** A clipped image wider than
  the clip and cut on both sides by more than the clip width gives a
  negative size (fatal or a run-away loop in the original); nothing is
  drawn.
- **decided 2026-11-13 (decision 22): guarded — reads past an image (not
  reproduced: out of bounds).** The subtract, masked and cloak blitters
  read their second image (stealth / unstealth pieces) at the sprite's
  rectangle with its own stride, past its end for a larger sprite; the
  port reads 0 there. `BlitTImageShade` levels whose row lies outside
  `gSatSub_788c50` read 0. `SetLensImage` on a lens image flatter than
  wide (none shipped) does nothing.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the clip quirk.** Every clipped blitter
  cuts the right / bottom edge from the already moved left / top position
  (`0x41893a`), so an image cut on both sides is drawn `clip.left - x`
  columns short (`src/render/image_blit.c`, `image_blit_clip`).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — shared palettes keep the last house
  colours.** The world draws copy the side's 16-colour ramp into palette
  entries 240..255 of each image's shared palette record and never restore
  it (`0x410cdb` and five more); explosions without flag 0x8 and bullets
  show whatever ramp an image of the same palette got last. Bullets and
  crates in an 8-bit frame use the remap of side 7, the last one
  BlitAirUnits / BlitBuildingFoundation set.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — building pictures.** The damaged picture
  takes column `+0x20` (the wall frame), so a damaged silo loses its fill
  level (`0x410cbe`); the active animation divides by `+0x85` of the
  template whose index is the animation row (`0x4108c6`, `0x40f7d0`: the
  Harkonnen and Ordos repair pads run past their 14 frames and show
  nothing for those ticks).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — cloak and flash details.** A fading foreign
  unit's turret shimmers at the body's offsets without recoil
  (`0x41119c`). Infantry standing on a vehicle cell (`0x4126d0`) fade with
  the unstealth pieces in the reverse order of BlitVehicles, and their
  flash counter never counts down while they stand there (the unit stays
  grey).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the 16 -> 16 shadow key.** A 16-bit source
  word 0x001f writes `(uint8_t)((uint8_t)(d >> 1) & 0xef)`: the high byte
  becomes 0 (`0x417fc8`); it matters for the 16-bit sonic lens image only.
- **no difference — scratch writes into colour tables.** BlitTImage, the
  masked and grey blitters write the frame pixel into entries 0 / 1 of
  the current remap table, the grey map or the image's palette before
  each pixel (`0x417dd3`, `0x418241`, `0x41adea`, `0x41d36d`). The one
  read that shows it, an 8-bit picture blitted transparent without
  shadow with index-1 pixels (the hidden sidebar buttons of UI_ENG.R8,
  `0x40f4b0`), now draws the scratch entry 1 of the current remap table
  (`image_blit_remap_entry1`, `src/render/image_blit.c`). The other reads
  find no pixel of that index in the shipped data: no icon of DATA.R8 /
  .R16 has an index-0 or index-1 pixel (the greyed icons, flag 0 of
  `0x41a810`, and the opaque 8 -> 16 icon blits), and every UI_ENG.R16
  picture has its own palette, written by no other keyed blit.
- **no difference — exact colours of shapes and text (settled
  2026-11-13).** FillRect, DrawHLine / DrawVLine, DrawRectFrame,
  DrawBevelBox and DrawString take `0x00RRGGBB` and write the
  `ColourToPixel16` word in 16-bit colour and the nearest of entries
  2..255 of the shown palette in 8-bit colour (`0x415310` ..). The
  in-game interface draws through `HudPen`, the menus and the credits
  page through `menu_pen` (`src/interface/menu.c`): a widget keeps the
  colours.uib row as the original does and draws the row's value.
- **no difference — the placement click on row 0.** The footprint is
  drawn from map row 1 when the pointer is on row 0 (`0x40fe5e`), and the
  click places it there too (`cy = 1`, `0x42cc50 .. 0x42cd0e`,
  `release_place` in `src/interface/interface.c`).
- **decided 2026-11-13 (decision 24): accepted, needed to run — particle
  colours read when drawn (port only).** EmitSandDust (`0x4459b0`) stores
  the darkened tile pixel in the particle; the port stores the tile and
  the pixel position and darkens when it draws, so the core needs no
  display data. The colours differ only when the tile under the worm
  changes within a particle's life. Accepted: the core holds no display
  data (ADR 0005).
- **decided 2026-11-13 (decision 24): accepted, needed to run — the shake
  on menu frames (port only).** PresentMenuFrame (`0x430300`) also
  presents with the shake offset; the port shifts only game frames. The
  offset is non-zero only while a building's shake runs. Accepted as part
  of the port's presentation model.

## Menus: pages, score and start-up

- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — pages opened from a page over the game are
  lost.** A `QuitAndJumpToMenu` run by a page over the running game (the
  in-game Abort's `ABORT_MP_GAME`, the skirmish `REPLAY_MISSION` page's
  No) builds its stack at once, and the `GameLoop` epilogue then closes
  every page and shows `ABORTING` (`0x432219..0x432261`); with no
  navigation pending the menu loop starts over with the start-up film page
  `MVE_INTRO3` (`0x42a5e3`). So an aborted mission plays `mve_fast` before
  the main menu, and a lost skirmish answered with No never shows its
  score. Reproduced (`src/main.c` `leave_game`, `enter_menu_loop`).
- **no difference — a button's box is its picture's size.** The script's
  `w h` of a picture button is replaced in the CButton constructor by the
  up picture's size and then the down picture's (`0x46d62e..0x46d637`,
  `0x46d6cd..0x46d6d6`; CToggleButton `0x46df7c`, `0x46e01b`), so the
  in-game "Briefing" (70 x 20 in `InGame.uil`) is 140 pixels wide and the
  skirmish buttons (90 x 15) take the 70 x 22 `rBut4` box; the text is
  centred in that box and it is the hit area. An earlier entry here said
  the original kept the script's box; that was wrong (2026-11-13).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the practice score's rows.** The table
  counts the shown records (the player and every computer player) but
  lists record indexes `0..n-1` (`0x426061..0x426571`), whichever sides
  were counted. Reproduced; the shipped skirmish set-up always uses the
  first sides.
- **no difference — the practice score's totals.** `0x425f21..0x426043`
  computes per-player totals with a 20 % survival bonus that nothing
  shows or saves; the port leaves them out. They divide by
  `players − 1`, which would fault with a single counted player.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the
  window during the score's finishing hold (port only).** Escape or Tab
  finishes the count through `0x427c70`, which calls the count until it
  ends; inside a phase pause that loop busy-waits up to two seconds per
  remaining phase (`0x427cf2`), drawing nothing and reading no input. The
  port reproduces the hold (decision 25): no page update, no frame drawn,
  no input read until the pauses are over. Only the window differs: it
  keeps presenting the held frame and its events are pumped (they stay
  queued for after the hold), so the system does not mark it as hanging;
  the hold is checked once per 16 ms pass instead of in a tight loop.
- **no difference — the practice score's house icons.** The icon comes
  from `gSideHouse_8c9198[side]`; the skirmish set-up (`0x432328`) fills
  it with the side numbers and the player's house, and SetupMission then
  writes each computer side's drawn house into it (`0x452d16`, the same
  value as the side's `+0x24253`). Every row shows its side's house, as
  in the port (settled from the code, 2026-11-13).
- **decided 2026-11-13 (decision 24): accepted, needed to run — saved-game
  restart points (port only).** `UISaveGame` outside the game writes a
  header-only save (`0x45d386`); `GetGameSaves` (`0x45db60`) lists them in
  the default colour and `UILoadGame` (`0x45d8b0`) restores their mission
  and jumps to the globe. The port lists every slot as a full save.
  Accepted with the port's save format (ADR 0002).
- **decided 2026-11-13 (decision 24): accepted, needed to run — film
  playback while the window is inactive (port only).** The VQA player
  steps only while the application is active (`0x489f4b`) and presents
  through `0x442610`; the port keeps playing in the background and scales
  in SDL. Only Escape skips a film (`0x79403b`), as in the original.
- **decided 2026-11-13 (decision 21): the port continues — `SetLanguageTo`
  (original defect, not reproduced: it ends the program).** `0x468f50`
  switches the data directory and reloads the text through the text-form
  loader (`text.uii`, `0x45ef70`), which the retail data does not have;
  the port ignores the request. Retail never shows the `LANGUAGE` page.
- **deferred — network: the `aiBar` limit.** The list-box draw limits
  the `aiBar` value bar to `6 - players` only on the head-to-head pages
  `HOSTHEADTOHEAD` and `CLIENTMULTIPLAYER` for their `playerList`
  (`0x472a16 .. 0x472cea`); the skirmish page has no such limit, and the
  port has none.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the frame
  pacing (port only).** The original's loops are paced by
  `Flip(DDFLIP_WAIT)`; the port runs a fixed 60 frames per second, which
  the tick schedule, the score count (one point per frame) and the
  transitions follow. The tick pattern is the original's (`0x443920`): it
  spreads the speed's limit over the frames GameLoop drew in the last
  second (word `0x4ddccc`, handed over by the timer at `0x49ff8f` through
  `0x443880`; 100 until the first measured second), so the default speed
  75 runs 20 ticks per second at 60 frames per second, as the original
  does at any frame rate.
- **decided 2026-11-13 (decision 24): accepted, needed to run — where
  dune2000.cfg lives (port only).** The original keeps it in the working
  directory; the port does the same unless it runs from the macOS bundle,
  where it uses the per-user directory next to `GameSave`.

- **decided 2026-11-13 (decision 22): guarded — a stack emptied in the
  menus ends the program (port only).** Only RemoveMenu sets `gGameState`
  5 when the last page closes (`0x45b63d`); a BackMenu or QuitMenu that
  empties the stack in the menus leaves the original's menu loop drawing
  no page for ever (`0x42a64d`). The port asks the application to quit
  instead.
- **decided 2026-11-13 (decision 21): the port continues — fatal errors of
  the page commands (not reproduced: they end the program).** An
  out-of-range multi-state value (`'SetfCurrentState()'`, `0x468046`,
  `0x4657dd`) leaves the state; a BackTo to a page that is not open
  (`'BackTo error'`, `0x45c254`) does nothing; an eleventh command of a
  widget (`0x4244e4`) is dropped. No shipped page reaches any of them.
- **decided 2026-11-13 (decision 22): guarded — a copy from address 0 and
  an endless page count (original defects, not reproduced).** EnterText of
  an unknown string variable (`0x46929b`, a copy from address 0) shows an
  empty text; a GoBackMenu count above 255 (an 8-bit counter, `0x45baa9`,
  never ends) closes that many pages. No shipped page reaches either.
- **decided 2026-11-13 (decision 22): guarded — GetMapList with no map
  (original defect, not reproduced: it reads an unset buffer).** With no
  `map_<name>` text whose file exists, `0x46283d` passes an uninitialised
  stack buffer to SetNetMap; the port passes an empty name (no map,
  'NoMapSelected'). StartGame (`0x461fc0`) with an empty `gNetMap` would
  hand it to LoadMission; the port starts nothing.
- **decided 2026-11-13 (decision 24): accepted, needed to run — no
  disk-space test before a save (port only).** `UISaveGame` asks
  `GetDiskFreeSpaceA` (`0x45d080`) and jumps to `NO_FREE_SPACE` when less
  than 1.6 MB (in a mission) or 512 bytes are free; the port writes the
  save. The save list itself is read from the `S<n>.SAV` / `P<n>.SAV`
  files of the game type as in `0x45db60` / `0x47aa70`, without a slot
  limit. Accepted: the port's save path has no Windows disk-space call.
- **decided 2026-11-13 (decision 24): removed from the exact edition;
  Classic candidate — the jukebox's rows (port-only correction of an
  original defect).** GetCDTracks skips files without a `music_` text but
  PlayCDTrack plays the n-th `.aud` of all files (`0x45e610`, `0x45e8d0`),
  so a row can play another file than its title. With the shipped music
  folder OPTIONS.AUD and SCORE.AUD have no `music_` text, so the rows from
  "Plotting" on play an earlier file than their title. The port played the
  row's own file; that correction was removed in cf3a8f8, and the port now
  plays the row-th file as the original does
  (`src/interface/menu_commands.c`, `fill_track_list`). The list is sorted
  by name (ADR 0004).
- **decided 2026-11-13 (decision 24): accepted, needed to run — the redraw
  model (port only, needed to run: the port composes every frame).** The
  original draws only the widgets whose redraw flag is set onto a screen
  that keeps its pixels (`CInterface::Draw` `0x424630`, `UpdatePages`
  `0x45a560`), and a transparent text box, edit box, list box, number box
  or animation restores a copy of the screen it took on its first draw.
  The port draws every page completely each frame, its cursor and the game
  below included, so the copies are what lies beneath in the new frame.
  Seen differences: in the original a stopped animation's last frame
  vanishes when its page is repainted (the background is drawn and
  `DoAnimation` draws nothing in mode 0), and the result of `DoAnimation`
  replaces the page's "drawn" flag (`0x4249c8`); the port keeps showing
  the frame. What is modelled: covered animations do not step
  (`IsUncovered` `0x425150`), no animation steps during a transition,
  nothing is drawn before an animation's first step, the hideAtEnd blank.
- **decided 2026-11-13 by Friday (overnight, for Yankı's review):
  original non-NT4 branch — Multiplayer Game on the main menu.** The
  CInterface constructor replaces the main menu's `startMultiplayer`
  button ("Multiplayer Game", `MainMenu.uil`) by a code-built `practice`
  button only when `g_50ed74` is set (`0x41e676`), the result of
  `IsWindowsNTMachine` (`0x47a320`, stored at `0x459a6e`): true only for
  `dwPlatformId == 2` with `dwMajorVersion < 5`, Windows NT 4 and
  earlier. On Windows 95/98/ME, 2000, XP and later, and under Wine (seen
  2026-11-13 with the retail v1.03 in Wine Staging 11.21), the main menu
  shows "Multiplayer Game" and opens `MULTIPLAYERTYPE`, whose "Practice"
  button (`skirmish`) opens the skirmish set-up. The port now does the
  same; the NT 4 branch stays one line away: `MENU_IS_WINDOWS_NT_MACHINE`
  in `src/interface/menu.c` ("IsWindowsNTMachine result; the original is
  false on every target system").
- **no difference — MULTIPLAYERTYPE without network providers.** Off
  NT 4 the CUIManager constructor probes WigNet's network types
  (`0x459a89`: serial / modem `g_50ed78`, network `g_50ed7c`, internet
  `g_50ed80`); the page constructor (`0x41e9f0`) then replaces
  `serialModem` by a code-built "Null Modem" button (`CreateWigNet`,
  `SetValueS2To gNetNetworkType 3`, `SetValueECTo gGameType
  GameTypeSerial`, `JumpToMenu SERIALLOBBY`) when no serial / modem type
  was found and removes `network` and `internet` when theirs were not.
  The port has no network play and finds none, as the original on a
  machine without them (`MENU_FOUND_SERIAL_MODEM`, `MENU_FOUND_NETWORK`,
  `MENU_FOUND_INTERNET` in `src/interface/menu.c`): the page shows Null
  Modem, Practice and Cancel.
- **deferred — network: the Null Modem button.** It opens the serial
  lobby (`SERIALLOBBY`) as the original does; the lobby's serial
  connection needs network play, which is not ported, so nothing
  connects there.
- **decided 2026-11-13 (decision 21): the port continues — fatal errors of
  the widget constructors (not reproduced: they end the program).** A text
  box whose text has no space or break character and does not fit
  (`0x420798`, 'The string ... is too long') stays one box; an animation
  with 0 fps (`0x475451`) runs at 10; `mve_lost` for a side outside 0..2
  (`0x424214`) keeps the key; the twelfth line of a record that the file
  does not have is not read. No shipped page reaches any of them.
- **decided 2026-11-13 (decision 22): guarded — a division by zero and a
  write past the arrays in the widget constructors (original defects, not
  reproduced).** A value bar with an empty range or a zero step (a
  division by zero, `0x474660`, `0x474f1a`) keeps its thumb at the left
  end and its value; a multi-state box with more than ten states
  (`0x422f71` writes past its arrays) uses ten. No shipped page reaches
  either.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the
  missing-config wait (not reproduced).** With no `dune2000.cfg` the
  CUIManager constructor sleeps ten seconds, pumping messages
  (`0x459872`), before `sub_413240`; the port starts at once (the headless
  tests run without a config file). Accepted: the headless tests and the
  rig start without a config file.
- **decided 2026-11-13 (decision 24): accepted, needed to run — 8-bit menu
  pictures.** In 8-bit colour and in the game `LoadMenuImage` (`0x479650`)
  opens only the `.bmp`, without the `error.bmp` fallback; the port
  reports a missing picture and shows none. `AddBackground` in 8-bit
  colour also sets the screen palette from the background's BMP
  (`0x41fd62`); the port matches the pictures to the palette shown and
  does not switch it. Accepted under decision 9 (menus quantised to the
  game palette).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — FindSampleId of an unknown name.**
  `0x4760c0` returns 0 (`S_LMG`) for a name not in samples.uib; the port's
  `audio_sound_id` does the same (`src/audio/audio.c`), so such a request
  plays sample 0 (see "smaller sound quirks" under Sound). An earlier text
  here said the port answered -1; that was out of date.
- **decided 2026-11-13 (decision 22): guarded — dune2000.cfg strings
  (original defect, not reproduced: it reads past the field).**
  `ReadConfigFile` (`0x460d90`) reads the 100-byte name, address and phone
  fields without a terminator; a field without a NUL runs into the next
  global. The port ends each field at its 100th byte.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the globe
  blend on a 5:6:5 screen (port only).** `BlendImages16` (`0x414e50`) has
  a 5:5:5 and a 5:6:5 branch chosen by the display's pixel format
  (`g_794014`); the port composes 5:5:5 frames and presents them itself,
  so only the 5:5:5 branch exists.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the value bar's dragged value.**
  `CValueBar::OnDrag` (`0x474e83`) multiplies by the float `-0.01f`, which
  is a little less than 0.01, and truncates: a thumb dragged to the exact
  middle of a 0..100 bar with step 10 gives 49, so 40.
- **kept as original (original data) — Transparent and unknown colour
  names are drawn black.** Every shape and string draws
  `g_790078[row]->value_4`; row 0 is "Transparent" with the value 0, and
  FindColour (`0x475f10`) returns row 0 for a name the table lacks (it
  compares case-sensitively). Only the widgets that save the screen under
  them test for row 0 (text, edit and list box backs, the value bar's
  number box). So the shipped pages show: a black frame and scroll-bar
  outline round the Load / Save / Delete list boxes and the music list
  (frame colour "Transparent"); black edges round the highlighted row of
  the skirmish map list and the head-to-head player list (back colour
  "Transparent"); a black underline under "Are you sure" of CONFIRMABORT
  (hi colour "JhighLightText", lower-case h); two black 45 x 20 boxes
  behind "Yes" / "No" of the PLAY_ATREIDES / HARKONNEN / ORDOS questions
  (buttons whose four colours are "Transparent"). The port draws them as
  the original does.
- **decided 2026-11-13 (decision 22): guarded — the value bar's number box
  above a game (original defect, not reproduced: it shows uninitialised
  memory).** A value bar whose number back colour is 0 saves the screen
  behind its number box on its first draw, except in game state 2
  (`0x474f70`): the box then shows the never-written image from
  `CreateTImage` (HeapAlloc without zeroing). The port leaves the screen
  there as it is, as for a page outside the game. No shipped in-game page
  has such a value bar with its number shown (theirs are VALUEBAR_NOVAL
  with a Black back).

## Menus: map-selection screen

- **decided 2026-11-13 (decision 22): guarded — a reveal with no
  revealable region (original defect, not reproduced: it reads outside the
  region arrays).** When `0x4147d0` finds nothing at the end of the map
  fade (`0x414b16`), the original starts the region stage with a stale
  rectangle (`0x50c548`) and at the end copies "region 0", i.e. index -1
  of `0x50c4b8` and of the table (`0x50c4b4`, `0x4bb36c`, `0x414d57`). The
  port ends the reveal at once. No record of the shipped `campaign.uib`
  reaches this (all 27 checked).
- **decided 2026-11-13 (decision 24): accepted, needed to run — the
  window during the globe's speech waits (port only).** `0x4147d0`
  busy-waits for the playing speech (`0x414879`, `0x41495f`, `0x414a3f`
  before a speech group's first region, `0x414a00` before the end),
  calling only UpdateSpeech. The port reproduces the hold (decision 25):
  the reveal stops there, no frame is drawn, no input read and no music
  buffer handed over until the voice has ended; then the reveal goes on
  and the next voice is queued and started at once (`0x4149f4`). Only the
  window differs: it keeps presenting the held frame and its events are
  pumped (they stay queued for after the hold); the end of the voice is
  seen once per 16 ms pass, as the port's mixer plays it.
- **no difference — widgets during the reveal.** The map fade covers
  the whole screen surface (`0x414dd5`) and widgets are redrawn only when
  dirty, so the title and buttons stay hidden for the whole reveal and
  come back with the markers' full redraw (`0x414597`), as in the port.
  The forced redraw of upper pages (`0x45a83b..0x45a855`) never fires
  there: the menus are not game state 2, and the page under the globe
  (MAINMENU) draws nothing, because its widgets are not dirty and its
  three animations lie inside the globe's bounds, which DUNEMAP2's
  640 x 400 background widens to the whole screen (`0x41fdd1`), so
  IsUncovered (`0x425150`) skips them (settled from the code, 2026-11-13).
- **no difference — the input gate.** `0x459610` / `0x459640` follow
  the globe's reveal, page transitions (`0x41e582`, `0x41f58c`,
  `0x45a9e0`), film jumps (`0x45bb3e`, `0x45c1f5`) and their end
  (`0x475cc4`), and the credits page (`0x425389`, `0x424685`,
  `0x425621`); the button handlers accept events in the game whatever
  the gate says (`0x41f997`, `0x41f757`, `0x41fc3e`). The `GAMEMESSAGE` /
  `PAGE_INGAME` gate of `0x42471f` belongs to the network message pages.
  Fixed 2026-11-13 (play-test: the pointer vanished on SAVE and LOAD
  opened from the skirmish's in-game menu): a transition that cannot run
  (in the game, in 8-bit colour) ended in the port without switching the
  gate on again, where BeginPageTransition does it at once (`0x45a9a7`)
  and StepPageTransition does it on every update with no transition
  running (`0x45ac96`), GameLoop's included (`0x43105c`); and the port
  hid the pointer above the game with the gate, where GameLoop always
  draws it (`DrawPointer(gBackBuf, 1)`, `0x4312dc`) and only the menu
  loop asks the gate (`0x42a62a`, `0x47addc`).
- **no difference — keys during the reveal.** Only mouse events are
  gated by `0x459640`, but no key can close the globe mid-reveal: Escape
  is swallowed until the reveal has ended (`0x424c9c`), Globe.uil has no
  button with EnterActions for Return and no BackMenu command, and the
  other keys (`0x424ed0`) only move the edit-box focus. So the reveal
  counter `0x50c568`, which CreateGlobe does not reset, is 0 at every
  visit, as the port starts it (settled from the code, 2026-11-13).
## Map set-up

- **decided 2026-11-13 (decisions 15 and 23): kept as original in the
  exact edition; Classic candidate — duplicate sandworms in skirmish
  (original defect, reproduced).** The skirmish set-up adds the map's
  sandworms after each player's units while a worm count, kept across the
  players, stays within the worms option (`0x4530b4`). With more worms
  allowed than the map holds, the next player's pass adds the first worms
  again on the same cells. The port does the same.
- **no difference — concrete markers.** Map special values 60..62 would
  place side-7 concrete slabs of 2 x 2, 3 x 3 and 4 x 4
  (`0x4529c2..0x4529f8`), but the mission start first looks the special
  value up in `TILEDATA.BIN` and skips the cell when the entry is -1
  (`0x4529ae..0x4529b8`); the shipped `TILEDATA.BIN` has -1 at 60..62, so
  retail never lays them. The port skips them the same way.
- **decided 2026-11-13 (decision 21): the port continues — fatal paths of
  the mission set-up (original fatal errors, not reproduced).**
  SetupMission ends the program for a value 3 cell ('SuperDense spice',
  `0x45278a`), a ninth start flag (`0x4527b3`), a skirmish map without
  exactly 8 flags (`0x452a52`), a campaign map without a sandworm
  (`0x452c4b`), no MCV template (`0x45319c`), more than 8 players
  (`0x452dd0`) and a computer house above 2 ('Illegal side!', `0x45304e`).
  The port places nothing for value 3, ignores the extra flags, plays a
  map with other flag counts (a later side keeps the last flag when none
  is free, as the original's search does), caps the players at 8 and uses
  the Atreides column for such a house. None of them occurs with the
  shipped maps and menus.
- **decided 2026-11-13 (decision 22): guarded — the mission set-up's
  object list (original defect, not reproduced: it writes past the
  list).** SetupMission's object list of 1000 entries has no bound
  (`0x4529fe`); the port caps the list at 1000. No shipped map reaches it.

## Production, palace items and survivors

- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — FR NON STEALTH has no factory.** `0x42ab00`
  maps the unit's factory type id (`+0x28`) through the special ids
  `0x6cec19..0x6cec24` to primary slots (`0x42ab29..0x42ac56`); any other
  type id only warns ("Unit expects to arrive from unknown building type",
  `0x42ac44`) and finds no factory. FR NON STEALTH (template 22) has
  factory type 5, the Fremen barracks, which no special id names, so it
  can never be built: a queued record is dropped without refund and the
  opponent never queues it. The port does the same
  (`src/core/production.c`, `primary_factory_for`).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — second survivors after a sale.** The death
  countdown spawns survivors at 25 unless the building is removed silently
  (`0x483f96`: only flag `0x10000` is tested); it does not test `0x80000`,
  so a building destroyed during its sell animation, after the sale
  already let its survivors out (`0x483c61`), gets a second batch. The
  port does the same (`src/core/building.c`, `state_dying`); the end of
  the sale leaves the running death countdown alone there too
  (`0x432fb0`).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the starport order total is never cleared
  by a purchase.** `0x43eb70` books the picks into a frigate delivery but
  leaves `+0x24540`; the refund `0x4579e0` (purchase without a starport,
  the last starport lost) pays that total, so money of delivered purchases
  comes back. The port does the same (`src/core/production.c`,
  `production_starport_refund`).
- **decided 2026-11-13 (decision 22): guarded — divisions by zero of the
  economy (original defects, not reproduced).** A TIMER `%` condition with
  timer 0 (`0x43b877`), a starport price variation of 0 (`0x456d63`), a
  building activity rate of 0 (`0x483b6d`), a smoke period of 0
  (`0x483ddc`) and the capture of a storage building from a side with
  capacity 0 (`0x4567b2`) and a power producer template with 0 hit points
  (UpdatePower `0x455970`) divide by zero in the original. The port
  answers false, keeps the plain price, uses rate / period 1, counts the
  producer at full health and moves no spice. No shipped value reaches
  them.
- **decided 2026-11-13 (decision 21): the port continues — fatal errors of
  the production orders and lists (not reproduced: they end the
  program).** 'MAX_BUILDABLE_UNITS exceeded' (`0x43cf80`, an eleventh unit
  type), 'buildingType >= kMaxAllowableBuildingTypes' (`0x43da00`,
  `0x43ed70`), 'Invalid index' (`0x43db30`), 'Unit expects to arrive from
  unknown building type' (`0x42ab00`, see FR NON STEALTH above), 'Too many
  building / unit icons' (`0x4555a0`, `0x4555f0`, more than 60) and
  'MyVersionOf... didn't find ...' (`0x455370`, `0x455490`). The port
  refuses the order or adds nothing and goes on.
- **decided 2026-11-13 (decision 22): guarded — a ninth starport group
  (not reproduced: writes past the list).** ISideList `0x4576c0` tests the
  count only above 8 (`cmp 8; jbe`), so a ninth group lands in the first
  upgrade word and is overwritten by the upgrade list. The port stops at
  eight; the shipped templates have eight groups.
- **decided 2026-11-13 (decision 22): guarded — empty starport offer slots
  and an eleventh delivery (not reproduced: out-of-bounds reads and
  writes).** With fewer than eight offered groups the original reads and
  writes the dword before each starport array for the empty slots (`-1` as
  an index: ModelStarportPick `0x43ea20` adds the spice drip to the order
  count, UpdateStarportMarket `0x456d21` / `0x456db2` draws random numbers
  and writes the price into stock[59] and the stock into the order count
  of type 59). ModelStarportPurchase `0x43ebad` uses an eleventh delivery
  entry inside the next field group when all ten are in use, before the
  fatal 'Too many deliveries'. The port skips empty slots (no draws) and
  loses the order when no delivery entry is free. The shipped data fills
  all eight slots.
- **decided 2026-11-13 (decision 22): guarded — Death Hand with accuracy 0
  (original defect, not reproduced).** With `DeathHandAccuracy` 0 the
  original divides by zero (`div` at `0x440522`) and the game crashes; a
  crash cannot be kept as original, so the port leaves the target
  unchanged (`src/core/orders.c`, `death_hand_target`). The shipped value
  is 3.
- **decided 2026-11-13 (decision 22): guarded — unit added outside the map
  (original defect, not reproduced).** `ModelAddUnit` only warns ("Unit
  added at %d %d, outside map area", `0x43d336`) and goes on, reading and
  writing a cell outside the map array; out-of-bounds memory cannot be
  kept as original, so the port refuses a ground unit off the map
  (`src/core/unit.c`, `unit_spawn`).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the refund of a cancelled upgrade reads the
  wrong level.** The upgrade page's right click sends order 46 with the
  slot's template index (`0x42e1a4`), and `0x43eee2` reads
  `upgrade_level[]` with that index as if it were the type id, so the
  refund is priced at the level after another type's level. With the
  shipped templates the Atreides barracks (template 13) reads the light
  factory's level and the Ordos barracks (template 15) the heavy
  factory's: once that factory was upgraded the barracks upgrade comes
  back at `cost[2]` = 0 (`src/core/production.c`,
  `production_cancel_upgrade`).
- **decided 2026-11-13 (decision 21): the port continues — more than eight
  upgradable building types (original fatal error, not reproduced).**
  `0x45782c` reports "Invalid data for upgrade" at the top of the next
  template iteration once eight slots are filled; the reporter `0x412d70`
  ends the program (MessageBoxA, then `0x4acec0(1)` or `0x4ace70`). The
  port stops at eight and goes on; the shipped templates list five (yard,
  barracks, Atreides high-tech factory, light and heavy factory).

- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — no MCV deploy next to map row 0.**
  GroundFreeAround `0x42b130` tests the row as `&row[y] >= &row[1]`
  (`0x42b16c`), so a 3 x 3 box touching row 0 is refused although the
  centre lies on row 1. The port does the same (`src/core/building.c`,
  `building_mcv_area_free`).
- **decided 2026-11-13 (decision 21): the port continues — fatal errors of
  the building and placement code (not reproduced: they end the
  program).** 'Wall block not valid' (TidyMap `0x436210`, a wall cell
  without bit 10), 'NO PRIMARY ... EXISTS, BUT BUILDING DOES'
  (SetPrimaryBuilding `0x432fd0` with an empty primary slot),
  'buildTileCount==0' and 'concreteTileCount > buildTileCount'
  (`0x435770`) and the skirt messages of `0x436e40` / `0x436f60` (which
  also print the unit name table `0x781cf0` for a building index). The
  port goes on: the wall frame follows the neighbours, an empty primary
  slot is simply filled, a template without footprint keeps its hit
  points, a skirt of another width is skipped.
- **decided 2026-11-13 (decision 22): guarded — more than eight smoke
  emitters (not reproduced: reads past the record).** UpdateBuilding
  `0x483d80` loops up to the emitter count byte of the 0x21-byte record
  `0x775ee0` without checking it against the eight slots. The port stops
  at eight; the shipped `bin\*.bin` table has at most eight.

- **decided 2026-11-13 (decision 21): the port continues — fatal money
  errors (not reproduced: they end the program).** UpdateCashDrip
  `0x4556f0` stops the game with 'Invalid cash amount real %d + drip %d' /
  'Invalid spice amount ...' when a balance plus its drip is negative. The
  port never reaches that state through Spend and goes on without a check.

## Units and transport

- **decided 2026-11-13 (decision 21): the port continues — fatal checks of
  the unit code are not reproduced (they end the original).** UpdateUnit
  0x47fe60 and its helpers stop the program on 'Invalid unit state %d'
  (0x4838a5, state 20 and states outside 2 .. 33), 'enemyIndex out of
  raneg (5)' (0x4838e5), 'Unit %d Side %d is waiting with To and From
  blocks different' (0x4803d2), 'EnemyIndex out of range (1..3)'
  (0x4809f8, 0x480ad7, 0x480c1b), 'refineryIndex out of range (1)'
  (0x481fb6), 'Invalid unitType' (0x4820ca), 'Error with unit code.
  BlockFrom / BlockTo' (0x4821a6, 0x482270), 'Invalid type for thumper'
  (0x483730), 'Attacked by strange type' (0x480011), 'oldSide illegal for
  deviated unit' (0x487d9d) and 'Cannot find correct construction yard'
  (0x483456, after reading one template past the table). The port skips
  the step (or gives up) and goes on (docs/coverage-v2/units.md).
- **decided 2026-11-13 (decision 22): guarded — dock frame count without
  an EX_HARV explosion (original reads out of bounds).** State 14 compares
  the frame with `g_6ceb10[g_6cec58] - 1` (0x481e2d) without testing 0xff;
  the port uses a count of 1 then.
- **decided 2026-11-13 (decision 22): guarded — unit crate on a type no
  template carries (original reads past the templates).** PickUpCrate's
  MyVersionOfUnit may return 0xff and the original then reads template
  0xff (0x487118); the port draws again, which costs extra random draws.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — a bird marks its first cell as a vehicle.**
  ModelAddUnit leaves only template classes 2, 8, 9, 10 and 5 off the cell
  flags (0x43d7b3), so a bird (class 15) sets the vehicle bit and its side
  on the cell it is created on and, flying away, never clears it (FlyUnit
  marks only bit 23). The port does the same.
- **deferred — order 0x32 (a computer side takes over, LetAITakeOver
  0x4578e0) has no order type in the port; network only.**
- **decided 2026-11-13 (decision 24): accepted, needed to run — side
  +0x25418 (buildings killed per building type and victim side, port only:
  not kept).** Written by the enter-building state (0x4824dc, 0x482620)
  and DamageTiles (0x4858e4), read by nothing else; the port does not keep
  it. Accepted: nothing reads the table.
- **decided 2026-11-13 (decision 24): accepted, needed to run — home view
  without buildings or units.** GetSideViewOrigin (0x456072) keeps the
  current view then; the core does not know the view and answers (0, 0)
  for the ornithopter entry point. Accepted: the core does not depend on
  the view (ADR 0005).

- **decided 2026-11-13 (decision 22): guarded — stray frame under an empty
  carryall (original defect, not reproduced).** After a delivery the
  original keeps flag `0x20000000` and reads `units[0] = 0xfe`, which most
  likely draws a light-infantry frame under the climbing and leaving
  carryall (`0x411f71`). Not confirmed at runtime.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — lost delivery after a failed carrier
  spawn.** The original leaves the delivery marked launched, so it never
  arrives, and skips the remaining slots of that pass (`je 0x4572f2`); the
  frigate path loses its delivery the same way when `0x43d2e0` fails
  (`0x4571db -> 0x457274`) but goes on with the later slots. The port does
  the same (`src/core/delivery.c`, `delivery_tick`); an earlier text here
  said the port retried, which was out of date.

## Movement and combat

- **decided 2026-11-13 (decision 24): accepted, needed to run — the kill
  table +0x24c98 (port only: not kept).** The crush of a soldier
  (`0x487b30`) adds to the side's kill table `+0x24c98`, which nothing
  reads; the port has no field for it. Every other write of the crush is
  kept. Accepted: nothing reads the table.

- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — units shuttling between two tiles.**
  `GetNextSquare` stores at most twelve waypoints and plans again from
  where they end (`0x47c031`). Behind a long obstacle the edge followers
  of `FindPath` (`0x4468f0`) can send a unit round one side from tile P
  and round the other side from tile Q, each route passing the other tile
  within twelve steps, so the unit walks P, Q, P, ... for ever (seen in
  O7V1 between (18,51) and (16,60) for infantry heading to (43,59)). The
  port does the same.
- **decided 2026-11-13 (decision 21): the port continues — FindPath after
  a failed follower (original ends the program, not reproduced).** When no
  follower reaches the rejoin cell and they are not both trapped, the
  original reports "Error with route - full" or "Problem with routefind"
  through `0x412d70`, which ends the program (`0x4476a4..0x4476d6`). The
  port goes on: the walk resumes from the sub-target; if that is the
  destination FindPath reports a complete route (`0x447ce7`) although no
  node reaches it, possibly with length 0, and the callers read stale
  nodes of the static lists (`GetNextSquare` takes node 0 as the next
  tile, `0x47bf43`, or stores twelve nodes, `min(len - 1, 12)` without
  sign, `0x47bbfe`).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — FindPath's distance after no progress.**
  When neither list gets closer, the route ends at the node closest to the
  last node reached and `remaining` is measured to that node, not to the
  destination (`0x447d41`). No caller reads it.
- **decided 2026-11-13 (decision 21): the port continues — fatal
  consistency checks of the movement code (not reproduced).** The original
  ends the program through `0x412d70` when one of these checks fails; the
  port goes on with the code after the check: CanUnitUseSquare 'Invalid
  routeMode' (`0x446351`, the port answers "not usable"); GetBestAngle
  'Invalid parameters' (`0x446648`, the port answers 4);
  GetNextSquareInDirection 'Invalid facing' (`0x44637e`) and
  GetNextSquareOnLineToTarget 'Invalid next' (`0x4465fa`); MoveUnit
  'Invalid pos.x / pos.y', 'Invalid Side', 'targetX = ...', 'Invalid unit
  type', 'blockFrom == blockTo', 'unit->pos.steps > 255', 'Invalid blockTo
  ...', 'Move unit but UFLAGS_BLOCKTOMARKED not set' and 'Error with
  routefind logic' (`0x47c5b0..0x47cfd2`); MoveUnitSimple 'targetX = ...',
  'unit->pos.steps > 100' and 'Invalid blockTo, since already occupied'
  (`0x47d8b9`, `0x47db61`, `0x47db83`); GetNextSquare 'has blockFrom',
  'next = ...', 'GetNextSquare (2)' and 'moved to tile outside play area'
  (`0x47ba0b..0x47c1a6`); GetSpeed 'Terrain type', 'Vehicle type' and
  'theSpeed == 0' (`0x487667..0x4876dd`). Retail play is not known to
  reach any of them.
- **decided 2026-11-13 (decision 22): guarded — FindPath from a tile to
  itself (original defect, not reproduced).** The Bresenham set-up then
  steps diagonally away and never meets the destination, so the pre-pass
  and the walk would loop for ever (`0x446ea0`, `0x4470e2`). Every caller
  tests this case first; the port returns an empty route.
- **decided 2026-11-13 (decision 22): guarded — list spans without a check
  (original defect, not reproduced).** FindPath subtracts a list's start
  index from its count and from a node index without checking (`0x4476e0`,
  `0x447b63`); a start past the end would copy gigabytes with `rep movsd`.
  Never seen; the port treats such a span as empty. Some appends also
  write one node past the 1000th before the limit test (`0x446cda`,
  `0x44717c`); the port's lists have spare room for them.
- **decided 2026-11-13 (decision 22): guarded — no free infantry slot
  (original defect, not reproduced).** When a soldier reserves a cell with
  all five slots taken (possible only through a state rule of
  `CanUnitUseSquare`), `MoveUnit` and `MoveUnitSimple` keep shifting their
  mask into the vehicle and building bits and index the slot offset table
  with a negative slot (`0x47c8d4..0x47c900`, `0x47d9b5..0x47d9e0`, "Can't
  find a free slot for a soldier"); the port takes slot 0.
- **decided 2026-11-13 (decision 22): guarded — zero speed and class 4
  (original defect, not reproduced).** `MoveUnit` and `MoveUnitSimple`
  divide by the speed without a check (`0x47ca6b`, `0x47da4d`, `0x47db46`;
  GetSpeed only warns "theSpeed == 0"), and GetSpeed reads past its
  SPEED.BIN row for a movement class of 4 or more after a warning
  (`0x48769c`). No template has either; the port counts no steps and uses
  class 0.
- **no difference — trig tables at facings 16 and 24 (coverage T1).**
  The C runtime start-up calls `_controlfp(_PC_53, _MCW_PC)` (`0x4acd4f`
  -> `0x4af340` -> `0x4b4ff0`), and the only other control-word loads
  are the float-to-integer helper's (`0x4acdb0`), which set the rounding
  bits and restore the word. The table builder `0x432e70` therefore
  multiplies in 53-bit precision, and `cos[16][r]` / `sin[24][r]` are
  `-2048 r` as in the port (settled from the code, 2026-11-13).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — dead tests and unread writes of the
  movement code (engine-spec-v2 SUMMARY, area 2).** CanUnitUseSquare
  repeats the `occupied == 0` test of mode 1 (`0x44622b`) and
  MoveUnitSimple the `steps != 0` test (`0x47d8f9`), neither ever taken;
  the free-neighbour fan `0x446420` tries the opposite cell twice (its
  step 4 on both sides); the FindPath pre-pass writes the blocked-stretch
  entry cells (`0x446f5b`) that nothing reads; FindPath's one-list-full
  exits write status 4 under opposite conditions (`0x4479ce`, `0x447a36`)
  over the 4 it already holds. None of them changes behaviour; the port
  keeps the double try and the entry list and has no counterpart for the
  dead tests and stores.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — a soldier crushed by itself.** The crush
  check (`0x487c90`) scans every unit of the cell's occupant side, the
  soldier included, so a soldier standing on a cell whose bit 3 is held by
  its own side dies at distance 0.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — carriers leaving west or north cross the
  map.** FlyToTarget zero-extends the destination bytes (`0x47d3cf`); the
  exit tile -4 of `0x486930` is stored as 252, so such a carrier flies
  east or south over the whole map before it passes width + 4 / height +
  4. Reasoned from the code; a runtime look at a carryall delivered near
  the west edge is advised.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — a fed worm stays fed.** The meal count
  `+0x29` is never reset (`0x48334d`), so once it reaches SandwormAppetite
  the worm sleeps whenever it sees a vehicle; after waking it keeps flag 4
  (no sand, no worm sign) until its next arrival.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — landing explosions at height 0.** The
  straight landing path passes the height in pixels as a 16.16 value
  (`0x484bd8`).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — a failed side transfer.** `0x456200`
  releases the old unit's cells before the copy is added; when that fails
  the old unit stays with its cells released. Carried soldiers are neither
  unmarked at the pick-up nor given a slot at the drop (`0x480b35`,
  `0x480c9b`).
- **decided 2026-11-13 (decision 21): the port continues — a lethal hit
  with no firer asks GetSide for side 255 (original fatal error, not
  reproduced).** A lethal DamageTiles hit with no firer (side `0xff`) asks
  GetSide for side 255 (`0x485bb2`, `0x4858c5`), whose range error ends
  the program (`0x4a1250`); the crate code does the same; the port skips
  those counters.
- **decided 2026-11-13 (decision 22): guarded — guards against
  out-of-table reads (original defects, not reproduced).**
  EnemyUnitInRange with primary `0xff` and no range reads bullet -1
  (`0x4a1509`); the port finds nothing. A warhead of 30 or more reads past
  ARMOUR.BIN's rows; the port uses warhead 0. A unit crate draw whose type
  id no template carries reads template 255 (`0x455536`); the port draws
  again. A carrier slot byte above 127 indexes before the request table
  (`movsx`, `0x4809ae`); the port treats it as no request. A homing bullet
  with 0 facing frames divides by zero (`0x484567`); the port uses 1. A
  sound-wave bullet type of speed 0 divides by zero (`0x4842fd`); the port
  skips its damage. The muzzle point, the homing step and KillUnit's
  explosion speed index the sine / cosine tables of `0x432e70` linearly
  (`facing * 512 + column`, `0x47e086`, `0x48465b`, `0x4851a4`); an index
  past the 32 x 512 entries reads other memory, the port takes 0 there.
  NewBestBullet with primary `0xff` reads bullet -1 unless the secondary
  is `0xff` too (`0x486c7b`); the port answers the secondary. ShootTarget
  and the building shot go on with bullet -1 after "NewBestBullet failed
  to find weapon" (`0x47e157`, `0x47e4d8`); the port does not fire.
  EnemyBuildingInRange with primary `0xff` reads bullet -1 (`0x4a1bf9`);
  the port finds nothing. NewBestBullet reads armour classes 12 and up
  from the warhead record's radius bytes and a building template index of
  100 or more past the templates; the port takes 0 for both (see the
  building-shot entry below). The searches' spiral counters are bytes
  (`0x4a15ca`, `0x4a1c77`), so a range of about 4,000 pixels or more would
  never end; the port counts in `int`.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the building shot weighs its own stored
  target as a building.** The building shot hands NewBestBullet the
  building's stored target (`+0x3c` / `+0x2c`) with kind 2 whatever the
  call is about (`0x47e4b6`): a unit target is read as a building, so its
  armour is that of the building template named by the low byte of its x
  position (`+0x34`; for a unit standing on a cell centre, template 0) and
  an aircraft is never steered to an anti-air weapon. BuildingAutoTarget
  stores a newly found target only after the shot (`0x47edb2`), so that
  first shot is weighed against the previous target (none: armour 0). The
  port does the same (`src/core/combat.c`, `building_shoot`,
  `combat_building_auto_target`). A free slot answers template 0 in the
  port, where the original reads whatever the slot last held.
- **decided 2026-11-13 (decision 22): guarded — a homing bullet only
  follows a unit slot (port only).** BulletTick reads the homing target
  slot as a unit without looking at its kind (`0x4843bb`), so a slot
  reused by a building, bullet or explosion lends its bytes `+0x34`,
  `+0x38`, `+0x3c` and `+0x10` as position, height and state. The port
  reads the slot only while it holds a unit and otherwise keeps the last
  target point. Guarded: a reused slot's bytes belong to another kind of
  record (a pool-dependent read).
- **decided 2026-11-13 (decision 22): guarded — a distance-0 bullet
  (original defect, not reproduced).** ModelAddBullet takes a pool record
  and then returns `0xffff` without linking it when the distance is 0 and
  bit 8 is clear (`0x43e62f`), losing that record for good; the port
  refuses first. Guarded: the original loses a pool record for good.
- **decided 2026-11-13 (decision 22): guarded — the missing
  construction-yard template (original defect, not reproduced).** The MCV
  deploy searches past the template count without end when no yard
  template fits the house (`0x483468`); the port gives up the deploy.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the
  strike's home view without buildings or units.** `0x455e30` then answers
  the current view position, which the core does not track; the port
  starts from tile (0, 0). The map view size is the port's fixed 480 x 380
  (`World.view_width / view_height`). Accepted: the core does not depend
  on the view (ADR 0005).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — unarmed unit blocked by an enemy in route
  mode 2 or 3.** GetNextSquare moves the destination to the blocked tile
  and parks the old one before asking for state 10 (`0x47bd0a..0x47bd62`);
  SetUnitState refuses state 10 for unarmed templates, so the unit keeps
  travelling towards the enemy's tile instead of its own destination. The
  port does the same.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — concrete that reaches 255 wear stays.** A
  hit that brings a cell's wear to 255 or more stores `0xff` and returns
  before the concrete test (`0x485f60..0x485fb4`), so that slab is never
  worn away. The port does the same.
- **decided 2026-11-13 (decision 22): guarded — bounds checks the original
  lacks.** GetUnit (`0x4a12a0`, used by the attack-unit rule of
  CanUnitUseSquare) reads the pool record without checking the index, and
  DamageTiles reads the cell of a hit outside the map after its warning
  (`0x485663`). Both would read outside their tables, so the port treats
  such an index as no unit and skips the wear of an off-map hit.

## Opponent (computer side)

- **decided 2026-11-13 (decision 22): guarded — out-of-range reads of the
  original (not reproduced).** The opponent code indexes the diplomacy
  table with a side byte of 0xff (an attacker of none, `0x4062bf`,
  `0x406d21`), divides a random number by a zero or negative defend-area
  width (`0x404713`) and reads cells off the map for a reversed area. The
  port treats such a diplomacy byte as 0 and moves nobody.
- **decided 2026-11-13 by Yankı: reproduced with the rig's value — an
  unarmed unit's chase range (original defect).** DoStopStartStuff
  (`0x40620a`) sign-extends the primary weapon byte 0xff and reads the
  bullet table `0x77abc0` at index −1: the range dword is `0x77aba4`, the
  fourth MiscIcon image pointer, a heap address. The rig records it in
  every original dump since round 3 (chunk `unarmed_range`): its first
  runs held `0x027876e2`, later runs `0x02b876e2`, `0x033876e2` and, at 8
  bits, `0x0348586a` (the heap layout follows the run's set-up; another
  Wine version, another system or the 1998 Windows heap may give other
  values). The port takes `0x027876e2` as the range dword
  (`UNARMED_RANGE_DWORD`, `src/core/opponent.c`), with the original's
  32-bit arithmetic: reach `0x13c3b7`, its square wrapped to `0xa2ca4cd1`,
  so an unarmed unit (an engineer, a saboteur) with an opponent attack
  order keeps its chase at any map distance; the other recorded values
  wrap to squares just as far above any map distance and behave the same.
  `sk-base` (round 2's tick 5411, the computer's engineer) is identical
  over its 9000 ticks.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the unsigned random spread.**
  DoAttackBuildings (`0x403462`), CreateSplinterGroup (`0x40358a`) and
  GetBestBuilding (`0x40271f`) load the offset `k = R − rand % 2R` as a
  64-bit integer whose high half is zero, so a negative offset counts as
  2^32 + k: about half the attack-timer reloads wrap to an arbitrary
  32-bit value (often negative, so the next attack forms at once), about
  half the splinter groups take every eligible base unit, and a building
  with a negative roll outranks the others.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — DoStopStartStuff takes crates.** Its step 4
  (`0x406584`) probes the special cells around an idle unit with
  `0x436660`, which removes a crate without its effect and restarts a
  bloom of stage 8 to 10; the unit is then sent to the crate's cell.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — RecalculateSideToAttack counts with the
  other record's fields.** Buildings are filtered by byte `+0x08`
  (`0x4039c1`), which the port does not model (always 0), and units by bit
  6 of `+0x29` (cargo, `0x4039dd`); every side, the own one and allies
  included, scores at least 1 and draws a random number, so a side without
  hostiles may pick its own side or an ally.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — DealWithMCV raises the pending-placement
  flag** (`+0x1d49`, `0x409ad2`) of RebuildBuildings without a pending
  building.
- **kept as original — GuardBuilding passes the low byte of the target
  unit's index as the target side** (`0x404566`); no routine creates such
  a group.
- **kept as original — dead paths.** Nothing in the original writes
  stage 7 of an attack group (the only `+0x1d, 7` store, `0x487574`, is
  another record) and ActivateAI clears GuardBuildings (`0x401fbb`), so
  the stage-7 branch of MonitorGroups (`0x403fa9`, directAttackPercent
  `+0xf47`, GetEnemyBaseWaypoint `0x407600` with its unused random draw)
  and DoAttackApproachers (`0x406fe0`) never run in the retail game. The
  port has them as transcribed, so a record image that holds such values
  runs as the original would.
- **not applicable — LetAITakeOver (`0x40a0c0`).** Called only through
  `0x4578e0` from the player-left handling of network games (`0x440747`,
  `0x44505f`); the port has no network play.
- **no difference — x87 precision of the opponent's float arithmetic.**
  The random spreads (`0x401e2f`, `0x40346e`, `0x403596`), the unit and
  building choices and the sale test run at the 53-bit precision the C
  runtime sets at start-up (`_controlfp(_PC_53, _MCW_PC)`, `0x4acd4f`;
  nothing else changes the precision bits), which the port's doubles
  match (settled from the code, 2026-11-13).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — a small building on a fully concreted site
  (unverified in play).** When every slab quadrant already is concrete
  (ConcreteAlready `0x408570`) and the last quadrant is cleared in the
  placement step itself, no slab order is sent, so the finished slab stays
  in the build slot; the next pass finds the slot holding the slab instead
  of the building (`0x405f7e`), cancels it (`0x405fc3`) and gives the
  building up; GetBestBuildingToBuild then starts it again. A 2 × 2 or
  smaller building on intact concrete is therefore never rebuilt.
  ConcreteAlready is false within two cells of the right or bottom edge,
  so a site there cannot use existing concrete either (A3V1: the windtrap
  at 62,14 is never rebuilt).
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the unit choice with no living unit.** With
  a total live count of 0 every share is 0 / 0, a NaN that wins each
  comparison (`0x4025fe`), so the last icon-list candidate is built, even
  one with priority 0 once a NaN has been taken.
- **decided 2026-11-13 (decision 22): guarded — a zero random percentage
  or period (original defect, not reproduced).** `rand % 2R` with R = 0
  divides by zero in ActivateAI (`0x401e0f`, `0x401e62`),
  DoAttackBuildings (`0x40344d`), CreateSplinterGroup (`0x403577`),
  GetBestBuilding (`0x402707`) and the unit choice (`0x4025d5`, record
  byte `+0x0a`); FindRandomBuildingPosition divides by a zero box span
  (`0x407a6b`); DoRepairs, DoProtection, DoDefence and DoDefendChecks
  divide by BuildingRepairTicks, ProtectTicks, DefendTicks and the area
  period (`0x402a21`, `0x402b98`, `0x402d92`, `0x407fd2`): the game would
  crash. The port draws no number and uses the value unchanged (a factor
  of 100 % in the unit choice; no position found), and skips the routines
  with a zero period. No shipped mission has a zero value.
- **decided 2026-11-13 by Yankı: reproduced — FreePercentage's write past
  the group table (original defect).** ActivateAI (`0x4020cf`) splits that
  percentage of the guard group's strength into "group 255" with
  CreateSplinterGroup (`0x403540`): the spread's random draw and the
  release of the units (group 0xff, no group) are reproduced; the units are
  weighed with group 255's purpose byte, the next side's record `+0xe64`
  (`0x4035cf`); and the closing writes of group 255's strength, start
  strength, passes, in-use and stage (`0x403629..0x40363a`) land in the
  next side's record at `+0xe54`, `+0xe58`, `+0xe60`, `+0xe6e`, `+0xe65`,
  i.e. over that side's initial building records 138 to 140 (rebuild delay,
  template and alive byte of 138, delay byte 1 of 139, index low byte of
  140). The port writes the same bytes there, named mirrors included
  (`release_free_percentage`, `record_byte` / `set_record_byte`,
  `src/core/opponent.c`); A4V1 and H4V1 are identical in the rig (round
  3). Not reproduced, recorded: **side 7** (no next record). Its group 255
  lies at `0x4ec3e0 + 8 * 0x1db8 + 0xe48`, in the lens table
  `gLensTable_4fbd78` (BuildLensTable `0x4124b0`, 16 x 16 pairs of dwords
  `{x, y}`): the five writes would hit entry 79's y (`0x4fbff4`, the
  strength), entry 80's x (`0x4fbff8`, the start strength), entry 81's x
  (`0x4fc000`, passes 0), byte 1 of entry 81's y (`0x4fc005`, stage 0) and
  byte 2 of entry 82's y (`0x4fc00e`, in-use 1, so that y grows by
  65536), and the purpose byte read is byte 0 of entry 81's y
  (`0x4fc004`). The table is render data (the sonic bullet's lens fill
  SetLensImage `0x412570`, which would then sample 65536 rows below the
  frame buffer, an access outside it); the port keeps the table constant
  and weighs side 7's split with purpose 0. No shipped mission and no
  skirmish gives side 7 a FreePercentage (the rig's tick-0 dumps of every
  mission and skirmish: `+0xf0d` of record 7 is 0), so this never runs.
- **decided 2026-11-13 (decision 21): the port continues — 150 starting
  buildings (original behaviour, not reproduced).**
  GetInitialBuildingPositions ends the program with the fatal error "Too
  many initial buildings for %s" when its count reaches 150 (`0x405555`);
  the port keeps the 150 entries and goes on.
- **decided 2026-11-13 (decision 21): the port continues — ActivateAI's
  set-up check (not reproduced).** Outside skirmish ActivateAI ends the
  program with an error when the side's tech level or starting cash is 0
  (`0x401d6e..0x401d79`); the port activates the side.
- **decided 2026-11-13 (decision 22): guarded — a sixth defend area
  (original defect, not reproduced).** ActivateAI appends the base box
  without a bound check (`0x401fd1`): with five areas in the record the
  sixth lies in the next side's record. The port does not append it then.
- **decided 2026-11-13 (decision 22): guarded — the DefendArea scan
  without rows (original defect, not reproduced).** The scan computes
  `((ticks >> 5) + pass) % rows` and never uses it (`0x4049ee`); for a
  grown area without rows the division faults. The port does not make the
  division.
- **decided 2026-11-13 (decision 22): guarded — a raid without a side to
  attack (original defect, not reproduced).** DoSaboteur and DoFremen pass
  the result of GetBestSideToAttack to GetBestBuilding without testing it
  for 0xff (`0x40949b`, `0x409606`), which reads side 0xff past the side
  table. The port finds no building and merges the raid into the base
  group.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — "group -1" of FindGroupForDelivery.** With
  every group in use and none deploying the delivery, the 0xff result is
  sign-extended to group -1 (`0x406fa6`), the record's own bytes
  `+0x00..+0x2b`: when byte `+0x26` is 0 they are set up as a Deploying
  group (DefendArea flag, SquishInfantry, the empty-queue counter, the
  cached target side and EnablePractice change). The port does that.
- **decided 2026-11-13 (decision 22): guarded — the callers' writes to
  group 0xff (original defect, not reproduced: past the record).** After
  FindGroupForDelivery answers 0xff, its callers write to group 0xff past
  the opponent record (`0x4030fc`, `0x480954`, `0x4809a2`); the port does
  not make those writes.
- **decided 2026-11-13 (decision 22): guarded — ItemReady with an empty
  unit icon list (not reproduced).** The icon loop reads entry 0 before it
  tests the count (`0x409247`), a stale value when the list is empty; the
  port keeps no icon array and treats the class as not listed.
- **decided 2026-11-13 (decision 22): guarded — MonitorBuildings and
  reused pool records (port-only restriction).** The original marks an
  initial building dead when the pool record at its index is in state 17
  (`0x40563f`), whatever object now lives there; the port only looks at a
  building in that record, as a unit's state lies elsewhere in the record.
  Guarded: a reused record's bytes belong to another kind of object (a
  pool-dependent read).

## Mission script, outcome and world

- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the skirmish stalemate picks the winner by
  the refreshed side.** When every side left has only unarmed infantry or
  only unarmed vehicles, `0x43baf7` declares the local side the winner if
  it is the side CheckEvents refreshed in that tick ((tick & 15) >> 1),
  otherwise the loser. The port does the same (`src/core/campaign.c`,
  `decide_skirmish`).
- **decided 2026-11-13 (decision 21): the port continues — fatal paths of
  the mission script (original fatal errors, not reproduced).** An unknown
  condition type ends the program ('Unknown event type in CheckEvents()',
  `0x43b91a`), as do the event types LEAVE, PLAYSOUND, BLOXFILE,
  ATTRIBFILE and any above 20 ('Unknown event type %d', `0x43bedf`), a
  DEPLOY or REINFORCE with all ten delivery entries in use ('Too many
  deliveries', `0x43bbe8`) and a side byte of 8 or more (GetSide
  `0x4a1250`). The port answers false, does nothing or drops the delivery.
  No shipped mission reaches any of them (`mission-file.md`).
- **decided 2026-11-13 (decision 22): guarded — out-of-range reads of the
  mission script (original defects, not reproduced).** A condition slot
  outside `0 .. count - 1` reads an uninitialised stack byte (`0x43b97f`),
  and a unit count above 21 copies the bytes after the event's unit slots
  (`0x43bc86`, also past the 45 template bytes of the delivery entry). The
  port reads 0 for such a slot and copies at most 21 templates. No shipped
  mission reaches either.
- **decided 2026-11-13 (decision 22): guarded — a short compiled mission
  file (original defect, not reproduced).** LoadObjectives `0x437500`
  reads the twelve blocks without checking the counts, so a file shorter
  than 68 066 bytes leaves the rest of the globals as they were. The port
  refuses such a file; a longer one (`_TESTH.MIS`, `_TESTO.MIS`) is read
  like the original, its first 68 066 bytes only.
- **decided 2026-11-13 (decision 22): guarded — the start side of spread
  spice (original defect, not reproduced).** MapTick calls `0x436ba0` with
  three arguments; the fourth, the side the spice bullets start from, is
  whatever lies on the stack. The port starts at the local side.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the
  window during the outcome speech (port only).** After `S_MISSIONWON` /
  `S_MISSIONFAILED` the original calls UpdateSpeech, loops on it while
  speech plays, calls it again and loops again (`0x431a37..0x431a6d`,
  `0x431c38..0x431c6e`), so the voice that was speaking and the next one
  (the outcome voice) are heard out while the world stands still. The
  port reproduces the hold (decision 25): no tick, no frame drawn, no
  input read, no music buffer handed over until both waits are over. Only
  the window differs: it keeps presenting the held frame and its events
  are pumped (they stay queued for after the hold); the end of the voice
  is seen once per 16 ms pass, as the port's mixer plays it. Under the
  rig's instant speech the hold has no length, on both sides.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the random
  seed of a mission (port only).** The original seeds `rand` only in
  SetModelLatency `0x42ef10`: a campaign mission with `time()`
  (`0x42ff5d`, after LoadGraphics' 96 draws, which so come from the
  previous state), a skirmish never (`0x42ef90` skips it), so a skirmish
  goes on from the state the menus and the last game left, starting from
  the C runtime's seed 1 after the program start. The port seeds every
  mission from the clock in `world_init`, before LoadGraphics' draws.
  Accepted: the port seeds from the clock; the rig sets its own seed.
- **deferred — network game parts of the tick.** The per-tick random word
  `0x510528` (`0x43186b`), the map reveal and status refresh on a win or
  loss (`0x431aee`, `0x431cec`) and the network countdown run only in
  network games.

## Foundations: allocation, cells and side lists

- **deferred — network: GetBuilding of a side out of use.** GetBuilding
  (`0x4a1330`) returns null for a side whose in-use flag is clear
  (`0x4a1384`); in the port only a player leaving a network game clears
  it, so the test never decides anything in single-player games.
- **decided 2026-11-13 (decision 24): accepted, needed to run — frig.txt
  is not read (port only).** The pacing set-up (`0x442ae0`) reads latency
  and mask overrides from `frig.txt` in the working directory
  (`0x442b0f`); it is a developer file, not shipped, and the port does not
  look for it. Accepted: a developer file the retail game does not ship.

Found by the 2026-11-13 comparison with engine-spec-v2
(`docs/coverage-v2/foundations.md`).

- **decided 2026-11-13 (decision 22): guarded — signed cell bytes of a new
  unit's position (original defect, not reproduced).** ModelAddUnit builds
  `+0x34` / `+0x38` from the cell as a signed byte (`0x43d494`,
  `0x43d4b0`), so a cell of 128 or more (a frigate entering beyond a
  128-wide map) gets a negative pixel position. The port uses the cell as
  unsigned.
- **no difference — the power speech reference.** The previous power
  ratio `+0x245b4` that `0x4328c0` compares with is written by the
  power-bar draw (`0x40d1e4`); the port writes it at the end of the
  tick. GameLoop draws the bar (`0x430ede`) in every pass except one
  with a menu open (`0x430e15`), and a single-player pass with a page
  open runs no tick (`0x431695` -> `0x431e6a`); a pass runs at most one
  tick, after the draw. So every tick compares with the ratio of the tick
  before, as in the port. Only a network game ticks with a page open
  (deferred with network play; settled from the code, 2026-11-13).
- **decided 2026-11-13 (decision 21): the port continues — fatal paths of
  the allocators and cell helpers (original fatal errors, not
  reproduced).** ModelAddUnit off the map (`0x43d336`), with a target cell
  of 128 or more in state 8 (`0x43d77d`), in state 0x11 (`0x43d79b`), on
  an occupied cell (`0x43d7f0`) or without an infantry slot (`0x43d870`);
  the building allocator's eleventh delivery (`0x43e2d9`); bullet and
  explosion types of 64 or more (`0x43e46b`, `0x43e83a`), bad homing
  values (`0x43e553`) and an illegal firer (`0x43e68a`);
  RemoveUnitTileData on an empty cell (`0x435e71`, `0x435f36`); slot
  indexes of 1000 or more (`0x456230`, `0x456630`, `0x4568d5`); the unit
  crate with a unit group that has no template ('MyVersionOfUnit didn't
  find a unit', `0x455531`). The original ends the program; the port
  refuses, skips or uses 0 (the crate brings no unit).
- **decided 2026-11-13 (decision 22): guarded — divisions by zero of the
  allocators and the crate (original defects, not reproduced).** A bullet
  speed of 0, a capture from a side with capacity 0 and a unit crate group
  count of 0 (`0x487114`) are division faults in the original; the port
  skips the division (the crate brings no unit).

## Sound (area 11)

Compared with engine-spec-v2 on 2026-11-13; the table is
[coverage-v2/audio.md](coverage-v2/audio.md).

- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — no music in a skirmish.** PlayMusicFile
  `0x459020` refuses every request in a mission of a non-campaign game,
  and the page before a skirmish stopped the menu music, so a skirmish is
  silent unless a track is started from the sound options list
  (PlayCDTrack `0x45e610` calls PlayMusic directly), which then loops.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — silence at the end of a track.**
  UpdateMusic `0x458e70` queues the zero-padded last buffer at its full
  0x8000 bytes, so every track ends with up to 0.74 s of silence before it
  loops. PlayMusic's own three fills do not loop, so a track shorter than
  three buffers is followed by silent buffers (no shipped track is that
  short). In a campaign mission the next track starts while about three
  buffers of the old one were still queued, so their end is not heard.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the next track by side number.**
  PickMusicTrack `0x4698a0` chooses the house list by `gSideId`, not by
  the side's house.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the 64 KB speech read and the odd last
  nibble.** UpdateSpeech `0x4589e0` reads at most 64 KB of a speech file;
  DecodeIma `0x4ac5a0` takes the last nibble of a chunk with an odd sample
  count from the byte after it, a stale byte of the speech file buffer or
  of the music's 0x2000-byte chunk buffer. The port does the same.
- **decided 2026-11-13 (decision 22): guarded — the speech buffer before
  its first fill (heap-dependent read, not reproduced).** Before a speech
  file has filled it, the byte after an odd chunk is whatever the
  original's heap held (UNVERIFIED); the port's speech buffer starts
  zeroed, so the first odd ending reads 0.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — the cache gives up.** CacheSample
  `0x457fa0` drops the sound when a playing channel's slot is out of
  0..15; channel 0 streaming speech keeps slot -1 until a cached sample
  played there, so with all sixteen slots taken an effect needing a new
  slot is dropped while such speech plays. Sixteen slots used within one
  tick also drop the next new sound.
- **decided 2026-11-13 (decision 23): kept as original in the exact
  edition; Classic candidate — smaller sound quirks.** A SOUND.RS name
  given twice resolves to the last entry (`0x457a80`); PlayPositionalSound
  scales both distances by the map width (`0x458460`); PlayUnitResponse
  gives a tie to the later unit (`0x4874a0`); a speech id with neither an
  AUD nor a SOUND.RS entry stops channel 0 and plays nothing (`0x4589e0`);
  FindSampleId `0x4760c0` answers 0 for an unknown key, so such a request
  plays sample 0.
- **decided 2026-11-13 (decision 22): guarded — the first repeat-delay
  test.** PlaySpeech `0x458760` reads `+8` of the sample table entry,
  which LoadBinaryUIData never writes (`new(0xc)`); its value in practice
  is UNVERIFIED. The port starts every stamp at 0, so the first request
  always passes.
- **decided 2026-11-13 (decision 22): guarded — overruns of the sound code
  (original defects, not reproduced: out of bounds).** FillSpeechBuffer
  `0x4588e0` writes a chunk that crosses the 0x8000-byte half past it (and
  then decodes the rest of the file into the same half); FillMusicBuffer
  `0x458c00` reads a chunk longer than 0x2000 bytes past its chunk buffer;
  DecodeIma can read past its buffer. The port stops at the end of the 64
  KB / 96 KB blocks and reads 0 past a buffer. No shipped file does any of
  it.
- **decided 2026-11-13 (decision 21): the port continues — fatal paths of
  the sound code (original behaviour, not reproduced: it ends the
  program).** A missing `GAMESFX\sound.rs` ('WAVRes'), a SOUND.RS entry of
  64 KB or more ('Sample %s size %d > %d', with an uninitialised name), a
  speech priority of 2 or more ('Error with SFX priority %d'), a house of
  3 or more in PlayUnitResponse ('house >= 3') and in PickMusicTrack
  (TrackForHouse) end the original. The port plays no effects, refuses the
  sound, ignores the request, plays no response, or offers only the shared
  tracks.
- **decided 2026-11-13 (decision 24): accepted, needed to run — the Miles
  model (port only, needed to run in 2026).** Miles (MSS32.DLL) is
  replaced by the port's own mixer. Settled from MSS32.DLL on 2026-11-13:
  AIL_load_sample_buffer keeps only the pointer and length (`0x2000cab0` /
  `0x2000e9f0`: start, length, position 0, a 0-byte buffer marked done)
  and the mixer reads the bytes later, so UpdateMusic's refill of the part
  it has just handed over is what plays: a track is heard from its fourth
  0x8000-byte part on (about 2.2 s in), and the port now does the same.
  Still modelled, not taken from the DLL: a channel plays while its WAV or
  stream has samples, the two stream buffers are named in turn once
  played, `AIL_init_sample` leaves the pan at the centre, and a WAV plays
  at its own rate (the 22050 stored by SetChannelParams is not applied).
- **decided 2026-11-13 (decision 24): accepted, needed to run — the music
  of a loaded game (port only).** The saved-game reader plays the saved
  `gCurrentTrack` (`0x429e34..0x429e6b`); the port's save format (ADR
  0002) does not hold it, so the track current at the load plays.
- **N/A — the CD gate and the wave device.** PlayMusicFile's CD test
  (`g_7908c0`, `g_7908c4`, the CD probe `0x413270`, CheckForCD) and the
  constructor's wave-out device (with its no-device quirk) have no
  counterpart; the port finds the music directory itself and SDL opens
  the device.

## Data loaders (area 12)

Compared with engine-spec-v2 on 2026-11-13; the table is
[coverage-v2/data-loaders.md](coverage-v2/data-loaders.md).

- **decided 2026-11-13 (decision 24): accepted, needed to run — no
  resource.cfg (port only).** LoadResourcePaths `0x413340` reads the data,
  movie, music, missions and maps prefixes from `resource.cfg`; the port
  takes them from its options and the environment and looks in candidate
  directories (`src/main.c`), and opens files ignoring case. The CD gate
  of ResFopen `0x4134c0` has no counterpart.
- **decided 2026-11-13 (decision 21): the port continues — fatal paths of
  the data loaders (original behaviour, not reproduced: it ends the
  program).** A missing table, a .MAP wider or higher than 128, a bad
  stream flag or palette record end the original (Error_412d70 /
  FileError_412f10). The port refuses the load and reports the file.
- **decided 2026-11-13 (decision 22): guarded — size checks (port only).**
  The port refuses a table whose size differs from the shipped one
  (Templates.bin 133 140, VARS 80, TECHPOS 500, TILEDATA 4000, BUILEXP
  3300, ARMOUR 2702, SPEED 384, COLOURS 256, CIRCLES 680, TILEATR 6400
  bytes, a .MAP of `4 + w * h * 4` bytes, a width or height of 0). The
  original reads its blocks with no check, leaving the rest of a short
  table as it was. Guarded: a short table would leave heap contents in the
  original; the shipped tables all have the checked sizes.
- **decided 2026-11-13 (decision 24): accepted, needed to run — one load
  per program run (port only).** The original reads Templates.bin, the bin
  tables, DATA.R* and Techpos at every mission start and frees them at the
  end; the port reads them once. The values are the same (the files do not
  change and the port never writes the tables); LoadGraphics' 96 random
  draws are still made at every mission start (`world_init`). Accepted as
  part of the port's loading model.
- **decided 2026-11-13 (decision 22): guarded — stream details that the
  shipped files do not reach (stale or out-of-room reads and writes, not
  reproduced).** The shared palette `gLastPalette_78e0ac` of
  SetTImageToResource `0x449630` carries over from one stream to the next
  in the original (cleared only by the DATA loader); the port starts each
  stream without one (no shipped stream begins with a flag-2 image).
  `src/data/ui_resource.c` gives a flag-2 image no palette (the UI files
  use flag 1 only). The port's tables stop at their room where
  LoadDataImages `0x4497b0` writes on (no shipped count exceeds a room).
- **decided 2026-11-13 (decision 24): accepted, needed to run — the
  interface resource's language (port only).** The interface resource is
  always `UI_ENG.R*`; the original builds `ui_<language>.r*` from the text
  id `language`, which is "ENG" in the shipped `text.uib`, so the same
  file is read.
- **decided 2026-11-13 (decision 22): guarded — short BMP colour tables
  (original defect, not reproduced).** GetPaletteFromBMP `0x4169d0` copies
  only `count` quads and leaves the rest of the caller's 256-quad buffer
  as the stack held it, so an index past the table takes an uninitialised
  colour; the port reads the bytes after the table. No shipped image does
  it: all 15 shipped BMPs with a short table use only indexes inside it
  (checked 2026-11-13, the highest `score table.bmp` 1 of 254, `error.bmp`
  216 of 217).
- **decided 2026-11-13 (decision 24): removed from the exact edition;
  Classic candidate — other image files (port only).** `ui_image.c`
  decoded 24-bit and colour-mapped TGA files and honoured the TGA top-down
  bit and a negative BMP height; the original reads 16-bit TGA pixels
  right after the 18-byte header, bottom-up, and handles neither flag
  (LoadTGA `0x416780`, LoadBMP `0x416d00`). Removed in 987c6e2: the port
  reads TGA and BMP pictures as the original does and refuses a top-down
  BMP. No shipped picture used any of it.
- **decided 2026-11-13 (decision 21): the port continues — 'Pixel Depth %d
  not supported' (original fatal error, not reproduced).** A TGA of
  another depth than 16 ends the original (only `Regions/O7TEST.TGA`,
  24-bit, which no page names); the port refuses the picture and goes on.

## Movies (area 13)

Compared with engine-spec-v2 on 2026-11-13; the table is
[coverage-v2/movies.md](coverage-v2/movies.md).

- **decided 2026-11-13 (decision 24): accepted, needed to run — the film's
  file walk (port only).** VqaOpen `0x4a3750` reads LINF, CINF and FINF
  and requires a 42-byte VQHD; the port walks the frames in file order and
  takes a codebook read in a frame as that frame's codebook. Every shipped
  film keeps its frames in file order and reads a codebook exactly in its
  LIND frames, so the pictures are the same (all 43 films checked against
  `tools/decode_vqa.py`). The port also accepts CBF0, VPTZ and VPRR
  sub-chunks and skips unknown ones where ReadContainer `0x4a62c0` fails
  the frame (none ship). Accepted: the port has its own film player; CBF0
  and VPTZ are original sub-chunk ids too (engine-spec-v2
  13-movies/load-frame.md).
- **decided 2026-11-13 (decision 22): guarded — the open-ended
  codebooks.** No shipped CBFZ ends with the end code; Decompress
  `0x4ac9d4` reads on past the chunk until the codebook buffer is full.
  The port stops at the chunk end; the entries the original builds from
  the bytes after the chunk are never drawn. Where the original stops at
  its output limit the port refuses the stream (its buffers are larger
  than any shipped codebook or pointer stream).
- **decided 2026-11-13 (decision 24): accepted, needed to run — the sound
  clock (port only, needed to run in 2026).** The port's movie clock
  counts the samples handed to SDL minus those still in SDL's queue; the
  device's own buffer is counted as played, so a picture can come up to
  one device buffer before its sound (the original counted the DirectSound
  play position, which SDL 3 does not expose). The port reads one frame
  ahead, as LoadFrame does, so about one frame of sound is queued ahead of
  the picture.
- **N/A — the movie platform code.** The DirectDraw display mode and
  surfaces, the DirectSound driver with its multimedia timer and 64 KB
  ring, the file object, the buffer rings and the 5-6-5 colour table have
  no counterpart; their defects (`13-movies/overview.md`) do not arise.

## Platform

- **deferred — Windows on a real machine.** The MinGW-w64 build (SDL3
  linked statically, only system DLLs imported) runs under Wine Staging
  11.21 on macOS (2026-11-13): all 36 test programs pass with the shipped
  data (`DUNE2000_DATA`, `DUNE2000_MISSIONS`) and the five
  `--self-test-skirmish` runs reach a running skirmish. That run found and
  fixed a folder lookup that failed on Windows (`file_find_nocase`), a
  read of freed memory in the skirmish self-test and build errors only
  GCC reports. A real Windows machine and CI's windows-latest job (MSVC)
  wait for the next push, which needs the owner's word.

## Earlier substitutions recorded as ADRs

These were decided before the rule above and are listed so the owner can
review them: [ADR 0002](adr/0002-index-linked-object-pool.md) (the port's own saved
game format, decided 2026-11-13 (decision 24): accepted, needed to run, as it writes
the `World` image; original `.SAV` files cannot be read, the files
depend on `sizeof(World)` and the platform, and the post-load steps of
LoadGame `0x4299c0` — win and loss cleared, `0x437390`, the full reveal
`0x487730`, the shown power `0xffff` — are not run),
[ADR 0004](adr/0004-menu-engine-deviations.md) (menu engine
substitutions). [ADR 0003](adr/0003-route-finder-from-description.md)
(route finder rebuilt from the description) is superseded by
[ADR 0006](adr/0006-route-finder-from-the-binary.md).
