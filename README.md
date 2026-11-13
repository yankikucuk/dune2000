# dune2000

A from-scratch rewrite of Westwood's Dune 2000 (1998) in C17, built on the
engine specification kept in `~/Developer/experiments/dune/engine-spec/`.
Single player and skirmish first; network play is planned later.

The game is a deterministic tick simulation with a 640 × 400 software
renderer, exactly like the original. SDL3 provides the window, input,
audio and the final presentation of the frame buffer; everything else is
plain C.

## Layout

| Path | Contents |
|---|---|
| `src/core/` | deterministic simulation: game clock, map cells, sides and the object pool, units and movement, specials, bullets, explosions, shroud, radar, credits |
| `src/data/` | readers for the original data files (`PALETTE.BIN`, `.R8/.R16`, `.MAP`, `TILEATR*.BIN`, …) |
| `src/render/` | software renderer: frame buffer, blits, map view, display list |
| `src/audio/` | the sample manager, voice queues and mixer; reads `GAMESFX` and `SOUND.RS` |
| `src/interface/` | the in-game interface (selection, orders, sidebar, HUD, `tooltip.c` tooltips) and the menu engine (`menu.c` pages and widgets, `menu_commands.c` script commands, `score.c`, `globe.c`) |
| `src/platform/` | SDL3 layer (window, input, audio, presenting the frame buffer) |
| `src/main.c` | entry point and the frame loop |
| `src/difftest/` | the port side of the differential test rig: scenario reader (a copy of the rig's) and the state dump in the original's layout |
| `tests/` | self-contained C tests (CTest) with synthetic fixtures |
| `docs/adr/` | architecture decision records |
| `docs/ROADMAP.md` | milestones |
| `docs/CLASSIC.md` | the approved options of the Classic edition |
| `docs/KNOWN-DIFFERENCES.md` | original behaviour found but not reproduced yet, or left out on purpose |

## Building

Requirements: CMake 3.25+, a C17 compiler, SDL3 (found with
`find_package`; fetched and built automatically when absent).

```
cmake --preset default
cmake --build --preset default
ctest --preset default
```

## Running

### macOS application

On macOS the build also produces `Dune 2000.app` (target `dune2000_app`,
icon and SDL3 inside the bundle). Configure with the data directories and
the bundle carries them in `Contents/Resources`, so it runs on its own:

```
cmake --preset default -DDUNE2000_DATA_DIR=/path/to/Data -DDUNE2000_MISSIONS_DIR=/path/to/CD/MISSIONS
cmake --build --preset default
cp -R "build/Dune 2000.app" ~/Applications/
```

The icon (`packaging/macos/Dune2000.icns`) is the Fremen eye of the
original executable's icon, taken at a higher resolution from the title
picture and fitted to the macOS icon grid. Rebuild it with
`packaging/macos/make_icon.sh /path/to/Data`.

The original music and films are read from the CD's `MUSIC` and `MOVIES`
directories (the installer never copies them). They are found next to
`MISSIONS`, through `--music` / `--movies`, `DUNE2000_MUSIC` /
`DUNE2000_MOVIES`, or bundled with `-DDUNE2000_MUSIC_DIR=...` and
`-DDUNE2000_MOVIES_DIR=...`. Films play in full colour; Escape, Enter or a
click skips one. The first start shows the introduction, later starts the
short title film.

Without the configure options the application looks for `Data` and
`MISSIONS` in `DUNE2000_DATA` / `DUNE2000_MISSIONS`, next to its own
resources, then in `~/Library/Application Support/Dune 2000/`. Saved games
and `hs.dat` of the bundled application go to
`~/Library/Application Support/Dune 2000/GameSave/`.

### Command line

The game reads the original `Data` directory of an installed copy. With
only `--data` (and `--missions` for the campaign files) it starts at the
main menu like the original; the pages are built from the shipped
`UI_data` scripts (ADR 0004):

```
./build/dune2000 --data /path/to/Data --missions /path/to/CD/MISSIONS
```

In the menus: Escape runs the page's cancel button, Enter the default
one, a click outside a dialog closes it. In the game Escape opens the
in-game menu (load, save, delete, settings, abort, briefing, resume);
saved games go to `GameSave/` under the working directory and the high
scores to `GameSave/hs.dat`.

A skirmish (the Multiplayer Game → Skirmish page, or `--map` alone)
uses `maps/_PRAC.MIS` with the page's unit count, tech level, credits,
opponent count, house and colour; the players start at the map's flags
with an MCV and the `TECHPOS.BIN` units of the tech level.

The map and mission options skip the menus and start a world directly:

```
./build/dune2000 --data /path/to/Data --map 2PLAY1 --tileset BLOXBASE --attributes TILEATR2
./build/dune2000 --data /path/to/Data --map CD/MISSIONS/A1V1.MAP --mission CD/MISSIONS/_A1V1.MIS \
                 --tileset BLOXBGBS --attributes TILEATR3
```

Controls follow the original: left click selects, drag box-selects, click
on ground moves (Ctrl attacks the tile), click on an enemy attacks, right
click cancels, S stop, X scatter, G guard, R retreat, T repair mode, Y sell
mode, H / Home centre on the yard, N next unit, E select on screen, Ctrl +
digit sets a control group, Ctrl + F9..F12 / F9..F12 save and restore view
positions, Escape leaves a mode or quits.

`--campaign A|H|O --missions <MISSIONS directory>` plays the campaign of a
house from the CD's mission files; a won mission advances to the next one,
a lost one replays (press Enter when the banner shows). Games are saved
and loaded through the in-game menu only, as in the original; the port's
former F5 / F8 quick save keys (`--save`) were removed on the owner's
decision 24 and are a Classic candidate (`docs/CLASSIC.md`).

`--map` takes a name under `maps/` or a path to a `.MAP` file; `--mission`
loads the matching `.MIS` file (houses, diplomacy, cash, tech). The mouse
at a screen edge scrolls the map (the arrow keys scroll the build
columns, as in the original), Escape opens the in-game menu. `--self-test` loads the map and every fixed
table (`Templates.bin`, `ARMOUR`, `SPEED`, `VARS`, `TILEDATA`, `BUILEXP`,
`TECHPOS`, `COLOURS`, `FONT`, `CIRCLES`, `DATA.R8`, `MOUSE.R8`, the `.uib`
tables) and exits;
`--depth 8|16` starts in 8-bit or 16-bit colour (16 by default, switchable
from Game Options); `--dump frame.ppm` renders one frame to a PPM file and exits (debugging aid);
`--dump-page MAINMENU` draws a menu page instead of the map;
`--dump-mouse X,Y` rests the pointer at a screen point first, so the dump
shows the tooltip and the cursor there; `--dump-select` selects the
player's units and first building so the selection boxes show;
`--dump-ticks N` runs N model ticks before the dump and `--dump-battle`
centres the view on an explosion; `--dump-click X,Y` (up to sixteen
times) clicks the left button there after those ticks and
`--dump-click-ticks N` plays N more ticks after each click, every one with
a drawn frame, so what carries over between frames (the radar area) shows
as in play. `X,Y,right` clicks the right button instead, `X,Y,hold`
presses the left button and keeps it down (held-down button pictures, the
radar's view moves), and a fourth field `X,Y,left,T` plays T ticks after
that click instead of N.
`--self-test-skirmish defaults|0..5` starts a skirmish from the SKIRMISH
page without a window: the values of a new `dune2000.cfg` (or that many
computer opponents), the first map, Start, then half a minute of the game
loop; it exits 0 when the skirmish is still running with the computer
sides asked for (the `skirmish_start_*` tests run it when `DUNE2000_DATA`
is set).
Campaign maps live in the CD's `MISSIONS` directory; the `maps/` directory of
an installed copy holds the skirmish maps (`2PLAY1` … `6PLAY1`).

## Differential test against the original

`~/Developer/experiments/dune/difftest` (owner decision 18) runs the
original under Wine and this port on the same scenario and compares their
state dumps field by field. The port side is a headless mode:

```
dune2000 --data /path/to/Data --missions /path/to/CD/MISSIONS \
         --difftest scenario.txt --difftest-out <directory>
```

It starts the scenario's campaign mission or skirmish with the scenario's
seed and options, queues the scenario's orders at their ticks through the
order queue (where the input handler would), runs the model ticks, and
writes `tick_NNNNNN.d2k` dumps in the original's memory layout
(`src/difftest/state_dump.c`, format `src/difftest/dump_format.h`). The
scenario format, the comparator and the reports are described in the
rig's README.

## Testing

`ctest --preset default` runs the unit tests, which use small synthetic
fixtures and need no game files. The `real_data` test additionally loads an
installed copy when `DUNE2000_DATA` points at its `Data` directory and is
skipped otherwise:

```
DUNE2000_DATA=/path/to/Data ctest --preset default
```

## Conventions

C17 with warnings as errors; `snake_case` functions, `PascalCase` types;
every rule taken from the specification cites its chapter and the
original function address in a comment.
