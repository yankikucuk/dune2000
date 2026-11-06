# ADR 0004: Menu pages drawn in 8-bit from the shipped scripts, with a few documented substitutions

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
- **Colour in 8-bit mode.** The port keeps one 8-bit frame buffer. Menu art is read
  from the 16-bit TGA files the retail menus show (the 8-bit BMP copies
  and the development `TITLE-8.BMP` are fallbacks only), with its source
  colours kept. While no game is on screen the pages are shown with their
  own palette (`src/interface/menu_palette.c`): the named colours of
  `colours.uib` at fixed entries 1..63 and a median-cut reduction of the
  pictures of the open pages in the rest, rebuilt whenever a page opens
  or closes. Pages opened over a running game use the in-game palette.
- **Movies.** A `MOVIE` widget asks the application to play its film
  (`src/data/vqa.c`, the block commands of `0x488c20`) and runs its
  commands when the film ends or is skipped. Films are shown in full
  colour outside the 8-bit frame buffer; without the file the page goes
  on at once.
- **Animations without a mode.** The main menu's logo and eye strips
  carry no `GetValueECInit`; the original's default mode is not
  recorded. They cycle forward.
- **Code-built page parts.** The high score table on the score page and
  the credits page are drawn at positions chosen by the port; the rank
  thresholds, the formulas and the `hs.dat` layout follow 11.6 exactly.
  The globe's region bitmaps are placed at the top-left corner of each
  region's outline polygon (the original's placement is not recorded).
- **Saved games.** The `GameSave` directory is created under the current
  working directory and holds `S<n>.SAV` / `P<n>.SAV` in the port's own
  save format (ADR 0002) plus `hs.dat` in the original layout.
- **`PlaySample`** stays a no-op as in the retail build; the button
  click, `GAMESAVED` and the score tick samples are raised by the engine
  itself like the original's hard-wired calls.
- **Main menu without network.** The original's page post-processing
  (0x41e300..) removes the `startNewGame` shortcut and the globe's
  `prev` / `next` buttons in retail builds; on machines without
  DirectPlay it replaces `startMultiplayer` with a "Practice" button
  that opens the skirmish page. Network play is deferred, so the port
  always takes that branch.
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
widget later without touching the page flow. Visual fidelity of the
menus is limited by the 8-bit palette until a 16-bit presentation path
exists.
