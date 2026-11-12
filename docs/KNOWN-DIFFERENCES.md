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

The full coverage audit of 2026-11-12 (every original function classified
as exact, partial, described, missing or not needed, with ranked findings)
lives in [coverage/](coverage/README.md); its findings are the open backlog
alongside the entries below.

Status words: **open** (original behaviour still to implement),
**deferred** (waits for a larger feature, e.g. network play),
**unverified** (needs checking), **awaiting decision** (an original defect
or a port-only behaviour; the owner decides whether it stays),
**decided** (with the date and the decision).

## Interface and input

- **open — build and starport icons act on the press.** In the original
  a left click on a sidebar icon acts on the release (`0x42c807`, after a
  drag test) with strict bounds (`501 < x < 623`, `184 < y < 372`); the
  upgrade page does so (`interface_upgrade_slot_at`), the build and
  starport pages still use `interface_icon_at` on the press.
- **open — every right click ends the cursor mode and a drag first.**
  `0x42c08d` clears the cursor mode and the drag before the page's own
  right-click path; the upgrade page follows it, the build page's path
  (`0x42e1e1..`) and the starport page's (`0x42c0aa..`) are still the
  port's "cursor mode, else clear the selection".
- **open — "READY" and "HOLD" on the build page.** `0x40e989` and
  `0x40e9e1` draw `GetTextString("Hold")` / `("Ready")`, which the
  shipped text.uib gives as "HOLD" and "READY"; the build page draws the
  keys themselves in mixed case (FONT.BIN maps lower case to its own
  glyphs). The upgrade page draws the text.
- **open — the starport page's two buttons.** ORDER (`0x42c528`) goes
  back to the build page and orders (with S_PORTORDER) only when units
  are picked; CANCEL (`0x42c5b6`) says S_CANCELLED only when units are
  picked. The port's ORDER stays on the page and CANCEL always speaks.
- **open — the sidebar state in saved games.** The original's save holds
  the button states (`0x429789`) and the page variables (`0x50efa0`, 0x54
  bytes); the port's save holds the world only, so a loaded game starts
  on the build page with the tabs of the next tab update.
- **awaiting decision — the upgrade page's blink counter restarts with
  each mission (port only).** `0x50b7cc` is a global that keeps its
  phase across missions; the port keeps it in the interface, which each
  mission starts afresh.

- **open — the cursor and click hit test.** The cursor routine and the
  map clicks follow `0x42b3ae..0x42bc13` and `0x42d120..0x42d8fb` branch
  by branch, but the original finds the unit under the pointer with
  `0x4a1e70` (by map pixel and cell occupancy) and the building by its
  solid cells (`0x4a2240`); the port's `interface_object_at` tests unit
  pictures by their selection box, so near a tile edge it can pick a
  different unit. Buildings already use the cell.
- **kept as original (original defect), awaiting decision — aircraft
  flash.** The target flash of units and buildings runs down only for
  records of the display list (`0x411d41`, `0x411d4f`); aircraft and
  carried units are never listed, so a flash set on them never ends.
- **awaiting decision — move marker stray write (original defect, not
  reproduced: it writes past the marker records).** With all ten markers
  busy, `0x43e780` reuses the furthest one but clears the delay of the
  slot after the last record (`0x43e7ea` writes `0x50f0ac`, the 16-bit
  red of the health line, and `0x50f0ae`), so from then on health lines
  below a third would be black in 16-bit mode. The port keeps the reused
  record's delay, as the original does, and leaves the stray write out.
- **kept as original (original defect), awaiting decision — production
  clock rows.** `UpdateIconImage` (`0x40dba0`) never reaches the top row
  of an icon nor the rows below `cy + cy - 2`; the icon of the record in
  production keeps them grey even when ready.
- **kept as original (original defect), awaiting decision — long message
  lines.** The loop of `0x40cf30` that should shorten lines wider than the
  view never runs (inverted test, `0x40cfc3`); long lines are kept whole.
- **unverified — the message line colours.** The timer and the message
  lines use font slot 1 (the colour font of "Ready") with the palette
  handle `FontCol` built by `0x415810`; the port draws them with the
  colour font's white row. `0x415810` was not followed.
- **deferred — message lines under the chat pages.** The lines start 20
  pixels lower while `PAGE_INGAME` or `GAMEMESSAGE` is open
  (`0x40ce8d`); only network chat opens them.
- **open — the other sidebar buttons act on release.** The original acts
  on every sidebar button when the left button goes down (the
  `0x7941b4` chain `0x42c19d..0x42c742`); the button shows its down
  picture (state 2 of `0x50ee4c`, set by `0x42af20`) until the left or
  right button comes up (`0x42c7f0`, `0x42c180`), and `0x42af20` hits a
  button only on a non-zero pixel of its picture. The port does this for
  the map toggle only; the other buttons still act on a release over the
  button, hit their whole rectangle, and Repair / Sell stay drawn down
  while their mode is on, which the original never does.
- **open — radar clicks.** With units selected the original orders them
  to the radar cell when the left button comes up over the radar
  (`0x42cb6b..0x42cc35`, `0x440df0`); with none it moves the view while
  the left button is held over the radar (`0x42bf18..0x42c06f`). The port
  does either once, on the press. Both are refused while the score panel
  of the map toggle is shown, as in the original.
- **open — unmodelled variables of the saved interface block.** A saved
  game keeps the interface block `0x50efa0..0x50eff3` (`0x42977c`, read
  back at `0x429bab`); the port saves its counterpart of every variable it
  models (`SavedInterface`, `src/core/save_game.h`). Not modelled: the
  sidebar page drawn last frame `0x50efa4` (copied from `0x50efa0` at
  `0x431032`, tested at `0x430f82` / `0x430fd6` to choose a full sidebar
  redraw, cleared by the load at `0x429bb8`); the port draws the whole
  sidebar every frame. `0x50efcc..0x50efeb` (32 bytes) have no instruction
  referring to them in `text.asm`; the port has nothing to keep for them.
- **open — 16-bit radar colours.** `SetPixelOnRadar16` (`0x44b190`) and
  the unit dots of `0x40d800` use exact 16-bit constants (`0x432b97..`,
  side colours `0x78e058`); the port shows the 8-bit entries through the
  palette. The view frame and the worm dots are exact.
- **open — explosion tints.** Explosion draw flags `0x40` / `0x80` (red /
  green tints `0x41b910` / `0x41bdb0`) are drawn plain; whether any
  explosion or code path sets them was not checked.
- **open — text details.** `GL_DrawString` (`0x415eb0`) first-character
  and spacing fields and the tooltip's 16-bit text colours (`0x40b3d0`)
  were not compared.
- **unverified — sell-mode capture cheat.** In single player without the
  debug flag, sell mode on an enemy building captures it (`0x4565f0`,
  spec 7.2.3, mode 3). Check whether the port has it; if added, keep it
  single player only.
- **deferred — network keys.** F1..F5 message one player, F6 everyone,
  F7 / F8 paging (internet games), A alliance (`0x42d94a`,
  `0x42de8e..0x42e10e`); in multiplayer Escape after the end opens
  `ABORT_VM`. Waits for network play.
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
- **awaiting decision — sorted music folder (port only).** The random
  next track of a campaign game (`0x4698a0`) indexes the accepted `.aud`
  files in FindFirstFile order; the port sorts them by name, which is
  that order on the CD and on NTFS, as for the jukebox list.
- **awaiting decision — a music folder with only the current track
  (original defect, not reproduced: it hangs).** `0x4698a0` draws again
  while the pick is the track that ended (`0x469a5e`); with no other
  accepted track it loops forever. The port keeps the track playing.
- **awaiting decision — the mixer's pan and gain law (port only).** Miles
  mixes the six sample channels and the music; its pan law is not in
  the binary. The port scales every channel and the music by volume / 127
  and splits it linearly by pan (`src/audio/audio.c`), so the relative
  levels follow the original's volumes (speech `gSFXVolume` or 100,
  effects 50 / 35 .. 5 scaled by `gSFXVolume`, music `gCDVolume` or 100).

## Menus: pages, score and start-up

- **kept as original (original defect), awaiting decision — pages opened
  from a page over the game are lost.** A `QuitAndJumpToMenu` run by a
  page over the running game (the in-game Abort's `ABORT_MP_GAME`, the
  skirmish `REPLAY_MISSION` page's No) builds its stack at once, and the
  `GameLoop` epilogue then closes every page and shows `ABORTING`
  (`0x432219..0x432261`); with no navigation pending the menu loop starts
  over with the start-up film page `MVE_INTRO3` (`0x42a5e3`). So an
  aborted mission plays `mve_fast` before the main menu, and a lost
  skirmish answered with No never shows its score. Reproduced
  (`src/main.c` `leave_game`, `enter_menu_loop`).
- **no difference — a button's box is its picture's size.** The script's
  `w h` of a picture button is replaced in the CButton constructor by the
  up picture's size and then the down picture's (`0x46d62e..0x46d637`,
  `0x46d6cd..0x46d6d6`; CToggleButton `0x46df7c`, `0x46e01b`), so the
  in-game "Briefing" (70 x 20 in `InGame.uil`) is 140 pixels wide and the
  skirmish buttons (90 x 15) take the 70 x 22 `rBut4` box; the text is
  centred in that box and it is the hit area. An earlier entry here said
  the original kept the script's box; that was wrong (2026-11-13).
- **kept as original (original defect) — the practice score's rows.**
  The table counts the shown records (the player and every computer
  player) but lists record indexes `0..n-1` (`0x426061..0x426571`),
  whichever sides were counted. Reproduced; the shipped skirmish set-up
  always uses the first sides.
- **no difference — the practice score's totals.** `0x425f21..0x426043`
  computes per-player totals with a 20 % survival bonus that nothing
  shows or saves; the port leaves them out. They divide by
  `players − 1`, which would fault with a single counted player.
- **awaiting decision — finishing the score count holds the frame
  (original defect, not reproduced).** Escape or Tab finishes the count
  through `0x427c70`, which calls the count until it ends; inside a
  phase pause that loop busy-waits up to two seconds per remaining phase
  (`0x427cf2`). The port finishes at once.
- **awaiting decision — enemy bars after the last mission (original
  defect, not reproduced).** `CreateScore` (`0x42597d`) takes the enemy
  from the campaign record of the player's house and `gMissionNumber`,
  which the win of mission 9 has set to 10: the next house's first
  record, and for Ordos one record past the 30-record table. The port
  reads the record when it exists and loads no enemy bars otherwise.
- **unverified — the practice score's house icons.** The icon comes
  from `0x8c9198`, which the skirmish set-up (`0x43231f`) fills only for
  the player; the computer players would show `mp_at`. The port shows
  each side's house.
- **unverified — the pressed button's text.** `CButton::Draw` moves the
  text of a pressed picture down a pixel unless byte `+0x774` is set and
  both picture names are equal (`0x46dc86`); the meaning of `+0x774` was
  not traced, the port compares the pictures only.
- **open — saved-game restart points.** `UISaveGame` outside the game
  writes a header-only save (`0x45d386`); `GetGameSaves` (`0x45db60`)
  lists them in the default colour and `UILoadGame` (`0x45d8b0`) restores
  their mission and jumps to the globe. The port lists every slot as a
  full save.
- **open — film playback details.** The VQA player waits while the
  window is inactive (`0x489f4b`) and draws through the stretch blit
  `0x442610` / `0x4483b0`; the port keeps playing and scales in SDL.
  Which keys skip a film besides Escape (`0x79403b`) was not traced; the
  port also takes Enter and a click (port-only, awaiting decision).
- **open — menu music.** The per-frame track rotation `0x469870` in the
  menus and the game's `rand` for the next track (`0x4698a0`) belong to
  the in-game interface and audio work.
- **open — `SetLanguageTo` and the `aiBar` limit.** `0x468f50` is parsed
  but ignored (retail never shows the `LANGUAGE` page); the list-box draw
  limits the skirmish `aiBar` by the selected map (`0x472c33`,
  unverified).
- **awaiting decision — the frame pacing (port only).** The original's
  loops are paced by `Flip(DDFLIP_WAIT)`; the port runs a fixed 60 frames
  per second, which the tick schedule, the score count (one point per
  frame) and the transitions follow.
- **awaiting decision — where dune2000.cfg lives (port only).** The
  original keeps it in the working directory; the port does the same
  unless it runs from the macOS bundle, where it uses the per-user
  directory next to `GameSave`.

## Menus: map-selection screen

- **awaiting decision — a reveal with no revealable region (original
  defect, not reproduced: it reads outside the region arrays).** When
  `0x4147d0` finds nothing at the end of the map fade (`0x414b16`), the
  original starts the region stage with a stale rectangle (`0x50c548`) and
  at the end copies "region 0", i.e. index -1 of `0x50c4b8` and of the
  table (`0x50c4b4`, `0x4bb36c`, `0x414d57`). The port ends the reveal at
  once. No record of the shipped `campaign.uib` reaches this (all 27
  checked).
- **awaiting decision — the speech waits hold the frame.** `0x4147d0`
  busy-waits for the playing speech (`0x414879`, `0x41495f`, `0x414a3f`,
  `0x414a00`), freezing the program. The port keeps the screen, the
  counter and the input state unchanged for those frames instead, so the
  window stays responsive; what is shown and heard is the same.
- **unverified — widgets during the reveal.** The map fade covers the
  whole screen surface (`0x414dd5`) and widgets are redrawn only when
  dirty, so the port hides the title and buttons for the whole reveal and
  brings them back with the markers' full redraw (`0x414597`). The menu
  loop also forces a full redraw of the upper pages when a lower page drew
  something, or when `0x510414` is set and `0x4d9ce8 == 2` (`0x45a83b..
  0x45a855`); then the original would show the widgets again part way
  through the region stage. Not modelled.
- **open — the input gate elsewhere.** `0x459610` / `0x459640` now
  follow the globe's reveal, page transitions (`0x41e582`, `0x41f58c`,
  `0x45a9e0`), film jumps (`0x45bb3e`, `0x45c1f5`) and their end
  (`0x475cc4`), and the credits page (`0x425389`, `0x424685`,
  `0x425621`). Still missing: the mouse handlers accepting events
  regardless when `0x4d9ce8 == 2` (`0x41f997`, `0x41f757`, `0x41fc3e`)
  and the `GAMEMESSAGE` / `PAGE_INGAME` gate of `0x42471f` (network
  pages).
- **unverified — keys during the reveal.** Only mouse events are gated by
  `0x459640`; whether a key can close the globe page mid-reveal was not
  checked. The original's reveal counter `0x50c568` is not reset by
  `CreateGlobe`, so an interrupted reveal would carry its counter into
  the next visit; the port starts every visit at 0.
- **unverified — region hit test edges.** The original tests `PtInRegion`
  on `CreatePolygonRgn(..., ALTERNATE)` (`0x415030`, `0x415140`), which
  leaves out the right and bottom edge pixels by GDI's rules; the port
  uses an even-odd ray cast on the same polygons, which can differ on
  edge pixels.
- **open — one cursor frame counter.** The original steps the cursor
  frame from one counter for the game and the menus (`0x50b7c4`,
  `0x40b388`); the port counts the menus' calls separately, so the
  phase of the cursor animation can differ by a frame or two when the
  menus open over a game.

## Map set-up

- **decided 2026-11-06: keep as original for now — duplicate sandworms
  in skirmish (original defect, reproduced).** The skirmish set-up adds the map's sandworms after each
  player's units while a worm count, kept across the players, stays within
  the worms option (`0x4530b4`). With more worms allowed than the map
  holds, the next player's pass adds the first worms again on the same
  cells. The port does the same.
- **no difference — concrete markers.** Map special values 60..62 would
  place side-7 concrete slabs of 2 x 2, 3 x 3 and 4 x 4
  (`0x4529c2..0x4529f8`), but the mission start first looks the special
  value up in `TILEDATA.BIN` and skips the cell when the entry is -1
  (`0x4529ae..0x4529b8`); the shipped `TILEDATA.BIN` has -1 at 60..62, so
  retail never lays them. The port skips them the same way.

## Production, palace items and survivors

- **kept as original (original defect), awaiting decision — FR NON
  STEALTH has no factory.** `0x42ab00` maps the unit's factory type id
  (`+0x28`) through the special ids `0x6cec19..0x6cec24` to primary slots
  (`0x42ab29..0x42ac56`); any other type id only warns ("Unit expects to
  arrive from unknown building type", `0x42ac44`) and finds no factory.
  FR NON STEALTH (template 22) has factory type 5, the Fremen barracks,
  which no special id names, so it can never be built: a queued record
  is dropped without refund and the opponent never queues it. The port
  does the same (`src/core/production.c`, `primary_factory_for`).
- **kept as original (original defect), awaiting decision — second
  survivors after a sale.** The death countdown spawns survivors at 25
  unless the building is removed silently (`0x483f96`: only flag
  `0x10000` is tested); it does not test `0x80000`, so a building
  destroyed during its sell animation, after the sale already let its
  survivors out (`0x483c61`), gets a second batch. The port does the same
  (`src/core/building.c`, `state_dying`); the end of the sale leaves the
  running death countdown alone there too (`0x432fb0`).
- **kept as original (original defect), awaiting decision — the starport
  order total is never cleared by a purchase.** `0x43eb70` books the
  picks into a frigate delivery but leaves `+0x24540`; the refund
  `0x4579e0` (purchase without a starport, the last starport lost) pays
  that total, so money of delivered purchases comes back. The port does
  the same (`src/core/production.c`, `production_starport_refund`).
- **awaiting decision — divisions by zero of the economy (original
  defects, not reproduced).** A TIMER `%` condition with timer 0
  (`0x43b877`), a starport price variation of 0 (`0x456d63`), a building
  activity rate of 0 (`0x483b6d`), a smoke period of 0 (`0x483ddc`) and
  the capture of a storage building from a side with capacity 0
  (`0x4567b2`) divide by zero in the original. The port answers false,
  keeps the plain price, uses rate / period 1 and moves no spice. No
  shipped value reaches them.
- **open — LOWMONEY intervals.** ProductionTick's LOWMONEY uses a voice
  interval of 2000 ticks (`0x42ecc1`); the refused starport pick
  (`0x43eab9`), the upgrade pick (`0x43ee19`), the building pick
  (`0x43da97`) and the unit pick (`0x43d08b`) queue it as
  `0x458760(id, 1, 0, 0)`, without an interval. The starport and upgrade
  picks do so in the port; its building and unit picks still use 2000.
- **open — the rest of the production audit.** Held unit slot keeps the
  factory animating and a complete held unit spawns (`0x42e820`,
  `0x42eef6`); a unit slot is cleared even when ModelAddUnit fails
  (`0x42edbf`); order 39 runs past slot 10 (`0x43cf80`); the building
  cancel refund reads the record's own template (`0x43dbc6`); the extra
  high-tech factory count is one-way (`0x42a950`); palace items
  are charged in icon order (`0x42e550`); starport offers are in template
  order (`0x4576c0`); ReachedUnitLimit
  is not shown (`0x43e3de`). Details in
  [coverage/buildings-economy.md](coverage/buildings-economy.md).
- **open — MCV deploy (`0x48346a..0x483587`, `0x42b130`).** The deployed
  yard's hit points are `(float)(hp / max) x template hp`; the port
  multiplies the concrete-adjusted value and writes `0x600000` into the
  building's flags (that `or` is on the MCV's flags). An MCV on map row 1
  cannot deploy in the original.
- **awaiting decision — Death Hand with accuracy 0 (original defect, not
  reproduced).** With `DeathHandAccuracy` 0 the original divides by zero
  (`div` at `0x440522`) and the game crashes; a crash cannot be kept as
  original, so the port leaves the target unchanged
  (`src/core/orders.c`, `death_hand_target`). The shipped value is 3.
- **awaiting decision — unit added outside the map (original defect, not
  reproduced).** `ModelAddUnit` only warns ("Unit added at %d %d, outside
  map area", `0x43d336`) and goes on, reading and writing a cell outside
  the map array; out-of-bounds memory cannot be kept as original, so the
  port refuses a ground unit off the map (`src/core/unit.c`,
  `unit_spawn`).
- **kept as original (original defect), awaiting decision — the refund of
  a cancelled upgrade reads the wrong level.** The upgrade page's right
  click sends order 46 with the slot's template index (`0x42e1a4`), and
  `0x43eee2` reads `upgrade_level[]` with that index as if it were the
  type id, so the refund is priced at the level after another type's
  level. With the shipped templates the Atreides barracks (template 13)
  reads the light factory's level and the Ordos barracks (template 15)
  the heavy factory's: once that factory was upgraded the barracks
  upgrade comes back at `cost[2]` = 0 (`src/core/production.c`,
  `production_cancel_upgrade`).
- **awaiting decision — more than eight upgradable building types
  (original defect, not reproduced: memory corruption).** `0x45782c`
  only logs "Invalid data for upgrade" and keeps writing upgrade slots
  past the eighth (`+0x262c8`). The port stops at eight; the shipped
  templates list five (yard, barracks, Atreides high-tech factory, light
  and heavy factory).

## Units and transport

- **awaiting decision — stray frame under an empty carryall (original
  defect, not reproduced).** After a delivery
  the original keeps flag `0x20000000` and reads `units[0] = 0xfe`, which
  most likely draws a light-infantry frame under the climbing and leaving
  carryall (`0x411f71`). Not confirmed at runtime.
- **awaiting decision — lost delivery after a failed carrier spawn
  (original defect, not reproduced).** The original leaves the delivery
  marked launched, so it never arrives, and skips the remaining slots of
  that pass (`je 0x4572f2`); the port retries. The frigate path loses
  its delivery the same way when `0x43d2e0` fails (`0x4571db ->
  0x457274`) but goes on with the later slots.

## Movement and combat

- **kept as original (original defect), awaiting decision — units
  shuttling between two tiles.** `GetNextSquare` stores at most twelve
  waypoints and plans again from where they end (`0x47c031`). Behind a
  long obstacle the edge followers of `FindPath` (`0x4468f0`) can send a
  unit round one side from tile P and round the other side from tile Q,
  each route passing the other tile within twelve steps, so the unit
  walks P, Q, P, ... for ever (seen in O7V1 between (18,51) and (16,60)
  for infantry heading to (43,59)). The port does the same.
- **kept as original (original defect), awaiting decision — a
  "complete" route of no nodes.** When a follower fails ("Problem with
  routefind", `0x4476c4`) the walk still resumes from the sub-target; if
  that is the destination FindPath reports a complete route
  (`0x447ce7`) although no node reaches it, possibly with length 0. The
  callers then read stale nodes of the static lists: `GetNextSquare`
  takes node 0 as the next tile (`0x47bf43`) or stores twelve nodes
  (`min(len - 1, 12)` without sign, `0x47bbfe`). The port keeps the
  static lists and does the same.
- **kept as original, awaiting decision — FindPath's distance after no
  progress.** When neither list gets closer, the route ends at the node
  closest to the last node reached and `remaining` is measured to that
  node, not to the destination (`0x447d41`). No caller reads it.
- **awaiting decision — FindPath from a tile to itself (original defect,
  not reproduced).** The Bresenham set-up then steps diagonally away and
  never meets the destination, so the pre-pass and the walk would loop
  for ever (`0x446ea0`, `0x4470e2`). Every caller tests this case first;
  the port returns an empty route.
- **awaiting decision — list spans without a check (original defect,
  not reproduced).** FindPath subtracts a list's start index from its
  count and from a node index without checking (`0x4476e0`,
  `0x447b63`); a start past the end would copy gigabytes with
  `rep movsd`. Never seen; the port treats such a span as empty. Some
  appends also write one node past the 1000th before the limit test
  (`0x446cda`, `0x44717c`); the port's lists have spare room for them.
- **awaiting decision — no free infantry slot (original defect, not
  reproduced).** When a soldier reserves a cell with all five slots
  taken (possible only through a state rule of `CanUnitUseSquare`),
  `MoveUnit` keeps shifting its mask into the vehicle and building bits
  and indexes its slot offset table with a negative slot
  (`0x47c8d4..0x47c900`, "Can't find a free slot for a soldier"); the
  port takes slot 0.
- **awaiting decision — zero speed and class 4 (original defect, not
  reproduced).** `MoveUnit` divides by the speed without a check
  (`0x47ca6b`; GetSpeed only warns "theSpeed == 0"), and GetSpeed reads
  past its SPEED.BIN row for a movement class of 4 or more after a
  warning (`0x48769c`). No template has either; the port counts no steps
  and uses class 0.
- **open — the MoveUnitSimple step (`0x47dc91..0x47de66`).** Its axis
  test compares the pixel with `(dest -+ step / 2) >> 16` (arithmetic
  shift, template speed), the port compares 16.16 values, and the port
  still snaps the position onto the destination when the count runs
  out. Not re-verified with this round's MoveUnit work. The coverage
  audit adds (D9): the infantry branch is chosen by the infantry flag
  (`0x47d95c` reads the overwritten argument slot), so soldiers use the
  slot offsets of `0x4d4090` and divide by their current step `+0x00`
  even without a reservation (state 23 walks onto a slot, the port to
  the centre); vehicles divide by the template speed with no clamp (0
  steps underflow to 255 at `0x47dd68`, the port clamps 1..100 / 1..255);
  the tile is handed over only when `--steps < half` (never for a
  one-step move), the port also at 0 steps.
- **open — weapon choice and firing details (coverage A).** ShootTarget
  (`0x47df4f`) returns without turning or firing when the unit's pixel
  equals the target's, and passes NewBestBullet `(int)sqrt(d²)²` with
  16-bit masks (`0x47e0f5`); with primary `0xff` it only warns and goes
  on. NewBestBullet with equal ranges out of range returns the primary
  (`0x486e07`), the port the secondary. The port leaves these as they
  were.
- **open — AttackUnit / AttackBuilding ranges (coverage A9, A10).**
  AttackUnit tests the ground range (`air = 0`, `0x47eef1`) and treats a
  target whose next tile is off the map as gone; AttackBuilding and
  CanUnitAttackBuilding (`0x47f670`, `0x47f830`) measure the nearest cell
  by squared distance from the unit's pixel tile. The port uses the air
  flag and Manhattan distance from `tile_x / tile_y`. GuardFire already
  follows the binary (`combat_nearest_building_cell` is ported).
- **open — harvester details (coverage D).** State 12 sets the radar
  pixel only for level 1 (`0x4817c0`) and finds the occupant of the
  thicker cell with UnitOnTile; state 13 pushes the one unit UnitOnTile
  names at the dock (`0x481bd0`); state 16 without spice uses `0x486510`
  (3 x 3 free drive-on cell, last match). The port's harvester keeps its
  own versions. `movement_unit_on_tile` (blocker tests of states 8 / 9 /
  scatter) is not yet switched to the ported `combat_unit_on_tile`.
- **unverified — trig tables at facings 16 and 24 (coverage T1).** If
  the table builder `0x432e70` multiplied the extended `fcos` / `fsin`
  results in 64-bit precision, `cos[16][r]` and `sin[24][r]` would be
  `-2048 r + 1`. Under the MSVC start-up control word (53-bit precision
  for `fmul`) the product rounds to `-2048 r`, as in the port. Dump
  `0x6e2380` / `0x6fd5d8` from a running original before changing it.
- **kept as original (original defect), awaiting decision — a soldier
  crushed by itself.** The crush check (`0x487c90`) scans every unit of
  the cell's occupant side, the soldier included, so a soldier standing
  on a cell whose bit 3 is held by its own side dies at distance 0.
- **kept as original (original defect), awaiting decision — carriers
  leaving west or north cross the map.** FlyToTarget zero-extends the
  destination bytes (`0x47d3cf`); the exit tile -4 of `0x486930` is
  stored as 252, so such a carrier flies east or south over the whole
  map before it passes width + 4 / height + 4. Reasoned from the code;
  a runtime look at a carryall delivered near the west edge is advised.
- **kept as original (original defect), awaiting decision — a fed worm
  stays fed.** The meal count `+0x29` is never reset (`0x48334d`), so
  once it reaches SandwormAppetite the worm sleeps whenever it sees a
  vehicle; after waking it keeps flag 4 (no sand, no worm sign) until
  its next arrival.
- **kept as original (original defect), awaiting decision — landing
  explosions at height 0.** The straight landing path passes the height
  in pixels as a 16.16 value (`0x484bd8`).
- **kept as original (original defect), awaiting decision — a failed
  side transfer.** `0x456200` releases the old unit's cells before the
  copy is added; when that fails the old unit stays with its cells
  released. Carried soldiers are neither unmarked at the pick-up nor
  given a slot at the drop (`0x480b35`, `0x480c9b`).
- **awaiting decision — guards against out-of-table reads (original
  defects, not reproduced).** A firer side of `0xff` makes DamageTiles and
  the crate code bump counters of side 255 (`0x4a1250` warns and returns
  a pointer past the side table); the port skips those writes.
  EnemyUnitInRange with primary `0xff` and no range reads bullet -1
  (`0x4a1509`); the port finds nothing. A warhead of 30 or more reads past
  ARMOUR.BIN's rows; the port uses warhead 0. A unit crate draw whose type
  id no template carries reads template 255 (`0x455536`); the port draws
  again. A carrier slot byte above 127 indexes before the request table
  (`movsx`, `0x4809ae`); the port treats it as no request. A homing
  bullet with 0 facing frames divides by zero (`0x484567`); the port
  uses 1, and masks the trig radius to the table.
- **awaiting decision — a distance-0 bullet (original defect, not
  reproduced).** ModelAddBullet takes a pool record and then returns
  `0xffff` without linking it when the distance is 0 and bit 8 is clear
  (`0x43e62f`), losing that record for good; the port refuses first.
- **awaiting decision — the missing construction-yard template
  (original defect, not reproduced).** The MCV deploy searches past the
  template count without end when no yard template fits the house
  (`0x483468`); the port gives up the deploy.
- **awaiting decision — the strike's home view without buildings or
  units.** `0x455e30` then answers the current view position, which the
  core does not track; the port starts from tile (0, 0). The map view
  size is the port's fixed 480 x 380 (`World.view_width / view_height`).
- **kept as original (original defect), awaiting decision — unarmed
  unit blocked by an enemy in route mode 2 or 3.** GetNextSquare moves the
  destination to the blocked tile and parks the old one before asking
  for state 10 (`0x47bd0a..0x47bd62`); SetUnitState refuses state 10 for
  unarmed templates, so the unit keeps travelling towards the enemy's
  tile instead of its own destination. The port does the same.
- **kept as original (original defect), awaiting decision — concrete that
  reaches 255 wear stays.** A hit that brings a cell's wear to 255 or
  more stores `0xff` and returns before the concrete test
  (`0x485f60..0x485fb4`), so that slab is never worn away. The port does
  the same.
- **awaiting decision — bounds checks the original lacks.** GetUnit
  (`0x4a12a0`, used by the attack-unit rule of CanUnitUseSquare) reads the
  pool record without checking the index, and DamageTiles reads the cell
  of a hit outside the map after its warning (`0x485663`). Both would
  read outside their tables, so the port treats such an index as no unit
  and skips the wear of an off-map hit.

## Opponent (computer side)

- **awaiting decision — out-of-range reads of the original (not
  reproduced).** The opponent code indexes the diplomacy table with a side
  byte of 0xff (an attacker of none, `0x4062bf`, `0x406d21`), reads the
  bullet table at index −1 for an unarmed unit with an attack order
  (`0x40620a`), divides a random number by a zero or negative defend-area
  width (`0x404713`) and reads cells off the map for a reversed area. The
  port treats such a diplomacy byte as 0, the range as 0, and moves nobody.
- **kept as original (original defect) — the unsigned random spread.**
  DoAttackBuildings (`0x403462`), CreateSplinterGroup (`0x40358a`) and
  GetBestBuilding (`0x40271f`) load the offset `k = R − rand % 2R` as a
  64-bit integer whose high half is zero, so a negative offset counts as
  2^32 + k: about half the attack-timer reloads wrap to an arbitrary 32-bit
  value (often negative, so the next attack forms at once), about half the
  splinter groups take every eligible base unit, and a building with a
  negative roll outranks the others.
- **kept as original (original defect) — DoStopStartStuff takes crates.**
  Its step 4 (`0x406584`) probes the special cells around an idle unit
  with `0x436660`, which removes a crate without its effect and restarts a
  bloom of stage 8 to 10; the unit is then sent to the crate's cell.
- **kept as original (original defect) — RecalculateSideToAttack counts
  with the other record's fields.** Buildings are filtered by byte `+0x08`
  (`0x4039c1`), which the port does not model (always 0), and units by
  bit 6 of `+0x29` (cargo, `0x4039dd`); every side, the own one and allies
  included, scores at least 1 and draws a random number, so a side without
  hostiles may pick its own side or an ally.
- **kept as original (original defect) — DealWithMCV raises the
  pending-placement flag** (`+0x1d49`, `0x409ad2`) of RebuildBuildings
  without a pending building.
- **kept as original — GuardBuilding passes the low byte of the target
  unit's index as the target side** (`0x404566`); no routine creates such
  a group.
- **not applicable — the waypoint stage of attack groups.** Stage 7 is
  never written (the only `+0x1d, 7` store, `0x487574`, is another
  record), so the stage-7 branch of MonitorGroups (`0x403fb1`),
  AttackChance `+0xf47`, GetEnemyBaseWaypoint (`0x407600`) and its
  SendGroupToPoint are not ported.
- **not applicable — LetAITakeOver (`0x40a0c0`).** Called only through
  `0x4578e0` from the player-left handling of network games (`0x440747`,
  `0x44505f`); the port has no network play.
- **unverified — x87 precision of the random spreads.** The original
  multiplies in 80-bit registers (`0x401e2f`, `0x40346e`, `0x403596`); the
  port uses doubles. Truncation could differ for rare values.
- **kept as original (original defect), unverified in play — a small
  building on a fully concreted site.** When every slab quadrant already
  is concrete (ConcreteAlready `0x408570`) and the last quadrant is cleared
  in the placement step itself, no slab order is sent, so the finished slab
  stays in the build slot; the next pass finds the slot holding the slab
  instead of the building (`0x405f7e`), cancels it (`0x405fc3`) and gives
  the building up; GetBestBuildingToBuild then starts it again. A 2 × 2 or
  smaller building on intact concrete is therefore never rebuilt.
  ConcreteAlready is false within two cells of the right or bottom edge, so
  a site there cannot use existing concrete either (A3V1: the windtrap at
  62,14 is never rebuilt).
- **kept as original (original defect) — the unit choice with no living
  unit.** With a total live count of 0 every share is 0 / 0, a NaN that
  wins each comparison (`0x4025fe`), so the last icon-list candidate is
  built, even one with priority 0 once a NaN has been taken.
- **awaiting decision — a zero random percentage or period (original
  defect, not reproduced).** `rand % 2R` with R = 0 divides by zero in
  ActivateAI (`0x401e0f`, `0x401e62`), DoAttackBuildings (`0x40344d`),
  CreateSplinterGroup (`0x403577`), GetBestBuilding (`0x402707`) and the
  unit choice (`0x4025d5`, record byte `+0x0a`); FindRandomBuildingPosition
  divides by a zero box span (`0x407a6b`); DoRepairs, DoProtection,
  DoDefence and DoDefendChecks divide by BuildingRepairTicks, ProtectTicks,
  DefendTicks and the area period (`0x402a21`, `0x402b98`, `0x402d92`,
  `0x407fd2`): the game would crash. The port draws no number and uses
  the value unchanged (a factor of 100 % in the unit choice; no position
  found), and skips the routines with a zero period. No shipped mission
  has a zero value.
- **awaiting decision — FreePercentage (original defect, not
  reproduced).** ActivateAI (`0x4020cf`) splits that percentage of the
  guard group's strength into "group 255", writing the group fields past
  the 32-entry table and leaving the moved units ungrouped. A4V1 side 4 and
  H4V1 sides 3 and 4 use 100 %. The port moves nothing and draws no
  random number; reproducing only the release of the units (without the
  stray write) is a possible decision.
- **awaiting decision — more than 150 starting buildings (original
  defect, not reproduced).** GetInitialBuildingPositions reports "Too many
  initial buildings" at 150 and keeps writing past the table (`0x405555`);
  the port stops at 150.
- **awaiting decision — MonitorBuildings and reused pool records
  (port-only restriction).** The original marks an initial building dead
  when the pool record at its index is in state 17 (`0x40563f`), whatever
  object now lives there; the port only looks at a building in that
  record, as a unit's state lies elsewhere in the record.

## Mission script, outcome and world

- **kept as original (original defect), awaiting decision — the skirmish
  stalemate picks the winner by the refreshed side.** When every side
  left has only unarmed infantry or only unarmed vehicles, `0x43baf7`
  declares the local side the winner if it is the side CheckEvents
  refreshed in that tick ((tick & 15) >> 1), otherwise the loser. The
  port does the same (`src/core/campaign.c`, `decide_skirmish`).
- **awaiting decision — the start side of spread spice (original defect,
  not reproduced).** MapTick calls `0x436ba0` with three arguments; the
  fourth, the side the spice bullets start from, is whatever lies on the
  stack. The port starts at the local side.
- **awaiting decision — the outcome speech does not hold the game.** After
  `S_MISSIONWON` / `S_MISSIONFAILED` the original loops on `0x4589e0`
  until the speech is over (`0x431a37..0x431a6d`, `0x431c38..0x431c6e`),
  so the world stands still meanwhile; the port keeps ticking. Playing
  the two voices belongs to the audio and menu side.
- **open — Setup's random tables.** After the 64 numbers of the spice
  pattern `0x789050` Setup draws 32 more for the renderer tables
  `0x4fc9e0` / `0x4fb930` (`0x44f327..0x44f373`); the port does not draw
  them, so the random stream starts 32 numbers early.
- **open — skirmish set-up order.** Colours are rerolled `rand & 7` per
  player until not 4 or 7 and unique (`0x4324e8..0x4325dc`); the port
  shuffles. Computer houses are drawn (`rand % 3`, `0x452cfa`) after the
  opponent record is copied; the port draws them earlier.
- **open — crates.** The hide crate re-reveals the own units and base
  through `0x487730` (`0x4870e2`), now `shroud_reveal_side`; the explode
  crate, the pick-up explosions and sounds and the unit crate's house
  version (`0x486e70`) are part of the crate work.
- **open — UnitOnTile in the building take-over.** `0x435880` gates each
  claimed cell on `0x4a1e70`, which leaves out carryalls, frigates,
  ornithopters, Death Hands and sandworms and picks the nearest infantry;
  the port asks `movement_unit_on_tile`, which has no kind filter.
- **unverified — the player's opponent record at mission start.**
  `main.c` switches off the computer record of the player's side; H1V1 and
  O1V1 do not mark it, so the reason given there should be checked.
- **deferred — network game parts of the tick.** The per-tick random word
  `0x510528` (`0x43186b`), the map reveal and status refresh on a win or
  loss (`0x431aee`, `0x431cec`) and the network countdown run only in
  network games.

## Platform

- **unverified — Windows.** The game and all tests cross-compile with
  MinGW-w64 (SDL3 linked statically, only system DLLs imported) but have
  not been run on Windows; CI's windows-latest job (MSVC) has not run
  either, as nothing is pushed.

## Earlier substitutions recorded as ADRs

These were decided before the rule above and are listed so the owner can
review them: [ADR 0002](adr/0002-index-linked-object-pool.md) (the port's own saved
game format, awaiting decision: a 2026 necessity for now, as it writes
the `World` image; original `.SAV` files cannot be read, the files
depend on `sizeof(World)` and the platform, and the post-load steps of
LoadGame `0x4299c0` — win and loss cleared, `0x437390`, the full reveal
`0x487730`, the shown power `0xffff` — are not run),
[ADR 0004](adr/0004-menu-engine-deviations.md) (menu engine
substitutions). [ADR 0003](adr/0003-route-finder-from-description.md)
(route finder rebuilt from the description) is superseded by
[ADR 0006](adr/0006-route-finder-from-the-binary.md).
