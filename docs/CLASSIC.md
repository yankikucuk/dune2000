# Dune 2000 - Classic: approved options

Classic is the exact copy plus modernisation (see
[ADR 0005](adr/0005-three-editions-one-core.md)). Every change is a named
option the owner approved; the exact copy is built without any of them.
Options are numbered C1, C2, ... in the order they were approved, and
each entry says what the original does, what Classic does instead and
which parts of the code it touches. Work on Classic starts after the
exact copy is finished.

## C1 - Full screen at the display's resolution (approved 2026-11-06)

- **Original:** a 640 x 400 screen (DirectDraw, full screen on 1998
  displays); the map view is 480 x 380 pixels below a 20-pixel top bar
  and next to the sidebar (`src/render/framebuffer.h`). The
  exact copy keeps this in a window at a whole-number scale.
- **Classic:** full screen with no black borders, the way OpenRA's
  Dune 2000 mod does it: the game is drawn at the display's resolution
  divided by a whole-number pixel scale, so the art stays sharp and the
  map view grows - the player sees more of the map, from a little
  further out. The sidebar, radar and messages are laid out for the
  larger screen; the menus (640 x 400 pages) are centred.
- **Touches:** the view size, which the exact copy keeps as the
  constants `VIEW_WIDTH` / `VIEW_HEIGHT` / `SCREEN_WIDTH` /
  `SCREEN_HEIGHT`, becomes a runtime value for Classic (frame buffer,
  map view, edge scrolling, centring, radar view box, sidebar layout,
  tooltips); the platform layer opens a full-screen window. The
  simulation in `src/core` does not depend on the view and is not
  changed. Open details for when the work starts: the default pixel
  scale (and whether the player can change it) and the sidebar layout.

## Candidates from the decision list (2026-11-13)

The owner's decisions 23 and 24 of 2026-11-13 keep every original defect
in the exact edition and remove the port-only extras from it; both kinds
may come back as named Classic options. The lists below are **candidates
only: none is approved**. Each would become an option Cn only after the
owner approves it on its own (ADR 0005). The candidate names are working
titles. "KD" names the entry of [KNOWN-DIFFERENCES.md](KNOWN-DIFFERENCES.md)
(by its section and title) that holds the details.

There is no Classic build target yet, so a removed extra is not kept
behind a switch: its code is gone from the exact edition and stays
reachable only in the git history, in the parent of the commit that
removed it (`git show <commit>^:<file>`).

### Removed port-only extras (decision 24)

| Candidate | What the Classic option would do | Original | Removed in | KD entry |
|---|---|---|---|---|
| Quick save keys | F5 saves to and F8 loads from a quick-save file during a mission (the port's own save format, ADR 0002); the retail game saves only through the in-game menu. The removed version needed `--save <file>`. | no such keys (saves: the in-game menu, `0x45d080`, `0x45d8b0`) | 26eaf22 (`src/main.c`, `step_frame`; README) | Interface and input: "quick save keys (port only)" |
| Jukebox row plays its title | A row of the sound options' music list plays the file its title names, not the row-th `.aud` of the folder (with the shipped folder the rows from "Plotting" on play an earlier file). | `0x45e610`, `0x45e8d0` | cf3a8f8 (`src/interface/menu_commands.c`, `fill_track_list`) | Menus: "the jukebox's rows" |
| More picture formats | The menu picture loader also reads 24-bit and colour-mapped TGA files and top-down TGA and BMP files (modded art); the original reads 16-bit bottom-up TGA files only. | `0x416780`, `0x416d00` | 987c6e2 (`src/data/ui_image.c`, `parse_tga`, `parse_bmp`) | Data loaders: "other image files (port only)" |

### Original defects kept in the exact edition (decision 23)

Interface and rendering:

| Candidate | What the Classic option would change | Original | KD entry |
|---|---|---|---|
| Right-click page scroll | Paging a build column down by four with fewer than four icons left shows `n - 4` at once instead of passing through `n - 1`. | `0x42e36c`, `0x42e422` | Interface and input: "a right click on a scroll button ..." |
| Input pass fixes | Shift / Ctrl + digit and F9..F12 act once per press; Up / Down column scrolling with its sounds; pointer look-ups at the pointer; radar column and row 0 clickable; the stop key and the primary order as intended; and the other quirks of the pass. | `0x42b280`, `0x42dcee`, `0x4415e0`, `0x441840`, `0x440df0`, `0x42a420` | Interface and input: "quirks of the input pass" |
| Aircraft flash ends | The target flash of aircraft and carried units counts down like the others'. | `0x411d41`, `0x411d4f` | Interface and input: "aircraft flash" |
| Full production clock | The build clock fills the icon's top row and the rows below `cy + cy - 2`. | `0x40dba0` | Interface and input: "production clock rows" |
| Long message lines | Message lines wider than the view are shortened (the inverted test fixed). | `0x40cf30`, `0x40cfc3` | Interface and input: "long message lines" |
| Clip from both sides | A clipped image cut on both sides is drawn at its full visible width. | `0x41893a` | Renderer: "the clip quirk" |
| House colours restored | Shared palettes get the right house ramp for every image, bullets and crates included. | `0x410cdb` | Renderer: "shared palettes keep the last house colours" |
| Building pictures | A damaged silo keeps its fill level; the repair pads' animation stays inside its frames. | `0x410cbe`, `0x4108c6`, `0x40f7d0` | Renderer: "building pictures" |
| Cloak and flash details | A fading unit's turret uses its own offsets and recoil; infantry on a vehicle cell fade in order and their flash ends. | `0x41119c`, `0x4126d0` | Renderer: "cloak and flash details" |
| 16-bit shadow key | A 16-bit source word 0x001f keeps its high byte in the sonic lens image. | `0x417fc8` | Renderer: "the 16 -> 16 shadow key" |

Menus and sound:

| Candidate | What the Classic option would change | Original | KD entry |
|---|---|---|---|
| Pages after an abort | An aborted mission goes straight to the main menu without the start-up film, and a lost skirmish answered with No shows its score. | `0x432219..0x432261`, `0x42a5e3` | Menus: "pages opened from a page over the game are lost" |
| Practice score rows | The practice score lists the records of the sides it counted. | `0x426061..0x426571` | Menus: "the practice score's rows" |
| Unknown sample name | A request for a sample name samples.uib lacks plays nothing instead of sample 0. | `0x4760c0` | Menus: "FindSampleId of an unknown name" |
| Value bar rounding | A dragged value bar rounds to the nearest step (the middle of 0..100 gives 50). | `0x474e83` | Menus: "the value bar's dragged value" |
| Skirmish music | A skirmish plays the house music as a campaign mission does. | `0x459020` | Sound: "no music in a skirmish" |
| No gap at the end of a track | A track loops without the padded last buffer's silence. | `0x458e70` | Sound: "silence at the end of a track" |
| Music by house | The next track is picked by the side's house, not by the side number. | `0x4698a0` | Sound: "the next track by side number" |
| Whole speech files | Speech files longer than 64 KB play whole and the odd last nibble is read from the chunk. | `0x4589e0`, `0x4ac5a0` | Sound: "the 64 KB speech read and the odd last nibble" |
| Sample cache | An effect is not dropped while streaming speech holds slot -1 or after sixteen new sounds in one tick. | `0x457fa0` | Sound: "the cache gives up" |
| Sound details | Positional sound scales each distance by its own map side, unit responses break ties to the earlier unit, a missing speech id leaves channel 0 alone. | `0x457a80`, `0x458460`, `0x4874a0`, `0x4589e0` | Sound: "smaller sound quirks" |

Map set-up, production and units:

| Candidate | What the Classic option would change | Original | KD entry |
|---|---|---|---|
| One worm per worm | A skirmish with more worms allowed than the map holds places each map sandworm once. | `0x4530b4` | Map set-up: "duplicate sandworms in skirmish" |
| Fremen non-stealth factory | FR NON STEALTH (template 22) can be built from the Fremen barracks. | `0x42ab00` | Production: "FR NON STEALTH has no factory" |
| One batch of survivors | A building destroyed during its sell animation lets no second batch of survivors out. | `0x483f96` | Production: "second survivors after a sale" |
| Starport total cleared | A starport purchase clears the order total, so a later refund pays only open orders. | `0x43eb70`, `0x4579e0` | Production: "the starport order total is never cleared by a purchase" |
| Upgrade refund level | A cancelled upgrade is refunded at its own building type's level. | `0x42e1a4`, `0x43eee2` | Production: "the refund of a cancelled upgrade reads the wrong level" |
| MCV next to row 0 | An MCV can deploy with its box touching map row 0. | `0x42b16c` | Production: "no MCV deploy next to map row 0" |
| Birds leave no mark | A bird does not mark its first cell as a vehicle. | `0x43d7b3` | Units and transport: "a bird marks its first cell as a vehicle" |
| Deliveries retried | A delivery whose carrier could not be created is tried again instead of being lost. | `0x4572f2`, `0x4571db` | Units and transport: "lost delivery after a failed carrier spawn" |
| No shuttling | Units no longer walk between two tiles for ever behind a long obstacle. | `0x47c031`, `0x4468f0` | Movement and combat: "units shuttling between two tiles" |
| FindPath distance | The remaining distance after no progress is measured to the destination (no caller reads it). | `0x447d41` | Movement and combat: "FindPath's distance after no progress" |
| Movement dead code | No behaviour to change (dead tests and unread writes); listed for completeness only. | `0x44622b`, `0x47d8f9`, `0x446420` | Movement and combat: "dead tests and unread writes of the movement code" |
| No self-crush | A soldier is not crushed by itself on a cell its own side holds. | `0x487c90` | Movement and combat: "a soldier crushed by itself" |
| Carriers leave at the near edge | Carriers leaving west or north fly off that edge instead of crossing the map. | `0x47d3cf`, `0x486930` | Movement and combat: "carriers leaving west or north cross the map" |
| Hungry worms | A worm's meal count is reset, so it hunts again after sleeping. | `0x48334d` | Movement and combat: "a fed worm stays fed" |
| Landing explosions | The straight landing path passes the height in pixels, so landing explosions show at the right height. | `0x484bd8` | Movement and combat: "landing explosions at height 0" |
| Side transfer | A failed side transfer keeps the old unit's cells; carried soldiers are unmarked at the pick-up and get a slot at the drop. | `0x456200`, `0x480b35`, `0x480c9b` | Movement and combat: "a failed side transfer" |
| Building shot target | The building shot weighs the target it is shooting at, with the right kind. | `0x47e4b6`, `0x47edb2` | Movement and combat: "the building shot weighs its own stored target as a building" |
| Unarmed units keep their way | An unarmed unit blocked by an enemy keeps heading for its own destination. | `0x47bd0a..0x47bd62` | Movement and combat: "unarmed unit blocked by an enemy in route mode 2 or 3" |
| Concrete wears away | A slab whose wear reaches 255 is worn away like the others. | `0x485f60..0x485fb4` | Movement and combat: "concrete that reaches 255 wear stays" |

Computer opponent and mission script:

| Candidate | What the Classic option would change | Original | KD entry |
|---|---|---|---|
| Signed random spread | The opponent's random offsets are signed: attack timers, splinter groups and building choices spread around their value. | `0x403462`, `0x40358a`, `0x40271f` | Opponent: "the unsigned random spread" |
| Idle units leave crates | DoStopStartStuff no longer removes a crate without its effect. | `0x406584` | Opponent: "DoStopStartStuff takes crates" |
| Side to attack | RecalculateSideToAttack counts with its own record's fields and never picks its own side or an ally. | `0x4039c1`, `0x4039dd` | Opponent: "RecalculateSideToAttack counts with the other record's fields" |
| MCV placement flag | DealWithMCV raises the pending-placement flag only with a pending building. | `0x409ad2` | Opponent: "DealWithMCV raises the pending-placement flag" |
| Rebuild on concrete | The opponent rebuilds a small building on an intact concrete site and near the right and bottom edges. | `0x408570`, `0x405f7e` | Opponent: "a small building on a fully concreted site" |
| Unit choice with no units | With no living unit the opponent's unit choice follows the priorities instead of taking the last candidate. | `0x4025fe` | Opponent: "the unit choice with no living unit" |
| No "group -1" | With every group in use a delivery gets no group instead of setting up the record's own bytes as one. | `0x406fa6` | Opponent: "\"group -1\" of FindGroupForDelivery" |
| Skirmish stalemate | A stalemate of unarmed sides is decided by a fixed rule, not by the side refreshed in that tick. | `0x43baf7` | Mission script: "the skirmish stalemate picks the winner by the refreshed side" |
