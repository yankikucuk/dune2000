# ADR 0004: Menu pages from the shipped scripts, with a few documented substitutions

Date: 2026-11-05

## Context

The original menus are pages of widgets parsed from the binary `.uil`
scripts under `UI_data`, drawn by a widget engine (spec 11.2, 11.3) that
in the retail build runs in 16-bit colour: most of the menu art ships
only as 16-bit TGA files (`UI_GFX`), only the title screen has an 8-bit
copy (`TITLE-8.BMP`). The briefing and story movies are VQA films that
the widget engine plays through a `MOVIE` widget. The score and globe
pages are partly built in code (`CreateScore`, `CreateGlobe`,
`CreateCredits`) at positions the specification does not record.

## Decision

`src/interface/menu.c` reproduces the page parser, the widget types,
the command table with the original ids, the deferred navigation and the
event rules of the specification. Where the original relies on something
the port does not have, the substitution is explicit:

- **Colour depth.** Like the original, the game runs in 16-bit colour by
  default and in 8-bit colour when the settings page asks for it
  (`gGameBitsPerPixel`). The frame buffer holds both planes; 16-bit mode
  draws the `.R16` tiles and interface, the `DATA.R16` / `MOUSE.R16`
  sprites with their own palettes (house colours in 240..255, index 1 the
  half-darkening shadow) and the menu pictures in their source colours.
- **Menus in 16-bit colour.** (Revised 2026-11-12.) The original's menu
  loop sets the display to 16 bits whatever `gGameBitsPerPixel` says
  (`0x42a460..0x42a485`), and `GameLoop` restores the game depth
  (`0x4303fa`). The port does the same: pages without a game underneath
  (the globe included) are always drawn in 16-bit with the pictures' own
  colours; only the game and the pages opened above it use the chosen
  depth. Widget colours are `colours.uib` rows kept as palette indexes
  (`src/interface/menu_palette.c`: row r at index r), which the 16-bit
  lookup turns into the exact colours. The former median-cut 8-bit menu
  palette is gone.
- **Movies.** A `MOVIE` widget asks the application to play its film
  (`src/data/vqa.c`, the block commands of `0x488c20`) and runs its
  commands when the film ends or is skipped. Films are shown in full
  colour; without the file the page goes on at once.
- **Animations without a mode.** (Revised 2026-11-12.) The constructor
  leaves `AnimStopped`; the main menu's eyes and logo are started by the
  update loop with mode 4 (`0x45a612`), as the port does.
- **Code-built page parts.** (Revised 2026-11-12.) The high score table
  (`0x427da0`), the practice score table (`0x425dc0`) and the credits
  (`0x425380`, `0x425630`) are built at the positions in the code, no
  longer at positions chosen by the port.
- **Saved games.** The `GameSave` directory is created under the current
  working directory and holds `S<n>.SAV` / `P<n>.SAV` in the port's own
  save format (ADR 0002) plus `hs.dat` in the original layout.
- **`PlaySample`** stays a no-op as in the retail build; the button
  click, `GAMESAVED` and the score tick samples are raised by the engine
  itself like the original's hard-wired calls.
- **Main menu without network.** The original's page post-processing
  (0x41e300..) removes the `startNewGame` shortcut and the globe's
  `prev` / `next` buttons in retail builds. It replaces
  `startMultiplayer` ("Multiplayer Game") with a code-built "Practice"
  button that opens the skirmish page only when `g_50ed74` is set
  (0x41e676), the result of IsWindowsNTMachine (0x47a320, stored at
  0x459a6e): true for Windows NT 4 and earlier only (platform id 2,
  major version below 5). Windows 9x, 2000, XP and later, and Wine (seen
  2026-11-13), show "Multiplayer Game"; no .UIL, text, registry or
  dune2000.cfg value decides it. Decided 2026-11-13 by Friday
  (overnight, for Yankı's review): the port takes the original non-NT4
  branch. The main menu shows "Multiplayer Game", which opens
  MULTIPLAYERTYPE; the skirmish set-up is reached through its "Practice"
  button, as on the original. The NT 4 branch stays behind one constant,
  `MENU_IS_WINDOWS_NT_MACHINE` in `src/interface/menu.c` (false: the
  original's result on every target system). MULTIPLAYERTYPE is
  post-processed as the original does when its network probe (0x459a89)
  finds no network type: Null Modem in place of Modem / Serial, no LAN
  and no Internet button (`MENU_FOUND_*`). The serial lobby behind Null
  Modem needs network play and is deferred (docs/KNOWN-DIFFERENCES.md).
- **Network and CD checks.** Their commands parse and do nothing; the
  CD check always passes.
- **Jukebox.** `GetCDTracks`, `PlayCDTrack`, `StopCDTrack` and
  `ResetToggleButton` work as in the retail build over the `.aud` files
  of the music directory; the list is sorted by file name, which is the
  order `FindFirstFile` gave on the original's file systems. The shipped
  `sound.uil` lacks the `TOGGLEBUTTON` line of its Repeat toggle and the
  retail code never reads `gRepeatTrack`, so the page has no Repeat
  button, exactly as in the original.
- **Tooltip colours in 16-bit mode.** The original draws the tooltip
  box and text in exact 5:5:5 colours in 16-bit mode; the port picks the
  nearest palette colours in both modes, which differ by at most a step
  per channel.

## Consequences

Every shipped single-player page loads and runs from the original
scripts, and a replacement VQA player can be plugged into the `MOVIE`
widget later without touching the page flow. The menus show the
retail art in its own 16-bit colours.

## Review under decision 10 (2026-11-13)

Decision 10 asks for exact behaviour; every substitution above is now
either exact or settled by the owner's decision list of 2026-11-13
(decisions 21 to 24, see KNOWN-DIFFERENCES.md). The comparison with
engine-spec-v2 is `docs/coverage-v2/menus-ui-engine.md`.

| Substitution | Verdict |
|---|---|
| Colour depth, menus in 16-bit colour | exact (0x42a460, 0x4303fa) |
| Movies | exact for the page flow (CMovie 0x475c70); only Escape skips a film (0x79403b), as in the original; playback while the window is inactive is **decided 2026-11-13 (decision 24): accepted, needed to run** (KNOWN-DIFFERENCES) |
| Animations without a mode | exact; SetMode / StartMode / DoAnimation now follow 0x475570..0x475630 for every mode |
| Code-built page parts | exact (0x427da0, 0x425dc0, 0x425380, 0x425630) |
| Saved games | **decided 2026-11-13 (decision 24): accepted, needed to run**: the port's own save format (ADR 0002), the save list read from ten cached slots instead of the S<n> / P<n> files per game type (0x45db60), no header-only saves from the menus (0x45d386), no disk-space test (0x45d080) |
| `PlaySample` | exact: code 0xd3 has no handler in any executor (case 116) |
| Main menu without network | **decided 2026-11-13 by Friday (overnight, for Yankı's review)**: the original non-NT4 branch, "Multiplayer Game" to MULTIPLAYERTYPE and its Practice button (IsWindowsNTMachine 0x47a320 -> g_50ed74, 0x41e676; `MENU_IS_WINDOWS_NT_MACHINE` false); MULTIPLAYERTYPE as with no network type found (0x41e9f0); the serial lobby is deferred with network play |
| Network and CD checks | **decided 2026-11-13 (decision 24): accepted, needed to run** (no CD drive in 2026; network play is deferred): the CD is always found (CheckForCD 0x47af60, RetryCDInDrive queues BackMenu); network, modem and online commands do what their single-player path does, which for most is nothing |
| Jukebox | the list sorted by file name is **decided 2026-11-13 (decision 24): accepted, needed to run** (the original's NTFS / CD order on every file system); a row plays the n-th `.aud` of all files as the original does (0x45e610, 0x45e8d0); the port's former "row plays its own file" was **removed from the exact edition** (decision 24, a Classic candidate) |
| Tooltip and menu colours in 16-bit mode | exact: the `0x00RRGGBB` colours as ColourToPixel16 words (area 9 `HudPen`, area 8 `menu_pen`) |
| Page music | moved to the application: `main.c` follows the top page as OpenPage / ClosePage do (0x45b88b, 0x45b2e2) |
